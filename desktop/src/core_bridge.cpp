#include "core_bridge.h"

#include <windows.h>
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
        m_formatHost = reinterpret_cast<FnFormatHost>(GetProcAddress(mod, "nanami_format_host"));
        m_version = reinterpret_cast<FnVersion>(GetProcAddress(mod, "nanami_core_version"));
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

    // Lightweight fallback if DLL is missing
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
    return { L"https://www.google.com/search?q=" + trimmed, L"Search Google", NavKind::Search };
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
