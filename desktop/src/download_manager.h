#pragma once

#include <windows.h>
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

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
    std::wstring filename;
    std::wstring savePath;
    DownloadStatus status = DownloadStatus::Connecting;
    int64_t totalBytes = 0;
    int64_t downloadedBytes = 0;
    double speedBytesPerSec = 0.0;
    int segmentCount = 1;
    std::vector<SegmentSnapshot> segments;
    std::wstring errorMessage;
    bool fileMissing = false;
};

class DownloadManager {
public:
    using NotifyCallback = std::function<void()>;

    explicit DownloadManager(NotifyCallback onChanged);
    ~DownloadManager();

    int StartDownload(
        const std::wstring& url,
        const std::wstring& suggestedFilename,
        const std::wstring& userAgent,
        const std::wstring& cookieHeader
    );

    void PauseDownload(int id);
    void ResumeDownload(int id);
    void CancelDownload(int id);
    void RetryDownload(int id);
    void RemoveDownload(int id);
    void DeleteFileAndRemove(int id, bool permanent = false);
    void ClearFinished();

    std::vector<DownloadItemSnapshot> GetSnapshots() const;
    bool HasActiveDownloads() const;
    std::wstring GetDownloadsFolder() const;

private:
    struct SegmentRuntime {
        int64_t start = 0;
        int64_t end = 0;
        std::atomic<int64_t> downloaded{ 0 };
    };

    struct DownloadTask {
        int id = 0;
        std::wstring url;
        std::wstring finalUrl;
        std::wstring filename;
        std::wstring savePath;
        std::wstring userAgent;
        std::wstring cookieHeader;

        std::atomic<int> status{ static_cast<int>(DownloadStatus::Connecting) };
        std::atomic<bool> pauseRequested{ false };
        std::atomic<bool> cancelRequested{ false };
        std::atomic<bool> supportsRanges{ false };
        std::atomic<int64_t> totalBytes{ 0 };
        std::atomic<int64_t> downloadedBytes{ 0 };
        std::atomic<double> speedBytesPerSec{ 0.0 };

        std::mutex metaMutex;
        std::wstring errorMessage;
        std::vector<std::shared_ptr<SegmentRuntime>> segments;
    };

    void LoadHistory();
    void SaveHistoryLocked() const;
    void LaunchTaskThread(std::shared_ptr<DownloadTask> task, bool isResume);
    void RunTask(std::shared_ptr<DownloadTask> task, bool isResume);
    void NotifyChanged();

    NotifyCallback m_onChanged;
    mutable std::mutex m_mutex;
    std::vector<std::shared_ptr<DownloadTask>> m_tasks;
    int m_nextId = 1;
    std::atomic<bool> m_shuttingDown{ false };
};
