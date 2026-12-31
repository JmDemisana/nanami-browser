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
bool LoadSidebarOnRight();
void SaveSidebarOnRight(bool onRight);
bool LoadOsAutofillEnabled();
void SaveOsAutofillEnabled(bool enabled);
bool LoadAlwaysFocusEnabled();
void SaveAlwaysFocusEnabled(bool enabled);
bool LoadGlobalSpotlightEnabled();
void SaveGlobalSpotlightEnabled(bool enabled);
bool LoadAdaptiveSiteSearchEnabled();
void SaveAdaptiveSiteSearchEnabled(bool enabled);
void SetGlobalSpotlightStartupRegistered(bool enable);
bool InstallAntigravitySkillForUser();

// Configurable Search Engines (only Bing and Google as built-in defaults, plus custom user engines)
struct SearchEngineEntry {
    std::wstring id;
    std::wstring name;
    std::wstring urlTemplate;        // uses %s for query (or appends if omitted)
    std::wstring autocompleteSource = L"bing"; // "bing" or "google"
    bool isBuiltIn = false;
};
std::vector<SearchEngineEntry> LoadSearchEngines();
std::wstring LoadActiveSearchEngineId();
void SaveActiveSearchEngineId(const std::wstring& id);
SearchEngineEntry GetActiveSearchEngine();
std::wstring AddCustomSearchEngine(const std::wstring& name, const std::wstring& urlTemplate, const std::wstring& autocompleteSource);
bool UpdateCustomSearchEngineAutocomplete(const std::wstring& id, const std::wstring& autocompleteSource);
bool DeleteCustomSearchEngine(const std::wstring& id);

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

// Paused adblock domains persistence + separate YouTube adblock toggle
void LoadPausedDomainsIntoCore(const CoreBridge& core);
void SavePausedDomainToggle(const std::wstring& host, bool paused);
bool LoadYouTubeAdblockEnabled();
void SaveYouTubeAdblockEnabled(bool enabled);
bool LoadAntiAdblockStealthEnabled();
void SaveAntiAdblockStealthEnabled(bool enabled);
bool LoadSkipTimersEnabled();
void SaveSkipTimersEnabled(bool enabled);
bool LoadSeedTorrentsOnWifiEnabled();
void SaveSeedTorrentsOnWifiEnabled(bool enabled);
bool LoadSingleNodeDownloadEnabled();
void SaveSingleNodeDownloadEnabled(bool enabled);
bool LoadAskDownloadLocation();
void SaveAskDownloadLocation(bool enabled);
std::wstring LoadCustomDownloadsFolder();
void SaveCustomDownloadsFolder(const std::wstring& folderPath);

// History & Bookmarks persistence
void RecordHistoryVisit(const std::wstring& title, const std::wstring& url);
std::vector<HistoryEntry> LoadHistoryEntries(size_t maxCount = 60);
std::vector<BookmarkEntry> LoadBookmarkEntries(size_t maxCount = 200);
bool AddBookmarkEntry(const std::wstring& title, const std::wstring& url);
bool DeleteBookmarkEntry(const std::wstring& url);
void ClearHistoryEntries();

// Adaptive Site Search & Learned Search Pages (Desktop Spotlight Ctrl+Space)
struct SiteSearchContext {
    std::wstring siteName;
    std::wstring host;
    std::wstring urlTemplate; // uses %s for encoded query
    bool valid() const { return !siteName.empty() && !urlTemplate.empty(); }
};
SiteSearchContext ResolveBuiltInSiteSearch(const std::wstring& pageUrl);
std::vector<SiteSearchContext> GetBuiltInSiteSearchList();
SiteSearchContext FindLearnedOrCustomSiteSearch(const std::wstring& pageUrl);
SiteSearchContext DetectSearchPageFromUrl(const std::wstring& pageUrl);
bool SiteMatchesActiveDefaultEngine(const SiteSearchContext& ctx);
bool SiteAlreadyHasConfiguredSearch(const std::wstring& pageUrl);
std::wstring BuildSiteSearchUrl(const std::wstring& urlTemplate, const std::wstring& query);
std::vector<SiteSearchContext> LoadLearnedSiteSearches();
void SaveLearnedSiteSearch(const std::wstring& host, const std::wstring& siteName, const std::wstring& urlTemplate);
bool DeleteLearnedSiteSearch(const std::wstring& host);
bool IsSiteSearchPromptIgnored(const std::wstring& host);
std::vector<std::wstring> LoadIgnoredSiteSearchPromptHosts();
void SaveIgnoredSiteSearchPromptHost(const std::wstring& host);
bool RemoveIgnoredSiteSearchPromptHost(const std::wstring& host);
std::vector<std::wstring> LoadDisabledSiteSearchHosts();
bool IsSiteSearchDisabledForHost(const std::wstring& host);
void SetSiteSearchDisabledForHost(const std::wstring& host, bool disabled);

