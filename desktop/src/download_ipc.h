#pragma once

#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

namespace nanami_dl_ipc {

constexpr wchar_t kDownloadDaemonClassName[] = L"NanamiDownloadDaemonWindow";
constexpr wchar_t kDownloadDaemonMutexName[] = L"Local\\NanamiBrowserDownloadDaemon";
constexpr wchar_t kDownloadsBroadcastMsgName[] = L"NanamiBrowserDownloadsBroadcastV1";

inline UINT GetDownloadsBroadcastMessage() {
    static UINT msg = RegisterWindowMessageW(kDownloadsBroadcastMsgName);
    return msg;
}

inline std::wstring GetDownloadsPipeName() {
    wchar_t user[128]{};
    DWORD len = 128;
    std::wstring suffix;
    if (GetUserNameW(user, &len) && len > 1) {
        for (DWORD i = 0; i < len - 1; ++i) {
            wchar_t c = user[i];
            if ((c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') || c == L'_') {
                suffix.push_back(c);
            }
        }
    }
    if (suffix.empty()) suffix = L"user";
    return L"\\\\.\\pipe\\NanamiBrowserDownloadsV1_" + suffix;
}

inline bool EnsureDownloadDaemonProcess() {
    HANDLE hExisting = OpenMutexW(SYNCHRONIZE, FALSE, kDownloadDaemonMutexName);
    if (hExisting) {
        CloseHandle(hExisting);
        return true;
    }
    wchar_t exePath[MAX_PATH]{};
    DWORD len = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) return false;
    std::wstring cmd = std::wstring(L"\"") + exePath + L"\" --download-daemon";
    std::vector<wchar_t> cmdBuf(cmd.begin(), cmd.end());
    cmdBuf.push_back(L'\0');
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exePath, cmdBuf.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

inline bool WriteExactSync(HANDLE hPipe, const void* data, DWORD len) {
    const uint8_t* ptr = static_cast<const uint8_t*>(data);
    DWORD total = 0;
    while (total < len) {
        DWORD written = 0;
        if (!WriteFile(hPipe, ptr + total, len - total, &written, nullptr) || written == 0) {
            return false;
        }
        total += written;
    }
    return true;
}

inline bool ReadExactSync(HANDLE hPipe, void* data, DWORD len) {
    uint8_t* ptr = static_cast<uint8_t*>(data);
    DWORD total = 0;
    while (total < len) {
        DWORD got = 0;
        if (!ReadFile(hPipe, ptr + total, len - total, &got, nullptr) || got == 0) {
            return false;
        }
        total += got;
    }
    return true;
}

inline bool WriteExactOverlapped(HANDLE hPipe, const void* data, DWORD len, DWORD timeoutMs = 5000) {
    HANDLE ev = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!ev) return false;
    const uint8_t* ptr = static_cast<const uint8_t*>(data);
    DWORD total = 0;
    bool ok = true;
    while (total < len) {
        ResetEvent(ev);
        OVERLAPPED ov{};
        ov.hEvent = ev;
        DWORD written = 0;
        if (!WriteFile(hPipe, ptr + total, len - total, &written, &ov)) {
            DWORD err = GetLastError();
            if (err != ERROR_IO_PENDING) {
                ok = false;
                break;
            }
            DWORD w = WaitForSingleObject(ev, timeoutMs);
            if (w != WAIT_OBJECT_0 || !GetOverlappedResult(hPipe, &ov, &written, FALSE)) {
                CancelIoEx(hPipe, &ov);
                ok = false;
                break;
            }
        }
        if (written == 0) {
            ok = false;
            break;
        }
        total += written;
    }
    CloseHandle(ev);
    return ok;
}

inline bool ReadExactOverlapped(HANDLE hPipe, void* data, DWORD len, DWORD timeoutMs = 5000) {
    HANDLE ev = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!ev) return false;
    uint8_t* ptr = static_cast<uint8_t*>(data);
    DWORD total = 0;
    bool ok = true;
    while (total < len) {
        ResetEvent(ev);
        OVERLAPPED ov{};
        ov.hEvent = ev;
        DWORD got = 0;
        if (!ReadFile(hPipe, ptr + total, len - total, &got, &ov)) {
            DWORD err = GetLastError();
            if (err != ERROR_IO_PENDING) {
                ok = false;
                break;
            }
            DWORD w = WaitForSingleObject(ev, timeoutMs);
            if (w != WAIT_OBJECT_0 || !GetOverlappedResult(hPipe, &ov, &got, FALSE)) {
                CancelIoEx(hPipe, &ov);
                ok = false;
                break;
            }
        }
        if (got == 0) {
            ok = false;
            break;
        }
        total += got;
    }
    CloseHandle(ev);
    return ok;
}

