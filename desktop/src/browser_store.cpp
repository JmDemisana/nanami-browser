#include "browser_store.h"
#include "build_info.h"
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

const wchar_t* kDevicePresetNames[] = {
    L"My PC (Windows)",
    L"Generic PC (Linux)",
    L"Apple Mac (macOS)",
    L"Apple iPhone (iOS)",
    L"Android Phone"
};

const wchar_t* kBrowserPresetNames[] = {
    L"Nanami Browser",
    L"Google Chrome",
    L"Safari",
    L"Microsoft Edge",
    L"Mozilla Firefox",
    L"Samsung Browser"
};

struct FilterSource {
    const wchar_t* filename;
    const wchar_t* host;
    const wchar_t* path;
};

const FilterSource kOfficialFilterSources[] = {
    { L"peter_lowe.txt", L"pgl.yoyo.org", L"/adservers/serverlist.php?hostformat=adblockplus&showintro=0&mimetype=plaintext" },
    { L"ublock_filters.txt", L"raw.githubusercontent.com", L"/uBlockOrigin/uAssets/master/filters/filters.txt" },
    { L"ublock_filters_general.txt", L"raw.githubusercontent.com", L"/uBlockOrigin/uAssets/master/filters/filters-general.txt" },
    { L"ublock_quick_fixes.txt", L"raw.githubusercontent.com", L"/uBlockOrigin/uAssets/master/filters/quick-fixes.txt" },
    { L"ublock_badware.txt", L"raw.githubusercontent.com", L"/uBlockOrigin/uAssets/master/filters/badware.txt" },
    { L"ublock_privacy.txt", L"raw.githubusercontent.com", L"/uBlockOrigin/uAssets/master/filters/privacy.txt" },
    { L"easylist.txt", L"easylist.to", L"/easylist/easylist.txt" },
    { L"easyprivacy.txt", L"easylist.to", L"/easylist/easyprivacy.txt" },
    { L"adguard_base.txt", L"filters.adtidy.org", L"/extension/ublock/filters/2.txt" },
    { L"hagezi_light.txt", L"raw.githubusercontent.com", L"/hagezi/dns-blocklists/main/adblock/light.txt" }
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

int GetDevicePresetCount() {
    return static_cast<int>(sizeof(kDevicePresetNames) / sizeof(kDevicePresetNames[0]));
}

const wchar_t* GetDevicePresetName(int index) {
    int count = GetDevicePresetCount();
    if (index < 0 || index >= count) index = 0;
    return kDevicePresetNames[index];
}

int GetBrowserPresetCount() {
    return static_cast<int>(sizeof(kBrowserPresetNames) / sizeof(kBrowserPresetNames[0]));
}

const wchar_t* GetBrowserPresetName(int index) {
    int count = GetBrowserPresetCount();
    if (index < 0 || index >= count) index = 0;
    return kBrowserPresetNames[index];
}

std::wstring ComposeUserAgent(int deviceIndex, int browserIndex) {
    if (deviceIndex < 0 || deviceIndex >= GetDevicePresetCount()) deviceIndex = 0;
    if (browserIndex < 0 || browserIndex >= GetBrowserPresetCount()) browserIndex = 0;

    bool isMobile = (deviceIndex == 3 || deviceIndex == 4);
    std::wstring osToken;
    switch (deviceIndex) {
        case 0: osToken = L"Windows NT 10.0; Win64; x64"; break;
        case 1: osToken = L"X11; Linux x86_64"; break;
        case 2: osToken = L"Macintosh; Intel Mac OS X 14_7"; break;
        case 3: osToken = L"iPhone; CPU iPhone OS 18_0 like Mac OS X"; break;
        case 4: osToken = L"Linux; Android 15; SM-A556E"; break;
        default: osToken = L"Windows NT 10.0; Win64; x64"; break;
    }

    std::wstring mob = isMobile ? L"Mobile " : L"";
    switch (browserIndex) {
        case 0: // Nanami Browser
            return L"Mozilla/5.0 (" + osToken + L") AppleWebKit/537.36 (KHTML, like Gecko) Chrome/136.0.0.0 " + mob + L"Safari/537.36 NanamiBrowser/0.2";
        case 1: // Google Chrome
            return L"Mozilla/5.0 (" + osToken + L") AppleWebKit/537.36 (KHTML, like Gecko) Chrome/136.0.0.0 " + mob + L"Safari/537.36";
        case 2: // Safari
            return L"Mozilla/5.0 (" + osToken + L") AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.0 " + (isMobile ? L"Mobile/15E148 " : L"") + L"Safari/605.1.15";
        case 3: // Microsoft Edge
            return L"Mozilla/5.0 (" + osToken + L") AppleWebKit/537.36 (KHTML, like Gecko) Chrome/136.0.0.0 " + mob + L"Safari/537.36 " + (deviceIndex == 4 ? L"EdgA/136.0.0.0" : (deviceIndex == 3 ? L"EdgiOS/136.0.0.0" : L"Edg/136.0.0.0"));
        case 4: // Mozilla Firefox
            if (deviceIndex == 3) {
                return L"Mozilla/5.0 (" + osToken + L") AppleWebKit/605.1.15 (KHTML, like Gecko) FxiOS/138.0 Mobile/15E148 Safari/605.1.15";
            }
            if (deviceIndex == 4) {
                return L"Mozilla/5.0 (Android 15; Mobile; rv:138.0) Gecko/138.0 Firefox/138.0";
            }
            return L"Mozilla/5.0 (" + osToken + L"; rv:138.0) Gecko/20100101 Firefox/138.0";
        case 5: // Samsung Browser
            return L"Mozilla/5.0 (" + osToken + L") AppleWebKit/537.36 (KHTML, like Gecko) SamsungBrowser/27.0 Chrome/130.0.0.0 " + mob + L"Safari/537.36";
        default:
            return L"Mozilla/5.0 (" + osToken + L") AppleWebKit/537.36 (KHTML, like Gecko) Chrome/136.0.0.0 " + mob + L"Safari/537.36 NanamiBrowser/0.2";
    }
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

int LoadDevicePresetIndex() {
    int val = GetPrivateProfileIntW(L"Browser", L"DevicePreset", 0, SettingsIniPath().c_str());
    if (val < 0 || val >= GetDevicePresetCount()) val = 0;
    return val;
}

void SaveDevicePresetIndex(int index) {
    if (index < 0 || index >= GetDevicePresetCount()) index = 0;
    std::wstring s = std::to_wstring(index);
    WritePrivateProfileStringW(L"Browser", L"DevicePreset", s.c_str(), SettingsIniPath().c_str());
}

int LoadBrowserPresetIndex() {
    int val = GetPrivateProfileIntW(L"Browser", L"BrowserPreset", 0, SettingsIniPath().c_str());
    if (val < 0 || val >= GetBrowserPresetCount()) val = 0;
    return val;
}

void SaveBrowserPresetIndex(int index) {
    if (index < 0 || index >= GetBrowserPresetCount()) index = 0;
    std::wstring s = std::to_wstring(index);
    WritePrivateProfileStringW(L"Browser", L"BrowserPreset", s.c_str(), SettingsIniPath().c_str());
}

bool LoadLanSyncEnabled() {
    return GetPrivateProfileIntW(L"Sync", L"LanEnabled", 1, SettingsIniPath().c_str()) != 0;
}

void SaveLanSyncEnabled(bool enabled) {
    WritePrivateProfileStringW(L"Sync", L"LanEnabled", enabled ? L"1" : L"0", SettingsIniPath().c_str());
}

bool LoadYouTubeAdblockEnabled() {
    return GetPrivateProfileIntW(L"Adblock", L"YouTubeAds", 1, SettingsIniPath().c_str()) != 0;
}

void SaveYouTubeAdblockEnabled(bool enabled) {
    WritePrivateProfileStringW(L"Adblock", L"YouTubeAds", enabled ? L"1" : L"0", SettingsIniPath().c_str());
}

bool LoadAntiAdblockStealthEnabled() {
    return GetPrivateProfileIntW(L"Adblock", L"AntiAdblockStealth", 1, SettingsIniPath().c_str()) != 0;
}

void SaveAntiAdblockStealthEnabled(bool enabled) {
    WritePrivateProfileStringW(L"Adblock", L"AntiAdblockStealth", enabled ? L"1" : L"0", SettingsIniPath().c_str());
}

bool LoadSkipTimersEnabled() {
    return GetPrivateProfileIntW(L"Adblock", L"SkipTimers", 0, SettingsIniPath().c_str()) != 0;
}

void SaveSkipTimersEnabled(bool enabled) {
    WritePrivateProfileStringW(L"Adblock", L"SkipTimers", enabled ? L"1" : L"0", SettingsIniPath().c_str());
}

bool LoadSeedTorrentsOnWifiEnabled() {
    return GetPrivateProfileIntW(L"Downloads", L"SeedTorrentsOnWifi", 0, SettingsIniPath().c_str()) != 0;
}

void SaveSeedTorrentsOnWifiEnabled(bool enabled) {
    WritePrivateProfileStringW(L"Downloads", L"SeedTorrentsOnWifi", enabled ? L"1" : L"0", SettingsIniPath().c_str());
}

bool LoadSingleNodeDownloadEnabled() {
    return GetPrivateProfileIntW(L"Downloads", L"SingleNodeDownload", 0, SettingsIniPath().c_str()) != 0;
}

void SaveSingleNodeDownloadEnabled(bool enabled) {
    WritePrivateProfileStringW(L"Downloads", L"SingleNodeDownload", enabled ? L"1" : L"0", SettingsIniPath().c_str());
}

bool LoadAskDownloadLocation() {
    return GetPrivateProfileIntW(L"Downloads", L"AskLocation", 0, SettingsIniPath().c_str()) != 0;
}

void SaveAskDownloadLocation(bool enabled) {
    WritePrivateProfileStringW(L"Downloads", L"AskLocation", enabled ? L"1" : L"0", SettingsIniPath().c_str());
}

std::wstring LoadCustomDownloadsFolder() {
    wchar_t buf[MAX_PATH * 2]{};
    DWORD n = GetPrivateProfileStringW(L"Downloads", L"CustomFolder", L"", buf, MAX_PATH * 2, SettingsIniPath().c_str());
    if (n == 0) return {};
    std::wstring s(buf, n);
    while (!s.empty() && (s.back() == L'\\' || s.back() == L'/')) {
        if (s.size() == 3 && s[1] == L':') break; // keep drive root like D:\
        s.pop_back();
    }
    return s;
}

void SaveCustomDownloadsFolder(const std::wstring& folderPath) {
    WritePrivateProfileStringW(
        L"Downloads",
        L"CustomFolder",
        folderPath.empty() ? nullptr : folderPath.c_str(),
        SettingsIniPath().c_str()
    );
}

bool LoadAlwaysFocusEnabled() {
    return GetPrivateProfileIntW(L"Browser", L"AlwaysInFocus", 0, SettingsIniPath().c_str()) != 0;
}

void SaveAlwaysFocusEnabled(bool enabled) {
    WritePrivateProfileStringW(L"Browser", L"AlwaysInFocus", enabled ? L"1" : L"0", SettingsIniPath().c_str());
}

bool LoadGlobalSpotlightEnabled() {
    return GetPrivateProfileIntW(L"Browser", L"GlobalSpotlight", 0, SettingsIniPath().c_str()) != 0;
}

void SaveGlobalSpotlightEnabled(bool enabled) {
    WritePrivateProfileStringW(L"Browser", L"GlobalSpotlight", enabled ? L"1" : L"0", SettingsIniPath().c_str());
}

bool LoadAdaptiveSiteSearchEnabled() {
    return GetPrivateProfileIntW(L"Browser", L"AdaptiveSiteSearch", 1, SettingsIniPath().c_str()) != 0;
}

void SaveAdaptiveSiteSearchEnabled(bool enabled) {
    WritePrivateProfileStringW(L"Browser", L"AdaptiveSiteSearch", enabled ? L"1" : L"0", SettingsIniPath().c_str());
}

void SetGlobalSpotlightStartupRegistered(bool enable) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_SET_VALUE, &hKey) != ERROR_SUCCESS || !hKey) {
        return;
    }
    if (enable) {
        wchar_t exePath[MAX_PATH]{};
        DWORD len = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        if (len > 0 && len < MAX_PATH) {
            std::wstring val = std::wstring(L"\"") + exePath + L"\" --spotlight-daemon";
            RegSetValueExW(
                hKey,
                L"NanamiSpotlight",
                0,
                REG_SZ,
                reinterpret_cast<const BYTE*>(val.c_str()),
                static_cast<DWORD>((val.size() + 1) * sizeof(wchar_t))
            );
        }
    } else {
        RegDeleteValueW(hKey, L"NanamiSpotlight");
    }
    RegCloseKey(hKey);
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
        if (GetFileAttributesW(file.c_str()) == INVALID_FILE_ATTRIBUTES) {
            return false;
        }
    }
    return true;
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

static std::string EscapeCsvFieldUtf8(const std::string& s) {
    bool needQuote = false;
    for (char ch : s) {
        if (ch == ',' || ch == '"' || ch == '\r' || ch == '\n') {
            needQuote = true;
            break;
        }
    }
    if (!needQuote) return s;
    std::string out;
    out.reserve(s.size() + 4);
    out.push_back('"');
    for (char ch : s) {
        if (ch == '"') out.push_back('"');
        out.push_back(ch);
    }
    out.push_back('"');
    return out;
}

int ExportCredentialsToCsv(const std::wstring& csvPath) {
    auto creds = LoadSavedCredentials();
    std::ofstream ofs(csvPath, std::ios::binary | std::ios::trunc);
    if (!ofs) return -1;
    ofs << "name,url,username,password\r\n";
    int count = 0;
    for (const auto& c : creds) {
        ofs << EscapeCsvFieldUtf8(WideToUtf8(c.siteName)) << ","
            << EscapeCsvFieldUtf8(WideToUtf8(c.url)) << ","
            << EscapeCsvFieldUtf8(WideToUtf8(c.username)) << ","
            << EscapeCsvFieldUtf8(WideToUtf8(c.password)) << "\r\n";
        ++count;
    }
    return count;
}

std::wstring ExtractRegistrableDomain(const std::wstring& urlOrHost) {
    std::wstring s = urlOrHost;
    for (auto& ch : s) ch = static_cast<wchar_t>(towlower(ch));
    size_t scheme = s.find(L"://");
    if (scheme != std::wstring::npos) s = s.substr(scheme + 3);
    size_t slash = s.find_first_of(L"/?#");
    if (slash != std::wstring::npos) s = s.substr(0, slash);
    size_t at = s.rfind(L'@');
    if (at != std::wstring::npos) s = s.substr(at + 1);
    // Preserve bracketed IPv6 literals cleanly (e.g. [::1]:8080 -> [::1])
    if (!s.empty() && s.front() == L'[') {
        size_t closeB = s.find(L']');
        if (closeB != std::wstring::npos) return s.substr(0, closeB + 1);
    }
    size_t colon = s.find(L':');
    if (colon != std::wstring::npos) s = s.substr(0, colon);
    while (!s.empty() && s.back() == L'.') s.pop_back();
    if (s.rfind(L"www.", 0) == 0) s.erase(0, 4);

    // Split by '.' and take registrable eTLD+1 (handling common two-part public suffixes)
    std::vector<std::wstring> parts;
    size_t pos = 0;
    while (pos < s.size()) {
        size_t dot = s.find(L'.', pos);
        if (dot == std::wstring::npos) {
            parts.push_back(s.substr(pos));
            break;
        }
        parts.push_back(s.substr(pos, dot - pos));
        pos = dot + 1;
    }
    if (parts.size() <= 2) return s;
    // Never truncate IPv4 addresses like 192.168.1.1 -> "1.1"
    if (parts.size() == 4) {
        bool allNumeric = true;
        for (const auto& p : parts) {
            if (p.empty() || p.size() > 3) { allNumeric = false; break; }
            for (wchar_t c : p) {
                if (c < L'0' || c > L'9') { allNumeric = false; break; }
            }
            if (!allNumeric) break;
        }
        if (allNumeric) return s;
    }

    const std::wstring& last = parts[parts.size() - 1];
    const std::wstring& secondLast = parts[parts.size() - 2];
    bool multiTld = (last.size() == 2) &&
        (secondLast == L"co" || secondLast == L"com" || secondLast == L"org" ||
         secondLast == L"net" || secondLast == L"edu" || secondLast == L"gov" ||
         secondLast == L"ac" || secondLast == L"ne" || secondLast == L"or");
    if (multiTld && parts.size() >= 3) {
        return parts[parts.size() - 3] + L"." + secondLast + L"." + last;
    }
    return secondLast + L"." + last;
}

