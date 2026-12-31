#pragma once

#include <windows.h>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class CoreBridge;

enum class DownloadStatus {
    Connecting = 0,
    Downloading = 1,
    Paused = 2,
    Completed = 3,
    Failed = 4,
    Canceled = 5
};

struct SegmentSnapshot {
    int64_t start = 0;
    int64_t end = 0;
    int64_t downloaded = 0;
};

struct DownloadItemSnapshot {
    int id = 0;
    std::wstring url;
    std::wstring sourcePageUrl;
    std::wstring filename;
    std::wstring savePath;
    DownloadStatus status = DownloadStatus::Connecting;
    int64_t totalBytes = 0;
    int64_t downloadedBytes = 0;
    double speedBytesPerSec = 0.0;
    int segmentCount = 1;
    int activeConnections = 0;
    std::vector<SegmentSnapshot> segments;
    std::wstring statusDetail;
    std::wstring errorMessage;
    bool fileMissing = false;
    bool isYouTube = false;
    bool isTorrent = false;
    bool isSeeding = false;
    double uploadSpeedBytesPerSec = 0.0;
    int peerCount = 0;
};

class DownloadManager {
public:
    static constexpr int kTorrentIdBase = 1000000;
    using NotifyCallback = std::function<void()>;
    using CompletedCallback = std::function<void(const std::wstring& filename)>;

    // daemonHost = true runs the real engine (in --download-daemon).
    // daemonHost = false runs as a lightweight IPC proxy shared across all browser windows.
    explicit DownloadManager(NotifyCallback onChanged, bool daemonHost = false);
    ~DownloadManager();

    bool IsDaemonHost() const { return !m_isClientProxy; }
    void StartPipeServer();
    void StopPipeServer();
    void SetCompletionCallback(CompletedCallback onCompleted);
    void RequestRemoteRefresh();
    void RefreshNow();
    void NotifyOwnerClosing(DWORD ownerPid);

    void SetCoreBridge(const CoreBridge* core);
    int StartTorrentDownload(const std::wstring& source);
    void SetSeedTorrentsOnWifi(bool enabled);
    bool IsSeedTorrentsOnWifiEnabled() const { return m_seedTorrentsOnWifi.load(); }
    bool IsWifiUnmeteredForSeeding() const;
    void SyncTorrentSeedingPolicy();

    void SetSingleNodeMode(bool enabled);
    bool IsSingleNodeModeEnabled() const { return m_singleNodeMode.load(); }

    int StartDownload(
        const std::wstring& url,
        const std::wstring& suggestedFilename,
        const std::wstring& userAgent,
        const std::wstring& cookieHeader,
        const std::wstring& sourcePageUrl = L"",
        const std::wstring& customSavePath = L""
    );

    bool RecaptureDownloadLink(
        int id,
        const std::wstring& newUrl,
        const std::wstring& userAgent,
        const std::wstring& cookieHeader,
        const std::wstring& newSourcePageUrl = L""
    );

    // YouTube / YouTube Music download via auto-managed yt-dlp (+ ffmpeg for mp3/mp4)
    // format: L"mp4" (YouTube videos only), L"m4a", or L"mp3" (both YouTube and YTM)
    int StartYouTubeDownload(
        const std::wstring& videoUrl,
        const std::wstring& suggestedTitle,
        const std::wstring& format
    );

    // Track a native WebView2 single-stream download (used for 1-shot / rotating token links)
    int RegisterExternalDownload(
        const std::wstring& url,
        const std::wstring& suggestedFilename,
        int64_t totalBytes,
        std::wstring& outSavePath,
        std::function<void()> onCancel,
        const std::wstring& sourcePageUrl = L"",
        const std::wstring& customSavePath = L""
    );
    bool ReattachExternalDownload(
        int id,
        const std::wstring& url,
        const std::wstring& suggestedFilename,
        int64_t totalBytes,
        std::wstring& outSavePath,
        std::function<void()> onCancel,
        const std::wstring& sourcePageUrl = L""
    );
    // Returns false if the download was canceled from another window so the owner WebView2 can abort it.
    bool UpdateExternalDownloadProgress(int id, int64_t downloadedBytes, int64_t totalBytes, double speedBytesPerSec);
    void CompleteExternalDownload(int id, bool success, bool canceled, const std::wstring& errorMessage = L"");

    void PauseDownload(int id);
    void ResumeDownload(int id);
    void CancelDownload(int id);
    void RetryDownload(int id);
    void RemoveDownload(int id);
    void DeleteFileAndRemove(int id, bool permanent = false);
    void ClearFinished();

