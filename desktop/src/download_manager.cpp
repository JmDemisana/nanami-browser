#include "download_manager.h"
#include "browser_store.h"
#include "core_bridge.h"

#include <shellapi.h>
#include <shlobj.h>
#include <winhttp.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <thread>

namespace {

constexpr int kDefaultSegments = 8;
constexpr int64_t kMinSplitSizeBytes = 512 * 1024; // 512 KB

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
    std::wstring candidate = dir + L"\\" + filename;
    if (GetFileAttributesW(candidate.c_str()) == INVALID_FILE_ATTRIBUTES) {
        return candidate;
    }
    for (int i = 1; i <= 999; ++i) {
        candidate = dir + L"\\" + base + L" (" + std::to_wstring(i) + L")" + ext;
        if (GetFileAttributesW(candidate.c_str()) == INVALID_FILE_ATTRIBUTES) {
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

bool WriteAtOffset(HANDLE hFile, int64_t offset, const char* data, DWORD len) {
    OVERLAPPED ov{};
    ov.Offset = static_cast<DWORD>(offset & 0xFFFFFFFFULL);
    ov.OffsetHigh = static_cast<DWORD>((static_cast<uint64_t>(offset) >> 32) & 0xFFFFFFFFULL);
    DWORD written = 0;
    return WriteFile(hFile, data, len, &written, &ov) && written == len;
}

} // namespace

DownloadManager::DownloadManager(NotifyCallback onChanged)
    : m_onChanged(std::move(onChanged)) {
    LoadHistory();
}

DownloadManager::~DownloadManager() {
    m_shuttingDown = true;
    std::vector<std::shared_ptr<DownloadTask>> copy;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        copy = m_tasks;
    }
    for (auto& t : copy) {
        t->cancelRequested = true;
        TerminateTaskChildTree(t);
    }
    for (int i = 0; i < 40 && m_activeThreads.load() > 0; ++i) {
        Sleep(25);
    }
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

std::wstring DownloadManager::GetDownloadsFolder() const {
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
        task->url = Utf8ToWide(parts[4]);
        if (parts.size() >= 6) task->ytFormat = Utf8ToWide(parts[5]);
        m_tasks.push_back(std::move(task));
        if (m_tasks.size() >= 60) break;
    }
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
            << clean(t->ytFormat) << "\n";
    }
}

void DownloadManager::NotifyChanged() {
    if (m_onChanged && !m_shuttingDown.load()) {
        m_onChanged();
    }
}

int DownloadManager::StartDownload(
    const std::wstring& url,
    const std::wstring& suggestedFilename,
    const std::wstring& userAgent,
    const std::wstring& cookieHeader
) {
    auto task = std::make_shared<DownloadTask>();
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        task->id = m_nextId++;
        task->url = url;
        task->finalUrl = url;
        task->filename = suggestedFilename.empty() ? GuessFilenameFromUrl(url) : SanitizeFilename(suggestedFilename);
        task->savePath = DeduplicatePath(GetDownloadsFolder(), task->filename);
        task->userAgent = userAgent;
        task->cookieHeader = cookieHeader;
        task->status = static_cast<int>(DownloadStatus::Connecting);
        m_tasks.insert(m_tasks.begin(), task);
        SaveHistoryLocked();
    }
    NotifyChanged();
    LaunchTaskThread(task, false);
    return task->id;
}

int DownloadManager::RegisterExternalDownload(
    const std::wstring& url,
    const std::wstring& suggestedFilename,
    int64_t totalBytes,
    std::wstring& outSavePath,
    std::function<void()> onCancel
) {
    auto task = std::make_shared<DownloadTask>();
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        task->id = m_nextId++;
        task->url = url;
        task->finalUrl = url;
        task->filename = suggestedFilename.empty() ? GuessFilenameFromUrl(url) : SanitizeFilename(suggestedFilename);
        task->savePath = DeduplicatePath(GetDownloadsFolder(), task->filename);
        outSavePath = task->savePath;
        task->totalBytes = totalBytes > 0 ? totalBytes : 0;
        task->status = static_cast<int>(DownloadStatus::Downloading);
        task->isExternalNative = true;
        task->externalCancelFn = std::move(onCancel);
        auto seg = std::make_shared<SegmentRuntime>();
        seg->start = 0;
        seg->end = totalBytes > 0 ? (totalBytes - 1) : -1;
        seg->downloaded = 0;
        task->segments.push_back(std::move(seg));
        task->statusDetail = L"Direct";
        m_tasks.insert(m_tasks.begin(), task);
        SaveHistoryLocked();
    }
    NotifyChanged();
    return task->id;
}