// Spotlight Suggestions (local bookmarks/history + live Bing autocomplete)
std::vector<SpotlightSuggestion> QueryLocalSiteSuggestions(const std::wstring& query, size_t maxCount = 3);
std::vector<SpotlightSuggestion> FetchBingSuggestions(const std::wstring& query, size_t maxCount = 4);
std::wstring ExtractSearchQueryFromUrl(const std::wstring& url, const SiteSearchContext* siteSearch = nullptr);
std::wstring FindBestDomainAutocomplete(const std::wstring& typed);

// Password Manager (DPAPI encrypted at rest in %LOCALAPPDATA%\NanamiBrowser\vault.dat)
std::vector<SavedCredential> LoadSavedCredentials();
bool SaveAllCredentials(const std::vector<SavedCredential>& creds);
int ImportCredentialsFromCsv(const std::wstring& csvPath);
int ExportCredentialsToCsv(const std::wstring& csvPath);
std::wstring SerializeCredentialsToTsv(const std::vector<SavedCredential>& creds);
int MergeMissingCredentialsFromTsv(const std::wstring& tsv, int* outSkipped = nullptr);
// Returns true if saved or updated; false if identical entry already existed
bool UpsertCredential(const SavedCredential& cred, bool* outWasUpdate = nullptr);
std::wstring ExtractRegistrableDomain(const std::wstring& urlOrHost);
bool CredentialMatchesPageUrl(const SavedCredential& cred, const std::wstring& pageUrl);

// Official plain-text uBlock / EasyList / EasyPrivacy / Peter Lowe filter lists
int LoadCachedFiltersIntoCore(const CoreBridge& core);
bool HasCachedFilterFiles();
int DownloadAndReloadOfficialFilters(const CoreBridge& core);

// Native CSP-proof sitewide translation (auto-detect -> targetLang) via WinHTTP
std::wstring TranslateTextToLanguage(const std::wstring& inputText, const std::wstring& targetLang);
std::wstring TranslateTextToEnglish(const std::wstring& inputText);
std::wstring LoadTranslateTargetLang();
void SaveTranslateTargetLang(const std::wstring& lang);
bool IsAutoTranslateSite(const std::wstring& host);
void SetAutoTranslateSite(const std::wstring& host, bool enabled);

// Stable & Rotator build-number update system (mirrors Nanami Anime)
struct UpdateCheckResult {
    bool ok = false;
    bool available = false;
    bool isRotator = true;
    int remoteBuildCode = 0;
    std::wstring remoteLabel;
    std::wstring downloadUrl;
};
int GetInstalledBuildCode();
std::wstring GetInstalledBuildLabel();
int LoadDismissedWhatsNewBuildCode();
void SaveDismissedWhatsNewBuildCode(int buildCode);
UpdateCheckResult CheckForUpdateChannel(bool rotatorChannel);
UpdateCheckResult CheckForRotatorUpdate();
void CleanupStagedUpdateBackups();
std::wstring LoadLastWebViewArgs();
void SaveLastWebViewArgs(const std::wstring& args);
bool StageWindowsUpdateInPlace(const std::wstring& zipUrl);
bool DownloadAndLaunchSelfUpdate(const std::wstring& zipUrl);
bool DownloadUrlBytes(const std::wstring& url, std::string& outBody);

// Built-in UserScripts & UserCSS injector (%LOCALAPPDATA%\NanamiBrowser\scripts\)
struct UserScriptEntry {
    std::wstring id;
    std::wstring name;
    std::wstring matchLabel;
    std::vector<std::wstring> matches;
    bool isCss = false;
    bool enabled = true;
    std::wstring code;
    std::wstring fullPath;
};

std::wstring GetScriptsFolderPath();
void EnsureStarterScriptsExist();
std::vector<UserScriptEntry> LoadUserScripts();
bool SetUserScriptEnabled(const std::wstring& id, bool enabled);
bool DoesScriptMatchUrl(const UserScriptEntry& script, const std::wstring& url);
std::wstring CreateNewUserScript(bool isCss, const std::wstring& hostHint);
bool SaveUserScriptContent(const std::wstring& id, const std::wstring& newCode);
bool ImportUserScriptFile(const std::wstring& srcPath);
bool DeleteUserScript(const std::wstring& id);

// Persistent per-site element modifications & deletions (%LOCALAPPDATA%\NanamiBrowser\element_mods.tsv)
struct ElementModEntry {
    std::wstring id;
    std::wstring host;     // normalized host (lowercase, leading "www." stripped)
    std::wstring selector; // CSS selector
    std::wstring action;   // "delete" or "modify"
    std::wstring mode;     // "", "text", or "html"
    std::wstring content;  // replacement textContent or innerHTML
    std::wstring css;      // custom inline CSS declarations
    std::wstring label;    // human-friendly short preview label
};

std::wstring NormalizeElementModHost(const std::wstring& urlOrHost);
std::vector<ElementModEntry> LoadElementMods();
std::vector<ElementModEntry> LoadElementModsForHost(const std::wstring& urlOrHost);
bool UpsertElementMod(const ElementModEntry& entry);
bool DeleteElementMod(const std::wstring& id);
bool ClearElementModsForHost(const std::wstring& urlOrHost);
