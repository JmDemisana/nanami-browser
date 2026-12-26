#include "core_bridge.h"

#include <windows.h>
#include <sstream>
#include <vector>

std::string WideToUtf8(std::wstring_view w) {
    if (w.empty()) return {};
    int needed = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string out(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), needed, nullptr, nullptr);
    return out;
}

std::wstring Utf8ToWide(std::string_view s) {
    if (s.empty()) return {};
    int needed = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (needed <= 0) return {};
    std::wstring out(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), needed);
    return out;
}

CoreBridge::CoreBridge() {
    wchar_t exePath[MAX_PATH]{};
    DWORD len = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    std::wstring dllPath = L"nanami_core.dll";
    if (len > 0 && len < MAX_PATH) {
        std::wstring full(exePath, len);
        size_t slash = full.find_last_of(L"\\/");
        if (slash != std::wstring::npos) {
            dllPath = full.substr(0, slash + 1) + L"nanami_core.dll";
        }
    }

    HMODULE mod = LoadLibraryW(dllPath.c_str());
    if (!mod) {
        mod = LoadLibraryW(L"nanami_core.dll");
    }
    if (mod) {
        m_module = mod;
        m_resolve = reinterpret_cast<FnResolve>(GetProcAddress(mod, "nanami_resolve_input"));
        m_setSearchEngine = reinterpret_cast<FnSetSearchEngine>(GetProcAddress(mod, "nanami_set_search_engine"));
        m_formatHost = reinterpret_cast<FnFormatHost>(GetProcAddress(mod, "nanami_format_host"));
        m_version = reinterpret_cast<FnVersion>(GetProcAddress(mod, "nanami_core_version"));

        m_adblockLoad = reinterpret_cast<FnAdblockLoad>(GetProcAddress(mod, "nanami_adblock_load_text"));
        m_adblockBlock = reinterpret_cast<FnAdblockBlock>(GetProcAddress(mod, "nanami_adblock_should_block"));
        m_adblockSetPaused = reinterpret_cast<FnAdblockSetPaused>(GetProcAddress(mod, "nanami_adblock_set_site_paused"));
        m_adblockIsPaused = reinterpret_cast<FnAdblockIsPaused>(GetProcAddress(mod, "nanami_adblock_is_site_paused"));
        m_adblockCss = reinterpret_cast<FnAdblockCss>(GetProcAddress(mod, "nanami_adblock_get_cosmetic_css"));
        m_adblockCount = reinterpret_cast<FnAdblockCount>(GetProcAddress(mod, "nanami_adblock_rule_count"));

        m_syncStart = reinterpret_cast<FnSyncStart>(GetProcAddress(mod, "nanami_sync_start"));
        m_syncSetEnabled = reinterpret_cast<FnSyncSetEnabled>(GetProcAddress(mod, "nanami_sync_set_enabled"));
        m_syncIsEnabled = reinterpret_cast<FnSyncIsEnabled>(GetProcAddress(mod, "nanami_sync_is_enabled"));
        m_syncAnnounce = reinterpret_cast<FnSyncAnnounce>(GetProcAddress(mod, "nanami_sync_announce"));
        m_syncPeers = reinterpret_cast<FnSyncPeers>(GetProcAddress(mod, "nanami_sync_get_peers_tsv"));

        m_vaultShareStart = reinterpret_cast<FnVaultShareStart>(GetProcAddress(mod, "nanami_vault_share_start"));
        m_vaultShareStop = reinterpret_cast<FnVaultShareStop>(GetProcAddress(mod, "nanami_vault_share_stop"));
        m_vaultShareActive = reinterpret_cast<FnVaultShareActive>(GetProcAddress(mod, "nanami_vault_share_is_active"));
        m_vaultPeers = reinterpret_cast<FnVaultPeers>(GetProcAddress(mod, "nanami_vault_get_peers_tsv"));
        m_vaultPull = reinterpret_cast<FnVaultPull>(GetProcAddress(mod, "nanami_vault_pull"));
        m_syncLocalIp = reinterpret_cast<FnSyncLocalIp>(GetProcAddress(mod, "nanami_sync_local_ip"));
        m_vaultReceiveStart = reinterpret_cast<FnVaultReceiveStart>(GetProcAddress(mod, "nanami_vault_receive_start"));
        m_vaultReceiveStop = reinterpret_cast<FnVaultReceiveStop>(GetProcAddress(mod, "nanami_vault_receive_stop"));
        m_vaultReceiveActive = reinterpret_cast<FnVaultReceiveActive>(GetProcAddress(mod, "nanami_vault_receive_is_active"));
        m_vaultTakeReceived = reinterpret_cast<FnVaultTakeReceived>(GetProcAddress(mod, "nanami_vault_take_received"));
        m_vaultPush = reinterpret_cast<FnVaultPush>(GetProcAddress(mod, "nanami_vault_push"));

        m_torrentAdd = reinterpret_cast<FnTorrentAdd>(GetProcAddress(mod, "nanami_torrent_add"));
        m_torrentPause = reinterpret_cast<FnTorrentPause>(GetProcAddress(mod, "nanami_torrent_pause"));
        m_torrentResume = reinterpret_cast<FnTorrentResume>(GetProcAddress(mod, "nanami_torrent_resume"));
        m_torrentCancel = reinterpret_cast<FnTorrentCancel>(GetProcAddress(mod, "nanami_torrent_cancel"));
        m_torrentDelete = reinterpret_cast<FnTorrentDelete>(GetProcAddress(mod, "nanami_torrent_delete"));
        m_torrentSetSeeding = reinterpret_cast<FnTorrentSetSeeding>(GetProcAddress(mod, "nanami_torrent_set_seeding_allowed"));
        m_torrentList = reinterpret_cast<FnTorrentList>(GetProcAddress(mod, "nanami_torrent_list_tsv"));
    }
}

