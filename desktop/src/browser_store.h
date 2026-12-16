#pragma once

#include <windows.h>
#include <string>
#include <vector>

class CoreBridge;

struct HistoryEntry {
    std::wstring title;
    std::wstring url;
    std::wstring timeLabel;
};

struct BookmarkEntry {
    std::wstring title;
    std::wstring url;
};

struct SpotlightSuggestion {
    std::wstring title;
    std::wstring value; // URL or search query
    bool isSite = false; // true = bookmark/history site, false = search suggestion
};

struct SavedCredential {
    std::wstring siteName;
    std::wstring url;
    std::wstring username;
    std::wstring password;
};

int GetDevicePresetCount();
const wchar_t* GetDevicePresetName(int index);
int GetBrowserPresetCount();
const wchar_t* GetBrowserPresetName(int index);
std::wstring ComposeUserAgent(int deviceIndex, int browserIndex);

std::wstring GetAppDataRoot();

// Settings persistence
int LoadDevicePresetIndex();
void SaveDevicePresetIndex(int index);
int LoadBrowserPresetIndex();
void SaveBrowserPresetIndex(int index);
bool LoadLanSyncEnabled();
void SaveLanSyncEnabled(bool enabled);
bool LoadAgentBridgeEnabled();
void SaveAgentBridgeEnabled(bool enabled);

// Window size, position & maximized state persistence
struct SavedWindowState {
    bool valid = false;
    int left = 0;
    int top = 0;
    int width = 1240;
    int height = 820;
    bool maximized = false;
};
SavedWindowState LoadWindowState();
void SaveWindowState(HWND hwnd);

// Paused adblock domains persistence
void LoadPausedDomainsIntoCore(const CoreBridge& core);
void SavePausedDomainToggle(const std::wstring& host, bool paused);

// History & Bookmarks persistence
void RecordHistoryVisit(const std::wstring& title, const std::wstring& url);
std::vector<HistoryEntry> LoadHistoryEntries(size_t maxCount = 60);
std::vector<BookmarkEntry> LoadBookmarkEntries(size_t maxCount = 200);
void ClearHistoryEntries();

// Spotlight Suggestions (local bookmarks/history + live Bing autocomplete)
std::vector<SpotlightSuggestion> QueryLocalSiteSuggestions(const std::wstring& query, size_t maxCount = 3);
std::vector<SpotlightSuggestion> FetchBingSuggestions(const std::wstring& query, size_t maxCount = 4);

// Password Manager (DPAPI encrypted at rest in %LOCALAPPDATA%\NanamiBrowser\vault.dat)
std::vector<SavedCredential> LoadSavedCredentials();
bool SaveAllCredentials(const std::vector<SavedCredential>& creds);
int ImportCredentialsFromCsv(const std::wstring& csvPath);

// Official plain-text uBlock / EasyList / EasyPrivacy / Peter Lowe filter lists
int LoadCachedFiltersIntoCore(const CoreBridge& core);
bool HasCachedFilterFiles();
int DownloadAndReloadOfficialFilters(const CoreBridge& core);

// Native CSP-proof sitewide translation (auto-detect -> English) via WinHTTP
std::wstring TranslateTextToEnglish(const std::wstring& inputText);
