#include "extension_manager.h"

#include <shlobj.h>
#include <shobjidl.h>
#include <winhttp.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace {

std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int needed = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (needed <= 0) return {};
    std::wstring out(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), needed);
    return out;
}

std::string WideToUtf8(const std::wstring& s) {
    if (s.empty()) return {};
    int needed = WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string out(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), needed, nullptr, nullptr);
    return out;
}

std::wstring GetBaseDataDir() {
    wchar_t path[MAX_PATH]{};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, path))) {
        std::wstring dir = std::wstring(path) + L"\\NanamiBrowser";
        CreateDirectoryW(dir.c_str(), nullptr);
        return dir;
    }
    return L".";
}

std::wstring GetExtensionsMetaFilePath() {
    return GetBaseDataDir() + L"\\extensions_meta.tsv";
}

std::wstring TrimW(const std::wstring& s) {
    size_t a = 0;
    while (a < s.size() && (s[a] == L' ' || s[a] == L'\t' || s[a] == L'\r' || s[a] == L'\n')) ++a;
    size_t b = s.size();
    while (b > a && (s[b - 1] == L' ' || s[b - 1] == L'\t' || s[b - 1] == L'\r' || s[b - 1] == L'\n')) --b;
    return s.substr(a, b - a);
}

std::wstring SanitizeTsvField(const std::wstring& s) {
    std::wstring out;
    out.reserve(s.size());
    for (wchar_t c : s) {
        if (c == L'\t' || c == L'\r' || c == L'\n') out.push_back(L' ');
        else out.push_back(c);
    }
    return out;
}

bool IsValidChromeExtId(const std::wstring& s) {
    if (s.size() != 32) return false;
    for (wchar_t c : s) {
        wchar_t lc = (c >= L'A' && c <= L'Z') ? static_cast<wchar_t>(c - L'A' + L'a') : c;
        if (lc < L'a' || lc > L'p') return false;
    }
    return true;
}

std::wstring ToLowerW(std::wstring s) {
    for (wchar_t& c : s) {
        if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c - L'A' + L'a');
    }
    return s;
}

std::string ReadSmallFileUtf8(const fs::path& p, size_t maxBytes = 512 * 1024) {
    std::error_code ec;
    if (!fs::exists(p, ec) || !fs::is_regular_file(p, ec)) return {};
    std::ifstream ifs(p, std::ios::binary);
    if (!ifs) return {};
    std::string data;
    data.resize(maxBytes);
    ifs.read(data.data(), static_cast<std::streamsize>(maxBytes));
    data.resize(static_cast<size_t>(ifs.gcount()));
    // Strip UTF-8 BOM
    if (data.size() >= 3 && static_cast<unsigned char>(data[0]) == 0xEF &&
        static_cast<unsigned char>(data[1]) == 0xBB &&
        static_cast<unsigned char>(data[2]) == 0xBF) {
        data.erase(0, 3);
    }
    return data;
}

// Minimal JSON string value extractor (handles escaped quotes and \uXXXX / \n / \t)
bool ParseJsonStringAt(const std::string& json, size_t& pos, std::string& out) {
    if (pos >= json.size() || json[pos] != '"') return false;
    ++pos;
    out.clear();
    while (pos < json.size()) {
        char c = json[pos++];
        if (c == '"') return true;
        if (c == '\\' && pos < json.size()) {
            char esc = json[pos++];
            switch (esc) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'n': out.push_back(' '); break;
                case 'r': break;
                case 't': out.push_back(' '); break;
                case 'u':
                    if (pos + 4 <= json.size()) {
                        unsigned int cp = 0;
                        bool ok = true;
                        for (int k = 0; k < 4; ++k) {
                            char h = json[pos + k];
                            cp <<= 4;
                            if (h >= '0' && h <= '9') cp |= static_cast<unsigned int>(h - '0');
                            else if (h >= 'a' && h <= 'f') cp |= static_cast<unsigned int>(h - 'a' + 10);
                            else if (h >= 'A' && h <= 'F') cp |= static_cast<unsigned int>(h - 'A' + 10);
                            else { ok = false; break; }
                        }
                        if (ok) {
                            pos += 4;
                            if (cp < 0x80) {
                                out.push_back(static_cast<char>(cp));
                            } else if (cp < 0x800) {
                                out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
                                out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                            } else {
                                out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
                                out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
                                out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                            }
                        }
                    }
                    break;
                default:
                    out.push_back(esc);
                    break;
            }
        } else {
            out.push_back(c);
        }
    }
    return false;
}

