#include "download_manager.h"
#include "browser_store.h"
#include "core_bridge.h"
#include "download_ipc.h"

#include <netlistmgr.h>
#include <shellapi.h>
#include <shlobj.h>
#include <winhttp.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <thread>

namespace {

constexpr int kDefaultSegments = 8;
constexpr int64_t kMinSplitSizeBytes = 1024 * 1024; // 1 MB
constexpr int64_t kMinTailSplitRemaining = 2LL * 1024 * 1024; // 2 MB minimum half when tail-splitting
constexpr size_t kIoBufferBytes = 256 * 1024; // 256 KB buffered reads/writes
constexpr size_t kMaxDynamicSegments = 48;

std::wstring PartFilePathFor(const std::wstring& savePath) {
    return savePath.empty() ? std::wstring() : (savePath + L".part");
}

std::wstring StateFilePathFor(const std::wstring& savePath) {
    return savePath.empty() ? std::wstring() : (savePath + L".part.nstate");
}

std::wstring DownloadsHistoryPath() {
    std::wstring root = GetAppDataRoot();
    CreateDirectoryW(root.c_str(), nullptr);
    return root + L"\\downloads.tsv";
}

std::wstring SanitizeFilename(std::wstring name) {
    for (auto& ch : name) {
        if (ch == L'\\' || ch == L'/' || ch == L':' || ch == L'*' || ch == L'?' ||
            ch == L'"' || ch == L'<' || ch == L'>' || ch == L'|' || ch < 32) {
            ch = L'_';
        }
    }
    while (!name.empty() && (name.front() == L' ' || name.front() == L'.')) name.erase(name.begin());
    while (!name.empty() && (name.back() == L' ' || name.back() == L'.')) name.pop_back();
    if (name.empty()) name = L"download.bin";
    if (name.size() > 140) name.resize(140);
    return name;
}

std::wstring GuessFilenameFromUrl(const std::wstring& url) {
    size_t q = url.find_first_of(L"?#");
    std::wstring clean = (q == std::wstring::npos) ? url : url.substr(0, q);
    size_t slash = clean.find_last_of(L'/');
    if (slash != std::wstring::npos && slash + 1 < clean.size()) {
        std::wstring tail = clean.substr(slash + 1);
        // Basic %20 decode
        std::wstring decoded;
        for (size_t i = 0; i < tail.size(); ++i) {
            if (tail[i] == L'%' && i + 2 < tail.size()) {
                wchar_t hex[3] = { tail[i + 1], tail[i + 2], 0 };
                wchar_t* end = nullptr;
                unsigned long v = wcstoul(hex, &end, 16);
                if (end == hex + 2 && v >= 32 && v < 127) {
                    decoded.push_back(static_cast<wchar_t>(v));
                    i += 2;
                    continue;
                }
            }
            decoded.push_back(tail[i]);
        }
        if (!decoded.empty() && decoded.find(L'.') != std::wstring::npos) {
            return SanitizeFilename(decoded);
        }
    }
    return L"download.bin";
}

std::wstring ParseContentDispositionFilename(const std::wstring& header) {
    if (header.empty()) return {};
    std::wstring low = header;
    for (auto& c : low) c = static_cast<wchar_t>(towlower(c));
    size_t pos = low.find(L"filename=");
    if (pos == std::wstring::npos) return {};
    pos += 9;
    if (pos < header.size() && header[pos] == L'"') {
        size_t end = header.find(L'"', pos + 1);
        if (end != std::wstring::npos) return SanitizeFilename(header.substr(pos + 1, end - pos - 1));
    } else {
        size_t end = header.find(L';', pos);
        std::wstring val = (end == std::wstring::npos) ? header.substr(pos) : header.substr(pos, end - pos);
        return SanitizeFilename(val);
    }
    return {};
}

std::wstring DeduplicatePath(const std::wstring& dir, const std::wstring& filename) {
    std::wstring base = filename;
    std::wstring ext;
    size_t dot = filename.find_last_of(L'.');
    if (dot != std::wstring::npos && dot > 0) {
        base = filename.substr(0, dot);
        ext = filename.substr(dot);
    }
    auto pathFree = [](const std::wstring& p) {
        return GetFileAttributesW(p.c_str()) == INVALID_FILE_ATTRIBUTES &&
               GetFileAttributesW((p + L".part").c_str()) == INVALID_FILE_ATTRIBUTES;
    };
    std::wstring candidate = dir + L"\\" + filename;
    if (pathFree(candidate)) {
        return candidate;
    }
    for (int i = 1; i <= 999; ++i) {
        candidate = dir + L"\\" + base + L" (" + std::to_wstring(i) + L")" + ext;
        if (pathFree(candidate)) {
            return candidate;
        }
    }
    return dir + L"\\" + filename;
}

struct ProbeInfo {
    bool ok = false;
    std::wstring finalUrl;
    std::wstring dispFilename;
    int64_t contentLength = -1;
    bool supportsRanges = false;
};

struct CrackedUrl {
    bool ok = false;
    std::wstring host;
    std::wstring path;
    INTERNET_PORT port = INTERNET_DEFAULT_HTTPS_PORT;
    bool https = true;
};

CrackedUrl CrackUrlW(const std::wstring& url) {
    CrackedUrl out;
    URL_COMPONENTSW uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t hostBuf[256]{};
    wchar_t pathBuf[4096]{};
    uc.lpszHostName = hostBuf;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = pathBuf;
    uc.dwUrlPathLength = 4096;
    if (!WinHttpCrackUrl(url.c_str(), static_cast<DWORD>(url.size()), 0, &uc)) return out;
    out.ok = true;
    out.host = hostBuf;
    out.path = pathBuf[0] ? std::wstring(pathBuf) : L"/";
    out.port = uc.nPort;
    out.https = (uc.nScheme == INTERNET_SCHEME_HTTPS);
    return out;
}

std::wstring QueryHeaderString(HINTERNET hRequest, DWORD infoLevel, const wchar_t* customName = nullptr) {
    DWORD sz = 0;
    WinHttpQueryHeaders(hRequest, infoLevel, customName ? customName : WINHTTP_HEADER_NAME_BY_INDEX, nullptr, &sz, WINHTTP_NO_HEADER_INDEX);
    if (sz == 0) return {};
    std::wstring out(sz / sizeof(wchar_t), L'\0');
    if (WinHttpQueryHeaders(hRequest, infoLevel, customName ? customName : WINHTTP_HEADER_NAME_BY_INDEX, out.data(), &sz, WINHTTP_NO_HEADER_INDEX)) {
        while (!out.empty() && out.back() == L'\0') out.pop_back();
        return out;
    }
    return {};
}

ProbeInfo ProbeDownloadUrl(const std::wstring& url, const std::wstring& ua, const std::wstring& cookies) {
    ProbeInfo info;
    info.finalUrl = url;
    CrackedUrl cu = CrackUrlW(url);
    if (!cu.ok) return info;

    std::wstring agent = ua.empty() ? L"NanamiBrowser/Rotator" : ua;
    HINTERNET hSession = WinHttpOpen(agent.c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return info;
    WinHttpSetTimeouts(hSession, 10000, 10000, 15000, 20000);
    DWORD redir = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(hSession, WINHTTP_OPTION_REDIRECT_POLICY, &redir, sizeof(redir));

    // Try GET with Range: bytes=0-0 (works even on CDNs like GitHub/S3 that reject HEAD or omit Accept-Ranges on HEAD!)
    HINTERNET hConnect = WinHttpConnect(hSession, cu.host.c_str(), cu.port, 0);
    if (hConnect) {
        DWORD flags = cu.https ? WINHTTP_FLAG_SECURE : 0;
        HINTERNET hReq = WinHttpOpenRequest(hConnect, L"GET", cu.path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
        if (hReq) {
            std::wstring hdrs = L"Range: bytes=0-0\r\n";
            if (!cookies.empty()) hdrs += L"Cookie: " + cookies + L"\r\n";
            if (WinHttpSendRequest(hReq, hdrs.c_str(), static_cast<DWORD>(hdrs.size()), WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
                WinHttpReceiveResponse(hReq, nullptr)) {
                DWORD status = 0;
                DWORD stSz = sizeof(status);
                WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &stSz, WINHTTP_NO_HEADER_INDEX);

                // Query final redirected URL
                DWORD urlSz = 0;
                WinHttpQueryOption(hReq, WINHTTP_OPTION_URL, nullptr, &urlSz);
                if (urlSz > 0) {
                    std::wstring finalU(urlSz / sizeof(wchar_t), L'\0');
                    if (WinHttpQueryOption(hReq, WINHTTP_OPTION_URL, finalU.data(), &urlSz)) {
                        while (!finalU.empty() && finalU.back() == L'\0') finalU.pop_back();
                        if (!finalU.empty()) info.finalUrl = finalU;
                    }
                }

                std::wstring disp = QueryHeaderString(hReq, WINHTTP_QUERY_CUSTOM, L"Content-Disposition");
                info.dispFilename = ParseContentDispositionFilename(disp);

                if (status == 206) {
                    info.ok = true;
                    info.supportsRanges = true;
                    // Parse Content-Range: bytes 0-0/123456
                    std::wstring cr = QueryHeaderString(hReq, WINHTTP_QUERY_CONTENT_RANGE);
                    size_t slash = cr.find(L'/');
                    if (slash != std::wstring::npos) {
                        std::wstring totalStr = cr.substr(slash + 1);
                        int64_t total = _wcstoi64(totalStr.c_str(), nullptr, 10);
                        if (total > 0) info.contentLength = total;
                    }
                } else if (status >= 200 && status < 300) {
                    info.ok = true;
                    std::wstring cl = QueryHeaderString(hReq, WINHTTP_QUERY_CONTENT_LENGTH);
                    if (!cl.empty()) {
                        int64_t total = _wcstoi64(cl.c_str(), nullptr, 10);
                        if (total > 0) info.contentLength = total;
                    }
                    std::wstring ar = QueryHeaderString(hReq, WINHTTP_QUERY_ACCEPT_RANGES);
                    std::wstring arLow = ar;
                    for (auto& c : arLow) c = static_cast<wchar_t>(towlower(c));
                    info.supportsRanges = (arLow.find(L"bytes") != std::wstring::npos);
                }
            }
            WinHttpCloseHandle(hReq);
        }
        WinHttpCloseHandle(hConnect);
    }
    WinHttpCloseHandle(hSession);
    return info;
}

} // namespace

DownloadManager::DownloadManager(NotifyCallback onChanged, bool daemonHost)
    : m_isClientProxy(!daemonHost),
      m_onChanged(std::move(onChanged)) {
    m_seedTorrentsOnWifi.store(LoadSeedTorrentsOnWifiEnabled());
    m_singleNodeMode.store(LoadSingleNodeDownloadEnabled());
    if (m_isClientProxy) {
        nanami_dl_ipc::EnsureDownloadDaemonProcess();
        m_cachedDownloadsFolder = GetDownloadsFolder();
        m_clientSyncThread = std::thread([this]() { ClientSyncLoop(); });
    } else {
        m_cachedUnmetered.store(IsWifiUnmeteredForSeeding());
        LoadHistory();
    }
}

DownloadManager::~DownloadManager() {
    m_shuttingDown = true;
    if (m_isClientProxy) {
        {
            std::lock_guard<std::mutex> lk(m_syncCvMutex);
            m_syncRequested = true;
        }
        m_syncCv.notify_all();
        if (m_clientSyncThread.joinable()) m_clientSyncThread.join();
        return;
    }

    StopPipeServer();
    std::vector<std::shared_ptr<DownloadTask>> copy;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        copy = m_tasks;
    }
    for (auto& t : copy) {
        if (!t->ytFormat.empty()) {
            t->cancelRequested = true;
            TerminateTaskChildTree(t);
        } else {
            // Pause HTTP downloads cleanly on exit so .part + .nstate survive for Resume
            t->pauseRequested = true;
        }
    }
    for (int i = 0; i < 80 && m_activeThreads.load() > 0; ++i) {
        Sleep(25);
    }
}

void DownloadManager::SetCompletionCallback(CompletedCallback onCompleted) {
    std::lock_guard<std::mutex> lk(m_completedCbMutex);
    m_onCompleted = std::move(onCompleted);
}

void DownloadManager::NotifyCompleted(const std::wstring& filename) {
    CompletedCallback cb;
    {
        std::lock_guard<std::mutex> lk(m_completedCbMutex);
        cb = m_onCompleted;
    }
    if (cb && !m_shuttingDown.load()) {
        cb(filename);
    }
}

void DownloadManager::BroadcastToBrowserWindows(bool urgent) {
    if (m_isClientProxy || m_shuttingDown.load()) return;
    ULONGLONG now = GetTickCount64();
    ULONGLONG prev = m_lastBroadcastTick.load();
    if (!urgent && now - prev < 160) return;
    m_lastBroadcastTick.store(now);
    UINT msg = nanami_dl_ipc::GetDownloadsBroadcastMessage();
    if (msg == 0) return;
    EnumWindows([](HWND hwnd, LPARAM lParam) -> BOOL {
        wchar_t cls[64]{};
        if (GetClassNameW(hwnd, cls, 64) > 0 && wcscmp(cls, L"NanamiBrowserMainWindow") == 0) {
            PostMessageW(hwnd, static_cast<UINT>(lParam), 0, 0);
        }
        return TRUE;
    }, static_cast<LPARAM>(msg));
}

void DownloadManager::RequestRemoteRefresh() {
    if (!m_isClientProxy || m_shuttingDown.load()) return;
    {
        std::lock_guard<std::mutex> lk(m_syncCvMutex);
        m_syncRequested = true;
    }
    m_syncCv.notify_one();
}

void DownloadManager::RefreshNow() {
    if (!m_isClientProxy || m_shuttingDown.load()) return;
    PullRemoteState(true);
}

void DownloadManager::NotifyOwnerClosing(DWORD ownerPid) {
    if (ownerPid == 0) return;
    if (m_isClientProxy) {
        std::vector<std::string> resp;
        nanami_dl_ipc::CallDownloadDaemonRpc({ "OWNER_CLOSED", std::to_string(ownerPid) }, resp, false);
        return;
    }
    bool changed = false;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        for (auto& t : m_tasks) {
            if (t->isExternalNative && t->ownerPid.load() == ownerPid) {
                auto st = static_cast<DownloadStatus>(t->status.load());
                if (st == DownloadStatus::Connecting || st == DownloadStatus::Downloading) {
                    t->speedBytesPerSec = 0.0;
                    t->activeConnections = 0;
                    {
                        std::lock_guard<std::mutex> mlk(t->metaMutex);
                        t->statusDetail.clear();
                        t->errorMessage = L"Window closed (click Recapture link to resume)";
                    }
                    t->status = static_cast<int>(DownloadStatus::Failed);
                    changed = true;
                }
            }
        }
        if (changed) SaveHistoryLocked();
    }
    if (changed) NotifyChanged(true);
}

void DownloadManager::SetSingleNodeMode(bool enabled) {
    m_singleNodeMode.store(enabled);
    if (m_isClientProxy) {
        std::vector<std::string> resp;
        nanami_dl_ipc::CallDownloadDaemonRpc({ "SET_SINGLE_NODE", enabled ? "1" : "0" }, resp, true);
        RequestRemoteRefresh();
        return;
    }
    SaveSingleNodeDownloadEnabled(enabled);
    NotifyChanged(true);
}

void DownloadManager::SetCoreBridge(const CoreBridge* core) {
    if (m_isClientProxy) return;
    m_core = core;
    SyncTorrentSeedingPolicy();
}

bool DownloadManager::IsWifiUnmeteredForSeeding() const {
    if (m_isClientProxy) return m_cachedUnmetered.load();
    HRESULT hrInit = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    bool shouldUninit = SUCCEEDED(hrInit);
    bool unmetered = true;
    INetworkCostManager* mgr = nullptr;
    HRESULT hr = CoCreateInstance(
        CLSID_NetworkListManager,
        nullptr,
        CLSCTX_ALL,
        IID_INetworkCostManager,
        reinterpret_cast<void**>(&mgr)
    );
    if (SUCCEEDED(hr) && mgr) {
        DWORD cost = 0;
        if (SUCCEEDED(mgr->GetCost(&cost, nullptr))) {
            const DWORD kMeteredMask =
                NLM_CONNECTION_COST_FIXED |
                NLM_CONNECTION_COST_VARIABLE |
                NLM_CONNECTION_COST_ROAMING |
                NLM_CONNECTION_COST_OVERDATALIMIT;
            if ((cost & kMeteredMask) != 0) {
                unmetered = false;
            }
        }
        mgr->Release();
    }
    if (shouldUninit) {
        CoUninitialize();
    }
    return unmetered;
}

