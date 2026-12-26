#pragma once

#include <string>
#include <string_view>
#include <vector>

enum class NavKind : int {
    Url = 0,
    Search = 1,
    Bang = 2,
    Command = 3
};

struct ResolvedNav {
    std::wstring url;
    std::wstring label;
    NavKind kind = NavKind::Search;
};

struct LanPeerEntry {
    std::wstring deviceName;
    std::wstring platform;
    std::wstring title;
    std::wstring url;
};

struct VaultPeerEntry {
    std::wstring deviceName;
    std::wstring platform;
    std::wstring ip;
    int port = 0;
    int count = 0;
};

struct TorrentSnapshotInfo {
    int id = 0;
    int status = 0;
    int64_t downloadedBytes = 0;
    int64_t totalBytes = 0;
    double downloadSpeedBps = 0.0;
    double uploadSpeedBps = 0.0;
    int peers = 0;
    bool seeding = false;
    std::wstring name;
    std::wstring savePath;
    std::wstring error;
};

class CoreBridge {
public:
    CoreBridge();
    ~CoreBridge();

    CoreBridge(const CoreBridge&) = delete;
    CoreBridge& operator=(const CoreBridge&) = delete;

    bool IsLoaded() const { return m_module != nullptr; }
    ResolvedNav ResolveInput(std::wstring_view raw) const;
    void SetSearchEngine(std::wstring_view name, std::wstring_view urlTemplate) const;
    std::wstring FormatHost(std::wstring_view url) const;
    std::wstring Version() const;

    // Native Nanami Shield (uBlock-syntax ad & tracker blocker)
    int AdblockLoadText(std::string_view utf8Text, bool clearExisting) const;
    bool AdblockShouldBlock(std::wstring_view requestUrl, std::wstring_view pageUrl, int resourceType) const;
    void AdblockSetSitePaused(std::wstring_view host, bool paused) const;
    bool AdblockIsSitePaused(std::wstring_view host) const;
    std::wstring AdblockGetCosmeticCss(std::wstring_view pageUrl) const;
    int AdblockRuleCount() const;

    // Local Wi-Fi LAN Device Sync
    void SyncStart(std::wstring_view deviceName, std::wstring_view platform) const;
    void SyncSetEnabled(bool enabled) const;
    bool SyncIsEnabled() const;
    void SyncAnnounce(std::wstring_view url, std::wstring_view title) const;
    std::vector<LanPeerEntry> SyncGetPeers() const;

    // Encrypted Local LAN Password Vault Sync (6-digit pairing PIN)
    int VaultShareStart(const std::wstring& credsTsv, int count, std::wstring& outCode) const;
    void VaultShareStop() const;
    bool VaultShareIsActive() const;
    std::vector<VaultPeerEntry> VaultGetPeers() const;
    // Returns 0 on success, -2 on wrong/expired PIN, -3 on network error
    int VaultPull(const std::wstring& ip, int port, const std::wstring& code, std::wstring& outTsv) const;
    std::wstring SyncLocalIp() const;
    int VaultReceiveStart(std::wstring& outCode, std::wstring& outIp) const;
    void VaultReceiveStop() const;
    bool VaultReceiveIsActive() const;
    bool VaultTakeReceived(std::wstring& outTsv) const;
    int VaultPush(const std::wstring& ip, int port, const std::wstring& code, const std::wstring& credsTsv) const;

    // Built-in BitTorrent engine (librqbit in nanami-core)
    int TorrentAdd(std::wstring_view source, std::wstring_view outputDir, std::wstring* outError = nullptr) const;
    bool TorrentPause(int id) const;
    bool TorrentResume(int id) const;
    bool TorrentCancel(int id) const;
    bool TorrentDelete(int id, bool deleteFiles) const;
    void TorrentSetSeedingAllowed(bool allowed) const;
    std::vector<TorrentSnapshotInfo> TorrentList() const;

private:
    using FnResolve = int (*)(const char*, char*, size_t, char*, size_t, int*);
    using FnSetSearchEngine = int (*)(const char*, const char*);
    using FnFormatHost = int (*)(const char*, char*, size_t);
    using FnVersion = int (*)(char*, size_t);