bool CredentialMatchesPageUrl(const SavedCredential& cred, const std::wstring& pageUrl) {
    if (pageUrl.empty()) return false;
    std::wstring pageDom = ExtractRegistrableDomain(pageUrl);
    if (pageDom.empty()) return false;
    std::wstring credDom = ExtractRegistrableDomain(cred.url.empty() ? cred.siteName : cred.url);
    if (!credDom.empty() && credDom == pageDom) return true;
    std::wstring siteDom = ExtractRegistrableDomain(cred.siteName);
    return !siteDom.empty() && siteDom == pageDom;
}

std::wstring SerializeCredentialsToTsv(const std::vector<SavedCredential>& creds) {
    std::wstring out;
    out.reserve(creds.size() * 96);
    for (const auto& c : creds) {
        if (c.password.empty()) continue;
        out += SanitizeTsv(c.siteName);
        out += L'\t';
        out += SanitizeTsv(c.url);
        out += L'\t';
        out += SanitizeTsv(c.username);
        out += L'\t';
        out += SanitizeTsv(c.password);
        out += L'\n';
    }
    return out;
}

int MergeMissingCredentialsFromTsv(const std::wstring& tsv, int* outSkipped) {
    auto lowerStr = [](std::wstring s) {
        for (auto& ch : s) ch = static_cast<wchar_t>(towlower(ch));
        return s;
    };

    std::vector<SavedCredential> creds = LoadSavedCredentials();
    std::set<std::wstring> existingKeys;
    for (const auto& c : creds) {
        if (c.password.empty()) continue;
        std::wstring dom = ExtractRegistrableDomain(c.url.empty() ? c.siteName : c.url);
        existingKeys.insert(dom + L"\t" + lowerStr(c.username));
    }

    int added = 0;
    int skipped = 0;
    std::wistringstream iss(tsv);
    std::wstring line;
    while (std::getline(iss, line)) {
        while (!line.empty() && (line.back() == L'\r' || line.back() == L'\n')) line.pop_back();
        if (line.empty()) continue;
        size_t t1 = line.find(L'\t');
        if (t1 == std::wstring::npos) continue;
        size_t t2 = line.find(L'\t', t1 + 1);
        if (t2 == std::wstring::npos) continue;
        size_t t3 = line.find(L'\t', t2 + 1);
        if (t3 == std::wstring::npos) continue;

        SavedCredential c;
        c.siteName = line.substr(0, t1);
        c.url = line.substr(t1 + 1, t2 - t1 - 1);
        c.username = line.substr(t2 + 1, t3 - t2 - 1);
        c.password = line.substr(t3 + 1);
        if (c.password.empty() || (c.url.empty() && c.siteName.empty())) continue;
        if (c.siteName.empty()) c.siteName = ExtractRegistrableDomain(c.url);

        std::wstring dom = ExtractRegistrableDomain(c.url.empty() ? c.siteName : c.url);
        std::wstring key = dom + L"\t" + lowerStr(c.username);
        if (existingKeys.count(key) > 0) {
            ++skipped;
            continue;
        }
        existingKeys.insert(key);
        creds.push_back(std::move(c));
        ++added;
    }

    if (added > 0) {
        SaveAllCredentials(creds);
    }
    if (outSkipped) *outSkipped = skipped;
    return added;
}

bool UpsertCredential(const SavedCredential& cred, bool* outWasUpdate) {
    if (outWasUpdate) *outWasUpdate = false;
    if (cred.password.empty() || (cred.url.empty() && cred.siteName.empty())) return false;

    auto lowerStr = [](std::wstring s) {
        for (auto& ch : s) ch = static_cast<wchar_t>(towlower(ch));
        return s;
    };

    std::vector<SavedCredential> creds = LoadSavedCredentials();
    std::wstring targetDom = ExtractRegistrableDomain(cred.url.empty() ? cred.siteName : cred.url);
    std::wstring targetUser = lowerStr(cred.username);

    for (auto& existing : creds) {
        std::wstring exDom = ExtractRegistrableDomain(existing.url.empty() ? existing.siteName : existing.url);
        if (exDom == targetDom && lowerStr(existing.username) == targetUser) {
            if (existing.password == cred.password) {
                return false; // Already identical
            }
            existing.password = cred.password;
            if (!cred.url.empty()) existing.url = cred.url;
            if (!cred.siteName.empty()) existing.siteName = cred.siteName;
            SaveAllCredentials(creds);
            if (outWasUpdate) *outWasUpdate = true;
            return true;
        }
    }

    SavedCredential copy = cred;
    if (copy.siteName.empty()) copy.siteName = targetDom;
    creds.insert(creds.begin(), std::move(copy));
    SaveAllCredentials(creds);
    return true;
}

namespace {

std::string UrlEncodeUtf8(const std::string& s) {
    static const char kHex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(s.size() * 3);
    for (unsigned char c : s) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(kHex[c >> 4]);
            out.push_back(kHex[c & 0x0F]);
        }
    }
    return out;
}

// Parses translated text fragments from Google Translate's `[[["translated","orig",...],...],...]` JSON array
std::string ExtractTranslatedSegments(const std::string& json) {
    std::string result;
    if (json.size() < 4 || json[0] != '[' || json[1] != '[') return result;

    size_t i = 1; // at inner array `[`
    if (json[i] != '[') return result;
    ++i;

    while (i < json.size()) {
        while (i < json.size() && (json[i] == ' ' || json[i] == ',' || json[i] == '\n' || json[i] == '\r')) ++i;
        if (i >= json.size() || json[i] == ']') break;
        if (json[i] != '[') break;
        ++i;

        // First string element inside segment array is the translated text
        while (i < json.size() && json[i] != '"' && json[i] != ']') ++i;
        if (i < json.size() && json[i] == '"') {
            ++i;
            while (i < json.size()) {
                char c = json[i++];
                if (c == '"') break;
                if (c == '\\' && i < json.size()) {
                    char esc = json[i++];
                    if (esc == 'n') result.push_back('\n');
                    else if (esc == 'r') {}
                    else if (esc == 't') result.push_back('\t');
                    else if (esc == '"' || esc == '\\' || esc == '/') result.push_back(esc);
                    else if (esc == 'u' && i + 4 <= json.size()) {
                        unsigned int cp = 0;
                        for (int k = 0; k < 4; ++k) {
                            char h = json[i + k];
                            cp <<= 4;
                            if (h >= '0' && h <= '9') cp |= static_cast<unsigned int>(h - '0');
                            else if (h >= 'a' && h <= 'f') cp |= static_cast<unsigned int>(h - 'a' + 10);
                            else if (h >= 'A' && h <= 'F') cp |= static_cast<unsigned int>(h - 'A' + 10);
                        }
                        i += 4;
                        if (cp < 0x80) {
                            result.push_back(static_cast<char>(cp));
                        } else if (cp < 0x800) {
                            result.push_back(static_cast<char>(0xC0 | (cp >> 6)));
                            result.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                        } else {
                            result.push_back(static_cast<char>(0xE0 | (cp >> 12)));
                            result.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
                            result.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                        }
                    }
                } else {
                    result.push_back(c);
                }
            }
        }

        // Skip rest of this segment `[...]`
        int depth = 1;
        bool inStr = false;
        while (i < json.size() && depth > 0) {
            char c = json[i++];
            if (inStr) {
                if (c == '\\' && i < json.size()) ++i;
                else if (c == '"') inStr = false;
            } else {
                if (c == '"') inStr = true;
                else if (c == '[') ++depth;
                else if (c == ']') --depth;
            }
        }
    }
    return result;
}

} // namespace

std::wstring TranslateTextToLanguage(const std::wstring& inputText, const std::wstring& targetLang) {
    if (inputText.empty()) return {};
    std::string utf8 = WideToUtf8(inputText);
    std::string encoded = UrlEncodeUtf8(utf8);
    std::wstring tl = targetLang.empty() ? L"en" : targetLang;
    std::wstring path = L"/translate_a/single?client=gtx&sl=auto&tl=" + tl + L"&dt=t&q=" + Utf8ToWide(encoded);

    HINTERNET hSession = WinHttpOpen(L"NanamiBrowser/0.2", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return inputText;

    WinHttpSetTimeouts(hSession, 6000, 6000, 10000, 10000);
    HINTERNET hConnect = WinHttpConnect(hSession, L"translate.googleapis.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        return inputText;
    }

    HINTERNET hRequest = WinHttpOpenRequest(
        hConnect, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE
    );
    std::string body;
    if (hRequest) {
        if (WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
            WinHttpReceiveResponse(hRequest, nullptr)) {
            DWORD avail = 0;
            while (WinHttpQueryDataAvailable(hRequest, &avail) && avail > 0) {
                std::vector<char> chunk(avail);
                DWORD read = 0;
                if (!WinHttpReadData(hRequest, chunk.data(), avail, &read) || read == 0) break;
                body.append(chunk.data(), read);
                if (body.size() > 512 * 1024) break;
            }
        }
        WinHttpCloseHandle(hRequest);
    }
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);

    std::string translated = ExtractTranslatedSegments(body);
    if (translated.empty()) return inputText;
    return Utf8ToWide(translated);
}

std::wstring TranslateTextToEnglish(const std::wstring& inputText) {
    return TranslateTextToLanguage(inputText, L"en");
}

std::wstring LoadTranslateTargetLang() {
    wchar_t buf[32]{};
    GetPrivateProfileStringW(L"Translate", L"TargetLang", L"en", buf, 32, SettingsIniPath().c_str());
    return buf[0] ? std::wstring(buf) : L"en";
}

void SaveTranslateTargetLang(const std::wstring& lang) {
    WritePrivateProfileStringW(L"Translate", L"TargetLang", lang.empty() ? L"en" : lang.c_str(), SettingsIniPath().c_str());
}

bool IsAutoTranslateSite(const std::wstring& host) {
    if (host.empty()) return false;
    std::string target = WideToUtf8(host);
    for (auto& c : target) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    std::ifstream ifs(EnsureSubdir(L"") + L"\\auto_translate_sites.txt");
    if (!ifs) return false;
    std::string line;
    while (std::getline(ifs, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line == target) return true;
    }
    return false;
}

void SetAutoTranslateSite(const std::wstring& host, bool enabled) {
    if (host.empty()) return;
    std::string target = WideToUtf8(host);
    for (auto& c : target) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    std::wstring path = EnsureSubdir(L"") + L"\\auto_translate_sites.txt";
    std::set<std::string> domains;
    {
        std::ifstream ifs(path);
        std::string line;
        while (std::getline(ifs, line)) {
            while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
            if (!line.empty()) domains.insert(line);
        }
    }
    if (enabled) domains.insert(target);
    else domains.erase(target);
    std::ofstream ofs(path, std::ios::trunc);
    for (const auto& d : domains) ofs << d << "\n";
}

namespace {

std::wstring BookmarksFilePath() {
    return EnsureSubdir(L"") + L"\\bookmarks.tsv";
}

std::wstring ToLowerW(std::wstring s) {
    for (auto& c : s) c = static_cast<wchar_t>(towlower(c));
    return s;
}

} // namespace

bool LoadAgentBridgeEnabled() {
    return GetPrivateProfileIntW(L"Bridge", L"AntigravityEnabled", 1, SettingsIniPath().c_str()) != 0;
}

void SaveAgentBridgeEnabled(bool enabled) {
    WritePrivateProfileStringW(L"Bridge", L"AntigravityEnabled", enabled ? L"1" : L"0", SettingsIniPath().c_str());
}

bool LoadSidebarOnRight() {
    return GetPrivateProfileIntW(L"Browser", L"SidebarRight", 0, SettingsIniPath().c_str()) != 0;
}

void SaveSidebarOnRight(bool onRight) {
    WritePrivateProfileStringW(L"Browser", L"SidebarRight", onRight ? L"1" : L"0", SettingsIniPath().c_str());
}

bool LoadOsAutofillEnabled() {
    return GetPrivateProfileIntW(L"Browser", L"AutofillModeOs", 0, SettingsIniPath().c_str()) != 0;
}

void SaveOsAutofillEnabled(bool enabled) {
    WritePrivateProfileStringW(L"Browser", L"AutofillModeOs", enabled ? L"1" : L"0", SettingsIniPath().c_str());
}

namespace {

std::wstring SearchEnginesFilePath() {
    return EnsureSubdir(L"") + L"\\search_engines.tsv";
}

std::wstring TrimSearchW(std::wstring s) {
    while (!s.empty() && iswspace(s.front())) s.erase(s.begin());
    while (!s.empty() && iswspace(s.back())) s.pop_back();
    return s;
}

} // namespace