void DownloadManager::SetSeedTorrentsOnWifi(bool enabled) {
    m_seedTorrentsOnWifi.store(enabled);
    if (m_isClientProxy) {
        std::vector<std::string> resp;
        nanami_dl_ipc::CallDownloadDaemonRpc({ "SET_SEED_WIFI", enabled ? "1" : "0" }, resp, true);
        RequestRemoteRefresh();
        return;
    }
    SaveSeedTorrentsOnWifiEnabled(enabled);
    SyncTorrentSeedingPolicy();
    NotifyChanged(true);
}

void DownloadManager::SyncTorrentSeedingPolicy() {
    if (m_isClientProxy) return;
    bool unmetered = IsWifiUnmeteredForSeeding();
    m_cachedUnmetered.store(unmetered);
    if (!m_core) return;
    bool allowed = m_seedTorrentsOnWifi.load() && unmetered;
    m_core->TorrentSetSeedingAllowed(allowed);
}

void DownloadManager::EnsureTorrentPollThread() {
    bool expected = false;
    if (!m_torrentPollRunning.compare_exchange_strong(expected, true)) return;
    ++m_activeThreads;
    std::thread([this]() {
        struct PollGuard {
            std::atomic<bool>& running;
            std::atomic<int>& threads;
            ~PollGuard() {
                running.store(false);
                --threads;
            }
        } guard{ m_torrentPollRunning, m_activeThreads };

        int policyTick = 0;
        while (!m_shuttingDown.load()) {
            Sleep(500);
            if (m_shuttingDown.load() || !m_core) break;
            if (++policyTick >= 6) {
                policyTick = 0;
                SyncTorrentSeedingPolicy();
            }
            auto list = m_core->TorrentList();
            if (list.empty()) break;
            bool anyActive = false;
            for (const auto& t : list) {
                if (t.status == 0 || t.status == 1 || t.seeding) {
                    anyActive = true;
                    break;
                }
            }
            NotifyChanged();
            if (!anyActive) break;
        }
    }).detach();
}

int DownloadManager::StartTorrentDownload(const std::wstring& source) {
    if (source.empty()) return -1;
    if (m_isClientProxy) {
        std::vector<std::string> resp;
        if (nanami_dl_ipc::CallDownloadDaemonRpc({ "START_TORRENT", WideToUtf8(source) }, resp, true) &&
            resp.size() >= 2 && resp[0] == "OK") {
            RequestRemoteRefresh();
            return std::atoi(resp[1].c_str());
        }
        return -1;
    }
    if (!m_core) return -1;
    SyncTorrentSeedingPolicy();
    std::wstring err;
    int tid = m_core->TorrentAdd(source, GetDownloadsFolder(), &err);
    if (tid > 0) {
        EnsureTorrentPollThread();
        NotifyChanged(true);
        return kTorrentIdBase + tid;
    }
    return -1;
}

void DownloadManager::TerminateTaskChildTree(const std::shared_ptr<DownloadTask>& task) {
    if (!task) return;
    HANDLE jobToClose = nullptr;
    {
        std::lock_guard<std::mutex> mlk(task->metaMutex);
        jobToClose = task->hJob;
        task->hJob = nullptr;
    }
    if (jobToClose) {
        TerminateJobObject(jobToClose, 1);
        CloseHandle(jobToClose);
    }
    DWORD pid = task->childPid.load();
    if (pid != 0) {
        HANDLE hp = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
        if (hp) {
            TerminateProcess(hp, 1);
            CloseHandle(hp);
        }
    }
}

std::wstring DownloadManager::GetDefaultDownloadsFolder() const {
    PWSTR dlPath = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Downloads, 0, nullptr, &dlPath)) && dlPath) {
        std::wstring out(dlPath);
        CoTaskMemFree(dlPath);
        return out;
    }
    std::wstring fallback = GetAppDataRoot() + L"\\Downloads";
    CreateDirectoryW(fallback.c_str(), nullptr);
    return fallback;
}

std::wstring DownloadManager::GetDownloadsFolder() const {
    std::wstring custom = LoadCustomDownloadsFolder();
    if (!custom.empty()) {
        DWORD attrs = GetFileAttributesW(custom.c_str());
        if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY)) {
            return custom;
        }
        int shRes = SHCreateDirectoryExW(nullptr, custom.c_str(), nullptr);
        if (shRes == ERROR_SUCCESS || shRes == ERROR_ALREADY_EXISTS || shRes == ERROR_FILE_EXISTS) {
            return custom;
        }
    }
    return GetDefaultDownloadsFolder();
}

void DownloadManager::SetCustomDownloadsFolder(const std::wstring& folderPath) {
    SaveCustomDownloadsFolder(folderPath);
    if (m_isClientProxy) {
        {
            std::lock_guard<std::mutex> lk(m_cacheMutex);
            m_cachedDownloadsFolder = GetDownloadsFolder();
        }
        std::vector<std::string> resp;
        nanami_dl_ipc::CallDownloadDaemonRpc({ "SET_DOWNLOAD_DIR", WideToUtf8(folderPath) }, resp, false);
        RequestRemoteRefresh();
        return;
    }
    NotifyChanged(true);
}

void DownloadManager::LoadHistory() {
    std::ifstream ifs(DownloadsHistoryPath(), std::ios::binary);
    if (!ifs) return;
    std::string line;
    while (std::getline(ifs, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        // status \t totalBytes \t filename \t savePath \t url
        std::vector<std::string> parts;
        size_t start = 0;
        while (true) {
            size_t tab = line.find('\t', start);
            if (tab == std::string::npos) {
                parts.push_back(line.substr(start));
                break;
            }
            parts.push_back(line.substr(start, tab - start));
            start = tab + 1;
        }
        if (parts.size() < 5) continue;
        auto task = std::make_shared<DownloadTask>();
        task->id = m_nextId++;
        int st = std::atoi(parts[0].c_str());
        if (st == static_cast<int>(DownloadStatus::Downloading) || st == static_cast<int>(DownloadStatus::Connecting)) {
            st = static_cast<int>(DownloadStatus::Paused);
        }
        task->status = st;
        int64_t total = _strtoi64(parts[1].c_str(), nullptr, 10);
        task->totalBytes = total;
        if (st == static_cast<int>(DownloadStatus::Completed)) {
            task->downloadedBytes = total;
        }
        task->filename = Utf8ToWide(parts[2]);
        task->savePath = Utf8ToWide(parts[3]);
        task->partPath = PartFilePathFor(task->savePath);
        task->url = Utf8ToWide(parts[4]);
        task->finalUrl = task->url;
        if (parts.size() >= 6) task->ytFormat = Utf8ToWide(parts[5]);
        if (parts.size() >= 7) task->sourcePageUrl = Utf8ToWide(parts[6]);
        if (parts.size() >= 8) task->hasExplicitSavePath = (parts[7] == "1");
        if (task->ytFormat.empty() &&
            (st == static_cast<int>(DownloadStatus::Paused) || st == static_cast<int>(DownloadStatus::Failed))) {
            LoadSegmentState(task);
        }
        m_tasks.push_back(std::move(task));
        if (m_tasks.size() >= 60) break;
    }
}

void DownloadManager::SaveSegmentState(const std::shared_ptr<DownloadTask>& task) const {
    if (!task || !task->ytFormat.empty() || task->isExternalNative) return;
    struct SavedSeg {
        int64_t start;
        int64_t end;
        int64_t downloaded;
        bool done;
    };
    std::wstring savePath;
    std::wstring finalUrl;
    std::vector<SavedSeg> segs;
    {
        std::lock_guard<std::mutex> mlk(task->metaMutex);
        savePath = task->savePath;
        finalUrl = task->finalUrl.empty() ? task->url : task->finalUrl;
        segs.reserve(task->segments.size());
        for (const auto& s : task->segments) {
            segs.push_back({ s->start, s->end.load(), s->downloaded.load(), s->done.load() });
        }
    }
    if (savePath.empty() || segs.empty()) return;
    std::wstring statePath = StateFilePathFor(savePath);
    std::wstring tmpPath = statePath + L".tmp";
    {
        std::ofstream ofs(tmpPath, std::ios::binary | std::ios::trunc);
        if (!ofs) return;
        std::wstring cleanUrl = finalUrl;
        for (auto& c : cleanUrl) {
            if (c == L'\t' || c == L'\r' || c == L'\n') c = L' ';
        }
        ofs << task->totalBytes.load() << "\t"
            << (task->supportsRanges.load() ? 1 : 0) << "\t"
            << WideToUtf8(cleanUrl) << "\n";
        for (const auto& s : segs) {
            ofs << s.start << "\t" << s.end << "\t" << s.downloaded << "\t" << (s.done ? 1 : 0) << "\n";
        }
    }
    MoveFileExW(tmpPath.c_str(), statePath.c_str(), MOVEFILE_REPLACE_EXISTING);
}

bool DownloadManager::LoadSegmentState(const std::shared_ptr<DownloadTask>& task) const {
    if (!task || !task->ytFormat.empty() || task->savePath.empty()) return false;
    std::wstring partPath = task->partPath.empty() ? PartFilePathFor(task->savePath) : task->partPath;
    std::wstring statePath = StateFilePathFor(task->savePath);
    if (GetFileAttributesW(partPath.c_str()) == INVALID_FILE_ATTRIBUTES ||
        GetFileAttributesW(statePath.c_str()) == INVALID_FILE_ATTRIBUTES) {
        return false;
    }
    std::ifstream ifs(statePath, std::ios::binary);
    if (!ifs) return false;

    std::string header;
    if (!std::getline(ifs, header)) return false;
    if (!header.empty() && header.back() == '\r') header.pop_back();
    std::vector<std::string> hParts;
    size_t pos = 0;
    while (true) {
        size_t tab = header.find('\t', pos);
        if (tab == std::string::npos) { hParts.push_back(header.substr(pos)); break; }
        hParts.push_back(header.substr(pos, tab - pos));
        pos = tab + 1;
    }
    if (hParts.size() < 2) return false;
    int64_t total = _strtoi64(hParts[0].c_str(), nullptr, 10);
    bool ranges = (std::atoi(hParts[1].c_str()) != 0);
    std::wstring savedUrl = (hParts.size() >= 3 && !hParts[2].empty()) ? Utf8ToWide(hParts[2]) : std::wstring();

    std::vector<std::shared_ptr<SegmentRuntime>> loaded;
    int64_t sumDownloaded = 0;
    std::string line;
    while (std::getline(ifs, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        std::vector<std::string> cols;
        size_t p = 0;
        while (true) {
            size_t t = line.find('\t', p);
            if (t == std::string::npos) { cols.push_back(line.substr(p)); break; }
            cols.push_back(line.substr(p, t - p));
            p = t + 1;
        }
        if (cols.size() < 4) continue;
        auto seg = std::make_shared<SegmentRuntime>();
        seg->start = _strtoi64(cols[0].c_str(), nullptr, 10);
        int64_t endVal = _strtoi64(cols[1].c_str(), nullptr, 10);
        int64_t dlVal = _strtoi64(cols[2].c_str(), nullptr, 10);
        if (dlVal < 0) dlVal = 0;
        if (endVal >= seg->start) {
            int64_t maxLen = endVal - seg->start + 1;
            if (dlVal > maxLen) dlVal = maxLen;
        }
        seg->end.store(endVal);
        seg->downloaded.store(dlVal);
        seg->active.store(false);
        seg->done.store(std::atoi(cols[3].c_str()) != 0 || (endVal >= seg->start && seg->start + dlVal > endVal));
        sumDownloaded += dlVal;
        loaded.push_back(std::move(seg));
    }
    if (loaded.empty()) return false;

    if (total > 0) task->totalBytes = total;
    task->supportsRanges = ranges;
    task->downloadedBytes = sumDownloaded;
    {
        std::lock_guard<std::mutex> mlk(task->metaMutex);
        task->partPath = partPath;
        if (!savedUrl.empty()) task->finalUrl = savedUrl;
        task->segments = std::move(loaded);
    }
    return true;
}

std::shared_ptr<DownloadManager::SegmentRuntime> DownloadManager::ClaimOrSplitSegment(
    const std::shared_ptr<DownloadTask>& task,
    bool allowSplit
) {
    std::lock_guard<std::mutex> mlk(task->metaMutex);
    for (auto& s : task->segments) {
        if (!s->done.load() && !s->active.load()) {
            s->active.store(true);
            return s;
        }
    }
    if (!allowSplit || task->segments.size() >= kMaxDynamicSegments) {
        return nullptr;
    }

    // Dynamic IDM tail splitting: split the slowest remaining chunk in half so idle workers keep saturating the link
    std::shared_ptr<SegmentRuntime> donor;
    int64_t bestRem = 0;
    for (auto& s : task->segments) {
        if (s->done.load()) continue;
        int64_t endVal = s->end.load();
        int64_t cur = s->start + s->downloaded.load();
        if (endVal >= cur) {
            int64_t rem = endVal - cur + 1;
            if (rem > bestRem) {
                bestRem = rem;
                donor = s;
            }
        }
    }
    if (donor && bestRem >= kMinTailSplitRemaining * 2) {
        int64_t oldEnd = donor->end.load();
        int64_t cur = donor->start + donor->downloaded.load();
        int64_t splitPoint = cur + (oldEnd - cur) / 2;
        if (splitPoint > cur && splitPoint < oldEnd) {
            donor->end.store(splitPoint);
            auto next = std::make_shared<SegmentRuntime>();
            next->start = splitPoint + 1;
            next->end.store(oldEnd);
            next->downloaded.store(0);
            next->active.store(true);
            next->done.store(false);
            task->segments.push_back(next);
            return next;
        }
    }
    return nullptr;
}

void DownloadManager::SaveHistoryLocked() const {
    std::ofstream ofs(DownloadsHistoryPath(), std::ios::binary | std::ios::trunc);
    if (!ofs) return;
    auto clean = [](std::wstring s) {
        for (auto& c : s) {
            if (c == L'\t' || c == L'\r' || c == L'\n') c = L' ';
        }
        return WideToUtf8(s);
    };
    size_t count = 0;
    for (const auto& t : m_tasks) {
        if (count++ >= 60) break;
        ofs << t->status.load() << "\t"
            << t->totalBytes.load() << "\t"
            << clean(t->filename) << "\t"
            << clean(t->savePath) << "\t"
            << clean(t->url) << "\t"
            << clean(t->ytFormat) << "\t"
            << clean(t->sourcePageUrl) << "\t"
            << (t->hasExplicitSavePath ? "1" : "0") << "\n";
    }
}

void DownloadManager::NotifyChanged(bool urgent) {
    m_stateVersion.fetch_add(1);
    if (!m_isClientProxy) {
        BroadcastToBrowserWindows(urgent);
    }
    if (m_onChanged && !m_shuttingDown.load()) {
        m_onChanged();
    }
}

int DownloadManager::StartDownload(
    const std::wstring& url,
    const std::wstring& suggestedFilename,
    const std::wstring& userAgent,
    const std::wstring& cookieHeader,
    const std::wstring& sourcePageUrl,
    const std::wstring& customSavePath
) {
    if (m_isClientProxy) {
        std::vector<std::string> resp;
        if (nanami_dl_ipc::CallDownloadDaemonRpc({
                "START_HTTP",
                WideToUtf8(url),
                WideToUtf8(suggestedFilename),
                WideToUtf8(userAgent),
                WideToUtf8(cookieHeader),
                WideToUtf8(sourcePageUrl),
                WideToUtf8(customSavePath)
            }, resp, true) && resp.size() >= 2 && resp[0] == "OK") {
            PullRemoteState(false);
            return std::atoi(resp[1].c_str());
        }
        return -1;
    }
    auto task = std::make_shared<DownloadTask>();
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        task->id = m_nextId++;
        task->url = url;
        task->finalUrl = url;
        task->sourcePageUrl = sourcePageUrl;
        if (!customSavePath.empty()) {
            size_t sl = customSavePath.find_last_of(L"\\/");
            std::wstring base = (sl == std::wstring::npos) ? customSavePath : customSavePath.substr(sl + 1);
            task->filename = base.empty() ? (suggestedFilename.empty() ? GuessFilenameFromUrl(url) : SanitizeFilename(suggestedFilename)) : base;
            task->savePath = customSavePath;
            task->hasExplicitSavePath = true;
        } else {
            task->filename = suggestedFilename.empty() ? GuessFilenameFromUrl(url) : SanitizeFilename(suggestedFilename);
            task->savePath = DeduplicatePath(GetDownloadsFolder(), task->filename);
        }
        task->partPath = PartFilePathFor(task->savePath);
        task->userAgent = userAgent;
        task->cookieHeader = cookieHeader;
        task->status = static_cast<int>(DownloadStatus::Connecting);
        m_tasks.insert(m_tasks.begin(), task);
        SaveHistoryLocked();
    }
    NotifyChanged(true);
    LaunchTaskThread(task, false);
    return task->id;
}

bool DownloadManager::RecaptureDownloadLink(
    int id,
    const std::wstring& newUrl,
    const std::wstring& userAgent,
    const std::wstring& cookieHeader,
    const std::wstring& newSourcePageUrl
) {
    if (id <= 0 || id >= kTorrentIdBase || newUrl.empty()) return false;
    if (m_isClientProxy) {
        std::vector<std::string> resp;
        bool ok = nanami_dl_ipc::CallDownloadDaemonRpc({
            "RECAPTURE",
            std::to_string(id),
            WideToUtf8(newUrl),
            WideToUtf8(userAgent),
            WideToUtf8(cookieHeader),
            WideToUtf8(newSourcePageUrl)
        }, resp, true) && !resp.empty() && resp[0] == "OK";
        if (ok) PullRemoteState(false);
        return ok;
    }
    std::shared_ptr<DownloadTask> target;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        for (auto& t : m_tasks) {
            if (t->id == id && t->ytFormat.empty()) {
                target = t;
                break;
            }
        }
    }
    if (!target) return false;
    target->pauseRequested = true;
    {
        std::lock_guard<std::mutex> mlk(target->metaMutex);
        target->url = newUrl;
        target->finalUrl = newUrl;
        if (!newSourcePageUrl.empty()) target->sourcePageUrl = newSourcePageUrl;
        target->userAgent = userAgent;
        target->cookieHeader = cookieHeader;
        target->errorMessage.clear();
        target->statusDetail = L"Recaptured link, resuming...";
        target->isExternalNative = false;
        target->externalCancelFn = nullptr;
        if (target->partPath.empty()) target->partPath = PartFilePathFor(target->savePath);
    }
    target->ownerPid = 0;
    target->status = static_cast<int>(DownloadStatus::Connecting);
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        SaveHistoryLocked();
    }
    NotifyChanged(true);
    LaunchTaskThread(target, true, true);
    return true;
}

