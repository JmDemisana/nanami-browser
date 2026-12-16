#include "browser_store.h"
#include "core_bridge.h"

#include <windows.h>
#include <shlobj.h>
#include <winhttp.h>
#include <wincrypt.h>

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>

namespace {

const UserAgentPreset kUserAgentPresets[] = {
    { L"Nanami Browser", L"Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/136.0.0.0 Safari/537.36 NanamiBrowser/0.2" },
    { L"Google Chrome", L"Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/136.0.0.0 Safari/537.36" },
    { L"Safari", L"Mozilla/5.0 (Macintosh; Intel Mac OS X 14_7) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.0 Safari/605.1.15" },
    { L"Microsoft Edge", L"Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/136.0.0.0 Safari/537.36 Edg/136.0.0.0" },
    { L"Mozilla Firefox", L"Mozilla/5.0 (Windows NT 10.0; Win64; x64; rv:138.0) Gecko/20100101 Firefox/138.0" },
    { L"Samsung Browser", L"Mozilla/5.0 (Linux; Android 15; SM-A556E) AppleWebKit/537.36 (KHTML, like Gecko) SamsungBrowser/27.0 Chrome/130.0.0.0 Mobile Safari/537.36" }
};

struct FilterSource {
    const wchar_t* filename;
    const wchar_t* host;
    const wchar_t* path;
};

const FilterSource kOfficialFilterSources[] = {
    { L"peter_lowe.txt", L"pgl.yoyo.org", L"/adservers/serverlist.php?hostformat=adblockplus&showintro=0&mimetype=plaintext" },
    { L"ublock_filters.txt", L"raw.githubusercontent.com", L"/uBlockOrigin/uAssets/master/filters/filters.txt" },
    { L"easylist.txt", L"easylist.to", L"/easylist/easylist.txt" },
    { L"easyprivacy.txt", L"easylist.to", L"/easylist/easyprivacy.txt" }
};

std::wstring EnsureSubdir(const std::wstring& sub) {
    std::wstring root = GetAppDataRoot();
    CreateDirectoryW(root.c_str(), nullptr);
    if (sub.empty()) return root;
    std::wstring full = root + L"\\" + sub;
    CreateDirectoryW(full.c_str(), nullptr);
    return full;
}

std::wstring SettingsIniPath() {
    return EnsureSubdir(L"") + L"\\settings.ini";
}

std::wstring PausedFilePath() {
    return EnsureSubdir(L"") + L"\\paused_domains.txt";
}

std::wstring HistoryFilePath() {
    return EnsureSubdir(L"") + L"\\history.tsv";
}

std::wstring SanitizeTsv(std::wstring s) {
    for (auto& ch : s) {
        if (ch == L'\t' || ch == L'\r' || ch == L'\n') ch = L' ';
    }
    return s;
}

std::wstring CurrentTimeLabel() {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    wchar_t buf[32]{};
    swprintf_s(buf, L"%02u:%02u", st.wHour, st.wMinute);
    return buf;
}

bool DownloadHttpsToFile(const wchar_t* host, const wchar_t* path, const std::wstring& outPath) {
    HINTERNET hSession = WinHttpOpen(L"NanamiBrowser/0.2", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return false;

    WinHttpSetTimeouts(hSession, 8000, 8000, 12000, 15000);
    HINTERNET hConnect = WinHttpConnect(hSession, host, INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        return false;
    }

    HINTERNET hRequest = WinHttpOpenRequest(
        hConnect, L"GET", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE
    );
    bool ok = false;
    if (hRequest) {
        if (WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
            WinHttpReceiveResponse(hRequest, nullptr)) {
            DWORD statusCode = 0;
            DWORD statusSize = sizeof(statusCode);
            WinHttpQueryHeaders(
                hRequest,
                WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                WINHTTP_HEADER_NAME_BY_INDEX,
                &statusCode,
                &statusSize,
                WINHTTP_NO_HEADER_INDEX
            );

            if (statusCode >= 200 && statusCode < 300) {
                std::string body;
                body.reserve(256 * 1024);
                DWORD avail = 0;
                while (WinHttpQueryDataAvailable(hRequest, &avail) && avail > 0) {
                    std::vector<char> chunk(avail);
                    DWORD read = 0;
                    if (!WinHttpReadData(hRequest, chunk.data(), avail, &read) || read == 0) break;
                    body.append(chunk.data(), read);
                    if (body.size() > 16 * 1024 * 1024) break;
                }
                if (!body.empty()) {
                    std::ofstream ofs(outPath, std::ios::binary | std::ios::trunc);
                    if (ofs) {
                        ofs.write(body.data(), static_cast<std::streamsize>(body.size()));
                        ok = ofs.good();
                    }
                }
            }
        }
        WinHttpCloseHandle(hRequest);
    }

    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return ok;
}

} // namespace

int GetUserAgentPresetCount() {
    return static_cast<int>(sizeof(kUserAgentPresets) / sizeof(kUserAgentPresets[0]));
}

const UserAgentPreset& GetUserAgentPreset(int index) {
    int count = GetUserAgentPresetCount();
    if (index < 0 || index >= count) index = 0;
    return kUserAgentPresets[index];
}

std::wstring GetAppDataRoot() {
    PWSTR localAppData = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &localAppData))) {
        std::wstring path(localAppData);
        CoTaskMemFree(localAppData);
        path += L"\\NanamiBrowser";
        return path;
    }
    return L"NanamiBrowserData";
}