std::vector<SearchEngineEntry> LoadSearchEngines() {
    std::vector<SearchEngineEntry> out;
    // Built-in defaults: ONLY Bing and Google
    out.push_back({ L"bing", L"Bing", L"https://www.bing.com/search?q=%s", L"bing", true });
    out.push_back({ L"google", L"Google", L"https://www.google.com/search?q=%s", L"google", true });

    std::ifstream ifs(SearchEnginesFilePath(), std::ios::binary);
    if (!ifs) return out;
    std::string line;
    while (std::getline(ifs, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
        if (line.empty()) continue;
        size_t t1 = line.find('\t');
        if (t1 == std::string::npos) continue;
        size_t t2 = line.find('\t', t1 + 1);
        if (t2 == std::string::npos) continue;
        size_t t3 = line.find('\t', t2 + 1);
        std::wstring id = TrimSearchW(Utf8ToWide(std::string_view(line).substr(0, t1)));
        std::wstring name = TrimSearchW(Utf8ToWide(std::string_view(line).substr(t1 + 1, t2 - t1 - 1)));
        std::wstring tpl = TrimSearchW(Utf8ToWide(
            t3 == std::string::npos
                ? std::string_view(line).substr(t2 + 1)
                : std::string_view(line).substr(t2 + 1, t3 - t2 - 1)
        ));
        std::wstring ac = (t3 == std::string::npos)
            ? L"bing"
            : ToLowerW(TrimSearchW(Utf8ToWide(std::string_view(line).substr(t3 + 1))));
        if (ac != L"google") ac = L"bing";
        if (id.empty() || id == L"bing" || id == L"google" || name.empty() || tpl.empty()) continue;
        out.push_back({ id, name, tpl, ac, false });
    }
    return out;
}

std::wstring LoadActiveSearchEngineId() {
    wchar_t buf[128]{};
    GetPrivateProfileStringW(L"Search", L"ActiveEngine", L"bing", buf, 128, SettingsIniPath().c_str());
    return buf[0] ? std::wstring(buf) : L"bing";
}

void SaveActiveSearchEngineId(const std::wstring& id) {
    WritePrivateProfileStringW(L"Search", L"ActiveEngine", id.empty() ? L"bing" : id.c_str(), SettingsIniPath().c_str());
}

SearchEngineEntry GetActiveSearchEngine() {
    auto all = LoadSearchEngines();
    std::wstring activeId = LoadActiveSearchEngineId();
    for (const auto& e : all) {
        if (e.id == activeId) return e;
    }
    return all.front();
}

std::wstring AddCustomSearchEngine(const std::wstring& rawName, const std::wstring& rawUrlTemplate, const std::wstring& autocompleteSource) {
    std::wstring name = TrimSearchW(SanitizeTsv(rawName));
    std::wstring tpl = TrimSearchW(SanitizeTsv(rawUrlTemplate));
    if (name.empty() || tpl.empty()) return {};
    std::wstring low = ToLowerW(tpl);
    if (low.rfind(L"http://", 0) != 0 && low.rfind(L"https://", 0) != 0) {
        tpl = L"https://" + tpl;
    }
    if (tpl.find(L'.') == std::wstring::npos && tpl.find(L"localhost") == std::wstring::npos) {
        return {};
    }
    std::wstring ac = (ToLowerW(autocompleteSource) == L"google") ? L"google" : L"bing";

    std::wstring id = L"custom_" + std::to_wstring(GetTickCount64());
    auto all = LoadSearchEngines();
    std::ofstream ofs(SearchEnginesFilePath(), std::ios::binary | std::ios::trunc);
    if (!ofs) return {};
    for (const auto& e : all) {
        if (e.isBuiltIn) continue;
        ofs << WideToUtf8(SanitizeTsv(e.id)) << "\t"
            << WideToUtf8(SanitizeTsv(e.name)) << "\t"
            << WideToUtf8(SanitizeTsv(e.urlTemplate)) << "\t"
            << WideToUtf8(e.autocompleteSource == L"google" ? L"google" : L"bing") << "\n";
    }
    ofs << WideToUtf8(id) << "\t" << WideToUtf8(name) << "\t" << WideToUtf8(tpl) << "\t" << WideToUtf8(ac) << "\n";
    return id;
}

bool UpdateCustomSearchEngineAutocomplete(const std::wstring& id, const std::wstring& autocompleteSource) {
    if (id.empty() || id == L"bing" || id == L"google") return false;
    std::wstring ac = (ToLowerW(autocompleteSource) == L"google") ? L"google" : L"bing";
    auto all = LoadSearchEngines();
    bool updated = false;
    std::ofstream ofs(SearchEnginesFilePath(), std::ios::binary | std::ios::trunc);
    if (!ofs) return false;
    for (auto& e : all) {
        if (e.isBuiltIn) continue;
        if (e.id == id) {
            e.autocompleteSource = ac;
            updated = true;
        }
        ofs << WideToUtf8(SanitizeTsv(e.id)) << "\t"
            << WideToUtf8(SanitizeTsv(e.name)) << "\t"
            << WideToUtf8(SanitizeTsv(e.urlTemplate)) << "\t"
            << WideToUtf8(e.autocompleteSource == L"google" ? L"google" : L"bing") << "\n";
    }
    return updated;
}

bool DeleteCustomSearchEngine(const std::wstring& id) {
    if (id.empty() || id == L"bing" || id == L"google") return false;
    auto all = LoadSearchEngines();
    bool removed = false;
    std::ofstream ofs(SearchEnginesFilePath(), std::ios::binary | std::ios::trunc);
    if (!ofs) return false;
    for (const auto& e : all) {
        if (e.isBuiltIn) continue;
        if (e.id == id) {
            removed = true;
            continue;
        }
        ofs << WideToUtf8(SanitizeTsv(e.id)) << "\t"
            << WideToUtf8(SanitizeTsv(e.name)) << "\t"
            << WideToUtf8(SanitizeTsv(e.urlTemplate)) << "\t"
            << WideToUtf8(e.autocompleteSource == L"google" ? L"google" : L"bing") << "\n";
    }
    if (removed && LoadActiveSearchEngineId() == id) {
        SaveActiveSearchEngineId(L"bing");
    }
    return removed;
}

bool InstallAntigravitySkillForUser() {
    PWSTR profileDir = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_Profile, 0, nullptr, &profileDir)) || !profileDir) {
        return false;
    }
    std::wstring home(profileDir);
    CoTaskMemFree(profileDir);

    static const char kSkillMd[] =
        "---\n"
        "name: nanami-browser\n"
        "description: >-\n"
        "  Control live Nanami Browser windows on Windows: summon/focus/close/resize windows,\n"
        "  navigate, read/click/fill via JS, screenshot, inspect and change settings, history,\n"
        "  bookmarks, downloads/torrents, dynamic search, and userscripts via its local bridge.\n"
        "---\n\n"
        "# Nanami Browser Local Control Skill\n\n"
        "Use this skill whenever the user asks you to inspect or control **Nanami Browser** on Windows.\n\n"
        "## How to Connect\n"
        "1. At least one Nanami Browser window must be open with **Settings -> Allow Antigravity control** turned on.\n"
        "2. Active window metadata lives in `$env:LOCALAPPDATA\\NanamiBrowser\\bridge.json`; every open window (including background windows) has `$env:LOCALAPPDATA\\NanamiBrowser\\bridges\\win-<pid>.json` (`127.0.0.1:47292..47390`).\n"
        "3. Send requests to `http://127.0.0.1:<port>/<endpoint>` with header `X-Nanami-Token: <token>` (never send a browser `Origin` header).\n\n"
        "## PowerShell Quick Pattern\n"
        "```powershell\n"
        "$b = Get-Content \"$env:LOCALAPPDATA\\NanamiBrowser\\bridge.json\" | ConvertFrom-Json\n"
        "$h = @{ 'X-Nanami-Token' = $b.token }\n"
        "Invoke-RestMethod -Uri \"http://127.0.0.1:$($b.port)/windows\" -Headers $h\n"
        "Invoke-RestMethod -Uri \"http://127.0.0.1:$($b.port)/status\" -Headers $h\n"
        "Invoke-RestMethod -Method Post -Uri \"http://127.0.0.1:$($b.port)/window/new\" -Headers $h -Body '{\"url\":\"https://example.com\"}'\n"
        "Invoke-RestMethod -Uri \"http://127.0.0.1:$($b.port)/settings\" -Headers $h\n"
        "Invoke-RestMethod -Method Post -Uri \"http://127.0.0.1:$($b.port)/settings\" -Headers $h -Body '{\"skipTimers\":true,\"sidebarOnRight\":false}'\n"
        "Invoke-RestMethod -Uri \"http://127.0.0.1:$($b.port)/history?limit=50\" -Headers $h\n"
        "```\n\n"
        "## Available Endpoints\n"
        "### Windows\n"
        "- `GET /windows` - list all live Nanami Browser windows (pid, port, focused, title, url)\n"
        "- `POST /window/new` - summon a new visible window (`\"https://...\"`, `{\"url\":\"...\"}`, or empty for Start Page); returns `pid`\n"
        "- `POST /window/focus` - bring target window to foreground and focus its WebView\n"
        "- `POST /window/close` - cleanly close target window\n"
        "- `POST /window/bounds` - set `x`, `y`, `width`, `height`, `state` (`normal|maximized|minimized`), `fullscreen` (bool), or `zoom` (0.25..5.0)\n"
        "### Page & Navigation\n"
        "- `GET /status` - url, title, pid, loading, canGoBack/Forward, blockedOnPage, bounds, zoomFactor, shieldPaused, translated, activeDownloads\n"
        "- `POST /navigate` - open URL or search query (raw text or `{\"url\":\"...\"}`)\n"
        "- `POST /back`, `POST /forward`, `POST /reload`, `POST /home`\n"
        "- `POST /eval` - run JavaScript in the active page (raw JS body)\n"
        "- `GET /screenshot` - capture PNG to `%LOCALAPPDATA%\\NanamiBrowser\\last_capture.png`\n"
        "- `POST /find` - `{\"query\":\"...\"}`, `{\"action\":\"next|prev|clear\"}`\n"
        "### Settings, Search & Shield\n"
        "- `GET /settings` - read all browser settings, presets, Shield toggles, translate state, search engines, dynamic search config, and LAN peers\n"
        "- `POST /settings` - update any subset of settings JSON (`mobileSite`, `devicePresetIndex`, `browserPresetIndex`, `sidebarOnRight`, `alwaysFocus`, `globalSpotlight`, `adaptiveSiteSearch`, `useOsAutofill`, `lanSync`, `seedTorrentsOnNonMetered`, `youtubeAdblock`, `antiAdblockStealth`, `skipTimers`, `siteShieldPaused`, `host`, `translateTargetLang`, `pageTranslated`, `autoTranslateSite`, `activeSearchEngineId`, optional `reload`: false)\n"
        "- `POST /search-engines` - `{\"action\":\"add|delete|select\", ...}`\n"
        "- `POST /dynamic-search` - `{\"action\":\"enable|disable|learn|forget|ignore|unignore\",\"host\":\"...\",\"name\":\"...\",\"urlTemplate\":\"...\"}`\n"
        "- `POST /shield/update-filters` - refresh official uBlock/EasyList filter lists\n"
        "- `GET /scripts`, `POST /scripts/toggle` (`{\"id\":\"...\",\"enabled\":true|false}`)\n"
        "### History, Bookmarks & Downloads\n"
        "- `GET /history?limit=100&q=filter` - read browsing history + current window session back/forward stack\n"
        "- `POST /history/clear` - clear saved browsing history\n"
        "- `GET /bookmarks?limit=200&q=filter`, `POST /bookmarks` (`{\"action\":\"add|delete\",\"title\":\"...\",\"url\":\"...\"}`)\n"
        "- `GET /downloads` - inspect active/recent HTTP, YouTube, and BitTorrent downloads\n"
        "- `POST /downloads/start` - start HTTP (`url`), YouTube (`youtubeUrl`, `format`), or BitTorrent (`torrent`)\n"
        "- `POST /downloads/action` - `{\"action\":\"pause|resume|cancel|retry|remove|clear_finished\",\"id\":123}`\n\n"
        "## Safety & Boundaries\n"
        "- Passwords/vault credentials and cookies are never exposed over the bridge.\n"
        "- Only act on pages and settings requested by the user.\n"
        "- Never bypass CAPTCHAs, bot checks, or login/payment gates; ask the user to complete them directly.\n"
        "- To open a new window, ALWAYS use `POST /window/new` on an existing bridge instead of launching `NanamiBrowser.exe` from a sandboxed shell.\n";

    const wchar_t* roots[] = {
        L"\\.agents\\skills\\nanami-browser",
        L"\\.gemini\\antigravity\\skills\\nanami-browser"
    };

    bool anyOk = false;
    for (const wchar_t* rel : roots) {
        std::wstring full = home + rel;
        // Create each directory segment
        for (size_t pos = home.size() + 1; pos <= full.size(); ++pos) {
            if (pos == full.size() || full[pos] == L'\\') {
                std::wstring part = full.substr(0, pos);
                CreateDirectoryW(part.c_str(), nullptr);
            }
        }
        std::wstring filePath = full + L"\\SKILL.md";
        std::ofstream ofs(filePath, std::ios::binary | std::ios::trunc);
        if (ofs) {
            ofs.write(kSkillMd, sizeof(kSkillMd) - 1);
            if (ofs.good()) anyOk = true;
        }
    }
    return anyOk;
}

std::vector<BookmarkEntry> LoadBookmarkEntries(size_t maxCount) {
    std::vector<BookmarkEntry> out;
    std::ifstream ifs(BookmarksFilePath(), std::ios::binary);
    if (!ifs) return out;
    std::string line;
    while (std::getline(ifs, line) && out.size() < maxCount) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t tab = line.find('\t');
        if (tab == std::string::npos) continue;
        BookmarkEntry b;
        b.title = Utf8ToWide(std::string_view(line).substr(0, tab));
        b.url = Utf8ToWide(std::string_view(line).substr(tab + 1));
        if (!b.url.empty()) out.push_back(std::move(b));
    }
    return out;
}

bool AddBookmarkEntry(const std::wstring& title, const std::wstring& url) {
    auto cleanField = [](std::wstring s) {
        for (auto& ch : s) {
            if (ch == L'\t' || ch == L'\r' || ch == L'\n') ch = L' ';
        }
        while (!s.empty() && iswspace(s.front())) s.erase(s.begin());
        while (!s.empty() && iswspace(s.back())) s.pop_back();
        return s;
    };
    std::wstring cleanUrl = cleanField(url);
    if (cleanUrl.empty()) return false;
    std::wstring cleanTitle = cleanField(title);
    if (cleanTitle.empty()) cleanTitle = cleanUrl;

    auto existing = LoadBookmarkEntries(500);
    std::vector<BookmarkEntry> updated;
    updated.reserve(existing.size() + 1);
    updated.push_back({ cleanTitle, cleanUrl });
    for (const auto& item : existing) {
        if (item.url == cleanUrl) continue;
        updated.push_back(item);
        if (updated.size() >= 500) break;
    }

    std::ofstream ofs(BookmarksFilePath(), std::ios::binary | std::ios::trunc);
    if (!ofs) return false;
    for (const auto& item : updated) {
        std::string line = WideToUtf8(item.title) + "\t" + WideToUtf8(item.url) + "\n";
        ofs.write(line.data(), static_cast<std::streamsize>(line.size()));
    }
    return ofs.good();
}

bool DeleteBookmarkEntry(const std::wstring& url) {
    std::wstring target = url;
    while (!target.empty() && iswspace(target.front())) target.erase(target.begin());
    while (!target.empty() && iswspace(target.back())) target.pop_back();
    if (target.empty()) return false;

    auto existing = LoadBookmarkEntries(500);
    std::vector<BookmarkEntry> kept;
    bool removed = false;
    for (const auto& item : existing) {
        if (item.url == target) {
            removed = true;
            continue;
        }
        kept.push_back(item);
    }
    if (!removed) return false;

    std::ofstream ofs(BookmarksFilePath(), std::ios::binary | std::ios::trunc);
    if (!ofs) return false;
    for (const auto& item : kept) {
        std::string line = WideToUtf8(item.title) + "\t" + WideToUtf8(item.url) + "\n";
        ofs.write(line.data(), static_cast<std::streamsize>(line.size()));
    }
    return ofs.good();
}

static std::wstring StripHostFromUrlForAuto(const std::wstring& url) {
    std::wstring s = ToLowerW(url);
    size_t scheme = s.find(L"://");
    if (scheme != std::wstring::npos) s = s.substr(scheme + 3);
    size_t slash = s.find_first_of(L"/?#");
    if (slash != std::wstring::npos) s = s.substr(0, slash);
    size_t colon = s.find(L':');
    if (colon != std::wstring::npos) s = s.substr(0, colon);
    if (s.rfind(L"www.", 0) == 0) s.erase(0, 4);
    else if (s.rfind(L"m.", 0) == 0) s.erase(0, 2);
    return s;
}