void DownloadManager::UpdateExternalDownloadProgress(int id, int64_t downloadedBytes, int64_t totalBytes, double speedBytesPerSec) {
    std::shared_ptr<DownloadTask> target;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        for (auto& t : m_tasks) {
            if (t->id == id) { target = t; break; }
        }
    }
    if (!target) return;
    target->downloadedBytes = downloadedBytes;
    if (totalBytes > 0) target->totalBytes = totalBytes;
    target->speedBytesPerSec = speedBytesPerSec;
    {
        std::lock_guard<std::mutex> mlk(target->metaMutex);
        if (!target->segments.empty()) {
            target->segments[0]->downloaded = downloadedBytes;
            if (totalBytes > 0) target->segments[0]->end = totalBytes - 1;
        }
    }
    NotifyChanged();
}

void DownloadManager::CompleteExternalDownload(int id, bool success, bool canceled, const std::wstring& errorMessage) {
    std::shared_ptr<DownloadTask> target;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        for (auto& t : m_tasks) {
            if (t->id == id) { target = t; break; }
        }
    }
    if (!target) return;
    target->speedBytesPerSec = 0.0;
    {
        std::lock_guard<std::mutex> mlk(target->metaMutex);
        target->externalCancelFn = nullptr;
        target->statusDetail.clear();
        if (!success && !canceled) {
            target->errorMessage = errorMessage.empty() ? L"Download interrupted" : errorMessage;
        }
    }
    if (canceled) {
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
    NotifyChanged();
}

int DownloadManager::StartYouTubeDownload(
    const std::wstring& videoUrl,
    const std::wstring& suggestedTitle,
    const std::wstring& format
) {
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
        task->filename = displayName;
        task->savePath.clear();
        task->ytFormat = fmt;
        task->status = static_cast<int>(DownloadStatus::Connecting);
        task->statusDetail = L"Starting yt-dlp...";
        m_tasks.insert(m_tasks.begin(), task);
        SaveHistoryLocked();
    }
    NotifyChanged();
    LaunchTaskThread(task, false);
    return task->id;
}