    using FnAdblockLoad = int (*)(const char*, int);
    using FnAdblockBlock = int (*)(const char*, const char*, int);
    using FnAdblockSetPaused = int (*)(const char*, int);
    using FnAdblockIsPaused = int (*)(const char*);
    using FnAdblockCss = int (*)(const char*, char*, size_t);
    using FnAdblockCount = int (*)();

    using FnSyncStart = void (*)(const char*, const char*);
    using FnSyncSetEnabled = void (*)(int);
    using FnSyncIsEnabled = int (*)();
    using FnSyncAnnounce = void (*)(const char*, const char*);
    using FnSyncPeers = int (*)(char*, size_t);

    using FnVaultShareStart = int (*)(const char*, int, char*, size_t);
    using FnVaultShareStop = void (*)();
    using FnVaultShareActive = int (*)();
    using FnVaultPeers = int (*)(char*, size_t);
    using FnVaultPull = int (*)(const char*, int, const char*, char*, size_t);
    using FnSyncLocalIp = int (*)(char*, size_t);
    using FnVaultReceiveStart = int (*)(char*, size_t, char*, size_t);
    using FnVaultReceiveStop = void (*)();
    using FnVaultReceiveActive = int (*)();
    using FnVaultTakeReceived = int (*)(char*, size_t);
    using FnVaultPush = int (*)(const char*, int, const char*, const char*);

    using FnTorrentAdd = int (*)(const char*, const char*, char*, size_t);
    using FnTorrentPause = int (*)(int);
    using FnTorrentResume = int (*)(int);
    using FnTorrentCancel = int (*)(int);
    using FnTorrentDelete = int (*)(int, int);
    using FnTorrentSetSeeding = int (*)(int);
    using FnTorrentList = int (*)(char*, size_t);

    void* m_module = nullptr;
    FnResolve m_resolve = nullptr;
    FnSetSearchEngine m_setSearchEngine = nullptr;
    FnFormatHost m_formatHost = nullptr;
    FnVersion m_version = nullptr;

    FnAdblockLoad m_adblockLoad = nullptr;
    FnAdblockBlock m_adblockBlock = nullptr;
    FnAdblockSetPaused m_adblockSetPaused = nullptr;
    FnAdblockIsPaused m_adblockIsPaused = nullptr;
    FnAdblockCss m_adblockCss = nullptr;
    FnAdblockCount m_adblockCount = nullptr;

    FnSyncStart m_syncStart = nullptr;
    FnSyncSetEnabled m_syncSetEnabled = nullptr;
    FnSyncIsEnabled m_syncIsEnabled = nullptr;
    FnSyncAnnounce m_syncAnnounce = nullptr;
    FnSyncPeers m_syncPeers = nullptr;

    FnVaultShareStart m_vaultShareStart = nullptr;
    FnVaultShareStop m_vaultShareStop = nullptr;
    FnVaultShareActive m_vaultShareActive = nullptr;
    FnVaultPeers m_vaultPeers = nullptr;
    FnVaultPull m_vaultPull = nullptr;
    FnSyncLocalIp m_syncLocalIp = nullptr;
    FnVaultReceiveStart m_vaultReceiveStart = nullptr;
    FnVaultReceiveStop m_vaultReceiveStop = nullptr;
    FnVaultReceiveActive m_vaultReceiveActive = nullptr;
    FnVaultTakeReceived m_vaultTakeReceived = nullptr;
    FnVaultPush m_vaultPush = nullptr;

    FnTorrentAdd m_torrentAdd = nullptr;
    FnTorrentPause m_torrentPause = nullptr;
    FnTorrentResume m_torrentResume = nullptr;
    FnTorrentCancel m_torrentCancel = nullptr;
    FnTorrentDelete m_torrentDelete = nullptr;
    FnTorrentSetSeeding m_torrentSetSeeding = nullptr;
    FnTorrentList m_torrentList = nullptr;
};

std::string WideToUtf8(std::wstring_view w);
std::wstring Utf8ToWide(std::string_view s);