int DownloadManager::RegisterExternalDownload(
    const std::wstring& url,
    const std::wstring& suggestedFilename,
    int64_t totalBytes,
    std::wstring& outSavePath,
    std::function<void()> onCancel,
    const std::wstring& sourcePageUrl,
    const std::wstring& customSavePath
) {
    if (m_isClientProxy) {
        std::vector<std::string> resp;
        if (nanami_dl_ipc::CallDownloadDaemonRpc({
                "REG_EXT",
                WideToUtf8(url),
                WideToUtf8(suggestedFilename),
                std::to_string(totalBytes),
                WideToUtf8(sourcePageUrl),
                std::to_string(GetCurrentProcessId()),
                WideToUtf8(customSavePath)
            }, resp, true) && resp.size() >= 3 && resp[0] == "OK") {
            outSavePath = Utf8ToWide(resp[2]);
            PullRemoteState(false);
            return std::atoi(resp[1].c_str());
        }
        return -1;
    }
    auto task = std::make_shared<DownloadTask>();
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        task->id = m_nextId++;
        task->url = url;
        task->finalUrl = url;
        task->sourcePageUrl = sourcePageUrl;
        if (!customSavePath.empty()) {
            size_t sl = customSavePath.find_last_of(L"\\/");
            std::wstring base = (sl == std::wstring::npos) ? customSavePath : customSavePath.substr(sl + 1);
            task->filename = base.empty() ? (suggestedFilename.empty() ? GuessFilenameFromUrl(url) : SanitizeFilename(suggestedFilename)) : base;
            task->savePath = customSavePath;
            task->hasExplicitSavePath = true;
        } else {
            task->filename = suggestedFilename.empty() ? GuessFilenameFromUrl(url) : SanitizeFilename(suggestedFilename);
            task->savePath = DeduplicatePath(GetDownloadsFolder(), task->filename);
        }
        outSavePath = task->savePath;
        task->totalBytes = totalBytes > 0 ? totalBytes : 0;
        task->status = static_cast<int>(DownloadStatus::Downloading);
        task->isExternalNative = true;
        task->activeConnections = 1;
        task->externalCancelFn = std::move(onCancel);
        auto seg = std::make_shared<SegmentRuntime>();
        seg->start = 0;
        seg->end.store(totalBytes > 0 ? (totalBytes - 1) : -1);
        seg->downloaded = 0;
        task->segments.push_back(std::move(seg));
        task->statusDetail = L"Direct";
        m_tasks.insert(m_tasks.begin(), task);
        SaveHistoryLocked();
    }
    NotifyChanged(true);
    return task->id;
}

bool DownloadManager::ReattachExternalDownload(
    int id,
    const std::wstring& url,
    const std::wstring& suggestedFilename,
    int64_t totalBytes,
    std::wstring& outSavePath,
    std::function<void()> onCancel,
    const std::wstring& sourcePageUrl
) {
    if (id <= 0 || id >= kTorrentIdBase) return false;
    if (m_isClientProxy) {
        std::vector<std::string> resp;
        if (nanami_dl_ipc::CallDownloadDaemonRpc({
                "REATTACH_EXT",
                std::to_string(id),
                WideToUtf8(url),
                WideToUtf8(suggestedFilename),
                std::to_string(totalBytes),
                WideToUtf8(sourcePageUrl),
                std::to_string(GetCurrentProcessId())
            }, resp, true) && resp.size() >= 2 && resp[0] == "OK") {
            outSavePath = Utf8ToWide(resp[1]);
            PullRemoteState(false);
            return true;
        }
        return false;
    }
    std::shared_ptr<DownloadTask> target;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        for (auto& t : m_tasks) {
            if (t->id == id && t->ytFormat.empty()) {
                target = t;
                break;
            }
        }
        if (!target) return false;
        target->url = url;
        target->finalUrl = url;
        if (!sourcePageUrl.empty()) target->sourcePageUrl = sourcePageUrl;
        if (target->savePath.empty()) {
            target->filename = suggestedFilename.empty() ? GuessFilenameFromUrl(url) : SanitizeFilename(suggestedFilename);
            target->savePath = DeduplicatePath(GetDownloadsFolder(), target->filename);
        }
        outSavePath = target->savePath;
        target->cancelRequested = false;
        target->pauseRequested = false;
        target->downloadedBytes = 0;
        target->totalBytes = totalBytes > 0 ? totalBytes : 0;
        target->speedBytesPerSec = 0.0;
        target->activeConnections = 1;
        target->isExternalNative = true;
        {
            std::lock_guard<std::mutex> mlk(target->metaMutex);
            target->externalCancelFn = std::move(onCancel);
            target->errorMessage.clear();
            target->statusDetail = L"Direct";
            target->segments.clear();
            auto seg = std::make_shared<SegmentRuntime>();
            seg->start = 0;
            seg->end.store(totalBytes > 0 ? (totalBytes - 1) : -1);
            seg->downloaded = 0;
            target->segments.push_back(std::move(seg));
        }
        target->status = static_cast<int>(DownloadStatus::Downloading);
        SaveHistoryLocked();
    }
    NotifyChanged(true);
    return true;
}

bool DownloadManager::UpdateExternalDownloadProgress(int id, int64_t downloadedBytes, int64_t totalBytes, double speedBytesPerSec) {
    if (m_isClientProxy) {
        std::vector<std::string> resp;
        if (nanami_dl_ipc::CallDownloadDaemonRpc({
                "UPD_EXT",
                std::to_string(id),
                std::to_string(downloadedBytes),
                std::to_string(totalBytes),
                std::to_string(speedBytesPerSec)
            }, resp, false) && resp.size() >= 2 && resp[0] == "OK") {
            return resp[1] != "1";
        }
        return true;
    }
    std::shared_ptr<DownloadTask> target;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        for (auto& t : m_tasks) {
            if (t->id == id) { target = t; break; }
        }
    }
    if (!target) return false;
    if (target->cancelRequested.load()) return false;
    target->downloadedBytes = downloadedBytes;
    if (totalBytes > 0) target->totalBytes = totalBytes;
    target->speedBytesPerSec = speedBytesPerSec;
    {
        std::lock_guard<std::mutex> mlk(target->metaMutex);
        if (!target->segments.empty()) {
            target->segments[0]->downloaded = downloadedBytes;
            if (totalBytes > 0) target->segments[0]->end.store(totalBytes - 1);
        }
    }
    NotifyChanged(false);
    return true;
}

void DownloadManager::CompleteExternalDownload(int id, bool success, bool canceled, const std::wstring& errorMessage) {
    if (m_isClientProxy) {
        std::vector<std::string> resp;
        nanami_dl_ipc::CallDownloadDaemonRpc({
            "DONE_EXT",
            std::to_string(id),
            success ? "1" : "0",
            canceled ? "1" : "0",
            WideToUtf8(errorMessage)
        }, resp, false);
        RequestRemoteRefresh();
        return;
    }
    std::shared_ptr<DownloadTask> target;
    std::wstring completedName;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        for (auto& t : m_tasks) {
            if (t->id == id) { target = t; break; }
        }
    }
    if (!target) return;
    target->speedBytesPerSec = 0.0;
    target->activeConnections = 0;
    target->ownerPid = 0;
    bool effectivelyCanceled = canceled || target->cancelRequested.load();
    {
        std::lock_guard<std::mutex> mlk(target->metaMutex);
        target->externalCancelFn = nullptr;
        target->statusDetail.clear();
        if (!success && !effectivelyCanceled) {
            target->errorMessage = errorMessage.empty() ? L"Download interrupted" : errorMessage;
        }
        completedName = target->filename;
    }
    if (effectivelyCanceled) {
        target->status = static_cast<int>(DownloadStatus::Canceled);
    } else if (success) {
        int64_t dl = target->downloadedBytes.load();
        if (target->totalBytes.load() <= 0 && dl > 0) target->totalBytes = dl;
        target->status = static_cast<int>(DownloadStatus::Completed);
    } else {
        target->status = static_cast<int>(DownloadStatus::Failed);
    }
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        SaveHistoryLocked();
    }
    NotifyChanged(true);
    if (success && !effectivelyCanceled) NotifyCompleted(completedName);
}

int DownloadManager::StartYouTubeDownload(
    const std::wstring& videoUrl,
    const std::wstring& suggestedTitle,
    const std::wstring& format
) {
    if (m_isClientProxy) {
        std::vector<std::string> resp;
        if (nanami_dl_ipc::CallDownloadDaemonRpc({
                "START_YT",
                WideToUtf8(videoUrl),
                WideToUtf8(suggestedTitle),
                WideToUtf8(format)
            }, resp, true) && resp.size() >= 2 && resp[0] == "OK") {
            PullRemoteState(false);
            return std::atoi(resp[1].c_str());
        }
        return -1;
    }
    std::wstring fmt = format;
    for (auto& c : fmt) c = static_cast<wchar_t>(towlower(c));
    if (fmt != L"mp4" && fmt != L"m4a" && fmt != L"mp3") fmt = L"mp4";

    std::wstring title = suggestedTitle;
    size_t dashYt = title.rfind(L" - YouTube");
    if (dashYt != std::wstring::npos && dashYt > 0) title = title.substr(0, dashYt);
    if (title.empty()) title = L"YouTube " + fmt;
    std::wstring displayName = SanitizeFilename(title + L"." + fmt);

    auto task = std::make_shared<DownloadTask>();
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        task->id = m_nextId++;
        task->url = videoUrl;
        task->finalUrl = videoUrl;
        task->sourcePageUrl = videoUrl;
        task->filename = displayName;
        task->savePath.clear();
        task->ytFormat = fmt;
        task->status = static_cast<int>(DownloadStatus::Connecting);
        task->statusDetail = L"Starting yt-dlp...";
        m_tasks.insert(m_tasks.begin(), task);
        SaveHistoryLocked();
    }
    NotifyChanged(true);
    LaunchTaskThread(task, false);
    return task->id;
}

void DownloadManager::LaunchTaskThread(std::shared_ptr<DownloadTask> task, bool isResume, bool isRecapture) {
    ++m_activeThreads;
    std::thread([this, task, isResume, isRecapture]() {
        struct ActiveGuard {
            std::atomic<int>& cnt;
            ~ActiveGuard() { --cnt; }
        } guard{ m_activeThreads };

        bool acquired = false;
        for (int waited = 0; waited < 240 && !m_shuttingDown.load(); ++waited) {
            bool expected = false;
            if (task->running.compare_exchange_strong(expected, true)) {
                acquired = true;
                break;
            }
            Sleep(25);
        }
        if (!acquired || m_shuttingDown.load()) return;
        struct RunningGuard {
            std::atomic<bool>& flag;
            ~RunningGuard() { flag.store(false); }
        } runGuard{ task->running };

        if (!task->ytFormat.empty()) {
            RunYouTubeTask(task);
        } else if (isRecapture) {
            RunRecaptureTask(task);
        } else {
            RunTask(task, isResume);
        }
    }).detach();
}