static std::string UrlDecodeUtf8(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); ++i) {
        if (in[i] == '+') {
            out.push_back(' ');
        } else if (in[i] == '%' && i + 2 < in.size()) {
            auto hexVal = [](char ch) -> int {
                if (ch >= '0' && ch <= '9') return ch - '0';
                if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
                if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
                return -1;
            };
            int hi = hexVal(in[i + 1]);
            int lo = hexVal(in[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out.push_back(static_cast<char>((hi << 4) | lo));
                i += 2;
                continue;
            }
            out.push_back(in[i]);
        } else {
            out.push_back(in[i]);
        }
    }
    return out;
}

std::wstring ExtractSearchQueryFromUrl(const std::wstring& url, const SiteSearchContext* siteSearch) {
    if (url.empty()) return {};
    std::wstring low = ToLowerW(url);
    size_t qPos = url.find(L'?');
    if (qPos == std::wstring::npos) return {};
    std::wstring host = StripHostFromUrlForAuto(url);
    bool isBing = (host == L"bing.com" || host.ends_with(L".bing.com")) &&
        (low.find(L"/search") != std::wstring::npos ||
         low.find(L"/images") != std::wstring::npos ||
         low.find(L"/videos") != std::wstring::npos);
    bool isGoogle = (host.find(L"google.") != std::wstring::npos) && low.find(L"/search") != std::wstring::npos;
    bool isDdg = (host == L"duckduckgo.com" || host.ends_with(L".duckduckgo.com"));
    bool isYahoo = (host == L"search.yahoo.com");
    bool isCustom = false;
    if (!isBing && !isGoogle && !isDdg && !isYahoo) {
        for (const auto& eng : LoadSearchEngines()) {
            if (!eng.isBuiltIn && StripHostFromUrlForAuto(eng.urlTemplate) == host) {
                isCustom = true;
                break;
            }
        }
    }
    std::vector<std::string> paramKeys;
    if (isYahoo) {
        paramKeys = { "p=" };
    } else if (isBing || isGoogle || isDdg) {
        paramKeys = { "q=" };
    } else if (isCustom) {
        paramKeys = { "q=", "query=", "search=", "p=", "text=", "wd=", "s=", "search_query=", "keyword=", "term=", "k=", "sq=" };
    } else if (siteSearch && siteSearch->valid()) {
        size_t tplQ = siteSearch->urlTemplate.find(L'?');
        if (tplQ != std::wstring::npos) {
            std::string tplQs = WideToUtf8(siteSearch->urlTemplate.substr(tplQ + 1));
            size_t p = 0;
            while (p < tplQs.size()) {
                size_t amp = tplQs.find('&', p);
                std::string pair = (amp == std::string::npos) ? tplQs.substr(p) : tplQs.substr(p, amp - p);
                size_t eq = pair.find('=');
                if (eq != std::string::npos) {
                    std::string val = pair.substr(eq + 1);
                    if (val == "%s" || val == "%S") {
                        paramKeys.push_back(pair.substr(0, eq + 1));
                    }
                }
                if (amp == std::string::npos) break;
                p = amp + 1;
            }
        }
    }
    if (paramKeys.empty()) return {};

    std::string qs = WideToUtf8(url.substr(qPos + 1));
    size_t hashPos = qs.find('#');
    if (hashPos != std::string::npos) qs = qs.substr(0, hashPos);

    size_t pos = 0;
    while (pos < qs.size()) {
        size_t amp = qs.find('&', pos);
        std::string pair = (amp == std::string::npos) ? qs.substr(pos) : qs.substr(pos, amp - pos);
        for (const auto& paramKey : paramKeys) {
            if (pair.rfind(paramKey, 0) == 0) {
                std::string decoded = UrlDecodeUtf8(pair.substr(paramKey.size()));
                if (!decoded.empty()) return Utf8ToWide(decoded);
            }
        }
        if (amp == std::string::npos) break;
        pos = amp + 1;
    }
    return {};
}

namespace {

std::wstring LearnedSiteSearchPath() {
    return EnsureSubdir(L"") + L"\\learned_site_searches.tsv";
}

std::wstring IgnoredSiteSearchPromptPath() {
    return EnsureSubdir(L"") + L"\\learned_site_search_ignored.txt";
}

std::wstring DisabledSiteSearchHostsPath() {
    return EnsureSubdir(L"") + L"\\dynamic_search_disabled.txt";
}

std::wstring ExtractRawHostLower(const std::wstring& url) {
    std::wstring low = ToLowerW(url);
    size_t scheme = low.find(L"://");
    if (scheme == std::wstring::npos) return {};
    std::wstring rest = low.substr(scheme + 3);
    size_t cut = rest.find_first_of(L"/?#");
    std::wstring auth = (cut == std::wstring::npos) ? rest : rest.substr(0, cut);
    size_t at = auth.rfind(L'@');
    if (at != std::wstring::npos) auth = auth.substr(at + 1);
    size_t colon = auth.find(L':');
    if (colon != std::wstring::npos) auth = auth.substr(0, colon);
    return auth;
}

std::wstring PrettySiteNameFromHost(const std::wstring& cleanHost) {
    if (cleanHost.empty()) return L"Site";
    size_t dot = cleanHost.find(L'.');
    std::wstring base = (dot == std::wstring::npos) ? cleanHost : cleanHost.substr(0, dot);
    if (base.size() >= 2 && base.size() <= 18) {
        base[0] = static_cast<wchar_t>(towupper(base[0]));
        return base;
    }
    return cleanHost;
}

bool HostMatchesGoogleSearch(const std::wstring& rawHost) {
    std::wstring h = rawHost;
    if (h.rfind(L"www.", 0) == 0) h = h.substr(4);
    if (h.rfind(L"m.", 0) == 0) h = h.substr(2);
    return h.rfind(L"google.", 0) == 0 && h.size() > 7;
}

bool HostMatchesAmazon(const std::wstring& rawHost) {
    std::wstring h = rawHost;
    if (h.rfind(L"www.", 0) == 0) h = h.substr(4);
    return h.rfind(L"amazon.", 0) == 0 && h.size() > 7;
}

bool HostMatchesShopee(const std::wstring& rawHost) {
    std::wstring h = rawHost;
    if (h.rfind(L"www.", 0) == 0) h = h.substr(4);
    return h.rfind(L"shopee.", 0) == 0 && h.size() > 7;
}

bool HostMatchesLazada(const std::wstring& rawHost) {
    std::wstring h = rawHost;
    if (h.rfind(L"www.", 0) == 0) h = h.substr(4);
    return h.rfind(L"lazada.", 0) == 0 && h.size() > 7;
}

std::wstring CanonicalSiteSearchHostKey(const std::wstring& rawHost) {
    std::wstring h = ToLowerW(rawHost);
    if (h.rfind(L"www.", 0) == 0) h = h.substr(4);
    if (h.empty()) return {};
    if (HostMatchesGoogleSearch(h)) return L"google.com";
    if (HostMatchesAmazon(h)) return L"amazon.com";
    if (HostMatchesShopee(h)) return L"shopee.com";
    if (HostMatchesLazada(h)) return L"lazada.com";
    if (h == L"wikipedia.org" || h.ends_with(L".wikipedia.org")) return L"wikipedia.org";
    if (h == L"fandom.com" || h.ends_with(L".fandom.com")) return L"fandom.com";
    if (h == L"m.youtube.com") return L"youtube.com";
    if (h == L"m.facebook.com" || h == L"web.facebook.com") return L"facebook.com";
    if (h == L"old.reddit.com" || h == L"new.reddit.com" || h == L"sh.reddit.com") return L"reddit.com";
    if (h == L"twitter.com") return L"x.com";
    return h;
}

} // namespace

std::vector<SiteSearchContext> GetBuiltInSiteSearchList() {
    return {
        { L"Google", L"google.com", L"https://www.google.com/search?q=%s" },
        { L"Bing", L"bing.com", L"https://www.bing.com/search?q=%s" },
        { L"YouTube", L"youtube.com", L"https://www.youtube.com/results?search_query=%s" },
        { L"YouTube Music", L"music.youtube.com", L"https://music.youtube.com/search?q=%s" },
        { L"Facebook", L"facebook.com", L"https://www.facebook.com/search/top/?q=%s" },
        { L"Reddit", L"reddit.com", L"https://www.reddit.com/search/?q=%s" },
        { L"Ryuugames", L"ryuugames.com", L"https://www.ryuugames.com/?s=%s" },
        { L"GitHub", L"github.com", L"https://github.com/search?q=%s" },
        { L"Wikipedia", L"wikipedia.org", L"https://en.wikipedia.org/w/index.php?search=%s" },
        { L"DuckDuckGo", L"duckduckgo.com", L"https://duckduckgo.com/?q=%s" },
        { L"X", L"x.com", L"https://x.com/search?q=%s" },
        { L"Twitch", L"twitch.tv", L"https://www.twitch.tv/search?term=%s" },
        { L"Amazon", L"amazon.com", L"https://www.amazon.com/s?k=%s" },
        { L"MyAnimeList", L"myanimelist.net", L"https://myanimelist.net/search/all?q=%s" },
        { L"VNDB", L"vndb.org", L"https://vndb.org/v?sq=%s" },
        { L"AniList", L"anilist.co", L"https://anilist.co/search/anime?search=%s" },
        { L"Steam", L"store.steampowered.com", L"https://store.steampowered.com/search/?term=%s" },
        { L"MDN", L"developer.mozilla.org", L"https://developer.mozilla.org/en-US/search?q=%s" },
        { L"Stack Overflow", L"stackoverflow.com", L"https://stackoverflow.com/search?q=%s" },
        { L"Nyaa", L"nyaa.si", L"https://nyaa.si/?f=0&c=0_0&q=%s" },
        { L"Fandom", L"fandom.com", L"https://community.fandom.com/wiki/Special:Search?query=%s" },
        { L"Shopee", L"shopee.com", L"https://shopee.ph/search?keyword=%s" },
        { L"Lazada", L"lazada.com", L"https://www.lazada.com.ph/catalog/?q=%s" }
    };
}

std::wstring BuildSiteSearchUrl(const std::wstring& urlTemplate, const std::wstring& query) {
    std::wstring tpl = urlTemplate;
    while (!tpl.empty() && iswspace(tpl.front())) tpl.erase(tpl.begin());
    while (!tpl.empty() && iswspace(tpl.back())) tpl.pop_back();
    if (tpl.empty()) return {};
    std::wstring enc = Utf8ToWide(UrlEncodeUtf8(WideToUtf8(query)));
    size_t pos = tpl.find(L"%s");
    if (pos == std::wstring::npos) pos = tpl.find(L"%S");
    if (pos != std::wstring::npos) {
        tpl.replace(pos, 2, enc);
        return tpl;
    }
    return tpl + enc;
}

SiteSearchContext ResolveBuiltInSiteSearch(const std::wstring& pageUrl) {
    if (pageUrl.rfind(L"http://", 0) != 0 && pageUrl.rfind(L"https://", 0) != 0) return {};
    std::wstring rawHost = ExtractRawHostLower(pageUrl);
    if (rawHost.empty()) return {};
    std::wstring cleanHost = rawHost;
    if (cleanHost.rfind(L"www.", 0) == 0) cleanHost = cleanHost.substr(4);

    if (HostMatchesGoogleSearch(rawHost)) {
        return { L"Google", cleanHost, L"https://" + rawHost + L"/search?q=%s" };
    }
    if (cleanHost == L"bing.com") {
        return { L"Bing", cleanHost, L"https://www.bing.com/search?q=%s" };
    }
    if (rawHost == L"music.youtube.com") {
        return { L"YouTube Music", rawHost, L"https://music.youtube.com/search?q=%s" };
    }
    if (cleanHost == L"youtube.com" || cleanHost == L"m.youtube.com") {
        return { L"YouTube", L"youtube.com", L"https://www.youtube.com/results?search_query=%s" };
    }
    if (cleanHost == L"facebook.com" || cleanHost == L"m.facebook.com" || cleanHost == L"web.facebook.com") {
        return { L"Facebook", L"facebook.com", L"https://www.facebook.com/search/top/?q=%s" };
    }
    if (cleanHost == L"reddit.com" || cleanHost == L"old.reddit.com" || cleanHost == L"new.reddit.com" || cleanHost == L"sh.reddit.com") {
        return { L"Reddit", L"reddit.com", L"https://www.reddit.com/search/?q=%s" };
    }
    if (cleanHost == L"ryuugames.com") {
        return { L"Ryuugames", L"ryuugames.com", L"https://www.ryuugames.com/?s=%s" };
    }
    if (cleanHost == L"github.com") {
        return { L"GitHub", cleanHost, L"https://github.com/search?q=%s" };
    }
    if (cleanHost == L"wikipedia.org" || cleanHost.ends_with(L".wikipedia.org")) {
        return { L"Wikipedia", cleanHost, L"https://" + rawHost + L"/w/index.php?search=%s" };
    }
    if (cleanHost == L"duckduckgo.com") {
        return { L"DuckDuckGo", cleanHost, L"https://duckduckgo.com/?q=%s" };
    }
    if (cleanHost == L"x.com" || cleanHost == L"twitter.com") {
        return { L"X", cleanHost, L"https://x.com/search?q=%s" };
    }
    if (cleanHost == L"twitch.tv") {
        return { L"Twitch", cleanHost, L"https://www.twitch.tv/search?term=%s" };
    }
    if (HostMatchesAmazon(rawHost)) {
        return { L"Amazon", cleanHost, L"https://" + rawHost + L"/s?k=%s" };
    }
    if (cleanHost == L"myanimelist.net") {
        return { L"MyAnimeList", cleanHost, L"https://myanimelist.net/search/all?q=%s" };
    }
    if (cleanHost == L"vndb.org") {
        return { L"VNDB", cleanHost, L"https://vndb.org/v?sq=%s" };
    }
    if (cleanHost == L"anilist.co") {
        return { L"AniList", cleanHost, L"https://anilist.co/search/anime?search=%s" };
    }
    if (rawHost == L"store.steampowered.com") {
        return { L"Steam", rawHost, L"https://store.steampowered.com/search/?term=%s" };
    }
    if (rawHost == L"developer.mozilla.org") {
        return { L"MDN", rawHost, L"https://developer.mozilla.org/en-US/search?q=%s" };
    }
    if (cleanHost == L"stackoverflow.com") {
        return { L"Stack Overflow", cleanHost, L"https://stackoverflow.com/search?q=%s" };
    }
    if (cleanHost == L"nyaa.si") {
        return { L"Nyaa", cleanHost, L"https://nyaa.si/?f=0&c=0_0&q=%s" };
    }
    if (cleanHost.ends_with(L".fandom.com") && cleanHost.size() > 11) {
        return { L"Fandom", cleanHost, L"https://" + rawHost + L"/wiki/Special:Search?query=%s" };
    }
    if (HostMatchesShopee(rawHost)) {
        return { L"Shopee", cleanHost, L"https://" + rawHost + L"/search?keyword=%s" };
    }
    if (HostMatchesLazada(rawHost)) {
        return { L"Lazada", cleanHost, L"https://" + rawHost + L"/catalog/?q=%s" };
    }
    return {};
}

