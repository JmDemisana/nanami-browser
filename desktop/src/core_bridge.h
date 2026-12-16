#pragma once

#include <string>
#include <string_view>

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

class CoreBridge {
public:
    CoreBridge();
    ~CoreBridge();

    CoreBridge(const CoreBridge&) = delete;
    CoreBridge& operator=(const CoreBridge&) = delete;

    bool IsLoaded() const { return m_module != nullptr; }
    ResolvedNav ResolveInput(std::wstring_view raw) const;
    std::wstring FormatHost(std::wstring_view url) const;
    std::wstring Version() const;

private:
    using FnResolve = int (*)(const char*, char*, size_t, char*, size_t, int*);
    using FnFormatHost = int (*)(const char*, char*, size_t);
    using FnVersion = int (*)(char*, size_t);

    void* m_module = nullptr;
    FnResolve m_resolve = nullptr;
    FnFormatHost m_formatHost = nullptr;
    FnVersion m_version = nullptr;
};

std::string WideToUtf8(std::wstring_view w);
std::wstring Utf8ToWide(std::string_view s);