namespace {

std::wstring EnsureToolsDir() {
    std::wstring root = GetAppDataRoot();
    CreateDirectoryW(root.c_str(), nullptr);
    std::wstring tools = root + L"\\tools";
    CreateDirectoryW(tools.c_str(), nullptr);
    return tools;
}

bool StreamHttpsToFile(
    const std::wstring& url,
    const std::wstring& destPath,
    const std::atomic<bool>& cancelFlag,
    const std::atomic<bool>& shutdownFlag,
    std::function<void(int64_t dl, int64_t tot)> onProg
) {
    CrackedUrl cu = CrackUrlW(url);
    if (!cu.ok) return false;
    HINTERNET hSession = WinHttpOpen(L"NanamiBrowser/3.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return false;
    WinHttpSetTimeouts(hSession, 15000, 15000, 30000, 60000);
    DWORD redir = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(hSession, WINHTTP_OPTION_REDIRECT_POLICY, &redir, sizeof(redir));

    HINTERNET hConnect = WinHttpConnect(hSession, cu.host.c_str(), cu.port, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        return false;
    }
    DWORD flags = cu.https ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hReq = WinHttpOpenRequest(hConnect, L"GET", cu.path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hReq) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return false;
    }

    bool ok = false;
    std::wstring partPath = destPath + L".part";
    if (WinHttpSendRequest(hReq, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(hReq, nullptr)) {
        DWORD status = 0;
        DWORD stSz = sizeof(status);
        WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &stSz, WINHTTP_NO_HEADER_INDEX);
        if (status >= 200 && status < 300) {
            int64_t total = 0;
            std::wstring cl = QueryHeaderString(hReq, WINHTTP_QUERY_CONTENT_LENGTH);
            if (!cl.empty()) total = _wcstoi64(cl.c_str(), nullptr, 10);

            HANDLE hFile = CreateFileW(partPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (hFile != INVALID_HANDLE_VALUE) {
                std::vector<char> buf(64 * 1024);
                int64_t writtenTotal = 0;
                ok = true;
                while (!cancelFlag.load() && !shutdownFlag.load()) {
                    DWORD nRead = 0;
                    if (!WinHttpReadData(hReq, buf.data(), static_cast<DWORD>(buf.size()), &nRead)) {
                        ok = false;
                        break;
                    }
                    if (nRead == 0) break;
                    DWORD nWritten = 0;
                    if (!WriteFile(hFile, buf.data(), nRead, &nWritten, nullptr) || nWritten != nRead) {
                        ok = false;
                        break;
                    }
                    writtenTotal += nWritten;
                    if (onProg) onProg(writtenTotal, total);
                }
                CloseHandle(hFile);
                if (cancelFlag.load() || shutdownFlag.load()) ok = false;
                if (ok) {
                    if (!MoveFileExW(partPath.c_str(), destPath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED)) {
                        ok = false;
                    }
                }
                if (!ok) DeleteFileW(partPath.c_str());
            }
        }
    }

    WinHttpCloseHandle(hReq);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return ok;
}

std::wstring FindExistingTool(const std::wstring& exeName) {
    std::wstring local = EnsureToolsDir() + L"\\" + exeName;
    if (GetFileAttributesW(local.c_str()) != INVALID_FILE_ATTRIBUTES) return local;
    wchar_t found[MAX_PATH]{};
    if (SearchPathW(nullptr, exeName.c_str(), nullptr, MAX_PATH, found, nullptr) > 0) {
        return found;
    }
    return {};
}

bool ExtractFfmpegFromZip(const std::wstring& zipPath, const std::wstring& toolsDir) {
    auto escPsSingle = [](const std::wstring& s) {
        std::wstring out;
        out.reserve(s.size() + 8);
        for (wchar_t ch : s) {
            if (ch == L'\'') out += L"''";
            else out.push_back(ch);
        }
        return out;
    };
    std::wstring ps =
        L"powershell.exe -NoProfile -NonInteractive -WindowStyle Hidden -Command \""
        L"Add-Type -AssemblyName System.IO.Compression.FileSystem; "
        L"$z = [System.IO.Compression.ZipFile]::OpenRead('" + escPsSingle(zipPath) + L"'); "
        L"foreach ($e in $z.Entries) { "
        L"  if ($e.Name -eq 'ffmpeg.exe' -or $e.Name -eq 'ffprobe.exe') { "
        L"    [System.IO.Compression.ZipFileExtensions]::ExtractToFile($e, (Join-Path '" + escPsSingle(toolsDir) + L"' $e.Name), $true) "
        L"  } "
        L"}; $z.Dispose()\"";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    std::vector<wchar_t> cmdBuf(ps.begin(), ps.end());
    cmdBuf.push_back(L'\0');
    if (!CreateProcessW(nullptr, cmdBuf.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        return false;
    }
    WaitForSingleObject(pi.hProcess, 120000);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return code == 0;
}

double ParseDoubleSafe(const std::string& s) {
    if (s.empty() || s == "NA" || s == "None") return 0.0;
    try { return std::stod(s); } catch (...) { return 0.0; }
}

int64_t ParseInt64Safe(const std::string& s) {
    if (s.empty() || s == "NA" || s == "None") return 0;
    try { return static_cast<int64_t>(std::stod(s)); } catch (...) { return 0; }
}

bool IsFileOlderThanHours(const std::wstring& path, uint64_t hours) {
    WIN32_FILE_ATTRIBUTE_DATA fad{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad)) return true;
    ULARGE_INTEGER ft{};
    ft.LowPart = fad.ftLastWriteTime.dwLowDateTime;
    ft.HighPart = fad.ftLastWriteTime.dwHighDateTime;
    FILETIME nowFt{};
    GetSystemTimeAsFileTime(&nowFt);
    ULARGE_INTEGER now{};
    now.LowPart = nowFt.dwLowDateTime;
    now.HighPart = nowFt.dwHighDateTime;
    if (now.QuadPart <= ft.QuadPart) return false;
    return (now.QuadPart - ft.QuadPart) >= (hours * 3600ULL * 10000000ULL);
}

bool IsRetryableYouTubeError(const std::wstring& err) {
    if (err.empty()) return true;
    std::wstring low = err;
    for (auto& c : low) c = static_cast<wchar_t>(towlower(c));
    return low.find(L"403") != std::wstring::npos ||
           low.find(L"forbidden") != std::wstring::npos ||
           low.find(L"sign in") != std::wstring::npos ||
           low.find(L"nsig") != std::wstring::npos ||
           low.find(L"cipher") != std::wstring::npos ||
           low.find(L"po token") != std::wstring::npos ||
           low.find(L"unable to extract") != std::wstring::npos ||
           low.find(L"failed to extract") != std::wstring::npos ||
           low.find(L"requested format") != std::wstring::npos ||
           low.find(L"js challenge") != std::wstring::npos;
}

std::wstring QuoteWinArg(const std::wstring& arg) {
    std::wstring out;
    out.reserve(arg.size() + 8);
    out.push_back(L'"');
    size_t backslashes = 0;
    for (wchar_t ch : arg) {
        if (ch == L'\\') {
            ++backslashes;
        } else if (ch == L'"') {
            out.append(backslashes * 2 + 1, L'\\');
            out.push_back(L'"');
            backslashes = 0;
        } else {
            if (backslashes > 0) {
                out.append(backslashes, L'\\');
                backslashes = 0;
            }
            out.push_back(ch);
        }
    }
    if (backslashes > 0) out.append(backslashes * 2, L'\\');
    out.push_back(L'"');
    return out;
}

bool IsSafeHttpUrlW(const std::wstring& url) {
    if (url.size() < 8) return false;
    bool http = (_wcsnicmp(url.c_str(), L"http://", 7) == 0 || _wcsnicmp(url.c_str(), L"https://", 8) == 0);
    if (!http) return false;
    for (wchar_t ch : url) {
        if (ch < 0x20 || ch == 0x7F) return false;
    }
    return true;
}

std::mutex g_ytToolSetupMutex;

} // namespace

void DownloadManager::RunYouTubeTask(std::shared_ptr<DownloadTask> task) {
    task->pauseRequested = false;
    task->cancelRequested = false;
    task->downloadedBytes = 0;
    task->totalBytes = 0;
    task->speedBytesPerSec = 0.0;
    task->status = static_cast<int>(DownloadStatus::Connecting);
    auto setDetail = [&](const std::wstring& msg) {
        std::lock_guard<std::mutex> mlk(task->metaMutex);
        task->statusDetail = msg;
    };

    std::wstring ytUrl;
    {
        std::lock_guard<std::mutex> mlk(task->metaMutex);
        ytUrl = task->url;
    }
    if (!IsSafeHttpUrlW(ytUrl)) {
        {
            std::lock_guard<std::mutex> mlk(task->metaMutex);
            task->errorMessage = L"Invalid YouTube URL";
            task->statusDetail.clear();
        }
        task->status = static_cast<int>(DownloadStatus::Failed);
        NotifyChanged(true);
        return;
    }

    setDetail(L"Checking yt-dlp...");
    NotifyChanged();

    std::wstring toolsDir = EnsureToolsDir();
    std::wstring localYtDlp = toolsDir + L"\\yt-dlp.exe";
    std::wstring ytDlpPath = FindExistingTool(L"yt-dlp.exe");
    bool updatedYtDlpThisRun = false;

    auto downloadLatestYtDlp = [&](const std::wstring& label, bool forceUpdate) -> bool {
        std::lock_guard<std::mutex> tlk(g_ytToolSetupMutex);
        // Re-check inside lock so concurrent YT tasks don't race to overwrite a fresh or running yt-dlp.exe
        bool localExists = (GetFileAttributesW(localYtDlp.c_str()) != INVALID_FILE_ATTRIBUTES);
        if (!forceUpdate && localExists && !IsFileOlderThanHours(localYtDlp, 24)) {
            ytDlpPath = localYtDlp;
            updatedYtDlpThisRun = true;
            return true;
        }
        setDetail(label);
        task->downloadedBytes = 0;
        task->totalBytes = 0;
        NotifyChanged();
        std::wstring stagedNew = localYtDlp + L".new." + std::to_wstring(GetCurrentThreadId());
        bool ok = StreamHttpsToFile(
            L"https://github.com/yt-dlp/yt-dlp-nightly-builds/releases/latest/download/yt-dlp.exe",
            stagedNew,
            task->cancelRequested,
            m_shuttingDown,
            [&](int64_t dl, int64_t tot) {
                task->downloadedBytes = dl;
                task->totalBytes = tot;
            }
        );
        if (!ok && !task->cancelRequested.load() && !m_shuttingDown.load()) {
            ok = StreamHttpsToFile(
                L"https://github.com/yt-dlp/yt-dlp/releases/latest/download/yt-dlp.exe",
                stagedNew,
                task->cancelRequested,
                m_shuttingDown,
                [&](int64_t dl, int64_t tot) {
                    task->downloadedBytes = dl;
                    task->totalBytes = tot;
                }
            );
        }
        if (ok) {
            // Windows permits renaming a running .exe out of the way so concurrent yt-dlp tasks keep running safely
            if (GetFileAttributesW(localYtDlp.c_str()) != INVALID_FILE_ATTRIBUTES) {
                std::wstring oldBak = localYtDlp + L".old";
                DeleteFileW(oldBak.c_str());
                MoveFileExW(localYtDlp.c_str(), oldBak.c_str(), MOVEFILE_REPLACE_EXISTING);
            }
            if (MoveFileExW(stagedNew.c_str(), localYtDlp.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED)) {
                ytDlpPath = localYtDlp;
                updatedYtDlpThisRun = true;
                return true;
            }
            DeleteFileW(stagedNew.c_str());
        } else {
            DeleteFileW(stagedNew.c_str());
        }
        if (GetFileAttributesW(localYtDlp.c_str()) != INVALID_FILE_ATTRIBUTES) {
            ytDlpPath = localYtDlp;
            return true;
        }
        return false;
    };

    if (ytDlpPath.empty()) {
        bool ok = downloadLatestYtDlp(L"Setting up yt-dlp (first time)...", false);
        if (task->cancelRequested.load() || m_shuttingDown.load()) {
            task->status = static_cast<int>(DownloadStatus::Canceled);
            setDetail(L"");
            NotifyChanged();
            return;
        }
        if (!ok) {
            {
                std::lock_guard<std::mutex> mlk(task->metaMutex);
                task->errorMessage = L"Could not download yt-dlp";
                task->statusDetail.clear();
            }
            task->status = static_cast<int>(DownloadStatus::Failed);
            NotifyChanged();
            return;
        }
    } else if (_wcsicmp(ytDlpPath.c_str(), localYtDlp.c_str()) == 0 && IsFileOlderThanHours(localYtDlp, 24)) {
        // Keep managed yt-dlp fresh so YouTube cipher changes don't cause 403 Forbidden
        downloadLatestYtDlp(L"Updating yt-dlp...", false);
        if (task->cancelRequested.load() || m_shuttingDown.load()) {
            task->status = static_cast<int>(DownloadStatus::Canceled);
            setDetail(L"");
            NotifyChanged();
            return;
        }
    }

    // Ensure a JS runtime for yt-dlp EJS YouTube challenge solving (deno -> node -> bun -> auto-fetched QuickJS)
    std::wstring jsRuntimeOpt;
    std::wstring denoPath = FindExistingTool(L"deno.exe");
    std::wstring nodePath = denoPath.empty() ? FindExistingTool(L"node.exe") : L"";
    std::wstring bunPath = (denoPath.empty() && nodePath.empty()) ? FindExistingTool(L"bun.exe") : L"";
    if (!denoPath.empty()) {
        jsRuntimeOpt = L"--js-runtimes " + QuoteWinArg(L"deno:" + denoPath) + L" ";
    } else if (!nodePath.empty()) {
        jsRuntimeOpt = L"--js-runtimes " + QuoteWinArg(L"node:" + nodePath) + L" ";
    } else if (!bunPath.empty()) {
        jsRuntimeOpt = L"--js-runtimes " + QuoteWinArg(L"bun:" + bunPath) + L" ";
    } else {
        std::wstring qjsPath = FindExistingTool(L"qjs.exe");
        if (qjsPath.empty()) {
            std::lock_guard<std::mutex> tlk(g_ytToolSetupMutex);
            qjsPath = FindExistingTool(L"qjs.exe");
            if (qjsPath.empty()) {
                setDetail(L"Setting up YouTube JS solver...");
                task->downloadedBytes = 0;
                task->totalBytes = 0;
                NotifyChanged();
                std::wstring qjsTarget = toolsDir + L"\\qjs.exe";
                if (StreamHttpsToFile(
                        L"https://github.com/quickjs-ng/quickjs/releases/latest/download/qjs-windows-x86_64.exe",
                        qjsTarget,
                        task->cancelRequested,
                        m_shuttingDown,
                        [&](int64_t dl, int64_t tot) {
                            task->downloadedBytes = dl;
                            task->totalBytes = tot;
                        })) {
                    qjsPath = qjsTarget;
                }
            }
        }
        if (task->cancelRequested.load() || m_shuttingDown.load()) {
            task->status = static_cast<int>(DownloadStatus::Canceled);
            setDetail(L"");
            NotifyChanged();
            return;
        }
        if (!qjsPath.empty()) {
            jsRuntimeOpt = L"--js-runtimes " + QuoteWinArg(L"quickjs:" + qjsPath) + L" ";
        }
    }

    // Ensure ffmpeg for MP3 conversion and HD MP4 muxing (M4A needs no ffmpeg!)
    std::wstring ffmpegPath = FindExistingTool(L"ffmpeg.exe");
    if (ffmpegPath.empty() && (task->ytFormat == L"mp3" || task->ytFormat == L"mp4")) {
        std::lock_guard<std::mutex> tlk(g_ytToolSetupMutex);
        ffmpegPath = FindExistingTool(L"ffmpeg.exe");
        if (ffmpegPath.empty()) {
            setDetail(L"Setting up ffmpeg (first time)...");
            task->downloadedBytes = 0;
            task->totalBytes = 0;
            NotifyChanged();
            std::wstring zipPath = toolsDir + L"\\ffmpeg-win64.zip";
            bool dlOk = StreamHttpsToFile(
                L"https://github.com/yt-dlp/FFmpeg-Builds/releases/download/latest/ffmpeg-master-latest-win64-gpl.zip",
                zipPath,
                task->cancelRequested,
                m_shuttingDown,
                [&](int64_t dl, int64_t tot) {
                    task->downloadedBytes = dl;
                    task->totalBytes = tot;
                }
            );
            if (task->cancelRequested.load() || m_shuttingDown.load()) {
                DeleteFileW(zipPath.c_str());
                task->status = static_cast<int>(DownloadStatus::Canceled);
                setDetail(L"");
                NotifyChanged();
                return;
            }
            if (dlOk) {
                setDetail(L"Extracting ffmpeg...");
                NotifyChanged();
                ExtractFfmpegFromZip(zipPath, toolsDir);
                DeleteFileW(zipPath.c_str());
                ffmpegPath = FindExistingTool(L"ffmpeg.exe");
            }
            if (ffmpegPath.empty() && task->ytFormat == L"mp3") {
                {
                    std::lock_guard<std::mutex> mlk(task->metaMutex);
                    task->errorMessage = L"Could not set up ffmpeg for MP3";
                    task->statusDetail.clear();
                }
                task->status = static_cast<int>(DownloadStatus::Failed);
                NotifyChanged();
                return;
            }
        }
    }

    std::wstring dlDir = GetDownloadsFolder();

    auto buildCmd = [&](const std::wstring& extraArgs) -> std::wstring {
        std::wstring cmd = QuoteWinArg(ytDlpPath) + L" --no-playlist --match-filter \"!is_live\" --newline --windows-filenames --encoding utf-8 --retries 3 --fragment-retries 3 --remote-components ejs:github ";
        cmd += jsRuntimeOpt;
        if (!extraArgs.empty()) {
            cmd += extraArgs + L" ";
        }
        if (!ffmpegPath.empty()) {
            cmd += L"--ffmpeg-location " + QuoteWinArg(ffmpegPath) + L" ";
        }
        if (task->ytFormat == L"mp4") {
            if (!ffmpegPath.empty()) {
                cmd += L"-f \"bv*[ext=mp4]+ba[ext=m4a]/b[ext=mp4]/bv*+ba/b\" --merge-output-format mp4 ";
            } else {
                cmd += L"-f \"b[ext=mp4]/18/b\" ";
            }
        } else if (task->ytFormat == L"mp3") {
            cmd += L"-f \"ba/b\" -x --audio-format mp3 --audio-quality 0 ";
        } else {
            // m4a
            if (!ffmpegPath.empty()) {
                cmd += L"-f \"ba[ext=m4a]/ba[acodec^=mp4a]/ba\" -x --audio-format m4a ";
            } else {
                cmd += L"-f \"ba[ext=m4a]/ba[acodec^=mp4a]/ba\" ";
            }
        }
        cmd += L"--progress-template \"download:NANAMI_PROG:%(progress.downloaded_bytes)s|%(progress.total_bytes)s|%(progress.total_bytes_estimate)s|%(progress.speed)s\" ";
        cmd += L"--print \"after_move:NANAMI_FILE:%(filepath)s\" ";
        cmd += L"-P " + QuoteWinArg(L"home:" + dlDir) + L" -o \"%(title).120B.%(ext)s\" -- " + QuoteWinArg(ytUrl);
        return cmd;
    };

    auto runYtAttempt = [&](const std::wstring& extraArgs, const std::wstring& detailMsg, bool& outLiveRejected, std::wstring& outFinalFile, std::wstring& outLastErr) -> bool {
        outLiveRejected = false;
        outFinalFile.clear();
        outLastErr.clear();
        task->downloadedBytes = 0;
        task->totalBytes = 0;
        task->speedBytesPerSec = 0.0;
        task->status = static_cast<int>(DownloadStatus::Connecting);
        setDetail(detailMsg);
        NotifyChanged();

        std::wstring cmd = buildCmd(extraArgs);

        SECURITY_ATTRIBUTES sa{};
        sa.nLength = sizeof(sa);
        sa.bInheritHandle = TRUE;
        HANDLE hReadPipe = nullptr;
        HANDLE hWritePipe = nullptr;
        if (!CreatePipe(&hReadPipe, &hWritePipe, &sa, 0)) {
            outLastErr = L"Could not start yt-dlp";
            return false;
        }
        SetHandleInformation(hReadPipe, HANDLE_FLAG_INHERIT, 0);

        HANDLE hJob = CreateJobObjectW(nullptr, nullptr);
        if (hJob) {
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION jeli{};
            jeli.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
            SetInformationJobObject(hJob, JobObjectExtendedLimitInformation, &jeli, sizeof(jeli));
        }

        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        si.hStdOutput = hWritePipe;
        si.hStdError = hWritePipe;
        si.hStdInput = nullptr;

        PROCESS_INFORMATION pi{};
        std::vector<wchar_t> cmdBuf(cmd.begin(), cmd.end());
        cmdBuf.push_back(L'\0');

        if (!CreateProcessW(nullptr, cmdBuf.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, nullptr, &si, &pi)) {
            if (hJob) CloseHandle(hJob);
            CloseHandle(hWritePipe);
            CloseHandle(hReadPipe);
            outLastErr = L"Failed to launch yt-dlp";
            return false;
        }
        CloseHandle(hWritePipe);
        task->childPid = pi.dwProcessId;
        if (hJob) {
            if (!AssignProcessToJobObject(hJob, pi.hProcess)) {
                CloseHandle(hJob);
                hJob = nullptr;
            } else {
                std::lock_guard<std::mutex> mlk(task->metaMutex);
                task->hJob = hJob;
            }
        }
        ResumeThread(pi.hThread);

        std::string lineBuf;
        char readBuf[1024]{};
        DWORD bytesRead = 0;

        auto processLine = [&](const std::string& rawLine) {
            std::string line = rawLine;
            while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
            if (line.empty()) return;

            if (line.rfind("NANAMI_PROG:", 0) == 0) {
                std::string rest = line.substr(12);
                std::vector<std::string> cols;
                size_t p = 0;
                while (true) {
                    size_t bar = rest.find('|', p);
                    if (bar == std::string::npos) { cols.push_back(rest.substr(p)); break; }
                    cols.push_back(rest.substr(p, bar - p));
                    p = bar + 1;
                }
                if (cols.size() >= 4) {
                    int64_t dl = ParseInt64Safe(cols[0]);
                    int64_t tot = ParseInt64Safe(cols[1]);
                    if (tot <= 0) tot = ParseInt64Safe(cols[2]);
                    double spd = ParseDoubleSafe(cols[3]);
                    if (dl > 0) task->downloadedBytes = dl;
                    if (tot > 0) task->totalBytes = tot;
                    if (spd > 0.0) task->speedBytesPerSec = spd;
                    task->status = static_cast<int>(DownloadStatus::Downloading);
                    setDetail(L"");
                }
            } else if (line.rfind("NANAMI_FILE:", 0) == 0) {
                std::wstring fp = Utf8ToWide(line.substr(12));
                if (!fp.empty()) {
                    outFinalFile = fp;
                    size_t sl = fp.find_last_of(L"\\/");
                    std::wstring base = (sl == std::wstring::npos) ? fp : fp.substr(sl + 1);
                    std::lock_guard<std::mutex> lk(m_mutex);
                    task->savePath = fp;
                    if (!base.empty()) task->filename = base;
                }
            } else if (line.find("does not pass filter") != std::string::npos && line.find("is_live") != std::string::npos) {
                outLiveRejected = true;
                outLastErr = L"Cannot download an ongoing livestream";
            } else if (line.find("[ExtractAudio]") != std::string::npos || line.find("[Merger]") != std::string::npos || line.find("[Fixup") != std::string::npos) {
                task->status = static_cast<int>(DownloadStatus::Downloading);
                setDetail(task->ytFormat == L"mp3" ? L"Converting to MP3..." : L"Finalizing file...");
                NotifyChanged();
            } else if (line.rfind("ERROR:", 0) == 0) {
                outLastErr = Utf8ToWide(line.substr(6));
                while (!outLastErr.empty() && iswspace(outLastErr.front())) outLastErr.erase(outLastErr.begin());
            }
        };

        while (ReadFile(hReadPipe, readBuf, sizeof(readBuf), &bytesRead, nullptr) && bytesRead > 0) {
            if (task->cancelRequested.load() || m_shuttingDown.load()) {
                TerminateTaskChildTree(task);
                break;
            }
            lineBuf.append(readBuf, bytesRead);
            size_t nl = 0;
            while ((nl = lineBuf.find_first_of("\r\n")) != std::string::npos) {
                processLine(lineBuf.substr(0, nl));
                lineBuf.erase(0, nl + 1);
            }
            if (lineBuf.size() > 8192) {
                lineBuf.erase(0, lineBuf.size() - 2048);
            }
        }
        if (!lineBuf.empty()) processLine(lineBuf);

        WaitForSingleObject(pi.hProcess, 4000);
        DWORD exitCode = 1;
        GetExitCodeProcess(pi.hProcess, &exitCode);
        task->childPid = 0;
        HANDLE staleJob = nullptr;
        {
            std::lock_guard<std::mutex> mlk(task->metaMutex);
            staleJob = task->hJob;
            task->hJob = nullptr;
        }
        if (staleJob) CloseHandle(staleJob);
        CloseHandle(hReadPipe);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);

        return !outLiveRejected && exitCode == 0 && !outFinalFile.empty() &&
               GetFileAttributesW(outFinalFile.c_str()) != INVALID_FILE_ATTRIBUTES;
    };

