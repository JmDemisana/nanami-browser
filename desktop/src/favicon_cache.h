#pragma once

#include <windows.h>
#include <gdiplus.h>
#include <shlobj.h>
#include <winhttp.h>

#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>

namespace nanami {

class FaviconCache {
public:
    static FaviconCache& Instance() {
        static FaviconCache inst;
        return inst;
    }

    static std::wstring ExtractHost(const std::wstring& raw) {
        if (raw.empty()) return {};
        std::wstring s = raw;
        // Strip leading/trailing whitespace
        size_t a = 0;
        while (a < s.size() && iswspace(s[a])) ++a;
        size_t b = s.size();
        while (b > a && iswspace(s[b - 1])) --b;
        s = s.substr(a, b - a);
        if (s.empty()) return {};

        size_t schemePos = s.find(L"://");
        if (schemePos != std::wstring::npos) {
            std::wstring scheme = s.substr(0, schemePos);
            for (auto& c : scheme) c = static_cast<wchar_t>(towlower(c));
            if (scheme != L"http" && scheme != L"https") return {};
            s = s.substr(schemePos + 3);
        }
        // Cut at path / query / fragment / port
        size_t end = s.find_first_of(L"/?#:");
        if (end != std::wstring::npos) s = s.substr(0, end);
        // Strip userinfo@
        size_t at = s.rfind(L'@');
        if (at != std::wstring::npos) s = s.substr(at + 1);
        for (auto& c : s) c = static_cast<wchar_t>(towlower(c));
        if (s.find(L'.') == std::wstring::npos || s.size() > 128) return {};
        // Validate safe hostname chars
        for (wchar_t c : s) {
            if (!iswalnum(c) && c != L'.' && c != L'-') return {};
        }
        return s;
    }

    bool DrawFavicon(HDC hdc, HWND notifyHwnd, const std::wstring& urlOrHost, const RECT& iconRc, HFONT fallbackFont, COLORREF fallbackCol) {
        std::wstring host = ExtractHost(urlOrHost);
        if (!host.empty()) {
            Gdiplus::Bitmap* bmp = GetOrQueue(host, notifyHwnd);
            if (bmp) {
                FlushNanamiDWrite();
                Gdiplus::Graphics g(hdc);
                g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
                g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
                g.DrawImage(
                    bmp,
                    static_cast<int>(iconRc.left),
                    static_cast<int>(iconRc.top),
                    static_cast<int>(iconRc.right - iconRc.left),
                    static_cast<int>(iconRc.bottom - iconRc.top)
                );
                return true;
            }
        }
        if (fallbackFont) {
            HGDIOBJ oldF = SelectObject(hdc, fallbackFont);
            SetTextColor(hdc, fallbackCol);
            RECT r = iconRc;
            DrawTextW(hdc, L"\uE774", 1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            SelectObject(hdc, oldF);
        }
        return false;
    }

private:
    FaviconCache() = default;

    static std::wstring GetCacheDir() {
        wchar_t path[MAX_PATH]{};
        if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, path))) {
            std::wstring base = std::wstring(path) + L"\\NanamiBrowser";
            CreateDirectoryW(base.c_str(), nullptr);
            std::wstring dir = base + L"\\favicons";
            CreateDirectoryW(dir.c_str(), nullptr);
            return dir;
        }
        return L".";
    }

    static std::wstring CacheFileForHost(const std::wstring& host) {
        return GetCacheDir() + L"\\" + host + L".png";
    }

    static bool DownloadFaviconToFile(const std::wstring& host, const std::wstring& destPath) {
        std::wstring path = L"/s2/favicons?domain=" + host + L"&sz=64";
        HINTERNET hSession = WinHttpOpen(
            L"Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36",
            WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!hSession) return false;
        WinHttpSetTimeouts(hSession, 4000, 4000, 4000, 5000);

        HINTERNET hConnect = WinHttpConnect(hSession, L"www.google.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
        if (!hConnect) { WinHttpCloseHandle(hSession); return false; }

        HINTERNET hReq = WinHttpOpenRequest(hConnect, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
        if (!hReq) { WinHttpCloseHandle(hConnect); WinHttpCloseHandle(hSession); return false; }

        DWORD redir = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
        WinHttpSetOption(hReq, WINHTTP_OPTION_REDIRECT_POLICY, &redir, sizeof(redir));

        bool ok = WinHttpSendRequest(hReq, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
                  WinHttpReceiveResponse(hReq, nullptr);
        std::string bytes;
        if (ok) {
            DWORD status = 0, stSz = sizeof(status);
            WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &stSz, WINHTTP_NO_HEADER_INDEX);
            if (status >= 200 && status < 300) {
                char buf[8192];
                DWORD avail = 0;
                while (WinHttpQueryDataAvailable(hReq, &avail) && avail > 0) {
                    DWORD toRead = (avail > sizeof(buf)) ? static_cast<DWORD>(sizeof(buf)) : avail;
                    DWORD got = 0;
                    if (!WinHttpReadData(hReq, buf, toRead, &got) || got == 0) break;
                    if (bytes.size() + got > 256u * 1024u) { bytes.clear(); break; }
                    bytes.append(buf, got);
                }
            }
        }
        WinHttpCloseHandle(hReq);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);

        if (bytes.size() < 32) return false;
        std::ofstream ofs(destPath, std::ios::binary | std::ios::trunc);
        if (!ofs) return false;
        ofs.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        return ofs.good();
    }

    Gdiplus::Bitmap* GetOrQueue(const std::wstring& host, HWND notifyHwnd) {
        std::lock_guard<std::mutex> lock(m_mu);
        auto it = m_bitmaps.find(host);
        if (it != m_bitmaps.end()) {
            return it->second.get();
        }
        if (m_failed.count(host)) return nullptr;

        std::wstring filePath = CacheFileForHost(host);
        std::error_code ec;
        if (std::filesystem::exists(filePath, ec) && std::filesystem::file_size(filePath, ec) >= 32) {
            auto bmp = std::unique_ptr<Gdiplus::Bitmap>(Gdiplus::Bitmap::FromFile(filePath.c_str()));
            if (bmp && bmp->GetLastStatus() == Gdiplus::Ok) {
                Gdiplus::Bitmap* raw = bmp.get();
                m_bitmaps.emplace(host, std::move(bmp));
                return raw;
            }
            m_failed.insert(host);
            return nullptr;
        }

        if (m_inFlight.count(host)) return nullptr;
        m_inFlight.insert(host);
        std::thread([this, host, filePath, notifyHwnd]() {
            bool ok = DownloadFaviconToFile(host, filePath);
            {
                std::lock_guard<std::mutex> g(m_mu);
                m_inFlight.erase(host);
                if (!ok) m_failed.insert(host);
            }
            if (ok && notifyHwnd && IsWindow(notifyHwnd)) {
                InvalidateRect(notifyHwnd, nullptr, FALSE);
            }
        }).detach();
        return nullptr;
    }

    std::mutex m_mu;
    std::map<std::wstring, std::unique_ptr<Gdiplus::Bitmap>> m_bitmaps;
    std::set<std::wstring> m_inFlight;
    std::set<std::wstring> m_failed;
};

} // namespace nanami