CoreBridge::~CoreBridge() {
    if (m_module) {
        FreeLibrary(static_cast<HMODULE>(m_module));
        m_module = nullptr;
    }
}

ResolvedNav CoreBridge::ResolveInput(std::wstring_view raw) const {
    if (m_resolve) {
        std::string utf8 = WideToUtf8(raw);
        char urlBuf[4096]{};
        char labelBuf[512]{};
        int kindVal = 1;
        if (m_resolve(utf8.c_str(), urlBuf, sizeof(urlBuf), labelBuf, sizeof(labelBuf), &kindVal) == 0) {
            ResolvedNav nav;
            nav.url = Utf8ToWide(urlBuf);
            nav.label = Utf8ToWide(labelBuf);
            nav.kind = static_cast<NavKind>(kindVal);
            return nav;
        }
    }

    std::wstring trimmed(raw);
    while (!trimmed.empty() && iswspace(trimmed.front())) trimmed.erase(trimmed.begin());
    while (!trimmed.empty() && iswspace(trimmed.back())) trimmed.pop_back();
    if (trimmed.empty()) {
        return { L"nanami://command/home", L"Open Start Page", NavKind::Command };
    }
    if (trimmed.rfind(L"http://", 0) == 0 || trimmed.rfind(L"https://", 0) == 0) {
        return { trimmed, L"Open URL", NavKind::Url };
    }
    if (trimmed.find(L' ') == std::wstring::npos && trimmed.find(L'.') != std::wstring::npos) {
        return { L"https://" + trimmed, L"Open " + trimmed, NavKind::Url };
    }
    std::string qUtf8 = WideToUtf8(trimmed);
    std::wstring encoded;
    static const wchar_t kHex[] = L"0123456789ABCDEF";
    for (unsigned char b : qUtf8) {
        if ((b >= 'A' && b <= 'Z') || (b >= 'a' && b <= 'z') || (b >= '0' && b <= '9') || b == '-' || b == '_' || b == '.' || b == '~') {
            encoded.push_back(static_cast<wchar_t>(b));
        } else {
            encoded.push_back(L'%');
            encoded.push_back(kHex[b >> 4]);
            encoded.push_back(kHex[b & 0x0F]);
        }
    }
    return { L"https://www.bing.com/search?q=" + encoded, L"Search Bing", NavKind::Search };
}

void CoreBridge::SetSearchEngine(std::wstring_view name, std::wstring_view urlTemplate) const {
    if (!m_setSearchEngine) return;
    std::string n = WideToUtf8(name);
    std::string t = WideToUtf8(urlTemplate);
    m_setSearchEngine(n.c_str(), t.c_str());
}