    bool liveRejected = false;
    std::wstring finalFilePath;
    std::wstring lastErrLine;

    bool succeeded = runYtAttempt(L"", L"Fetching YouTube stream...", liveRejected, finalFilePath, lastErrLine);

    // Self-healing retry chain for HTTP 403 Forbidden / cipher / IPv6 blocks
    if (!succeeded && !liveRejected && !task->cancelRequested.load() && !m_shuttingDown.load() && IsRetryableYouTubeError(lastErrLine)) {
        if (!updatedYtDlpThisRun) {
            downloadLatestYtDlp(L"Updating yt-dlp...", true);
        }
        if (!task->cancelRequested.load() && !m_shuttingDown.load()) {
            succeeded = runYtAttempt(
                L"--rm-cache-dir -4",
                L"Retrying YouTube (IPv4 + fresh cache)...",
                liveRejected,
                finalFilePath,
                lastErrLine
            );
        }
        if (!succeeded && !liveRejected && !task->cancelRequested.load() && !m_shuttingDown.load()) {
            succeeded = runYtAttempt(
                L"--rm-cache-dir --extractor-args \"youtube:player_client=visionos,web_safari,ios\"",
                L"Retrying YouTube (alternate client)...",
                liveRejected,
                finalFilePath,
                lastErrLine
            );
        }
    }

    task->speedBytesPerSec = 0.0;
    setDetail(L"");

    std::wstring completedYtName;
    if (task->cancelRequested.load() || m_shuttingDown.load()) {
        task->status = static_cast<int>(DownloadStatus::Canceled);
    } else if (succeeded) {
        WIN32_FILE_ATTRIBUTE_DATA fad{};
        if (GetFileAttributesExW(finalFilePath.c_str(), GetFileExInfoStandard, &fad)) {
            int64_t fsz = (static_cast<int64_t>(fad.nFileSizeHigh) << 32) | static_cast<int64_t>(fad.nFileSizeLow);
            if (fsz > 0) {
                task->totalBytes = fsz;
                task->downloadedBytes = fsz;
            }
        }
        task->status = static_cast<int>(DownloadStatus::Completed);
        std::lock_guard<std::mutex> lk(m_mutex);
        completedYtName = task->filename;
    } else {
        {
            std::lock_guard<std::mutex> mlk(task->metaMutex);
            task->errorMessage = lastErrLine.empty() ? L"yt-dlp download failed" : lastErrLine;
        }
        task->status = static_cast<int>(DownloadStatus::Failed);
    }

    {
        std::lock_guard<std::mutex> lk(m_mutex);
        SaveHistoryLocked();
    }
    NotifyChanged(true);
    if (!completedYtName.empty()) NotifyCompleted(completedYtName);
}

void DownloadManager::RunRecaptureTask(std::shared_ptr<DownloadTask> task) {
    task->pauseRequested = false;
    task->cancelRequested = false;
    task->status = static_cast<int>(DownloadStatus::Connecting);
    task->speedBytesPerSec = 0.0;
    NotifyChanged(true);

    bool hasSegs = false;
    std::wstring partPath;
    {
        std::lock_guard<std::mutex> mlk(task->metaMutex);
        if (task->partPath.empty()) task->partPath = PartFilePathFor(task->savePath);
        partPath = task->partPath;
        hasSegs = !task->segments.empty();
    }
    if (!hasSegs) {
        LoadSegmentState(task);
        std::lock_guard<std::mutex> mlk(task->metaMutex);
        hasSegs = !task->segments.empty();
    }

    bool partExists = !partPath.empty() && (GetFileAttributesW(partPath.c_str()) != INVALID_FILE_ATTRIBUTES);
    bool wantResume = partExists && hasSegs && task->downloadedBytes.load() > 0;

    if (wantResume) {
        std::wstring newUrl;
        std::wstring ua;
        std::wstring cookies;
        {
            std::lock_guard<std::mutex> mlk(task->metaMutex);
            newUrl = task->url;
            ua = task->userAgent;
            cookies = task->cookieHeader;
        }
        ProbeInfo probe = ProbeDownloadUrl(newUrl, ua, cookies);
        if (task->cancelRequested.load() || m_shuttingDown.load()) {
            task->status = static_cast<int>(DownloadStatus::Canceled);
            NotifyChanged(true);
            return;
        }
        int64_t existingTotal = task->totalBytes.load();
        bool sizeMatches = (probe.contentLength <= 0 || existingTotal <= 0 || probe.contentLength == existingTotal);
        if (probe.ok && probe.supportsRanges && sizeMatches) {
            {
                std::lock_guard<std::mutex> mlk(task->metaMutex);
                task->finalUrl = probe.finalUrl;
                task->statusDetail.clear();
            }
            task->supportsRanges = true;
            if (existingTotal <= 0 && probe.contentLength > 0) task->totalBytes = probe.contentLength;
            SaveSegmentState(task);
            RunTask(task, true, false);
            return;
        }
    }

    // No resumable partial file or server changed size/dropped Range support -> cleanly restart with the recaptured link
    task->downloadedBytes = 0;
    {
        std::lock_guard<std::mutex> mlk(task->metaMutex);
        task->segments.clear();
        task->statusDetail.clear();
    }
    RunTask(task, false, m_singleNodeMode.load());
}