int LoadUserAgentPresetIndex() {
    int val = GetPrivateProfileIntW(L"Browser", L"UserAgentPreset", 0, SettingsIniPath().c_str());
    if (val < 0 || val >= GetUserAgentPresetCount()) val = 0;
    return val;
}

void SaveUserAgentPresetIndex(int index) {
    if (index < 0 || index >= GetUserAgentPresetCount()) index = 0;
    std::wstring s = std::to_wstring(index);
    WritePrivateProfileStringW(L"Browser", L"UserAgentPreset", s.c_str(), SettingsIniPath().c_str());
}

bool LoadLanSyncEnabled() {
    return GetPrivateProfileIntW(L"Sync", L"LanEnabled", 1, SettingsIniPath().c_str()) != 0;
}

void SaveLanSyncEnabled(bool enabled) {
    WritePrivateProfileStringW(L"Sync", L"LanEnabled", enabled ? L"1" : L"0", SettingsIniPath().c_str());
}

void LoadPausedDomainsIntoCore(const CoreBridge& core) {
    std::ifstream ifs(PausedFilePath());
    if (!ifs) return;
    std::string line;
    while (std::getline(ifs, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (!line.empty()) {
            core.AdblockSetSitePaused(Utf8ToWide(line), true);
        }
    }
}

void SavePausedDomainToggle(const std::wstring& host, bool paused) {
    std::string target = WideToUtf8(host);
    for (auto& c : target) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    if (target.empty()) return;

    std::set<std::string> domains;
    {
        std::ifstream ifs(PausedFilePath());
        std::string line;
        while (std::getline(ifs, line)) {
            while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
            if (!line.empty()) domains.insert(line);
        }
    }
    if (paused) domains.insert(target);
    else domains.erase(target);

    std::ofstream ofs(PausedFilePath(), std::ios::trunc);
    for (const auto& d : domains) {
        ofs << d << "\n";
    }
}

void RecordHistoryVisit(const std::wstring& title, const std::wstring& url) {
    if (url.empty() || url == L"about:blank" || url.rfind(L"data:", 0) == 0) return;

    std::wstring cleanTitle = SanitizeTsv(title.empty() ? url : title);
    std::wstring cleanUrl = SanitizeTsv(url);
    std::wstring now = CurrentTimeLabel();

    std::vector<HistoryEntry> existing = LoadHistoryEntries(200);
    std::vector<HistoryEntry> updated;
    updated.reserve(existing.size() + 1);
    updated.push_back({ cleanTitle, cleanUrl, now });

    for (const auto& item : existing) {
        if (item.url == cleanUrl) continue;
        updated.push_back(item);
        if (updated.size() >= 200) break;
    }

    std::ofstream ofs(HistoryFilePath(), std::ios::binary | std::ios::trunc);
    for (const auto& item : updated) {
        std::string line = WideToUtf8(item.timeLabel) + "\t" + WideToUtf8(item.title) + "\t" + WideToUtf8(item.url) + "\n";
        ofs.write(line.data(), static_cast<std::streamsize>(line.size()));
    }
}

std::vector<HistoryEntry> LoadHistoryEntries(size_t maxCount) {
    std::vector<HistoryEntry> out;
    std::ifstream ifs(HistoryFilePath(), std::ios::binary);
    if (!ifs) return out;

    std::string line;
    while (std::getline(ifs, line) && out.size() < maxCount) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t t1 = line.find('\t');
        if (t1 == std::string::npos) continue;
        size_t t2 = line.find('\t', t1 + 1);
        if (t2 == std::string::npos) continue;

        HistoryEntry e;
        e.timeLabel = Utf8ToWide(std::string_view(line).substr(0, t1));
        e.title = Utf8ToWide(std::string_view(line).substr(t1 + 1, t2 - t1 - 1));
        e.url = Utf8ToWide(std::string_view(line).substr(t2 + 1));
        if (!e.url.empty()) out.push_back(std::move(e));
    }
    return out;
}

