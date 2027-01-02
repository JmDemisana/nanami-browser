#pragma once

#include <windows.h>
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

struct AgentBridgeCommand {
    std::string method;   // "GET" or "POST"
    std::string path;     // e.g. "/status", "/navigate", "/settings", "/history", "/window/new"
    std::string query;    // raw query string after '?' (without '?'), e.g. "limit=50&q=youtube"
    std::string body;     // raw UTF-8 body
    std::mutex mtx;
    std::string response; // JSON response filled by UI thread
    bool timedOut = false;
    HANDLE doneEvent = nullptr;

    ~AgentBridgeCommand() {
        if (doneEvent) {
            CloseHandle(doneEvent);
            doneEvent = nullptr;
        }
    }

    void Complete(std::string json) {
        std::lock_guard<std::mutex> lk(mtx);
        if (!timedOut) {
            response = std::move(json);
            if (doneEvent) SetEvent(doneEvent);
        }
    }
};

// Local loopback-only (127.0.0.1) opt-in HTTP bridge so Antigravity can control webpages
// in Nanami Browser cleanly when enabled by the user.
class AgentBridge {
public:
    using DispatchCallback = std::function<void(std::shared_ptr<AgentBridgeCommand> cmd)>;

    explicit AgentBridge(DispatchCallback onDispatch);
    ~AgentBridge();

    void Start();
    void Stop();
    void TouchBridgeInfoFile() const { if (m_running.load()) WriteBridgeInfoFile(); }
    void UpdateWindowMeta(const std::wstring& url, const std::wstring& title, bool focused);
    bool IsRunning() const { return m_running.load(); }
    int Port() const { return m_port; }

private:
    void ServerLoop();
    void WriteBridgeInfoFile() const;
    void WriteWindowRegistryFile() const;
    void RemoveBridgeInfoFile() const;
    std::string BuildWindowsListJson() const;

    DispatchCallback m_onDispatch;
    std::atomic<bool> m_running{ false };
    HANDLE m_stopEvent = nullptr;
    std::thread m_thread;
    std::atomic<uintptr_t> m_listenSock{ static_cast<uintptr_t>(-1) };
    int m_port = 0;
    std::string m_token;
    std::string m_urlUtf8;
    std::string m_titleUtf8;
    bool m_focused = false;
};