void DownloadManager::RunTask(std::shared_ptr<DownloadTask> task, bool isResume, bool forceSingleStream) {
    task->pauseRequested = false;
    task->cancelRequested = false;
    task->status = static_cast<int>(DownloadStatus::Connecting);
    task->speedBytesPerSec = 0.0;
    NotifyChanged(true);

    bool singleNodePref = m_singleNodeMode.load();
    bool useSingleFresh = forceSingleStream || (!isResume && singleNodePref);

    if (!isResume || task->segments.empty() || forceSingleStream) {
        if (useSingleFresh) {
            // Single-node / single-stream mode: skip extra probe so we only touch the link once,
            // while detecting Accept-Ranges on the GET response so Pause/Resume still works if supported!
            task->finalUrl = task->url;
            task->supportsRanges = false;
            task->downloadedBytes = 0;
            {
                std::lock_guard<std::mutex> mlk(task->metaMutex);
                task->statusDetail = singleNodePref ? L"Single node" : L"Single stream";
            }
        } else {
            {
                std::lock_guard<std::mutex> mlk(task->metaMutex);
                task->statusDetail.clear();
            }
            ProbeInfo probe = ProbeDownloadUrl(task->url, task->userAgent, task->cookieHeader);
            if (task->cancelRequested.load() || m_shuttingDown.load()) {
                task->status = static_cast<int>(DownloadStatus::Canceled);
                NotifyChanged(true);
                return;
            }

            if (!probe.ok) {
                // Even if Range probe returned non-200 (some servers dislike Range: 0-0), fall back to direct single stream!
                task->finalUrl = task->url;
                task->supportsRanges = false;
                task->totalBytes = 0;
            } else {
                task->finalUrl = probe.finalUrl;
                task->supportsRanges = probe.supportsRanges;
                if (probe.contentLength > 0) task->totalBytes = probe.contentLength;
                if (!probe.dispFilename.empty() && !task->hasExplicitSavePath) {
                    std::lock_guard<std::mutex> lk(m_mutex);
                    task->filename = probe.dispFilename;
                    task->savePath = DeduplicatePath(GetDownloadsFolder(), task->filename);
                    task->partPath = PartFilePathFor(task->savePath);
                }
            }
        }

        if (task->partPath.empty()) {
            task->partPath = PartFilePathFor(task->savePath);
        }

        int64_t total = task->totalBytes.load();
        int segCount = (!useSingleFresh && task->supportsRanges.load() && total >= kMinSplitSizeBytes) ? kDefaultSegments : 1;
        {
            std::lock_guard<std::mutex> mlk(task->metaMutex);
            task->segments.clear();
            if (segCount > 1) {
                int64_t chunk = total / segCount;
                for (int i = 0; i < segCount; ++i) {
                    auto seg = std::make_shared<SegmentRuntime>();
                    seg->start = i * chunk;
                    seg->end.store((i == segCount - 1) ? (total - 1) : ((i + 1) * chunk - 1));
                    seg->downloaded.store(0);
                    seg->active.store(false);
                    seg->done.store(false);
                    task->segments.push_back(std::move(seg));
                }
            } else {
                auto seg = std::make_shared<SegmentRuntime>();
                seg->start = 0;
                seg->end.store((!useSingleFresh && total > 0) ? (total - 1) : -1);
                seg->downloaded.store(0);
                seg->active.store(false);
                seg->done.store(false);
                task->segments.push_back(std::move(seg));
            }
        }

        // Create and pre-allocate .part file cleanly (skip pre-allocating on single-stream fallback)
        HANDLE hInit = CreateFileW(
            task->partPath.c_str(),
            GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr,
            CREATE_ALWAYS,
            FILE_ATTRIBUTE_NORMAL,
            nullptr
        );
        if (hInit == INVALID_HANDLE_VALUE) {
            {
                std::lock_guard<std::mutex> mlk(task->metaMutex);
                task->errorMessage = L"Could not create file in Downloads";
            }
            task->status = static_cast<int>(DownloadStatus::Failed);
            NotifyChanged(true);
            return;
        }
        if (!useSingleFresh && total > 0) {
            LARGE_INTEGER li{};
            li.QuadPart = total;
            SetFilePointerEx(hInit, li, nullptr, FILE_BEGIN);
            SetEndOfFile(hInit);
        }
        CloseHandle(hInit);
        SaveSegmentState(task);
    } else {
        std::lock_guard<std::mutex> mlk(task->metaMutex);
        task->statusDetail = singleNodePref ? L"Single node" : L"";
        if (task->partPath.empty()) task->partPath = PartFilePathFor(task->savePath);
        for (auto& s : task->segments) {
            s->active.store(false);
        }
    }

    task->status = static_cast<int>(DownloadStatus::Downloading);
    NotifyChanged(true);

    size_t initialSegCount = 0;
    std::wstring partPath;
    std::wstring savePath;
    {
        std::lock_guard<std::mutex> mlk(task->metaMutex);
        initialSegCount = task->segments.size();
        partPath = task->partPath;
        savePath = task->savePath;
    }
    std::wstring statePath = StateFilePathFor(savePath);

    bool multiSegment = (initialSegCount > 1);
    bool allowSplit = multiSegment && !singleNodePref;
    int workerCount = allowSplit ? kDefaultSegments : 1;
    std::wstring targetUrl = task->finalUrl.empty() ? task->url : task->finalUrl;
    CrackedUrl cu = CrackUrlW(targetUrl);
    if (!cu.ok) {
        {
            std::lock_guard<std::mutex> mlk(task->metaMutex);
            task->errorMessage = L"Invalid download URL";
        }
        task->status = static_cast<int>(DownloadStatus::Failed);
        NotifyChanged();
        return;
    }

    std::atomic<bool> anyFailed{ false };
    std::atomic<bool> rangeRejected{ false };
    std::atomic<bool> speedStop{ false };

    // Smooth speed meter + periodic resume checkpoint thread (250ms tick, checkpoint every 2s)
    std::thread speedThread([this, task, &speedStop]() {
        int64_t prevBytes = task->downloadedBytes.load();
        auto prevTime = std::chrono::steady_clock::now();
        int ticks = 0;
        while (!speedStop.load()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
            if (speedStop.load()) break;
            auto now = std::chrono::steady_clock::now();
            double secs = std::chrono::duration<double>(now - prevTime).count();
            int64_t curBytes = task->downloadedBytes.load();
            if (secs > 0.05) {
                int64_t delta = (curBytes > prevBytes) ? (curBytes - prevBytes) : 0;
                double inst = static_cast<double>(delta) / secs;
                double old = task->speedBytesPerSec.load();
                task->speedBytesPerSec = (old <= 0.1) ? inst : (old * 0.65 + inst * 0.35);
                prevBytes = curBytes;
                prevTime = now;
            }
            if (++ticks % 8 == 0) {
                SaveSegmentState(task);
            }
        }
    });

    std::vector<std::thread> workers;
    std::wstring snapUrl;
    std::wstring snapUserAgent;
    std::wstring snapCookieHeader;
    {
        std::lock_guard<std::mutex> mlk(task->metaMutex);
        snapUrl = task->url;
        snapUserAgent = task->userAgent;
        snapCookieHeader = task->cookieHeader;
    }

    workers.reserve(static_cast<size_t>(workerCount));
    for (int w = 0; w < workerCount; ++w) {
        workers.emplace_back([this, task, w, cu, partPath, snapUrl, snapUserAgent, snapCookieHeader, multiSegment, allowSplit, useSingleFresh, &anyFailed, &rangeRejected]() {
            // Gentle 60ms ramp stagger per worker so CDNs do not rate-limit an instantaneous 8-socket burst
            if (allowSplit && w > 0) {
                int staggerMs = w * 60;
                for (int slept = 0; slept < staggerMs; slept += 20) {
                    if (task->cancelRequested.load() || task->pauseRequested.load() || m_shuttingDown.load() || rangeRejected.load()) {
                        return;
                    }
                    std::this_thread::sleep_for(std::chrono::milliseconds(20));
                }
            }

            while (!task->cancelRequested.load() && !task->pauseRequested.load() && !m_shuttingDown.load() && !rangeRejected.load()) {
                auto seg = ClaimOrSplitSegment(task, allowSplit);
                if (!seg) break;

                struct SegActiveGuard {
                    std::shared_ptr<DownloadTask> t;
                    std::shared_ptr<SegmentRuntime> s;
                    SegActiveGuard(std::shared_ptr<DownloadTask> taskPtr, std::shared_ptr<SegmentRuntime> segPtr)
                        : t(std::move(taskPtr)), s(std::move(segPtr)) {
                        t->activeConnections.fetch_add(1);
                    }
                    ~SegActiveGuard() {
                        s->active.store(false);
                        t->activeConnections.fetch_sub(1);
                    }
                } activeGuard(task, seg);

                constexpr int kMaxConsecutiveFailures = 4;
                constexpr int kMaxTotalAttempts = 12;
                int consecutiveFailures = 0;
                int totalAttempts = 0;
                bool ok = false;

                while (totalAttempts < kMaxTotalAttempts && consecutiveFailures < kMaxConsecutiveFailures) {
                    if (task->cancelRequested.load() || task->pauseRequested.load() || m_shuttingDown.load() || rangeRejected.load()) {
                        break;
                    }
                    int64_t checkEnd = seg->end.load();
                    if (checkEnd >= seg->start && seg->start + seg->downloaded.load() > checkEnd) {
                        seg->done.store(true);
                        ok = true;
                        break;
                    }
                    if (totalAttempts > 0) {
                        int delayMs = (std::min)(4000, 700 * (std::max)(1, consecutiveFailures));
                        for (int slept = 0; slept < delayMs; slept += 100) {
                            if (task->cancelRequested.load() || task->pauseRequested.load() || m_shuttingDown.load() || rangeRejected.load()) {
                                break;
                            }
                            std::this_thread::sleep_for(std::chrono::milliseconds(100));
                        }
                        if (task->cancelRequested.load() || task->pauseRequested.load() || m_shuttingDown.load() || rangeRejected.load()) {
                            break;
                        }
                    }
                    ++totalAttempts;
                    int64_t beforeAttempt = seg->downloaded.load();
                    bool attemptOk = false;

                    std::wstring agent = snapUserAgent.empty() ? L"NanamiBrowser/Rotator" : snapUserAgent;
                    HINTERNET hSession = WinHttpOpen(agent.c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
                    if (hSession) {
                        WinHttpSetTimeouts(hSession, 15000, 15000, 20000, 45000);
                        DWORD redir = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
                        WinHttpSetOption(hSession, WINHTTP_OPTION_REDIRECT_POLICY, &redir, sizeof(redir));

                        HINTERNET hConnect = WinHttpConnect(hSession, cu.host.c_str(), cu.port, 0);
                        if (hConnect) {
                            DWORD flags = cu.https ? WINHTTP_FLAG_SECURE : 0;
                            HINTERNET hReq = WinHttpOpenRequest(hConnect, L"GET", cu.path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
                            if (hReq) {
                                std::wstring hdrs;
                                int64_t curEnd = seg->end.load();
                                int64_t resumePos = seg->start + seg->downloaded.load();
                                bool sentRange = multiSegment || (task->supportsRanges.load() && seg->downloaded.load() > 0);
                                if (sentRange) {
                                    hdrs += L"Range: bytes=" + std::to_wstring(resumePos) + L"-";
                                    if (curEnd >= seg->start) hdrs += std::to_wstring(curEnd);
                                    hdrs += L"\r\n";
                                }
                                if (!snapCookieHeader.empty()) {
                                    CrackedUrl origParts = CrackUrlW(snapUrl);
                                    if (cu.https == origParts.https && cu.port == origParts.port && _wcsicmp(cu.host.c_str(), origParts.host.c_str()) == 0) {
                                        hdrs += L"Cookie: " + snapCookieHeader + L"\r\n";
                                    }
                                }

                                if (WinHttpSendRequest(
                                        hReq,
                                        hdrs.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : hdrs.c_str(),
                                        static_cast<DWORD>(hdrs.size()),
                                        WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
                                    WinHttpReceiveResponse(hReq, nullptr)) {
                                    DWORD status = 0;
                                    DWORD stSz = sizeof(status);
                                    WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &stSz, WINHTTP_NO_HEADER_INDEX);

                                    bool statusOk = multiSegment ? (status == 206) : (status >= 200 && status < 300);
                                    if (multiSegment && !statusOk) {
                                        bool isTransientHttp = (status == 429 || status == 500 || status == 502 || status == 503 || status == 504);
                                        if (!isTransientHttp) {
                                            rangeRejected = true;
                                        }
                                    }
                                    if (statusOk) {
                                        bool restartedFromZero = false;
                                        if (!multiSegment && sentRange && status == 200) {
                                            // Server ignored Range header and resent from byte 0; restart cleanly from 0 to avoid corruption
                                            restartedFromZero = true;
                                            resumePos = 0;
                                            seg->downloaded.store(0);
                                            task->downloadedBytes.store(0);
                                        }
                                        if (!multiSegment && (task->totalBytes.load() <= 0 || restartedFromZero || useSingleFresh)) {
                                            std::wstring cl = QueryHeaderString(hReq, WINHTTP_QUERY_CONTENT_LENGTH);
                                            if (!cl.empty()) {
                                                int64_t total = _wcstoi64(cl.c_str(), nullptr, 10);
                                                if (total > 0) task->totalBytes = total;
                                            }
                                            if (useSingleFresh && status == 200) {
                                                std::wstring ar = QueryHeaderString(hReq, WINHTTP_QUERY_ACCEPT_RANGES);
                                                for (auto& c : ar) c = static_cast<wchar_t>(towlower(c));
                                                if (ar.find(L"bytes") != std::wstring::npos) {
                                                    task->supportsRanges = true;
                                                }
                                            }
                                        }

                                        HANDLE hFile = CreateFileW(
                                            partPath.c_str(),
                                            GENERIC_WRITE,
                                            FILE_SHARE_READ | FILE_SHARE_WRITE,
                                            nullptr,
                                            OPEN_EXISTING,
                                            FILE_ATTRIBUTE_NORMAL,
                                            nullptr
                                        );
                                        if (hFile != INVALID_HANDLE_VALUE) {
                                            LARGE_INTEGER seekPos{};
                                            seekPos.QuadPart = restartedFromZero ? 0 : resumePos;
                                            SetFilePointerEx(hFile, seekPos, nullptr, FILE_BEGIN);
                                            if (restartedFromZero) {
                                                SetEndOfFile(hFile);
                                            }
                                            std::vector<char> buf(kIoBufferBytes);
                                            attemptOk = true;
                                            while (!task->cancelRequested.load() && !task->pauseRequested.load() && !m_shuttingDown.load() && !rangeRejected.load()) {
                                                DWORD bytesRead = 0;
                                                if (!WinHttpReadData(hReq, buf.data(), static_cast<DWORD>(buf.size()), &bytesRead)) {
                                                    attemptOk = false;
                                                    break;
                                                }
                                                if (bytesRead == 0) break;

                                                int64_t targetEnd = seg->end.load();
                                                DWORD toWrite = bytesRead;
                                                bool hitSplitEnd = false;
                                                if (targetEnd >= seg->start) {
                                                    int64_t writtenSoFar = seg->start + seg->downloaded.load();
                                                    if (writtenSoFar > targetEnd) {
                                                        hitSplitEnd = true;
                                                        break;
                                                    }
                                                    int64_t rem = targetEnd - writtenSoFar + 1;
                                                    if (static_cast<int64_t>(bytesRead) > rem) {
                                                        toWrite = static_cast<DWORD>(rem);
                                                        hitSplitEnd = true;
                                                    }
                                                }

                                                DWORD written = 0;
                                                if (toWrite > 0 && (!WriteFile(hFile, buf.data(), toWrite, &written, nullptr) || written != toWrite)) {
                                                    attemptOk = false;
                                                    break;
                                                }
                                                seg->downloaded.fetch_add(toWrite);
                                                task->downloadedBytes.fetch_add(toWrite);
                                                if (hitSplitEnd) break;
                                            }

                                            int64_t liveEnd = seg->end.load();
                                            if (liveEnd >= seg->start && seg->start + seg->downloaded.load() > liveEnd) {
                                                seg->done.store(true);
                                                attemptOk = true;
                                            } else if (attemptOk && !task->cancelRequested.load() && !task->pauseRequested.load() && !m_shuttingDown.load() && !rangeRejected.load()) {
                                                if (liveEnd >= seg->start) {
                                                    attemptOk = false; // short read before reaching segment end
                                                } else if (!multiSegment && task->totalBytes.load() > 0 && task->downloadedBytes.load() < task->totalBytes.load()) {
                                                    attemptOk = false;
                                                } else {
                                                    seg->done.store(true);
                                                }
                                            }
                                            CloseHandle(hFile);
                                        }
                                    }
                                }
                                WinHttpCloseHandle(hReq);
                            }
                            WinHttpCloseHandle(hConnect);
                        }
                        WinHttpCloseHandle(hSession);
                    }

                    if (attemptOk) {
                        ok = true;
                        break;
                    }
                    if (rangeRejected.load() || task->cancelRequested.load() || task->pauseRequested.load() || m_shuttingDown.load()) {
                        break;
                    }
                    if (!multiSegment && !task->supportsRanges.load() && seg->downloaded.load() > 0) {
                        break;
                    }
                    int64_t gained = seg->downloaded.load() - beforeAttempt;
                    if (gained > 0) {
                        consecutiveFailures = 1;
                    } else {
                        ++consecutiveFailures;
                    }
                }

                if (!ok && !task->cancelRequested.load() && !task->pauseRequested.load() && !m_shuttingDown.load()) {
                    anyFailed = true;
                    break;
                }
            }
        });
    }

    for (auto& w : workers) {
        if (w.joinable()) w.join();
    }
    speedStop = true;
    if (speedThread.joinable()) speedThread.join();
    task->speedBytesPerSec = 0.0;
    task->activeConnections = 0;

    bool allSegsDone = true;
    {
        std::lock_guard<std::mutex> mlk(task->metaMutex);
        if (task->segments.empty()) allSegsDone = false;
        for (const auto& s : task->segments) {
            int64_t endVal = s->end.load();
            bool segFinished = s->done.load() || (endVal >= s->start && s->start + s->downloaded.load() > endVal);
            if (!segFinished) {
                allSegsDone = false;
                break;
            }
        }
    }
    if (allSegsDone) {
        anyFailed = false;
    } else if (!task->cancelRequested.load() && !task->pauseRequested.load() && !m_shuttingDown.load()) {
        anyFailed = true;
    }

    // Automatic single-stream fallback only when parallel Range is rejected or fails early
    // (never discard gigabytes of valid multi-segment progress on a late transient drop)
    constexpr int64_t kMaxFallbackDiscardBytes = 16LL * 1024 * 1024;
    bool shouldFallback = multiSegment && !forceSingleStream &&
        !task->cancelRequested.load() && !task->pauseRequested.load() && !m_shuttingDown.load() &&
        ((rangeRejected.load() && task->downloadedBytes.load() < kMaxFallbackDiscardBytes) ||
         (anyFailed.load() && task->downloadedBytes.load() == 0));
    if (shouldFallback) {
        RunTask(task, false, true);
        return;
    }

    {
        std::lock_guard<std::mutex> mlk(task->metaMutex);
        task->statusDetail.clear();
    }

    std::wstring completedHttpName;
    if (task->cancelRequested.load() && !m_shuttingDown.load()) {
        task->status = static_cast<int>(DownloadStatus::Canceled);
        DeleteFileW(partPath.c_str());
        DeleteFileW(statePath.c_str());
    } else if (task->pauseRequested.load() || m_shuttingDown.load()) {
        SaveSegmentState(task);
        task->status = static_cast<int>(DownloadStatus::Paused);
    } else if (anyFailed.load()) {
        SaveSegmentState(task);
        {
            std::lock_guard<std::mutex> mlk(task->metaMutex);
            if (task->errorMessage.empty()) task->errorMessage = L"Network interrupted";
        }
        task->status = static_cast<int>(DownloadStatus::Failed);
    } else {
        if (MoveFileExW(partPath.c_str(), savePath.c_str(), MOVEFILE_REPLACE_EXISTING)) {
            DeleteFileW(statePath.c_str());
            int64_t dl = task->downloadedBytes.load();
            if (task->totalBytes.load() <= 0 && dl > 0) task->totalBytes = dl;
            task->status = static_cast<int>(DownloadStatus::Completed);
            std::lock_guard<std::mutex> lk(m_mutex);
            completedHttpName = task->filename;
        } else {
            SaveSegmentState(task);
            {
                std::lock_guard<std::mutex> mlk(task->metaMutex);
                task->errorMessage = L"Could not finalize file";
            }
            task->status = static_cast<int>(DownloadStatus::Failed);
        }
    }

    {
        std::lock_guard<std::mutex> lk(m_mutex);
        SaveHistoryLocked();
    }
    NotifyChanged(true);
    if (!completedHttpName.empty()) NotifyCompleted(completedHttpName);
}

void DownloadManager::PauseDownload(int id) {
    if (m_isClientProxy) {
        std::vector<std::string> resp;
        nanami_dl_ipc::CallDownloadDaemonRpc({ "PAUSE", std::to_string(id) }, resp, true);
        RequestRemoteRefresh();
        return;
    }
    if (id >= kTorrentIdBase) {
        if (m_core) {
            m_core->TorrentPause(id - kTorrentIdBase);
            NotifyChanged(true);
        }
        return;
    }
    std::shared_ptr<DownloadTask> toKill;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        for (auto& t : m_tasks) {
            if (t->id == id) {
                if (!t->ytFormat.empty()) {
                    t->cancelRequested = true;
                    toKill = t;
                } else {
                    t->pauseRequested = true;
                }
                break;
            }
        }
    }
    if (toKill) {
        TerminateTaskChildTree(toKill);
    }
    NotifyChanged(true);
}

void DownloadManager::ResumeDownload(int id) {
    if (m_isClientProxy) {
        std::vector<std::string> resp;
        nanami_dl_ipc::CallDownloadDaemonRpc({ "RESUME", std::to_string(id) }, resp, true);
        RequestRemoteRefresh();
        return;
    }
    if (id >= kTorrentIdBase) {
        if (m_core) {
            SyncTorrentSeedingPolicy();
            m_core->TorrentResume(id - kTorrentIdBase);
            EnsureTorrentPollThread();
            NotifyChanged(true);
        }
        return;
    }
    std::shared_ptr<DownloadTask> target;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        for (auto& t : m_tasks) {
            if (t->id == id) {
                auto st = static_cast<DownloadStatus>(t->status.load());
                if (st == DownloadStatus::Paused || st == DownloadStatus::Failed) {
                    t->status = static_cast<int>(DownloadStatus::Connecting);
                    target = t;
                }
                break;
            }
        }
    }
    if (target) {
        if (target->ytFormat.empty()) {
            bool hasSegs = false;
            {
                std::lock_guard<std::mutex> mlk(target->metaMutex);
                hasSegs = !target->segments.empty();
                if (target->partPath.empty()) target->partPath = PartFilePathFor(target->savePath);
            }
            if (!hasSegs) LoadSegmentState(target);
        }
        std::wstring partPath;
        bool hasSegs = false;
        {
            std::lock_guard<std::mutex> mlk(target->metaMutex);
            partPath = target->partPath;
            hasSegs = !target->segments.empty();
        }
        bool canResume = target->ytFormat.empty() &&
            target->supportsRanges.load() &&
            hasSegs &&
            !partPath.empty() &&
            (GetFileAttributesW(partPath.c_str()) != INVALID_FILE_ATTRIBUTES);
        if (!canResume) {
            target->downloadedBytes = 0;
            std::lock_guard<std::mutex> mlk(target->metaMutex);
            target->segments.clear();
        }
        LaunchTaskThread(target, canResume);
    }
}