void ClearHistoryEntries() {
    DeleteFileW(HistoryFilePath().c_str());
}

bool HasCachedFilterFiles() {
    std::wstring dir = EnsureSubdir(L"filters");
    for (const auto& src : kOfficialFilterSources) {
        std::wstring file = dir + L"\\" + src.filename;
        if (GetFileAttributesW(file.c_str()) != INVALID_FILE_ATTRIBUTES) {
            return true;
        }
    }
    return false;
}

int LoadCachedFiltersIntoCore(const CoreBridge& core) {
    std::wstring dir = EnsureSubdir(L"filters");
    int total = core.AdblockLoadText("", true); // resets to built-in starter filters
    for (const auto& src : kOfficialFilterSources) {
        std::wstring file = dir + L"\\" + src.filename;
        std::ifstream ifs(file, std::ios::binary);
        if (!ifs) continue;
        std::ostringstream oss;
        oss << ifs.rdbuf();
        std::string content = oss.str();
        if (!content.empty()) {
            total = core.AdblockLoadText(content, false);
        }
    }
    return total;
}

int DownloadAndReloadOfficialFilters(const CoreBridge& core) {
    std::wstring dir = EnsureSubdir(L"filters");
    for (const auto& src : kOfficialFilterSources) {
        std::wstring outFile = dir + L"\\" + src.filename;
        DownloadHttpsToFile(src.host, src.path, outFile);
    }
    return LoadCachedFiltersIntoCore(core);
}

namespace {

std::wstring VaultFilePath() {
    return EnsureSubdir(L"") + L"\\vault.dat";
}

std::vector<std::string> ParseCsvLine(const std::string& line) {
    std::vector<std::string> fields;
    std::string cur;
    bool inQuotes = false;
    for (size_t i = 0; i < line.size(); ++i) {
        char c = line[i];
        if (inQuotes) {
            if (c == '"') {
                if (i + 1 < line.size() && line[i + 1] == '"') {
                    cur.push_back('"');
                    ++i;
                } else {
                    inQuotes = false;
                }
            } else {
                cur.push_back(c);
            }
        } else {
            if (c == '"') {
                inQuotes = true;
            } else if (c == ',') {
                fields.push_back(cur);
                cur.clear();
            } else if (c != '\r') {
                cur.push_back(c);
            }
        }
    }
    fields.push_back(cur);
    return fields;
}

} // namespace

