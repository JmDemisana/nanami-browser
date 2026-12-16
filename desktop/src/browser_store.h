#pragma once

#include <string>
#include <vector>

class CoreBridge;

struct HistoryEntry {
    std::wstring title;
    std::wstring url;
    std::wstring timeLabel;
};

struct SavedCredential {
    std::wstring siteName;
    std::wstring url;
    std::wstring username;
    std::wstring password;
};

struct UserAgentPreset {
    const wchar_t* name;
    const wchar_t* uaString; // empty = default WebView2 user agent
};

int GetUserAgentPresetCount();
const UserAgentPreset& GetUserAgentPreset(int index);

std::wstring GetAppDataRoot();

// Settings persistence
int LoadUserAgentPresetIndex();
void SaveUserAgentPresetIndex(int index);
bool LoadLanSyncEnabled();
void SaveLanSyncEnabled(bool enabled);

// Paused adblock domains persistence
void LoadPausedDomainsIntoCore(const CoreBridge& core);
void SavePausedDomainToggle(const std::wstring& host, bool paused);

// History persistence
void RecordHistoryVisit(const std::wstring& title, const std::wstring& url);
std::vector<HistoryEntry> LoadHistoryEntries(size_t maxCount = 60);
void ClearHistoryEntries();

// Password Manager (DPAPI encrypted at rest in %LOCALAPPDATA%\NanamiBrowser\vault.dat)
std::vector<SavedCredential> LoadSavedCredentials();
bool SaveAllCredentials(const std::vector<SavedCredential>& creds);
int ImportCredentialsFromCsv(const std::wstring& csvPath);

// Official plain-text uBlock / EasyList / EasyPrivacy / Peter Lowe filter lists
int LoadCachedFiltersIntoCore(const CoreBridge& core);
bool HasCachedFilterFiles();
int DownloadAndReloadOfficialFilters(const CoreBridge& core);