void DownloadManager::LaunchTaskThread(std::shared_ptr<DownloadTask> task, bool isResume) {
    ++m_activeThreads;
    std::thread([this, task, isResume]() {
        struct ActiveGuard {
            std::atomic<int>& cnt;
            ~ActiveGuard() { --cnt; }
        } guard{ m_activeThreads };
        if (!task->ytFormat.empty()) {
            RunYouTubeTask(task);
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
    std::wstring ps =
        L"powershell.exe -NoProfile -NonInteractive -WindowStyle Hidden -Command \""
        L"Add-Type -AssemblyName System.IO.Compression.FileSystem; "
        L"$z = [System.IO.Compression.ZipFile]::OpenRead('" + zipPath + L"'); "
        L"foreach ($e in $z.Entries) { "
        L"  if ($e.Name -eq 'ffmpeg.exe' -or $e.Name -eq 'ffprobe.exe') { "
        L"    [System.IO.Compression.ZipFileExtensions]::ExtractToFile($e, (Join-Path '" + toolsDir + L"' $e.Name), $true) "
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
    setDetail(L"Checking yt-dlp...");
    NotifyChanged();

    std::wstring toolsDir = EnsureToolsDir();
    std::wstring ytDlpPath = FindExistingTool(L"yt-dlp.exe");
    if (ytDlpPath.empty()) {
        setDetail(L"Setting up yt-dlp (first time)...");
        NotifyChanged();
        std::wstring target = toolsDir + L"\\yt-dlp.exe";
        bool ok = StreamHttpsToFile(
            L"https://github.com/yt-dlp/yt-dlp/releases/latest/download/yt-dlp.exe",
            target,
            task->cancelRequested,
            m_shuttingDown,
            [&](int64_t dl, int64_t tot) {
                task->downloadedBytes = dl;
                task->totalBytes = tot;
            }
        );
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
        ytDlpPath = target;
    }

    // Ensure ffmpeg for MP3 conversion and HD MP4 muxing (M4A needs no ffmpeg!)
    std::wstring ffmpegPath = FindExistingTool(L"ffmpeg.exe");
    if (ffmpegPath.empty() && (task->ytFormat == L"mp3" || task->ytFormat == L"mp4")) {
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

    task->downloadedBytes = 0;
    task->totalBytes = 0;
    task->speedBytesPerSec = 0.0;
    setDetail(L"Fetching YouTube stream...");
    NotifyChanged();

    std::wstring dlDir = GetDownloadsFolder();
    std::wstring outTemplate = dlDir + L"\\%(title).120B.%(ext)s";

    std::wstring cmd = L"\"" + ytDlpPath + L"\" --no-playlist --match-filter \"!is_live\" --newline --windows-filenames --encoding utf-8 ";
    if (!ffmpegPath.empty()) {
        size_t sl = ffmpegPath.find_last_of(L"\\/");
        std::wstring ffDir = (sl != std::wstring::npos) ? ffmpegPath.substr(0, sl) : toolsDir;
        cmd += L"--ffmpeg-location \"" + ffDir + L"\" ";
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
    cmd += L"-o \"" + outTemplate + L"\" \"" + task->url + L"\"";

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    HANDLE hReadPipe = nullptr;
    HANDLE hWritePipe = nullptr;
    if (!CreatePipe(&hReadPipe, &hWritePipe, &sa, 0)) {
        {
            std::lock_guard<std::mutex> mlk(task->metaMutex);
            task->errorMessage = L"Could not start yt-dlp";
            task->statusDetail.clear();
        }
        task->status = static_cast<int>(DownloadStatus::Failed);
        NotifyChanged();
        return;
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
        {
            std::lock_guard<std::mutex> mlk(task->metaMutex);
            task->errorMessage = L"Failed to launch yt-dlp";
            task->statusDetail.clear();
        }
        task->status = static_cast<int>(DownloadStatus::Failed);
        NotifyChanged();
        return;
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
    std::wstring lastErrLine;
    std::wstring finalFilePath;
    bool liveRejected = false;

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
                finalFilePath = fp;
                size_t sl = fp.find_last_of(L"\\/");
                std::wstring base = (sl == std::wstring::npos) ? fp : fp.substr(sl + 1);
                std::lock_guard<std::mutex> lk(m_mutex);
                task->savePath = fp;
                if (!base.empty()) task->filename = base;
            }
        } else if (line.find("does not pass filter") != std::string::npos && line.find("is_live") != std::string::npos) {
            liveRejected = true;
            lastErrLine = L"Cannot download an ongoing livestream";
        } else if (line.find("[ExtractAudio]") != std::string::npos || line.find("[Merger]") != std::string::npos || line.find("[Fixup") != std::string::npos) {
            task->status = static_cast<int>(DownloadStatus::Downloading);
            setDetail(task->ytFormat == L"mp3" ? L"Converting to MP3..." : L"Finalizing file...");
            NotifyChanged();
        } else if (line.rfind("ERROR:", 0) == 0) {
            lastErrLine = Utf8ToWide(line.substr(6));
            while (!lastErrLine.empty() && iswspace(lastErrLine.front())) lastErrLine.erase(lastErrLine.begin());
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

    task->speedBytesPerSec = 0.0;
    setDetail(L"");

    if (task->cancelRequested.load() || m_shuttingDown.load()) {
        task->status = static_cast<int>(DownloadStatus::Canceled);
    } else if (!liveRejected && exitCode == 0 && !finalFilePath.empty() && GetFileAttributesW(finalFilePath.c_str()) != INVALID_FILE_ATTRIBUTES) {
        WIN32_FILE_ATTRIBUTE_DATA fad{};
        if (GetFileAttributesExW(finalFilePath.c_str(), GetFileExInfoStandard, &fad)) {
            int64_t fsz = (static_cast<int64_t>(fad.nFileSizeHigh) << 32) | static_cast<int64_t>(fad.nFileSizeLow);
            if (fsz > 0) {
                task->totalBytes = fsz;
                task->downloadedBytes = fsz;
            }
        }
        task->status = static_cast<int>(DownloadStatus::Completed);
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
    NotifyChanged();
}

void DownloadManager::RunTask(std::shared_ptr<DownloadTask> task, bool isResume, bool forceSingleStream) {
    task->pauseRequested = false;
    task->cancelRequested = false;
    task->status = static_cast<int>(DownloadStatus::Connecting);
    task->speedBytesPerSec = 0.0;
    NotifyChanged();

    if (!isResume || task->segments.empty() || forceSingleStream) {
        if (forceSingleStream) {
            // Single-stream fallback: skip ProbeDownloadUrl to avoid burning a rotating/rate-limited token,
            // while preserving any known totalBytes as a progress hint until Content-Length arrives.
            task->finalUrl = task->url;
            task->supportsRanges = false;
            task->downloadedBytes = 0;
            {
                std::lock_guard<std::mutex> mlk(task->metaMutex);
                task->statusDetail = L"Single stream";
            }
        } else {
            {
                std::lock_guard<std::mutex> mlk(task->metaMutex);
                task->statusDetail.clear();
            }
            ProbeInfo probe = ProbeDownloadUrl(task->url, task->userAgent, task->cookieHeader);
            if (task->cancelRequested.load() || m_shuttingDown.load()) {
                task->status = static_cast<int>(DownloadStatus::Canceled);
                NotifyChanged();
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
                if (!probe.dispFilename.empty()) {
                    std::lock_guard<std::mutex> lk(m_mutex);
                    task->filename = probe.dispFilename;
                    task->savePath = DeduplicatePath(GetDownloadsFolder(), task->filename);
                }
            }
        }

        int64_t total = task->totalBytes.load();
        int segCount = (!forceSingleStream && task->supportsRanges.load() && total >= kMinSplitSizeBytes) ? kDefaultSegments : 1;
        {
            std::lock_guard<std::mutex> mlk(task->metaMutex);
            task->segments.clear();
            if (segCount > 1) {
                int64_t chunk = total / segCount;
                for (int i = 0; i < segCount; ++i) {
                    auto seg = std::make_shared<SegmentRuntime>();
                    seg->start = i * chunk;
                    seg->end = (i == segCount - 1) ? (total - 1) : ((i + 1) * chunk - 1);
                    seg->downloaded = 0;
                    task->segments.push_back(std::move(seg));
                }
            } else {
                auto seg = std::make_shared<SegmentRuntime>();
                seg->start = 0;
                seg->end = (!forceSingleStream && total > 0) ? (total - 1) : -1;
                seg->downloaded = 0;
                task->segments.push_back(std::move(seg));
            }
        }

        // Create and pre-allocate file cleanly (skip pre-allocating on single-stream fallback)
        HANDLE hInit = CreateFileW(
            task->savePath.c_str(),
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
            NotifyChanged();
            return;
        }
        if (!forceSingleStream && total > 0) {
            LARGE_INTEGER li{};
            li.QuadPart = total;
            SetFilePointerEx(hInit, li, nullptr, FILE_BEGIN);
            SetEndOfFile(hInit);
        }
        CloseHandle(hInit);
    } else {
        std::lock_guard<std::mutex> mlk(task->metaMutex);
        task->statusDetail.clear();
    }

    task->status = static_cast<int>(DownloadStatus::Downloading);
    NotifyChanged();

    std::vector<std::shared_ptr<SegmentRuntime>> segs;
    {
        std::lock_guard<std::mutex> mlk(task->metaMutex);
        segs = task->segments;
    }

    bool multiSegment = (segs.size() > 1);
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

    // Speed meter thread (samples downloaded bytes every 400ms)
    std::thread speedThread([task, &speedStop]() {
        int64_t prevBytes = task->downloadedBytes.load();
        auto prevTime = std::chrono::steady_clock::now();
        while (!speedStop.load()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(400));
            if (speedStop.load()) break;
            auto now = std::chrono::steady_clock::now();
            double secs = std::chrono::duration<double>(now - prevTime).count();
            int64_t curBytes = task->downloadedBytes.load();
            if (secs > 0.05) {
                double inst = static_cast<double>(curBytes - prevBytes) / secs;
                double old = task->speedBytesPerSec.load();
                task->speedBytesPerSec = (old <= 0.1) ? inst : (old * 0.6 + inst * 0.4);
                prevBytes = curBytes;
                prevTime = now;
            }
        }
    });

    std::vector<std::thread> workers;
    workers.reserve(segs.size());
    for (auto& seg : segs) {
        workers.emplace_back([this, task, seg, cu, multiSegment, forceSingleStream, &anyFailed, &rangeRejected]() {
            int64_t segLen = (seg->end >= seg->start) ? (seg->end - seg->start + 1) : -1;
            if (segLen > 0 && seg->downloaded.load() >= segLen) {
                return; // Segment already finished before pause
            }

            constexpr int kMaxConsecutiveFailures = 4;
            constexpr int kMaxTotalAttempts = 12;
            int consecutiveFailures = 0;
            int totalAttempts = 0;
            bool ok = false;

            while (totalAttempts < kMaxTotalAttempts && consecutiveFailures < kMaxConsecutiveFailures) {
                if (task->cancelRequested.load() || task->pauseRequested.load() || m_shuttingDown.load() || rangeRejected.load()) {
                    break;
                }
                if (segLen > 0 && seg->downloaded.load() >= segLen) {
                    ok = true;
                    break;
                }
                if (totalAttempts > 0) {
                    int delayMs = (std::min)(5000, 1000 * (std::max)(1, consecutiveFailures));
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

                std::wstring agent = task->userAgent.empty() ? L"NanamiBrowser/Rotator" : task->userAgent;
                HINTERNET hSession = WinHttpOpen(agent.c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
                if (hSession) {
                    WinHttpSetTimeouts(hSession, 12000, 12000, 20000, 45000);
                    DWORD redir = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
                    WinHttpSetOption(hSession, WINHTTP_OPTION_REDIRECT_POLICY, &redir, sizeof(redir));

                    HINTERNET hConnect = WinHttpConnect(hSession, cu.host.c_str(), cu.port, 0);
                    if (hConnect) {
                        DWORD flags = cu.https ? WINHTTP_FLAG_SECURE : 0;
                        HINTERNET hReq = WinHttpOpenRequest(hConnect, L"GET", cu.path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
                        if (hReq) {
                            std::wstring hdrs;
                            int64_t resumePos = seg->start + seg->downloaded.load();
                            bool sentRange = multiSegment || (task->supportsRanges.load() && seg->downloaded.load() > 0);
                            if (sentRange) {
                                hdrs += L"Range: bytes=" + std::to_wstring(resumePos) + L"-";
                                if (seg->end >= seg->start) hdrs += std::to_wstring(seg->end);
                                hdrs += L"\r\n";
                            }
                            if (!task->cookieHeader.empty()) {
                                CrackedUrl origParts = CrackUrlW(task->url);
                                if (cu.https == origParts.https && cu.port == origParts.port && _wcsicmp(cu.host.c_str(), origParts.host.c_str()) == 0) {
                                    hdrs += L"Cookie: " + task->cookieHeader + L"\r\n";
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
                                        seg->downloaded = 0;
                                        task->downloadedBytes = 0;
                                    }
                                    if (!multiSegment && (task->totalBytes.load() <= 0 || restartedFromZero || forceSingleStream)) {
                                        std::wstring cl = QueryHeaderString(hReq, WINHTTP_QUERY_CONTENT_LENGTH);
                                        if (!cl.empty()) {
                                            int64_t total = _wcstoi64(cl.c_str(), nullptr, 10);
                                            if (total > 0) task->totalBytes = total;
                                        }
                                    }

                                    HANDLE hFile = CreateFileW(
                                        task->savePath.c_str(),
                                        GENERIC_WRITE,
                                        FILE_SHARE_READ | FILE_SHARE_WRITE,
                                        nullptr,
                                        OPEN_EXISTING,
                                        FILE_ATTRIBUTE_NORMAL,
                                        nullptr
                                    );
                                    if (hFile != INVALID_HANDLE_VALUE) {
                                        if (restartedFromZero) {
                                            LARGE_INTEGER zero{};
                                            SetFilePointerEx(hFile, zero, nullptr, FILE_BEGIN);
                                            SetEndOfFile(hFile);
                                        }
                                        std::vector<char> buf(64 * 1024);
                                        int64_t writeOffset = resumePos;
                                        attemptOk = true;
                                        while (!task->cancelRequested.load() && !task->pauseRequested.load() && !m_shuttingDown.load() && !rangeRejected.load()) {
                                            DWORD bytesRead = 0;
                                            if (!WinHttpReadData(hReq, buf.data(), static_cast<DWORD>(buf.size()), &bytesRead)) {
                                                attemptOk = false;
                                                break;
                                            }
                                            if (bytesRead == 0) break;
                                            if (segLen > 0) {
                                                int64_t rem = segLen - seg->downloaded.load();
                                                if (rem <= 0) break;
                                                if (static_cast<int64_t>(bytesRead) > rem) {
                                                    bytesRead = static_cast<DWORD>(rem);
                                                }
                                            }
                                            if (!WriteAtOffset(hFile, writeOffset, buf.data(), bytesRead)) {
                                                attemptOk = false;
                                                break;
                                            }
                                            writeOffset += bytesRead;
                                            seg->downloaded += bytesRead;
                                            task->downloadedBytes += bytesRead;
                                        }
                                        if (attemptOk && !task->cancelRequested.load() && !task->pauseRequested.load() && !m_shuttingDown.load() && !rangeRejected.load()) {
                                            if (seg->end >= seg->start) {
                                                int64_t expectedSegLen = (seg->end - seg->start) + 1;
                                                if (seg->downloaded.load() < expectedSegLen) {
                                                    attemptOk = false;
                                                }
                                            } else if (!multiSegment && task->totalBytes.load() > 0 && task->downloadedBytes.load() < task->totalBytes.load()) {
                                                attemptOk = false;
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

            if (!ok && !task->cancelRequested.load() && !task->pauseRequested.load()) {
                anyFailed = true;
            }
        });
    }

    for (auto& w : workers) {
        if (w.joinable()) w.join();
    }
    speedStop = true;
    if (speedThread.joinable()) speedThread.join();
    task->speedBytesPerSec = 0.0;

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

    if (task->cancelRequested.load() || m_shuttingDown.load()) {
        task->status = static_cast<int>(DownloadStatus::Canceled);
        DeleteFileW(task->savePath.c_str());
    } else if (task->pauseRequested.load()) {
        task->status = static_cast<int>(DownloadStatus::Paused);
    } else if (anyFailed.load()) {
        {
            std::lock_guard<std::mutex> mlk(task->metaMutex);
            if (task->errorMessage.empty()) task->errorMessage = L"Network interrupted";
        }
        task->status = static_cast<int>(DownloadStatus::Failed);
    } else {
        int64_t dl = task->downloadedBytes.load();
        if (task->totalBytes.load() <= 0 && dl > 0) task->totalBytes = dl;
        task->status = static_cast<int>(DownloadStatus::Completed);
    }

    {
        std::lock_guard<std::mutex> lk(m_mutex);
        SaveHistoryLocked();
    }
    NotifyChanged();
}

void DownloadManager::PauseDownload(int id) {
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
        NotifyChanged();
    }
}

void DownloadManager::ResumeDownload(int id) {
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
        bool canResume = target->supportsRanges.load() && (GetFileAttributesW(target->savePath.c_str()) != INVALID_FILE_ATTRIBUTES);
        if (!canResume) {
            target->downloadedBytes = 0;
            std::lock_guard<std::mutex> mlk(target->metaMutex);
            target->segments.clear();
        }
        LaunchTaskThread(target, canResume);
    }
}

void DownloadManager::CancelDownload(int id) {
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
                if (static_cast<DownloadStatus>(t->status.load()) == DownloadStatus::Paused) {
                    t->status = static_cast<int>(DownloadStatus::Canceled);
                    DeleteFileW(t->savePath.c_str());
                    SaveHistoryLocked();
                }
                break;
            }
        }
    }
    if (extCancel) extCancel();
    if (toKill) TerminateTaskChildTree(toKill);
    NotifyChanged();
}

void DownloadManager::RetryDownload(int id) {
    std::shared_ptr<DownloadTask> target;
    bool canResume = false;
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
                std::lock_guard<std::mutex> mlk(target->metaMutex);
                target->errorMessage.clear();
                canResume = (st == DownloadStatus::Failed) &&
                    target->ytFormat.empty() &&
                    target->supportsRanges.load() &&
                    !target->segments.empty() &&
                    target->downloadedBytes.load() > 0 &&
                    !target->savePath.empty() &&
                    (GetFileAttributesW(target->savePath.c_str()) != INVALID_FILE_ATTRIBUTES);
                if (!canResume) {
                    target->downloadedBytes = 0;
                    target->segments.clear();
                }
                break;
            }
        }
    }
    if (target) LaunchTaskThread(target, canResume);
}

void DownloadManager::RemoveDownload(int id) {
    std::shared_ptr<DownloadTask> toKill;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        for (auto it = m_tasks.begin(); it != m_tasks.end(); ++it) {
            if ((*it)->id == id) {
                (*it)->cancelRequested = true;
                toKill = *it;
                m_tasks.erase(it);
                break;
            }
        }
        SaveHistoryLocked();
    }
    if (toKill) TerminateTaskChildTree(toKill);
    NotifyChanged();
}

void DownloadManager::DeleteFileAndRemove(int id, bool permanent) {
    std::wstring pathToDelete;
    std::shared_ptr<DownloadTask> toKill;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        for (auto it = m_tasks.begin(); it != m_tasks.end(); ++it) {
            if ((*it)->id == id) {
                (*it)->cancelRequested = true;
                toKill = *it;
                pathToDelete = (*it)->savePath;
                m_tasks.erase(it);
                break;
            }
        }
        SaveHistoryLocked();
    }
    if (toKill) TerminateTaskChildTree(toKill);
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
    NotifyChanged();
}

void DownloadManager::ClearFinished() {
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
    NotifyChanged();
}

std::vector<DownloadItemSnapshot> DownloadManager::GetSnapshots() const {
    std::lock_guard<std::mutex> lk(m_mutex);
    std::vector<DownloadItemSnapshot> out;
    out.reserve(m_tasks.size());
    for (const auto& t : m_tasks) {
        DownloadItemSnapshot s;
        s.id = t->id;
        s.url = t->url;
        s.filename = t->filename;
        s.savePath = t->savePath;
        s.status = static_cast<DownloadStatus>(t->status.load());
        s.totalBytes = t->totalBytes.load();
        s.downloadedBytes = t->downloadedBytes.load();
        s.speedBytesPerSec = t->speedBytesPerSec.load();
        if (s.status == DownloadStatus::Completed && !s.savePath.empty()) {
            s.fileMissing = (GetFileAttributesW(s.savePath.c_str()) == INVALID_FILE_ATTRIBUTES);
        }
        {
            std::lock_guard<std::mutex> mlk(t->metaMutex);
            s.statusDetail = t->statusDetail;
            s.errorMessage = t->errorMessage;
            s.segmentCount = (std::max)(1, static_cast<int>(t->segments.size()));
            for (const auto& seg : t->segments) {
                s.segments.push_back({ seg->start, seg->end, seg->downloaded.load() });
            }
        }
        out.push_back(std::move(s));
    }
    return out;
}

bool DownloadManager::HasActiveDownloads() const {
    std::lock_guard<std::mutex> lk(m_mutex);
    for (const auto& t : m_tasks) {
        auto st = static_cast<DownloadStatus>(t->status.load());
        if (st == DownloadStatus::Connecting || st == DownloadStatus::Downloading) return true;
    }
    return false;
}