std::vector<SavedCredential> LoadSavedCredentials() {
    std::vector<SavedCredential> out;
    std::ifstream ifs(VaultFilePath(), std::ios::binary);
    if (!ifs) return out;
    std::string enc((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    if (enc.empty()) return out;

    DATA_BLOB inBlob{};
    inBlob.pbData = reinterpret_cast<BYTE*>(enc.data());
    inBlob.cbData = static_cast<DWORD>(enc.size());
    DATA_BLOB outBlob{};

    if (!CryptUnprotectData(&inBlob, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &outBlob)) {
        return out;
    }

    std::string plain(reinterpret_cast<const char*>(outBlob.pbData), outBlob.cbData);
    SecureZeroMemory(outBlob.pbData, outBlob.cbData);
    LocalFree(outBlob.pbData);

    std::istringstream iss(plain);
    std::string line;
    while (std::getline(iss, line)) {
        if (line.empty()) continue;
        size_t t1 = line.find('\t');
        if (t1 == std::string::npos) continue;
        size_t t2 = line.find('\t', t1 + 1);
        if (t2 == std::string::npos) continue;
        size_t t3 = line.find('\t', t2 + 1);
        if (t3 == std::string::npos) continue;

        SavedCredential c;
        c.siteName = Utf8ToWide(std::string_view(line).substr(0, t1));
        c.url = Utf8ToWide(std::string_view(line).substr(t1 + 1, t2 - t1 - 1));
        c.username = Utf8ToWide(std::string_view(line).substr(t2 + 1, t3 - t2 - 1));
        c.password = Utf8ToWide(std::string_view(line).substr(t3 + 1));
        out.push_back(std::move(c));
    }
    return out;
}

bool SaveAllCredentials(const std::vector<SavedCredential>& creds) {
    std::string plain;
    for (const auto& c : creds) {
        plain += WideToUtf8(SanitizeTsv(c.siteName)) + "\t" +
                 WideToUtf8(SanitizeTsv(c.url)) + "\t" +
                 WideToUtf8(SanitizeTsv(c.username)) + "\t" +
                 WideToUtf8(SanitizeTsv(c.password)) + "\n";
    }

    DATA_BLOB inBlob{};
    inBlob.pbData = reinterpret_cast<BYTE*>(plain.data());
    inBlob.cbData = static_cast<DWORD>(plain.size());
    DATA_BLOB outBlob{};

    if (!CryptProtectData(&inBlob, L"NanamiBrowserVault", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &outBlob)) {
        return false;
    }

    std::ofstream ofs(VaultFilePath(), std::ios::binary | std::ios::trunc);
    bool ok = false;
    if (ofs) {
        ofs.write(reinterpret_cast<const char*>(outBlob.pbData), static_cast<std::streamsize>(outBlob.cbData));
        ok = ofs.good();
    }
    LocalFree(outBlob.pbData);
    return ok;
}

int ImportCredentialsFromCsv(const std::wstring& csvPath) {
    std::ifstream ifs(csvPath, std::ios::binary);
    if (!ifs) return 0;

    std::vector<SavedCredential> creds = LoadSavedCredentials();
    std::string headerLine;
    if (!std::getline(ifs, headerLine)) return 0;
    // Strip UTF-8 BOM if present
    if (headerLine.size() >= 3 && static_cast<unsigned char>(headerLine[0]) == 0xEF &&
        static_cast<unsigned char>(headerLine[1]) == 0xBB && static_cast<unsigned char>(headerLine[2]) == 0xBF) {
        headerLine.erase(0, 3);
    }

    auto headers = ParseCsvLine(headerLine);
    int idxName = 0, idxUrl = 1, idxUser = 2, idxPass = 3;
    for (size_t i = 0; i < headers.size(); ++i) {
        std::string h = headers[i];
        for (auto& ch : h) ch = static_cast<char>(tolower(static_cast<unsigned char>(ch)));
        if (h == "name" || h == "title") idxName = static_cast<int>(i);
        else if (h == "url" || h == "origin" || h == "website") idxUrl = static_cast<int>(i);
        else if (h == "username" || h == "login" || h == "email") idxUser = static_cast<int>(i);
        else if (h == "password") idxPass = static_cast<int>(i);
    }

    int added = 0;
    std::string line;
    while (std::getline(ifs, line)) {
        if (line.empty()) continue;
        auto cols = ParseCsvLine(line);
        auto getCol = [&](int idx) -> std::wstring {
            if (idx < 0 || static_cast<size_t>(idx) >= cols.size()) return {};
            return Utf8ToWide(cols[static_cast<size_t>(idx)]);
        };
        SavedCredential c;
        c.siteName = getCol(idxName);
        c.url = getCol(idxUrl);
        c.username = getCol(idxUser);
        c.password = getCol(idxPass);
        if (c.url.empty() && c.siteName.empty()) continue;
        if (c.password.empty()) continue;
        if (c.siteName.empty()) c.siteName = c.url;

        bool dup = false;
        for (auto& existing : creds) {
            if (existing.url == c.url && existing.username == c.username) {
                existing.password = c.password;
                dup = true;
                break;
            }
        }
        if (!dup) {
            creds.push_back(std::move(c));
            ++added;
        }
    }

    SaveAllCredentials(creds);
    return added;
}
