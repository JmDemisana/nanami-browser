#include <winsock2.h>
#include <ws2tcpip.h>

#include "agent_bridge.h"
#include "browser_store.h"
#include "core_bridge.h"

#include <bcrypt.h>
#include <fstream>
#include <sstream>
#include <vector>

namespace {

std::string GenerateHexToken() {
    unsigned char raw[16]{};
    if (BCryptGenRandom(nullptr, raw, sizeof(raw), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) {
        ULONGLONG t = GetTickCount64() ^ (static_cast<ULONGLONG>(GetCurrentProcessId()) << 16);
        for (size_t i = 0; i < sizeof(raw); ++i) {
            raw[i] = static_cast<unsigned char>((t >> ((i % 8) * 8)) ^ (i * 37 + 19));
        }
    }
    static const char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(32);
    for (unsigned char b : raw) {
        out.push_back(kHex[b >> 4]);
        out.push_back(kHex[b & 0x0F]);
    }
    return out;
}

std::wstring BridgeJsonPath() {
    std::wstring root = GetAppDataRoot();
    CreateDirectoryW(root.c_str(), nullptr);
    return root + L"\\bridge.json";
}

std::wstring BridgesDirPath() {
    std::wstring root = GetAppDataRoot();
    CreateDirectoryW(root.c_str(), nullptr);
    std::wstring dir = root + L"\\bridges";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir;
}

std::wstring WindowBridgeJsonPath(DWORD pid) {
    return BridgesDirPath() + L"\\win-" + std::to_wstring(pid) + L".json";
}

std::string WideToUtf8Bridge(const std::wstring& w) {
    if (w.empty()) return {};
    int len = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (len <= 0) return {};
    std::string out(static_cast<size_t>(len), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), out.data(), len, nullptr, nullptr);
    return out;
}

std::string EscapeJsonBridge(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        if (c == '\\') out += "\\\\";
        else if (c == '"') out += "\\\"";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else if (c < 0x20) continue;
        else out.push_back(static_cast<char>(c));
    }
    return out;
}

bool IsProcessAlive(DWORD pid) {
    if (pid == 0) return false;
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return false;
    DWORD code = 0;
    bool alive = (GetExitCodeProcess(h, &code) != 0 && code == STILL_ACTIVE);
    CloseHandle(h);
    return alive;
}