void SkipJsonWs(const std::string& json, size_t& pos) {
    while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\t' || json[pos] == '\r' || json[pos] == '\n')) ++pos;
}

void SkipJsonValue(const std::string& json, size_t& pos) {
    SkipJsonWs(json, pos);
    if (pos >= json.size()) return;
    char c = json[pos];
    if (c == '"') {
        std::string tmp;
        ParseJsonStringAt(json, pos, tmp);
    } else if (c == '{' || c == '[') {
        char openC = c;
        char closeC = (c == '{') ? '}' : ']';
        int depth = 1;
        ++pos;
        while (pos < json.size() && depth > 0) {
            if (json[pos] == '"') {
                std::string tmp;
                ParseJsonStringAt(json, pos, tmp);
            } else {
                if (json[pos] == openC) ++depth;
                else if (json[pos] == closeC) --depth;
                ++pos;
            }
        }
    } else {
        while (pos < json.size() && json[pos] != ',' && json[pos] != '}' && json[pos] != ']') ++pos;
    }
}

// Extracts top-level string field from a JSON object substring
std::string ExtractTopLevelJsonString(const std::string& json, const std::string& targetKey) {
    size_t pos = 0;
    SkipJsonWs(json, pos);
    if (pos >= json.size() || json[pos] != '{') return {};
    ++pos;
    while (pos < json.size()) {
        SkipJsonWs(json, pos);
        if (pos >= json.size() || json[pos] == '}') break;
        if (json[pos] == ',') { ++pos; continue; }
        std::string key;
        if (!ParseJsonStringAt(json, pos, key)) break;
        SkipJsonWs(json, pos);
        if (pos >= json.size() || json[pos] != ':') break;
        ++pos;
        SkipJsonWs(json, pos);
        if (key == targetKey && pos < json.size() && json[pos] == '"') {
            std::string val;
            if (ParseJsonStringAt(json, pos, val)) return val;
            return {};
        }
        SkipJsonValue(json, pos);
    }
    return {};
}

// Extracts raw JSON object substring for a top-level key
std::string ExtractTopLevelJsonObject(const std::string& json, const std::string& targetKey) {
    size_t pos = 0;
    SkipJsonWs(json, pos);
    if (pos >= json.size() || json[pos] != '{') return {};
    ++pos;
    while (pos < json.size()) {
        SkipJsonWs(json, pos);
        if (pos >= json.size() || json[pos] == '}') break;
        if (json[pos] == ',') { ++pos; continue; }
        std::string key;
        if (!ParseJsonStringAt(json, pos, key)) break;
        SkipJsonWs(json, pos);
        if (pos >= json.size() || json[pos] != ':') break;
        ++pos;
        SkipJsonWs(json, pos);
        if (key == targetKey && pos < json.size() && json[pos] == '{') {
            size_t start = pos;
            SkipJsonValue(json, pos);
            return json.substr(start, pos - start);
        }
        SkipJsonValue(json, pos);
    }
    return {};
}

std::string ResolveLocaleMsg(const fs::path& folder, const std::string& defaultLocale, const std::string& rawVal) {
    if (rawVal.size() <= 8 || rawVal.rfind("__MSG_", 0) != 0 || rawVal.substr(rawVal.size() - 2) != "__") {
        return rawVal;
    }
    std::string msgKey = rawVal.substr(6, rawVal.size() - 8);
    std::vector<std::string> locales;
    if (!defaultLocale.empty()) locales.push_back(defaultLocale);
    locales.push_back("en");
    locales.push_back("en_US");
    locales.push_back("en_GB");
    for (const auto& loc : locales) {
        fs::path msgPath = folder / L"_locales" / Utf8ToWide(loc) / L"messages.json";
        std::string msgJson = ReadSmallFileUtf8(msgPath);
        if (msgJson.empty()) continue;
        // Case-insensitive search for key object in messages.json
        std::string obj = ExtractTopLevelJsonObject(msgJson, msgKey);
        if (obj.empty()) {
            // Try lowercase key
            std::string lowerKey = msgKey;
            for (char& c : lowerKey) {
                if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
            }
            obj = ExtractTopLevelJsonObject(msgJson, lowerKey);
        }
        if (!obj.empty()) {
            std::string resolved = ExtractTopLevelJsonString(obj, "message");
            if (!resolved.empty()) return resolved;
        }
    }
    return rawVal;
}