inline std::string EncodePacket(const std::vector<std::string>& fields) {
    size_t total = 4;
    for (const auto& f : fields) total += 4 + f.size();
    std::string out;
    out.resize(total);
    uint8_t* p = reinterpret_cast<uint8_t*>(out.data());
    uint32_t count = static_cast<uint32_t>(fields.size());
    memcpy(p, &count, 4);
    p += 4;
    for (const auto& f : fields) {
        uint32_t flen = static_cast<uint32_t>(f.size());
        memcpy(p, &flen, 4);
        p += 4;
        if (flen > 0) {
            memcpy(p, f.data(), flen);
            p += flen;
        }
    }
    return out;
}

inline bool WritePacketSync(HANDLE hPipe, const std::vector<std::string>& fields) {
    std::string buf = EncodePacket(fields);
    if (buf.size() > 8 * 1024 * 1024) return false;
    uint32_t totalLen = static_cast<uint32_t>(buf.size());
    return WriteExactSync(hPipe, &totalLen, 4) && WriteExactSync(hPipe, buf.data(), totalLen);
}

inline bool WritePacketOverlapped(HANDLE hPipe, const std::vector<std::string>& fields, DWORD timeoutMs = 5000) {
    std::string buf = EncodePacket(fields);
    if (buf.size() > 8 * 1024 * 1024) return false;
    uint32_t totalLen = static_cast<uint32_t>(buf.size());
    return WriteExactOverlapped(hPipe, &totalLen, 4, timeoutMs) &&
           WriteExactOverlapped(hPipe, buf.data(), totalLen, timeoutMs);
}

inline bool DecodePacketBuffer(const std::string& buf, std::vector<std::string>& outFields) {
    outFields.clear();
    if (buf.size() < 4) return false;
    const uint8_t* p = reinterpret_cast<const uint8_t*>(buf.data());
    const uint8_t* end = p + buf.size();
    uint32_t count = 0;
    memcpy(&count, p, 4);
    p += 4;
    if (count > 8192) return false;
    outFields.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        if (end - p < 4) return false;
        uint32_t flen = 0;
        memcpy(&flen, p, 4);
        p += 4;
        if (static_cast<size_t>(end - p) < flen) return false;
        outFields.emplace_back(reinterpret_cast<const char*>(p), flen);
        p += flen;
    }
    return true;
}

inline bool ReadPacketSync(HANDLE hPipe, std::vector<std::string>& outFields) {
    uint32_t totalLen = 0;
    if (!ReadExactSync(hPipe, &totalLen, 4) || totalLen < 4 || totalLen > 8 * 1024 * 1024) {
        return false;
    }
    std::string buf(totalLen, '\0');
    if (!ReadExactSync(hPipe, buf.data(), totalLen)) return false;
    return DecodePacketBuffer(buf, outFields);
}

inline bool ReadPacketOverlapped(HANDLE hPipe, std::vector<std::string>& outFields, DWORD timeoutMs = 5000) {
    uint32_t totalLen = 0;
    if (!ReadExactOverlapped(hPipe, &totalLen, 4, timeoutMs) || totalLen < 4 || totalLen > 8 * 1024 * 1024) {
        return false;
    }
    std::string buf(totalLen, '\0');
    if (!ReadExactOverlapped(hPipe, buf.data(), totalLen, timeoutMs)) return false;
    return DecodePacketBuffer(buf, outFields);
}

inline bool CallDownloadDaemonRpc(
    const std::vector<std::string>& req,
    std::vector<std::string>& resp,
    bool allowSpawn = true
) {
    std::wstring pipeName = GetDownloadsPipeName();
    bool spawned = false;
    int maxAttempts = allowSpawn ? 20 : 6;
    DWORD ioTimeoutMs = allowSpawn ? 2000 : 1200;
    for (int attempt = 0; attempt < maxAttempts; ++attempt) {
        HANDLE hPipe = CreateFileW(
            pipeName.c_str(),
            GENERIC_READ | GENERIC_WRITE,
            0,
            nullptr,
            OPEN_EXISTING,
            FILE_FLAG_OVERLAPPED,
            nullptr
        );
        if (hPipe != INVALID_HANDLE_VALUE) {
            bool ok = WritePacketOverlapped(hPipe, req, ioTimeoutMs) &&
                      ReadPacketOverlapped(hPipe, resp, ioTimeoutMs);
            CloseHandle(hPipe);
            if (ok) return true;
            Sleep(25);
            continue;
        }
        DWORD err = GetLastError();
        if (err == ERROR_PIPE_BUSY) {
            WaitNamedPipeW(pipeName.c_str(), 250);
            continue;
        }
        if (err == ERROR_FILE_NOT_FOUND) {
            if (!allowSpawn) return false;
            if (!spawned) {
                EnsureDownloadDaemonProcess();
                spawned = true;
            }
            Sleep(50);
            continue;
        }
        return false;
    }
    return false;
}

} // namespace nanami_dl_ipc