void DownloadManager::CancelDownload(int id) {
    if (m_isClientProxy) {
        std::vector<std::string> resp;
        nanami_dl_ipc::CallDownloadDaemonRpc({ "CANCEL", std::to_string(id) }, resp, true);
        RequestRemoteRefresh();
        return;
    }
    if (id >= kTorrentIdBase) {
        if (m_core) {
            m_core->TorrentCancel(id - kTorrentIdBase);
            NotifyChanged(true);
        }
        return;
    }
    std::shared_ptr<DownloadTask> toKill;
    std::function<void()> extCancel;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        for (auto& t : m_tasks) {
            if (t->id == id) {
                t->cancelRequested = true;
                toKill = t;
                {
                    std::lock_guard<std::mutex> mlk(t->metaMutex);
                    extCancel = std::move(t->externalCancelFn);
                    t->externalCancelFn = nullptr;
                }
                if (static_cast<DownloadStatus>(t->status.load()) == DownloadStatus::Paused || t->isExternalNative) {
                    t->status = static_cast<int>(DownloadStatus::Canceled);
                    t->speedBytesPerSec = 0.0;
                    t->activeConnections = 0;
                    std::wstring pp = t->partPath.empty() ? PartFilePathFor(t->savePath) : t->partPath;
                    if (!pp.empty()) DeleteFileW(pp.c_str());
                    std::wstring sp = StateFilePathFor(t->savePath);
                    if (!sp.empty()) DeleteFileW(sp.c_str());
                    SaveHistoryLocked();
                }
                break;
            }
        }
    }
    if (extCancel) extCancel();
    if (toKill) TerminateTaskChildTree(toKill);
    NotifyChanged(true);
}

void DownloadManager::RetryDownload(int id) {
    if (m_isClientProxy) {
        std::vector<std::string> resp;
        nanami_dl_ipc::CallDownloadDaemonRpc({ "RETRY", std::to_string(id) }, resp, true);
        RequestRemoteRefresh();
        return;
    }
    if (id >= kTorrentIdBase) {
        if (m_core) {
            SyncTorrentSeedingPolicy();
            m_core->TorrentResume(id - kTorrentIdBase);
            EnsureTorrentPollThread();
            NotifyChanged(true);
        }
        return;
    }
    std::shared_ptr<DownloadTask> target;
    bool allowResume = false;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        for (auto& t : m_tasks) {
            if (t->id == id) {
                auto st = static_cast<DownloadStatus>(t->status.load());
                if (st == DownloadStatus::Connecting || st == DownloadStatus::Downloading) {
                    break;
                }
                t->status = static_cast<int>(DownloadStatus::Connecting);
                target = t;
                allowResume = (st == DownloadStatus::Failed) && target->ytFormat.empty();
                std::lock_guard<std::mutex> mlk(target->metaMutex);
                target->errorMessage.clear();
                if (target->partPath.empty()) target->partPath = PartFilePathFor(target->savePath);
                break;
            }
        }
    }
    if (target) {
        bool canResume = false;
        if (allowResume) {
            bool hasSegs = false;
            {
                std::lock_guard<std::mutex> mlk(target->metaMutex);
                hasSegs = !target->segments.empty();
            }
            if (!hasSegs) LoadSegmentState(target);
            std::wstring pp;
            {
                std::lock_guard<std::mutex> mlk(target->metaMutex);
                pp = target->partPath;
                hasSegs = !target->segments.empty();
            }
            canResume = target->supportsRanges.load() &&
                hasSegs &&
                target->downloadedBytes.load() > 0 &&
                !pp.empty() &&
                (GetFileAttributesW(pp.c_str()) != INVALID_FILE_ATTRIBUTES);
        }
        if (!canResume) {
            target->downloadedBytes = 0;
            std::lock_guard<std::mutex> mlk(target->metaMutex);
            target->segments.clear();
        }
        LaunchTaskThread(target, canResume);
    }
}

void DownloadManager::RemoveDownload(int id) {
    if (m_isClientProxy) {
        std::vector<std::string> resp;
        nanami_dl_ipc::CallDownloadDaemonRpc({ "REMOVE", std::to_string(id) }, resp, true);
        PullRemoteState(false);
        return;
    }
    if (id >= kTorrentIdBase) {
        if (m_core) {
            m_core->TorrentDelete(id - kTorrentIdBase, false);
            NotifyChanged(true);
        }
        return;
    }
    std::shared_ptr<DownloadTask> toKill;
    std::wstring partToDelete;
    std::wstring stateToDelete;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        for (auto it = m_tasks.begin(); it != m_tasks.end(); ++it) {
            if ((*it)->id == id) {
                auto st = static_cast<DownloadStatus>((*it)->status.load());
                (*it)->cancelRequested = true;
                toKill = *it;
                if (st != DownloadStatus::Completed) {
                    partToDelete = (*it)->partPath.empty() ? PartFilePathFor((*it)->savePath) : (*it)->partPath;
                    stateToDelete = StateFilePathFor((*it)->savePath);
                }
                m_tasks.erase(it);
                break;
            }
        }
        SaveHistoryLocked();
    }
    if (toKill) TerminateTaskChildTree(toKill);
    if (!partToDelete.empty()) DeleteFileW(partToDelete.c_str());
    if (!stateToDelete.empty()) DeleteFileW(stateToDelete.c_str());
    NotifyChanged(true);
}

void DownloadManager::DeleteFileAndRemove(int id, bool permanent) {
    if (m_isClientProxy) {
        std::vector<std::string> resp;
        nanami_dl_ipc::CallDownloadDaemonRpc({ "DELETE_FILE", std::to_string(id), permanent ? "1" : "0" }, resp, true);
        PullRemoteState(false);
        return;
    }
    if (id >= kTorrentIdBase) {
        if (m_core) {
            m_core->TorrentDelete(id - kTorrentIdBase, true);
            NotifyChanged(true);
        }
        return;
    }
    std::wstring pathToDelete;
    std::wstring partToDelete;
    std::wstring stateToDelete;
    std::shared_ptr<DownloadTask> toKill;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        for (auto it = m_tasks.begin(); it != m_tasks.end(); ++it) {
            if ((*it)->id == id) {
                (*it)->cancelRequested = true;
                toKill = *it;
                pathToDelete = (*it)->savePath;
                partToDelete = (*it)->partPath.empty() ? PartFilePathFor((*it)->savePath) : (*it)->partPath;
                stateToDelete = StateFilePathFor((*it)->savePath);
                m_tasks.erase(it);
                break;
            }
        }
        SaveHistoryLocked();
    }
    if (toKill) TerminateTaskChildTree(toKill);
    if (!partToDelete.empty()) DeleteFileW(partToDelete.c_str());
    if (!stateToDelete.empty()) DeleteFileW(stateToDelete.c_str());
    if (!pathToDelete.empty() && GetFileAttributesW(pathToDelete.c_str()) != INVALID_FILE_ATTRIBUTES) {
        if (permanent) {
            DeleteFileW(pathToDelete.c_str());
        } else {
            std::wstring dblNull = pathToDelete;
            dblNull.push_back(L'\0');
            dblNull.push_back(L'\0');
            SHFILEOPSTRUCTW op{};
            op.wFunc = FO_DELETE;
            op.pFrom = dblNull.c_str();
            op.fFlags = FOF_ALLOWUNDO | FOF_SILENT | FOF_NOCONFIRMATION | FOF_NOERRORUI;
            if (SHFileOperationW(&op) != 0) {
                DeleteFileW(pathToDelete.c_str());
            }
        }
    }
    NotifyChanged(true);
}

void DownloadManager::ClearFinished() {
    if (m_isClientProxy) {
        std::vector<std::string> resp;
        nanami_dl_ipc::CallDownloadDaemonRpc({ "CLEAR_FINISHED" }, resp, true);
        PullRemoteState(false);
        return;
    }
    if (m_core) {
        auto torrents = m_core->TorrentList();
        for (const auto& t : torrents) {
            bool finishedNonSeeding = (t.status == 3 && !t.seeding) || t.status == 4 || t.status == 5;
            if (finishedNonSeeding) {
                m_core->TorrentDelete(t.id, false);
            }
        }
    }
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_tasks.erase(
            std::remove_if(m_tasks.begin(), m_tasks.end(), [](const std::shared_ptr<DownloadTask>& t) {
                auto st = static_cast<DownloadStatus>(t->status.load());
                return st == DownloadStatus::Completed || st == DownloadStatus::Failed || st == DownloadStatus::Canceled;
            }),
            m_tasks.end()
        );
        SaveHistoryLocked();
    }
    NotifyChanged(true);
}

std::vector<DownloadItemSnapshot> DownloadManager::GetSnapshots() const {
    if (m_isClientProxy) {
        std::lock_guard<std::mutex> lk(m_cacheMutex);
        return m_cachedSnapshots;
    }
    std::vector<DownloadItemSnapshot> out;
    if (m_core) {
        auto torrents = m_core->TorrentList();
        out.reserve(torrents.size() + 8);
        for (const auto& t : torrents) {
            DownloadItemSnapshot s;
            s.id = kTorrentIdBase + t.id;
            s.filename = t.name.empty() ? L"Torrent Download" : t.name;
            s.savePath = t.savePath;
            s.status = static_cast<DownloadStatus>(t.status);
            s.totalBytes = t.totalBytes;
            s.downloadedBytes = t.downloadedBytes;
            s.speedBytesPerSec = t.downloadSpeedBps;
            s.uploadSpeedBytesPerSec = t.uploadSpeedBps;
            s.peerCount = t.peers;
            s.isTorrent = true;
            s.isSeeding = t.seeding;
            s.segmentCount = 1;
            s.activeConnections = (t.status == 1) ? 1 : 0;
            s.errorMessage = t.error;
            if (s.status == DownloadStatus::Connecting) {
                s.statusDetail = (t.totalBytes > 0) ? L"Checking torrent files..." : L"Fetching torrent metadata...";
            } else if (s.status == DownloadStatus::Downloading) {
                if (t.downloadedBytes == 0 && t.peers == 0) {
                    s.statusDetail = L"Finding peers...";
                } else {
                    s.statusDetail = std::to_wstring(t.peers) + (t.peers == 1 ? L" peer  \u2022  Torrent" : L" peers  \u2022  Torrent");
                }
            } else if (s.status == DownloadStatus::Completed && !s.savePath.empty()) {
                s.fileMissing = (GetFileAttributesW(s.savePath.c_str()) == INVALID_FILE_ATTRIBUTES);
            }
            out.push_back(std::move(s));
        }
    }
    std::lock_guard<std::mutex> lk(m_mutex);
    out.reserve(out.size() + m_tasks.size());
    for (const auto& t : m_tasks) {
        DownloadItemSnapshot s;
        s.id = t->id;
        s.url = t->url;
        s.sourcePageUrl = t->sourcePageUrl;
        s.filename = t->filename;
        s.savePath = t->savePath;
        s.status = static_cast<DownloadStatus>(t->status.load());
        s.totalBytes = t->totalBytes.load();
        s.downloadedBytes = t->downloadedBytes.load();
        s.speedBytesPerSec = t->speedBytesPerSec.load();
        s.activeConnections = t->activeConnections.load();
        s.isYouTube = !t->ytFormat.empty();
        if (s.status == DownloadStatus::Completed && !s.savePath.empty()) {
            s.fileMissing = (GetFileAttributesW(s.savePath.c_str()) == INVALID_FILE_ATTRIBUTES);
        }
        {
            std::lock_guard<std::mutex> mlk(t->metaMutex);
            s.statusDetail = t->statusDetail;
            s.errorMessage = t->errorMessage;
            s.segmentCount = (std::max)(1, static_cast<int>(t->segments.size()));
            for (const auto& seg : t->segments) {
                s.segments.push_back({ seg->start, seg->end.load(), seg->downloaded.load() });
            }
        }
        out.push_back(std::move(s));
    }
    return out;
}