std::wstring CoreBridge::FormatHost(std::wstring_view url) const {
    if (m_formatHost) {
        std::string utf8 = WideToUtf8(url);
        char hostBuf[512]{};
        if (m_formatHost(utf8.c_str(), hostBuf, sizeof(hostBuf)) == 0) {
            return Utf8ToWide(hostBuf);
        }
    }
    return std::wstring(url);
}

std::wstring CoreBridge::Version() const {
    if (m_version) {
        char verBuf[64]{};
        if (m_version(verBuf, sizeof(verBuf)) == 0) {
            return Utf8ToWide(verBuf);
        }
    }
    return L"0.1.0";
}

int CoreBridge::AdblockLoadText(std::string_view utf8Text, bool clearExisting) const {
    if (!m_adblockLoad) return 0;
    std::string owned(utf8Text);
    return m_adblockLoad(owned.c_str(), clearExisting ? 1 : 0);
}

bool CoreBridge::AdblockShouldBlock(std::wstring_view requestUrl, std::wstring_view pageUrl, int resourceType) const {
    if (!m_adblockBlock) return false;
    std::string req = WideToUtf8(requestUrl);
    std::string page = WideToUtf8(pageUrl);
    return m_adblockBlock(req.c_str(), page.c_str(), resourceType) != 0;
}

void CoreBridge::AdblockSetSitePaused(std::wstring_view host, bool paused) const {
    if (!m_adblockSetPaused) return;
    std::string h = WideToUtf8(host);
    m_adblockSetPaused(h.c_str(), paused ? 1 : 0);
}

bool CoreBridge::AdblockIsSitePaused(std::wstring_view host) const {
    if (!m_adblockIsPaused) return false;
    std::string h = WideToUtf8(host);
    return m_adblockIsPaused(h.c_str()) != 0;
}

std::wstring CoreBridge::AdblockGetCosmeticCss(std::wstring_view pageUrl) const {
    if (!m_adblockCss) return {};
    std::string page = WideToUtf8(pageUrl);
    std::vector<char> buf(131072, '\0');
    int written = m_adblockCss(page.c_str(), buf.data(), buf.size());
    if (written <= 0) return {};
    return Utf8ToWide(std::string_view(buf.data(), static_cast<size_t>(written)));
}

int CoreBridge::AdblockRuleCount() const {
    if (!m_adblockCount) return 0;
    return m_adblockCount();
}

void CoreBridge::SyncStart(std::wstring_view deviceName, std::wstring_view platform) const {
    if (!m_syncStart) return;
    std::string name = WideToUtf8(deviceName);
    std::string plat = WideToUtf8(platform);
    m_syncStart(name.c_str(), plat.c_str());
}

void CoreBridge::SyncSetEnabled(bool enabled) const {
    if (!m_syncSetEnabled) return;
    m_syncSetEnabled(enabled ? 1 : 0);
}

bool CoreBridge::SyncIsEnabled() const {
    if (!m_syncIsEnabled) return false;
    return m_syncIsEnabled() != 0;
}

void CoreBridge::SyncAnnounce(std::wstring_view url, std::wstring_view title) const {
    if (!m_syncAnnounce) return;
    std::string u = WideToUtf8(url);
    std::string t = WideToUtf8(title);
    m_syncAnnounce(u.c_str(), t.c_str());
}

std::vector<LanPeerEntry> CoreBridge::SyncGetPeers() const {
    std::vector<LanPeerEntry> out;
    if (!m_syncPeers) return out;

    std::vector<char> buf(16384, '\0');
    if (m_syncPeers(buf.data(), buf.size()) != 0) return out;

    std::string raw(buf.data());
    std::istringstream iss(raw);
    std::string line;
    while (std::getline(iss, line)) {
        if (line.empty()) continue;
        size_t t1 = line.find('\t');
        if (t1 == std::string::npos) continue;
        size_t t2 = line.find('\t', t1 + 1);
        if (t2 == std::string::npos) continue;
        size_t t3 = line.find('\t', t2 + 1);
        if (t3 == std::string::npos) continue;

        LanPeerEntry e;
        e.deviceName = Utf8ToWide(std::string_view(line).substr(0, t1));
        e.platform = Utf8ToWide(std::string_view(line).substr(t1 + 1, t2 - t1 - 1));
        e.title = Utf8ToWide(std::string_view(line).substr(t2 + 1, t3 - t2 - 1));
        e.url = Utf8ToWide(std::string_view(line).substr(t3 + 1));
        if (!e.url.empty()) out.push_back(std::move(e));
    }
    return out;
}