bool RunHiddenProcess(const std::wstring& cmdLine, DWORD timeoutMs = 45000) {
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    std::wstring mutableCmd = cmdLine;
    if (!CreateProcessW(nullptr, mutableCmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        return false;
    }
    DWORD waitRes = WaitForSingleObject(pi.hProcess, timeoutMs);
    DWORD exitCode = 1;
    if (waitRes == WAIT_OBJECT_0) {
        GetExitCodeProcess(pi.hProcess, &exitCode);
    } else {
        TerminateProcess(pi.hProcess, 1);
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return waitRes == WAIT_OBJECT_0 && exitCode == 0;
}

bool DownloadUrlBytes(const std::wstring& url, std::string& outBytes, std::wstring& outError) {
    URL_COMPONENTSW uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t hostBuf[256]{};
    wchar_t pathBuf[2048]{};
    uc.lpszHostName = hostBuf;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = pathBuf;
    uc.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(url.c_str(), static_cast<DWORD>(url.size()), 0, &uc)) {
        outError = L"Invalid Chrome Web Store URL.";
        return false;
    }

    HINTERNET hSession = WinHttpOpen(
        L"Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36",
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS,
        0
    );
    if (!hSession) {
        outError = L"Could not open network session.";
        return false;
    }
    WinHttpSetTimeouts(hSession, 15000, 15000, 30000, 60000);

    HINTERNET hConnect = WinHttpConnect(hSession, hostBuf, uc.nPort, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        outError = L"Could not connect to Chrome Web Store.";
        return false;
    }

    DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", pathBuf, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        outError = L"Could not create download request.";
        return false;
    }

    DWORD redirectPolicy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(hRequest, WINHTTP_OPTION_REDIRECT_POLICY, &redirectPolicy, sizeof(redirectPolicy));

    bool ok = WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
              WinHttpReceiveResponse(hRequest, nullptr);
    if (!ok) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        outError = L"Download from Chrome Web Store failed.";
        return false;
    }

    DWORD statusCode = 0;
    DWORD statusSize = sizeof(statusCode);
    WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusSize, WINHTTP_NO_HEADER_INDEX);
    if (statusCode == 204 || statusCode < 200 || statusCode >= 300) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        outError = L"Extension not available from Chrome Web Store (HTTP " + std::to_wstring(statusCode) + L").";
        return false;
    }

    outBytes.clear();
    constexpr size_t kMaxCrxBytes = 120u * 1024u * 1024u;
    char buf[16384];
    DWORD avail = 0;
    while (WinHttpQueryDataAvailable(hRequest, &avail) && avail > 0) {
        DWORD toRead = (avail > sizeof(buf)) ? static_cast<DWORD>(sizeof(buf)) : avail;
        DWORD got = 0;
        if (!WinHttpReadData(hRequest, buf, toRead, &got) || got == 0) break;
        if (outBytes.size() + got > kMaxCrxBytes) {
            WinHttpCloseHandle(hRequest);
            WinHttpCloseHandle(hConnect);
            WinHttpCloseHandle(hSession);
            outError = L"Extension package exceeds 120 MB limit.";
            return false;
        }
        outBytes.append(buf, got);
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);

    if (outBytes.size() < 16) {
        outError = L"Downloaded package was empty or invalid.";
        return false;
    }
    return true;
}

uint32_t ReadLE32(const unsigned char* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

bool StripCrxHeaderToZipOffset(const std::string& crxBytes, size_t& outZipOffset, std::wstring& outError) {
    if (crxBytes.size() < 16) {
        outError = L"Invalid CRX package.";
        return false;
    }
    const auto* b = reinterpret_cast<const unsigned char*>(crxBytes.data());
    // Direct ZIP archive?
    if (b[0] == 'P' && b[1] == 'K' && b[2] == 0x03 && b[3] == 0x04) {
        outZipOffset = 0;
        return true;
    }
    // CRX magic "Cr24"
    if (!(b[0] == 'C' && b[1] == 'r' && b[2] == '2' && b[3] == '4')) {
        outError = L"Chrome Web Store did not return a valid CRX package.";
        return false;
    }
    uint32_t ver = ReadLE32(b + 4);
    if (ver == 2) {
        uint32_t pubKeyLen = ReadLE32(b + 8);
        uint32_t sigLen = ReadLE32(b + 12);
        size_t off = 16ull + pubKeyLen + sigLen;
        if (off >= crxBytes.size()) {
            outError = L"Corrupted CRX2 header.";
            return false;
        }
        outZipOffset = off;
        return true;
    }
    if (ver == 3) {
        uint32_t hdrLen = ReadLE32(b + 8);
        size_t off = 12ull + hdrLen;
        if (off >= crxBytes.size()) {
            outError = L"Corrupted CRX3 header.";
            return false;
        }
        outZipOffset = off;
        return true;
    }
    outError = L"Unsupported CRX format version.";
    return false;
}

} // namespace