bool DownloadManager::HasActiveDownloads() const {
    if (m_isClientProxy) {
        return m_cachedHasActive.load();
    }
    if (m_core) {
        auto torrents = m_core->TorrentList();
        for (const auto& t : torrents) {
            if (t.status == 0 || t.status == 1 || t.seeding) return true;
        }
    }
    std::lock_guard<std::mutex> lk(m_mutex);
    for (const auto& t : m_tasks) {
        auto st = static_cast<DownloadStatus>(t->status.load());
        if (st == DownloadStatus::Connecting || st == DownloadStatus::Downloading) return true;
    }
    return false;
}

void DownloadManager::StartPipeServer() {
    if (m_isClientProxy || m_pipeRunning.exchange(true)) return;
    m_pipeStopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    m_pipeServerThread = std::thread([this]() { PipeServerLoop(); });
}

void DownloadManager::StopPipeServer() {
    if (!m_pipeRunning.exchange(false)) return;
    if (m_pipeStopEvent) SetEvent(m_pipeStopEvent);
    if (m_pipeServerThread.joinable()) m_pipeServerThread.join();
    for (int i = 0; i < 60 && m_activePipeWorkers.load() > 0; ++i) {
        Sleep(20);
    }
    if (m_pipeStopEvent) {
        CloseHandle(m_pipeStopEvent);
        m_pipeStopEvent = nullptr;
    }
}

void DownloadManager::PipeServerLoop() {
    std::wstring pipeName = nanami_dl_ipc::GetDownloadsPipeName();
    HANDLE connectEv = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!connectEv) return;

    while (m_pipeRunning.load() && !m_shuttingDown.load()) {
        HANDLE hPipe = CreateNamedPipeW(
            pipeName.c_str(),
            PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED,
            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
            PIPE_UNLIMITED_INSTANCES,
            65536,
            65536,
            1000,
            nullptr
        );
        if (hPipe == INVALID_HANDLE_VALUE) {
            Sleep(100);
            continue;
        }

        ResetEvent(connectEv);
        OVERLAPPED ov{};
        ov.hEvent = connectEv;
        bool connected = false;
        if (ConnectNamedPipe(hPipe, &ov)) {
            connected = true;
        } else {
            DWORD err = GetLastError();
            if (err == ERROR_PIPE_CONNECTED) {
                connected = true;
            } else if (err == ERROR_IO_PENDING) {
                HANDLE waits[2] = { connectEv, m_pipeStopEvent };
                DWORD w = WaitForMultipleObjects(2, waits, FALSE, INFINITE);
                if (w == WAIT_OBJECT_0) {
                    DWORD dummy = 0;
                    connected = (GetOverlappedResult(hPipe, &ov, &dummy, FALSE) != FALSE);
                } else {
                    CancelIoEx(hPipe, &ov);
                    CloseHandle(hPipe);
                    break;
                }
            }
        }

        if (!connected) {
            CloseHandle(hPipe);
            continue;
        }

        ++m_activePipeWorkers;
        std::thread([this, hPipe]() {
            struct WorkerGuard {
                std::atomic<int>& cnt;
                ~WorkerGuard() { --cnt; }
            } g{ m_activePipeWorkers };
            HandlePipeClient(hPipe);
        }).detach();
    }

    CloseHandle(connectEv);
}

void DownloadManager::HandlePipeClient(HANDLE hPipe) {
    std::vector<std::string> req;
    if (nanami_dl_ipc::ReadPacketOverlapped(hPipe, req, 5000) && !req.empty()) {
        std::vector<std::string> resp = DispatchRpc(req);
        nanami_dl_ipc::WritePacketOverlapped(hPipe, resp, 5000);
        FlushFileBuffers(hPipe);
    }
    DisconnectNamedPipe(hPipe);
    CloseHandle(hPipe);
}

std::vector<std::string> DownloadManager::DispatchRpc(const std::vector<std::string>& req) {
    if (req.empty()) return { "ERR" };
    const std::string& op = req[0];

    if (op == "PING") {
        return { "OK" };
    }
    if (op == "GET_STATE") {
        auto snaps = GetSnapshots();
        bool hasAct = HasActiveDownloads();
        std::vector<std::string> out;
        out.reserve(8 + snaps.size() * 20);
        out.push_back("OK");
        out.push_back(std::to_string(m_stateVersion.load()));
        out.push_back(m_seedTorrentsOnWifi.load() ? "1" : "0");
        out.push_back(m_singleNodeMode.load() ? "1" : "0");
        out.push_back(m_cachedUnmetered.load() ? "1" : "0");
        out.push_back(hasAct ? "1" : "0");
        out.push_back(WideToUtf8(GetDownloadsFolder()));
        out.push_back(std::to_string(snaps.size()));
        for (const auto& s : snaps) {
            out.push_back(std::to_string(s.id));
            out.push_back(WideToUtf8(s.url));
            out.push_back(WideToUtf8(s.sourcePageUrl));
            out.push_back(WideToUtf8(s.filename));
            out.push_back(WideToUtf8(s.savePath));
            out.push_back(std::to_string(static_cast<int>(s.status)));
            out.push_back(std::to_string(s.totalBytes));
            out.push_back(std::to_string(s.downloadedBytes));
            out.push_back(std::to_string(s.speedBytesPerSec));
            out.push_back(std::to_string(s.segmentCount));
            out.push_back(std::to_string(s.activeConnections));
            out.push_back(WideToUtf8(s.statusDetail));
            out.push_back(WideToUtf8(s.errorMessage));
            out.push_back(s.fileMissing ? "1" : "0");
            out.push_back(s.isYouTube ? "1" : "0");
            out.push_back(s.isTorrent ? "1" : "0");
            out.push_back(s.isSeeding ? "1" : "0");
            out.push_back(std::to_string(s.uploadSpeedBytesPerSec));
            out.push_back(std::to_string(s.peerCount));
            std::string segStr;
            for (size_t i = 0; i < s.segments.size(); ++i) {
                if (i > 0) segStr.push_back(';');
                segStr += std::to_string(s.segments[i].start) + "," +
                          std::to_string(s.segments[i].end) + "," +
                          std::to_string(s.segments[i].downloaded);
            }
            out.push_back(std::move(segStr));
        }
        return out;
    }
    if (op == "START_HTTP" && req.size() >= 6) {
        std::wstring customPath = (req.size() >= 7) ? Utf8ToWide(req[6]) : L"";
        int id = StartDownload(
            Utf8ToWide(req[1]),
            Utf8ToWide(req[2]),
            Utf8ToWide(req[3]),
            Utf8ToWide(req[4]),
            Utf8ToWide(req[5]),
            customPath
        );
        return { "OK", std::to_string(id) };
    }
    if (op == "START_YT" && req.size() >= 4) {
        int id = StartYouTubeDownload(Utf8ToWide(req[1]), Utf8ToWide(req[2]), Utf8ToWide(req[3]));
        return { "OK", std::to_string(id) };
    }
    if (op == "START_TORRENT" && req.size() >= 2) {
        int id = StartTorrentDownload(Utf8ToWide(req[1]));
        return { "OK", std::to_string(id) };
    }
    if (op == "REG_EXT" && req.size() >= 6) {
        std::wstring savePath;
        int64_t total = _strtoi64(req[3].c_str(), nullptr, 10);
        DWORD pid = static_cast<DWORD>(std::strtoul(req[5].c_str(), nullptr, 10));
        std::wstring customPath = (req.size() >= 7) ? Utf8ToWide(req[6]) : L"";
        int id = RegisterExternalDownload(Utf8ToWide(req[1]), Utf8ToWide(req[2]), total, savePath, nullptr, Utf8ToWide(req[4]), customPath);
        if (id > 0) {
            std::lock_guard<std::mutex> lk(m_mutex);
            for (auto& t : m_tasks) {
                if (t->id == id) { t->ownerPid = pid; break; }
            }
        }
        return { "OK", std::to_string(id), WideToUtf8(savePath) };
    }
    if (op == "REATTACH_EXT" && req.size() >= 7) {
        std::wstring savePath;
        int id = std::atoi(req[1].c_str());
        int64_t total = _strtoi64(req[4].c_str(), nullptr, 10);
        DWORD pid = static_cast<DWORD>(std::strtoul(req[6].c_str(), nullptr, 10));
        bool ok = ReattachExternalDownload(id, Utf8ToWide(req[2]), Utf8ToWide(req[3]), total, savePath, nullptr, Utf8ToWide(req[5]));
        if (ok) {
            std::lock_guard<std::mutex> lk(m_mutex);
            for (auto& t : m_tasks) {
                if (t->id == id) { t->ownerPid = pid; break; }
            }
            return { "OK", WideToUtf8(savePath) };
        }
        return { "ERR" };
    }
    if (op == "UPD_EXT" && req.size() >= 5) {
        int id = std::atoi(req[1].c_str());
        int64_t dl = _strtoi64(req[2].c_str(), nullptr, 10);
        int64_t tot = _strtoi64(req[3].c_str(), nullptr, 10);
        double spd = ParseDoubleSafe(req[4]);
        bool keep = UpdateExternalDownloadProgress(id, dl, tot, spd);
        return { "OK", keep ? "0" : "1" };
    }
    if (op == "DONE_EXT" && req.size() >= 5) {
        int id = std::atoi(req[1].c_str());
        bool ok = (req[2] == "1");
        bool canc = (req[3] == "1");
        CompleteExternalDownload(id, ok, canc, Utf8ToWide(req[4]));
        return { "OK" };
    }
    if (op == "OWNER_CLOSED" && req.size() >= 2) {
        DWORD pid = static_cast<DWORD>(std::strtoul(req[1].c_str(), nullptr, 10));
        NotifyOwnerClosing(pid);
        return { "OK" };
    }
    if (op == "RECAPTURE" && req.size() >= 6) {
        int id = std::atoi(req[1].c_str());
        bool ok = RecaptureDownloadLink(id, Utf8ToWide(req[2]), Utf8ToWide(req[3]), Utf8ToWide(req[4]), Utf8ToWide(req[5]));
        return { ok ? "OK" : "ERR" };
    }
    if (op == "PAUSE" && req.size() >= 2) {
        PauseDownload(std::atoi(req[1].c_str()));
        return { "OK" };
    }
    if (op == "RESUME" && req.size() >= 2) {
        ResumeDownload(std::atoi(req[1].c_str()));
        return { "OK" };
    }
    if (op == "CANCEL" && req.size() >= 2) {
        CancelDownload(std::atoi(req[1].c_str()));
        return { "OK" };
    }
    if (op == "RETRY" && req.size() >= 2) {
        RetryDownload(std::atoi(req[1].c_str()));
        return { "OK" };
    }
    if (op == "REMOVE" && req.size() >= 2) {
        RemoveDownload(std::atoi(req[1].c_str()));
        return { "OK" };
    }
    if (op == "DELETE_FILE" && req.size() >= 3) {
        DeleteFileAndRemove(std::atoi(req[1].c_str()), req[2] == "1");
        return { "OK" };
    }
    if (op == "CLEAR_FINISHED") {
        ClearFinished();
        return { "OK" };
    }
    if (op == "SET_SEED_WIFI" && req.size() >= 2) {
        SetSeedTorrentsOnWifi(req[1] == "1");
        return { "OK" };
    }
    if (op == "SET_SINGLE_NODE" && req.size() >= 2) {
        SetSingleNodeMode(req[1] == "1");
        return { "OK" };
    }
    if (op == "SET_DOWNLOAD_DIR" && req.size() >= 2) {
        SetCustomDownloadsFolder(Utf8ToWide(req[1]));
        return { "OK" };
    }
    return { "ERR" };
}

bool DownloadManager::PullRemoteState(bool allowSpawn) {
    if (!m_isClientProxy || m_shuttingDown.load()) return false;
    std::vector<std::string> resp;
    if (!nanami_dl_ipc::CallDownloadDaemonRpc({ "GET_STATE" }, resp, allowSpawn)) {
        return false;
    }
    if (resp.size() < 8 || resp[0] != "OK") return false;

    uint64_t ver = _strtoui64(resp[1].c_str(), nullptr, 10);
    bool seedWifi = (resp[2] == "1");
    bool singleNode = (resp[3] == "1");
    bool unmetered = (resp[4] == "1");
    bool hasActive = (resp[5] == "1");
    std::wstring dlFolder = Utf8ToWide(resp[6]);
    size_t count = static_cast<size_t>(std::strtoull(resp[7].c_str(), nullptr, 10));
    if (resp.size() < 8 + count * 20) return false;

    std::vector<DownloadItemSnapshot> items;
    items.reserve(count);
    for (size_t i = 0; i < count; ++i) {
        size_t base = 8 + i * 20;
        DownloadItemSnapshot s;
        s.id = std::atoi(resp[base + 0].c_str());
        s.url = Utf8ToWide(resp[base + 1]);
        s.sourcePageUrl = Utf8ToWide(resp[base + 2]);
        s.filename = Utf8ToWide(resp[base + 3]);
        s.savePath = Utf8ToWide(resp[base + 4]);
        s.status = static_cast<DownloadStatus>(std::atoi(resp[base + 5].c_str()));
        s.totalBytes = _strtoi64(resp[base + 6].c_str(), nullptr, 10);
        s.downloadedBytes = _strtoi64(resp[base + 7].c_str(), nullptr, 10);
        s.speedBytesPerSec = ParseDoubleSafe(resp[base + 8]);
        s.segmentCount = std::atoi(resp[base + 9].c_str());
        s.activeConnections = std::atoi(resp[base + 10].c_str());
        s.statusDetail = Utf8ToWide(resp[base + 11]);
        s.errorMessage = Utf8ToWide(resp[base + 12]);
        s.fileMissing = (resp[base + 13] == "1");
        s.isYouTube = (resp[base + 14] == "1");
        s.isTorrent = (resp[base + 15] == "1");
        s.isSeeding = (resp[base + 16] == "1");
        s.uploadSpeedBytesPerSec = ParseDoubleSafe(resp[base + 17]);
        s.peerCount = std::atoi(resp[base + 18].c_str());
        const std::string& segPacked = resp[base + 19];
        size_t p = 0;
        while (p < segPacked.size()) {
            size_t semi = segPacked.find(';', p);
            std::string tok = (semi == std::string::npos) ? segPacked.substr(p) : segPacked.substr(p, semi - p);
            size_t c1 = tok.find(',');
            size_t c2 = (c1 == std::string::npos) ? std::string::npos : tok.find(',', c1 + 1);
            if (c1 != std::string::npos && c2 != std::string::npos) {
                SegmentSnapshot seg;
                seg.start = _strtoi64(tok.substr(0, c1).c_str(), nullptr, 10);
                seg.end = _strtoi64(tok.substr(c1 + 1, c2 - c1 - 1).c_str(), nullptr, 10);
                seg.downloaded = _strtoi64(tok.substr(c2 + 1).c_str(), nullptr, 10);
                s.segments.push_back(seg);
            }
            if (semi == std::string::npos) break;
            p = semi + 1;
        }
        items.push_back(std::move(s));
    }

    m_seedTorrentsOnWifi.store(seedWifi);
    m_singleNodeMode.store(singleNode);
    m_cachedUnmetered.store(unmetered);
    m_cachedHasActive.store(hasActive);
    {
        std::lock_guard<std::mutex> lk(m_cacheMutex);
        m_cachedSnapshots = std::move(items);
        if (!dlFolder.empty()) m_cachedDownloadsFolder = std::move(dlFolder);
    }

    uint64_t prevVer = m_lastRemoteVersion.exchange(ver);
    if (prevVer != ver || hasActive) {
        if (m_onChanged && !m_shuttingDown.load()) {
            m_onChanged();
        }
    }
    return true;
}

void DownloadManager::ClientSyncLoop() {
    // Initial sync with daemon spawn allowed
    PullRemoteState(true);
    while (!m_shuttingDown.load()) {
        int waitMs = m_cachedHasActive.load() ? 280 : 3000;
        {
            std::unique_lock<std::mutex> lk(m_syncCvMutex);
            m_syncCv.wait_for(lk, std::chrono::milliseconds(waitMs), [this]() {
                return m_syncRequested || m_shuttingDown.load();
            });
            m_syncRequested = false;
        }
        if (m_shuttingDown.load()) break;
        PullRemoteState(false);
    }
}