std::string ToLowerAscii(std::string s) {
    for (auto& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

void SendHttpResponse(SOCKET client, int status, const char* statusText, const std::string& jsonBody) {
    std::ostringstream oss;
    oss << "HTTP/1.1 " << status << " " << statusText << "\r\n"
        << "Content-Type: application/json; charset=utf-8\r\n"
        << "Content-Length: " << jsonBody.size() << "\r\n"
        << "Connection: close\r\n\r\n"
        << jsonBody;
    std::string resp = oss.str();
    send(client, resp.data(), static_cast<int>(resp.size()), 0);
}

} // namespace

AgentBridge::AgentBridge(DispatchCallback onDispatch)
    : m_onDispatch(std::move(onDispatch)) {}

AgentBridge::~AgentBridge() {
    Stop();
}

void AgentBridge::Start() {
    if (m_running.load()) return;

    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return;

    SOCKET sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (sock == INVALID_SOCKET) return;

    int chosenPort = 0;
    for (int port = 47292; port <= 47320; ++port) {
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(static_cast<u_short>(port));
        inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
        if (bind(sock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0) {
            chosenPort = port;
            break;
        }
    }

    if (chosenPort == 0 || listen(sock, 8) != 0) {
        closesocket(sock);
        return;
    }

    m_listenSock = static_cast<uintptr_t>(sock);
    m_port = chosenPort;
    m_token = GenerateHexToken();
    m_running.store(true);
    WriteBridgeInfoFile();
    WriteWindowRegistryFile();

    m_thread = std::thread([this]() { ServerLoop(); });
}

void AgentBridge::UpdateWindowMeta(const std::wstring& url, const std::wstring& title, bool focused) {
    m_urlUtf8 = WideToUtf8Bridge(url);
    m_titleUtf8 = WideToUtf8Bridge(title);
    m_focused = focused;
    if (m_running.load()) {
        WriteWindowRegistryFile();
        if (focused) WriteBridgeInfoFile();
    }
}

void AgentBridge::Stop() {
    if (!m_running.exchange(false)) return;
    SOCKET s = static_cast<SOCKET>(m_listenSock);
    m_listenSock = static_cast<uintptr_t>(INVALID_SOCKET);
    if (s != INVALID_SOCKET) {
        closesocket(s);
    }
    if (m_thread.joinable()) {
        m_thread.join();
    }
    RemoveBridgeInfoFile();
}

void AgentBridge::WriteBridgeInfoFile() const {
    std::ofstream ofs(BridgeJsonPath(), std::ios::binary | std::ios::trunc);
    if (!ofs) return;
    ofs << "{\"host\":\"127.0.0.1\",\"port\":" << m_port
        << ",\"pid\":" << GetCurrentProcessId()
        << ",\"token\":\"" << m_token << "\"}\n";
}

void AgentBridge::WriteWindowRegistryFile() const {
    DWORD pid = GetCurrentProcessId();
    std::ofstream ofs(WindowBridgeJsonPath(pid), std::ios::binary | std::ios::trunc);
    if (!ofs) return;
    ofs << "{\"host\":\"127.0.0.1\",\"port\":" << m_port
        << ",\"pid\":" << pid
        << ",\"token\":\"" << m_token << "\""
        << ",\"url\":\"" << EscapeJsonBridge(m_urlUtf8) << "\""
        << ",\"title\":\"" << EscapeJsonBridge(m_titleUtf8) << "\""
        << ",\"focused\":" << (m_focused ? "true" : "false")
        << ",\"updatedAt\":" << static_cast<unsigned long long>(GetTickCount64())
        << "}\n";
}

void AgentBridge::RemoveBridgeInfoFile() const {
    DeleteFileW(WindowBridgeJsonPath(GetCurrentProcessId()).c_str());
    // Only remove if this process owns the current bridge.json
    std::ifstream ifs(BridgeJsonPath());
    if (ifs) {
        std::string content((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
        ifs.close();
        if (content.find("\"" + m_token + "\"") != std::string::npos) {
            DeleteFileW(BridgeJsonPath().c_str());
        }
    }
}

std::string AgentBridge::BuildWindowsListJson() const {
    std::wstring pattern = BridgesDirPath() + L"\\win-*.json";
    WIN32_FIND_DATAW fd{};
    HANDLE hFind = FindFirstFileW(pattern.c_str(), &fd);
    std::ostringstream oss;
    oss << "{\"selfPid\":" << GetCurrentProcessId() << ",\"windows\":[";
    bool first = true;
    if (hFind != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            std::wstring full = BridgesDirPath() + L"\\" + fd.cFileName;
            DWORD pid = 0;
            if (wcsncmp(fd.cFileName, L"win-", 4) == 0) {
                pid = static_cast<DWORD>(_wtoi(fd.cFileName + 4));
            }
            if (pid != 0 && !IsProcessAlive(pid)) {
                DeleteFileW(full.c_str());
                continue;
            }
            std::ifstream ifs(full, std::ios::binary);
            if (!ifs) continue;
            std::string raw((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
            while (!raw.empty() && (raw.back() == '\r' || raw.back() == '\n' || raw.back() == ' ')) raw.pop_back();
            if (raw.empty() || raw.front() != '{' || raw.back() != '}') continue;
            if (!first) oss << ",";
            first = false;
            oss << raw;
        } while (FindNextFileW(hFind, &fd));
        FindClose(hFind);
    }
    oss << "]}";
    return oss.str();
}

void AgentBridge::ServerLoop() {
    while (m_running.load()) {
        SOCKET listenSock = static_cast<SOCKET>(m_listenSock);
        if (listenSock == INVALID_SOCKET) break;

        SOCKET client = accept(listenSock, nullptr, nullptr);
        if (client == INVALID_SOCKET) {
            if (!m_running.load()) break;
            continue;
        }

        DWORD timeoutMs = 4000;
        setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeoutMs), sizeof(timeoutMs));
        setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeoutMs), sizeof(timeoutMs));

        std::string req;
        req.reserve(4096);
        char buf[4096];
        size_t headerEnd = std::string::npos;
        size_t contentLength = 0;

        while (req.size() < 256 * 1024) {
            int n = recv(client, buf, sizeof(buf), 0);
            if (n <= 0) break;
            req.append(buf, static_cast<size_t>(n));
            if (headerEnd == std::string::npos) {
                headerEnd = req.find("\r\n\r\n");
                if (headerEnd != std::string::npos) {
                    std::string headersLower = ToLowerAscii(req.substr(0, headerEnd));
                    size_t clPos = headersLower.find("content-length:");
                    if (clPos != std::string::npos) {
                        size_t valStart = clPos + 15;
                        size_t valEnd = headersLower.find("\r\n", valStart);
                        contentLength = static_cast<size_t>(std::strtoull(
                            headersLower.substr(valStart, valEnd - valStart).c_str(), nullptr, 10
                        ));
                    }
                }
            }
            if (headerEnd != std::string::npos && req.size() >= headerEnd + 4 + contentLength) {
                break;
            }
        }

        if (headerEnd == std::string::npos) {
            closesocket(client);
            continue;
        }

        std::string headerBlock = req.substr(0, headerEnd);
        std::string body = req.substr(headerEnd + 4, contentLength);

        // Parse request line
        size_t firstLineEnd = headerBlock.find("\r\n");
        std::string reqLine = (firstLineEnd == std::string::npos) ? headerBlock : headerBlock.substr(0, firstLineEnd);
        std::istringstream rl(reqLine);
        std::string method, path;
        rl >> method >> path;

        // Parse headers (strictly reject browser Origin header & enforce X-Nanami-Token)
        bool hasOrigin = false;
        std::string providedToken;
        std::istringstream hs(headerBlock);
        std::string hline;
        std::getline(hs, hline); // skip request line
        while (std::getline(hs, hline)) {
            if (!hline.empty() && hline.back() == '\r') hline.pop_back();
            size_t colon = hline.find(':');
            if (colon == std::string::npos) continue;
            std::string k = ToLowerAscii(hline.substr(0, colon));
            std::string v = hline.substr(colon + 1);
            while (!v.empty() && (v.front() == ' ' || v.front() == '\t')) v.erase(v.begin());
            if (k == "origin") hasOrigin = true;
            else if (k == "x-nanami-token") providedToken = v;
        }

        if (hasOrigin || providedToken != m_token) {
            SendHttpResponse(client, 403, "Forbidden", "{\"error\":\"unauthorized\"}");
            closesocket(client);
            continue;
        }

        if (method == "GET" && path == "/windows") {
            SendHttpResponse(client, 200, "OK", BuildWindowsListJson());
            closesocket(client);
            continue;
        }

        auto* cmd = new AgentBridgeCommand();
        cmd->method = method;
        cmd->path = path;
        cmd->body = body;
        cmd->doneEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);

        if (m_onDispatch && cmd->doneEvent) {
            m_onDispatch(cmd);
            DWORD waitRes = WaitForSingleObject(cmd->doneEvent, 12000);
            if (waitRes == WAIT_OBJECT_0) {
                SendHttpResponse(client, 200, "OK", cmd->response.empty() ? "{\"ok\":true}" : cmd->response);
            } else {
                SendHttpResponse(client, 504, "Gateway Timeout", "{\"error\":\"timeout\"}");
            }
            CloseHandle(cmd->doneEvent);
            delete cmd;
        } else {
            if (cmd->doneEvent) CloseHandle(cmd->doneEvent);
            delete cmd;
            SendHttpResponse(client, 500, "Internal Server Error", "{\"error\":\"dispatch_failed\"}");
        }

        closesocket(client);
    }
}