std::wstring GetManagedExtensionsDir() {
    std::wstring dir = GetBaseDataDir() + L"\\extensions";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir;
}

std::vector<ExtensionStoredRecord> LoadExtensionRecords() {
    std::vector<ExtensionStoredRecord> out;
    std::ifstream ifs(GetExtensionsMetaFilePath(), std::ios::binary);
    if (!ifs) return out;
    std::string line;
    while (std::getline(ifs, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        size_t t1 = line.find('\t');
        if (t1 == std::string::npos) continue;
        size_t t2 = line.find('\t', t1 + 1);
        if (t2 == std::string::npos) continue;
        ExtensionStoredRecord rec;
        rec.id = Utf8ToWide(line.substr(0, t1));
        rec.isUnpacked = (line.substr(t1 + 1, t2 - t1 - 1) == "1");
        rec.folderPath = Utf8ToWide(line.substr(t2 + 1));
        if (!rec.id.empty()) out.push_back(std::move(rec));
    }
    return out;
}

static void WriteExtensionRecords(const std::vector<ExtensionStoredRecord>& records) {
    std::ofstream ofs(GetExtensionsMetaFilePath(), std::ios::binary | std::ios::trunc);
    if (!ofs) return;
    for (const auto& r : records) {
        ofs << WideToUtf8(SanitizeTsvField(r.id)) << '\t'
            << (r.isUnpacked ? "1" : "0") << '\t'
            << WideToUtf8(SanitizeTsvField(r.folderPath)) << "\r\n";
    }
}

void SaveExtensionRecord(const std::wstring& id, bool isUnpacked, const std::wstring& folderPath) {
    auto recs = LoadExtensionRecords();
    bool updated = false;
    for (auto& r : recs) {
        if (r.id == id) {
            r.isUnpacked = isUnpacked;
            r.folderPath = folderPath;
            updated = true;
            break;
        }
    }
    if (!updated) {
        recs.push_back({ id, isUnpacked, folderPath });
    }
    WriteExtensionRecords(recs);
}

void RemoveExtensionRecord(const std::wstring& id) {
    auto recs = LoadExtensionRecords();
    recs.erase(std::remove_if(recs.begin(), recs.end(), [&](const ExtensionStoredRecord& r) {
        return r.id == id;
    }), recs.end());
    WriteExtensionRecords(recs);
}

std::wstring ExtractChromeStoreId(const std::wstring& input) {
    std::wstring s = TrimW(input);
    if (s.empty()) return {};
    if (IsValidChromeExtId(s)) return ToLowerW(s);

    // Strip query string and fragment
    size_t q = s.find_first_of(L"?#");
    if (q != std::wstring::npos) s = s.substr(0, q);

    // Scan path segments from the right for a 32-char Chrome extension ID
    size_t end = s.size();
    while (end > 0) {
        while (end > 0 && (s[end - 1] == L'/' || s[end - 1] == L'\\')) --end;
        size_t start = end;
        while (start > 0 && s[start - 1] != L'/' && s[start - 1] != L'\\') --start;
        if (end > start) {
            std::wstring seg = s.substr(start, end - start);
            if (IsValidChromeExtId(seg)) return ToLowerW(seg);
        }
        end = start;
    }
    return {};
}

bool FolderHasExtensionManifest(const std::wstring& folderPath) {
    if (folderPath.empty()) return false;
    std::error_code ec;
    return fs::exists(fs::path(folderPath) / L"manifest.json", ec);
}

bool FolderIsChromeTheme(const std::wstring& folderPath) {
    if (folderPath.empty()) return false;
    std::string json = ReadSmallFileUtf8(fs::path(folderPath) / L"manifest.json");
    if (json.empty()) return false;
    return !ExtractTopLevelJsonObject(json, "theme").empty();
}

std::wstring DetectChromeSpecificManifestFeatures(const std::wstring& folderPath) {
    if (folderPath.empty()) return {};
    std::string json = ReadSmallFileUtf8(fs::path(folderPath) / L"manifest.json");
    if (json.empty()) return {};

    std::vector<std::wstring> found;
    auto addFeat = [&](const wchar_t* label) {
        for (const auto& f : found) if (f == label) return;
        found.push_back(label);
    };

    if (!ExtractTopLevelJsonObject(json, "chrome_url_overrides").empty()) {
        addFeat(L"New Tab / URL overrides");
    }
    if (!ExtractTopLevelJsonObject(json, "chrome_settings_overrides").empty()) {
        addFeat(L"Homepage / Search overrides");
    }
    if (!ExtractTopLevelJsonObject(json, "side_panel").empty() ||
        json.find("\"sidePanel\"") != std::string::npos) {
        addFeat(L"Side Panel");
    }
    if (!ExtractTopLevelJsonObject(json, "omnibox").empty()) {
        addFeat(L"Omnibox");
    }
    if (json.find("\"tabGroups\"") != std::string::npos) {
        addFeat(L"Tab Groups");
    }
    if (json.find("\"bookmarks\"") != std::string::npos) {
        addFeat(L"Bookmarks");
    }

    std::wstring out;
    for (size_t i = 0; i < found.size(); ++i) {
        if (i > 0) out += L", ";
        out += found[i];
    }
    return out;
}

bool DownloadAndUnpackChromeStoreExtension(
    const std::wstring& storeId,
    std::wstring& outFolder,
    std::wstring& outError
) {
    std::wstring cleanId = ExtractChromeStoreId(storeId);
    if (cleanId.empty()) {
        outError = L"Please enter a valid Chrome Web Store URL or 32-character extension ID.";
        return false;
    }

    std::wstring url =
        L"https://clients2.google.com/service/update2/crx?response=redirect"
        L"&prodversion=131.0.6778.204&acceptformat=crx2,crx3"
        L"&x=id%3D" + cleanId + L"%26uc";

    std::string crxBytes;
    if (!DownloadUrlBytes(url, crxBytes, outError)) {
        return false;
    }

    size_t zipOffset = 0;
    if (!StripCrxHeaderToZipOffset(crxBytes, zipOffset, outError)) {
        return false;
    }

    std::wstring baseDir = GetManagedExtensionsDir();
    fs::path tmpZip = fs::path(baseDir) / (L"_tmp_" + cleanId + L".zip");
    fs::path targetDir = fs::path(baseDir) / cleanId;

    {
        std::ofstream ofs(tmpZip, std::ios::binary | std::ios::trunc);
        if (!ofs) {
            outError = L"Could not write temporary extension archive.";
            return false;
        }
        ofs.write(crxBytes.data() + zipOffset, static_cast<std::streamsize>(crxBytes.size() - zipOffset));
        if (!ofs) {
            outError = L"Failed writing extension archive to disk.";
            return false;
        }
    }

    std::error_code ec;
    fs::remove_all(targetDir, ec);
    fs::create_directories(targetDir, ec);

    // Prefer Windows built-in tar.exe (fast, native zip extraction); fall back to PowerShell Expand-Archive
    std::wstring tarCmd = L"tar.exe -xf \"" + tmpZip.wstring() + L"\" -C \"" + targetDir.wstring() + L"\"";
    bool extracted = RunHiddenProcess(tarCmd) && FolderHasExtensionManifest(targetDir.wstring());
    if (!extracted) {
        std::wstring psCmd =
            L"powershell.exe -NoProfile -ExecutionPolicy Bypass -Command \"Expand-Archive -LiteralPath '" +
            tmpZip.wstring() + L"' -DestinationPath '" + targetDir.wstring() + L"' -Force\"";
        extracted = RunHiddenProcess(psCmd) && FolderHasExtensionManifest(targetDir.wstring());
    }

    fs::remove(tmpZip, ec);

    if (!extracted) {
        fs::remove_all(targetDir, ec);
        outError = L"Could not extract extension package (manifest.json missing).";
        return false;
    }

    if (FolderIsChromeTheme(targetDir.wstring())) {
        fs::remove_all(targetDir, ec);
        outError = L"Chrome themes are not supported on Nanami Browser.";
        return false;
    }

    outFolder = targetDir.wstring();
    return true;
}

void EnrichExtensionFromManifest(const std::wstring& folderPath, ExtensionEntry& entry) {
    if (folderPath.empty()) return;
    fs::path folder(folderPath);
    std::string json = ReadSmallFileUtf8(folder / L"manifest.json");
    if (json.empty()) return;

    std::string defLoc = ExtractTopLevelJsonString(json, "default_locale");
    std::string name = ResolveLocaleMsg(folder, defLoc, ExtractTopLevelJsonString(json, "name"));
    std::string ver = ExtractTopLevelJsonString(json, "version");
    std::string desc = ResolveLocaleMsg(folder, defLoc, ExtractTopLevelJsonString(json, "description"));

    if (!name.empty() && (entry.name.empty() || entry.name.rfind(L"__MSG_", 0) == 0)) {
        entry.name = Utf8ToWide(name);
    }
    if (!ver.empty()) entry.version = Utf8ToWide(ver);
    if (!desc.empty()) entry.description = Utf8ToWide(desc);

    std::string actionObj = ExtractTopLevelJsonObject(json, "action");
    if (actionObj.empty()) actionObj = ExtractTopLevelJsonObject(json, "browser_action");
    if (actionObj.empty()) actionObj = ExtractTopLevelJsonObject(json, "page_action");
    if (!actionObj.empty()) {
        std::string popup = ExtractTopLevelJsonString(actionObj, "default_popup");
        if (!popup.empty()) entry.popupPage = Utf8ToWide(popup);
    }

    // Resolve extension icon path from manifest.json ("icons" or action "default_icon")
    auto tryResolveIconRel = [&](const std::string& rel) -> bool {
        if (rel.empty()) return false;
        std::wstring wrel = Utf8ToWide(rel);
        while (!wrel.empty() && (wrel.front() == L'/' || wrel.front() == L'\\')) wrel.erase(0, 1);
        for (auto& ch : wrel) if (ch == L'/') ch = L'\\';
        std::error_code ec;
        fs::path full = folder / wrel;
        if (fs::exists(full, ec) && fs::is_regular_file(full, ec)) {
            entry.iconPath = full.wstring();
            return true;
        }
        return false;
    };
    std::string iconsObj = ExtractTopLevelJsonObject(json, "icons");
    static const char* kIconSizes[] = { "48", "64", "32", "128", "96", "38", "24", "19", "16" };
    if (!iconsObj.empty()) {
        for (const char* sz : kIconSizes) {
            if (tryResolveIconRel(ExtractTopLevelJsonString(iconsObj, sz))) break;
        }
    }
    if (entry.iconPath.empty() && !actionObj.empty()) {
        std::string defIconStr = ExtractTopLevelJsonString(actionObj, "default_icon");
        if (!tryResolveIconRel(defIconStr)) {
            std::string defIconObj = ExtractTopLevelJsonObject(actionObj, "default_icon");
            if (!defIconObj.empty()) {
                for (const char* sz : kIconSizes) {
                    if (tryResolveIconRel(ExtractTopLevelJsonString(defIconObj, sz))) break;
                }
            }
        }
    }

    std::string optPage = ExtractTopLevelJsonString(json, "options_page");
    if (optPage.empty()) {
        std::string optObj = ExtractTopLevelJsonObject(json, "options_ui");
        if (!optObj.empty()) optPage = ExtractTopLevelJsonString(optObj, "page");
    }
    if (!optPage.empty()) entry.optionsPage = Utf8ToWide(optPage);
}

void DeleteManagedExtensionFolder(const std::wstring& folderPath) {
    if (folderPath.empty()) return;
    std::error_code ec;
    fs::path managedRoot = fs::weakly_canonical(fs::path(GetManagedExtensionsDir()), ec);
    fs::path target = fs::weakly_canonical(fs::path(folderPath), ec);
    if (ec || managedRoot.empty() || target.empty()) return;

    std::wstring rootLower = ToLowerW(managedRoot.wstring());
    std::wstring targetLower = ToLowerW(target.wstring());
    if (!rootLower.empty() && rootLower.back() != L'\\') rootLower.push_back(L'\\');
    if (targetLower.rfind(rootLower, 0) == 0 && targetLower.size() > rootLower.size()) {
        fs::remove_all(target, ec);
    }
}

std::wstring PickExtensionFolderDialog(HWND owner) {
    std::wstring result;
    IFileOpenDialog* dlg = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg))) && dlg) {
        DWORD opts = 0;
        if (SUCCEEDED(dlg->GetOptions(&opts))) {
            dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
        }
        dlg->SetTitle(L"Load unpacked extension (select folder with manifest.json)");
        if (SUCCEEDED(dlg->Show(owner))) {
            IShellItem* item = nullptr;
            if (SUCCEEDED(dlg->GetResult(&item)) && item) {
                PWSTR pathPtr = nullptr;
                if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &pathPtr)) && pathPtr) {
                    result = pathPtr;
                    CoTaskMemFree(pathPtr);
                }
                item->Release();
            }
        }
        dlg->Release();
    }
    return result;
}