int CoreBridge::VaultShareStart(const std::wstring& credsTsv, int count, std::wstring& outCode) const {
    outCode.clear();
    if (!m_vaultShareStart) return -1;
    std::string utf8 = WideToUtf8(credsTsv);
    char codeBuf[16]{};
    int port = m_vaultShareStart(utf8.c_str(), count, codeBuf, sizeof(codeBuf));
    if (port > 0) {
        outCode = Utf8ToWide(codeBuf);
    }
    return port;
}

void CoreBridge::VaultShareStop() const {
    if (m_vaultShareStop) m_vaultShareStop();
}

bool CoreBridge::VaultShareIsActive() const {
    if (!m_vaultShareActive) return false;
    return m_vaultShareActive() != 0;
}

std::vector<VaultPeerEntry> CoreBridge::VaultGetPeers() const {
    std::vector<VaultPeerEntry> out;
    if (!m_vaultPeers) return out;
    std::vector<char> buf(16384, '\0');
    if (m_vaultPeers(buf.data(), buf.size()) != 0) return out;

    std::string raw(buf.data());
    std::istringstream iss(raw);
    std::string line;
    while (std::getline(iss, line)) {
        if (line.empty()) continue;
        size_t t1 = line.find('\t');
        if (t1 == std::string::npos) continue;
        size_t t2 = line.find('\t', t1 + 1);
        if (t2 == std::string::npos) continue;
        size_t t3 = line.find('\t', t2 + 1);
        if (t3 == std::string::npos) continue;
        size_t t4 = line.find('\t', t3 + 1);
        if (t4 == std::string::npos) continue;

        VaultPeerEntry e;
        e.deviceName = Utf8ToWide(std::string_view(line).substr(0, t1));
        e.platform = Utf8ToWide(std::string_view(line).substr(t1 + 1, t2 - t1 - 1));
        e.ip = Utf8ToWide(std::string_view(line).substr(t2 + 1, t3 - t2 - 1));
        e.port = std::atoi(line.substr(t3 + 1, t4 - t3 - 1).c_str());
        e.count = std::atoi(line.substr(t4 + 1).c_str());
        if (!e.ip.empty() && e.port > 0) out.push_back(std::move(e));
    }
    return out;
}

int CoreBridge::VaultPull(const std::wstring& ip, int port, const std::wstring& code, std::wstring& outTsv) const {
    outTsv.clear();
    if (!m_vaultPull) return -3;
    std::string ipUtf8 = WideToUtf8(ip);
    std::string codeUtf8 = WideToUtf8(code);
    std::vector<char> buf(2 * 1024 * 1024, '\0');
    int res = m_vaultPull(ipUtf8.c_str(), port, codeUtf8.c_str(), buf.data(), buf.size());
    if (res < 0) return res;
    outTsv = Utf8ToWide(std::string_view(buf.data(), static_cast<size_t>(res)));
    return 0;
}

std::wstring CoreBridge::SyncLocalIp() const {
    if (!m_syncLocalIp) return L"127.0.0.1";
    char buf[64]{};
    if (m_syncLocalIp(buf, sizeof(buf)) == 0) return Utf8ToWide(buf);
    return L"127.0.0.1";
}

int CoreBridge::VaultReceiveStart(std::wstring& outCode, std::wstring& outIp) const {
    outCode.clear();
    outIp.clear();
    if (!m_vaultReceiveStart) return -1;
    char codeBuf[16]{};
    char ipBuf[64]{};
    int port = m_vaultReceiveStart(codeBuf, sizeof(codeBuf), ipBuf, sizeof(ipBuf));
    if (port > 0) {
        outCode = Utf8ToWide(codeBuf);
        outIp = Utf8ToWide(ipBuf);
    }
    return port;
}

void CoreBridge::VaultReceiveStop() const {
    if (m_vaultReceiveStop) m_vaultReceiveStop();
}