std::vector<SiteSearchContext> LoadLearnedSiteSearches() {
    std::vector<SiteSearchContext> out;
    std::ifstream ifs(LearnedSiteSearchPath(), std::ios::binary);
    if (!ifs) return out;
    std::string line;
    while (std::getline(ifs, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t t1 = line.find('\t');
        if (t1 == std::string::npos) continue;
        size_t t2 = line.find('\t', t1 + 1);
        if (t2 == std::string::npos) continue;
        SiteSearchContext ctx;
        ctx.host = ToLowerW(Utf8ToWide(line.substr(0, t1)));
        ctx.siteName = Utf8ToWide(line.substr(t1 + 1, t2 - t1 - 1));
        ctx.urlTemplate = Utf8ToWide(line.substr(t2 + 1));
        if (!ctx.host.empty() && ctx.valid()) {
            out.push_back(std::move(ctx));
        }
    }
    return out;
}

void SaveLearnedSiteSearch(const std::wstring& host, const std::wstring& siteName, const std::wstring& urlTemplate) {
    std::wstring cleanHost = ToLowerW(host);
    if (cleanHost.rfind(L"www.", 0) == 0) cleanHost = cleanHost.substr(4);
    if (cleanHost.empty() || urlTemplate.empty()) return;
    std::wstring cleanName = siteName.empty() ? PrettySiteNameFromHost(cleanHost) : siteName;

    auto list = LoadLearnedSiteSearches();
    bool updated = false;
    for (auto& e : list) {
        if (e.host == cleanHost) {
            e.siteName = cleanName;
            e.urlTemplate = urlTemplate;
            updated = true;
            break;
        }
    }
    if (!updated) {
        list.push_back({ cleanName, cleanHost, urlTemplate });
    }
    std::ofstream ofs(LearnedSiteSearchPath(), std::ios::binary | std::ios::trunc);
    if (!ofs) return;
    for (const auto& e : list) {
        ofs << WideToUtf8(SanitizeTsv(e.host)) << "\t"
            << WideToUtf8(SanitizeTsv(e.siteName)) << "\t"
            << WideToUtf8(SanitizeTsv(e.urlTemplate)) << "\n";
    }
}

bool DeleteLearnedSiteSearch(const std::wstring& host) {
    std::wstring cleanHost = ToLowerW(host);
    if (cleanHost.rfind(L"www.", 0) == 0) cleanHost = cleanHost.substr(4);
    if (cleanHost.empty()) return false;
    auto list = LoadLearnedSiteSearches();
    size_t origSize = list.size();
    list.erase(std::remove_if(list.begin(), list.end(), [&](const SiteSearchContext& e) {
        return e.host == cleanHost;
    }), list.end());
    if (list.size() == origSize) return false;
    std::ofstream ofs(LearnedSiteSearchPath(), std::ios::binary | std::ios::trunc);
    if (!ofs) return false;
    for (const auto& e : list) {
        ofs << WideToUtf8(SanitizeTsv(e.host)) << "\t"
            << WideToUtf8(SanitizeTsv(e.siteName)) << "\t"
            << WideToUtf8(SanitizeTsv(e.urlTemplate)) << "\n";
    }
    return true;
}

std::vector<std::wstring> LoadIgnoredSiteSearchPromptHosts() {
    std::vector<std::wstring> out;
    std::ifstream ifs(IgnoredSiteSearchPromptPath(), std::ios::binary);
    if (!ifs) return out;
    std::string line;
    while (std::getline(ifs, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        std::wstring w = ToLowerW(Utf8ToWide(line));
        if (w.rfind(L"www.", 0) == 0) w = w.substr(4);
        if (!w.empty() && std::find(out.begin(), out.end(), w) == out.end()) {
            out.push_back(std::move(w));
        }
    }
    return out;
}

bool IsSiteSearchPromptIgnored(const std::wstring& host) {
    std::wstring cleanHost = ToLowerW(host);
    if (cleanHost.rfind(L"www.", 0) == 0) cleanHost = cleanHost.substr(4);
    if (cleanHost.empty()) return true;
    auto list = LoadIgnoredSiteSearchPromptHosts();
    return std::find(list.begin(), list.end(), cleanHost) != list.end();
}

void SaveIgnoredSiteSearchPromptHost(const std::wstring& host) {
    std::wstring cleanHost = ToLowerW(host);
    if (cleanHost.rfind(L"www.", 0) == 0) cleanHost = cleanHost.substr(4);
    if (cleanHost.empty() || IsSiteSearchPromptIgnored(cleanHost)) return;
    std::ofstream ofs(IgnoredSiteSearchPromptPath(), std::ios::binary | std::ios::app);
    if (ofs) {
        ofs << WideToUtf8(SanitizeTsv(cleanHost)) << "\n";
    }
}

bool RemoveIgnoredSiteSearchPromptHost(const std::wstring& host) {
    std::wstring cleanHost = ToLowerW(host);
    if (cleanHost.rfind(L"www.", 0) == 0) cleanHost = cleanHost.substr(4);
    if (cleanHost.empty()) return false;
    auto list = LoadIgnoredSiteSearchPromptHosts();
    size_t origSize = list.size();
    list.erase(std::remove(list.begin(), list.end(), cleanHost), list.end());
    if (list.size() == origSize) return false;
    std::ofstream ofs(IgnoredSiteSearchPromptPath(), std::ios::binary | std::ios::trunc);
    if (!ofs) return false;
    for (const auto& h : list) {
        ofs << WideToUtf8(SanitizeTsv(h)) << "\n";
    }
    return true;
}

std::vector<std::wstring> LoadDisabledSiteSearchHosts() {
    std::vector<std::wstring> out;
    std::ifstream ifs(DisabledSiteSearchHostsPath(), std::ios::binary);
    if (!ifs) return out;
    std::string line;
    while (std::getline(ifs, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        std::wstring key = CanonicalSiteSearchHostKey(Utf8ToWide(line));
        if (!key.empty() && std::find(out.begin(), out.end(), key) == out.end()) {
            out.push_back(std::move(key));
        }
    }
    return out;
}

bool IsSiteSearchDisabledForHost(const std::wstring& host) {
    std::wstring key = CanonicalSiteSearchHostKey(host);
    if (key.empty()) return false;
    auto list = LoadDisabledSiteSearchHosts();
    return std::find(list.begin(), list.end(), key) != list.end();
}

void SetSiteSearchDisabledForHost(const std::wstring& host, bool disabled) {
    std::wstring key = CanonicalSiteSearchHostKey(host);
    if (key.empty()) return;
    auto list = LoadDisabledSiteSearchHosts();
    auto it = std::find(list.begin(), list.end(), key);
    if (disabled) {
        if (it == list.end()) list.push_back(key);
    } else {
        if (it != list.end()) list.erase(it);
    }
    std::ofstream ofs(DisabledSiteSearchHostsPath(), std::ios::binary | std::ios::trunc);
    if (!ofs) return;
    for (const auto& h : list) {
        ofs << WideToUtf8(SanitizeTsv(h)) << "\n";
    }
}

SiteSearchContext FindLearnedOrCustomSiteSearch(const std::wstring& pageUrl) {
    std::wstring cleanHost = StripHostFromUrlForAuto(pageUrl);
    if (cleanHost.empty()) return {};
    for (const auto& e : LoadLearnedSiteSearches()) {
        if (e.host == cleanHost) return e;
    }
    for (const auto& eng : LoadSearchEngines()) {
        if (StripHostFromUrlForAuto(eng.urlTemplate) == cleanHost) {
            return { eng.name, cleanHost, eng.urlTemplate };
        }
    }
    return {};
}

bool SiteMatchesActiveDefaultEngine(const SiteSearchContext& ctx) {
    if (!ctx.valid()) return false;
    SearchEngineEntry active = GetActiveSearchEngine();
    std::wstring activeHost = StripHostFromUrlForAuto(active.urlTemplate);
    std::wstring ctxHost = ctx.host.empty() ? StripHostFromUrlForAuto(ctx.urlTemplate) : ToLowerW(ctx.host);
    if (ctxHost.rfind(L"www.", 0) == 0) ctxHost = ctxHost.substr(4);
    if (activeHost.empty() || ctxHost.empty()) return false;
    if (activeHost == ctxHost) return true;
    if (HostMatchesGoogleSearch(activeHost) && HostMatchesGoogleSearch(ctxHost)) return true;
    return false;
}

bool SiteAlreadyHasConfiguredSearch(const std::wstring& pageUrl) {
    if (ResolveBuiltInSiteSearch(pageUrl).valid()) return true;
    if (FindLearnedOrCustomSiteSearch(pageUrl).valid()) return true;
    return false;
}

SiteSearchContext DetectSearchPageFromUrl(const std::wstring& pageUrl) {
    if (pageUrl.rfind(L"http://", 0) != 0 && pageUrl.rfind(L"https://", 0) != 0) return {};
    size_t qPos = pageUrl.find(L'?');
    if (qPos == std::wstring::npos) return {};
    std::wstring rawHost = ExtractRawHostLower(pageUrl);
    if (rawHost.empty()) return {};
    std::wstring cleanHost = rawHost;
    if (cleanHost.rfind(L"www.", 0) == 0) cleanHost = cleanHost.substr(4);

    std::wstring beforeQ = pageUrl.substr(0, qPos);
    std::wstring lowBeforeQ = ToLowerW(beforeQ);
    if (lowBeforeQ.find(L"login") != std::wstring::npos ||
        lowBeforeQ.find(L"signin") != std::wstring::npos ||
        lowBeforeQ.find(L"oauth") != std::wstring::npos ||
        lowBeforeQ.find(L"auth") != std::wstring::npos ||
        lowBeforeQ.find(L"checkout") != std::wstring::npos) {
        return {};
    }

    size_t schemeEnd = lowBeforeQ.find(L"://");
    size_t pathStart = (schemeEnd == std::wstring::npos) ? std::wstring::npos : lowBeforeQ.find(L'/', schemeEnd + 3);
    std::wstring path = (pathStart == std::wstring::npos) ? L"/" : lowBeforeQ.substr(pathStart);

    bool pathLooksLikeSearch =
        path == L"/" ||
        path == L"/index.php" ||
        path.find(L"search") != std::wstring::npos ||
        path.find(L"/find") != std::wstring::npos ||
        path.find(L"/results") != std::wstring::npos ||
        path.find(L"/query") != std::wstring::npos ||
        path.find(L"/catalog") != std::wstring::npos ||
        path.find(L"/browse") != std::wstring::npos ||
        path == L"/s" ||
        path == L"/s/";

    std::wstring qsPart = pageUrl.substr(qPos + 1);
    size_t hashPos = qsPart.find(L'#');
    if (hashPos != std::wstring::npos) qsPart = qsPart.substr(0, hashPos);

    static const wchar_t* kStrongSearchKeys[] = {
        L"q", L"query", L"search", L"search_query", L"keyword", L"keywords", L"searchword", L"searchtext", L"sq", L"term", L"s"
    };
    static const wchar_t* kPathRequiredKeys[] = { L"k", L"p", L"text", L"wd", L"find", L"str" };

    std::vector<std::wstring> pairs;
    size_t pos = 0;
    while (pos < qsPart.size()) {
        size_t amp = qsPart.find(L'&', pos);
        pairs.push_back((amp == std::wstring::npos) ? qsPart.substr(pos) : qsPart.substr(pos, amp - pos));
        if (amp == std::wstring::npos) break;
        pos = amp + 1;
    }

    int matchedIdx = -1;
    std::wstring matchedKey;
    for (size_t i = 0; i < pairs.size(); ++i) {
        size_t eq = pairs[i].find(L'=');
        if (eq == std::wstring::npos || eq == 0) continue;
        std::wstring kLow = ToLowerW(pairs[i].substr(0, eq));
        std::wstring val = pairs[i].substr(eq + 1);
        if (val.empty()) continue;

        bool matched = false;
        for (const wchar_t* sk : kStrongSearchKeys) {
            if (kLow == sk) {
                if ((kLow == L"s" || kLow == L"q") && !pathLooksLikeSearch) break;
                matched = true;
                break;
            }
        }
        if (!matched && pathLooksLikeSearch) {
            for (const wchar_t* pk : kPathRequiredKeys) {
                if (kLow == pk) { matched = true; break; }
            }
        }
        if (matched) {
            matchedIdx = static_cast<int>(i);
            matchedKey = pairs[i].substr(0, eq);
            break;
        }
    }

    if (matchedIdx < 0) return {};

    std::wstring tpl = beforeQ + L"?";
    bool first = true;
    for (size_t i = 0; i < pairs.size(); ++i) {
        if (static_cast<int>(i) == matchedIdx) {
            if (!first) tpl += L"&";
            tpl += matchedKey + L"=%s";
            first = false;
            continue;
        }
        size_t eq = pairs[i].find(L'=');
        std::wstring kLow = (eq == std::wstring::npos) ? ToLowerW(pairs[i]) : ToLowerW(pairs[i].substr(0, eq));
        if (kLow == L"page" || kLow == L"paged" || kLow == L"offset" || kLow == L"start" ||
            kLow == L"ref" || kLow == L"source" || kLow == L"utm_source" || kLow == L"utm_medium" ||
            kLow == L"utm_campaign" || kLow == L"fbclid" || kLow == L"gclid" || kLow == L"cvid" ||
            kLow == L"form" || kLow == L"sp" || kLow == L"lq") {
            continue;
        }
        if (!first) tpl += L"&";
        tpl += pairs[i];
        first = false;
    }

    return { PrettySiteNameFromHost(cleanHost), cleanHost, tpl };
}

std::wstring FindBestDomainAutocomplete(const std::wstring& typed) {
    std::wstring q = ToLowerW(typed);
    while (!q.empty() && iswspace(q.front())) q.erase(q.begin());
    while (!q.empty() && iswspace(q.back())) q.pop_back();
    if (q.size() < 2) return {};
    if (q[0] == L':' || q[0] == L'!') return {};
    if (q.find(L' ') != std::wstring::npos || q.find(L'/') != std::wstring::npos || q.find(L':') != std::wstring::npos) {
        return {};
    }

    auto matchHost = [&](const std::wstring& host) -> bool {
        if (host.empty() || host.find(L'.') == std::wstring::npos) return false;
        return host.rfind(q, 0) == 0 && host.size() > q.size();
    };

    for (const auto& b : LoadBookmarkEntries(200)) {
        std::wstring h = StripHostFromUrlForAuto(b.url);
        if (matchHost(h)) return h;
    }
    for (const auto& h : LoadHistoryEntries(200)) {
        std::wstring host = StripHostFromUrlForAuto(h.url);
        if (matchHost(host)) return host;
    }
    static const wchar_t* kPopularHosts[] = {
        L"youtube.com", L"github.com", L"reddit.com", L"discord.com", L"twitch.tv",
        L"pixiv.net", L"wikipedia.org", L"gmail.com", L"netflix.com", L"spotify.com",
        L"bilibili.com", L"facebook.com", L"instagram.com", L"twitter.com", L"amazon.com",
        L"chatgpt.com", L"claude.ai", L"bing.com", L"google.com"
    };
    for (const wchar_t* pop : kPopularHosts) {
        std::wstring h(pop);
        size_t dot = h.find(L'.');
        if (dot != std::wstring::npos && h.substr(0, dot) == q) {
            return h;
        }
    }
    return {};
}

std::vector<SpotlightSuggestion> QueryLocalSiteSuggestions(const std::wstring& query, size_t maxCount) {
    std::vector<SpotlightSuggestion> out;
    std::wstring q = ToLowerW(query);
    while (!q.empty() && iswspace(q.front())) q.erase(q.begin());
    while (!q.empty() && iswspace(q.back())) q.pop_back();
    if (q.empty() || q[0] == L':' || q[0] == L'!') return out;

    std::set<std::wstring> seenUrls;
    std::wstring topDomain = FindBestDomainAutocomplete(q);
    if (!topDomain.empty()) {
        std::wstring rootUrl = L"https://" + topDomain + L"/";
        seenUrls.insert(rootUrl);
        out.push_back({ topDomain, rootUrl, true });
    }

    auto tryAdd = [&](const std::wstring& title, const std::wstring& url) {
        if (out.size() >= maxCount || url.empty() || seenUrls.count(url)) return;
        std::wstring lt = ToLowerW(title);
        std::wstring lu = ToLowerW(url);
        if (lt.find(q) != std::wstring::npos || lu.find(q) != std::wstring::npos) {
            seenUrls.insert(url);
            out.push_back({ title.empty() ? url : title, url, true });
        }
    };

    for (const auto& b : LoadBookmarkEntries(200)) {
        tryAdd(b.title, b.url);
        if (out.size() >= maxCount) return out;
    }
    for (const auto& h : LoadHistoryEntries(200)) {
        tryAdd(h.title, h.url);
        if (out.size() >= maxCount) return out;
    }
    return out;
}

std::vector<SpotlightSuggestion> FetchBingSuggestions(const std::wstring& query, size_t maxCount) {
    std::vector<SpotlightSuggestion> out;
    std::wstring q = query;
    while (!q.empty() && iswspace(q.front())) q.erase(q.begin());
    while (!q.empty() && iswspace(q.back())) q.pop_back();
    if (q.size() < 2 || q[0] == L':' || q[0] == L'!') return out;

    SearchEngineEntry activeEng = GetActiveSearchEngine();
    bool useGoogle = (activeEng.autocompleteSource == L"google");
    std::string encoded = UrlEncodeUtf8(WideToUtf8(q));
    const wchar_t* suggestHost = useGoogle ? L"suggestqueries.google.com" : L"api.bing.com";
    std::wstring path = useGoogle
        ? (L"/complete/search?client=firefox&q=" + Utf8ToWide(encoded))
        : (L"/osjson.aspx?query=" + Utf8ToWide(encoded));

    HINTERNET hSession = WinHttpOpen(L"NanamiBrowser/0.3", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return out;
    WinHttpSetTimeouts(hSession, 2500, 2500, 3500, 3500);

    HINTERNET hConnect = WinHttpConnect(hSession, suggestHost, INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        return out;
    }

    HINTERNET hRequest = WinHttpOpenRequest(
        hConnect, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE
    );
    std::string body;
    if (hRequest) {
        if (WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
            WinHttpReceiveResponse(hRequest, nullptr)) {
            DWORD avail = 0;
            while (WinHttpQueryDataAvailable(hRequest, &avail) && avail > 0) {
                std::vector<char> chunk(avail);
                DWORD read = 0;
                if (!WinHttpReadData(hRequest, chunk.data(), avail, &read) || read == 0) break;
                body.append(chunk.data(), read);
                if (body.size() > 64 * 1024) break;
            }
        }
        WinHttpCloseHandle(hRequest);
    }
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);

    // Response format: ["query", ["suggestion 1", "suggestion 2", ...]]
    size_t secondArr = body.find('[', 1);
    if (secondArr == std::string::npos) return out;

    size_t i = secondArr + 1;
    while (i < body.size() && out.size() < maxCount) {
        while (i < body.size() && body[i] != '"' && body[i] != ']') ++i;
        if (i >= body.size() || body[i] == ']') break;
        ++i;
        std::string item;
        while (i < body.size()) {
            char c = body[i++];
            if (c == '"') break;
            if (c == '\\' && i < body.size()) {
                char esc = body[i++];
                if (esc == '"' || esc == '\\' || esc == '/') item.push_back(esc);
                else if (esc == 'u' && i + 4 <= body.size()) {
                    auto parseHex4 = [&](size_t idx) -> unsigned int {
                        unsigned int val = 0;
                        for (int k = 0; k < 4; ++k) {
                            char h = body[idx + k];
                            val <<= 4;
                            if (h >= '0' && h <= '9') val |= static_cast<unsigned int>(h - '0');
                            else if (h >= 'a' && h <= 'f') val |= static_cast<unsigned int>(h - 'a' + 10);
                            else if (h >= 'A' && h <= 'F') val |= static_cast<unsigned int>(h - 'A' + 10);
                        }
                        return val;
                    };
                    unsigned int cp = parseHex4(i);
                    i += 4;
                    if (cp >= 0xD800 && cp <= 0xDBFF && i + 6 <= body.size() && body[i] == '\\' && body[i + 1] == 'u') {
                        unsigned int lo = parseHex4(i + 2);
                        if (lo >= 0xDC00 && lo <= 0xDFFF) {
                            cp = 0x10000 + (((cp - 0xD800) << 10) | (lo - 0xDC00));
                            i += 6;
                        }
                    }
                    if (cp < 0x80) {
                        item.push_back(static_cast<char>(cp));
                    } else if (cp < 0x800) {
                        item.push_back(static_cast<char>(0xC0 | (cp >> 6)));
                        item.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                    } else if (cp < 0x10000) {
                        item.push_back(static_cast<char>(0xE0 | (cp >> 12)));
                        item.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
                        item.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                    } else if (cp <= 0x10FFFF) {
                        item.push_back(static_cast<char>(0xF0 | (cp >> 18)));
                        item.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
                        item.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
                        item.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                    }
                }
            } else {
                item.push_back(c);
            }
        }
        if (!item.empty()) {
            std::wstring w = Utf8ToWide(item);
            out.push_back({ w, w, false });
        }
    }
    return out;
}

SavedWindowState LoadWindowState() {
    SavedWindowState st;
    std::wstring ini = SettingsIniPath();
    int valid = GetPrivateProfileIntW(L"Window", L"Saved", 0, ini.c_str());
    if (!valid) return st;

    int left = static_cast<int>(GetPrivateProfileIntW(L"Window", L"Left", 100, ini.c_str()));
    int top = static_cast<int>(GetPrivateProfileIntW(L"Window", L"Top", 100, ini.c_str()));
    int width = static_cast<int>(GetPrivateProfileIntW(L"Window", L"Width", 1240, ini.c_str()));
    int height = static_cast<int>(GetPrivateProfileIntW(L"Window", L"Height", 820, ini.c_str()));
    bool maximized = GetPrivateProfileIntW(L"Window", L"Maximized", 0, ini.c_str()) != 0;

    if (width < 400) width = 1240;
    if (height < 300) height = 820;

    // Ensure restored normal rect is visible on a connected monitor
    RECT target{ left, top, left + width, top + height };
    HMONITOR mon = MonitorFromRect(&target, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (mon && GetMonitorInfoW(mon, &mi)) {
        RECT work = mi.rcWork;
        int maxW = work.right - work.left;
        int maxH = work.bottom - work.top;
        if (width > maxW) width = maxW;
        if (height > maxH) height = maxH;
        if (left < work.left - 80 || left > work.right - 120) left = work.left + (maxW - width) / 2;
        if (top < work.top - 40 || top > work.bottom - 120) top = work.top + (maxH - height) / 2;
    }

    st.valid = true;
    st.left = left;
    st.top = top;
    st.width = width;
    st.height = height;
    st.maximized = maximized;
    return st;
}

void SaveWindowState(HWND hwnd) {
    if (!hwnd) return;
    WINDOWPLACEMENT wp{};
    wp.length = sizeof(wp);
    if (!GetWindowPlacement(hwnd, &wp)) return;

    bool maximized = (wp.showCmd == SW_SHOWMAXIMIZED) || IsZoomed(hwnd);
    RECT r = wp.rcNormalPosition;
    int width = r.right - r.left;
    int height = r.bottom - r.top;
    if (width < 320 || height < 240) return;

    std::wstring ini = SettingsIniPath();
    WritePrivateProfileStringW(L"Window", L"Saved", L"1", ini.c_str());
    WritePrivateProfileStringW(L"Window", L"Left", std::to_wstring(r.left).c_str(), ini.c_str());
    WritePrivateProfileStringW(L"Window", L"Top", std::to_wstring(r.top).c_str(), ini.c_str());
    WritePrivateProfileStringW(L"Window", L"Width", std::to_wstring(width).c_str(), ini.c_str());
    WritePrivateProfileStringW(L"Window", L"Height", std::to_wstring(height).c_str(), ini.c_str());
    WritePrivateProfileStringW(L"Window", L"Maximized", maximized ? L"1" : L"0", ini.c_str());
}

#ifndef NANAMI_BUILD_CODE
#define NANAMI_BUILD_CODE 2001
#endif
#ifndef NANAMI_BUILD_LABEL
#define NANAMI_BUILD_LABEL L"Rotator 2-01"
#endif

namespace {

std::string ExtractJsonStringField(const std::string& json, const std::string& key) {
    std::string needle = "\"" + key + "\"";
    size_t pos = json.find(needle);
    if (pos == std::string::npos) return {};
    size_t colon = json.find(':', pos + needle.size());
    if (colon == std::string::npos) return {};
    size_t q1 = json.find('"', colon + 1);
    if (q1 == std::string::npos) return {};
    std::string out;
    for (size_t i = q1 + 1; i < json.size(); ++i) {
        if (json[i] == '"') break;
        if (json[i] == '\\' && i + 1 < json.size()) {
            out.push_back(json[++i]);
        } else {
            out.push_back(json[i]);
        }
    }
    return out;
}

int ExtractJsonIntField(const std::string& json, const std::string& key) {
    std::string needle = "\"" + key + "\"";
    size_t pos = json.find(needle);
    if (pos == std::string::npos) return 0;
    size_t colon = json.find(':', pos + needle.size());
    if (colon == std::string::npos) return 0;
    size_t i = colon + 1;
    while (i < json.size() && (json[i] == ' ' || json[i] == '\t' || json[i] == '\n' || json[i] == '\r')) ++i;
    return std::atoi(json.c_str() + i);
}

bool DownloadUrlFollowRedirects(const std::wstring& url, std::string& outBody) {
    URL_COMPONENTSW uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t hostBuf[256]{};
    wchar_t pathBuf[2048]{};
    uc.lpszHostName = hostBuf;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = pathBuf;
    uc.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(url.c_str(), static_cast<DWORD>(url.size()), 0, &uc)) return false;

    HINTERNET hSession = WinHttpOpen(L"NanamiBrowser/Rotator", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return false;
    WinHttpSetTimeouts(hSession, 8000, 8000, 15000, 30000);
    DWORD redirectPolicy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(hSession, WINHTTP_OPTION_REDIRECT_POLICY, &redirectPolicy, sizeof(redirectPolicy));

    HINTERNET hConnect = WinHttpConnect(hSession, hostBuf, uc.nPort, 0);
    bool ok = false;
    if (hConnect) {
        DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
        HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", pathBuf, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
        if (hRequest) {
            if (WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
                WinHttpReceiveResponse(hRequest, nullptr)) {
                DWORD statusCode = 0;
                DWORD statusSz = sizeof(statusCode);
                WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusSz, WINHTTP_NO_HEADER_INDEX);
                if (statusCode >= 200 && statusCode < 300) {
                    outBody.clear();
                    DWORD avail = 0;
                    bool readOk = true;
                    while (true) {
                        if (!WinHttpQueryDataAvailable(hRequest, &avail)) {
                            readOk = false;
                            break;
                        }
                        if (avail == 0) break;
                        std::vector<char> chunk(avail);
                        DWORD read = 0;
                        if (!WinHttpReadData(hRequest, chunk.data(), avail, &read)) {
                            readOk = false;
                            break;
                        }
                        if (read == 0) break;
                        outBody.append(chunk.data(), read);
                        if (outBody.size() > 64 * 1024 * 1024) {
                            readOk = false;
                            break;
                        }
                    }
                    ok = readOk && !outBody.empty();
                }
            }
            WinHttpCloseHandle(hRequest);
        }
        WinHttpCloseHandle(hConnect);
    }
    WinHttpCloseHandle(hSession);
    return ok;
}

} // namespace

int GetInstalledBuildCode() {
    return NANAMI_BUILD_CODE;
}

bool DownloadUrlBytes(const std::wstring& url, std::string& outBody) {
    return DownloadUrlFollowRedirects(url, outBody);
}

std::wstring GetInstalledBuildLabel() {
    return NANAMI_BUILD_LABEL;
}

int LoadDismissedWhatsNewBuildCode() {
    std::wstring path = EnsureSubdir(L"") + L"\\whats_new_dismissed.txt";
    std::ifstream ifs(path);
    int code = 0;
    if (ifs) ifs >> code;
    return code;
}

void SaveDismissedWhatsNewBuildCode(int buildCode) {
    std::wstring path = EnsureSubdir(L"") + L"\\whats_new_dismissed.txt";
    std::ofstream ofs(path, std::ios::trunc);
    if (ofs) ofs << buildCode;
}

static bool IsInstalledEditionWindows() {
    wchar_t exePath[MAX_PATH]{};
    DWORD len = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) return false;
    std::wstring exeFull(exePath, len);
    size_t sl = exeFull.find_last_of(L"\\/");
    if (sl == std::wstring::npos) return false;
    std::wstring dir = exeFull.substr(0, sl);
    return GetFileAttributesW((dir + L"\\unins000.exe").c_str()) != INVALID_FILE_ATTRIBUTES;
}

UpdateCheckResult CheckForUpdateChannel(bool rotatorChannel) {
    UpdateCheckResult res;
    res.isRotator = rotatorChannel;
    std::string body;
    std::wstring cacheBust = L"?t=" + std::to_wstring(GetTickCount64());
    const bool isInstaller = IsInstalledEditionWindows();
    const std::wstring primaryTag = isInstaller
        ? (rotatorChannel ? L"win-webview-installer-rotator" : L"win-webview-installer-stable")
        : (rotatorChannel ? L"win-webview-portable-rotator" : L"win-webview-portable-stable");
    const std::wstring legacyTag = rotatorChannel ? L"nanami-browser-rotator" : L"nanami-browser-stable";
    const std::wstring base = L"https://github.com/JmDemisana/nanami-browser/releases/download/";
    if (!DownloadUrlFollowRedirects(base + primaryTag + L"/update.json" + cacheBust, body)) {
        if (!DownloadUrlFollowRedirects(base + legacyTag + L"/update.json" + cacheBust, body)) {
            return res;
        }
    }

    int remoteCode = ExtractJsonIntField(body, "buildCode");
    std::string label = ExtractJsonStringField(body, "buildLabel");
    std::string winUrl = ExtractJsonStringField(body, "windowsUrl");
    if (remoteCode <= 0 || winUrl.empty()) return res;

    res.ok = true;
    res.remoteBuildCode = remoteCode;
    res.remoteLabel = Utf8ToWide(label.empty() ? ("Build " + std::to_string(remoteCode)) : label);
    res.downloadUrl = Utf8ToWide(winUrl);
    const int curCode = GetInstalledBuildCode();
    const std::wstring curLabel = GetInstalledBuildLabel();
    auto isRotatorLabel = [](const std::wstring& s) {
        return s.size() >= 7 && _wcsnicmp(s.c_str(), L"Rotator", 7) == 0;
    };
    auto rotatorSeq = [](const std::wstring& s) {
        auto dash = s.rfind(L'-');
        if (dash == std::wstring::npos || dash + 1 >= s.size()) return 0;
        return _wtoi(s.c_str() + dash + 1);
    };
    const bool curIsRotator = isRotatorLabel(curLabel);
    if (rotatorChannel) {
        // Switching from Stable -> Rotator always pulls the latest rotator build;
        // on Rotator -> Rotator, update when remote buildCode or sequence is newer.
        res.available = !curIsRotator || (remoteCode > curCode) ||
            (remoteCode == curCode && rotatorSeq(res.remoteLabel) > rotatorSeq(curLabel));
    } else {
        // Switching from Rotator -> Stable always pulls the latest stable release;
        // on Stable -> Stable, update when remote buildCode is newer.
        res.available = curIsRotator || (remoteCode > curCode);
    }
    return res;
}

UpdateCheckResult CheckForRotatorUpdate() {
    return CheckForUpdateChannel(true);
}

void CleanupStagedUpdateBackups() {
    wchar_t exePath[MAX_PATH]{};
    DWORD len = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) return;
    std::wstring exeFull(exePath, len);
    std::wstring installDir = exeFull.substr(0, exeFull.find_last_of(L"\\/"));
    const wchar_t* patterns[] = { L"NanamiBrowser.exe.old*", L"nanami_core.dll.old*" };
    for (const wchar_t* pat : patterns) {
        WIN32_FIND_DATAW fd{};
        HANDLE h = FindFirstFileW((installDir + L"\\" + pat).c_str(), &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                    DeleteFileW((installDir + L"\\" + fd.cFileName).c_str());
                }
            } while (FindNextFileW(h, &fd));
            FindClose(h);
        }
    }
}

