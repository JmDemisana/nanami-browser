#include "default_browser.h"

#include <shellapi.h>
#include <shlobj.h>
#include <string>

namespace {

bool WriteRegString(HKEY root, const wchar_t* subKey, const wchar_t* valueName, const std::wstring& value) {
    HKEY key = nullptr;
    LONG status = RegCreateKeyExW(
        root,
        subKey,
        0,
        nullptr,
        REG_OPTION_NON_VOLATILE,
        KEY_WRITE,
        nullptr,
        &key,
        nullptr
    );
    if (status != ERROR_SUCCESS) return false;
    DWORD bytes = static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t));
    status = RegSetValueExW(key, valueName, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()), bytes);
    RegCloseKey(key);
    return status == ERROR_SUCCESS;
}

std::wstring GetCurrentExePath() {
    wchar_t buf[MAX_PATH]{};
    DWORD len = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) return {};
    return std::wstring(buf, len);
}

} // namespace

bool RegisterDefaultBrowserHKCU() {
    std::wstring exePath = GetCurrentExePath();
    if (exePath.empty()) return false;

    std::wstring openCmd = L"\"" + exePath + L"\" \"%1\"";
    std::wstring iconLoc = exePath + L",0";

    bool ok = true;

    // URL ProgID
    ok &= WriteRegString(HKEY_CURRENT_USER, L"Software\\Classes\\NanamiBrowserURL", nullptr, L"Nanami Browser URL");
    ok &= WriteRegString(HKEY_CURRENT_USER, L"Software\\Classes\\NanamiBrowserURL", L"URL Protocol", L"");
    ok &= WriteRegString(HKEY_CURRENT_USER, L"Software\\Classes\\NanamiBrowserURL\\DefaultIcon", nullptr, iconLoc);
    ok &= WriteRegString(HKEY_CURRENT_USER, L"Software\\Classes\\NanamiBrowserURL\\shell\\open\\command", nullptr, openCmd);

    // HTML ProgID
    ok &= WriteRegString(HKEY_CURRENT_USER, L"Software\\Classes\\NanamiBrowserHTML", nullptr, L"Nanami Browser HTML Document");
    ok &= WriteRegString(HKEY_CURRENT_USER, L"Software\\Classes\\NanamiBrowserHTML\\DefaultIcon", nullptr, iconLoc);
    ok &= WriteRegString(HKEY_CURRENT_USER, L"Software\\Classes\\NanamiBrowserHTML\\shell\\open\\command", nullptr, openCmd);

    // PDF ProgID
    ok &= WriteRegString(HKEY_CURRENT_USER, L"Software\\Classes\\NanamiBrowserPDF", nullptr, L"Nanami Browser PDF Document");
    ok &= WriteRegString(HKEY_CURRENT_USER, L"Software\\Classes\\NanamiBrowserPDF\\DefaultIcon", nullptr, iconLoc);
    ok &= WriteRegString(HKEY_CURRENT_USER, L"Software\\Classes\\NanamiBrowserPDF\\shell\\open\\command", nullptr, openCmd);

    // Capabilities
    ok &= WriteRegString(HKEY_CURRENT_USER, L"Software\\NanamiBrowser\\Capabilities", L"ApplicationName", L"Nanami Browser");
    ok &= WriteRegString(HKEY_CURRENT_USER, L"Software\\NanamiBrowser\\Capabilities", L"ApplicationDescription", L"Minimal, ultra light personal browser");
    ok &= WriteRegString(HKEY_CURRENT_USER, L"Software\\NanamiBrowser\\Capabilities", L"ApplicationIcon", iconLoc);
    ok &= WriteRegString(HKEY_CURRENT_USER, L"Software\\NanamiBrowser\\Capabilities\\URLAssociations", L"http", L"NanamiBrowserURL");
    ok &= WriteRegString(HKEY_CURRENT_USER, L"Software\\NanamiBrowser\\Capabilities\\URLAssociations", L"https", L"NanamiBrowserURL");
    ok &= WriteRegString(HKEY_CURRENT_USER, L"Software\\NanamiBrowser\\Capabilities\\FileAssociations", L".htm", L"NanamiBrowserHTML");
    ok &= WriteRegString(HKEY_CURRENT_USER, L"Software\\NanamiBrowser\\Capabilities\\FileAssociations", L".html", L"NanamiBrowserHTML");
    ok &= WriteRegString(HKEY_CURRENT_USER, L"Software\\NanamiBrowser\\Capabilities\\FileAssociations", L".shtml", L"NanamiBrowserHTML");
    ok &= WriteRegString(HKEY_CURRENT_USER, L"Software\\NanamiBrowser\\Capabilities\\FileAssociations", L".xhtml", L"NanamiBrowserHTML");
    ok &= WriteRegString(HKEY_CURRENT_USER, L"Software\\NanamiBrowser\\Capabilities\\FileAssociations", L".mht", L"NanamiBrowserHTML");
    ok &= WriteRegString(HKEY_CURRENT_USER, L"Software\\NanamiBrowser\\Capabilities\\FileAssociations", L".mhtml", L"NanamiBrowserHTML");
    ok &= WriteRegString(HKEY_CURRENT_USER, L"Software\\NanamiBrowser\\Capabilities\\FileAssociations", L".svg", L"NanamiBrowserHTML");
    ok &= WriteRegString(HKEY_CURRENT_USER, L"Software\\NanamiBrowser\\Capabilities\\FileAssociations", L".pdf", L"NanamiBrowserPDF");

    // OpenWithProgids so Windows Explorer right-click "Open with" lists Nanami Browser for HTML & PDF
    const wchar_t* htmlExts[] = { L".htm", L".html", L".shtml", L".xhtml", L".mht", L".mhtml", L".svg" };
    for (const wchar_t* ext : htmlExts) {
        ok &= WriteRegString(HKEY_CURRENT_USER, (std::wstring(L"Software\\Classes\\") + ext + L"\\OpenWithProgids").c_str(), L"NanamiBrowserHTML", L"");
    }
    ok &= WriteRegString(HKEY_CURRENT_USER, L"Software\\Classes\\.pdf\\OpenWithProgids", L"NanamiBrowserPDF", L"");

    // Windows 10 StartMenuInternet browser discovery hook
    ok &= WriteRegString(HKEY_CURRENT_USER, L"Software\\Clients\\StartMenuInternet\\NanamiBrowser", nullptr, L"Nanami Browser");
    ok &= WriteRegString(HKEY_CURRENT_USER, L"Software\\Clients\\StartMenuInternet\\NanamiBrowser\\DefaultIcon", nullptr, iconLoc);
    ok &= WriteRegString(HKEY_CURRENT_USER, L"Software\\Clients\\StartMenuInternet\\NanamiBrowser\\shell\\open\\command", nullptr, L"\"" + exePath + L"\"");
    ok &= WriteRegString(HKEY_CURRENT_USER, L"Software\\Clients\\StartMenuInternet\\NanamiBrowser\\Capabilities", L"ApplicationName", L"Nanami Browser");
    ok &= WriteRegString(HKEY_CURRENT_USER, L"Software\\Clients\\StartMenuInternet\\NanamiBrowser\\Capabilities", L"ApplicationDescription", L"Minimal, ultra light personal browser");
    ok &= WriteRegString(HKEY_CURRENT_USER, L"Software\\Clients\\StartMenuInternet\\NanamiBrowser\\Capabilities", L"ApplicationIcon", iconLoc);
    ok &= WriteRegString(HKEY_CURRENT_USER, L"Software\\Clients\\StartMenuInternet\\NanamiBrowser\\Capabilities\\URLAssociations", L"http", L"NanamiBrowserURL");
    ok &= WriteRegString(HKEY_CURRENT_USER, L"Software\\Clients\\StartMenuInternet\\NanamiBrowser\\Capabilities\\URLAssociations", L"https", L"NanamiBrowserURL");
    for (const wchar_t* ext : htmlExts) {
        ok &= WriteRegString(HKEY_CURRENT_USER, L"Software\\Clients\\StartMenuInternet\\NanamiBrowser\\Capabilities\\FileAssociations", ext, L"NanamiBrowserHTML");
    }
    ok &= WriteRegString(HKEY_CURRENT_USER, L"Software\\Clients\\StartMenuInternet\\NanamiBrowser\\Capabilities\\FileAssociations", L".pdf", L"NanamiBrowserPDF");

    // RegisteredApplications entry
    ok &= WriteRegString(HKEY_CURRENT_USER, L"Software\\RegisteredApplications", L"Nanami Browser", L"Software\\NanamiBrowser\\Capabilities");

    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    return ok;
}

void OpenDefaultAppsSettings(HWND owner) {
    RegisterDefaultBrowserHKCU();
    HINSTANCE res = ShellExecuteW(
        owner,
        L"open",
        L"ms-settings:defaultapps?registeredAppUser=Nanami%20Browser",
        nullptr,
        nullptr,
        SW_SHOWNORMAL
    );
    if (reinterpret_cast<INT_PTR>(res) <= 32) {
        ShellExecuteW(owner, L"open", L"ms-settings:defaultapps", nullptr, nullptr, SW_SHOWNORMAL);
    }
}