bool CoreBridge::VaultReceiveIsActive() const {
    if (!m_vaultReceiveActive) return false;
    return m_vaultReceiveActive() != 0;
}

bool CoreBridge::VaultTakeReceived(std::wstring& outTsv) const {
    outTsv.clear();
    if (!m_vaultTakeReceived) return false;
    std::vector<char> buf(2 * 1024 * 1024, '\0');
    int n = m_vaultTakeReceived(buf.data(), buf.size());
    if (n < 0) return false;
    outTsv = Utf8ToWide(std::string_view(buf.data(), static_cast<size_t>(n)));
    return true;
}

int CoreBridge::VaultPush(const std::wstring& ip, int port, const std::wstring& code, const std::wstring& credsTsv) const {
    if (!m_vaultPush) return -3;
    std::string ipUtf8 = WideToUtf8(ip);
    std::string codeUtf8 = WideToUtf8(code);
    std::string tsvUtf8 = WideToUtf8(credsTsv);
    return m_vaultPush(ipUtf8.c_str(), port, codeUtf8.c_str(), tsvUtf8.c_str());
}

int CoreBridge::TorrentAdd(std::wstring_view source, std::wstring_view outputDir, std::wstring* outError) const {
    if (outError) outError->clear();
    if (!m_torrentAdd) {
        if (outError) *outError = L"Torrent engine unavailable";
        return -1;
    }
    std::string srcUtf8 = WideToUtf8(source);
    std::string outUtf8 = WideToUtf8(outputDir);
    char errBuf[512]{};
    int id = m_torrentAdd(srcUtf8.c_str(), outUtf8.c_str(), errBuf, sizeof(errBuf));
    if (id < 0 && outError && errBuf[0]) {
        *outError = Utf8ToWide(errBuf);
    }
    return id;
}

bool CoreBridge::TorrentPause(int id) const {
    return m_torrentPause && m_torrentPause(id) != 0;
}

bool CoreBridge::TorrentResume(int id) const {
    return m_torrentResume && m_torrentResume(id) != 0;
}

bool CoreBridge::TorrentCancel(int id) const {
    return m_torrentCancel && m_torrentCancel(id) != 0;
}

bool CoreBridge::TorrentDelete(int id, bool deleteFiles) const {
    return m_torrentDelete && m_torrentDelete(id, deleteFiles ? 1 : 0) != 0;
}

void CoreBridge::TorrentSetSeedingAllowed(bool allowed) const {
    if (m_torrentSetSeeding) m_torrentSetSeeding(allowed ? 1 : 0);
}

std::vector<TorrentSnapshotInfo> CoreBridge::TorrentList() const {
    std::vector<TorrentSnapshotInfo> out;
    if (!m_torrentList) return out;
    std::vector<char> buf(65536, '\0');
    if (m_torrentList(buf.data(), buf.size()) != 0) return out;

    std::string raw(buf.data());
    std::istringstream iss(raw);
    std::string line;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        std::vector<std::string> cols;
        size_t start = 0;
        while (true) {
            size_t tab = line.find('\t', start);
            if (tab == std::string::npos) {
                cols.push_back(line.substr(start));
                break;
            }
            cols.push_back(line.substr(start, tab - start));
            start = tab + 1;
        }
        if (cols.size() < 11) continue;
        TorrentSnapshotInfo info;
        info.id = std::atoi(cols[0].c_str());
        info.status = std::atoi(cols[1].c_str());
        info.downloadedBytes = _strtoi64(cols[2].c_str(), nullptr, 10);
        info.totalBytes = _strtoi64(cols[3].c_str(), nullptr, 10);
        info.downloadSpeedBps = static_cast<double>(_strtoi64(cols[4].c_str(), nullptr, 10));
        info.uploadSpeedBps = static_cast<double>(_strtoi64(cols[5].c_str(), nullptr, 10));
        info.peers = std::atoi(cols[6].c_str());
        info.seeding = (std::atoi(cols[7].c_str()) != 0);
        info.name = Utf8ToWide(cols[8]);
        info.savePath = Utf8ToWide(cols[9]);
        info.error = Utf8ToWide(cols[10]);
        if (info.id > 0) out.push_back(std::move(info));
    }
    return out;
}