std::wstring LoadLastWebViewArgs() {
    std::wstring path = GetAppDataRoot() + L"\\webview_args.txt";
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs) return {};
    std::string raw((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    while (!raw.empty() && (raw.back() == '\r' || raw.back() == '\n')) raw.pop_back();
    return Utf8ToWide(raw);
}

void SaveLastWebViewArgs(const std::wstring& args) {
    std::wstring root = GetAppDataRoot();
    CreateDirectoryW(root.c_str(), nullptr);
    std::wstring path = root + L"\\webview_args.txt";
    std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
    if (!ofs) return;
    std::string utf8 = WideToUtf8(args);
    ofs.write(utf8.data(), static_cast<std::streamsize>(utf8.size()));
}

bool StageWindowsUpdateInPlace(const std::wstring& zipUrl) {
    std::wstring freshZipUrl = zipUrl;
    if (!freshZipUrl.empty()) {
        freshZipUrl += (freshZipUrl.find(L'?') == std::wstring::npos ? L"?t=" : L"&t=") + std::to_wstring(GetTickCount64());
    }
    std::string zipBytes;
    if (!DownloadUrlFollowRedirects(freshZipUrl, zipBytes)) return false;

    wchar_t tempDir[MAX_PATH]{};
    GetTempPathW(MAX_PATH, tempDir);
    std::wstring stageDir = std::wstring(tempDir) + L"NanamiBrowserUpdate_" + std::to_wstring(GetCurrentProcessId());
    CreateDirectoryW(stageDir.c_str(), nullptr);
    std::wstring zipPath = stageDir + L"\\update.zip";
    std::wstring extractDir = stageDir + L"\\extracted";

    {
        std::ofstream ofs(zipPath, std::ios::binary | std::ios::trunc);
        if (!ofs) return false;
        ofs.write(zipBytes.data(), static_cast<std::streamsize>(zipBytes.size()));
        if (!ofs.good()) return false;
    }

    auto escPsSingle = [](const std::wstring& s) {
        std::wstring out;
        out.reserve(s.size() + 8);
        for (wchar_t ch : s) {
            if (ch == L'\'') out += L"''";
            else out.push_back(ch);
        }
        return out;
    };

    // Extract synchronously using hidden PowerShell (no process kills, zero interruption)
    std::wstring psCmd =
        L"powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -Command \""
        L"if (Test-Path '" + escPsSingle(extractDir) + L"') { Remove-Item -Path '" + escPsSingle(extractDir) + L"' -Recurse -Force -ErrorAction SilentlyContinue }; "
        L"Expand-Archive -Path '" + escPsSingle(zipPath) + L"' -DestinationPath '" + escPsSingle(extractDir) + L"' -Force\"";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    std::vector<wchar_t> mutableCmd(psCmd.begin(), psCmd.end());
    mutableCmd.push_back(L'\0');
    if (!CreateProcessW(nullptr, mutableCmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        return false;
    }
    WaitForSingleObject(pi.hProcess, 45000);
    DWORD exitCode = 1;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    if (exitCode != 0) return false;

    std::wstring newExe = extractDir + L"\\NanamiBrowser.exe";
    std::wstring newDll = extractDir + L"\\nanami_core.dll";
    if (GetFileAttributesW(newExe.c_str()) == INVALID_FILE_ATTRIBUTES ||
        GetFileAttributesW(newDll.c_str()) == INVALID_FILE_ATTRIBUTES) {
        return false;
    }

    wchar_t exePath[MAX_PATH]{};
    DWORD len = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) return false;
    std::wstring exeFull(exePath, len);
    std::wstring installDir = exeFull.substr(0, exeFull.find_last_of(L"\\/"));

    // Windows allows renaming a running .exe/.dll in-place; new launches immediately pick up the new binaries!
    std::wstring stamp = std::to_wstring(GetTickCount64());
    std::wstring curExe = installDir + L"\\NanamiBrowser.exe";
    std::wstring curDll = installDir + L"\\nanami_core.dll";
    std::wstring bakExe = curExe + L".old." + stamp;
    std::wstring bakDll = curDll + L".old." + stamp;

    if (!MoveFileExW(curExe.c_str(), bakExe.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        return false;
    }
    if (!MoveFileExW(curDll.c_str(), bakDll.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        MoveFileExW(bakExe.c_str(), curExe.c_str(), MOVEFILE_REPLACE_EXISTING);
        return false;
    }
    if (!CopyFileW(newExe.c_str(), curExe.c_str(), FALSE) ||
        !CopyFileW(newDll.c_str(), curDll.c_str(), FALSE)) {
        MoveFileExW(bakExe.c_str(), curExe.c_str(), MOVEFILE_REPLACE_EXISTING);
        MoveFileExW(bakDll.c_str(), curDll.c_str(), MOVEFILE_REPLACE_EXISTING);
        return false;
    }

    // Remove Zone.Identifier ADS if present so SmartScreen/Windows doesn't prompt on next launch
    DeleteFileW((curExe + L":Zone.Identifier").c_str());
    DeleteFileW((curDll + L":Zone.Identifier").c_str());
    return true;
}

bool DownloadAndLaunchSelfUpdate(const std::wstring& zipUrl) {
    std::wstring freshZipUrl = zipUrl;
    if (!freshZipUrl.empty()) {
        freshZipUrl += (freshZipUrl.find(L'?') == std::wstring::npos ? L"?t=" : L"&t=") + std::to_wstring(GetTickCount64());
    }
    std::string zipBytes;
    if (!DownloadUrlFollowRedirects(freshZipUrl, zipBytes)) return false;

    wchar_t tempDir[MAX_PATH]{};
    GetTempPathW(MAX_PATH, tempDir);
    std::wstring stageDir = std::wstring(tempDir) + L"NanamiBrowserUpdate";
    CreateDirectoryW(stageDir.c_str(), nullptr);
    std::wstring zipPath = stageDir + L"\\update.zip";

    {
        std::ofstream ofs(zipPath, std::ios::binary | std::ios::trunc);
        if (!ofs) return false;
        ofs.write(zipBytes.data(), static_cast<std::streamsize>(zipBytes.size()));
        if (!ofs.good()) return false;
    }

    wchar_t exePath[MAX_PATH]{};
    DWORD len = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) return false;
    std::wstring exeFull(exePath, len);
    std::wstring installDir = exeFull.substr(0, exeFull.find_last_of(L"\\/"));

    auto escPsSingleUtf8 = [](const std::wstring& s) {
        std::string u = WideToUtf8(s);
        std::string out;
        out.reserve(u.size() + 8);
        for (char c : u) {
            if (c == '\'') out += "''";
            else out.push_back(c);
        }
        return out;
    };

    std::wstring psPath = stageDir + L"\\apply_update.ps1";
    {
        std::ofstream ps(psPath, std::ios::binary | std::ios::trunc);
        if (!ps) return false;
        std::string sStage = escPsSingleUtf8(stageDir);
        std::string sZip = escPsSingleUtf8(zipPath);
        std::string sInstall = escPsSingleUtf8(installDir);
        std::string sExe = escPsSingleUtf8(exeFull);
        std::string script =
            "Start-Sleep -Milliseconds 500\n"
            "for ($i = 0; $i -lt 15; $i++) {\n"
            "  $procs = Get-Process -Name NanamiBrowser,yt-dlp,ffmpeg -ErrorAction SilentlyContinue\n"
            "  if (-not $procs) { break }\n"
            "  $procs | Stop-Process -Force -ErrorAction SilentlyContinue\n"
            "  Start-Sleep -Milliseconds 250\n"
            "}\n"
            "$extract = '" + sStage + "\\extracted'\n"
            "if (Test-Path $extract) { Remove-Item -Path $extract -Recurse -Force -ErrorAction SilentlyContinue }\n"
            "Expand-Archive -Path '" + sZip + "' -DestinationPath $extract -Force\n"
            "for ($k = 0; $k -lt 12; $k++) {\n"
            "  try {\n"
            "    Copy-Item \"$extract\\NanamiBrowser.exe\" '" + sInstall + "\\NanamiBrowser.exe' -Force -ErrorAction Stop\n"
            "    Copy-Item \"$extract\\nanami_core.dll\" '" + sInstall + "\\nanami_core.dll' -Force -ErrorAction Stop\n"
            "    break\n"
            "  } catch {\n"
            "    Get-Process -Name NanamiBrowser -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue\n"
            "    Start-Sleep -Milliseconds 300\n"
            "  }\n"
            "}\n"
            "Unblock-File -Path '" + sInstall + "\\NanamiBrowser.exe', '" + sInstall + "\\nanami_core.dll' -ErrorAction SilentlyContinue\n"
            "for ($w = 0; $w -lt 10; $w++) {\n"
            "  $wv = Get-CimInstance Win32_Process -Filter \"Name = 'msedgewebview2.exe'\" -ErrorAction SilentlyContinue | Where-Object { $_.CommandLine -like '*NanamiBrowser*EBWebView*' }\n"
            "  if (-not $wv) { break }\n"
            "  Start-Sleep -Milliseconds 250\n"
            "}\n"
            "Start-Process '" + sExe + "'\n";
        ps.write(script.data(), static_cast<std::streamsize>(script.size()));
    }

    std::wstring cmd = L"powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File \"" + psPath + L"\"";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    std::vector<wchar_t> mutableCmd(cmd.begin(), cmd.end());
    mutableCmd.push_back(L'\0');
    if (CreateProcessW(nullptr, mutableCmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        return true;
    }
    return false;
}

namespace {

std::wstring ScriptsStateIniPath() {
    return EnsureSubdir(L"") + L"\\scripts_state.ini";
}

bool EndsWithNoCase(const std::wstring& str, const std::wstring& suffix) {
    if (str.size() < suffix.size()) return false;
    std::wstring tail = ToLowerW(str.substr(str.size() - suffix.size()));
    return tail == ToLowerW(suffix);
}

std::wstring TrimW(std::wstring s) {
    while (!s.empty() && (s.front() == L' ' || s.front() == L'\t' || s.front() == L'\r' || s.front() == L'\n')) {
        s.erase(s.begin());
    }
    while (!s.empty() && (s.back() == L' ' || s.back() == L'\t' || s.back() == L'\r' || s.back() == L'\n')) {
        s.pop_back();
    }
    return s;
}

bool WildcardMatch(const std::wstring& pat, const std::wstring& text) {
    size_t pi = 0, ti = 0;
    size_t starIdx = std::wstring::npos;
    size_t matchIdx = 0;
    while (ti < text.size()) {
        if (pi < pat.size() && pat[pi] == text[ti]) {
            ++pi;
            ++ti;
        } else if (pi < pat.size() && pat[pi] == L'*') {
            starIdx = pi++;
            matchIdx = ti;
        } else if (starIdx != std::wstring::npos) {
            pi = starIdx + 1;
            ti = ++matchIdx;
        } else {
            return false;
        }
    }
    while (pi < pat.size() && pat[pi] == L'*') ++pi;
    return pi == pat.size();
}

std::wstring ExtractHostFromUrl(const std::wstring& url) {
    size_t start = url.find(L"://");
    start = (start == std::wstring::npos) ? 0 : start + 3;
    size_t end = url.find_first_of(L"/:?#", start);
    if (end == std::wstring::npos) end = url.size();
    return ToLowerW(url.substr(start, end - start));
}

void ParseScriptMetadata(const std::wstring& code, UserScriptEntry& entry) {
    std::wistringstream iss(code);
    std::wstring line;
    int scanned = 0;
    while (std::getline(iss, line) && scanned < 45) {
        ++scanned;
        std::wstring trimmed = TrimW(line);
        // Strip leading comment markers: //, /*, *
        if (trimmed.rfind(L"//", 0) == 0) trimmed = TrimW(trimmed.substr(2));
        else if (trimmed.rfind(L"/*", 0) == 0) trimmed = TrimW(trimmed.substr(2));
        else if (!trimmed.empty() && trimmed[0] == L'*') trimmed = TrimW(trimmed.substr(1));

        // Strip trailing */
        size_t closeBlock = trimmed.find(L"*/");
        if (closeBlock != std::wstring::npos) trimmed = TrimW(trimmed.substr(0, closeBlock));

        auto extractTag = [&](const std::wstring& tag, std::wstring& outVal) -> bool {
            if (trimmed.size() > tag.size() && ToLowerW(trimmed.substr(0, tag.size())) == tag &&
                (trimmed[tag.size()] == L' ' || trimmed[tag.size()] == L'\t')) {
                outVal = TrimW(trimmed.substr(tag.size()));
                return !outVal.empty();
            }
            return false;
        };

        std::wstring val;
        if (extractTag(L"@name", val)) {
            entry.name = val;
        } else if (extractTag(L"@match", val) || extractTag(L"@include", val)) {
            entry.matches.push_back(val);
        }
    }

    if (entry.name.empty()) {
        std::wstring stem = entry.id;
        if (EndsWithNoCase(stem, L".user.css")) stem = stem.substr(0, stem.size() - 9);
        else if (EndsWithNoCase(stem, L".user.js")) stem = stem.substr(0, stem.size() - 8);
        else {
            size_t dot = stem.find_last_of(L'.');
            if (dot != std::wstring::npos) stem = stem.substr(0, dot);
        }
        entry.name = stem;
    }

    if (entry.matches.empty()) {
        entry.matches.push_back(L"*://*/*");
    }

    entry.matchLabel = entry.matches[0];
    if (entry.matchLabel == L"*://*/*" || entry.matchLabel == L"<all_urls>" || entry.matchLabel == L"*") {
        entry.matchLabel = L"All sites";
    }
}

} // namespace

std::wstring GetScriptsFolderPath() {
    return EnsureSubdir(L"scripts");
}

void EnsureStarterScriptsExist() {
    std::wstring dir = GetScriptsFolderPath();
    std::wstring sentinel = dir + L"\\.seeded";
    if (GetFileAttributesW(sentinel.c_str()) != INVALID_FILE_ATTRIBUTES) return;

    struct Starter {
        const wchar_t* filename;
        const char* content;
    };
    const Starter starters[] = {
        {
            L"dark-slim-scrollbar.user.css",
            "/* ==UserStyle==\n"
            " * @name Dark Slim Scrollbar\n"
            " * @match *://*/*\n"
            " * ==/UserStyle== */\n\n"
            "::-webkit-scrollbar { width: 8px; height: 8px; }\n"
            "::-webkit-scrollbar-track { background: #0d0e12; }\n"
            "::-webkit-scrollbar-thumb { background: #2c3140; border-radius: 6px; }\n"
            "::-webkit-scrollbar-thumb:hover { background: #3e91ff; }\n"
        },
        {
            L"youtube-hide-shorts.user.css",
            "/* ==UserStyle==\n"
            " * @name Hide YouTube Shorts\n"
            " * @match *://*.youtube.com/*\n"
            " * ==/UserStyle== */\n\n"
            "ytd-rich-shelf-renderer[is-shorts],\n"
            "ytd-reel-shelf-renderer,\n"
            "a[title=\"Shorts\"] {\n"
            "  display: none !important;\n"
            "}\n"
        }
    };

    for (const auto& s : starters) {
        std::wstring path = dir + L"\\" + s.filename;
        if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
            std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
            if (ofs) ofs << s.content;
            // Starter samples begin OFF so nothing alters pages until Senpai toggles them on
            WritePrivateProfileStringW(L"Enabled", s.filename, L"0", ScriptsStateIniPath().c_str());
        }
    }

    std::ofstream mark(sentinel, std::ios::binary | std::ios::trunc);
    if (mark) mark << "1\n";
}

std::vector<UserScriptEntry> LoadUserScripts() {
    EnsureStarterScriptsExist();
    std::vector<UserScriptEntry> out;
    std::wstring dir = GetScriptsFolderPath();
    std::wstring pattern = dir + L"\\*";

    WIN32_FIND_DATAW fd{};
    HANDLE hFind = FindFirstFileW(pattern.c_str(), &fd);
    if (hFind == INVALID_HANDLE_VALUE) return out;

    std::wstring ini = ScriptsStateIniPath();
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        std::wstring fname(fd.cFileName);
        if (fname.empty() || fname[0] == L'.') continue;

        bool isCss = EndsWithNoCase(fname, L".css");
        bool isJs = EndsWithNoCase(fname, L".js");
        if (!isCss && !isJs) continue;

        std::wstring fullPath = dir + L"\\" + fname;
        std::ifstream ifs(fullPath, std::ios::binary);
        if (!ifs) continue;
        std::string raw((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());

        UserScriptEntry entry;
        entry.id = fname;
        entry.isCss = isCss;
        entry.fullPath = fullPath;
        entry.enabled = GetPrivateProfileIntW(L"Enabled", fname.c_str(), 1, ini.c_str()) != 0;
        entry.code = Utf8ToWide(raw);
        ParseScriptMetadata(entry.code, entry);
        out.push_back(std::move(entry));
    } while (FindNextFileW(hFind, &fd));

    FindClose(hFind);
    std::sort(out.begin(), out.end(), [](const UserScriptEntry& a, const UserScriptEntry& b) {
        if (a.enabled != b.enabled) return a.enabled > b.enabled;
        return ToLowerW(a.name) < ToLowerW(b.name);
    });
    return out;
}

bool SetUserScriptEnabled(const std::wstring& id, bool enabled) {
    if (id.empty()) return false;
    return WritePrivateProfileStringW(L"Enabled", id.c_str(), enabled ? L"1" : L"0", ScriptsStateIniPath().c_str()) != FALSE;
}

bool DoesScriptMatchUrl(const UserScriptEntry& script, const std::wstring& url) {
    if (url.empty() || url == L"about:blank" || url.rfind(L"data:", 0) == 0) return false;
    std::wstring lowUrl = ToLowerW(url);
    std::wstring urlHost = ExtractHostFromUrl(lowUrl);

    for (const auto& rawPat : script.matches) {
        std::wstring pat = ToLowerW(TrimW(rawPat));
        if (pat.empty()) continue;
        if (pat == L"*" || pat == L"*://*/*" || pat == L"<all_urls>" || pat == L"http*://*/*") {
            return true;
        }
        // Plain domain pattern like "youtube.com"
        if (pat.find(L':') == std::wstring::npos && pat.find(L'/') == std::wstring::npos && pat.find(L'*') == std::wstring::npos) {
            if (urlHost == pat || (urlHost.size() > pat.size() && urlHost.compare(urlHost.size() - pat.size(), pat.size(), pat) == 0 && urlHost[urlHost.size() - pat.size() - 1] == L'.')) {
                return true;
            }
            continue;
        }
        if (WildcardMatch(pat, lowUrl)) return true;
        // Tampermonkey rule: "*://*.example.com/*" should also match "https://example.com/..."
        size_t subPos = pat.find(L"://*.");
        if (subPos != std::wstring::npos) {
            std::wstring apexPat = pat.substr(0, subPos + 3) + pat.substr(subPos + 5);
            if (WildcardMatch(apexPat, lowUrl)) return true;
        }
    }
    return false;
}

std::wstring CreateNewUserScript(bool isCss, const std::wstring& hostHint) {
    std::wstring dir = GetScriptsFolderPath();
    std::wstring cleanHost = ToLowerW(hostHint);
    std::wstring safeStem;
    for (wchar_t ch : cleanHost) {
        if ((ch >= L'a' && ch <= L'z') || (ch >= L'0' && ch <= L'9')) safeStem.push_back(ch);
        else if (ch == L'.' || ch == L'-') safeStem.push_back(L'-');
    }
    if (safeStem.empty()) safeStem = L"custom";

    std::wstring ext = isCss ? L".user.css" : L".user.js";
    std::wstring fname;
    std::wstring fullPath;
    for (int i = 1; i <= 99; ++i) {
        fname = safeStem + (i == 1 ? L"" : (L"-" + std::to_wstring(i))) + ext;
        fullPath = dir + L"\\" + fname;
        if (GetFileAttributesW(fullPath.c_str()) == INVALID_FILE_ATTRIBUTES) break;
    }

    std::wstring matchStr = cleanHost.empty() ? L"*://*/*" : (L"*://*." + cleanHost + L"/*");
    std::wstring displayName = (cleanHost.empty() ? L"Custom " : (cleanHost + L" ")) + (isCss ? L"Style" : L"Script");

    std::string body;
    if (isCss) {
        body = "/* ==UserStyle==\n"
               " * @name " + WideToUtf8(displayName) + "\n"
               " * @match " + WideToUtf8(matchStr) + "\n"
               " * ==/UserStyle== */\n\n"
               "/* Write your CSS below */\n"
               "body {\n"
               "}\n";
    } else {
        body = "// ==UserScript==\n"
               "// @name " + WideToUtf8(displayName) + "\n"
               "// @match " + WideToUtf8(matchStr) + "\n"
               "// ==/UserScript==\n\n"
               "// Available helpers: GM_addStyle(css), GM_getValue(k, def), GM_setValue(k, v)\n"
               "console.log('[Nanami Script] Loaded:', '" + WideToUtf8(displayName) + "');\n";
    }

    std::ofstream ofs(fullPath, std::ios::binary | std::ios::trunc);
    if (!ofs) return {};
    ofs.write(body.data(), static_cast<std::streamsize>(body.size()));
    WritePrivateProfileStringW(L"Enabled", fname.c_str(), L"1", ScriptsStateIniPath().c_str());
    return fullPath;
}

bool SaveUserScriptContent(const std::wstring& id, const std::wstring& newCode) {
    if (id.empty()) return false;
    std::wstring path = GetScriptsFolderPath() + L"\\" + id;
    std::string utf8 = WideToUtf8(newCode);
    std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
    if (!ofs) return false;
    ofs.write(utf8.data(), static_cast<std::streamsize>(utf8.size()));
    return ofs.good();
}

bool ImportUserScriptFile(const std::wstring& srcPath) {
    if (srcPath.empty()) return false;
    size_t slash = srcPath.find_last_of(L"\\/");
    std::wstring fname = (slash == std::wstring::npos) ? srcPath : srcPath.substr(slash + 1);
    if (fname.empty()) return false;
    if (!EndsWithNoCase(fname, L".js") && !EndsWithNoCase(fname, L".css")) return false;

    std::wstring dstPath = GetScriptsFolderPath() + L"\\" + fname;
    if (!CopyFileW(srcPath.c_str(), dstPath.c_str(), FALSE)) return false;
    WritePrivateProfileStringW(L"Enabled", fname.c_str(), L"1", ScriptsStateIniPath().c_str());
    return true;
}

bool DeleteUserScript(const std::wstring& id) {
    if (id.empty()) return false;
    std::wstring path = GetScriptsFolderPath() + L"\\" + id;
    WritePrivateProfileStringW(L"Enabled", id.c_str(), nullptr, ScriptsStateIniPath().c_str());
    return DeleteFileW(path.c_str()) != FALSE;
}

namespace {

std::wstring ElementModsFilePath() {
    return EnsureSubdir(L"") + L"\\element_mods.tsv";
}

std::wstring EscapeElModTsv(const std::wstring& in) {
    std::wstring out;
    out.reserve(in.size() + 8);
    for (wchar_t ch : in) {
        switch (ch) {
            case L'\\': out += L"\\\\"; break;
            case L'\t': out += L"\\t"; break;
            case L'\r': out += L"\\r"; break;
            case L'\n': out += L"\\n"; break;
            default: out.push_back(ch); break;
        }
    }
    return out;
}

std::wstring UnescapeElModTsv(const std::wstring& in) {
    std::wstring out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); ++i) {
        if (in[i] == L'\\' && i + 1 < in.size()) {
            wchar_t nxt = in[i + 1];
            if (nxt == L'\\') { out.push_back(L'\\'); ++i; continue; }
            if (nxt == L't') { out.push_back(L'\t'); ++i; continue; }
            if (nxt == L'r') { out.push_back(L'\r'); ++i; continue; }
            if (nxt == L'n') { out.push_back(L'\n'); ++i; continue; }
        }
        out.push_back(in[i]);
    }
    return out;
}

bool SaveAllElementMods(const std::vector<ElementModEntry>& entries) {
    std::string body;
    for (const auto& e : entries) {
        if (e.id.empty() || e.host.empty() || e.selector.empty()) continue;
        std::wstring line =
            EscapeElModTsv(e.id) + L"\t" +
            EscapeElModTsv(e.host) + L"\t" +
            EscapeElModTsv(e.selector) + L"\t" +
            EscapeElModTsv(e.action) + L"\t" +
            EscapeElModTsv(e.mode) + L"\t" +
            EscapeElModTsv(e.content) + L"\t" +
            EscapeElModTsv(e.css) + L"\t" +
            EscapeElModTsv(e.label) + L"\n";
        body += WideToUtf8(line);
    }
    std::ofstream ofs(ElementModsFilePath(), std::ios::binary | std::ios::trunc);
    if (!ofs) return false;
    ofs.write(body.data(), static_cast<std::streamsize>(body.size()));
    return ofs.good();
}

std::wstring GenerateElementModId() {
    static unsigned long s_counter = 0;
    ULONGLONG ticks = GetTickCount64();
    ++s_counter;
    return L"m" + std::to_wstring(ticks) + L"_" + std::to_wstring(s_counter);
}

} // namespace