    std::vector<DownloadItemSnapshot> GetSnapshots() const;
    bool HasActiveDownloads() const;
    std::wstring GetDefaultDownloadsFolder() const;
    std::wstring GetDownloadsFolder() const;
    void SetCustomDownloadsFolder(const std::wstring& folderPath);

private:
    struct SegmentRuntime {
        int64_t start = 0;
        std::atomic<int64_t> end{ 0 };
        std::atomic<int64_t> downloaded{ 0 };
        std::atomic<bool> active{ false };
        std::atomic<bool> done{ false };
    };

    struct DownloadTask {
        int id = 0;
        std::wstring url;
        std::wstring finalUrl;
        std::wstring sourcePageUrl;
        std::wstring filename;
        std::wstring savePath;
        std::wstring partPath;
        std::wstring userAgent;
        std::wstring cookieHeader;
        std::wstring ytFormat; // empty for regular HTTP, else "mp4" / "m4a" / "mp3"
        bool hasExplicitSavePath = false;

        std::atomic<int> status{ static_cast<int>(DownloadStatus::Connecting) };
        std::atomic<bool> running{ false };
        std::atomic<bool> pauseRequested{ false };
        std::atomic<bool> cancelRequested{ false };
        std::atomic<bool> supportsRanges{ false };
        std::atomic<int64_t> totalBytes{ 0 };
        std::atomic<int64_t> downloadedBytes{ 0 };
        std::atomic<double> speedBytesPerSec{ 0.0 };
        std::atomic<int> activeConnections{ 0 };
        std::atomic<DWORD> childPid{ 0 };
        std::atomic<DWORD> ownerPid{ 0 };
        HANDLE hJob = nullptr;

        ~DownloadTask() {
            if (hJob) {
                CloseHandle(hJob);
                hJob = nullptr;
            }
        }

        std::mutex metaMutex;
        std::wstring statusDetail;
        std::wstring errorMessage;
        std::vector<std::shared_ptr<SegmentRuntime>> segments;
        bool isExternalNative = false;
        std::function<void()> externalCancelFn;
    };

    void LoadHistory();
    void SaveHistoryLocked() const;
    void SaveSegmentState(const std::shared_ptr<DownloadTask>& task) const;
    bool LoadSegmentState(const std::shared_ptr<DownloadTask>& task) const;
    std::shared_ptr<SegmentRuntime> ClaimOrSplitSegment(const std::shared_ptr<DownloadTask>& task, bool allowSplit);
    void TerminateTaskChildTree(const std::shared_ptr<DownloadTask>& task);
    void LaunchTaskThread(std::shared_ptr<DownloadTask> task, bool isResume, bool isRecapture = false);
    void EnsureTorrentPollThread();
    void RunTask(std::shared_ptr<DownloadTask> task, bool isResume, bool forceSingleStream = false);
    void RunRecaptureTask(std::shared_ptr<DownloadTask> task);
    void RunYouTubeTask(std::shared_ptr<DownloadTask> task);
    void NotifyChanged(bool urgent = false);
    void BroadcastToBrowserWindows(bool urgent);
    void NotifyCompleted(const std::wstring& filename);

    // Daemon Named Pipe server
    void PipeServerLoop();
    void HandlePipeClient(HANDLE hPipe);
    std::vector<std::string> DispatchRpc(const std::vector<std::string>& req);

    // Client Proxy sync loop
    void ClientSyncLoop();
    bool PullRemoteState(bool allowSpawn);

    bool m_isClientProxy = false;
    NotifyCallback m_onChanged;
    CompletedCallback m_onCompleted;
    std::mutex m_completedCbMutex;
    const CoreBridge* m_core = nullptr;
    mutable std::mutex m_mutex;
    std::vector<std::shared_ptr<DownloadTask>> m_tasks;
    int m_nextId = 1;
    std::atomic<bool> m_seedTorrentsOnWifi{ false };
    std::atomic<bool> m_singleNodeMode{ false };
    std::atomic<bool> m_cachedUnmetered{ true };
    std::atomic<bool> m_torrentPollRunning{ false };
    std::atomic<bool> m_shuttingDown{ false };
    std::atomic<int> m_activeThreads{ 0 };
    std::atomic<uint64_t> m_stateVersion{ 1 };
    std::atomic<ULONGLONG> m_lastBroadcastTick{ 0 };

    // Daemon pipe server handles
    std::atomic<bool> m_pipeRunning{ false };
    HANDLE m_pipeStopEvent = nullptr;
    std::thread m_pipeServerThread;
    std::atomic<int> m_activePipeWorkers{ 0 };

    // Client proxy cache & sync thread
    mutable std::mutex m_cacheMutex;
    std::vector<DownloadItemSnapshot> m_cachedSnapshots;
    std::wstring m_cachedDownloadsFolder;
    std::atomic<bool> m_cachedHasActive{ false };
    std::atomic<uint64_t> m_lastRemoteVersion{ 0 };
    std::mutex m_syncCvMutex;
    std::condition_variable m_syncCv;
    bool m_syncRequested = false;
    std::thread m_clientSyncThread;
};