std::wstring NormalizeElementModHost(const std::wstring& urlOrHost) {
    std::wstring s = TrimW(urlOrHost);
    if (s.empty()) return {};
    if (s.find(L"://") != std::wstring::npos) {
        s = ExtractHostFromUrl(s);
    } else {
        size_t end = s.find_first_of(L"/:?#");
        if (end != std::wstring::npos) s = s.substr(0, end);
        s = ToLowerW(s);
    }
    if (s.rfind(L"www.", 0) == 0 && s.find(L'.', 4) != std::wstring::npos) {
        s = s.substr(4);
    }
    return s;
}

std::vector<ElementModEntry> LoadElementMods() {
    std::vector<ElementModEntry> out;
    std::ifstream ifs(ElementModsFilePath(), std::ios::binary);
    if (!ifs) return out;
    std::string raw((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    if (raw.empty()) return out;

    std::wstring wide = Utf8ToWide(raw);
    std::wistringstream iss(wide);
    std::wstring line;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == L'\r') line.pop_back();
        if (line.empty()) continue;

        std::vector<std::wstring> cols;
        size_t start = 0;
        while (true) {
            size_t tab = line.find(L'\t', start);
            if (tab == std::wstring::npos) {
                cols.push_back(UnescapeElModTsv(line.substr(start)));
                break;
            }
            cols.push_back(UnescapeElModTsv(line.substr(start, tab - start)));
            start = tab + 1;
        }
        if (cols.size() < 4) continue;

        ElementModEntry e;
        e.id = cols[0];
        e.host = NormalizeElementModHost(cols[1]);
        e.selector = cols[2];
        e.action = (cols[3] == L"delete") ? L"delete" : L"modify";
        e.mode = (cols.size() > 4) ? cols[4] : L"";
        e.content = (cols.size() > 5) ? cols[5] : L"";
        e.css = (cols.size() > 6) ? cols[6] : L"";
        e.label = (cols.size() > 7) ? cols[7] : L"";
        if (!e.id.empty() && !e.host.empty() && !e.selector.empty()) {
            out.push_back(std::move(e));
        }
    }
    return out;
}

std::vector<ElementModEntry> LoadElementModsForHost(const std::wstring& urlOrHost) {
    std::wstring target = NormalizeElementModHost(urlOrHost);
    std::vector<ElementModEntry> out;
    if (target.empty()) return out;
    for (auto& e : LoadElementMods()) {
        if (e.host == target) out.push_back(std::move(e));
    }
    return out;
}

bool UpsertElementMod(const ElementModEntry& entry) {
    ElementModEntry clean = entry;
    clean.host = NormalizeElementModHost(clean.host);
    clean.selector = TrimW(clean.selector);
    if (clean.host.empty() || clean.selector.empty()) return false;
    clean.action = (clean.action == L"delete") ? L"delete" : L"modify";
    if (clean.action == L"delete") {
        clean.mode.clear();
        clean.content.clear();
        clean.css.clear();
    } else if (clean.mode != L"text" && clean.mode != L"html") {
        clean.mode.clear();
        clean.content.clear();
    }
    if (clean.label.size() > 80) clean.label = clean.label.substr(0, 80);

    auto all = LoadElementMods();
    bool updated = false;
    for (auto& e : all) {
        if ((!clean.id.empty() && e.id == clean.id) || (e.host == clean.host && e.selector == clean.selector)) {
            if (clean.id.empty()) clean.id = e.id;
            e = clean;
            updated = true;
            break;
        }
    }
    if (!updated) {
        if (clean.id.empty()) clean.id = GenerateElementModId();
        all.push_back(std::move(clean));
    }
    return SaveAllElementMods(all);
}

bool DeleteElementMod(const std::wstring& id) {
    if (id.empty()) return false;
    auto all = LoadElementMods();
    size_t before = all.size();
    all.erase(std::remove_if(all.begin(), all.end(), [&](const ElementModEntry& e) {
        return e.id == id;
    }), all.end());
    if (all.size() == before) return false;
    return SaveAllElementMods(all);
}

bool ClearElementModsForHost(const std::wstring& urlOrHost) {
    std::wstring target = NormalizeElementModHost(urlOrHost);
    if (target.empty()) return false;
    auto all = LoadElementMods();
    size_t before = all.size();
    all.erase(std::remove_if(all.begin(), all.end(), [&](const ElementModEntry& e) {
        return e.host == target;
    }), all.end());
    if (all.size() == before) return false;
    return SaveAllElementMods(all);
}
