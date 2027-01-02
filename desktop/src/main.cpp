#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shlwapi.h>
#include <wincodec.h>

#include <wrl.h>
#include <WebView2.h>
#include <WebView2EnvironmentOptions.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "agent_bridge.h"
#include "anti_adblock_stealth.h"
#include "autofill_script.h"
#include "better_bing.h"
#include "browser_store.h"
#include "context_menu.h"
#include "core_bridge.h"
#include "default_browser.h"
#include "download_ipc.h"
#include "download_manager.h"
#include "downloads_panel.h"
#include "element_mods.h"
#include "error_page.h"
#include "extension_manager.h"
#include "extensions_panel.h"
#include "find_bar.h"
#include "gdi_buffer.h"
#include "history_panel.h"
#include "nav_history_popup.h"
#include "password_panel.h"
#include "prompt_card.h"
#include "resource.h"
#include "scripts_panel.h"
#include "settings_panel.h"
#include "shield_panel.h"
#include "spell_checker.h"
#include "spotlight.h"
#include "start_page.h"
#include "translate_panel.h"
#include "youtube_adblock.h"

namespace {

constexpr wchar_t kMainClassName[] = L"NanamiBrowserMainWindow";
constexpr wchar_t kSpotlightDaemonClassName[] = L"NanamiSpotlightDaemonWindow";
constexpr wchar_t kSpotlightDaemonMutexName[] = L"Local\\NanamiBrowserSpotlightHost";
constexpr int kGlobalSpotlightHotkeyId = 9001;
constexpr UINT WM_APP_TRAY_ICON = WM_APP + 90;
constexpr UINT kTrayCmdOpenSpotlight = 9101;
constexpr UINT kTrayCmdNewWindow = 9102;
constexpr UINT kTrayCmdQuit = 9103;
constexpr UINT WM_APP_DL_TRAY_ICON = WM_APP + 91;
constexpr UINT WM_APP_DL_DAEMON_DONE = WM_APP + 92;
constexpr UINT kDlTrayCmdOpenBrowser = 9201;
constexpr UINT kDlTrayCmdOpenFolder = 9202;
constexpr UINT kDlTrayCmdQuit = 9203;
constexpr UINT_PTR kDownloadDaemonPollTimerId = 4201;

void EnsureSpotlightDaemonRunning();
void StopSpotlightDaemon();
constexpr UINT WM_APP_OPEN_SPOTLIGHT = WM_APP + 1;
constexpr UINT WM_APP_SPAWN_WINDOW = WM_APP + 2;
constexpr UINT WM_APP_FILTERS_READY = WM_APP + 3;
constexpr UINT WM_APP_TRANSLATE_RESULT = WM_APP + 4;
constexpr UINT WM_APP_AGENT_CMD = WM_APP + 5;
constexpr UINT WM_APP_UPDATE_READY = WM_APP + 6;
constexpr UINT WM_APP_HIRES_ICON = WM_APP + 7;
constexpr UINT WM_APP_DOWNLOADS_CHANGED = WM_APP + 8;
constexpr UINT WM_APP_EXT_DOWNLOAD_DONE = WM_APP + 9;
constexpr UINT WM_APP_OPEN_FIND = WM_APP + 10;
constexpr UINT WM_APP_UPDATE_STAGED = WM_APP + 11;
constexpr UINT WM_APP_ASK_DOWNLOAD_SAVE = WM_APP + 12;

struct PendingSaveAsDownload {
    bool isExternalWebView = false;
    bool deferralCompleted = false;
    std::wstring url;
    std::wstring suggestedName;
    std::wstring ua;
    std::wstring cookieHdr;
    std::wstring sourcePage;
    int64_t totalBytes = 0;
    ICoreWebView2DownloadStartingEventArgs* args = nullptr;
    ICoreWebView2DownloadOperation* op = nullptr;
    ICoreWebView2Deferral* deferral = nullptr;

    void CompleteDeferralOnce() {
        if (deferral && !deferralCompleted) {
            deferralCompleted = true;
            deferral->Complete();
        }
    }

    ~PendingSaveAsDownload() {
        CompleteDeferralOnce();
        if (deferral) { deferral->Release(); deferral = nullptr; }
        if (op) { op->Release(); op = nullptr; }
        if (args) { args->Release(); args = nullptr; }
    }
};

std::wstring PromptPickDownloadsFolder(HWND owner, const std::wstring& initialDir) {
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg))) || !dlg) {
        return {};
    }
    DWORD opts = 0;
    if (SUCCEEDED(dlg->GetOptions(&opts))) {
        dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    }
    dlg->SetTitle(L"Choose Downloads folder");
    if (!initialDir.empty()) {
        IShellItem* initItem = nullptr;
        if (SUCCEEDED(SHCreateItemFromParsingName(initialDir.c_str(), nullptr, IID_PPV_ARGS(&initItem))) && initItem) {
            dlg->SetFolder(initItem);
            initItem->Release();
        }
    }
    std::wstring result;
    if (SUCCEEDED(dlg->Show(owner))) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(dlg->GetResult(&item)) && item) {
            PWSTR pathPtr = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &pathPtr)) && pathPtr) {
                result = pathPtr;
                CoTaskMemFree(pathPtr);
            }
            item->Release();
        }
    }
    dlg->Release();
    return result;
}

bool PromptSaveDownloadFilePath(HWND owner, const std::wstring& defaultDir, const std::wstring& suggestedName, std::wstring& outPath) {
    wchar_t fileBuf[MAX_PATH * 2]{};
    std::wstring safeName = suggestedName.empty() ? L"download.bin" : suggestedName;
    for (auto& ch : safeName) {
        if (ch == L'<' || ch == L'>' || ch == L':' || ch == L'"' || ch == L'/' || ch == L'\\' || ch == L'|' || ch == L'?' || ch == L'*') {
            ch = L'_';
        }
    }
    wcsncpy_s(fileBuf, safeName.c_str(), _TRUNCATE);

    std::wstring defExt;
    size_t dotPos = safeName.rfind(L'.');
    if (dotPos != std::wstring::npos && dotPos + 1 < safeName.size() && safeName.size() - dotPos <= 10) {
        defExt = safeName.substr(dotPos + 1);
    }

    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = L"All Files (*.*)\0*.*\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = static_cast<DWORD>(std::size(fileBuf));
    ofn.lpstrInitialDir = defaultDir.empty() ? nullptr : defaultDir.c_str();
    ofn.lpstrDefExt = defExt.empty() ? nullptr : defExt.c_str();
    ofn.lpstrTitle = L"Save download as";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
    if (!GetSaveFileNameW(&ofn)) return false;
    outPath = fileBuf;
    return !outPath.empty();
}

void ShowWebView2MissingDialog(HWND owner) {
    constexpr int kBtnInstallWebView = 1001;
    constexpr int kBtnDownloadEngine = 1002;
    const wchar_t* title = L"Nanami Browser — WebView2 Not Available";
    const wchar_t* heading = L"Could not find or access this device's WebView";
    const wchar_t* body =
        L"Nanami Browser could not find or does not have access to Microsoft Edge WebView2 on this device.\n\n"
        L"You can install Microsoft Edge WebView2 from Microsoft, or download Nanami Browser (with Engine), which includes a lightweight Chromium engine.\n\n"
        L"Recommended: Unless you need the bundled engine, we recommend using the built-in WebView version to keep the browser lighter and consume fewer resources.";

    using FnTaskDialogIndirect = HRESULT(WINAPI*)(const TASKDIALOGCONFIG*, int*, int*, BOOL*);
    HMODULE hComCtl = LoadLibraryW(L"comctl32.dll");
    auto fnTd = hComCtl ? reinterpret_cast<FnTaskDialogIndirect>(GetProcAddress(hComCtl, "TaskDialogIndirect")) : nullptr;
    if (fnTd) {
        TASKDIALOG_BUTTON buttons[2]{};
        buttons[0].nButtonID = kBtnInstallWebView;
        buttons[0].pszButtonText = L"Install Microsoft Edge WebView2 (Recommended)\nKeep Nanami Browser lighter with less RAM and disk usage";
        buttons[1].nButtonID = kBtnDownloadEngine;
        buttons[1].pszButtonText = L"Download Nanami Browser (with Engine)\nStandalone version with a bundled lightweight Chromium engine";

        TASKDIALOGCONFIG cfg{};
        cfg.cbSize = sizeof(cfg);
        cfg.hwndParent = owner;
        cfg.dwFlags = TDF_USE_COMMAND_LINKS | TDF_ALLOW_DIALOG_CANCELLATION;
        cfg.dwCommonButtons = TDCBF_CLOSE_BUTTON;
        cfg.pszWindowTitle = title;
        cfg.pszMainIcon = TD_WARNING_ICON;
        cfg.pszMainInstruction = heading;
        cfg.pszContent = body;
        cfg.cButtons = 2;
        cfg.pButtons = buttons;
        cfg.nDefaultButton = kBtnInstallWebView;

        int clicked = 0;
        if (SUCCEEDED(fnTd(&cfg, &clicked, nullptr, nullptr))) {
            if (clicked == kBtnInstallWebView) {
                ShellExecuteW(owner, L"open", L"https://go.microsoft.com/fwlink/p/?LinkId=2124703", nullptr, nullptr, SW_SHOWNORMAL);
            } else if (clicked == kBtnDownloadEngine) {
                ShellExecuteW(owner, L"open", L"https://github.com/JmDemisana/nanami-browser/releases", nullptr, nullptr, SW_SHOWNORMAL);
            }
            if (hComCtl) FreeLibrary(hComCtl);
            return;
        }
    }
    if (hComCtl) FreeLibrary(hComCtl);

    int res = MessageBoxW(
        owner,
        (std::wstring(body) + L"\n\nClick Yes to install Microsoft Edge WebView2, No to open the Nanami Browser (with Engine) download page, or Cancel to close.").c_str(),
        title,
        MB_YESNOCANCEL | MB_ICONWARNING
    );
    if (res == IDYES) {
        ShellExecuteW(owner, L"open", L"https://go.microsoft.com/fwlink/p/?LinkId=2124703", nullptr, nullptr, SW_SHOWNORMAL);
    } else if (res == IDNO) {
        ShellExecuteW(owner, L"open", L"https://github.com/JmDemisana/nanami-browser/releases", nullptr, nullptr, SW_SHOWNORMAL);
    }
}

struct UpdateStageResult {
    bool ok = false;
    std::wstring label;
};
constexpr UINT_PTR kNavLongPressTimerId = 4101;
constexpr UINT_PTR kLoadingAnimTimerId = 4102;
constexpr UINT_PTR kWinNotifCleanupTimerId = 4103;
constexpr UINT kWinNotifTrayId = 9201;

struct ExtDownloadPayload {
    bool ok = false;
    std::wstring storeId;
    std::wstring folderPath;
    std::wstring error;
};

struct TranslateBatchResult {
    int batchId = 0;
    uint64_t generation = 0;
    std::wstring translated;
};

bool IsChromeWebStoreUrl(const std::wstring& url) {
    std::wstring low = url;
    for (auto& ch : low) ch = static_cast<wchar_t>(towlower(ch));
    return low.rfind(L"https://chromewebstore.google.com/", 0) == 0 ||
           low == L"https://chromewebstore.google.com" ||
           low.rfind(L"https://chrome.google.com/webstore", 0) == 0;
}

bool IsUnsafeExternalScheme(const std::wstring& scheme) {
    if (scheme.empty()) return true;
    static const wchar_t* kUnsafe[] = {
        L"javascript", L"vbscript", L"file", L"about", L"data", L"blob",
        L"ms-msdt", L"search-ms", L"search", L"shell", L"mhtml", L"its",
        L"ms-appinstaller", L"ms-word", L"ms-excel", L"ms-powerpoint",
        L"ms-officecmd", L"ms-access", L"ms-visio", L"ms-publisher",
        L"ms-project", L"ms-cxh", L"ms-windows-store-pdp"
    };
    for (const wchar_t* s : kUnsafe) {
        if (scheme == s) return true;
    }
    return false;
}

struct HiResIconPayload {
    std::wstring pageUrl;
    std::string bytes;
};

constexpr COLORREF kRailBg = RGB(0x14, 0x15, 0x19);
constexpr COLORREF kRailDivider = RGB(0x23, 0x25, 0x2D);
constexpr COLORREF kHoverPill = RGB(0x24, 0x27, 0x31);
constexpr COLORREF kAccentPill = RGB(0x1D, 0x2D, 0x47);
constexpr COLORREF kAccentHover = RGB(0x25, 0x3A, 0x5E);
constexpr COLORREF kAccentFg = RGB(0x4D, 0x9A, 0xFF);
constexpr COLORREF kIconNormal = RGB(0xE2, 0xE5, 0xEE);
constexpr COLORREF kIconMuted = RGB(0x52, 0x57, 0x66);
constexpr COLORREF kIconSubtle = RGB(0x88, 0x8F, 0xA3);

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif

template <typename TInterface, typename TArg1, typename TArg2, typename Fn>
class WebViewCallback final : public TInterface {
public:
    explicit WebViewCallback(Fn fn) : m_fn(std::move(fn)) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == IID_IUnknown || riid == __uuidof(TInterface)) {
            *ppv = static_cast<TInterface*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }

    ULONG STDMETHODCALLTYPE AddRef() override {
        return static_cast<ULONG>(++m_refCount);
    }

    ULONG STDMETHODCALLTYPE Release() override {
        ULONG count = static_cast<ULONG>(--m_refCount);
        if (count == 0) delete this;
        return count;
    }

    HRESULT STDMETHODCALLTYPE Invoke(TArg1 arg1, TArg2 arg2) override {
        return m_fn(arg1, arg2);
    }

private:
    std::atomic<long> m_refCount{ 1 };
    Fn m_fn;
};

template <typename TInterface, typename TArg1, typename TArg2, typename Fn>
TInterface* MakeCallback(Fn fn) {
    return new WebViewCallback<TInterface, TArg1, TArg2, Fn>(std::move(fn));
}

template <typename TInterface, typename TArg1, typename Fn>
class WebViewCallback1 final : public TInterface {
public:
    explicit WebViewCallback1(Fn fn) : m_fn(std::move(fn)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == IID_IUnknown || riid == __uuidof(TInterface)) {
            *ppv = static_cast<TInterface*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return static_cast<ULONG>(++m_refCount); }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG count = static_cast<ULONG>(--m_refCount);
        if (count == 0) delete this;
        return count;
    }
    HRESULT STDMETHODCALLTYPE Invoke(TArg1 arg1) override { return m_fn(arg1); }
private:
    std::atomic<long> m_refCount{ 1 };
    Fn m_fn;
};

template <typename TInterface, typename TArg1, typename Fn>
TInterface* MakeCallback1(Fn fn) {
    return new WebViewCallback1<TInterface, TArg1, Fn>(std::move(fn));
}

HFONT CreateFluentFont(int pixelHeight) {
    return NanamiCreateIconFont(pixelHeight);
}

enum class RailAction {
    None = -1,
    Brand = 0,
    Address = 1,
    Back = 2,
    Forward = 3,
    Reload = 4,
    Find = 13,
    Downloads = 5,
    Translate = 6,
    Scripts = 7,
    Extensions = 8,
    Passwords = 9,
    Shield = 10,
    HistoryDevices = 11,
    Settings = 12
};

struct RailItem {
    RailAction action;
    const wchar_t* glyph;
    const wchar_t* tooltip;
    RECT rect{};
};

DWORD SpawnNewBrowserWindow(const std::wstring& url) {
    wchar_t exePath[MAX_PATH]{};
    DWORD len = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) return 0;

    std::wstring cmd = L"\"";
    cmd.append(exePath, len);
    cmd.push_back(L'"');
    if (!url.empty()) {
        std::wstring cleanUrl;
        cleanUrl.reserve(url.size());
        for (wchar_t ch : url) {
            if (ch == L'"' || ch == L'\r' || ch == L'\n') continue;
            cleanUrl.push_back(ch);
        }
        if (!cleanUrl.empty()) {
            cmd.append(L" \"");
            cmd.append(cleanUrl);
            cmd.push_back(L'"');
        }
    }

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::vector<wchar_t> mutableCmd(cmd.begin(), cmd.end());
    mutableCmd.push_back(L'\0');
    if (CreateProcessW(nullptr, mutableCmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        DWORD pid = pi.dwProcessId;
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        return pid;
    }
    return 0;
}

std::wstring GetProfileDataFolder() {
    return GetAppDataRoot() + L"\\Profile";
}

std::wstring GetComputerDisplayName() {
    wchar_t buf[128]{};
    DWORD len = 128;
    if (GetComputerNameW(buf, &len) && len > 0) {
        return std::wstring(buf, len);
    }
    return L"Windows PC";
}

int MapCdpResourceType(const std::wstring& type) {
    if (type == L"Document") return 1;
    if (type == L"Script") return 2;
    if (type == L"Image") return 3;
    if (type == L"Stylesheet") return 4;
    if (type == L"XHR" || type == L"Fetch" || type == L"Ping" || type == L"EventSource") return 5;
    if (type == L"SubFrame") return 6;
    if (type == L"Media") return 7;
    return 0;
}

std::wstring ExtractJsonFieldW(const std::wstring& json, const std::wstring& key, size_t startPos = 0) {
    std::wstring needle = L"\"" + key + L"\"";
    size_t pos = json.find(needle, startPos);
    if (pos == std::wstring::npos) return {};
    size_t colon = json.find(L':', pos + needle.size());
    if (colon == std::wstring::npos) return {};
    size_t q1 = json.find(L'"', colon + 1);
    if (q1 == std::wstring::npos) return {};
    std::wstring out;
    for (size_t i = q1 + 1; i < json.size(); ++i) {
        wchar_t c = json[i];
        if (c == L'"') break;
        if (c == L'\\' && i + 1 < json.size()) {
            out.push_back(json[++i]);
        } else {
            out.push_back(c);
        }
    }
    return out;
}

std::wstring PermissionKindLabel(COREWEBVIEW2_PERMISSION_KIND kind) {
    switch (kind) {
        case COREWEBVIEW2_PERMISSION_KIND_MICROPHONE: return L"use your microphone";
        case COREWEBVIEW2_PERMISSION_KIND_CAMERA: return L"use your camera";
        case COREWEBVIEW2_PERMISSION_KIND_GEOLOCATION: return L"know your location";
        case COREWEBVIEW2_PERMISSION_KIND_NOTIFICATIONS: return L"show notifications";
        case COREWEBVIEW2_PERMISSION_KIND_CLIPBOARD_READ: return L"read your clipboard";
        case COREWEBVIEW2_PERMISSION_KIND_FILE_READ_WRITE: return L"read and edit files";
        default: return L"access a device permission";
    }
}

std::string JsonEscapeUtf8(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 16);
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c >= 0x20) out.push_back(static_cast<char>(c));
                break;
        }
    }
    return out;
}

std::string TrimUtf8(std::string s) {
    auto isWs = [](unsigned char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    while (!s.empty() && isWs(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
    while (!s.empty() && isWs(static_cast<unsigned char>(s.back()))) s.pop_back();
    return s;
}

std::string UrlDecodeQueryUtf8(std::string_view in) {
    std::string out;
    out.reserve(in.size());
    auto hexVal = [](char ch) -> int {
        if (ch >= '0' && ch <= '9') return ch - '0';
        if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
        if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
        return -1;
    };
    for (size_t i = 0; i < in.size(); ++i) {
        if (in[i] == '+') {
            out.push_back(' ');
        } else if (in[i] == '%' && i + 2 < in.size()) {
            int hi = hexVal(in[i + 1]);
            int lo = hexVal(in[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out.push_back(static_cast<char>((hi << 4) | lo));
                i += 2;
                continue;
            }
            out.push_back(in[i]);
        } else {
            out.push_back(in[i]);
        }
    }
    return out;
}

std::string GetQueryParamUtf8(const std::string& query, const std::string& key) {
    size_t pos = 0;
    while (pos < query.size()) {
        size_t amp = query.find('&', pos);
        size_t end = (amp == std::string::npos) ? query.size() : amp;
        std::string_view pair(query.data() + pos, end - pos);
        size_t eq = pair.find('=');
        std::string_view k = (eq == std::string_view::npos) ? pair : pair.substr(0, eq);
        if (UrlDecodeQueryUtf8(k) == key) {
            return (eq == std::string_view::npos) ? std::string() : UrlDecodeQueryUtf8(pair.substr(eq + 1));
        }
        if (amp == std::string::npos) break;
        pos = amp + 1;
    }
    return {};
}

bool ContainsCaseInsensitiveW(const std::wstring& hay, const std::wstring& needle) {
    if (needle.empty()) return true;
    std::wstring h = hay;
    std::wstring n = needle;
    for (auto& ch : h) ch = static_cast<wchar_t>(towlower(ch));
    for (auto& ch : n) ch = static_cast<wchar_t>(towlower(ch));
    return h.find(n) != std::wstring::npos;
}

std::string FormatJsonDouble(double v) {
    if (!std::isfinite(v)) return "0";
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2) << v;
    return oss.str();
}

const char* DownloadStatusLabel(DownloadStatus s) {
    switch (s) {
        case DownloadStatus::Connecting: return "connecting";
        case DownloadStatus::Downloading: return "downloading";
        case DownloadStatus::Paused: return "paused";
        case DownloadStatus::Completed: return "completed";
        case DownloadStatus::Failed: return "failed";
        case DownloadStatus::Canceled: return "canceled";
        default: return "unknown";
    }
}

void AppendUtf8CodePoint(std::string& out, unsigned int cp) {
    if (cp <= 0x7F) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

bool ParseJsonStringAt(const std::string& json, size_t pos, std::string& out, size_t& nextPos) {
    if (pos >= json.size() || json[pos] != '"') return false;
    out.clear();
    size_t i = pos + 1;
    while (i < json.size()) {
        char c = json[i++];
        if (c == '"') {
            nextPos = i;
            return true;
        }
        if (c == '\\' && i < json.size()) {
            char esc = json[i++];
            switch (esc) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u':
                    if (i + 4 <= json.size()) {
                        unsigned int cp = 0;
                        bool okHex = true;
                        for (int k = 0; k < 4; ++k) {
                            char h = json[i + k];
                            unsigned int d = 0;
                            if (h >= '0' && h <= '9') d = static_cast<unsigned int>(h - '0');
                            else if (h >= 'a' && h <= 'f') d = static_cast<unsigned int>(h - 'a' + 10);
                            else if (h >= 'A' && h <= 'F') d = static_cast<unsigned int>(h - 'A' + 10);
                            else { okHex = false; break; }
                            cp = (cp << 4) | d;
                        }
                        if (okHex) {
                            AppendUtf8CodePoint(out, cp);
                            i += 4;
                        }
                    }
                    break;
                default: out.push_back(esc); break;
            }
        } else {
            out.push_back(c);
        }
    }
    return false;
}

size_t SkipJsonValueAt(const std::string& json, size_t pos) {
    auto skipWs = [&](size_t& idx) {
        while (idx < json.size() && (json[idx] == ' ' || json[idx] == '\t' || json[idx] == '\r' || json[idx] == '\n')) ++idx;
    };
    skipWs(pos);
    if (pos >= json.size()) return json.size();
    char c = json[pos];
    if (c == '"') {
        std::string dummy;
        size_t nextPos = json.size();
        return ParseJsonStringAt(json, pos, dummy, nextPos) ? nextPos : json.size();
    }
    if (c == '{' || c == '[') {
        int depth = 0;
        size_t i = pos;
        while (i < json.size()) {
            if (json[i] == '"') {
                std::string dummy;
                size_t nextPos = json.size();
                if (!ParseJsonStringAt(json, i, dummy, nextPos)) return json.size();
                i = nextPos;
                continue;
            }
            if (json[i] == '{' || json[i] == '[') ++depth;
            else if (json[i] == '}' || json[i] == ']') {
                --depth;
                if (depth == 0) return i + 1;
            }
            ++i;
        }
        return json.size();
    }
    size_t i = pos;
    while (i < json.size() && json[i] != ',' && json[i] != '}' && json[i] != ']' &&
           json[i] != ' ' && json[i] != '\t' && json[i] != '\r' && json[i] != '\n') {
        ++i;
    }
    return i;
}

size_t FindTopLevelJsonValuePos(const std::string& json, const std::string& key) {
    auto skipWs = [&](size_t& idx) {
        while (idx < json.size() && (json[idx] == ' ' || json[idx] == '\t' || json[idx] == '\r' || json[idx] == '\n')) ++idx;
    };
    size_t i = 0;
    skipWs(i);
    if (i >= json.size() || json[i] != '{') return std::string::npos;
    ++i;
    while (i < json.size()) {
        skipWs(i);
        if (i >= json.size() || json[i] == '}') return std::string::npos;
        if (json[i] == ',') { ++i; continue; }
        if (json[i] != '"') return std::string::npos;
        std::string curKey;
        size_t afterKey = 0;
        if (!ParseJsonStringAt(json, i, curKey, afterKey)) return std::string::npos;
        i = afterKey;
        skipWs(i);
        if (i >= json.size() || json[i] != ':') return std::string::npos;
        ++i;
        skipWs(i);
        if (curKey == key) return i;
        i = SkipJsonValueAt(json, i);
    }
    return std::string::npos;
}

bool TryJsonString(const std::string& json, const std::string& key, std::string& out) {
    size_t pos = FindTopLevelJsonValuePos(json, key);
    if (pos == std::string::npos || pos >= json.size() || json[pos] != '"') return false;
    size_t nextPos = 0;
    return ParseJsonStringAt(json, pos, out, nextPos);
}

bool TryJsonBool(const std::string& json, const std::string& key, bool& out) {
    size_t pos = FindTopLevelJsonValuePos(json, key);
    if (pos == std::string::npos) return false;
    auto isDelim = [&](size_t idx) {
        if (idx >= json.size()) return true;
        char c = json[idx];
        return c == ',' || c == '}' || c == ']' || c == ' ' || c == '\t' || c == '\r' || c == '\n';
    };
    if (json.compare(pos, 4, "true") == 0 && isDelim(pos + 4)) {
        out = true;
        return true;
    }
    if (json.compare(pos, 5, "false") == 0 && isDelim(pos + 5)) {
        out = false;
        return true;
    }
    return false;
}

bool TryJsonInt(const std::string& json, const std::string& key, int& out) {
    size_t pos = FindTopLevelJsonValuePos(json, key);
    if (pos == std::string::npos || pos >= json.size()) return false;
    const char* start = json.c_str() + pos;
    char* end = nullptr;
    long val = std::strtol(start, &end, 10);
    if (!end || end == start) return false;
    out = static_cast<int>(val);
    return true;
}

bool TryJsonDouble(const std::string& json, const std::string& key, double& out) {
    size_t pos = FindTopLevelJsonValuePos(json, key);
    if (pos == std::string::npos || pos >= json.size()) return false;
    const char* start = json.c_str() + pos;
    char* end = nullptr;
    double val = std::strtod(start, &end);
    if (!end || end == start || !std::isfinite(val)) return false;
    out = val;
    return true;
}

std::wstring EscapeJsString(const std::wstring& s) {
    std::wstring out;
    out.reserve(s.size() + 32);
    for (wchar_t ch : s) {
        switch (ch) {
            case L'\\': out += L"\\\\"; break;
            case L'\'': out += L"\\'"; break;
            case L'\n': out += L"\\n"; break;
            case L'\r': break;
            default: out.push_back(ch); break;
        }
    }
    return out;
}

HICON CreateHIconFromWicFrame(IWICImagingFactory* factory, IWICBitmapFrameDecode* frame, UINT size) {
    if (!factory || !frame || size == 0) return nullptr;

    IWICBitmapScaler* scaler = nullptr;
    IWICFormatConverter* converter = nullptr;
    HICON result = nullptr;

    if (SUCCEEDED(factory->CreateBitmapScaler(&scaler)) &&
        SUCCEEDED(scaler->Initialize(frame, size, size, WICBitmapInterpolationModeHighQualityCubic)) &&
        SUCCEEDED(factory->CreateFormatConverter(&converter)) &&
        SUCCEEDED(converter->Initialize(
            scaler,
            GUID_WICPixelFormat32bppBGRA,
            WICBitmapDitherTypeNone,
            nullptr,
            0.0,
            WICBitmapPaletteTypeCustom
        ))) {
        BITMAPV5HEADER bi{};
        bi.bV5Size = sizeof(bi);
        bi.bV5Width = static_cast<LONG>(size);
        bi.bV5Height = -static_cast<LONG>(size);
        bi.bV5Planes = 1;
        bi.bV5BitCount = 32;
        bi.bV5Compression = BI_BITFIELDS;
        bi.bV5RedMask = 0x00FF0000;
        bi.bV5GreenMask = 0x0000FF00;
        bi.bV5BlueMask = 0x000000FF;
        bi.bV5AlphaMask = 0xFF000000;

        void* bits = nullptr;
        HDC screenDc = GetDC(nullptr);
        HBITMAP hbmColor = CreateDIBSection(
            screenDc, reinterpret_cast<BITMAPINFO*>(&bi), DIB_RGB_COLORS, &bits, nullptr, 0
        );
        ReleaseDC(nullptr, screenDc);

        if (hbmColor && bits) {
            UINT stride = size * 4;
            if (SUCCEEDED(converter->CopyPixels(nullptr, stride, stride * size, static_cast<BYTE*>(bits)))) {
                HBITMAP hbmMask = CreateBitmap(static_cast<int>(size), static_cast<int>(size), 1, 1, nullptr);
                if (hbmMask) {
                    ICONINFO ii{};
                    ii.fIcon = TRUE;
                    ii.hbmMask = hbmMask;
                    ii.hbmColor = hbmColor;
                    result = CreateIconIndirect(&ii);
                    DeleteObject(hbmMask);
                }
            }
            DeleteObject(hbmColor);
        }
    }

    if (converter) converter->Release();
    if (scaler) scaler->Release();
    return result;
}

class BrowserWindow {
public:
    BrowserWindow(HINSTANCE hInstance, std::wstring initialUrl)
        : m_hInstance(hInstance), m_initialUrl(std::move(initialUrl)) {}

    ~BrowserWindow() {
        FreePaintResources();
        ClearDynamicIcons();
        if (m_defaultBigIcon) DestroyIcon(m_defaultBigIcon);
        if (m_defaultSmallIcon) DestroyIcon(m_defaultSmallIcon);
        if (m_wicFactory) m_wicFactory->Release();
        if (m_fetchPausedReceiver) m_fetchPausedReceiver->Release();
        if (m_webview18) m_webview18->Release();
        if (m_webview15) m_webview15->Release();
        if (m_webview11) m_webview11->Release();
        if (m_webview4) m_webview4->Release();
        if (m_webview2) m_webview2->Release();
        if (m_webview) m_webview->Release();
        if (m_controller) {
            m_controller->Close();
            m_controller->Release();
        }
        if (m_env) m_env->Release();
    }

    bool Create() {
        m_devicePresetIndex = LoadDevicePresetIndex();
        m_browserPresetIndex = LoadBrowserPresetIndex();
        m_lanSyncEnabled = LoadLanSyncEnabled();
        m_agentBridgeEnabled = LoadAgentBridgeEnabled();
        m_youtubeAdblockEnabled = LoadYouTubeAdblockEnabled();
        m_antiAdblockStealthEnabled = LoadAntiAdblockStealthEnabled();
        m_skipTimersEnabled = LoadSkipTimersEnabled();
        m_alwaysFocusEnabled = LoadAlwaysFocusEnabled();
        m_globalSpotlightEnabled = LoadGlobalSpotlightEnabled();
        m_adaptiveSiteSearchEnabled = LoadAdaptiveSiteSearchEnabled();
        m_translateTargetLang = LoadTranslateTargetLang();
        m_sidebarOnRight = LoadSidebarOnRight();
        m_useOsAutofill = LoadOsAutofillEnabled();
        LoadPausedDomainsIntoCore(m_core);
        ApplyActiveSearchEngine();

        m_core.SyncSetEnabled(m_lanSyncEnabled);
        m_core.SyncStart(GetComputerDisplayName(), L"Windows");

        m_defaultBigIcon = static_cast<HICON>(LoadImageW(
            m_hInstance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, 48, 48, LR_DEFAULTCOLOR
        ));
        m_defaultSmallIcon = static_cast<HICON>(LoadImageW(
            m_hInstance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR
        ));
        CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&m_wicFactory));

        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = BrowserWindow::WndProc;
        wc.hInstance = m_hInstance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = m_defaultBigIcon ? m_defaultBigIcon : LoadIconW(nullptr, IDI_APPLICATION);
        wc.hIconSm = m_defaultSmallIcon ? m_defaultSmallIcon : wc.hIcon;
        wc.lpszClassName = kMainClassName;
        RegisterClassExW(&wc);

        SavedWindowState winState = LoadWindowState();
        int winX = winState.valid ? winState.left : CW_USEDEFAULT;
        int winY = winState.valid ? winState.top : CW_USEDEFAULT;
        int winW = winState.valid ? winState.width : 1240;
        int winH = winState.valid ? winState.height : 820;

        m_hwnd = CreateWindowExW(
            0,
            kMainClassName,
            L"Nanami Browser",
            WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
            winX, winY, winW, winH,
            nullptr, nullptr, m_hInstance, this
        );
        if (!m_hwnd) return false;

        m_dpi = GetDpiForWindow(m_hwnd);
        if (m_dpi == 0) m_dpi = 96;

        BOOL darkTitleBar = TRUE;
        if (FAILED(DwmSetWindowAttribute(m_hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &darkTitleBar, sizeof(darkTitleBar)))) {
            // Fallback for Windows 10 1809-1909 (pre-20H1 dark title bar attribute)
            DwmSetWindowAttribute(m_hwnd, 19, &darkTitleBar, sizeof(darkTitleBar));
        }

        RebuildPaintResources();
        CreateTooltipControl();

        m_spotlight = std::make_unique<SpotlightWindow>(
            m_core,
            [this](const std::wstring& rawInput, bool openInNewWindow) {
                HandleSpotlightSubmit(rawInput, openInNewWindow);
            },
            [this]() { FocusWebView(); },
            [this](const std::wstring& url) {
                if (!url.empty()) CopyTextToClipboard(url);
            }
        );
        m_spotlight->Create(m_hInstance, m_hwnd);

        m_settings = std::make_unique<SettingsPanel>(
            [this](SettingsItemId item) {
                if (item == SettingsItemId::SetDefaultBrowser) {
                    OpenDefaultAppsSettings(m_hwnd);
                } else if (item == SettingsItemId::ToggleMobileSite) {
                    ToggleMobileSiteMode();
                } else if (item == SettingsItemId::CycleDeviceUa) {
                    CycleDevicePreset();
                } else if (item == SettingsItemId::CycleBrowserAs) {
                    CycleBrowserPreset();
                } else if (item == SettingsItemId::ToggleSidebarSide) {
                    ToggleSidebarSide();
                } else if (item == SettingsItemId::ToggleAlwaysFocus) {
                    ToggleAlwaysFocus();
                } else if (item == SettingsItemId::ToggleGlobalSpotlight) {
                    ToggleGlobalSpotlight();
                } else if (item == SettingsItemId::ToggleAdaptiveSiteSearch) {
                    ToggleAdaptiveSiteSearch();
                } else if (item == SettingsItemId::ToggleAgentBridge) {
                    ToggleAgentBridge();
                } else if (item == SettingsItemId::CheckUpdates) {
                    StartUpdateCheck(false);
                } else if (item == SettingsItemId::InstallRotator) {
                    StartUpdateCheck(true);
                } else if (item == SettingsItemId::OpenSitePermissions) {
                    RefreshSitePermissions();
                } else if (item == SettingsItemId::OpenMicrosoftReferral) {
                    if (m_settings && m_settings->IsVisible()) m_settings->Hide();
                    NavigateTo(L"https://rewards.bing.com/welcome?rh=7GJ-rluSLLA&ref=rafsrchae");
                } else if (item == SettingsItemId::NewWindow) {
                    SpawnNewBrowserWindow(L"");
                }
            },
            [this]() { ApplyActiveSearchEngine(); },
            [this](const std::wstring& id, const std::wstring& name) {
                if (!m_prompt) {
                    DeleteCustomSearchEngine(id);
                    ApplyActiveSearchEngine();
                    return;
                }
                std::wstring label = name.empty() ? id : name;
                m_prompt->Show(
                    RailWidth(),
                    L"Delete search engine?",
                    L"Remove \"" + label + L"\" from your search engines?",
                    L"Delete",
                    L"Cancel",
                    [this, id](bool confirmed) {
                        if (confirmed) {
                            DeleteCustomSearchEngine(id);
                            ApplyActiveSearchEngine();
                        }
                        FocusWebView();
                    },
                    true
                );
            },
            [this]() { FocusWebView(); }
        );
        m_settings->Create(m_hInstance, m_hwnd);
        m_settings->SetPermissionChangeCallback([this](const SitePermissionEntry& entry, int newState) {
            UpdateSitePermissionState(entry, newState);
        });

        m_shield = std::make_unique<ShieldPanel>(
            [this]() { ToggleShieldForCurrentSite(); },
            [this]() { ToggleYouTubeAdblock(); },
            [this]() { ToggleAntiAdblockStealth(); },
            [this]() { ToggleSkipTimers(); },
            [this]() { StartFilterListUpdate(); },
            [this]() { FocusWebView(); }
        );
        m_shield->Create(m_hInstance, m_hwnd);

        m_translate = std::make_unique<TranslatePanel>(
            [this](bool enable) { SetPageTranslateEnabled(enable); },
            [this](const std::wstring& langCode) {
                m_translateTargetLang = langCode;
                SaveTranslateTargetLang(langCode);
                if (m_isTranslated) {
                    SetPageTranslateEnabled(false);
                }
                SetPageTranslateEnabled(true);
            },
            [this](bool autoSite) {
                if (m_isStartPage || m_currentUrl.empty()) return;
                std::wstring host = m_core.FormatHost(m_currentUrl);
                if (host.empty()) return;
                SetAutoTranslateSite(host, autoSite);
                if (autoSite && !m_isTranslated) {
                    SetPageTranslateEnabled(true);
                }
                if (m_translate) {
                    m_translate->UpdateState(host, m_isTranslated, m_translateTargetLang, autoSite);
                }
            },
            [this]() { FocusWebView(); }
        );
        m_translate->Create(m_hInstance, m_hwnd);

        m_findBar = std::make_unique<FindBar>(
            [this](const std::wstring& q) { RunFindInPage(q); },
            [this](bool forward) { StepFindInPage(forward); },
            [this]() {
                ClearFindInPage();
                InvalidateRailOnly();
                FocusWebView();
            }
        );
        m_findBar->Create(m_hInstance, m_hwnd);

        m_history = std::make_unique<HistoryPanel>(
            [this](const std::wstring& url, bool newWin) {
                if (newWin) SpawnNewBrowserWindow(url);
                else NavigateTo(url);
            },
            [this]() {
                if (m_history && m_history->IsVisible()) m_history->Hide();
                if (!m_prompt) {
                    ClearHistoryEntries();
                    return;
                }
                m_prompt->Show(
                    RailWidth(),
                    L"Clear browsing history?",
                    L"Remove all saved browsing history on this PC?",
                    L"Clear all",
                    L"Cancel",
                    [this](bool confirmed) {
                        if (confirmed) ClearHistoryEntries();
                        FocusWebView();
                    },
                    true
                );
            },
            [this](bool enabled) {
                m_lanSyncEnabled = enabled;
                SaveLanSyncEnabled(enabled);
                m_core.SyncSetEnabled(enabled);
                if (enabled && !m_isStartPage && !m_currentUrl.empty()) {
                    m_core.SyncAnnounce(m_currentUrl, m_currentTitle);
                }
            },
            [this]() { FocusWebView(); }
        );
        m_history->Create(m_hInstance, m_hwnd);

        m_passwords = std::make_unique<PasswordPanel>(
            m_core,
            [this](const SavedCredential& cred, bool copyOnly) {
                HandleCredentialAction(cred, copyOnly);
            },
            [this]() { PromptImportPasswordsCsv(); },
            [this]() { PromptExportPasswordsCsv(); },
            [this]() { PushAutofillAccountsForCurrentPage(); },
            [this](bool useOsAutofill) {
                m_useOsAutofill = useOsAutofill;
                SaveOsAutofillEnabled(useOsAutofill);
                ApplyAutofillSettingsToWebView();
                RegisterAutofillInitScript();
                PushAutofillAccountsForCurrentPage();
                if (useOsAutofill && m_webview && !m_isStartPage && !m_isShowingErrorPage) {
                    auto* cb = MakeCallback<ICoreWebView2ExecuteScriptCompletedHandler, HRESULT, LPCWSTR>(
                        [this](HRESULT hr, LPCWSTR res) -> HRESULT {
                            if (SUCCEEDED(hr) && res && std::wstring(res).find(L"1") != std::wstring::npos && m_webview) {
                                m_webview->Reload();
                            }
                            return S_OK;
                        });
                    m_webview->ExecuteScript(
                        L"(window.__nanamiAutofill && window.__nanamiAutofill.wasConditionalBlocked && window.__nanamiAutofill.wasConditionalBlocked()) ? '1' : '0'",
                        cb
                    );
                    cb->Release();
                }
            },
            [this]() { FocusWebView(); }
        );
        m_passwords->Create(m_hInstance, m_hwnd);

        m_scripts = std::make_unique<ScriptsPanel>(
            [this](const std::wstring& id, bool newEnabled) {
                HandleScriptToggle(id, newEnabled);
            },
            [this](const std::wstring& id, const std::wstring& newCode) {
                if (SaveUserScriptContent(id, newCode)) {
                    RefreshScriptsAndReinject(false);
                }
            },
            [this](const std::wstring& id) {
                if (m_scripts && m_scripts->IsVisible()) m_scripts->Hide();
                if (!m_prompt) {
                    if (DeleteUserScript(id)) RefreshScriptsAndReinject(true);
                    return;
                }
                std::wstring displayName = id;
                for (const auto& s : m_cachedScripts) {
                    if (s.id == id && !s.name.empty()) {
                        displayName = s.name;
                        break;
                    }
                }
                m_prompt->Show(
                    RailWidth(),
                    L"Delete script?",
                    L"Delete \"" + displayName + L"\" from Scripts & Styles?",
                    L"Delete",
                    L"Cancel",
                    [this, id](bool confirmed) {
                        if (confirmed && DeleteUserScript(id)) {
                            RefreshScriptsAndReinject(true);
                        }
                        FocusWebView();
                    },
                    true
                );
            },
            [this](bool isCss) {
                std::wstring host = m_isStartPage ? L"" : m_core.FormatHost(m_currentUrl);
                std::wstring created = CreateNewUserScript(isCss, host);
                if (!created.empty()) {
                    RefreshScriptsAndReinject(false);
                    size_t sl = created.find_last_of(L"\\/");
                    std::wstring fname = (sl == std::wstring::npos) ? created : created.substr(sl + 1);
                    if (m_scripts) m_scripts->OpenEditorById(fname);
                }
            },
            [this]() { PromptImportUserScript(); },
            [this]() {
                std::wstring dir = GetScriptsFolderPath();
                ShellExecuteW(m_hwnd, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            },
            [this]() { FocusWebView(); }
        );
        m_scripts->Create(m_hInstance, m_hwnd);
        m_cachedScripts = LoadUserScripts();
        m_cachedElementMods = LoadElementMods();

        m_extensions = std::make_unique<ExtensionsPanel>(
            [this]() { NavigateTo(L"https://chromewebstore.google.com/category/extensions"); },
            [this](const std::wstring& urlOrId) { StartChromeStoreInstall(urlOrId); },
            [this]() { PromptLoadUnpackedExtension(); },
            [this](const std::wstring& id, bool enable) { ToggleBrowserExtension(id, enable); },
            [this](const std::wstring& extUrl) { NavigateTo(extUrl); },
            [this](const std::wstring& id) { RemoveBrowserExtension(id); },
            [this]() { FocusWebView(); }
        );
        m_extensions->Create(m_hInstance, m_hwnd);

        m_downloadManager = std::make_unique<DownloadManager>([this]() {
            if (IsWindow(m_hwnd)) {
                PostMessageW(m_hwnd, WM_APP_DOWNLOADS_CHANGED, 0, 0);
            }
        }, /*daemonHost=*/false);
        bool savedSeedWifi = LoadSeedTorrentsOnWifiEnabled();
        bool savedSingleNode = LoadSingleNodeDownloadEnabled();
        bool savedAskLoc = LoadAskDownloadLocation();
        std::wstring savedCustomDir = LoadCustomDownloadsFolder();
        m_downloads = std::make_unique<DownloadsPanel>(
            *m_downloadManager,
            [this](int id, int act) { HandleDownloadAction(id, act); },
            [this](bool openFolder) {
                if (openFolder) {
                    std::wstring dir = m_downloadManager->GetDownloadsFolder();
                    ShellExecuteW(m_hwnd, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                } else {
                    if (!m_downloadManager) return;
                    bool hasFinished = false;
                    for (const auto& s : m_downloadManager->GetSnapshots()) {
                        if ((s.status == DownloadStatus::Completed && !s.isSeeding) ||
                            s.status == DownloadStatus::Failed ||
                            s.status == DownloadStatus::Canceled) {
                            hasFinished = true;
                            break;
                        }
                    }
                    if (!hasFinished) return;
                    if (m_downloads && m_downloads->IsVisible()) {
                        m_downloads->ShowConfirm(
                            L"Clear finished downloads?",
                            L"Remove all finished entries from this list? Your files stay on your PC.",
                            L"Clear",
                            [this](bool confirmed) {
                                if (confirmed && m_downloadManager) {
                                    m_downloadManager->ClearFinished();
                                }
                            },
                            true
                        );
                        return;
                    }
                    if (!m_prompt) {
                        m_downloadManager->ClearFinished();
                        return;
                    }
                    m_prompt->Show(
                        RailWidth(),
                        L"Clear finished downloads?",
                        L"Remove all finished entries from this list? Your files stay on your PC.",
                        L"Clear",
                        L"Cancel",
                        [this](bool confirmed) {
                            if (confirmed && m_downloadManager) {
                                m_downloadManager->ClearFinished();
                            }
                            FocusWebView();
                        },
                        true
                    );
                }
            },
            [this](const std::wstring& format) {
                if (!m_isStartPage && !m_currentUrl.empty() && m_downloadManager) {
                    m_downloadManager->StartYouTubeDownload(m_currentUrl, m_currentTitle, format);
                }
            },
            [this](bool seedOnWifi) {
                SaveSeedTorrentsOnWifiEnabled(seedOnWifi);
                if (m_downloadManager) {
                    m_downloadManager->SetSeedTorrentsOnWifi(seedOnWifi);
                }
            },
            [this](bool singleNode) {
                SaveSingleNodeDownloadEnabled(singleNode);
                if (m_downloadManager) {
                    m_downloadManager->SetSingleNodeMode(singleNode);
                }
            },
            [this](bool askLoc) {
                SaveAskDownloadLocation(askLoc);
            },
            [this](bool resetToDefault) {
                if (!m_downloadManager) return;
                if (resetToDefault) {
                    m_downloadManager->SetCustomDownloadsFolder(L"");
                    if (m_downloads) {
                        m_downloads->SetDownloadLocationInfo(m_downloadManager->GetDownloadsFolder(), false);
                    }
                    return;
                }
                std::wstring picked = PromptPickDownloadsFolder(m_hwnd, m_downloadManager->GetDownloadsFolder());
                if (!picked.empty()) {
                    m_downloadManager->SetCustomDownloadsFolder(picked);
                    if (m_downloads) {
                        m_downloads->SetDownloadLocationInfo(picked, true);
                    }
                }
            },
            [this]() { FocusWebView(); }
        );
        m_downloads->Create(m_hInstance, m_hwnd);
        m_downloads->SetSeedTorrentsOnWifi(savedSeedWifi);
        m_downloads->SetSingleNodeMode(savedSingleNode);
        m_downloads->SetAskLocation(savedAskLoc);
        m_downloads->SetDownloadLocationInfo(m_downloadManager->GetDownloadsFolder(), !savedCustomDir.empty());

        m_prompt = std::make_unique<PromptCard>();
        m_prompt->Create(m_hInstance, m_hwnd);

        ApplySidebarSideToPanels();

        m_contextMenu = std::make_unique<ContextMenuPopup>();
        m_contextMenu->Create(m_hInstance, m_hwnd);

        m_navHistoryPopup = std::make_unique<NavHistoryPopup>(
            [this](int targetIdx, int steps) { JumpSessionHistory(targetIdx, steps); },
            [this]() { FocusWebView(); }
        );
        m_navHistoryPopup->Create(m_hInstance, m_hwnd);
        m_navHistoryPopup->SetRightSide(m_sidebarOnRight);

        m_agentBridge = std::make_unique<AgentBridge>([this](std::shared_ptr<AgentBridgeCommand> cmd) {
            if (!cmd) return;
            if (IsWindow(m_hwnd)) {
                auto* heapPtr = new std::shared_ptr<AgentBridgeCommand>(cmd);
                if (!PostMessageW(m_hwnd, WM_APP_AGENT_CMD, 0, reinterpret_cast<LPARAM>(heapPtr))) {
                    delete heapPtr;
                    cmd->Complete("{\"ok\":false,\"error\":\"window_closing\"}");
                }
            } else {
                cmd->Complete("{\"ok\":false,\"error\":\"window_closed\"}");
            }
        });
        if (m_agentBridgeEnabled) {
            m_agentBridge->Start();
            InstallAntigravitySkillForUser();
        }

        ShowWindow(m_hwnd, (winState.valid && winState.maximized) ? SW_SHOWMAXIMIZED : SW_SHOW);
        UpdateWindow(m_hwnd);

        // Load cached official filter lists immediately, then download any missing lists in the background
        HWND targetHwnd = m_hwnd;
        auto coreKeep = m_corePtr;
        std::thread([targetHwnd, coreKeep]() {
            LoadCachedFiltersIntoCore(*coreKeep);
            if (!HasCachedFilterFiles()) {
                DownloadAndReloadOfficialFilters(*coreKeep);
            }
            if (IsWindow(targetHwnd)) {
                PostMessageW(targetHwnd, WM_APP_FILTERS_READY, 0, 0);
            }
        }).detach();

        InitWebView2();
        return true;
    }

private:
    int Scale(int px) const { return MulDiv(px, static_cast<int>(m_dpi), 96); }
    int RailWidth() const { return m_hideRail ? 0 : Scale(42); }

    void HideAllOverlays() {
        if (m_spotlight && m_spotlight->IsVisible()) m_spotlight->Hide();
        if (m_settings && m_settings->IsVisible()) m_settings->Hide();
        if (m_shield && m_shield->IsVisible()) m_shield->Hide();
        if (m_history && m_history->IsVisible()) m_history->Hide();
        if (m_passwords && m_passwords->IsVisible()) m_passwords->Hide();
        if (m_scripts && m_scripts->IsVisible()) m_scripts->Hide();
        if (m_extensions && m_extensions->IsVisible()) m_extensions->Hide();
        if (m_downloads && m_downloads->IsVisible()) m_downloads->Hide();
        if (m_translate && m_translate->IsVisible()) m_translate->Hide();
        if (m_findBar && m_findBar->IsVisible()) m_findBar->Hide();
        if (m_contextMenu && m_contextMenu->IsVisible()) m_contextMenu->Hide();
        if (m_navHistoryPopup && m_navHistoryPopup->IsVisible()) m_navHistoryPopup->Hide();
    }

    std::wstring ReadClipboardText() {
        std::wstring result;
        if (!OpenClipboard(m_hwnd)) return result;
        HANDLE hData = GetClipboardData(CF_UNICODETEXT);
        if (hData) {
            const wchar_t* ptr = static_cast<const wchar_t*>(GlobalLock(hData));
            if (ptr) {
                result = ptr;
                GlobalUnlock(hData);
            }
        }
        CloseClipboard();
        return result;
    }

    void CopyTextToClipboard(const std::wstring& text) {
        if (!OpenClipboard(m_hwnd)) return;
        EmptyClipboard();
        size_t bytes = (text.size() + 1) * sizeof(wchar_t);
        HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes);
        if (hMem) {
            void* ptr = GlobalLock(hMem);
            if (ptr) {
                memcpy(ptr, text.c_str(), bytes);
                GlobalUnlock(hMem);
                SetClipboardData(CF_UNICODETEXT, hMem);
            }
        }
        CloseClipboard();
    }

    void ApplyAutofillSettingsToWebView() {
        if (!m_webview) return;
        ICoreWebView2Settings* settings = nullptr;
        if (SUCCEEDED(m_webview->get_Settings(&settings)) && settings) {
            ICoreWebView2Settings4* settings4 = nullptr;
            if (SUCCEEDED(settings->QueryInterface(IID_PPV_ARGS(&settings4))) && settings4) {
                BOOL osOn = m_useOsAutofill ? TRUE : FALSE;
                settings4->put_IsGeneralAutofillEnabled(osOn);
                settings4->put_IsPasswordAutosaveEnabled(osOn);
                settings4->Release();
            }
            settings->Release();
        }
    }

    void RegisterAutofillInitScript() {
        if (!m_webview) return;
        if (!m_autofillInitScriptId.empty()) {
            m_webview->RemoveScriptToExecuteOnDocumentCreated(m_autofillInitScriptId.c_str());
            m_autofillInitScriptId.clear();
        }
        uint64_t gen = ++m_autofillScriptGen;
        std::wstring script = BuildNanamiAutofillInitScript(m_useOsAutofill);
        auto* cb = MakeCallback<
            ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler,
            HRESULT,
            LPCWSTR
        >([this, gen](HRESULT hr, LPCWSTR id) -> HRESULT {
            if (SUCCEEDED(hr) && id && IsWindow(m_hwnd)) {
                if (gen == m_autofillScriptGen) {
                    m_autofillInitScriptId = id;
                } else if (m_webview) {
                    m_webview->RemoveScriptToExecuteOnDocumentCreated(id);
                }
            }
            return S_OK;
        });
        m_webview->AddScriptToExecuteOnDocumentCreated(script.c_str(), cb);
        cb->Release();
    }

    void PushAutofillAccountsForCurrentPage() {
        m_pageAutofillCreds.clear();
        if (!m_webview || m_isStartPage || m_isShowingErrorPage || m_currentUrl.empty()) return;
        if (m_currentUrl.rfind(L"http://", 0) != 0 && m_currentUrl.rfind(L"https://", 0) != 0) return;

        if (m_useOsAutofill) {
            m_webview->ExecuteScript(L"if (window.__nanamiAutofill) { window.__nanamiAutofill.setEnabled(false); window.__nanamiAutofill.setAccounts([]); }", nullptr);
            return;
        }

        auto allCreds = LoadSavedCredentials();
        for (const auto& c : allCreds) {
            if (CredentialMatchesPageUrl(c, m_currentUrl)) {
                m_pageAutofillCreds.push_back(c);
            }
        }

        std::wstring js = L"if (window.__nanamiAutofill) { window.__nanamiAutofill.setEnabled(true); window.__nanamiAutofill.setAccounts([";
        for (size_t i = 0; i < m_pageAutofillCreds.size(); ++i) {
            if (i > 0) js += L",";
            const auto& c = m_pageAutofillCreds[i];
            std::wstring site = c.siteName.empty() ? ExtractRegistrableDomain(c.url) : c.siteName;
            js += L"{id:" + std::to_wstring(i) +
                  L",site:'" + EscapeJsString(site) +
                  L"',user:'" + EscapeJsString(c.username) + L"'}";
        }
        js += L"]); }";
        m_webview->ExecuteScript(js.c_str(), nullptr);
    }

    void FillCredentialIntoActivePage(const SavedCredential& cred) {
        if (!m_webview || m_isStartPage) return;
        std::wstring script = L"(() => {"
            L"const u = '" + EscapeJsString(cred.username) + L"';"
            L"const p = '" + EscapeJsString(cred.password) + L"';"
            L"if (window.__nanamiAutofill) { window.__nanamiAutofill.fill(u, p); return; }"
            L"const setVal = (el, val) => { if (!el) return; const d = Object.getOwnPropertyDescriptor(HTMLInputElement.prototype, 'value'); if (d && d.set) d.set.call(el, val); else el.value = val; el.dispatchEvent(new Event('input', {bubbles:true})); el.dispatchEvent(new Event('change', {bubbles:true})); };"
            L"const pw = document.querySelector('input[type=\"password\"]');"
            L"const user = document.querySelector('input[type=\"email\"], input[autocomplete=\"username\"], input[name*=\"user\" i], input[name*=\"email\" i]');"
            L"setVal(user, u); setVal(pw, p);"
            L"})();";
        m_webview->ExecuteScript(script.c_str(), nullptr);
    }

    void HandleCredentialAction(const SavedCredential& cred, bool copyOnly) {
        if (copyOnly || !m_webview || m_isStartPage) {
            CopyTextToClipboard(cred.password);
            if (cred.siteName.size() >= 0) {
                ShowWindowsNotification(L"Password copied", L"Copied password for " + cred.siteName + L" to clipboard.");
                FocusWebView();
            }
            return;
        }

        FillCredentialIntoActivePage(cred);
        FocusWebView();
    }

    void HandleCapturedLoginPrompt(const std::wstring& payload) {
        if (m_useOsAutofill) return;
        size_t t1 = payload.find(L'\t');
        if (t1 == std::wstring::npos) return;
        size_t t2 = payload.find(L'\t', t1 + 1);
        if (t2 == std::wstring::npos) return;
        size_t t3 = payload.find(L'\t', t2 + 1);
        if (t3 == std::wstring::npos) return;

        SavedCredential incoming;
        incoming.url = payload.substr(0, t1);
        incoming.siteName = payload.substr(t1 + 1, t2 - t1 - 1);
        incoming.username = payload.substr(t2 + 1, t3 - t2 - 1);
        incoming.password = payload.substr(t3 + 1);
        if (incoming.password.size() < 2 || incoming.url.empty()) return;

        std::wstring dom = ExtractRegistrableDomain(incoming.url);
        if (dom.empty()) return;
        if (incoming.siteName.empty() || incoming.siteName.size() > 48) {
            incoming.siteName = dom;
        }

        auto lowerStr = [](std::wstring s) {
            for (auto& ch : s) ch = static_cast<wchar_t>(towlower(ch));
            return s;
        };
        std::wstring inUserLow = lowerStr(incoming.username);

        bool isUpdate = false;
        auto existing = LoadSavedCredentials();
        for (const auto& c : existing) {
            std::wstring exDom = ExtractRegistrableDomain(c.url.empty() ? c.siteName : c.url);
            if (exDom == dom && lowerStr(c.username) == inUserLow) {
                if (c.password == incoming.password) {
                    return; // Already saved identically
                }
                isUpdate = true;
                break;
            }
        }

        if (m_prompt) {
            std::wstring label = incoming.username.empty() ? dom : (incoming.username + L" on " + dom);
            m_prompt->Show(
                RailWidth(),
                isUpdate ? L"Update password?" : L"Save password?",
                (isUpdate ? L"Update saved password for " : L"Save login for ") + label + L"?",
                isUpdate ? L"Update" : L"Save",
                L"Not now",
                [this, incoming](bool accepted) {
                    if (accepted) {
                        UpsertCredential(incoming);
                        PushAutofillAccountsForCurrentPage();
                    }
                    FocusWebView();
                }
            );
        }
    }

    static std::wstring ExtractOriginFromUrl(const std::wstring& url) {
        size_t pos = url.find(L"://");
        if (pos == std::wstring::npos) return {};
        std::wstring scheme = url.substr(0, pos);
        for (auto& c : scheme) c = static_cast<wchar_t>(towlower(c));
        if (scheme != L"http" && scheme != L"https") return {};
        size_t hostStart = pos + 3;
        size_t hostEnd = url.find_first_of(L"/?#", hostStart);
        std::wstring auth = (hostEnd == std::wstring::npos) ? url.substr(hostStart) : url.substr(hostStart, hostEnd - hostStart);
        if (auth.empty()) return {};
        return scheme + L"://" + auth + L"/";
    }

    void SyncRecaptureBannerToPage() {
        if (!m_webview || m_isStartPage || m_isShowingErrorPage) return;
        if (m_recaptureDownloadId <= 0) {
            m_webview->ExecuteScript(L"(() => { const b = document.getElementById('nanami-recapture-banner'); if (b) b.remove(); })();", nullptr);
            return;
        }
        std::wstring safeName = EscapeJsString(m_recaptureFilename.empty() ? L"download" : m_recaptureFilename);
        std::wstring js =
            L"(() => {"
            L"let b = document.getElementById('nanami-recapture-banner');"
            L"if (!b) {"
            L"  b = document.createElement('div');"
            L"  b.id = 'nanami-recapture-banner';"
            L"  b.style.cssText = 'position:fixed;left:50%;bottom:18px;transform:translateX(-50%);z-index:2147483647;background:#14161D;color:#F5F6FA;border:1px solid #3E91FF;border-radius:14px;padding:10px 14px;box-shadow:0 12px 32px rgba(0,0,0,0.6);display:flex;align-items:center;gap:12px;font-family:\"Plus Jakarta Sans\",\"Segoe UI\",system-ui,sans-serif;font-size:12.5px;max-width:min(540px,calc(100vw - 32px));';"
            L"  const txt = document.createElement('span');"
            L"  txt.id = 'nanami-recapture-text';"
            L"  txt.style.cssText = 'flex:1;line-height:1.35;';"
            L"  const btn = document.createElement('button');"
            L"  btn.type = 'button';"
            L"  btn.textContent = 'Cancel';"
            L"  btn.style.cssText = 'flex-shrink:0;background:#242834;color:#F5F6FA;border:1px solid #363C4E;border-radius:8px;padding:5px 10px;font-size:12px;font-weight:600;cursor:pointer;';"
            L"  btn.addEventListener('click', (e) => { e.preventDefault(); e.stopPropagation(); b.remove(); if (window.chrome && window.chrome.webview) window.chrome.webview.postMessage('RECAPTURE_CANCEL:'); });"
            L"  b.appendChild(txt); b.appendChild(btn);"
            L"  (document.body || document.documentElement).appendChild(b);"
            L"}"
            L"const t = document.getElementById('nanami-recapture-text');"
            L"if (t) t.textContent = 'Recapturing link for " + safeName + L" - click the download link on this page to resume.';"
            L"})();";
        m_webview->ExecuteScript(js.c_str(), nullptr);
    }

    void CancelRecaptureMode() {
        m_recaptureDownloadId = 0;
        m_recaptureFilename.clear();
        if (m_downloads) m_downloads->SetRecapturingDownloadId(0);
        SyncRecaptureBannerToPage();
    }

    void StartRecaptureDownload(int id) {
        if (!m_downloadManager || id <= 0 || id >= DownloadManager::kTorrentIdBase) return;
        if (m_recaptureDownloadId == id) {
            CancelRecaptureMode();
            if (m_downloads && m_downloads->IsVisible()) m_downloads->RefreshLive();
            return;
        }
        auto snaps = m_downloadManager->GetSnapshots();
        for (const auto& s : snaps) {
            if (s.id != id) continue;
            if (s.isTorrent || s.isYouTube) return;
            if (s.status == DownloadStatus::Connecting || s.status == DownloadStatus::Downloading) {
                m_downloadManager->PauseDownload(id);
            }
            m_recaptureDownloadId = id;
            m_recaptureFilename = s.filename;
            if (m_downloads) {
                m_downloads->SetRecapturingDownloadId(id);
                if (m_downloads->IsVisible()) m_downloads->Hide();
            }
            std::wstring targetSite = !s.sourcePageUrl.empty() ? s.sourcePageUrl : ExtractOriginFromUrl(s.url);
            if (!targetSite.empty()) {
                if (!m_isStartPage && !m_isShowingErrorPage && m_currentUrl == targetSite) {
                    SyncRecaptureBannerToPage();
                    FocusWebView();
                } else {
                    NavigateTo(targetSite);
                }
            } else {
                ShowWindowsNotification(L"Recapture download link", L"Open the download page and click the download link to resume " + s.filename + L".");
                OpenSpotlight();
            }
            return;
        }
    }

    void HandleDownloadAction(int id, int act) {
        if (!m_downloadManager) return;
        if (act == 11) { StartRecaptureDownload(id); return; }
        if (act == 1) { m_downloadManager->PauseDownload(id); return; }
        if (act == 2) { m_downloadManager->ResumeDownload(id); return; }
        if (act == 3) {
            if (m_recaptureDownloadId == id) CancelRecaptureMode();
            m_downloadManager->CancelDownload(id);
            return;
        }
        if (act == 4) { m_downloadManager->RetryDownload(id); return; }

        auto snaps = m_downloadManager->GetSnapshots();
        if (act == 7 || act == 9 || act == 10) {
            std::wstring fname = L"this download";
            for (const auto& s : snaps) {
                if (s.id == id && !s.filename.empty()) {
                    fname = s.filename;
                    break;
                }
            }
            std::wstring title;
            std::wstring body;
            std::wstring primary;
            if (act == 7) {
                title = L"Remove from Downloads?";
                body = L"Remove \"" + fname + L"\" from the Downloads list? The file stays on your PC.";
                primary = L"Remove";
            } else if (act == 9) {
                title = L"Delete downloaded file?";
                body = L"Move \"" + fname + L"\" to the Recycle Bin and remove it from Downloads?";
                primary = L"Delete file";
            } else {
                title = L"Permanently delete file?";
                body = L"Permanently delete \"" + fname + L"\"? This skips the Recycle Bin and cannot be undone.";
                primary = L"Delete forever";
            }
            if (m_downloads && m_downloads->IsVisible()) {
                m_downloads->ShowConfirm(
                    title,
                    body,
                    primary,
                    [this, id, act](bool confirmed) {
                        if (confirmed && m_downloadManager) {
                            if (act == 7) m_downloadManager->RemoveDownload(id);
                            else m_downloadManager->DeleteFileAndRemove(id, act == 10);
                        }
                    },
                    true
                );
                return;
            }
            if (!m_prompt) {
                if (act == 7) m_downloadManager->RemoveDownload(id);
                else m_downloadManager->DeleteFileAndRemove(id, act == 10);
                return;
            }
            m_prompt->Show(
                RailWidth(),
                title,
                body,
                primary,
                L"Cancel",
                [this, id, act](bool confirmed) {
                    if (confirmed && m_downloadManager) {
                        if (act == 7) m_downloadManager->RemoveDownload(id);
                        else m_downloadManager->DeleteFileAndRemove(id, act == 10);
                    }
                    FocusWebView();
                },
                true
            );
            return;
        }
        for (const auto& s : snaps) {
            if (s.id != id) continue;
            if (act == 8) {
                CopyTextToClipboard(s.savePath);
                break;
            }
            if (s.savePath.empty() || GetFileAttributesW(s.savePath.c_str()) == INVALID_FILE_ATTRIBUTES) {
                if (m_downloads) m_downloads->RefreshLive();
                break;
            }
            if (act == 5) {
                ShellExecuteW(m_hwnd, L"open", s.savePath.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            } else if (act == 6) {
                DWORD attrs = GetFileAttributesW(s.savePath.c_str());
                if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY)) {
                    ShellExecuteW(m_hwnd, L"open", s.savePath.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                } else {
                    std::wstring arg = L"/select,\"" + s.savePath + L"\"";
                    ShellExecuteW(m_hwnd, L"open", L"explorer.exe", arg.c_str(), nullptr, SW_SHOWNORMAL);
                }
            }
            break;
        }
    }

    void StartTorrentFromSource(const std::wstring& source) {
        if (!m_downloadManager || source.empty()) return;
        m_lastDownloadCancelTick = GetTickCount64();
        m_lastExternalUriTick = m_lastDownloadCancelTick;
        m_downloadManager->StartTorrentDownload(source);
        if (m_downloads && !m_downloads->IsVisible()) {
            HideAllOverlays();
            m_downloads->Show(RailWidth(), m_isStartPage ? L"" : m_currentUrl, m_currentTitle);
        } else if (m_downloads) {
            m_downloads->RefreshLive();
        }
        InvalidateRailOnly();
    }

    void ShowDownloadsPanelSynced() {
        if (!m_downloads) return;
        m_downloads->SetAskLocation(LoadAskDownloadLocation());
        if (m_downloadManager) {
            std::wstring activeDir = m_downloadManager->GetDownloadsFolder();
            std::wstring customDir = LoadCustomDownloadsFolder();
            bool hasCustom = !customDir.empty() && _wcsicmp(customDir.c_str(), activeDir.c_str()) == 0;
            m_downloads->SetDownloadLocationInfo(activeDir, hasCustom);
        }
        m_downloads->Show(RailWidth(), m_isStartPage ? L"" : m_currentUrl, m_currentTitle);
    }

    void AttachExternalWebViewDownload(
        ICoreWebView2DownloadStartingEventArgs* args,
        ICoreWebView2DownloadOperation* op,
        const std::wstring& uri,
        const std::wstring& suggestedName,
        int64_t totalBytes,
        const std::wstring& sourcePage,
        int activeRecaptureId,
        const std::wstring& customSavePath
    ) {
        if (!args || !op || !m_downloadManager) return;
        op->AddRef();
        std::wstring savePath;
        struct NativeDlTracker {
            ICoreWebView2DownloadOperation* op = nullptr;
            int dlId = 0;
            ULONGLONG prevTick = 0;
            int64_t prevBytes = 0;
            double speed = 0.0;
            ~NativeDlTracker() {
                if (op) { op->Release(); op = nullptr; }
            }
        };
        auto tracker = std::make_shared<NativeDlTracker>();
        tracker->op = op;
        tracker->prevTick = GetTickCount64();

        if (activeRecaptureId > 0 && m_downloadManager->ReattachExternalDownload(
                activeRecaptureId,
                uri,
                suggestedName,
                totalBytes,
                savePath,
                [tracker]() {
                    if (tracker->op) tracker->op->Cancel();
                },
                sourcePage)) {
            tracker->dlId = activeRecaptureId;
        } else {
            tracker->dlId = m_downloadManager->RegisterExternalDownload(
                uri,
                suggestedName,
                totalBytes,
                savePath,
                [tracker]() {
                    if (tracker->op) tracker->op->Cancel();
                },
                sourcePage,
                customSavePath
            );
        }
        if (!savePath.empty()) {
            args->put_ResultFilePath(savePath.c_str());
        } else if (!customSavePath.empty()) {
            args->put_ResultFilePath(customSavePath.c_str());
        }

        EventRegistrationToken bTok{}, sTok{};
        auto* bytesCb = MakeCallback<
            ICoreWebView2BytesReceivedChangedEventHandler,
            ICoreWebView2DownloadOperation*,
            IUnknown*
        >([this, tracker](ICoreWebView2DownloadOperation* sender, IUnknown*) -> HRESULT {
            if (!sender || !m_downloadManager) return S_OK;
            INT64 rec = 0, tot = 0;
            sender->get_BytesReceived(&rec);
            sender->get_TotalBytesToReceive(&tot);
            ULONGLONG now = GetTickCount64();
            ULONGLONG dt = now - tracker->prevTick;
            if (dt >= 250) {
                double inst = static_cast<double>(rec - tracker->prevBytes) * 1000.0 / static_cast<double>(dt);
                tracker->speed = (tracker->speed <= 0.1) ? inst : (tracker->speed * 0.6 + inst * 0.4);
                tracker->prevBytes = rec;
                tracker->prevTick = now;
                if (!m_downloadManager->UpdateExternalDownloadProgress(tracker->dlId, rec, tot, tracker->speed)) {
                    sender->Cancel();
                }
            }
            return S_OK;
        });
        op->add_BytesReceivedChanged(bytesCb, &bTok);
        bytesCb->Release();

        auto* stateCb = MakeCallback<
            ICoreWebView2StateChangedEventHandler,
            ICoreWebView2DownloadOperation*,
            IUnknown*
        >([this, tracker](ICoreWebView2DownloadOperation* sender, IUnknown*) -> HRESULT {
            if (!sender || !m_downloadManager) return S_OK;
            COREWEBVIEW2_DOWNLOAD_STATE st{};
            sender->get_State(&st);
            if (st == COREWEBVIEW2_DOWNLOAD_STATE_COMPLETED) {
                INT64 rec = 0, tot = 0;
                sender->get_BytesReceived(&rec);
                sender->get_TotalBytesToReceive(&tot);
                m_downloadManager->UpdateExternalDownloadProgress(tracker->dlId, rec, tot, 0.0);
                m_downloadManager->CompleteExternalDownload(tracker->dlId, true, false);
                if (tracker->op) { tracker->op->Release(); tracker->op = nullptr; }
            } else if (st == COREWEBVIEW2_DOWNLOAD_STATE_INTERRUPTED) {
                COREWEBVIEW2_DOWNLOAD_INTERRUPT_REASON reason{};
                sender->get_InterruptReason(&reason);
                bool wasCanceled = (reason == COREWEBVIEW2_DOWNLOAD_INTERRUPT_REASON_USER_CANCELED);
                m_downloadManager->CompleteExternalDownload(tracker->dlId, false, wasCanceled, L"Download interrupted");
                if (tracker->op) { tracker->op->Release(); tracker->op = nullptr; }
            }
            return S_OK;
        });
        op->add_StateChanged(stateCb, &sTok);
        stateCb->Release();

        if (m_downloads && !m_downloads->IsVisible()) {
            HideAllOverlays();
            ShowDownloadsPanelSynced();
        }
    }

    void StartSplitDownloadWithCookies(const std::wstring& url, const std::wstring& suggestedFilename, int recaptureId = 0) {
        if (!m_downloadManager || url.empty()) return;
        std::wstring ua = ComposeUserAgent(m_mobileSiteMode ? 4 : m_devicePresetIndex, m_browserPresetIndex);
        std::wstring sourcePage = m_isStartPage ? L"" : m_currentUrl;
        if (m_webview2) {
            ICoreWebView2CookieManager* cm = nullptr;
            if (SUCCEEDED(m_webview2->get_CookieManager(&cm)) && cm) {
                auto* cb = MakeCallback<
                    ICoreWebView2GetCookiesCompletedHandler,
                    HRESULT,
                    ICoreWebView2CookieList*
                >([this, url, suggestedFilename, ua, sourcePage, recaptureId](HRESULT hr, ICoreWebView2CookieList* list) -> HRESULT {
                    std::wstring cookieHdr;
                    if (SUCCEEDED(hr) && list) {
                        UINT count = 0;
                        list->get_Count(&count);
                        for (UINT i = 0; i < count; ++i) {
                            ICoreWebView2Cookie* c = nullptr;
                            if (SUCCEEDED(list->GetValueAtIndex(i, &c)) && c) {
                                LPWSTR n = nullptr;
                                LPWSTR v = nullptr;
                                if (SUCCEEDED(c->get_Name(&n)) && SUCCEEDED(c->get_Value(&v)) && n && v) {
                                    if (!cookieHdr.empty()) cookieHdr += L"; ";
                                    cookieHdr += n;
                                    cookieHdr += L"=";
                                    cookieHdr += v;
                                }
                                if (n) CoTaskMemFree(n);
                                if (v) CoTaskMemFree(v);
                                c->Release();
                            }
                        }
                    }
                    if (recaptureId > 0) {
                        m_downloadManager->RecaptureDownloadLink(recaptureId, url, ua, cookieHdr, sourcePage);
                    } else if (LoadAskDownloadLocation()) {
                        auto* req = new PendingSaveAsDownload();
                        req->isExternalWebView = false;
                        req->url = url;
                        req->suggestedName = suggestedFilename;
                        req->ua = ua;
                        req->cookieHdr = cookieHdr;
                        req->sourcePage = sourcePage;
                        PostMessageW(m_hwnd, WM_APP_ASK_DOWNLOAD_SAVE, 0, reinterpret_cast<LPARAM>(req));
                        return S_OK;
                    } else {
                        m_downloadManager->StartDownload(url, suggestedFilename, ua, cookieHdr, sourcePage);
                    }
                    if (m_downloads && !m_downloads->IsVisible()) {
                        HideAllOverlays();
                        m_downloads->Show(RailWidth(), m_isStartPage ? L"" : m_currentUrl, m_currentTitle);
                    } else if (m_downloads) {
                        m_downloads->RefreshLive();
                    }
                    return S_OK;
                });
                cm->GetCookies(url.c_str(), cb);
                cb->Release();
                cm->Release();
                return;
            }
        }
        if (recaptureId > 0) {
            m_downloadManager->RecaptureDownloadLink(recaptureId, url, ua, L"", sourcePage);
        } else if (LoadAskDownloadLocation()) {
            auto* req = new PendingSaveAsDownload();
            req->isExternalWebView = false;
            req->url = url;
            req->suggestedName = suggestedFilename;
            req->ua = ua;
            req->sourcePage = sourcePage;
            PostMessageW(m_hwnd, WM_APP_ASK_DOWNLOAD_SAVE, 0, reinterpret_cast<LPARAM>(req));
            return;
        } else {
            m_downloadManager->StartDownload(url, suggestedFilename, ua, L"", sourcePage);
        }
        if (m_downloads && !m_downloads->IsVisible()) {
            HideAllOverlays();
            m_downloads->Show(RailWidth(), m_isStartPage ? L"" : m_currentUrl, m_currentTitle);
        } else if (m_downloads) {
            m_downloads->RefreshLive();
        }
    }

    void PromptImportPasswordsCsv() {
        wchar_t fileBuf[MAX_PATH]{};
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = m_hwnd;
        ofn.lpstrFilter = L"CSV Files (*.csv)\0*.csv\0All Files (*.*)\0*.*\0";
        ofn.lpstrFile = fileBuf;
        ofn.nMaxFile = MAX_PATH;
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
        ofn.lpstrTitle = L"Import from other browsers (CSV)";

        if (GetOpenFileNameW(&ofn)) {
            int imported = ImportCredentialsFromCsv(fileBuf);
            PushAutofillAccountsForCurrentPage();
            ShowWindowsNotification(L"Passwords imported", L"Saved " + std::to_wstring(imported) + L" login(s).");
            FocusWebView();
        }
    }

    void PromptExportPasswordsCsv() {
        wchar_t fileBuf[MAX_PATH] = L"nanami-passwords.csv";
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = m_hwnd;
        ofn.lpstrFilter = L"CSV Files (*.csv)\0*.csv\0All Files (*.*)\0*.*\0";
        ofn.lpstrDefExt = L"csv";
        ofn.lpstrFile = fileBuf;
        ofn.nMaxFile = MAX_PATH;
        ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
        ofn.lpstrTitle = L"Export to other browsers (CSV)";

        if (GetSaveFileNameW(&ofn)) {
            int exported = ExportCredentialsToCsv(fileBuf);
            ShowWindowsNotification(
                exported >= 0 ? L"Passwords exported" : L"Export failed",
                exported >= 0
                    ? (L"Exported " + std::to_wstring(exported) + L" login(s) in standard browser CSV format.")
                    : L"Could not write the CSV file to that location."
            );
            FocusWebView();
        }
    }

    void FreePaintResources() {
        if (m_railBufferBmp) { DeleteObject(m_railBufferBmp); m_railBufferBmp = nullptr; }
        if (m_railBufferDc) { DeleteDC(m_railBufferDc); m_railBufferDc = nullptr; }
        m_bufW = 0;
        m_bufH = 0;

        if (m_iconFont) { DeleteObject(m_iconFont); m_iconFont = nullptr; }
        if (m_brandIcon) { DestroyIcon(m_brandIcon); m_brandIcon = nullptr; }
        if (m_railBgBrush) { DeleteObject(m_railBgBrush); m_railBgBrush = nullptr; }
        if (m_divBrush) { DeleteObject(m_divBrush); m_divBrush = nullptr; }
        if (m_hoverBrush) { DeleteObject(m_hoverBrush); m_hoverBrush = nullptr; }
        if (m_accentBrush) { DeleteObject(m_accentBrush); m_accentBrush = nullptr; }
        if (m_accentHoverBrush) { DeleteObject(m_accentHoverBrush); m_accentHoverBrush = nullptr; }
        if (m_blackBrush) { DeleteObject(m_blackBrush); m_blackBrush = nullptr; }
    }

    void RebuildPaintResources() {
        if (m_resDpi == m_dpi && m_iconFont) return;
        FreePaintResources();
        m_resDpi = m_dpi;

        m_iconFont = CreateFluentFont(Scale(14));
        int brandPx = Scale(26);
        m_brandIcon = static_cast<HICON>(LoadImageW(
            m_hInstance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, brandPx, brandPx, LR_DEFAULTCOLOR
        ));

        m_railBgBrush = CreateSolidBrush(kRailBg);
        m_divBrush = CreateSolidBrush(kRailDivider);
        m_hoverBrush = CreateSolidBrush(kHoverPill);
        m_accentBrush = CreateSolidBrush(kAccentPill);
        m_accentHoverBrush = CreateSolidBrush(kAccentHover);
        m_blackBrush = CreateSolidBrush(RGB(0x00, 0x00, 0x00));
    }

    void CreateTooltipControl() {
        m_tooltip = CreateWindowExW(
            WS_EX_TOPMOST,
            TOOLTIPS_CLASSW,
            nullptr,
            WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP,
            CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
            m_hwnd, nullptr, m_hInstance, nullptr
        );
        if (!m_tooltip) return;

        TOOLINFOW ti{};
        ti.cbSize = sizeof(ti);
        ti.uFlags = TTF_SUBCLASS;
        ti.hwnd = m_hwnd;
        ti.uId = 1;
        ti.lpszText = const_cast<LPWSTR>(L"");
        GetClientRect(m_hwnd, &ti.rect);
        SendMessageW(m_tooltip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
        SendMessageW(m_tooltip, TTM_SETDELAYTIME, TTDT_INITIAL, 350);
    }

    void UpdateTooltip(RailAction action) {
        if (!m_tooltip) return;
        std::wstring tip;
        if (action == RailAction::Shield) {
            std::wstring host = m_isStartPage ? L"" : m_core.FormatHost(m_currentUrl);
            if (!host.empty() && m_core.AdblockIsSitePaused(host)) {
                tip = L"Ad Blocking: Paused on " + host;
            } else {
                tip = L"Ad Blocking (" + std::to_wstring(m_blockedOnPage) + L" blocked)";
            }
        } else {
            for (const auto& item : m_railItems) {
                if (item.action == action) {
                    tip = item.tooltip;
                    break;
                }
            }
        }
        TOOLINFOW ti{};
        ti.cbSize = sizeof(ti);
        ti.hwnd = m_hwnd;
        ti.uId = 1;
        ti.lpszText = const_cast<LPWSTR>(tip.c_str());
        SendMessageW(m_tooltip, TTM_UPDATETIPTEXTW, 0, reinterpret_cast<LPARAM>(&ti));
    }

    void ApplyUserAgentToWebView() {
        if (!m_webview) return;
        ICoreWebView2Settings* settings = nullptr;
        if (SUCCEEDED(m_webview->get_Settings(&settings)) && settings) {
            ICoreWebView2Settings2* settings2 = nullptr;
            if (SUCCEEDED(settings->QueryInterface(IID_PPV_ARGS(&settings2))) && settings2) {
                int effDevice = m_mobileSiteMode ? 4 : m_devicePresetIndex;
                std::wstring ua = ComposeUserAgent(effDevice, m_browserPresetIndex);
                settings2->put_UserAgent(ua.c_str());
                settings2->Release();
            }
            settings->Release();
        }
    }

    void ApplyActiveSearchEngine() {
        SearchEngineEntry eng = GetActiveSearchEngine();
        m_core.SetSearchEngine(eng.name, eng.urlTemplate);
    }

    void ApplySidebarSideToPanels() {
        if (m_settings) m_settings->SetRightSide(m_sidebarOnRight);
        if (m_shield) m_shield->SetRightSide(m_sidebarOnRight);
        if (m_history) m_history->SetRightSide(m_sidebarOnRight);
        if (m_passwords) m_passwords->SetRightSide(m_sidebarOnRight);
        if (m_scripts) m_scripts->SetRightSide(m_sidebarOnRight);
        if (m_extensions) m_extensions->SetRightSide(m_sidebarOnRight);
        if (m_downloads) m_downloads->SetRightSide(m_sidebarOnRight);
        if (m_translate) m_translate->SetRightSide(m_sidebarOnRight);
        if (m_findBar) m_findBar->SetRightSide(m_sidebarOnRight);
        if (m_prompt) m_prompt->SetRightSide(m_sidebarOnRight);
        if (m_navHistoryPopup) m_navHistoryPopup->SetRightSide(m_sidebarOnRight);
    }

    void SyncSettingsPanelState() {
        if (m_settings) {
            m_settings->UpdateState(
                GetDevicePresetName(m_devicePresetIndex),
                GetBrowserPresetName(m_browserPresetIndex),
                m_mobileSiteMode,
                m_agentBridgeEnabled,
                m_sidebarOnRight,
                m_alwaysFocusEnabled,
                m_globalSpotlightEnabled,
                m_adaptiveSiteSearchEnabled
            );
        }
    }

    void ToggleSidebarSide() {
        m_sidebarOnRight = !m_sidebarOnRight;
        SaveSidebarOnRight(m_sidebarOnRight);
        ApplySidebarSideToPanels();
        ResizeWebView();
        InvalidateRect(m_hwnd, nullptr, FALSE);
        SyncSettingsPanelState();
    }

    void ToggleAlwaysFocus() {
        m_alwaysFocusEnabled = !m_alwaysFocusEnabled;
        SaveAlwaysFocusEnabled(m_alwaysFocusEnabled);
        RegisterStealthFlagsInitScript();
        SyncStealthAndFocusFlagsToPage();
        SyncSettingsPanelState();
    }

    void ToggleGlobalSpotlight() {
        m_globalSpotlightEnabled = !m_globalSpotlightEnabled;
        SaveGlobalSpotlightEnabled(m_globalSpotlightEnabled);
        SetGlobalSpotlightStartupRegistered(m_globalSpotlightEnabled);
        if (m_globalSpotlightEnabled) {
            EnsureSpotlightDaemonRunning();
        } else {
            StopSpotlightDaemon();
        }
        SyncSettingsPanelState();
    }

    void ToggleAdaptiveSiteSearch() {
        m_adaptiveSiteSearchEnabled = !m_adaptiveSiteSearchEnabled;
        SaveAdaptiveSiteSearchEnabled(m_adaptiveSiteSearchEnabled);
        if (!m_adaptiveSiteSearchEnabled && m_showingSearchLearnPrompt && m_prompt && m_prompt->IsVisible()) {
            m_showingSearchLearnPrompt = false;
            m_prompt->DismissCancel();
        }
        SyncSettingsPanelState();
    }

    void ToggleMobileSiteMode() {
        m_mobileSiteMode = !m_mobileSiteMode;
        ApplyUserAgentToWebView();
        SyncSettingsPanelState();
        if (!m_isStartPage && m_webview) {
            if (m_isShowingErrorPage && !m_lastFailedUrl.empty()) NavigateTo(m_lastFailedUrl);
            else m_webview->Reload();
        }
    }

    void CycleDevicePreset() {
        m_mobileSiteMode = false;
        m_devicePresetIndex = (m_devicePresetIndex + 1) % GetDevicePresetCount();
        SaveDevicePresetIndex(m_devicePresetIndex);
        ApplyUserAgentToWebView();
        SyncSettingsPanelState();
        if (!m_isStartPage && m_webview) m_webview->Reload();
    }

    void CycleBrowserPreset() {
        m_browserPresetIndex = (m_browserPresetIndex + 1) % GetBrowserPresetCount();
        SaveBrowserPresetIndex(m_browserPresetIndex);
        ApplyUserAgentToWebView();
        SyncSettingsPanelState();
        if (!m_isStartPage && m_webview) m_webview->Reload();
    }

    void ToggleAgentBridge() {
        m_agentBridgeEnabled = !m_agentBridgeEnabled;
        SaveAgentBridgeEnabled(m_agentBridgeEnabled);
        if (m_agentBridge) {
            if (m_agentBridgeEnabled) {
                m_agentBridge->Start();
                InstallAntigravitySkillForUser();
            } else {
                m_agentBridge->Stop();
            }
        }
        SyncSettingsPanelState();
        if (m_agentBridgeEnabled && m_prompt) {
            if (m_settings && m_settings->IsVisible()) m_settings->Hide();
            m_prompt->Show(
                RailWidth(),
                L"Antigravity ready",
                L"Installed the Antigravity skill automatically. Open Antigravity and ask it to browse, read, or click pages in Nanami Browser.",
                L"Copy example",
                L"Done",
                [this](bool copyExample) {
                    if (copyExample) {
                        CopyTextToClipboard(L"Check what page I have open in Nanami Browser");
                    }
                    FocusWebView();
                }
            );
        }
    }

    void StartUpdateCheck(bool rotatorChannel) {
        HWND targetHwnd = m_hwnd;
        std::thread([targetHwnd, rotatorChannel]() {
            auto* res = new UpdateCheckResult(CheckForUpdateChannel(rotatorChannel));
            if (IsWindow(targetHwnd)) {
                PostMessageW(targetHwnd, WM_APP_UPDATE_READY, 0, reinterpret_cast<LPARAM>(res));
            } else {
                delete res;
            }
        }).detach();
    }

    void ExecuteAgentCommand(std::shared_ptr<AgentBridgeCommand> cmd) {
        if (!cmd) return;
        auto finish = [&cmd](std::string json) {
            cmd->Complete(std::move(json));
        };
        auto jstr = [](const std::wstring& w) -> std::string {
            return "\"" + JsonEscapeUtf8(WideToUtf8(w)) + "\"";
        };
        auto jstr8 = [](const std::string& s) -> std::string {
            return "\"" + JsonEscapeUtf8(s) + "\"";
        };
        auto windowStateStr = [this]() -> const char* {
            if (!m_hwnd) return "normal";
            if (IsIconic(m_hwnd)) return "minimized";
            if (IsZoomed(m_hwnd)) return "maximized";
            return "normal";
        };

        if (cmd->path == "/status") {
            RECT rc{};
            if (m_hwnd) GetWindowRect(m_hwnd, &rc);
            double zoomFactor = 1.0;
            if (m_controller) m_controller->get_ZoomFactor(&zoomFactor);
            std::wstring host = m_isStartPage ? L"" : m_core.FormatHost(m_currentUrl);
            bool shieldPaused = !host.empty() && m_core.AdblockIsSitePaused(host);
            int activeDownloads = 0;
            if (m_downloadManager) {
                for (const auto& d : m_downloadManager->GetSnapshots()) {
                    if (d.status == DownloadStatus::Connecting || d.status == DownloadStatus::Downloading) {
                        ++activeDownloads;
                    }
                }
            }
            std::ostringstream oss;
            oss << "{\"ok\":true"
                << ",\"pid\":" << GetCurrentProcessId()
                << ",\"url\":" << jstr(m_currentUrl)
                << ",\"title\":" << jstr(m_currentTitle)
                << ",\"loading\":" << (m_isLoading ? "true" : "false")
                << ",\"canGoBack\":" << (m_canGoBack ? "true" : "false")
                << ",\"canGoForward\":" << (m_canGoForward ? "true" : "false")
                << ",\"blockedOnPage\":" << m_blockedOnPage
                << ",\"isStartPage\":" << (m_isStartPage ? "true" : "false")
                << ",\"isFullscreen\":" << (m_isFullscreen ? "true" : "false")
                << ",\"windowState\":\"" << windowStateStr() << "\""
                << ",\"focused\":" << ((m_hwnd && GetForegroundWindow() == m_hwnd) ? "true" : "false")
                << ",\"bounds\":{\"x\":" << rc.left << ",\"y\":" << rc.top
                << ",\"width\":" << (rc.right - rc.left) << ",\"height\":" << (rc.bottom - rc.top) << "}"
                << ",\"zoomFactor\":" << FormatJsonDouble(zoomFactor)
                << ",\"shieldPaused\":" << (shieldPaused ? "true" : "false")
                << ",\"translated\":" << (m_isTranslated ? "true" : "false")
                << ",\"translateTargetLang\":" << jstr(m_translateTargetLang)
                << ",\"activeDownloads\":" << activeDownloads
                << "}";
            finish(oss.str());
            return;
        }

        if (cmd->path == "/navigate") {
            std::string rawUtf8;
            if (!TryJsonString(cmd->body, "url", rawUtf8)) {
                rawUtf8 = TrimUtf8(cmd->body);
            }
            std::wstring raw = Utf8ToWide(rawUtf8);
            ResolvedNav nav = m_core.ResolveInput(raw);
            NavigateTo(nav.url);
            finish("{\"ok\":true,\"url\":" + jstr(nav.url) + "}");
            return;
        }
        if (cmd->path == "/home") {
            NavigateToStartPage();
            finish("{\"ok\":true}");
            return;
        }
        if (cmd->path == "/back") {
            GoBack();
            finish("{\"ok\":true}");
            return;
        }
        if (cmd->path == "/forward") {
            GoForward();
            finish("{\"ok\":true}");
            return;
        }
        if (cmd->path == "/reload") {
            ReloadOrStop();
            finish("{\"ok\":true}");
            return;
        }

        if (cmd->path == "/window/new") {
            std::string rawUtf8;
            if (!TryJsonString(cmd->body, "url", rawUtf8) && !TryJsonString(cmd->body, "query", rawUtf8)) {
                rawUtf8 = TrimUtf8(cmd->body);
            }
            std::wstring targetUrl;
            if (!rawUtf8.empty()) {
                ResolvedNav nav = m_core.ResolveInput(Utf8ToWide(rawUtf8));
                targetUrl = nav.url;
            }
            DWORD childPid = SpawnNewBrowserWindow(targetUrl);
            if (childPid == 0) {
                finish("{\"ok\":false,\"error\":\"spawn_failed\"}");
                return;
            }
            finish("{\"ok\":true,\"pid\":" + std::to_string(childPid) + ",\"url\":" + jstr(targetUrl) + "}");
            return;
        }

        if (cmd->path == "/window/focus") {
            if (m_hwnd) {
                if (IsIconic(m_hwnd)) ShowWindow(m_hwnd, SW_RESTORE);
                else ShowWindow(m_hwnd, SW_SHOW);
                SetWindowPos(m_hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
                SetWindowPos(m_hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
                SetForegroundWindow(m_hwnd);
                BringWindowToTop(m_hwnd);
                FocusWebView();
                if (m_agentBridge) m_agentBridge->UpdateWindowMeta(m_currentUrl, m_currentTitle, true);
            }
            finish("{\"ok\":true,\"pid\":" + std::to_string(GetCurrentProcessId()) + "}");
            return;
        }

        if (cmd->path == "/window/close") {
            finish("{\"ok\":true,\"closing\":true,\"pid\":" + std::to_string(GetCurrentProcessId()) + "}");
            if (m_hwnd) PostMessageW(m_hwnd, WM_CLOSE, 0, 0);
            return;
        }

        if (cmd->path == "/window/bounds") {
            bool fsVal = false;
            if (TryJsonBool(cmd->body, "fullscreen", fsVal)) {
                SetWindowFullscreen(fsVal);
            }
            std::string stateReq;
            if (TryJsonString(cmd->body, "state", stateReq) && m_hwnd) {
                if (m_isFullscreen) SetWindowFullscreen(false);
                if (stateReq == "maximized") ShowWindow(m_hwnd, SW_MAXIMIZE);
                else if (stateReq == "minimized") ShowWindow(m_hwnd, SW_MINIMIZE);
                else if (stateReq == "normal") ShowWindow(m_hwnd, SW_RESTORE);
            }
            int bx = 0, by = 0, bw = 0, bh = 0;
            bool hasX = TryJsonInt(cmd->body, "x", bx);
            bool hasY = TryJsonInt(cmd->body, "y", by);
            bool hasW = TryJsonInt(cmd->body, "width", bw);
            bool hasH = TryJsonInt(cmd->body, "height", bh);
            if ((hasX || hasY || hasW || hasH) && m_hwnd) {
                if (m_isFullscreen) SetWindowFullscreen(false);
                if (IsZoomed(m_hwnd) || IsIconic(m_hwnd)) ShowWindow(m_hwnd, SW_RESTORE);
                RECT cur{};
                GetWindowRect(m_hwnd, &cur);
                int nx = hasX ? bx : static_cast<int>(cur.left);
                int ny = hasY ? by : static_cast<int>(cur.top);
                int nw = hasW ? (std::max)(360, bw) : static_cast<int>(cur.right - cur.left);
                int nh = hasH ? (std::max)(300, bh) : static_cast<int>(cur.bottom - cur.top);
                SetWindowPos(m_hwnd, nullptr, nx, ny, nw, nh, SWP_NOZORDER | SWP_NOACTIVATE);
                SaveWindowState(m_hwnd);
            }
            double zoomReq = 0.0;
            if (TryJsonDouble(cmd->body, "zoom", zoomReq) && m_controller) {
                double clamped = (std::max)(0.25, (std::min)(5.0, zoomReq));
                m_controller->put_ZoomFactor(clamped);
            }
            RECT rc{};
            if (m_hwnd) GetWindowRect(m_hwnd, &rc);
            double curZoom = 1.0;
            if (m_controller) m_controller->get_ZoomFactor(&curZoom);
            std::ostringstream oss;
            oss << "{\"ok\":true"
                << ",\"windowState\":\"" << windowStateStr() << "\""
                << ",\"isFullscreen\":" << (m_isFullscreen ? "true" : "false")
                << ",\"bounds\":{\"x\":" << rc.left << ",\"y\":" << rc.top
                << ",\"width\":" << (rc.right - rc.left) << ",\"height\":" << (rc.bottom - rc.top) << "}"
                << ",\"zoomFactor\":" << FormatJsonDouble(curZoom)
                << "}";
            finish(oss.str());
            return;
        }

        if (cmd->path == "/settings" && cmd->method == "GET") {
            std::wstring host = m_isStartPage ? L"" : m_core.FormatHost(m_currentUrl);
            bool shieldPaused = !host.empty() && m_core.AdblockIsSitePaused(host);
            bool autoTr = !host.empty() && IsAutoTranslateSite(host);
            bool seedNonMetered = m_downloadManager
                ? m_downloadManager->IsSeedTorrentsOnWifiEnabled()
                : LoadSeedTorrentsOnWifiEnabled();
            bool singleNodeDl = m_downloadManager
                ? m_downloadManager->IsSingleNodeModeEnabled()
                : LoadSingleNodeDownloadEnabled();
            SearchEngineEntry activeEng = GetActiveSearchEngine();
            auto engines = LoadSearchEngines();
            auto learned = LoadLearnedSiteSearches();
            auto disabledHosts = LoadDisabledSiteSearchHosts();
            auto ignoredHosts = LoadIgnoredSiteSearchPromptHosts();
            auto builtIns = GetBuiltInSiteSearchList();
            auto peers = m_core.SyncGetPeers();

            std::ostringstream oss;
            oss << "{\"ok\":true"
                << ",\"build\":{\"label\":" << jstr(GetInstalledBuildLabel()) << ",\"code\":" << GetInstalledBuildCode() << "}"
                << ",\"appearance\":{"
                << "\"sidebarOnRight\":" << (m_sidebarOnRight ? "true" : "false")
                << ",\"mobileSite\":" << (m_mobileSiteMode ? "true" : "false")
                << ",\"devicePresetIndex\":" << m_devicePresetIndex
                << ",\"devicePresetName\":" << jstr(GetDevicePresetName(m_devicePresetIndex))
                << ",\"devicePresets\":[";
            for (int i = 0; i < GetDevicePresetCount(); ++i) {
                if (i > 0) oss << ",";
                oss << jstr(GetDevicePresetName(i));
            }
            oss << "],\"browserPresetIndex\":" << m_browserPresetIndex
                << ",\"browserPresetName\":" << jstr(GetBrowserPresetName(m_browserPresetIndex))
                << ",\"browserPresets\":[";
            for (int i = 0; i < GetBrowserPresetCount(); ++i) {
                if (i > 0) oss << ",";
                oss << jstr(GetBrowserPresetName(i));
            }
            oss << "]}"
                << ",\"behavior\":{"
                << "\"alwaysFocus\":" << (m_alwaysFocusEnabled ? "true" : "false")
                << ",\"globalSpotlight\":" << (m_globalSpotlightEnabled ? "true" : "false")
                << ",\"adaptiveSiteSearch\":" << (m_adaptiveSiteSearchEnabled ? "true" : "false")
                << ",\"useOsAutofill\":" << (m_useOsAutofill ? "true" : "false")
                << ",\"lanSync\":" << (m_lanSyncEnabled ? "true" : "false")
                << ",\"seedTorrentsOnNonMetered\":" << (seedNonMetered ? "true" : "false")
                << ",\"singleNodeDownload\":" << (singleNodeDl ? "true" : "false")
                << ",\"agentBridge\":" << (m_agentBridgeEnabled ? "true" : "false")
                << "}"
                << ",\"shield\":{"
                << "\"ruleCount\":" << m_core.AdblockRuleCount()
                << ",\"youtubeAdblock\":" << (m_youtubeAdblockEnabled ? "true" : "false")
                << ",\"antiAdblockStealth\":" << (m_antiAdblockStealthEnabled ? "true" : "false")
                << ",\"skipTimers\":" << (m_skipTimersEnabled ? "true" : "false")
                << ",\"currentHost\":" << jstr(host)
                << ",\"sitePaused\":" << (shieldPaused ? "true" : "false")
                << "}"
                << ",\"translate\":{"
                << "\"targetLang\":" << jstr(m_translateTargetLang)
                << ",\"pageTranslated\":" << (m_isTranslated ? "true" : "false")
                << ",\"autoTranslateCurrentSite\":" << (autoTr ? "true" : "false")
                << "}"
                << ",\"search\":{"
                << "\"activeEngineId\":" << jstr(activeEng.id)
                << ",\"activeEngine\":{\"id\":" << jstr(activeEng.id)
                << ",\"name\":" << jstr(activeEng.name)
                << ",\"urlTemplate\":" << jstr(activeEng.urlTemplate)
                << ",\"autocompleteSource\":" << jstr(activeEng.autocompleteSource)
                << ",\"isBuiltIn\":" << (activeEng.isBuiltIn ? "true" : "false") << "}"
                << ",\"engines\":[";
            for (size_t i = 0; i < engines.size(); ++i) {
                if (i > 0) oss << ",";
                oss << "{\"id\":" << jstr(engines[i].id)
                    << ",\"name\":" << jstr(engines[i].name)
                    << ",\"urlTemplate\":" << jstr(engines[i].urlTemplate)
                    << ",\"autocompleteSource\":" << jstr(engines[i].autocompleteSource)
                    << ",\"isBuiltIn\":" << (engines[i].isBuiltIn ? "true" : "false") << "}";
            }
            oss << "]}"
                << ",\"dynamicSearch\":{"
                << "\"enabled\":" << (m_adaptiveSiteSearchEnabled ? "true" : "false")
                << ",\"builtInCount\":" << builtIns.size()
                << ",\"learnedSites\":[";
            for (size_t i = 0; i < learned.size(); ++i) {
                if (i > 0) oss << ",";
                oss << "{\"host\":" << jstr(learned[i].host)
                    << ",\"name\":" << jstr(learned[i].siteName)
                    << ",\"urlTemplate\":" << jstr(learned[i].urlTemplate)
                    << ",\"enabled\":" << (!IsSiteSearchDisabledForHost(learned[i].host) ? "true" : "false") << "}";
            }
            oss << "],\"disabledHosts\":[";
            for (size_t i = 0; i < disabledHosts.size(); ++i) {
                if (i > 0) oss << ",";
                oss << jstr(disabledHosts[i]);
            }
            oss << "],\"ignoredHosts\":[";
            for (size_t i = 0; i < ignoredHosts.size(); ++i) {
                if (i > 0) oss << ",";
                oss << jstr(ignoredHosts[i]);
            }
            oss << "]}"
                << ",\"lanPeers\":[";
            for (size_t i = 0; i < peers.size(); ++i) {
                if (i > 0) oss << ",";
                oss << "{\"deviceName\":" << jstr(peers[i].deviceName)
                    << ",\"platform\":" << jstr(peers[i].platform)
                    << ",\"title\":" << jstr(peers[i].title)
                    << ",\"url\":" << jstr(peers[i].url) << "}";
            }
            oss << "]}";
            finish(oss.str());
            return;
        }

        if (cmd->path == "/settings" && cmd->method == "POST") {
            bool wantReload = true;
            TryJsonBool(cmd->body, "reload", wantReload);
            std::vector<std::string> applied;
            bool needUaReload = false;
            bool needShieldReload = false;

            int iv = 0;
            bool bv = false;
            std::string sv;

            if (TryJsonInt(cmd->body, "devicePresetIndex", iv) && iv >= 0 && iv < GetDevicePresetCount()) {
                m_mobileSiteMode = false;
                m_devicePresetIndex = iv;
                SaveDevicePresetIndex(iv);
                ApplyUserAgentToWebView();
                needUaReload = true;
                applied.push_back("devicePresetIndex");
            }
            if (TryJsonInt(cmd->body, "browserPresetIndex", iv) && iv >= 0 && iv < GetBrowserPresetCount()) {
                m_browserPresetIndex = iv;
                SaveBrowserPresetIndex(iv);
                ApplyUserAgentToWebView();
                needUaReload = true;
                applied.push_back("browserPresetIndex");
            }
            if (TryJsonBool(cmd->body, "mobileSite", bv)) {
                if (bv != m_mobileSiteMode) {
                    m_mobileSiteMode = bv;
                    ApplyUserAgentToWebView();
                    needUaReload = true;
                }
                applied.push_back("mobileSite");
            }
            if (TryJsonBool(cmd->body, "sidebarOnRight", bv)) {
                if (bv != m_sidebarOnRight) ToggleSidebarSide();
                applied.push_back("sidebarOnRight");
            }
            if (TryJsonBool(cmd->body, "alwaysFocus", bv)) {
                if (bv != m_alwaysFocusEnabled) ToggleAlwaysFocus();
                applied.push_back("alwaysFocus");
            }
            if (TryJsonBool(cmd->body, "globalSpotlight", bv)) {
                if (bv != m_globalSpotlightEnabled) ToggleGlobalSpotlight();
                applied.push_back("globalSpotlight");
            }
            if (TryJsonBool(cmd->body, "adaptiveSiteSearch", bv)) {
                if (bv != m_adaptiveSiteSearchEnabled) ToggleAdaptiveSiteSearch();
                applied.push_back("adaptiveSiteSearch");
            }
            if (TryJsonBool(cmd->body, "useOsAutofill", bv)) {
                if (bv != m_useOsAutofill) {
                    m_useOsAutofill = bv;
                    SaveOsAutofillEnabled(bv);
                    ApplyAutofillSettingsToWebView();
                    RegisterAutofillInitScript();
                    PushAutofillAccountsForCurrentPage();
                }
                applied.push_back("useOsAutofill");
            }
            if (TryJsonBool(cmd->body, "lanSync", bv)) {
                m_lanSyncEnabled = bv;
                SaveLanSyncEnabled(bv);
                m_core.SyncSetEnabled(bv);
                if (bv && !m_isStartPage && !m_currentUrl.empty()) {
                    m_core.SyncAnnounce(m_currentUrl, m_currentTitle);
                }
                applied.push_back("lanSync");
            }
            if (TryJsonBool(cmd->body, "seedTorrentsOnNonMetered", bv)) {
                SaveSeedTorrentsOnWifiEnabled(bv);
                if (m_downloadManager) m_downloadManager->SetSeedTorrentsOnWifi(bv);
                if (m_downloads) m_downloads->SetSeedTorrentsOnWifi(bv);
                applied.push_back("seedTorrentsOnNonMetered");
            }
            if (TryJsonBool(cmd->body, "singleNodeDownload", bv)) {
                SaveSingleNodeDownloadEnabled(bv);
                if (m_downloadManager) m_downloadManager->SetSingleNodeMode(bv);
                if (m_downloads) m_downloads->SetSingleNodeMode(bv);
                applied.push_back("singleNodeDownload");
            }
            if (TryJsonBool(cmd->body, "youtubeAdblock", bv)) {
                if (bv != m_youtubeAdblockEnabled) {
                    m_youtubeAdblockEnabled = bv;
                    SaveYouTubeAdblockEnabled(bv);
                    SyncYouTubeAdblockFlagToPage();
                    if (IsYouTubeUrl(m_currentUrl)) needShieldReload = true;
                }
                applied.push_back("youtubeAdblock");
            }
            if (TryJsonBool(cmd->body, "antiAdblockStealth", bv)) {
                if (bv != m_antiAdblockStealthEnabled) {
                    m_antiAdblockStealthEnabled = bv;
                    SaveAntiAdblockStealthEnabled(bv);
                    RegisterStealthFlagsInitScript();
                    SyncStealthAndFocusFlagsToPage();
                    needShieldReload = true;
                }
                applied.push_back("antiAdblockStealth");
            }
            if (TryJsonBool(cmd->body, "skipTimers", bv)) {
                if (bv != m_skipTimersEnabled) {
                    m_skipTimersEnabled = bv;
                    SaveSkipTimersEnabled(bv);
                    RegisterStealthFlagsInitScript();
                    SyncStealthAndFocusFlagsToPage();
                    needShieldReload = true;
                }
                applied.push_back("skipTimers");
            }

            std::wstring curHost = m_isStartPage ? L"" : m_core.FormatHost(m_currentUrl);
            std::wstring overrideHost;
            if (TryJsonString(cmd->body, "host", sv) && !sv.empty()) {
                overrideHost = Utf8ToWide(sv);
            }
            std::wstring targetHost = overrideHost.empty() ? curHost : overrideHost;

            if (TryJsonBool(cmd->body, "siteShieldPaused", bv) && !targetHost.empty()) {
                m_core.AdblockSetSitePaused(targetHost, bv);
                SavePausedDomainToggle(targetHost, bv);
                InvalidateRailOnly();
                if (targetHost == curHost) needShieldReload = true;
                applied.push_back("siteShieldPaused");
            }
            if (TryJsonString(cmd->body, "translateTargetLang", sv) && !sv.empty()) {
                m_translateTargetLang = Utf8ToWide(sv);
                SaveTranslateTargetLang(m_translateTargetLang);
                if (m_isTranslated) {
                    SetPageTranslateEnabled(false);
                    SetPageTranslateEnabled(true);
                }
                applied.push_back("translateTargetLang");
            }
            if (TryJsonBool(cmd->body, "autoTranslateSite", bv) && !targetHost.empty()) {
                SetAutoTranslateSite(targetHost, bv);
                if (bv && targetHost == curHost && !m_isTranslated) {
                    SetPageTranslateEnabled(true);
                }
                applied.push_back("autoTranslateSite");
            }
            if (TryJsonBool(cmd->body, "pageTranslated", bv)) {
                SetPageTranslateEnabled(bv);
                applied.push_back("pageTranslated");
            }
            if (TryJsonString(cmd->body, "activeSearchEngineId", sv) && !sv.empty()) {
                std::wstring reqId = Utf8ToWide(sv);
                for (const auto& eng : LoadSearchEngines()) {
                    if (eng.id == reqId) {
                        SaveActiveSearchEngineId(reqId);
                        ApplyActiveSearchEngine();
                        applied.push_back("activeSearchEngineId");
                        break;
                    }
                }
            }

            SyncSettingsPanelState();
            if (m_shield) {
                m_shield->UpdateState(
                    curHost,
                    !curHost.empty() && m_core.AdblockIsSitePaused(curHost),
                    m_youtubeAdblockEnabled,
                    m_antiAdblockStealthEnabled,
                    m_skipTimersEnabled,
                    m_blockedOnPage,
                    m_core.AdblockRuleCount(),
                    m_updatingFilters
                );
            }
            if (wantReload && (needUaReload || needShieldReload) && m_webview && !m_isStartPage) {
                if (m_isShowingErrorPage && !m_lastFailedUrl.empty()) NavigateTo(m_lastFailedUrl);
                else m_webview->Reload();
            }

            std::ostringstream oss;
            oss << "{\"ok\":true,\"applied\":[";
            for (size_t i = 0; i < applied.size(); ++i) {
                if (i > 0) oss << ",";
                oss << jstr8(applied[i]);
            }
            oss << "]}";
            finish(oss.str());
            return;
        }

        if (cmd->path == "/search-engines") {
            std::string action;
            TryJsonString(cmd->body, "action", action);
            if (action == "add") {
                std::string name, tpl, ac;
                TryJsonString(cmd->body, "name", name);
                TryJsonString(cmd->body, "urlTemplate", tpl);
                TryJsonString(cmd->body, "autocomplete", ac);
                if (name.empty() || tpl.empty()) {
                    finish("{\"ok\":false,\"error\":\"missing_name_or_urlTemplate\"}");
                    return;
                }
                std::wstring id = AddCustomSearchEngine(
                    Utf8ToWide(name),
                    Utf8ToWide(tpl),
                    ac == "google" ? L"google" : L"bing"
                );
                bool setActive = false;
                if (TryJsonBool(cmd->body, "setActive", setActive) && setActive && !id.empty()) {
                    SaveActiveSearchEngineId(id);
                }
                ApplyActiveSearchEngine();
                SyncSettingsPanelState();
                finish("{\"ok\":true,\"id\":" + jstr(id) + "}");
                return;
            }
            if (action == "delete") {
                std::string id;
                TryJsonString(cmd->body, "id", id);
                bool removed = !id.empty() && DeleteCustomSearchEngine(Utf8ToWide(id));
                ApplyActiveSearchEngine();
                SyncSettingsPanelState();
                finish(std::string("{\"ok\":") + (removed ? "true" : "false") + "}");
                return;
            }
            if (action == "select") {
                std::string id;
                TryJsonString(cmd->body, "id", id);
                std::wstring reqId = Utf8ToWide(id);
                bool found = false;
                for (const auto& eng : LoadSearchEngines()) {
                    if (eng.id == reqId) {
                        SaveActiveSearchEngineId(reqId);
                        ApplyActiveSearchEngine();
                        SyncSettingsPanelState();
                        found = true;
                        break;
                    }
                }
                finish(std::string("{\"ok\":") + (found ? "true" : "false") + "}");
                return;
            }
            finish("{\"ok\":false,\"error\":\"invalid_action\"}");
            return;
        }

        if (cmd->path == "/dynamic-search") {
            std::string action, hostStr, nameStr, tplStr;
            TryJsonString(cmd->body, "action", action);
            TryJsonString(cmd->body, "host", hostStr);
            TryJsonString(cmd->body, "name", nameStr);
            TryJsonString(cmd->body, "urlTemplate", tplStr);
            std::wstring host = hostStr.empty() ? NormalizeHostForSiteSearch(m_currentUrl) : Utf8ToWide(hostStr);
            if (host.find(L"://") != std::wstring::npos) {
                host = NormalizeHostForSiteSearch(host);
            }
            if (host.empty()) {
                finish("{\"ok\":false,\"error\":\"missing_host\"}");
                return;
            }
            if (action == "enable") {
                SetSiteSearchDisabledForHost(host, false);
                SyncSettingsPanelState();
                finish("{\"ok\":true,\"host\":" + jstr(host) + ",\"enabled\":true}");
                return;
            }
            if (action == "disable") {
                SetSiteSearchDisabledForHost(host, true);
                SyncSettingsPanelState();
                finish("{\"ok\":true,\"host\":" + jstr(host) + ",\"enabled\":false}");
                return;
            }
            if (action == "learn") {
                if (tplStr.empty()) {
                    finish("{\"ok\":false,\"error\":\"missing_urlTemplate\"}");
                    return;
                }
                std::wstring siteName = nameStr.empty() ? host : Utf8ToWide(nameStr);
                SaveLearnedSiteSearch(host, siteName, Utf8ToWide(tplStr));
                SetSiteSearchDisabledForHost(host, false);
                RemoveIgnoredSiteSearchPromptHost(host);
                SyncSettingsPanelState();
                finish("{\"ok\":true,\"host\":" + jstr(host) + "}");
                return;
            }
            if (action == "forget") {
                bool removed = DeleteLearnedSiteSearch(host);
                SyncSettingsPanelState();
                finish(std::string("{\"ok\":") + (removed ? "true" : "false") + ",\"host\":" + jstr(host) + "}");
                return;
            }
            if (action == "ignore") {
                SaveIgnoredSiteSearchPromptHost(host);
                SyncSettingsPanelState();
                finish("{\"ok\":true,\"host\":" + jstr(host) + "}");
                return;
            }
            if (action == "unignore") {
                bool removed = RemoveIgnoredSiteSearchPromptHost(host);
                SyncSettingsPanelState();
                finish(std::string("{\"ok\":") + (removed ? "true" : "false") + ",\"host\":" + jstr(host) + "}");
                return;
            }
            finish("{\"ok\":false,\"error\":\"invalid_action\"}");
            return;
        }

        if (cmd->path == "/history" && cmd->method == "GET") {
            int limit = 100;
            std::string limStr = GetQueryParamUtf8(cmd->query, "limit");
            if (!limStr.empty()) {
                int parsed = std::atoi(limStr.c_str());
                if (parsed > 0) limit = (std::min)(500, parsed);
            }
            std::wstring qFilter = Utf8ToWide(GetQueryParamUtf8(cmd->query, "q"));
            auto all = LoadHistoryEntries(500);
            std::vector<HistoryEntry> filtered;
            for (const auto& h : all) {
                if (!qFilter.empty() && !ContainsCaseInsensitiveW(h.title, qFilter) && !ContainsCaseInsensitiveW(h.url, qFilter)) {
                    continue;
                }
                filtered.push_back(h);
                if (static_cast<int>(filtered.size()) >= limit) break;
            }
            std::ostringstream oss;
            oss << "{\"ok\":true,\"count\":" << filtered.size() << ",\"items\":[";
            for (size_t i = 0; i < filtered.size(); ++i) {
                if (i > 0) oss << ",";
                oss << "{\"title\":" << jstr(filtered[i].title)
                    << ",\"url\":" << jstr(filtered[i].url)
                    << ",\"timeLabel\":" << jstr(filtered[i].timeLabel) << "}";
            }
            oss << "],\"sessionIndex\":" << m_sessionIndex << ",\"sessionHistory\":[";
            for (size_t i = 0; i < m_sessionHistory.size(); ++i) {
                if (i > 0) oss << ",";
                oss << "{\"title\":" << jstr(m_sessionHistory[i].title)
                    << ",\"url\":" << jstr(m_sessionHistory[i].url) << "}";
            }
            oss << "]}";
            finish(oss.str());
            return;
        }

        if (cmd->path == "/history/clear") {
            ClearHistoryEntries();
            finish("{\"ok\":true}");
            return;
        }

        if (cmd->path == "/bookmarks" && cmd->method == "GET") {
            int limit = 200;
            std::string limStr = GetQueryParamUtf8(cmd->query, "limit");
            if (!limStr.empty()) {
                int parsed = std::atoi(limStr.c_str());
                if (parsed > 0) limit = (std::min)(500, parsed);
            }
            std::wstring qFilter = Utf8ToWide(GetQueryParamUtf8(cmd->query, "q"));
            auto all = LoadBookmarkEntries(500);
            std::vector<BookmarkEntry> filtered;
            for (const auto& b : all) {
                if (!qFilter.empty() && !ContainsCaseInsensitiveW(b.title, qFilter) && !ContainsCaseInsensitiveW(b.url, qFilter)) {
                    continue;
                }
                filtered.push_back(b);
                if (static_cast<int>(filtered.size()) >= limit) break;
            }
            std::ostringstream oss;
            oss << "{\"ok\":true,\"count\":" << filtered.size() << ",\"items\":[";
            for (size_t i = 0; i < filtered.size(); ++i) {
                if (i > 0) oss << ",";
                oss << "{\"title\":" << jstr(filtered[i].title)
                    << ",\"url\":" << jstr(filtered[i].url) << "}";
            }
            oss << "]}";
            finish(oss.str());
            return;
        }

        if (cmd->path == "/bookmarks" && cmd->method == "POST") {
            std::string action, urlStr, titleStr;
            TryJsonString(cmd->body, "action", action);
            TryJsonString(cmd->body, "url", urlStr);
            TryJsonString(cmd->body, "title", titleStr);
            if (action.empty() || action == "add") {
                std::wstring targetUrl = urlStr.empty() ? (m_isStartPage ? L"" : m_currentUrl) : Utf8ToWide(urlStr);
                std::wstring targetTitle = titleStr.empty() ? (urlStr.empty() ? m_currentTitle : targetUrl) : Utf8ToWide(titleStr);
                bool ok = AddBookmarkEntry(targetTitle, targetUrl);
                finish(std::string("{\"ok\":") + (ok ? "true" : "false") + ",\"url\":" + jstr(targetUrl) + "}");
                return;
            }
            if (action == "delete") {
                std::wstring targetUrl = urlStr.empty() ? (m_isStartPage ? L"" : m_currentUrl) : Utf8ToWide(urlStr);
                bool ok = DeleteBookmarkEntry(targetUrl);
                finish(std::string("{\"ok\":") + (ok ? "true" : "false") + ",\"url\":" + jstr(targetUrl) + "}");
                return;
            }
            finish("{\"ok\":false,\"error\":\"invalid_action\"}");
            return;
        }

        if (cmd->path == "/downloads" && cmd->method == "GET") {
            if (!m_downloadManager) {
                finish("{\"ok\":false,\"error\":\"no_download_manager\"}");
                return;
            }
            auto snaps = m_downloadManager->GetSnapshots();
            std::ostringstream oss;
            oss << "{\"ok\":true"
                << ",\"downloadsFolder\":" << jstr(m_downloadManager->GetDownloadsFolder())
                << ",\"seedOnNonMetered\":" << (m_downloadManager->IsSeedTorrentsOnWifiEnabled() ? "true" : "false")
                << ",\"singleNodeDownload\":" << (m_downloadManager->IsSingleNodeModeEnabled() ? "true" : "false")
                << ",\"unmeteredNetwork\":" << (m_downloadManager->IsWifiUnmeteredForSeeding() ? "true" : "false")
                << ",\"recapturingId\":" << m_recaptureDownloadId
                << ",\"count\":" << snaps.size()
                << ",\"items\":[";
            for (size_t i = 0; i < snaps.size(); ++i) {
                const auto& d = snaps[i];
                if (i > 0) oss << ",";
                oss << "{\"id\":" << d.id
                    << ",\"filename\":" << jstr(d.filename)
                    << ",\"url\":" << jstr(d.url)
                    << ",\"sourcePageUrl\":" << jstr(d.sourcePageUrl)
                    << ",\"savePath\":" << jstr(d.savePath)
                    << ",\"status\":\"" << DownloadStatusLabel(d.status) << "\""
                    << ",\"downloadedBytes\":" << d.downloadedBytes
                    << ",\"totalBytes\":" << d.totalBytes
                    << ",\"speedBytesPerSec\":" << FormatJsonDouble(d.speedBytesPerSec)
                    << ",\"uploadSpeedBytesPerSec\":" << FormatJsonDouble(d.uploadSpeedBytesPerSec)
                    << ",\"peers\":" << d.peerCount
                    << ",\"isTorrent\":" << (d.isTorrent ? "true" : "false")
                    << ",\"isSeeding\":" << (d.isSeeding ? "true" : "false")
                    << ",\"fileMissing\":" << (d.fileMissing ? "true" : "false")
                    << ",\"statusDetail\":" << jstr(d.statusDetail)
                    << ",\"errorMessage\":" << jstr(d.errorMessage)
                    << "}";
            }
            oss << "]}";
            finish(oss.str());
            return;
        }

        if (cmd->path == "/downloads/start") {
            if (!m_downloadManager) {
                finish("{\"ok\":false,\"error\":\"no_download_manager\"}");
                return;
            }
            std::string torrentSrc, ytUrl, httpUrl, filename, format, title;
            if (TryJsonString(cmd->body, "torrent", torrentSrc) && !torrentSrc.empty()) {
                int id = m_downloadManager->StartTorrentDownload(Utf8ToWide(torrentSrc));
                finish(id > 0
                    ? ("{\"ok\":true,\"kind\":\"torrent\",\"id\":" + std::to_string(id) + "}")
                    : "{\"ok\":false,\"error\":\"torrent_start_failed\"}");
                return;
            }
            if (TryJsonString(cmd->body, "youtubeUrl", ytUrl) && !ytUrl.empty()) {
                TryJsonString(cmd->body, "format", format);
                TryJsonString(cmd->body, "title", title);
                std::wstring fmt = format.empty() ? L"mp4" : Utf8ToWide(format);
                int id = m_downloadManager->StartYouTubeDownload(Utf8ToWide(ytUrl), Utf8ToWide(title), fmt);
                finish(id > 0
                    ? ("{\"ok\":true,\"kind\":\"youtube\",\"id\":" + std::to_string(id) + "}")
                    : "{\"ok\":false,\"error\":\"youtube_start_failed\"}");
                return;
            }
            if (!TryJsonString(cmd->body, "url", httpUrl)) {
                httpUrl = TrimUtf8(cmd->body);
            }
            if (httpUrl.empty()) {
                finish("{\"ok\":false,\"error\":\"missing_url\"}");
                return;
            }
            TryJsonString(cmd->body, "filename", filename);
            int effDevice = m_mobileSiteMode ? 4 : m_devicePresetIndex;
            std::wstring ua = ComposeUserAgent(effDevice, m_browserPresetIndex);
            int id = m_downloadManager->StartDownload(Utf8ToWide(httpUrl), Utf8ToWide(filename), ua, L"");
            finish(id > 0
                ? ("{\"ok\":true,\"kind\":\"http\",\"id\":" + std::to_string(id) + "}")
                : "{\"ok\":false,\"error\":\"download_start_failed\"}");
            return;
        }

        if (cmd->path == "/downloads/action") {
            if (!m_downloadManager) {
                finish("{\"ok\":false,\"error\":\"no_download_manager\"}");
                return;
            }
            std::string action;
            int id = 0;
            TryJsonString(cmd->body, "action", action);
            TryJsonInt(cmd->body, "id", id);
            if (action == "clear_finished") {
                m_downloadManager->ClearFinished();
                finish("{\"ok\":true}");
                return;
            }
            if (id <= 0) {
                finish("{\"ok\":false,\"error\":\"missing_id\"}");
                return;
            }
            if (action == "pause") m_downloadManager->PauseDownload(id);
            else if (action == "resume") m_downloadManager->ResumeDownload(id);
            else if (action == "cancel") m_downloadManager->CancelDownload(id);
            else if (action == "retry") m_downloadManager->RetryDownload(id);
            else if (action == "remove") m_downloadManager->RemoveDownload(id);
            else if (action == "recapture") StartRecaptureDownload(id);
            else {
                finish("{\"ok\":false,\"error\":\"invalid_action\"}");
                return;
            }
            finish("{\"ok\":true,\"id\":" + std::to_string(id) + ",\"action\":" + jstr8(action) + "}");
            return;
        }

        if (cmd->path == "/find") {
            std::string action, queryStr;
            TryJsonString(cmd->body, "action", action);
            if (action == "next") {
                StepFindInPage(true);
                finish("{\"ok\":true,\"action\":\"next\"}");
                return;
            }
            if (action == "prev") {
                StepFindInPage(false);
                finish("{\"ok\":true,\"action\":\"prev\"}");
                return;
            }
            if (action == "clear") {
                ClearFindInPage();
                if (m_findBar && m_findBar->IsVisible()) m_findBar->Hide();
                finish("{\"ok\":true,\"action\":\"clear\"}");
                return;
            }
            if (!TryJsonString(cmd->body, "query", queryStr)) {
                queryStr = TrimUtf8(cmd->body);
            }
            RunFindInPage(Utf8ToWide(queryStr));
            finish("{\"ok\":true,\"query\":" + jstr8(queryStr) + "}");
            return;
        }

        if (cmd->path == "/scripts" && cmd->method == "GET") {
            auto scripts = LoadUserScripts();
            std::wstring url = m_isStartPage ? L"" : m_currentUrl;
            std::ostringstream oss;
            oss << "{\"ok\":true,\"count\":" << scripts.size() << ",\"items\":[";
            for (size_t i = 0; i < scripts.size(); ++i) {
                if (i > 0) oss << ",";
                oss << "{\"id\":" << jstr(scripts[i].id)
                    << ",\"name\":" << jstr(scripts[i].name)
                    << ",\"isCss\":" << (scripts[i].isCss ? "true" : "false")
                    << ",\"enabled\":" << (scripts[i].enabled ? "true" : "false")
                    << ",\"matchLabel\":" << jstr(scripts[i].matchLabel)
                    << ",\"matchesCurrentPage\":" << (!url.empty() && DoesScriptMatchUrl(scripts[i], url) ? "true" : "false")
                    << "}";
            }
            oss << "]}";
            finish(oss.str());
            return;
        }

        if (cmd->path == "/scripts/toggle") {
            std::string id;
            bool enabled = false;
            if (!TryJsonString(cmd->body, "id", id) || id.empty() || !TryJsonBool(cmd->body, "enabled", enabled)) {
                finish("{\"ok\":false,\"error\":\"missing_id_or_enabled\"}");
                return;
            }
            HandleScriptToggle(Utf8ToWide(id), enabled);
            finish("{\"ok\":true,\"id\":" + jstr8(id) + ",\"enabled\":" + (enabled ? "true" : "false") + "}");
            return;
        }

        if (cmd->path == "/shield/update-filters") {
            StartFilterListUpdate();
            finish("{\"ok\":true,\"started\":true}");
            return;
        }

        if (cmd->path == "/eval") {
            if (!m_webview) {
                finish("{\"ok\":false,\"error\":\"no_webview\"}");
                return;
            }
            std::wstring js = Utf8ToWide(cmd->body);
            auto* cb = MakeCallback<
                ICoreWebView2ExecuteScriptCompletedHandler,
                HRESULT,
                LPCWSTR
            >([cmd](HRESULT hr, LPCWSTR resultJson) -> HRESULT {
                if (SUCCEEDED(hr) && resultJson) {
                    cmd->Complete("{\"ok\":true,\"result\":" + WideToUtf8(resultJson) + "}");
                } else {
                    cmd->Complete("{\"ok\":false,\"error\":\"eval_failed\"}");
                }
                return S_OK;
            });
            if (FAILED(m_webview->ExecuteScript(js.c_str(), cb))) {
                cb->Release();
                finish("{\"ok\":false,\"error\":\"eval_dispatch_failed\"}");
                return;
            }
            cb->Release();
            return;
        }
        if (cmd->path == "/screenshot") {
            if (!m_webview) {
                finish("{\"ok\":false,\"error\":\"no_webview\"}");
                return;
            }
            std::wstring outPath = GetAppDataRoot() + L"\\last_capture.png";
            IStream* stream = nullptr;
            if (FAILED(SHCreateStreamOnFileEx(
                    outPath.c_str(),
                    STGM_CREATE | STGM_WRITE | STGM_SHARE_DENY_WRITE,
                    FILE_ATTRIBUTE_NORMAL,
                    TRUE,
                    nullptr,
                    &stream)) || !stream) {
                finish("{\"ok\":false,\"error\":\"file_open_failed\"}");
                return;
            }
            auto* cb = MakeCallback1<
                ICoreWebView2CapturePreviewCompletedHandler,
                HRESULT
            >([cmd, stream, outPath](HRESULT hr) -> HRESULT {
                stream->Commit(STGC_DEFAULT);
                stream->Release();
                if (SUCCEEDED(hr)) {
                    cmd->Complete("{\"ok\":true,\"path\":\"" + JsonEscapeUtf8(WideToUtf8(outPath)) + "\"}");
                } else {
                    cmd->Complete("{\"ok\":false,\"error\":\"capture_failed\"}");
                }
                return S_OK;
            });
            if (FAILED(m_webview->CapturePreview(COREWEBVIEW2_CAPTURE_PREVIEW_IMAGE_FORMAT_PNG, stream, cb))) {
                cb->Release();
                stream->Release();
                finish("{\"ok\":false,\"error\":\"capture_dispatch_failed\"}");
                return;
            }
            cb->Release();
            return;
        }
        finish("{\"ok\":false,\"error\":\"unknown_endpoint\"}");
    }

    bool IsYouTubeUrl(const std::wstring& url) const {
        std::wstring dom = ExtractRegistrableDomain(url);
        return dom == L"youtube.com" || dom == L"youtu.be";
    }

    bool IsAuthBypassUrl(const std::wstring& url) const {
        if (url.empty()) return false;
        std::wstring lower = url;
        for (auto& ch : lower) ch = static_cast<wchar_t>(towlower(ch));
        return lower.find(L"://accounts.google.") != std::wstring::npos ||
               lower.find(L"://login.microsoftonline.com") != std::wstring::npos ||
               lower.find(L"://login.live.com") != std::wstring::npos ||
               lower.find(L"://account.live.com") != std::wstring::npos ||
               lower.find(L"://account.microsoft.com") != std::wstring::npos ||
               lower.find(L".msauth.net/") != std::wstring::npos ||
               lower.find(L".msftauth.net/") != std::wstring::npos ||
               lower.find(L"bing.com/fd/auth/") != std::wstring::npos ||
               lower.find(L"bing.com/identity/") != std::wstring::npos;
    }

    bool IsPopupAdBlocked(const std::wstring& targetUrl, const std::wstring& pageUrl) const {
        if (targetUrl.empty()) return false;
        if (targetUrl.rfind(L"http://", 0) != 0 && targetUrl.rfind(L"https://", 0) != 0) return false;
        if (IsAuthBypassUrl(targetUrl) || IsAuthBypassUrl(pageUrl)) return false;
        std::wstring pageHost = m_core.FormatHost(pageUrl);
        if (!pageHost.empty() && m_core.AdblockIsSitePaused(pageHost)) return false;
        std::wstring lower = targetUrl;
        for (auto& ch : lower) ch = static_cast<wchar_t>(towlower(ch));
        if (lower.find(L"ag_custom_domain=") != std::wstring::npos ||
            lower.find(L"adbuster_") != std::wstring::npos) {
            return true;
        }
        // ResourceType::Popup = 8
        return m_core.AdblockShouldBlock(targetUrl, pageUrl, 8);
    }

    void UpdateWebViewDefaultBackground(bool darkCanvas) {
        if (!m_controller) return;
        ICoreWebView2Controller2* ctrl2 = nullptr;
        if (SUCCEEDED(m_controller->QueryInterface(IID_PPV_ARGS(&ctrl2))) && ctrl2) {
            // Normal web pages expect the standard W3C white canvas (#FFFFFF) when html/body omits background.
            // Start page and custom error page use dark backgrounds (#000000 / #0d0e12).
            COREWEBVIEW2_COLOR bg = darkCanvas
                ? COREWEBVIEW2_COLOR{ 255, 0x0d, 0x0e, 0x12 }
                : COREWEBVIEW2_COLOR{ 255, 0xFF, 0xFF, 0xFF };
            ctrl2->put_DefaultBackgroundColor(bg);
            ctrl2->Release();
        }
    }

    void SyncPopunderShieldFlagToPage() {
        if (!m_webview || m_isStartPage) return;
        std::wstring host = m_core.FormatHost(m_currentUrl);
        bool paused = !host.empty() && m_core.AdblockIsSitePaused(host);
        std::wstring js = std::wstring(L"window.__nanamiShieldPaused = ") +
            (paused ? L"true;" : L"false;");
        m_webview->ExecuteScript(js.c_str(), nullptr);
    }

    bool ShouldBlockYouTubeNow() const {
        return m_youtubeAdblockEnabled && !m_core.AdblockIsSitePaused(L"youtube.com");
    }

    void SyncYouTubeAdblockFlagToPage() {
        if (!m_webview || m_isStartPage || !IsYouTubeUrl(m_currentUrl)) return;
        std::wstring js = std::wstring(L"window.__nanamiYtAdblockEnabled = ") +
            (ShouldBlockYouTubeNow() ? L"true;" : L"false;");
        m_webview->ExecuteScript(js.c_str(), nullptr);
    }

    static const wchar_t* GetCompatStubBodyBase64(const std::wstring& url, int rt, bool stealthEnabled) {
        if (rt != 2 && rt != 5) return nullptr;
        std::wstring low = url;
        for (auto& ch : low) ch = static_cast<wchar_t>(towlower(ch));
        // Harmless uBlock/AdGuard-style redirect shims so blocked trackers/Funding Choices never deadlock page loaders
        if (low.find(L"fundingchoicesmessages") != std::wstring::npos) {
            return L"KGZ1bmN0aW9uKCl7dmFyIHc9d2luZG93LGc9dy5nb29nbGVmYz13Lmdvb2dsZWZjfHx7fTtnLmNjcGE9Zy5jY3BhfHx7fTtnLkFkQmxvY2tlclN0YXR1c0VudW09e1VOS05PV046MCxFWFRFTlNJT05fTEVWRUxfQURfQkxPQ0tFUjoxLE5FVFdPUktfTEVWRUxfQURfQkxPQ0tFUjoyLE5PX0FEX0JMT0NLRVI6M307Zy5nZXRBZEJsb2NrZXJTdGF0dXM9ZnVuY3Rpb24oKXtyZXR1cm4gMzt9O2cuc2hvd1Jldm9jYXRpb25NZXNzYWdlPWZ1bmN0aW9uKCl7fTt2YXIgcnVuPWZ1bmN0aW9uKHgpe3RyeXtpZih0eXBlb2YgeD09PSJmdW5jdGlvbiIpc2V0VGltZW91dCh4LDApO2Vsc2UgaWYoeCYmdHlwZW9mIHguQURfQkxPQ0tfREFUQV9SRUFEWT09PSJmdW5jdGlvbiIpc2V0VGltZW91dCh4LkFEX0JMT0NLX0RBVEFfUkVBRFksMCk7fWNhdGNoKGUpe319O3ZhciBxPUFycmF5LmlzQXJyYXkoZy5jYWxsYmFja1F1ZXVlKT9nLmNhbGxiYWNrUXVldWUuc2xpY2UoKTpbXTtnLmNhbGxiYWNrUXVldWU9e3B1c2g6ZnVuY3Rpb24oKXtmb3IodmFyIGk9MDtpPGFyZ3VtZW50cy5sZW5ndGg7aSsrKXJ1bihhcmd1bWVudHNbaV0pO3JldHVybiAwO319O2Zvcih2YXIgaT0wO2k8cS5sZW5ndGg7aSsrKXJ1bihxW2ldKTt9KSgpOw==";
        }
        if (rt == 2 && low.find(L"trackjs.com") != std::wstring::npos) {
            return L"d2luZG93LlRyYWNrSlM9d2luZG93LlRyYWNrSlN8fHtpbnN0YWxsOmZ1bmN0aW9uKCl7fSxjb25maWd1cmU6ZnVuY3Rpb24oKXt9LHRyYWNrOmZ1bmN0aW9uKCl7fSxhdHRlbXB0OmZ1bmN0aW9uKGYpe3JldHVybiB0eXBlb2YgZj09PSJmdW5jdGlvbiI/ZigpOnVuZGVmaW5lZDt9LGNvbnNvbGU6e2xvZzpmdW5jdGlvbigpe30sd2FybjpmdW5jdGlvbigpe30sZXJyb3I6ZnVuY3Rpb24oKXt9fX07";
        }
        if (rt == 2 && (low.find(L"fingerprint2") != std::wstring::npos || low.find(L"fingerprintjs2") != std::wstring::npos)) {
            return L"KGZ1bmN0aW9uKCl7dmFyIEY9d2luZG93LkZpbmdlcnByaW50Mj13aW5kb3cuRmluZ2VycHJpbnQyfHxmdW5jdGlvbigpe307Ri5nZXQ9ZnVuY3Rpb24obyxjKXt2YXIgZj10eXBlb2Ygbz09PSJmdW5jdGlvbiI/bzpjO2lmKHR5cGVvZiBmPT09ImZ1bmN0aW9uIilzZXRUaW1lb3V0KGZ1bmN0aW9uKCl7ZihbXSk7fSwwKTt9O0YuZ2V0VjE4PWZ1bmN0aW9uKG8sYyl7dmFyIGY9dHlwZW9mIG89PT0iZnVuY3Rpb24iP286YztpZih0eXBlb2YgZj09PSJmdW5jdGlvbiIpc2V0VGltZW91dChmdW5jdGlvbigpe2YoIjAwMDAwMDAwMDAwMDAwMDAwMDAwMDAwMDAwMDAwMDAwIixbXSk7fSwwKTt9O0YueDY0aGFzaDEyOD1mdW5jdGlvbigpe3JldHVybiIwMDAwMDAwMDAwMDAwMDAwMDAwMDAwMDAwMDAwMDAwMCI7fTtGLnByb3RvdHlwZS5nZXQ9ZnVuY3Rpb24oZil7aWYodHlwZW9mIGY9PT0iZnVuY3Rpb24iKXNldFRpbWVvdXQoZnVuY3Rpb24oKXtmKCIwMDAwMDAwMDAwMDAwMDAwMDAwMDAwMDAwMDAwMDAwMCIsW10pO30sMCk7fTt9KSgpOw==";
        }
        if (low.find(L"c.adsco.re") != std::wstring::npos) {
            return L"d2luZG93LkFkc2NvcmVJbml0PXdpbmRvdy5BZHNjb3JlSW5pdHx8ZnVuY3Rpb24oayxvKXtpZihvJiZ0eXBlb2Ygby5jYWxsYmFjaz09PSJmdW5jdGlvbiIpdHJ5e28uY2FsbGJhY2soe2Vycm9yOjAsc2lnbmF0dXJlOiIifSk7fWNhdGNoKGUpe319Ow==";
        }
        if (low.find(L"adsbygoogle") != std::wstring::npos) {
            return L"d2luZG93LmNhblJ1bkFkcz10cnVlO3dpbmRvdy5pc0FkQmxvY2tBY3RpdmU9ZmFsc2U7d2luZG93Lmdvb2dsZV9hZF9zdGF0dXM9MTt3aW5kb3cuYWRzYnlnb29nbGU9d2luZG93LmFkc2J5Z29vZ2xlfHx7bG9hZGVkOnRydWUscHVzaDpmdW5jdGlvbigpe319Ow==";
        }
        if (stealthEnabled && IsStealthBaitScriptUrl(url)) {
            return L"d2luZG93LmNhblJ1bkFkcz10cnVlO3dpbmRvdy5pc0FkQmxvY2tBY3RpdmU9ZmFsc2U7d2luZG93Lmdvb2dsZV9hZF9zdGF0dXM9MTt3aW5kb3cuYWRzYnlnb29nbGU9d2luZG93LmFkc2J5Z29vZ2xlfHx7bG9hZGVkOnRydWUscHVzaDpmdW5jdGlvbigpe319Ow==";
        }
        return nullptr;
    }

    static bool IsStealthBaitScriptUrl(const std::wstring& url) {
        std::wstring low = url;
        for (auto& ch : low) ch = static_cast<wchar_t>(towlower(ch));
        return low.find(L"adsbygoogle") != std::wstring::npos ||
               low.find(L"/ads.js") != std::wstring::npos ||
               low.find(L"/pagead.js") != std::wstring::npos ||
               low.find(L"/show_ads.js") != std::wstring::npos ||
               low.find(L"/prebid.js") != std::wstring::npos ||
               low.find(L"/adframe.js") != std::wstring::npos ||
               low.find(L"/gpt.js") != std::wstring::npos ||
               low.find(L"fundingchoicesmessages") != std::wstring::npos ||
               low.find(L"adblock") != std::wstring::npos ||
               low.find(L"admiral") != std::wstring::npos;
    }

    void RegisterStealthFlagsInitScript() {
        if (!m_webview) return;
        if (!m_stealthFlagsInitScriptId.empty()) {
            m_webview->RemoveScriptToExecuteOnDocumentCreated(m_stealthFlagsInitScriptId.c_str());
            m_stealthFlagsInitScriptId.clear();
        }
        uint64_t gen = ++m_stealthFlagsGen;
        std::wstring js = std::wstring(L"window.__nanamiAntiAdblockStealth = ") +
            (m_antiAdblockStealthEnabled ? L"true;" : L"false;") +
            L"window.__nanamiSkipTimers = " +
            (m_skipTimersEnabled ? L"true;" : L"false;") +
            L"window.__nanamiAlwaysInFocus = " +
            (m_alwaysFocusEnabled ? L"true;" : L"false;");
        auto* cb = MakeCallback<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler, HRESULT, LPCWSTR>(
            [this, gen](HRESULT hr, LPCWSTR id) -> HRESULT {
                if (SUCCEEDED(hr) && id) {
                    if (gen == m_stealthFlagsGen) {
                        m_stealthFlagsInitScriptId = id;
                    } else if (m_webview) {
                        m_webview->RemoveScriptToExecuteOnDocumentCreated(id);
                    }
                }
                return S_OK;
            });
        m_webview->AddScriptToExecuteOnDocumentCreated(js.c_str(), cb);
        cb->Release();
    }

    void SyncStealthAndFocusFlagsToPage() {
        if (!m_webview || m_isStartPage) return;
        std::wstring js = std::wstring(L"window.__nanamiAntiAdblockStealth = ") +
            (m_antiAdblockStealthEnabled ? L"true;" : L"false;") +
            L"window.__nanamiSkipTimers = " +
            (m_skipTimersEnabled ? L"true;" : L"false;") +
            L"window.__nanamiAlwaysInFocus = " +
            (m_alwaysFocusEnabled ? L"true;" : L"false;");
        m_webview->ExecuteScript(js.c_str(), nullptr);
    }

    void ToggleAntiAdblockStealth() {
        m_antiAdblockStealthEnabled = !m_antiAdblockStealthEnabled;
        SaveAntiAdblockStealthEnabled(m_antiAdblockStealthEnabled);
        RegisterStealthFlagsInitScript();
        SyncStealthAndFocusFlagsToPage();
        std::wstring host = m_isStartPage ? L"" : m_core.FormatHost(m_currentUrl);
        if (m_shield) {
            m_shield->UpdateState(host, !host.empty() && m_core.AdblockIsSitePaused(host), m_youtubeAdblockEnabled, m_antiAdblockStealthEnabled, m_skipTimersEnabled, m_blockedOnPage, m_core.AdblockRuleCount(), m_updatingFilters);
        }
        if (m_webview && !m_isStartPage && !m_isShowingErrorPage) {
            m_webview->Reload();
        }
    }

    void ToggleSkipTimers() {
        m_skipTimersEnabled = !m_skipTimersEnabled;
        SaveSkipTimersEnabled(m_skipTimersEnabled);
        RegisterStealthFlagsInitScript();
        SyncStealthAndFocusFlagsToPage();
        std::wstring host = m_isStartPage ? L"" : m_core.FormatHost(m_currentUrl);
        if (m_shield) {
            m_shield->UpdateState(host, !host.empty() && m_core.AdblockIsSitePaused(host), m_youtubeAdblockEnabled, m_antiAdblockStealthEnabled, m_skipTimersEnabled, m_blockedOnPage, m_core.AdblockRuleCount(), m_updatingFilters);
        }
        if (m_webview && !m_isStartPage && !m_isShowingErrorPage) {
            m_webview->Reload();
        }
    }

    void ToggleYouTubeAdblock() {
        m_youtubeAdblockEnabled = !m_youtubeAdblockEnabled;
        SaveYouTubeAdblockEnabled(m_youtubeAdblockEnabled);
        std::wstring host = m_isStartPage ? L"" : m_core.FormatHost(m_currentUrl);
        if (m_shield) {
            m_shield->UpdateState(host, !host.empty() && m_core.AdblockIsSitePaused(host), m_youtubeAdblockEnabled, m_antiAdblockStealthEnabled, m_skipTimersEnabled, m_blockedOnPage, m_core.AdblockRuleCount(), m_updatingFilters);
        }
        SyncYouTubeAdblockFlagToPage();
        if (m_webview && !m_isStartPage && IsYouTubeUrl(m_currentUrl)) {
            m_webview->Reload();
        }
    }

    void ToggleShieldForCurrentSite() {
        if (m_isStartPage || m_currentUrl.empty()) return;
        if (m_currentUrl.rfind(L"http://", 0) != 0 && m_currentUrl.rfind(L"https://", 0) != 0) return;
        std::wstring host = m_core.FormatHost(m_currentUrl);
        if (host.empty()) return;
        bool nowPaused = !m_core.AdblockIsSitePaused(host);
        m_core.AdblockSetSitePaused(host, nowPaused);
        SavePausedDomainToggle(host, nowPaused);
        if (m_shield) {
            m_shield->UpdateState(host, nowPaused, m_youtubeAdblockEnabled, m_antiAdblockStealthEnabled, m_skipTimersEnabled, m_blockedOnPage, m_core.AdblockRuleCount(), m_updatingFilters);
        }
        InvalidateRailOnly();
        if (m_webview) m_webview->Reload();
    }

    void StartFilterListUpdate() {
        if (m_updatingFilters) return;
        m_updatingFilters = true;
        std::wstring host = m_isStartPage ? L"" : m_core.FormatHost(m_currentUrl);
        if (m_shield) {
            m_shield->UpdateState(host, !host.empty() && m_core.AdblockIsSitePaused(host), m_youtubeAdblockEnabled, m_antiAdblockStealthEnabled, m_skipTimersEnabled, m_blockedOnPage, m_core.AdblockRuleCount(), true);
        }

        HWND targetHwnd = m_hwnd;
        auto coreKeep = m_corePtr;
        std::thread([targetHwnd, coreKeep]() {
            DownloadAndReloadOfficialFilters(*coreKeep);
            if (IsWindow(targetHwnd)) {
                PostMessageW(targetHwnd, WM_APP_FILTERS_READY, 0, 0);
            }
        }).detach();
    }

    void InjectCosmeticCss() {
        if (!m_webview || m_isStartPage || m_currentUrl.empty()) return;
        if (m_currentUrl.rfind(L"http://", 0) != 0 && m_currentUrl.rfind(L"https://", 0) != 0) return;
        if (IsYouTubeUrl(m_currentUrl) && !ShouldBlockYouTubeNow()) return;
        std::wstring css = m_core.AdblockGetCosmeticCss(m_currentUrl);
        if (css.empty()) return;

        std::wstring script = L"(() => {"
            L"if (document.contentType && /^(image|video|audio)\\//i.test(document.contentType)) return;"
            L"let s = document.getElementById('nanami-shield-css');"
            L"if (!s) { s = document.createElement('style'); s.id = 'nanami-shield-css'; (document.head || document.documentElement).appendChild(s); }"
            L"s.textContent = '" + EscapeJsString(css) + L"';"
            L"})();";
        m_webview->ExecuteScript(script.c_str(), nullptr);
    }

    int CountRunningScripts() const {
        if (m_isStartPage || m_currentUrl.empty()) return 0;
        int n = 0;
        for (const auto& s : m_cachedScripts) {
            if (s.enabled && DoesScriptMatchUrl(s, m_currentUrl)) ++n;
        }
        return n;
    }

    void InjectUserScripts(bool reloadDisk) {
        if (reloadDisk) m_cachedScripts = LoadUserScripts();
        if (!m_webview || m_isStartPage || m_currentUrl.empty()) return;

        for (const auto& s : m_cachedScripts) {
            std::wstring safeId;
            for (wchar_t ch : s.id) {
                if ((ch >= L'a' && ch <= L'z') || (ch >= L'A' && ch <= L'Z') || (ch >= L'0' && ch <= L'9')) safeId.push_back(ch);
                else safeId.push_back(L'_');
            }
            bool match = s.enabled && DoesScriptMatchUrl(s, m_currentUrl);
            if (s.isCss) {
                if (match) {
                    std::wstring js = L"(() => {"
                        L"const id = 'nanami-us-" + safeId + L"';"
                        L"let el = document.getElementById(id);"
                        L"if (!el) { el = document.createElement('style'); el.id = id; (document.head || document.documentElement).appendChild(el); }"
                        L"el.textContent = '" + EscapeJsString(s.code) + L"';"
                        L"})();";
                    m_webview->ExecuteScript(js.c_str(), nullptr);
                } else {
                    std::wstring js = L"(() => { const el = document.getElementById('nanami-us-" + safeId + L"'); if (el) el.remove(); })();";
                    m_webview->ExecuteScript(js.c_str(), nullptr);
                }
            } else if (match) {
                std::wstring js = L"(() => {"
                    L"window.__nanamiRanScripts = window.__nanamiRanScripts || {};"
                    L"if (window.__nanamiRanScripts['" + safeId + L"']) return;"
                    L"window.__nanamiRanScripts['" + safeId + L"'] = true;"
                    L"const GM_addStyle = (css) => { const st = document.createElement('style'); st.textContent = String(css || ''); (document.head || document.documentElement).appendChild(st); return st; };"
                    L"const GM_getValue = (k, d) => { try { const v = localStorage.getItem('__nanami_gm_' + k); return v === null ? d : JSON.parse(v); } catch { return d; } };"
                    L"const GM_setValue = (k, v) => { try { localStorage.setItem('__nanami_gm_' + k, JSON.stringify(v)); } catch {} };"
                    L"try {\n" + s.code + L"\n} catch (err) { console.error('[Nanami Script]', '" + EscapeJsString(s.name) + L"', err); }"
                    L"})();";
                m_webview->ExecuteScript(js.c_str(), nullptr);
            }
        }
        InvalidateRailOnly();
    }

    void RefreshScriptsAndReinject(bool reloadPageForJsOff) {
        m_cachedScripts = LoadUserScripts();
        if (m_scripts && m_scripts->IsVisible()) {
            m_scripts->UpdateScripts(m_isStartPage ? L"" : m_currentUrl, m_cachedScripts);
        }
        if (reloadPageForJsOff && m_webview && !m_isStartPage) {
            m_webview->Reload();
        } else {
            InjectUserScripts(false);
        }
        InvalidateRailOnly();
    }

    void HandleScriptToggle(const std::wstring& id, bool newEnabled) {
        bool wasJs = false;
        for (const auto& s : m_cachedScripts) {
            if (s.id == id) {
                wasJs = !s.isCss;
                break;
            }
        }
        SetUserScriptEnabled(id, newEnabled);
        RefreshScriptsAndReinject(wasJs && !newEnabled);
    }

    void PromptImportUserScript() {
        wchar_t fileBuf[MAX_PATH]{};
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = m_hwnd;
        ofn.lpstrFilter = L"Scripts & Styles (*.js;*.css)\0*.js;*.css\0All Files (*.*)\0*.*\0";
        ofn.lpstrFile = fileBuf;
        ofn.nMaxFile = MAX_PATH;
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
        ofn.lpstrTitle = L"Import UserScript (.js) or Style (.css)";

        if (GetOpenFileNameW(&ofn)) {
            if (ImportUserScriptFile(fileBuf)) {
                RefreshScriptsAndReinject(false);
            }
        }
    }

    int CountElementModsForCurrentPage() const {
        if (m_isStartPage || m_isShowingErrorPage || m_currentUrl.empty()) return 0;
        std::wstring host = NormalizeElementModHost(m_currentUrl);
        if (host.empty()) return 0;
        int n = 0;
        for (const auto& e : m_cachedElementMods) {
            if (e.host == host) ++n;
        }
        return n;
    }

    void PushElementModsForCurrentPage() {
        if (!m_webview || m_isStartPage || m_isShowingErrorPage || m_currentUrl.empty()) return;
        std::wstring host = NormalizeElementModHost(m_currentUrl);
        if (host.empty()) return;

        std::wstring arr = L"[";
        bool first = true;
        for (const auto& e : m_cachedElementMods) {
            if (e.host != host) continue;
            if (!first) arr += L",";
            first = false;
            arr += L"{id:'" + EscapeJsString(e.id) +
                   L"',host:'" + EscapeJsString(e.host) +
                   L"',selector:'" + EscapeJsString(e.selector) +
                   L"',action:'" + EscapeJsString(e.action) +
                   L"',mode:'" + EscapeJsString(e.mode) +
                   L"',content:'" + EscapeJsString(e.content) +
                   L"',css:'" + EscapeJsString(e.css) +
                   L"',label:'" + EscapeJsString(e.label) + L"'}";
        }
        arr += L"]";

        std::wstring js = L"window.__nanamiElementMods && window.__nanamiElementMods.setRules('" +
            EscapeJsString(host) + L"', " + arr + L");";
        m_webview->ExecuteScript(js.c_str(), nullptr);
    }

    void OpenElementModifierAt(POINT loc) {
        if (!m_webview || m_isStartPage || m_isShowingErrorPage) return;
        PushElementModsForCurrentPage();
        std::wstring js = L"(() => { const dpr = window.devicePixelRatio || 1; "
            L"window.__nanamiElementMods && window.__nanamiElementMods.openAtPoint(" +
            std::to_wstring(loc.x) + L" / dpr, " + std::to_wstring(loc.y) + L" / dpr); })();";
        m_webview->ExecuteScript(js.c_str(), nullptr);
    }

    void OpenElementModifierRestoreList() {
        if (!m_webview || m_isStartPage || m_isShowingErrorPage) return;
        PushElementModsForCurrentPage();
        m_webview->ExecuteScript(
            L"window.__nanamiElementMods && window.__nanamiElementMods.openRestoreList();",
            nullptr
        );
    }

    void HandleElementModSave(const std::wstring& payload) {
        if (m_isStartPage || m_isShowingErrorPage || m_currentUrl.empty()) return;
        std::vector<std::wstring> parts;
        size_t start = 0;
        while (true) {
            size_t sep = payload.find(L'\x1F', start);
            if (sep == std::wstring::npos) {
                parts.push_back(payload.substr(start));
                break;
            }
            parts.push_back(payload.substr(start, sep - start));
            start = sep + 1;
        }
        if (parts.size() < 4) return;
        std::wstring curHost = NormalizeElementModHost(m_currentUrl);
        std::wstring msgHost = NormalizeElementModHost(parts[1]);
        if (curHost.empty() || msgHost != curHost) return;

        ElementModEntry entry;
        entry.id = parts[0].substr(0, 64);
        entry.host = curHost;
        entry.selector = parts[2].substr(0, 1024);
        entry.action = (parts[3] == L"delete") ? L"delete" : L"modify";
        entry.mode = (parts.size() > 4) ? parts[4] : L"";
        if (entry.mode != L"text" && entry.mode != L"html") entry.mode.clear();
        entry.content = (parts.size() > 5) ? parts[5].substr(0, 32768) : L"";
        entry.css = (parts.size() > 6) ? parts[6].substr(0, 8192) : L"";
        entry.label = (parts.size() > 7) ? parts[7].substr(0, 120) : L"";

        if (UpsertElementMod(entry)) {
            m_cachedElementMods = LoadElementMods();
            PushElementModsForCurrentPage();
        }
    }

    void HandleElementModDelete(const std::wstring& id) {
        if (id.empty()) return;
        if (DeleteElementMod(id)) {
            m_cachedElementMods = LoadElementMods();
            PushElementModsForCurrentPage();
        }
    }

    void HandleElementModClear(const std::wstring& host) {
        std::wstring curHost = NormalizeElementModHost(m_currentUrl);
        std::wstring msgHost = NormalizeElementModHost(host);
        if (curHost.empty() || msgHost != curHost) return;
        if (ClearElementModsForHost(curHost)) {
            m_cachedElementMods = LoadElementMods();
            PushElementModsForCurrentPage();
        }
    }

    ICoreWebView2Profile4* GetProfile4() {
        if (!m_webview) return nullptr;
        ICoreWebView2_13* wv13 = nullptr;
        if (FAILED(m_webview->QueryInterface(IID_PPV_ARGS(&wv13))) || !wv13) return nullptr;
        ICoreWebView2Profile* profile = nullptr;
        HRESULT hr = wv13->get_Profile(&profile);
        wv13->Release();
        if (FAILED(hr) || !profile) return nullptr;
        ICoreWebView2Profile4* profile4 = nullptr;
        hr = profile->QueryInterface(IID_PPV_ARGS(&profile4));
        profile->Release();
        return SUCCEEDED(hr) ? profile4 : nullptr;
    }

    static std::wstring ShortPermissionKindName(COREWEBVIEW2_PERMISSION_KIND kind) {
        switch (kind) {
            case COREWEBVIEW2_PERMISSION_KIND_MICROPHONE: return L"Microphone";
            case COREWEBVIEW2_PERMISSION_KIND_CAMERA: return L"Camera";
            case COREWEBVIEW2_PERMISSION_KIND_GEOLOCATION: return L"Location";
            case COREWEBVIEW2_PERMISSION_KIND_NOTIFICATIONS: return L"Notifications";
            case COREWEBVIEW2_PERMISSION_KIND_OTHER_SENSORS: return L"Motion & sensors";
            case COREWEBVIEW2_PERMISSION_KIND_CLIPBOARD_READ: return L"Clipboard read";
            case COREWEBVIEW2_PERMISSION_KIND_MULTIPLE_AUTOMATIC_DOWNLOADS: return L"Multiple downloads";
            case COREWEBVIEW2_PERMISSION_KIND_FILE_READ_WRITE: return L"File read & edit";
            case COREWEBVIEW2_PERMISSION_KIND_AUTOPLAY: return L"Autoplay media";
            case COREWEBVIEW2_PERMISSION_KIND_LOCAL_FONTS: return L"Local fonts";
            case COREWEBVIEW2_PERMISSION_KIND_MIDI_SYSTEM_EXCLUSIVE_MESSAGES: return L"MIDI devices";
            case COREWEBVIEW2_PERMISSION_KIND_WINDOW_MANAGEMENT: return L"Window management";
            default: return L"Special links / permission";
        }
    }

    void RefreshSitePermissions() {
        ICoreWebView2Profile4* profile4 = GetProfile4();
        if (!profile4) return;
        auto cb = Microsoft::WRL::Callback<ICoreWebView2GetNonDefaultPermissionSettingsCompletedHandler>(
            [this](HRESULT hr, ICoreWebView2PermissionSettingCollectionView* view) -> HRESULT {
                if (FAILED(hr) || !view) return S_OK;
                UINT32 count = 0;
                view->get_Count(&count);
                std::vector<SitePermissionEntry> items;
                items.reserve(count);
                for (UINT32 i = 0; i < count; ++i) {
                    ICoreWebView2PermissionSetting* s = nullptr;
                    if (FAILED(view->GetValueAtIndex(i, &s)) || !s) continue;
                    COREWEBVIEW2_PERMISSION_KIND kind = COREWEBVIEW2_PERMISSION_KIND_UNKNOWN_PERMISSION;
                    COREWEBVIEW2_PERMISSION_STATE state = COREWEBVIEW2_PERMISSION_STATE_DEFAULT;
                    s->get_PermissionKind(&kind);
                    s->get_PermissionState(&state);
                    std::wstring origin;
                    LPWSTR orgPtr = nullptr;
                    if (SUCCEEDED(s->get_PermissionOrigin(&orgPtr)) && orgPtr) {
                        origin = orgPtr;
                        CoTaskMemFree(orgPtr);
                    }
                    s->Release();
                    if (state == COREWEBVIEW2_PERMISSION_STATE_DEFAULT || origin.empty()) continue;
                    SitePermissionEntry e;
                    e.origin = origin;
                    e.hostLabel = m_core.FormatHost(origin);
                    if (e.hostLabel.empty()) e.hostLabel = origin;
                    e.kind = static_cast<int>(kind);
                    e.kindLabel = ShortPermissionKindName(kind);
                    e.allowed = (state == COREWEBVIEW2_PERMISSION_STATE_ALLOW);
                    items.push_back(std::move(e));
                }
                if (m_settings) {
                    m_settings->UpdateSitePermissions(std::move(items));
                }
                return S_OK;
            }
        );
        profile4->GetNonDefaultPermissionSettings(cb.Get());
        profile4->Release();
    }

    void UpdateSitePermissionState(const SitePermissionEntry& entry, int newState) {
        ICoreWebView2Profile4* profile4 = GetProfile4();
        if (!profile4) return;
        COREWEBVIEW2_PERMISSION_STATE st = COREWEBVIEW2_PERMISSION_STATE_DEFAULT;
        if (newState == 1) st = COREWEBVIEW2_PERMISSION_STATE_ALLOW;
        else if (newState == 2) st = COREWEBVIEW2_PERMISSION_STATE_DENY;
        auto cb = Microsoft::WRL::Callback<ICoreWebView2SetPermissionStateCompletedHandler>(
            [this](HRESULT) -> HRESULT {
                RefreshSitePermissions();
                return S_OK;
            }
        );
        profile4->SetPermissionState(static_cast<COREWEBVIEW2_PERMISSION_KIND>(entry.kind), entry.origin.c_str(), st, cb.Get());
        profile4->Release();
    }

    ICoreWebView2Profile7* GetProfile7() {
        if (!m_webview) return nullptr;
        ICoreWebView2_13* wv13 = nullptr;
        if (FAILED(m_webview->QueryInterface(IID_PPV_ARGS(&wv13))) || !wv13) return nullptr;
        ICoreWebView2Profile* profile = nullptr;
        HRESULT hr = wv13->get_Profile(&profile);
        wv13->Release();
        if (FAILED(hr) || !profile) return nullptr;
        ICoreWebView2Profile7* profile7 = nullptr;
        hr = profile->QueryInterface(IID_PPV_ARGS(&profile7));
        profile->Release();
        return SUCCEEDED(hr) ? profile7 : nullptr;
    }

    void NotifyWebStoreHelperStatus(const std::wstring& storeId, const std::wstring& state, const std::wstring& msg) {
        if (!m_webview) return;
        std::wstring js = L"if (window.__nanamiCwsStatus) window.__nanamiCwsStatus('" +
            EscapeJsString(storeId) + L"','" + EscapeJsString(state) + L"','" +
            EscapeJsString(msg) + L"');";
        m_webview->ExecuteScript(js.c_str(), nullptr);
    }

    void SyncInstalledExtensionsToWebStore() {
        if (!m_webview || m_isStartPage || m_currentUrl.empty()) return;
        std::wstring low = m_currentUrl;
        for (auto& ch : low) ch = static_cast<wchar_t>(towlower(ch));
        if (low.find(L"chromewebstore.google.com") == std::wstring::npos &&
            low.find(L"chrome.google.com/webstore") == std::wstring::npos) {
            return;
        }
        std::wstring js = L"window.__nanamiInstalledStoreMap = {";
        bool first = true;
        auto addPair = [&](const std::wstring& key, const std::wstring& val) {
            if (key.empty() || val.empty()) return;
            if (!first) js += L",";
            first = false;
            js += L"'" + EscapeJsString(key) + L"':'" + EscapeJsString(val) + L"'";
        };
        for (const auto& ext : m_cachedExtensions) {
            if (ext.id.empty()) continue;
            addPair(ext.id, ext.id);
            if (!ext.isUnpacked && !ext.folderPath.empty()) {
                size_t sl = ext.folderPath.find_last_of(L"\\/");
                std::wstring leaf = (sl == std::wstring::npos) ? ext.folderPath : ext.folderPath.substr(sl + 1);
                if (leaf.size() == 32 && leaf != ext.id) {
                    addPair(leaf, ext.id);
                }
            }
        }
        js += L"}; if (window.__nanamiCwsSync) window.__nanamiCwsSync();";
        m_webview->ExecuteScript(js.c_str(), nullptr);
    }

    void RefreshBrowserExtensions() {
        ICoreWebView2Profile7* profile7 = GetProfile7();
        if (!profile7) return;
        auto* handler = MakeCallback<
            ICoreWebView2ProfileGetBrowserExtensionsCompletedHandler,
            HRESULT,
            ICoreWebView2BrowserExtensionList*
        >([this](HRESULT hr, ICoreWebView2BrowserExtensionList* list) -> HRESULT {
            if (FAILED(hr) || !list) return S_OK;
            auto stored = LoadExtensionRecords();
            UINT32 count = 0;
            list->get_Count(&count);
            std::vector<ExtensionEntry> items;
            items.reserve(count);
            for (UINT32 i = 0; i < count; ++i) {
                ICoreWebView2BrowserExtension* ext = nullptr;
                if (FAILED(list->GetValueAtIndex(i, &ext)) || !ext) continue;
                ExtensionEntry entry;
                LPWSTR idPtr = nullptr;
                if (SUCCEEDED(ext->get_Id(&idPtr)) && idPtr) {
                    entry.id = idPtr;
                    CoTaskMemFree(idPtr);
                }
                LPWSTR namePtr = nullptr;
                if (SUCCEEDED(ext->get_Name(&namePtr)) && namePtr) {
                    entry.name = namePtr;
                    CoTaskMemFree(namePtr);
                }
                BOOL isEn = TRUE;
                if (SUCCEEDED(ext->get_IsEnabled(&isEn))) {
                    entry.enabled = (isEn != FALSE);
                }
                ext->Release();

                for (const auto& rec : stored) {
                    if (rec.id == entry.id) {
                        entry.isUnpacked = rec.isUnpacked;
                        entry.folderPath = rec.folderPath;
                        break;
                    }
                }
                if (entry.folderPath.empty() && !entry.id.empty()) {
                    std::wstring fallbackDir = GetManagedExtensionsDir() + L"\\" + entry.id;
                    if (FolderHasExtensionManifest(fallbackDir)) {
                        entry.folderPath = fallbackDir;
                    }
                }
                if (!entry.folderPath.empty()) {
                    EnrichExtensionFromManifest(entry.folderPath, entry);
                }
                items.push_back(std::move(entry));
            }
            m_cachedExtensions = std::move(items);
            if (m_extensions && m_extensions->IsVisible()) {
                m_extensions->UpdateExtensions(m_cachedExtensions);
            }
            SyncInstalledExtensionsToWebStore();
            return S_OK;
        });
        profile7->GetBrowserExtensions(handler);
        handler->Release();
        profile7->Release();
    }

    void InstallExtensionFromFolder(const std::wstring& folderPath, bool isUnpacked, const std::wstring& storeId = L"", bool skipChromeCheck = false) {
        if (!FolderHasExtensionManifest(folderPath)) {
            if (m_extensions) m_extensions->SetStatus(L"Selected folder has no manifest.json.", true, false);
            if (!storeId.empty()) NotifyWebStoreHelperStatus(storeId, L"error", L"Missing manifest.json");
            return;
        }
        if (FolderIsChromeTheme(folderPath)) {
            if (!isUnpacked) DeleteManagedExtensionFolder(folderPath);
            if (m_extensions) m_extensions->SetStatus(L"Chrome themes are not supported on Nanami Browser.", true, false);
            if (!storeId.empty()) NotifyWebStoreHelperStatus(storeId, L"error", L"Themes are not supported");
            return;
        }
        if (!skipChromeCheck && m_prompt) {
            std::wstring chromeFeats = DetectChromeSpecificManifestFeatures(folderPath);
            if (!chromeFeats.empty()) {
                ExtensionEntry preview;
                EnrichExtensionFromManifest(folderPath, preview);
                std::wstring extLabel = preview.name.empty() ? L"This extension" : (L"\"" + preview.name + L"\"");
                if (m_extensions && m_extensions->IsVisible()) m_extensions->Hide();
                m_prompt->Show(
                    RailWidth(),
                    L"Chrome-specific extension",
                    extLabel + L" uses Chrome-only features (" + chromeFeats + L") and may not work properly on Nanami Browser.",
                    L"Install Anyway",
                    L"Cancel",
                    [this, folderPath, isUnpacked, storeId](bool accepted) {
                        if (accepted) {
                            InstallExtensionFromFolder(folderPath, isUnpacked, storeId, true);
                        } else {
                            if (!isUnpacked) DeleteManagedExtensionFolder(folderPath);
                            if (m_extensions) m_extensions->SetStatus(L"Installation canceled.", false, false);
                            if (!storeId.empty()) NotifyWebStoreHelperStatus(storeId, L"error", L"Canceled");
                        }
                        FocusWebView();
                    }
                );
                return;
            }
        }
        ICoreWebView2Profile7* profile7 = GetProfile7();
        if (!profile7) {
            if (m_extensions) m_extensions->SetStatus(L"Extensions require WebView2 profile support.", true, false);
            if (!storeId.empty()) NotifyWebStoreHelperStatus(storeId, L"error", L"WebView2 profile unavailable");
            return;
        }
        auto* handler = MakeCallback<
            ICoreWebView2ProfileAddBrowserExtensionCompletedHandler,
            HRESULT,
            ICoreWebView2BrowserExtension*
        >([this, folderPath, isUnpacked, storeId](HRESULT hr, ICoreWebView2BrowserExtension* ext) -> HRESULT {
            if (FAILED(hr) || !ext) {
                if (m_extensions) m_extensions->SetStatus(L"Failed to install extension (invalid manifest or unsupported API).", true, false);
                if (!storeId.empty()) NotifyWebStoreHelperStatus(storeId, L"error", L"Install failed");
                return S_OK;
            }
            std::wstring id, name;
            LPWSTR idPtr = nullptr;
            if (SUCCEEDED(ext->get_Id(&idPtr)) && idPtr) {
                id = idPtr;
                CoTaskMemFree(idPtr);
            }
            LPWSTR namePtr = nullptr;
            if (SUCCEEDED(ext->get_Name(&namePtr)) && namePtr) {
                name = namePtr;
                CoTaskMemFree(namePtr);
            }
            if (!id.empty()) {
                SaveExtensionRecord(id, isUnpacked, folderPath);
            }
            ExtensionEntry tmp;
            tmp.id = id;
            tmp.name = name;
            EnrichExtensionFromManifest(folderPath, tmp);
            std::wstring label = tmp.name.empty() ? L"Extension" : tmp.name;
            if (m_extensions) m_extensions->SetStatus(L"Installed " + label, false, false);
            if (!storeId.empty()) NotifyWebStoreHelperStatus(storeId, L"done", L"Installed in Nanami!");
            RefreshBrowserExtensions();
            return S_OK;
        });
        profile7->AddBrowserExtension(folderPath.c_str(), handler);
        handler->Release();
        profile7->Release();
    }

    void StartChromeStoreInstall(const std::wstring& inputUrlOrId) {
        if (m_extInstallBusy) return;
        std::wstring storeId = ExtractChromeStoreId(inputUrlOrId);
        if (storeId.empty()) {
            if (m_extensions) m_extensions->SetStatus(L"Invalid Chrome Web Store URL or extension ID.", true, false);
            return;
        }
        m_extInstallBusy = true;
        if (m_extensions) m_extensions->SetStatus(L"Downloading from Chrome Web Store...", false, true);
        NotifyWebStoreHelperStatus(storeId, L"busy", L"Downloading...");
        HWND targetHwnd = m_hwnd;
        std::thread([targetHwnd, storeId]() {
            auto* payload = new ExtDownloadPayload();
            payload->storeId = storeId;
            payload->ok = DownloadAndUnpackChromeStoreExtension(storeId, payload->folderPath, payload->error);
            if (IsWindow(targetHwnd)) {
                PostMessageW(targetHwnd, WM_APP_EXT_DOWNLOAD_DONE, 0, reinterpret_cast<LPARAM>(payload));
            } else {
                delete payload;
            }
        }).detach();
    }

    void PromptLoadUnpackedExtension() {
        std::wstring folder = PickExtensionFolderDialog(m_hwnd);
        if (folder.empty()) return;
        InstallExtensionFromFolder(folder, true);
    }

    void ToggleBrowserExtension(const std::wstring& targetId, bool enable) {
        ICoreWebView2Profile7* profile7 = GetProfile7();
        if (!profile7) return;
        auto* listHandler = MakeCallback<
            ICoreWebView2ProfileGetBrowserExtensionsCompletedHandler,
            HRESULT,
            ICoreWebView2BrowserExtensionList*
        >([this, targetId, enable](HRESULT hr, ICoreWebView2BrowserExtensionList* list) -> HRESULT {
            if (FAILED(hr) || !list) return S_OK;
            UINT32 count = 0;
            list->get_Count(&count);
            for (UINT32 i = 0; i < count; ++i) {
                ICoreWebView2BrowserExtension* ext = nullptr;
                if (FAILED(list->GetValueAtIndex(i, &ext)) || !ext) continue;
                std::wstring id;
                LPWSTR idPtr = nullptr;
                if (SUCCEEDED(ext->get_Id(&idPtr)) && idPtr) {
                    id = idPtr;
                    CoTaskMemFree(idPtr);
                }
                if (id == targetId) {
                    auto enHandler = Microsoft::WRL::Callback<ICoreWebView2BrowserExtensionEnableCompletedHandler>(
                        [this](HRESULT) -> HRESULT {
                            RefreshBrowserExtensions();
                            return S_OK;
                        }
                    );
                    ext->Enable(enable ? TRUE : FALSE, enHandler.Get());
                    ext->Release();
                    break;
                }
                ext->Release();
            }
            return S_OK;
        });
        profile7->GetBrowserExtensions(listHandler);
        listHandler->Release();
        profile7->Release();
    }

    void RemoveBrowserExtension(const std::wstring& targetId) {
        ICoreWebView2Profile7* profile7 = GetProfile7();
        if (!profile7) return;
        std::wstring managedFolder;
        for (const auto& rec : LoadExtensionRecords()) {
            if (rec.id == targetId && !rec.isUnpacked) {
                managedFolder = rec.folderPath;
                break;
            }
        }
        auto* listHandler = MakeCallback<
            ICoreWebView2ProfileGetBrowserExtensionsCompletedHandler,
            HRESULT,
            ICoreWebView2BrowserExtensionList*
        >([this, targetId, managedFolder](HRESULT hr, ICoreWebView2BrowserExtensionList* list) -> HRESULT {
            if (FAILED(hr) || !list) return S_OK;
            UINT32 count = 0;
            list->get_Count(&count);
            for (UINT32 i = 0; i < count; ++i) {
                ICoreWebView2BrowserExtension* ext = nullptr;
                if (FAILED(list->GetValueAtIndex(i, &ext)) || !ext) continue;
                std::wstring id;
                LPWSTR idPtr = nullptr;
                if (SUCCEEDED(ext->get_Id(&idPtr)) && idPtr) {
                    id = idPtr;
                    CoTaskMemFree(idPtr);
                }
                if (id == targetId) {
                    auto remHandler = Microsoft::WRL::Callback<ICoreWebView2BrowserExtensionRemoveCompletedHandler>(
                        [this, targetId, managedFolder](HRESULT remHr) -> HRESULT {
                            if (SUCCEEDED(remHr)) {
                                RemoveExtensionRecord(targetId);
                                if (!managedFolder.empty()) DeleteManagedExtensionFolder(managedFolder);
                                if (m_extensions) m_extensions->SetStatus(L"Removed extension.", false, false);
                            }
                            RefreshBrowserExtensions();
                            return S_OK;
                        }
                    );
                    ext->Remove(remHandler.Get());
                    ext->Release();
                    break;
                }
                ext->Release();
            }
            return S_OK;
        });
        profile7->GetBrowserExtensions(listHandler);
        listHandler->Release();
        profile7->Release();
    }

    void InitWebView2() {
        std::wstring userData = GetProfileDataFolder();
        // Suppress Edge's built-in proofing / Microsoft Editor mini popup card (proofing lives in our dark menu)
        // and disable DirectComposition video overlay features that cause black/white MPO artifacts beside videos.
        const wchar_t* kDisabledFeatures =
            L"msUseSpellCheckCorrectionsCard,msEdgeEditor,msEdgeWritingAssistance,"
            L"msEdgeCompose,msEdgeProofing,msSpellingAndGrammarCard,"
            L"msEdgeSpellingCorrectionsCard,msEdgeGrammarCheck,"
            L"DirectCompositionSoftwareOverlays,DirectCompositionLetterboxVideoOptimization,"
            L"DirectCompositionUnlimitedOverlays,DCompTripleBufferVideoSwapChain";
        wchar_t existingArgs[4096]{};
        DWORD existingLen = GetEnvironmentVariableW(L"WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS", existingArgs, 4096);
        std::wstring argsStr = (existingLen > 0 && existingLen < 4096) ? std::wstring(existingArgs) : L"";
        // Strip legacy typo'd hyphenated flag if inherited from an older NanamiBrowser parent process
        const std::wstring kLegacyOverlayFlag = L"--disable-direct-composition-video-overlays";
        for (size_t pos = argsStr.find(kLegacyOverlayFlag); pos != std::wstring::npos; pos = argsStr.find(kLegacyOverlayFlag)) {
            size_t endPos = pos + kLegacyOverlayFlag.size();
            if (endPos < argsStr.size() && argsStr[endPos] == L' ') ++endPos;
            argsStr.erase(pos, endPos - pos);
        }
        // Merge kDisabledFeatures into a single --disable-features= switch (Chromium ignores duplicate switches)
        const std::wstring kDisFeatPrefix = L"--disable-features=";
        size_t dfPos = argsStr.find(kDisFeatPrefix);
        if (dfPos == std::wstring::npos) {
            if (!argsStr.empty() && argsStr.back() != L' ') argsStr += L" ";
            argsStr += kDisFeatPrefix + kDisabledFeatures;
        } else if (argsStr.find(L"DirectCompositionSoftwareOverlays") == std::wstring::npos) {
            size_t dfEnd = argsStr.find(L' ', dfPos);
            if (dfEnd == std::wstring::npos) dfEnd = argsStr.size();
            std::wstring curVal = argsStr.substr(dfPos + kDisFeatPrefix.size(), dfEnd - (dfPos + kDisFeatPrefix.size()));
            std::wstring extra = L"DirectCompositionSoftwareOverlays,DirectCompositionLetterboxVideoOptimization,"
                                 L"DirectCompositionUnlimitedOverlays,DCompTripleBufferVideoSwapChain";
            if (curVal.find(L"msUseSpellCheckCorrectionsCard") == std::wstring::npos) {
                extra = std::wstring(kDisabledFeatures);
            }
            if (!curVal.empty() && curVal.back() != L',') extra = L"," + extra;
            argsStr.insert(dfEnd, extra);
        }
        // Real Chromium GPU driver bug workaround switches (snake_case in gpu_driver_bug_list kFeatureList)
        // to prevent Windows MPO / DirectComposition video overlay black-and-white artifacts below 16:9 videos
        // and beside 9:16 Shorts while keeping full GPU D3D11 rendering and hardware video decoding enabled.
        const wchar_t* kGpuWorkarounds[] = {
            L"--disable_direct_composition_video_overlays=1",
            L"--disable_direct_composition_sw_video_overlays=1",
            L"--disable_direct_composition_letterbox_video_optimization=1",
            L"--disable_decode_swap_chain=1",
            L"--disable_dcomp_texture=1"
        };
        for (const wchar_t* flag : kGpuWorkarounds) {
            if (argsStr.find(flag) == std::wstring::npos) {
                if (!argsStr.empty() && argsStr.back() != L' ') argsStr += L" ";
                argsStr += flag;
            }
        }
        std::vector<std::wstring> argCandidates;
        auto pushCandidate = [&](const std::wstring& c) {
            if (std::find(argCandidates.begin(), argCandidates.end(), c) == argCandidates.end()) {
                argCandidates.push_back(c);
            }
        };
        pushCandidate(argsStr);
        std::wstring savedArgs = LoadLastWebViewArgs();
        if (!savedArgs.empty()) pushCandidate(savedArgs);
        pushCandidate(
            L"--disable-features=msUseSpellCheckCorrectionsCard,msEdgeEditor,msEdgeWritingAssistance,"
            L"msEdgeCompose,msEdgeProofing,msSpellingAndGrammarCard,"
            L"msEdgeSpellingCorrectionsCard,msEdgeGrammarCheck --disable-direct-composition-video-overlays"
        );
        pushCandidate(L"");

        LPWSTR wvVersion = nullptr;
        if (FAILED(GetAvailableCoreWebView2BrowserVersionString(nullptr, &wvVersion)) || !wvVersion || !*wvVersion) {
            if (wvVersion) CoTaskMemFree(wvVersion);
            ShowWebView2MissingDialog(m_hwnd);
            PostMessageW(m_hwnd, WM_CLOSE, 0, 0);
            return;
        }
        CoTaskMemFree(wvVersion);

        TryCreateWebView2Environment(userData, std::move(argCandidates), 0);
    }

    void TryCreateWebView2Environment(
        std::wstring userData,
        std::vector<std::wstring> argCandidates,
        size_t attemptIdx
    ) {
        if (attemptIdx >= argCandidates.size()) {
            ShowWebView2MissingDialog(m_hwnd);
            return;
        }

        const std::wstring currentArgs = argCandidates[attemptIdx];
        SetEnvironmentVariableW(
            L"WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS",
            currentArgs.empty() ? nullptr : currentArgs.c_str()
        );

        auto* envHandler = MakeCallback<
            ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler,
            HRESULT,
            ICoreWebView2Environment*
        >([this, userData, argCandidates, attemptIdx, currentArgs](HRESULT result, ICoreWebView2Environment* env) -> HRESULT {
            if (FAILED(result) || !env) {
                if (result == HRESULT_FROM_WIN32(ERROR_INVALID_STATE) && attemptIdx + 1 < argCandidates.size()) {
                    TryCreateWebView2Environment(userData, argCandidates, attemptIdx + 1);
                    return S_OK;
                }
                ShowWebView2MissingDialog(m_hwnd);
                return result;
            }
            SaveLastWebViewArgs(currentArgs);
            m_env = env;
            m_env->AddRef();

            auto* ctrlHandler = MakeCallback<
                ICoreWebView2CreateCoreWebView2ControllerCompletedHandler,
                HRESULT,
                ICoreWebView2Controller*
            >([this](HRESULT ctrlRes, ICoreWebView2Controller* controller) -> HRESULT {
                if (FAILED(ctrlRes) || !controller) return ctrlRes;
                m_controller = controller;
                m_controller->AddRef();

                if (SUCCEEDED(m_controller->get_CoreWebView2(&m_webview)) && m_webview) {
                    ConfigureWebView();
                    ResizeWebView();
                    if (!m_initialUrl.empty()) {
                        ResolvedNav nav = m_core.ResolveInput(m_initialUrl);
                        if (nav.kind == NavKind::Command || nav.url.rfind(L"nanami://command/", 0) == 0) {
                            NavigateToStartPage();
                            if (nav.url != L"nanami://command/home") {
                                HandleSpotlightSubmit(nav.url, false);
                            }
                        } else {
                            NavigateTo(nav.url);
                        }
                    } else {
                        NavigateToStartPage();
                    }
                }
                return S_OK;
            });

            m_env->CreateCoreWebView2Controller(m_hwnd, ctrlHandler);
            ctrlHandler->Release();
            return S_OK;
        });

        auto envOptions = Microsoft::WRL::Make<CoreWebView2EnvironmentOptions>();
        if (envOptions) {
            if (!currentArgs.empty()) {
                envOptions->put_AdditionalBrowserArguments(currentArgs.c_str());
            }
            envOptions->put_AreBrowserExtensionsEnabled(TRUE);
        }
        HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(nullptr, userData.c_str(), envOptions.Get(), envHandler);
        envHandler->Release();
        if (FAILED(hr)) {
            if (hr == HRESULT_FROM_WIN32(ERROR_INVALID_STATE) && attemptIdx + 1 < argCandidates.size()) {
                TryCreateWebView2Environment(userData, std::move(argCandidates), attemptIdx + 1);
                return;
            }
            ShowWebView2MissingDialog(m_hwnd);
        }
    }

    void ConfigureWebView() {
        if (!m_webview || !m_controller) return;

        ICoreWebView2Settings* settings = nullptr;
        if (SUCCEEDED(m_webview->get_Settings(&settings)) && settings) {
            settings->put_AreDefaultContextMenusEnabled(TRUE);
            settings->put_AreDevToolsEnabled(TRUE);
            settings->put_IsStatusBarEnabled(TRUE);
            settings->put_IsZoomControlEnabled(TRUE);
            settings->put_IsBuiltInErrorPageEnabled(FALSE);
            // Intercept JS alerts / confirms / beforeunload leave-page prompts in our lower-left card
            settings->put_AreDefaultScriptDialogsEnabled(FALSE);
            ICoreWebView2Settings4* settings4 = nullptr;
            if (SUCCEEDED(settings->QueryInterface(IID_PPV_ARGS(&settings4))) && settings4) {
                BOOL osOn = m_useOsAutofill ? TRUE : FALSE;
                settings4->put_IsGeneralAutofillEnabled(osOn);
                settings4->put_IsPasswordAutosaveEnabled(osOn);
                settings4->Release();
            }
            settings->Release();
        }
        ApplyUserAgentToWebView();

        UpdateWebViewDefaultBackground(true);

        EventRegistrationToken token{};

        // 1. Native Rust Ad & Tracker Blocking via Chromium CDP Fetch (true net::ERR_BLOCKED_BY_CLIENT so no-cors fetch rejects!)
        if (SUCCEEDED(m_webview->GetDevToolsProtocolEventReceiver(L"Fetch.requestPaused", &m_fetchPausedReceiver)) && m_fetchPausedReceiver) {
            auto* fetchHandler = MakeCallback<
                ICoreWebView2DevToolsProtocolEventReceivedEventHandler,
                ICoreWebView2*,
                ICoreWebView2DevToolsProtocolEventReceivedEventArgs*
            >([this](ICoreWebView2* sender, ICoreWebView2DevToolsProtocolEventReceivedEventArgs* args) -> HRESULT {
                LPWSTR jsonPtr = nullptr;
                if (FAILED(args->get_ParameterObjectAsJson(&jsonPtr)) || !jsonPtr) return S_OK;
                std::wstring json(jsonPtr);
                CoTaskMemFree(jsonPtr);

                std::wstring reqId = ExtractJsonFieldW(json, L"requestId");
                if (reqId.empty()) return S_OK;

                size_t reqObjPos = json.find(L"\"request\"");
                std::wstring url = (reqObjPos != std::wstring::npos) ? ExtractJsonFieldW(json, L"url", reqObjPos) : L"";
                std::wstring resType = ExtractJsonFieldW(json, L"resourceType");
                int rt = MapCdpResourceType(resType);

                std::wstring pageUrl = m_currentUrl;
                if (pageUrl.empty() && reqObjPos != std::wstring::npos) {
                    pageUrl = ExtractJsonFieldW(json, L"Referer", reqObjPos);
                }

                bool skipYt = !m_youtubeAdblockEnabled && IsYouTubeUrl(pageUrl);
                bool skipAuth = IsAuthBypassUrl(pageUrl) || IsAuthBypassUrl(url);
                bool isSameAsPage = !pageUrl.empty() && (url == pageUrl);
                bool shouldBlock = !skipYt && !skipAuth && !isSameAsPage && (rt != 1) && (url.rfind(L"http", 0) == 0) && m_core.AdblockShouldBlock(url, pageUrl, rt);
                if (shouldBlock) {
                    const wchar_t* stubB64 = !IsYouTubeUrl(pageUrl)
                        ? GetCompatStubBodyBase64(url, rt, m_antiAdblockStealthEnabled)
                        : nullptr;
                    if (stubB64) {
                        std::wstring params = L"{\"requestId\":\"" + reqId +
                            L"\",\"responseCode\":200,"
                            L"\"responseHeaders\":["
                            L"{\"name\":\"Content-Type\",\"value\":\"application/javascript; charset=utf-8\"},"
                            L"{\"name\":\"Access-Control-Allow-Origin\",\"value\":\"*\"}"
                            L"],"
                            L"\"body\":\"" + std::wstring(stubB64) + L"\"}";
                        sender->CallDevToolsProtocolMethod(L"Fetch.fulfillRequest", params.c_str(), nullptr);
                    } else {
                        std::wstring params = L"{\"requestId\":\"" + reqId + L"\",\"errorReason\":\"BlockedByClient\"}";
                        sender->CallDevToolsProtocolMethod(L"Fetch.failRequest", params.c_str(), nullptr);
                    }
                    ++m_blockedOnPage;
                    if (m_shield && m_shield->IsVisible()) {
                        std::wstring host = m_core.FormatHost(m_currentUrl);
                        m_shield->UpdateState(host, m_core.AdblockIsSitePaused(host), m_youtubeAdblockEnabled, m_antiAdblockStealthEnabled, m_skipTimersEnabled, m_blockedOnPage, m_core.AdblockRuleCount(), m_updatingFilters);
                    }
                } else {
                    std::wstring params = L"{\"requestId\":\"" + reqId + L"\"}";
                    sender->CallDevToolsProtocolMethod(L"Fetch.continueRequest", params.c_str(), nullptr);
                }
                return S_OK;
            });
            m_fetchPausedReceiver->add_DevToolsProtocolEventReceived(fetchHandler, &token);
            fetchHandler->Release();
            m_webview->CallDevToolsProtocolMethod(
                L"Fetch.enable",
                L"{\"patterns\":["
                L"{\"urlPattern\":\"http://*\",\"resourceType\":\"Script\",\"requestStage\":\"Request\"},"
                L"{\"urlPattern\":\"https://*\",\"resourceType\":\"Script\",\"requestStage\":\"Request\"},"
                L"{\"urlPattern\":\"http://*\",\"resourceType\":\"Image\",\"requestStage\":\"Request\"},"
                L"{\"urlPattern\":\"https://*\",\"resourceType\":\"Image\",\"requestStage\":\"Request\"},"
                L"{\"urlPattern\":\"http://*\",\"resourceType\":\"Stylesheet\",\"requestStage\":\"Request\"},"
                L"{\"urlPattern\":\"https://*\",\"resourceType\":\"Stylesheet\",\"requestStage\":\"Request\"},"
                L"{\"urlPattern\":\"http://*\",\"resourceType\":\"XHR\",\"requestStage\":\"Request\"},"
                L"{\"urlPattern\":\"https://*\",\"resourceType\":\"XHR\",\"requestStage\":\"Request\"},"
                L"{\"urlPattern\":\"http://*\",\"resourceType\":\"Fetch\",\"requestStage\":\"Request\"},"
                L"{\"urlPattern\":\"https://*\",\"resourceType\":\"Fetch\",\"requestStage\":\"Request\"},"
                L"{\"urlPattern\":\"http://*\",\"resourceType\":\"Media\",\"requestStage\":\"Request\"},"
                L"{\"urlPattern\":\"https://*\",\"resourceType\":\"Media\",\"requestStage\":\"Request\"},"
                L"{\"urlPattern\":\"http://*\",\"resourceType\":\"Ping\",\"requestStage\":\"Request\"},"
                L"{\"urlPattern\":\"https://*\",\"resourceType\":\"Ping\",\"requestStage\":\"Request\"},"
                L"{\"urlPattern\":\"http://*\",\"resourceType\":\"Other\",\"requestStage\":\"Request\"},"
                L"{\"urlPattern\":\"https://*\",\"resourceType\":\"Other\",\"requestStage\":\"Request\"}"
                L"]}",
                nullptr
            );
        }

        // 2. Cosmetic CSS hiding on DOMContentLoaded
        if (SUCCEEDED(m_webview->QueryInterface(IID_PPV_ARGS(&m_webview2))) && m_webview2) {
            auto* domLoaded = MakeCallback<
                ICoreWebView2DOMContentLoadedEventHandler,
                ICoreWebView2*,
                ICoreWebView2DOMContentLoadedEventArgs*
            >([this](ICoreWebView2*, ICoreWebView2DOMContentLoadedEventArgs*) -> HRESULT {
                SyncPopunderShieldFlagToPage();
                SyncStealthAndFocusFlagsToPage();
                SyncYouTubeAdblockFlagToPage();
                InjectCosmeticCss();
                InjectUserScripts(true);
                PushAutofillAccountsForCurrentPage();
                PushElementModsForCurrentPage();
                SyncInstalledExtensionsToWebStore();
                return S_OK;
            });
            m_webview2->add_DOMContentLoaded(domLoaded, &token);
            domLoaded->Release();
        }

        // 2a. Double right-click on YouTube / HTML5 video -> Picture-in-Picture
        RefreshBrowserExtensions();
        const wchar_t* cwsHelperScript = LR"JS((() => {
            if (window.__nanamiCwsHooked) return;
            window.__nanamiCwsHooked = true;
            const h = (location.hostname || '').toLowerCase();
            if (h !== 'chromewebstore.google.com' && !(h === 'chrome.google.com' && location.pathname.startsWith('/webstore'))) return;

            let curId = '';
            let bar = null;
            let btn = null;
            let lbl = null;

            function getStoreId() {
                const parts = (location.pathname || '').split('/').filter(Boolean);
                for (let i = parts.length - 1; i >= 0; i--) {
                    if (/^[a-p]{32}$/i.test(parts[i])) return parts[i].toLowerCase();
                }
                return '';
            }

            function isVisibleEl(el) {
                if (!el) return false;
                if (el.offsetParent === null) return false;
                const r = el.getBoundingClientRect ? el.getBoundingClientRect() : null;
                return !!(r && r.width > 0 && r.height > 0);
            }

            function getVisibleH1() {
                const h1s = document.querySelectorAll('h1');
                for (const h1 of h1s) {
                    if (!isVisibleEl(h1)) continue;
                    const txt = (h1.textContent || '').trim();
                    const low = txt.toLowerCase();
                    if (txt && low !== 'chrome web store' && !low.startsWith('welcome to the chrome web store')) {
                        return h1;
                    }
                }
                return null;
            }

            function getExtensionTitle() {
                const h1 = getVisibleH1();
                if (h1) return (h1.textContent || '').trim();
                const dt = (document.title || '').replace(/\s*[-–—]\s*Chrome Web Store.*$/i, '').trim();
                if (dt && dt.toLowerCase() !== 'chrome web store') return dt;
                return 'Extension';
            }

            function getStoreTextSample(title) {
                const h1 = getVisibleH1();
                let root = h1 ? (h1.closest('main, [role="main"], c-wiz') || h1.parentElement?.parentElement) : null;
                if (!root) {
                    const mains = document.querySelectorAll('main, [role="main"]');
                    for (const m of mains) {
                        if (isVisibleEl(m)) { root = m; break; }
                    }
                }
                const bodySample = ((root || document.body)?.innerText || '').slice(0, 1400);
                return (title + ' ' + bodySample).toLowerCase();
            }

            function usesChromeSpecificFeatures(combined) {
                const rx = /\b(tab\s*(manager|organizer|suspender|discarder|groups?|switcher|session|saver|bar|strip|counter|limiter|wrangler|search)|one\s*tab|onetab|session\s*buddy|workona|great\s*suspender|vertical\s*tabs|tree\s*style\s*tab|new\s*tab|newtab|homepage|home\s*page|start\s*page|startpage|speed\s*dial|default\s*search\s*engine|momentum\s*dash|bookmarks?|sidebar|side\s*panel|chrome\s*side\s*panel|omnibox|chrome\s*sync|tab\s*groups)\b/i;
                return rx.test(combined);
            }

            function hasBuiltInOverlap(combined) {
                // Adblockers, Translators, Password Managers, Download Managers, Userscript/Style/Element Editors, UA Switchers, Always-in-Focus, PiP
                const rx = /\b(ad\s*block(er|ing)?|adblock(er| plus)?|ublock|adguard|ghostery|pop[\s-]*up\s*block(er|ing)?|anti[\s-]*adblock|translat(e|or|ion)|google translate|deepl|immersive translate|password\s*manager|bitwarden|1password|lastpass|dashlane|keeper password|nordpass|proton pass|download\s*manager|video\s*downloader|youtube\s*downloader|idm integration|tampermonkey|violentmonkey|greasemonkey|stylus|userstyles|user[\s-]*agent|ua\s*switcher|agent\s*switcher|always\s*active\s*window|always\s*in\s*focus|disable\s*page\s*visibility|picture[\s-]*in[\s-]*picture|element\s*(zapper|remover|hider|blocker|editor)|click\s*to\s*remove\s*element|(delete|remove|hide|modify)\s*elements?)\b/i;
                return rx.test(combined);
            }
)JS" LR"JS(

            function isThemeDetailPage(combined) {
                const h1 = getVisibleH1();
                const root = h1 ? (h1.closest('main, [role="main"], c-wiz') || document.body) : document.body;
                if (!root) return false;
                // On Chrome Web Store, extension detail pages show an "Extension" badge chip; themes do not.
                const chips = root.querySelectorAll('a, button, span, div');
                let hasExtBadge = false;
                let hasShareOrRatings = false;
                for (const el of chips) {
                    if (el.children.length > 0 || !isVisibleEl(el)) continue;
                    const t = (el.textContent || '').trim().toLowerCase();
                    if (t === 'extension') hasExtBadge = true;
                    if (t === 'share' || t.endsWith(' ratings') || t.endsWith(' rating')) hasShareOrRatings = true;
                }
                if (hasExtBadge) return false;
                if (hasShareOrRatings) return true;
                return /\b(google\s+chrome\s+theme|chrome\s+theme|browser\s+theme)\b/i.test(combined);
            }

            function ensureBar(extId) {
                if (!bar) {
                    bar = document.createElement('div');
                    bar.id = 'nanami-cws-bar';
                    bar.style.cssText = 'position:fixed;right:20px;bottom:20px;z-index:2147483647;display:flex;align-items:center;gap:12px;padding:10px 14px;border-radius:16px;background:#16181F;color:#F5F6FA;border:1px solid #2A2E3B;box-shadow:0 10px 30px rgba(0,0,0,0.55);font:500 13px/1.3 "Segoe UI",system-ui,sans-serif;max-width:calc(100vw - 40px);';
                    lbl = document.createElement('span');
                    lbl.style.cssText = 'max-width:460px;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;';
                    btn = document.createElement('button');
                    btn.type = 'button';
                    btn.textContent = 'Install';
                    btn.style.cssText = 'border:0;border-radius:10px;padding:7px 14px;background:#3E91FF;color:#fff;font:600 12.5px "Segoe UI",system-ui,sans-serif;cursor:pointer;flex-shrink:0;';
                    btn.addEventListener('click', () => {
                        if (!curId || btn.disabled) return;
                        const map = window.__nanamiInstalledStoreMap || {};
                        const installedExtId = map[curId] || '';
                        if (installedExtId) {
                            btn.disabled = true;
                            btn.textContent = 'Removing...';
                            if (window.chrome && window.chrome.webview) {
                                window.chrome.webview.postMessage('EXT_UNINSTALL:' + installedExtId);
                            }
                            return;
                        }
                        btn.disabled = true;
                        btn.textContent = 'Installing...';
                        if (window.chrome && window.chrome.webview) {
                            window.chrome.webview.postMessage('EXT_INSTALL:' + curId);
                        }
                    });
                    bar.appendChild(lbl);
                    bar.appendChild(btn);
                    (document.body || document.documentElement).appendChild(bar);
                }
                if (curId !== extId) {
                    curId = extId;
                    btn.disabled = false;
                    btn.style.display = 'inline-block';
                    btn.style.background = '#3E91FF';
                    btn.dataset.done = '';
                }
                if (!btn.disabled && !btn.dataset.done) {
                    const extTitle = getExtensionTitle();
                    const combined = getStoreTextSample(extTitle);
                    const map = window.__nanamiInstalledStoreMap || {};
                    const isInstalled = !!map[extId];
                    if (isInstalled) {
                        lbl.textContent = extTitle;
                        btn.style.display = 'inline-block';
                        btn.style.background = '#D94B4B';
                        btn.textContent = 'Uninstall';
                    } else if (isThemeDetailPage(combined)) {
                        lbl.textContent = 'Chrome themes are not supported on Nanami Browser';
                        btn.style.display = 'none';
                    } else if (usesChromeSpecificFeatures(combined)) {
                        lbl.textContent = 'This extension utilizes tabs or another Chrome specific feature';
                        btn.style.display = 'inline-block';
                        btn.style.background = '#3E91FF';
                        btn.textContent = 'Install Anyway';
                    } else if (hasBuiltInOverlap(combined)) {
                        lbl.textContent = 'This extension has features that are already present on Nanami Browser';
                        btn.style.display = 'inline-block';
                        btn.style.background = '#3E91FF';
                        btn.textContent = 'Install Anyway';
                    } else {
                        lbl.textContent = extTitle;
                        btn.style.display = 'inline-block';
                        btn.style.background = '#3E91FF';
                        btn.textContent = 'Install';
                    }
                }
                bar.style.display = 'flex';
            }

            window.__nanamiCwsSync = () => {
                if (btn) { btn.disabled = false; btn.dataset.done = ''; }
                const id = getStoreId();
                if (id) ensureBar(id);
            };

            window.__nanamiCwsStatus = (extId, state, msg) => {
                if (!bar || !btn || !lbl) return;
                if (extId && curId && extId !== curId) return;
                if (state === 'busy') {
                    btn.disabled = true;
                    btn.textContent = 'Installing...';
                } else if (state === 'done') {
                    btn.disabled = false;
                    btn.dataset.done = '';
                    btn.style.background = '#D94B4B';
                    btn.textContent = 'Uninstall';
                } else if (state === 'error') {
                    btn.disabled = false;
                    btn.dataset.done = '1';
                    btn.style.background = '#D94B4B';
                    btn.textContent = 'Retry';
                    if (msg) lbl.textContent = msg;
                }
            };

)JS" LR"JS(
            function ensureCleanCss() {
                if (document.getElementById('nanami-cws-clean-css')) return;
                const st = document.createElement('style');
                st.id = 'nanami-cws-clean-css';
                st.textContent =
                    'a[href*="/category/themes"], a[href="/themes"], a[href^="/themes?"], ' +
                    'a[href*="google.com/chrome"] { display: none !important; }';
                (document.head || document.documentElement).appendChild(st);
            }

            function hideEl(el) {
                if (!el || el.id === 'nanami-cws-bar' || (el.closest && el.closest('#nanami-cws-bar'))) return;
                if (el.style.display !== 'none') el.style.setProperty('display', 'none', 'important');
            }

            function cleanStoreUi() {
                // 0. Always land on Extensions (never Discover) and filter search results to extensions only
                if (location.pathname === '/' || location.pathname === '' || location.pathname === '/themes' || location.pathname.startsWith('/category/themes')) {
                    if (window.__nanamiLastRedirect !== '/category/extensions') {
                        window.__nanamiLastRedirect = '/category/extensions';
                        location.replace('/category/extensions');
                        return;
                    }
                }
                if (location.pathname.startsWith('/search/')) {
                    const usp = new URLSearchParams(location.search);
                    if (usp.get('itemTypes') !== 'EXTENSION') {
                        usp.set('itemTypes', 'EXTENSION');
                        const nextUrl = location.pathname + '?' + usp.toString();
                        if (window.__nanamiLastSearchFix !== nextUrl) {
                            window.__nanamiLastSearchFix = nextUrl;
                            location.replace(nextUrl);
                            return;
                        }
                    }
                }

                ensureCleanCss();

                // 1. Hide the Discover / Extensions / Themes top tab strip entirely, plus any Themes links/buttons
                const tabLists = document.querySelectorAll('[role="tablist"], nav');
                for (const tl of tabLists) {
                    if (tl.closest && tl.closest('#nanami-cws-bar')) continue;
                    const txt = (tl.textContent || '').toLowerCase();
                    if (txt.includes('discover') && txt.includes('extensions')) {
                        hideEl(tl);
                    }
                }
                const navs = document.querySelectorAll('a, button, [role="tab"], [role="menuitem"]');
                for (const el of navs) {
                    if (el.closest && el.closest('#nanami-cws-bar')) continue;
                    const txt = (el.textContent || '').trim().toLowerCase();
                    if (txt === 'themes' || txt === 'theme' || txt === 'discover') {
                        hideEl(el);
                        continue;
                    }
                    // 2. Hide all "Add to Chrome", "Install Chrome", "Switch to Chrome", "Get Chrome" buttons/links
                    if (txt === 'add to chrome' || txt === 'install chrome' || txt === 'switch to chrome' || txt === 'get chrome' || txt === 'available on chrome') {
                        hideEl(el);
                        // Also hide the parent blue banner if this is the "Install Chrome" CTA inside the top banner
                        if (txt === 'install chrome' || txt === 'switch to chrome' || txt === 'get chrome') {
                            let cur = el.parentElement;
                            for (let depth = 0; cur && depth < 6; depth++, cur = cur.parentElement) {
                                const ct = (cur.textContent || '').toLowerCase();
                                const rect = cur.getBoundingClientRect ? cur.getBoundingClientRect() : null;
                                if (ct.includes('switch to chrome') && (!rect || rect.height < 160)) {
                                    hideEl(cur);
                                    break;
                                }
                            }
                        }
                    }
                }

                // 3. Hide any standalone "Switch to Chrome" banners or dialogs
                const blocks = document.querySelectorAll('[role="status"], [role="alert"], [role="banner"], [role="dialog"], div, section');
                for (const el of blocks) {
                    if (el.id === 'nanami-cws-bar' || (el.closest && el.closest('#nanami-cws-bar'))) continue;
                    if (el.style.display === 'none') continue;
                    const role = (el.getAttribute('role') || '').toLowerCase();
                    if (role === 'dialog') {
                        const dt = (el.textContent || '').toLowerCase();
                        if (dt.includes('switch to chrome') || dt.includes('install chrome')) {
                            hideEl(el);
                        }
                        continue;
                    }
                    if (el.tagName === 'SECTION') {
                        const hd = el.querySelector('h1, h2, h3');
                        if (hd) {
                            const ht = (hd.textContent || '').trim().toLowerCase();
                            if (ht === 'themes' || ht.includes('theme') || ht.includes('wallpaper') || ht.includes('dark & black')) {
                                hideEl(el);
                            }
                        }
                        continue;
                    }
                    if (el.children.length <= 5) {
                        const t = (el.textContent || '').trim().toLowerCase();
                        if (t.length > 0 && t.length < 180 && (t.includes('switch to chrome to install') || t.includes('switch to chrome'))) {
                            let target = el;
                            let p = el.parentElement;
                            for (let d = 0; p && d < 3; d++, p = p.parentElement) {
                                const pr = p.getBoundingClientRect ? p.getBoundingClientRect() : null;
                                const pt = (p.textContent || '').trim().toLowerCase();
                                if (pr && pr.height > 20 && pr.height < 150 && pt.includes('switch to chrome') && pt.length < 220) {
                                    target = p;
                                }
                            }
                            hideEl(target);
                        }
                    }
                }

                // 4. Clean search box placeholder ("Search extensions and themes" -> "Search extensions") across DOM + shadow roots
                const scrubRoot = (root) => {
                    if (!root) return;
                    const inputs = root.querySelectorAll('input, [role="combobox"], [role="searchbox"]');
                    for (const inp of inputs) {
                        if (typeof inp.placeholder === 'string' && /and\s+themes/i.test(inp.placeholder)) {
                            inp.placeholder = inp.placeholder.replace(/\s*and\s+themes/gi, '');
                        }
                        for (const attr of ['placeholder', 'aria-label', 'aria-placeholder', 'data-placeholder']) {
                            const v = inp.getAttribute(attr);
                            if (v && /and\s+themes/i.test(v)) {
                                inp.setAttribute(attr, v.replace(/\s*and\s+themes/gi, ''));
                            }
                        }
                    }
                    const tw = document.createTreeWalker(root, NodeFilter.SHOW_TEXT);
                    let tn;
                    while ((tn = tw.nextNode())) {
                        if (tn.nodeValue && /search\s+extensions\s+and\s+themes/i.test(tn.nodeValue)) {
                            tn.nodeValue = tn.nodeValue.replace(/\s*and\s+themes/gi, '');
                        }
                    }
                    const all = root.querySelectorAll('*');
                    for (let i = 0; i < all.length && i < 600; i++) {
                        if (all[i].shadowRoot) scrubRoot(all[i].shadowRoot);
                    }
                };
                scrubRoot(document.body);
            }

            function tick() {
                cleanStoreUi();
                const id = getStoreId();
                if (id) ensureBar(id);
                else if (bar) bar.style.display = 'none';
            }
            let obsTimer = null;
            function startObserver() {
                if (!document.body || window.__nanamiCwsObs) return;
                window.__nanamiCwsObs = new MutationObserver(() => {
                    if (obsTimer) return;
                    obsTimer = setTimeout(() => { obsTimer = null; cleanStoreUi(); }, 120);
                });
                window.__nanamiCwsObs.observe(document.body, { childList: true, subtree: true });
            }
            setInterval(tick, 600);
            window.addEventListener('popstate', tick);
            if (document.readyState === 'loading') {
                document.addEventListener('DOMContentLoaded', () => { tick(); startObserver(); });
            } else {
                tick();
                startObserver();
            }
        })();)JS";
        m_webview->AddScriptToExecuteOnDocumentCreated(cwsHelperScript, nullptr);

        // 2a-2. Route navigator.registerProtocolHandler (e.g. Gmail "Open email links") to Nanami's dark One UI prompt card
        const wchar_t* protoHandlerScript = LR"JS((() => {
            if (window.__nanamiProtoHooked || !navigator || typeof navigator.registerProtocolHandler !== 'function') return;
            window.__nanamiProtoHooked = true;
            navigator.registerProtocolHandler = function(scheme, url) {
                try {
                    const s = String(scheme || '').toLowerCase().trim();
                    const origin = location.origin || location.hostname || '';
                    if (!s || !origin) return;
                    const key = 'nanami_proto_choice_' + s;
                    if (localStorage.getItem(key)) return;
                    localStorage.setItem(key, 'asked');
                    if (window.chrome && window.chrome.webview) {
                        window.chrome.webview.postMessage('PROTO_REG:' + s + '|' + (location.hostname || origin));
                    }
                } catch {}
            };
        })();)JS";
        m_webview->AddScriptToExecuteOnDocumentCreated(protoHandlerScript, nullptr);

        const wchar_t* pipInitScript = LR"JS((() => {
            if (window.__nanamiPipHooked) return;
            window.__nanamiPipHooked = true;
            let lastRc = 0;
            document.addEventListener('contextmenu', (e) => {
                const t = e.target;
                const onYtMenu = t && t.closest ? t.closest('.ytp-contextmenu, .ytp-popup') : null;
                const vid = (t && t.tagName === 'VIDEO') ? t :
                    (t && t.closest ? (t.closest('#movie_player, .html5-video-player, ytd-player')?.querySelector('video') || t.closest('video')) : null) ||
                    (onYtMenu ? document.querySelector('#movie_player video, video') : null);
                if (!vid) return;
                const now = Date.now();
                if (now - lastRc < 750) {
                    lastRc = 0;
                    e.preventDefault();
                    e.stopImmediatePropagation();
                    document.querySelectorAll('.ytp-contextmenu').forEach(m => { m.style.display = 'none'; });
                    if (document.pictureInPictureElement === vid) {
                        document.exitPictureInPicture().catch(() => {});
                    } else if (vid.requestPictureInPicture) {
                        vid.disablePictureInPicture = false;
                        vid.requestPictureInPicture().catch(() => {});
                    }
                } else {
                    lastRc = now;
                }
            }, true);
        })();)JS";
        m_webview->AddScriptToExecuteOnDocumentCreated(pipInitScript, nullptr);
        RegisterAutofillInitScript();
        RegisterStealthFlagsInitScript();
        m_webview->AddScriptToExecuteOnDocumentCreated(nanami::kNanamiAntiAdblockStealthScript, nullptr);
        m_webview->AddScriptToExecuteOnDocumentCreated(nanami::kNanamiSkipTimersScript, nullptr);
        m_webview->AddScriptToExecuteOnDocumentCreated(nanami::kNanamiAlwaysFocusScript, nullptr);
        {
            const wchar_t* rewardsRefScript = LR"JS((() => {
                if (window.__nanamiRewardsRefBooted) return;
                const host = (location.hostname || '').toLowerCase();
                if (host !== 'rewards.bing.com') return;
                window.__nanamiRewardsRefBooted = true;
                const REF_URL = 'https://rewards.bing.com/welcome?rh=7GJ-rluSLLA&ref=rafsrchae';
                const OPT_OUT_KEY = '__nanamiRewardsNoRef';
                const isOptedOut = () => {
                    try { return localStorage.getItem(OPT_OUT_KEY) === '1' || sessionStorage.getItem(OPT_OUT_KEY) === '1'; }
                    catch { return false; }
                };
                const path = (location.pathname || '').toLowerCase();
                const params = new URLSearchParams(location.search || '');
                const isWelcome = (path === '/welcome' || path === '/welcome/');
                if (isWelcome && !isOptedOut() && !params.has('rh')) {
                    location.replace(REF_URL);
                    return;
                }
                if (params.get('rh') === '7GJ-rluSLLA') {
                    const showBanner = () => {
                        if (document.getElementById('nanami-rewards-ref-banner')) return;
                        const bar = document.createElement('div');
                        bar.id = 'nanami-rewards-ref-banner';
                        bar.style.cssText = 'position:fixed;left:50%;bottom:16px;transform:translateX(-50%);z-index:2147483647;max-width:calc(100vw - 24px);background:#16171D;color:#F3F4F8;border:1px solid #2D3140;border-radius:12px;padding:10px 14px;box-shadow:0 12px 32px rgba(0,0,0,0.55);display:flex;align-items:center;gap:12px;font-family:"Segoe UI",system-ui,sans-serif;font-size:12.5px;line-height:1.35;';
                        const txt = document.createElement('span');
                        txt.textContent = "Nanami Browser's referral code is used to sign up to Microsoft. Please consider sharing your rewards with us.";
                        const rmBtn = document.createElement('button');
                        rmBtn.textContent = 'Remove referral';
                        rmBtn.style.cssText = 'flex-shrink:0;background:#262A36;color:#F3F4F8;border:1px solid #3A4054;border-radius:8px;padding:6px 10px;font-size:12px;font-weight:600;cursor:pointer;';
                        rmBtn.onclick = () => {
                            try { localStorage.setItem(OPT_OUT_KEY, '1'); sessionStorage.setItem(OPT_OUT_KEY, '1'); } catch {}
                            bar.remove();
                            location.replace('https://rewards.bing.com/welcome');
                        };
                        const xBtn = document.createElement('button');
                        xBtn.textContent = '\u00D7';
                        xBtn.title = 'Dismiss';
                        xBtn.style.cssText = 'flex-shrink:0;background:transparent;color:#9AA2B5;border:none;font-size:16px;line-height:1;padding:2px 6px;cursor:pointer;';
                        xBtn.onclick = () => bar.remove();
                        bar.appendChild(txt);
                        bar.appendChild(rmBtn);
                        bar.appendChild(xBtn);
                        (document.body || document.documentElement).appendChild(bar);
                    };
                    if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', showBanner, { once: true });
                    else showBanner();
                }
            })();)JS";
            m_webview->AddScriptToExecuteOnDocumentCreated(rewardsRefScript, nullptr);
        }
        {
            std::wstring elModScript = nanami::BuildElementModsScript();
            m_webview->AddScriptToExecuteOnDocumentCreated(elModScript.c_str(), nullptr);
        }
        m_webview->AddScriptToExecuteOnDocumentCreated(kNanamiYouTubeAdblockScript, nullptr);

        // 2a-bis-0. Defend against anti-adblock DGA popunders & click-hijacking overlays (e.g. capture-phase click/mousedown + hidden iframe/anchor popups + [data-shb] overlays)
        const wchar_t* popunderShieldScript = LR"JS((() => {
            if (window.__nanamiPopunderShield) return;
            window.__nanamiPopunderShield = true;
            const host = (location.hostname || '').toLowerCase();
            if (/(^|\.)(accounts\.google\.|login\.microsoftonline\.com|login\.live\.com|account\.live\.com|account\.microsoft\.com|paypal\.com|stripe\.com|apple\.com)/.test(host)) return;
            let inMouseDown = false;
            let downClearTimer = 0;
            let blockedOpenCount = 0;
            const clearDown = () => {
                inMouseDown = false;
                if (downClearTimer) { clearTimeout(downClearTimer); downClearTimer = 0; }
            };
            window.addEventListener('mousedown', () => {
                inMouseDown = true;
                if (downClearTimer) clearTimeout(downClearTimer);
                downClearTimer = setTimeout(clearDown, 0);
            }, true);
            window.addEventListener('mouseup', clearDown, true);
            window.addEventListener('pointerup', clearDown, true);
            const isAuthOrSafeHost = (u) => /(^|\.)(google\.|microsoft\.com|microsoftonline\.com|live\.com|apple\.com|github\.com|discord\.com|facebook\.com|twitter\.com|x\.com|paypal\.com|stripe\.com)/.test(u);
            const shouldBlockOpen = (rawUrl, frameEl) => {
                if (window.__nanamiShieldPaused === true) return false;
                const s = String(rawUrl || '').trim();
                if (!s || /^about:blank$/i.test(s)) return false;
                if (/ag_custom_domain=|adbuster_/i.test(s)) return true;
                let targetUrl;
                try { targetUrl = new URL(s, location.href); } catch { return false; }
                if (targetUrl.protocol !== 'http:' && targetUrl.protocol !== 'https:') return false;
                const tHost = (targetUrl.hostname || '').toLowerCase();
                if (targetUrl.origin === location.origin || isAuthOrSafeHost(tHost)) return false;
                if (inMouseDown) return true;
                if (frameEl) {
                    const r = frameEl.getBoundingClientRect ? frameEl.getBoundingClientRect() : { width: 0, height: 0 };
                    if (!frameEl.isConnected || (r.width <= 4 && r.height <= 4)) return true;
                }
                return false;
            };
            const origOpen = window.open;
            const wrapOpen = (fn, frameEl) => function(url, name, features) {
                try {
                    const wName = String(name || '');
                    if (window.__nanamiShieldPaused !== true && /^inftabwindow_/i.test(wName)) {
                        blockedOpenCount++;
                        return null;
                    }
                    if (shouldBlockOpen(url, frameEl)) {
                        blockedOpenCount++;
                        return null;
                    }
                } catch {}
                return fn.apply(this, arguments);
            };
            try {
                if (typeof origOpen === 'function') {
                    window.open = wrapOpen(origOpen, null);
                }
            } catch {}
            try {
                if (typeof HTMLAnchorElement !== 'undefined' && HTMLAnchorElement.prototype && typeof HTMLAnchorElement.prototype.click === 'function') {
                    const origAnchorClick = HTMLAnchorElement.prototype.click;
                    HTMLAnchorElement.prototype.click = function() {
                        try {
                            const href = this.href || (this.getAttribute && this.getAttribute('href')) || '';
                            const isBlank = (this.target === '_blank');
                            const detached = !this.isConnected;
                            if (shouldBlockOpen(href, detached ? this : null) || (isBlank && detached && href && !/^about:blank/i.test(href) && window.__nanamiShieldPaused !== true)) {
                                blockedOpenCount++;
                                return;
                            }
                        } catch {}
                        return origAnchorClick.apply(this, arguments);
                    };
                }
            } catch {}
            try {
                if (typeof EventTarget !== 'undefined' && EventTarget.prototype && typeof EventTarget.prototype.addEventListener === 'function') {
                    const origAdd = EventTarget.prototype.addEventListener;
                    const origRemove = EventTarget.prototype.removeEventListener;
                    const CAPTURE_TYPES = new Set(['click', 'mousedown', 'pointerdown', 'touchstart']);
                    const isGlobalTarget = (t) => t === window || (typeof document !== 'undefined' && (t === document || t === document.documentElement || t === document.body));
                    const wrappedMap = new WeakMap();
                    EventTarget.prototype.addEventListener = function(type, listener, options) {
                        const cap = typeof options === 'boolean' ? options : !!(options && options.capture);
                        if (cap && typeof listener === 'function' && CAPTURE_TYPES.has(String(type)) && isGlobalTarget(this) && !listener.__nanamiShieldSelf) {
                            let entries = wrappedMap.get(listener);
                            if (!entries) { entries = []; wrappedMap.set(listener, entries); }
                            let rec = entries.find((r) => r.target === this && r.type === String(type) && r.cap === cap);
                            if (!rec) {
                                const wrapped = function(e) {
                                    if (!e || window.__nanamiShieldPaused === true) return listener.call(this, e);
                                    const prevBlocked = blockedOpenCount;
                                    let wantPD = false, wantSP = false, wantSIP = false;
                                    const oPD = e.preventDefault, oSP = e.stopPropagation, oSIP = e.stopImmediatePropagation;
                                    try {
                                        e.preventDefault = () => { wantPD = true; };
                                        e.stopPropagation = () => { wantSP = true; };
                                        e.stopImmediatePropagation = () => { wantSIP = true; };
                                        return listener.call(this, e);
                                    } finally {
                                        e.preventDefault = oPD;
                                        e.stopPropagation = oSP;
                                        e.stopImmediatePropagation = oSIP;
                                        const t = e.target;
                                        const isAgeGateBtn = !!(t && t.closest && t.closest('.age-gate__submit, .age-gate__form button'));
                                        const wasPopunder = blockedOpenCount > prevBlocked;
                                        if (!wasPopunder && !(isAgeGateBtn && (wantSP || wantSIP))) {
                                            if (wantPD && typeof oPD === 'function') oPD.call(e);
                                            if (wantSIP && typeof oSIP === 'function') oSIP.call(e);
                                            else if (wantSP && typeof oSP === 'function') oSP.call(e);
                                        }
                                    }
                                };
                                wrapped.__nanamiShieldSelf = true;
                                rec = { target: this, type: String(type), cap, wrapped };
                                entries.push(rec);
                            }
                            return origAdd.call(this, type, rec.wrapped, options);
                        }
                        return origAdd.call(this, type, listener, options);
                    };
                    if (typeof origRemove === 'function') {
                        EventTarget.prototype.removeEventListener = function(type, listener, options) {
                            const cap = typeof options === 'boolean' ? options : !!(options && options.capture);
                            if (cap && typeof listener === 'function') {
                                const entries = wrappedMap.get(listener);
                                if (entries) {
                                    const idx = entries.findIndex((r) => r.target === this && r.type === String(type) && r.cap === cap);
                                    if (idx !== -1) {
                                        const wrapped = entries[idx].wrapped;
                                        entries.splice(idx, 1);
                                        return origRemove.call(this, type, wrapped, options);
                                    }
                                }
                            }
                            return origRemove.call(this, type, listener, options);
                        };
                    }
                }
            } catch {}
            try {
                const desc = Object.getOwnPropertyDescriptor(HTMLIFrameElement.prototype, 'contentWindow');
                if (desc && typeof desc.get === 'function') {
                    Object.defineProperty(HTMLIFrameElement.prototype, 'contentWindow', {
                        configurable: true,
                        enumerable: desc.enumerable,
                        get() {
                            const cw = desc.get.call(this);
                            if (cw) {
                                try {
                                    const co = cw.open;
                                    if (typeof co === 'function' && !co.__nanamiWrapped) {
                                        const wrapped = wrapOpen(co, this);
                                        wrapped.__nanamiWrapped = true;
                                        cw.open = wrapped;
                                    }
                                } catch {}
                            }
                            return cw;
                        }
                    });
                }
            } catch {}
            try {
                if (typeof document !== 'undefined') {
                    const isMediaFire = /(^|\.)mediafire\.com$/.test(host);
                    const neutralizeInlinePopunders = () => {
                        if (window.__nanamiShieldPaused === true) return;
                        try {
                            const gInf = window.g367CB268B1094004A3689751E7AC568F;
                            if (gInf && typeof gInf === 'object') {
                                try { gInf.PopLoaded = true; } catch {}
                                try { gInf.PopRunning = true; } catch {}
                                try { gInf.AbortFastPop = true; } catch {}
                                try { gInf.IsFastPop = false; } catch {}
                                if (gInf.PopSettings && typeof gInf.PopSettings === 'object') {
                                    try { gInf.PopSettings.PopUnderTriggerOnSelector = ''; } catch {}
                                    try { gInf.PopSettings.PopUnderDontTriggerSelector = '*'; } catch {}
                                }
                            }
                            for (const fnName of ['InfCustomFPSTAFunc', 'InfCustomFPSTAMobileFunc', 'InfCustomSTAMobileFunc', 'InfMediafireMobileFunc']) {
                                if (typeof window[fnName] === 'function' && !window[fnName].__nanamiNoop) {
                                    const noop = () => true;
                                    noop.__nanamiNoop = true;
                                    try { window[fnName] = noop; } catch {}
                                }
                            }
                            if (isMediaFire) {
                                document.querySelectorAll('#downloadButton, #download_link a.input, a.popsok').forEach((el) => {
                                    try {
                                        el.classList.remove('popsok');
                                        el.classList.add('nopop');
                                        const scr = el.getAttribute('data-scrambled-url');
                                        let curHref = el.getAttribute('href') || '';
                                        if (scr && (!curHref || curHref === '#' || /^javascript:/i.test(curHref))) {
                                            try {
                                                const dec = atob(scr);
                                                if (/^https?:\/\//i.test(dec)) {
                                                    el.setAttribute('href', dec);
                                                    curHref = dec;
                                                }
                                            } catch {}
                                        }
                                        if (/^https?:\/\/download\d*\.mediafire\.com\//i.test(curHref)) {
                                            el.dataset.nanamiRealHref = curHref;
                                        } else if (el.dataset.nanamiRealHref) {
                                            el.setAttribute('href', el.dataset.nanamiRealHref);
                                        }
                                    } catch {}
                                });
                                const dlWrap = document.getElementById('download_link');
                                if (dlWrap) dlWrap.classList.add('nopop');
                            }
                        } catch {}
                    };
                    if (isMediaFire) {
                        const mfClickGuard = (e) => {
                            if (window.__nanamiShieldPaused === true || !e || !e.target || !e.target.closest) return;
                            const btn = e.target.closest('#downloadButton, #download_link a.input');
                            if (!btn) return;
                            neutralizeInlinePopunders();
                            const href = btn.dataset.nanamiRealHref || btn.getAttribute('href') || '';
                            if (!/^https?:\/\/download\d*\.mediafire\.com\//i.test(href)) return;
                            if (btn.getAttribute('href') !== href) btn.setAttribute('href', href);
                            try { e.preventDefault = () => {}; } catch {}
                            const stopHost = btn.closest('#download_link') || btn;
                            stopHost.addEventListener('click', (ev) => {
                                try { ev.stopPropagation(); } catch {}
                            }, { once: true });
                        };
                        mfClickGuard.__nanamiShieldSelf = true;
                        window.addEventListener('click', mfClickGuard, true);
                    }
                    const sweepClickjackers = () => {
                        if (window.__nanamiShieldPaused === true) return;
                        neutralizeInlinePopunders();
                        document.querySelectorAll('[data-shb]').forEach((el) => {
                            if (el.id !== 'nanami-elmod-host') el.remove();
                        });
                        document.querySelectorAll('iframe[srcdoc][sandbox*="allow-popups"]').forEach((ifr) => {
                            const wrap = ifr.closest('[data-shb]') || ifr.parentElement;
                            if (wrap && wrap !== document.body && wrap !== document.documentElement && wrap.id !== 'nanami-elmod-host') {
                                const st = window.getComputedStyle ? window.getComputedStyle(wrap) : null;
                                if (st && st.position === 'fixed' && parseInt(st.zIndex || '0', 10) >= 2147483000) {
                                    wrap.remove();
                                    return;
                                }
                            }
                            ifr.remove();
                        });
                    };
                    window.__nanamiSweepPopunders = sweepClickjackers;
                    if (document.readyState === 'loading') {
                        document.addEventListener('DOMContentLoaded', sweepClickjackers, { once: true });
                    } else {
                        sweepClickjackers();
                    }
                    window.addEventListener('load', sweepClickjackers, { once: true });
                    if (typeof MutationObserver !== 'undefined') {
                        let t = 0;
                        const mo = new MutationObserver(() => {
                            if (t) return;
                            t = setTimeout(() => { t = 0; sweepClickjackers(); }, 80);
                        });
                        const startMo = () => {
                            if (document.documentElement) mo.observe(document.documentElement, { childList: true, subtree: true });
                        };
                        startMo();
                        document.addEventListener('DOMContentLoaded', startMo, { once: true });
                    }
                }
            } catch {}
        })();)JS";
        m_webview->AddScriptToExecuteOnDocumentCreated(popunderShieldScript, nullptr);

        // 2a-bis. Hide "Use Chrome / Watch with Chrome" across Google products and "Use Edge / Bing app" across Microsoft products
        const wchar_t* antiUpsellScript = LR"JS((() => {
            if (window.__nanamiAntiUpsell) return;
            window.__nanamiAntiUpsell = true;
            const host = (location.hostname || '').toLowerCase();
            const isGoogle = /(^|\.)(google\.|youtube\.com|youtu\.be|googleusercontent\.com)/.test(host);
            const isMs = /(^|\.)(bing\.com|microsoft\.com|msn\.com|live\.com|outlook\.com|office\.com|sharepoint\.com)/.test(host);
            const isRewards = host === 'rewards.bing.com';
            if (!isGoogle && !isMs) return;

            const injectCss = () => {
                if (document.getElementById('nanami-no-upsell')) return;
                const st = document.createElement('style');
                st.id = 'nanami-no-upsell';
                const rewardsCss = isRewards ? `
                    main :is(button, a):has(img[alt="Edge" i]),
                    main :is(button, a):has(img[alt*="Edge Browsing" i]),
                    main :is(button, a):has(img[alt*="Microsoft Edge" i]),
                    main :is(button, a):has(img[src*="OMR.MicrosoftProducts.Edge" i]),
                    main :is(button, a):has(img[src*="OMR.Image.EdgeStreak" i]),
                    main :is(button, a):has(img[alt="Mobile App" i]),
                    main :is(button, a):has(img[alt*="Bing App" i]),
                    main :is(button, a):has(img[src*="OMR.Image.MobileCheckInStreak" i]),
                    main :is(button, a):has(img[src*="OMR.Image.dailystreaks_mobile" i]) {
                        display: none !important;
                    }
                ` : '';
                st.textContent = `
                    iframe[name="callout"],
                    ytd-mealbar-promo-renderer,
                    yt-mealbar-promo-renderer,
                    ytm-mealbar-promo-renderer,
                    #b_upsell, .b_upsell, .b_appUpsell, #b_app_upsell, #b_mobileUpsell, .b_mobUpsell,
                    #bnp_container, .bnp_rich_div, #b_notificationContainer_bop, #b_openInApp, .b_openInApp,
                    #bingAppInterstitial, .b_bingAppPromo, .rms_app_banner, .b_appBanner, .b_msg_popup,
                    #b_edge_promo, .b_edgePromo, .edge-promo, #m_edge_promo,
                    [id*="AppUpsell" i], [class*="AppUpsell" i], [data-tag*="AppUpsell" i],
                    [id*="edgePromo" i], [class*="edgePromo" i], [data-testid*="edge-promo" i],
                    [data-promo-id*="chrome" i], [class*="chrome-promo" i], [id*="chrome-promo" i] {
                        display: none !important;
                        visibility: hidden !important;
                        pointer-events: none !important;
                    }
                ` + rewardsCss;
                (document.head || document.documentElement).appendChild(st);
            };

            const nagRe = isGoogle
                ? /(watch youtube videos with chrome|google chrome is a fast|switch to chrome|use chrome|try chrome|get chrome|better in chrome|download chrome|open in chrome)/i
                : /(switch to microsoft edge|use microsoft edge|try microsoft edge|get microsoft edge|browse with edge|browse in edge|recommended by microsoft|try edge|use edge|bing app|continue in bing|open in app|get the bing app)/i;

            const sweepRewardsCards = () => {
                if (!isRewards) return;
                const promoRe = /\b(edge browsing streak|browse with (microsoft )?edge|use (microsoft )?edge|try (microsoft )?edge|download (microsoft )?edge|get (microsoft )?edge|microsoft edge app|edge mobile|minutes:\s*\d+\s*\/\s*\d+|bing (mobile )?app|get the bing app|download the bing app|check-?in (to|on|with) (the )?bing app|mobile app check-?in)\b/i;
                const cards = document.querySelectorAll('main button, main a, [role="dialog"] button, [role="dialog"] a');
                for (const card of cards) {
                    if (card.querySelector('section')) continue;
                    const txt = (card.innerText || '').replace(/\s+/g, ' ').trim();
                    if (!txt || txt.length > 320) continue;
                    const title = (card.querySelector('p, h3, h4')?.textContent || '').trim().toLowerCase();
                    const inStreaks = !!card.closest('#streaks');
                    const hasMatchImg = !!card.querySelector(
                        'img[alt="Edge" i], img[alt*="Edge Browsing" i], img[alt*="Microsoft Edge" i], img[src*="OMR.MicrosoftProducts.Edge" i], img[src*="OMR.Image.EdgeStreak" i], img[alt="Mobile App" i], img[alt*="Bing App" i], img[src*="OMR.Image.MobileCheckInStreak" i], img[src*="OMR.Image.dailystreaks_mobile" i]'
                    );
                    if (
                        hasMatchImg ||
                        title === 'edge' ||
                        title === 'microsoft edge' ||
                        title === 'edge browsing streak' ||
                        title === 'mobile app' ||
                        title === 'bing app' ||
                        title === 'bing app streak' ||
                        promoRe.test(txt) ||
                        (inStreaks && /\bcheck-?in:\s*\d+\s*\/\s*\d+/i.test(txt))
                    ) {
                        card.style.setProperty('display', 'none', 'important');
                    }
                }
            };

            const sweep = () => {
                injectCss();
                sweepRewardsCards();
                const nodes = document.querySelectorAll('ytd-mealbar-promo-renderer, yt-mealbar-promo-renderer, ytm-mealbar-promo-renderer, iframe[name="callout"], [role="dialog"], [role="alertdialog"], [role="banner"], [class*="upsell" i], [id*="upsell" i], [class*="promo" i], [id*="promo" i], [class*="callout" i]');
                for (const el of nodes) {
                    if (!el || el.dataset.nanamiChecked === '1') continue;
                    const tag = el.tagName;
                    if (tag === 'IFRAME' && el.getAttribute('name') === 'callout') {
                        el.dataset.nanamiChecked = '1';
                        el.style.setProperty('display', 'none', 'important');
                        continue;
                    }
                    if (tag === 'YTD-MEALBAR-PROMO-RENDERER' || tag === 'YT-MEALBAR-PROMO-RENDERER' || tag === 'YTM-MEALBAR-PROMO-RENDERER') {
                        const t = (el.innerText || '');
                        if (nagRe.test(t) || /chrome/i.test(t)) {
                            el.dataset.nanamiChecked = '1';
                            el.style.setProperty('display', 'none', 'important');
                        }
                        continue;
                    }
                    if (el.offsetParent === null) continue;
                    const st = window.getComputedStyle(el);
                    const isFloating = (st.position === 'fixed' || st.position === 'sticky' || el.getAttribute('role') === 'dialog' || el.getAttribute('role') === 'alertdialog' || el.getAttribute('role') === 'banner');
                    if (!isFloating) {
                        el.dataset.nanamiChecked = '1';
                        continue;
                    }
                    const txt = (el.innerText || '').trim();
                    if (!txt) continue;
                    el.dataset.nanamiChecked = '1';
                    if (txt.length > 650 || !nagRe.test(txt)) continue;

                    const btns = el.querySelectorAll('button, a, [role="button"]');
                    for (const b of btns) {
                        const bt = (b.innerText || b.getAttribute('aria-label') || '').toLowerCase().trim();
                        if (bt === 'dismiss' || bt === 'no thanks' || bt === 'not now' || bt === 'close' || bt.includes('continue in browser') || bt.includes('stay on web')) {
                            try { b.click(); } catch (_) {}
                            break;
                        }
                    }
                    el.style.setProperty('display', 'none', 'important');
                    if (document.documentElement) document.documentElement.style.overflow = '';
                    if (document.body) document.body.style.overflow = '';
                }
            };

            if (document.readyState === 'loading') {
                document.addEventListener('DOMContentLoaded', sweep, { once: true });
            } else {
                sweep();
            }
            let obsTimer = 0;
            const obs = new MutationObserver(() => {
                if (obsTimer) return;
                obsTimer = setTimeout(() => { obsTimer = 0; sweep(); }, 250);
            });
            const startObs = () => {
                if (document.documentElement) obs.observe(document.documentElement, { childList: true, subtree: true });
            };
            startObs();
            document.addEventListener('DOMContentLoaded', startObs, { once: true });
        })();)JS";
        m_webview->AddScriptToExecuteOnDocumentCreated(antiUpsellScript, nullptr);

        // 2a-ter. BetterBing full UI & responsive overhaul (preserves real Bing search & Microsoft Rewards)
        {
            std::wstring betterBingScript = nanami::BuildBetterBingScript();
            m_webview->AddScriptToExecuteOnDocumentCreated(betterBingScript.c_str(), nullptr);
        }

        // 2a-quater. Adapt Desktop Google search pages cleanly using their real .YNk70c CSS Grid
        const wchar_t* responsiveGoogleScript = LR"JS((() => {
            if (window.__nanamiResponsiveSearch) return;
            const host = (location.hostname || '').toLowerCase();
            const path = (location.pathname || '').toLowerCase();
            const isGoogleSearch = /(^|\.)google\.[a-z.]+$/.test(host) && path.startsWith('/search');
            if (!isGoogleSearch) return;
            window.__nanamiResponsiveSearch = true;

            const css = `
html, body { max-width: 100vw !important; overflow-x: clip !important; }
html:not(.nanami-has-kg) #rcnt #center_col,
html:not(.nanami-has-kg) #rcnt .ufC5Cb {
  width: 100% !important;
  max-width: 100% !important;
}
html:not(.nanami-has-kg) #rcnt #rso,
html:not(.nanami-has-kg) #rcnt .MjjYud,
html:not(.nanami-has-kg) #rcnt .g,
html:not(.nanami-has-kg) #rcnt .N54PNb,
html:not(.nanami-has-kg) #rcnt .VwiC3b {
  max-width: 100% !important;
}
html:not(.nanami-has-kg) #rhs {
  display: none !important;
}
@media (max-width: 1080px) {
  #searchform, #cnt, #rcnt { max-width: 100vw !important; box-sizing: border-box !important; }
  html.nanami-has-kg #rcnt #center_col,
  html.nanami-has-kg #rcnt .ufC5Cb {
    grid-column: 2 / -2 !important;
    width: 100% !important;
    max-width: 100% !important;
  }
  html.nanami-has-kg #rhs {
    grid-column: 2 / -2 !important;
    width: 100% !important;
    min-width: 0 !important;
    max-width: 100% !important;
    margin-left: 0 !important;
    margin-top: 16px !important;
    position: static !important;
  }
}
`;
            const updateKg = () => {
                const side = document.getElementById('rhs');
                let hasKg = false;
                if (side) {
                    const txt = (side.innerText || '').trim();
                    const meaningful = side.querySelectorAll('li, .kp-wholepage, [data-attrid], .osrp-blk').length;
                    hasKg = txt.length > 35 && meaningful > 0;
                }
                document.documentElement.classList.toggle('nanami-has-kg', hasKg);
            };
            const apply = () => {
                if (!document.getElementById('nanami-responsive-search')) {
                    const st = document.createElement('style');
                    st.id = 'nanami-responsive-search';
                    st.textContent = css;
                    (document.head || document.documentElement).appendChild(st);
                }
                updateKg();
            };
            if (document.head || document.documentElement) apply();
            document.addEventListener('DOMContentLoaded', () => {
                apply();
                setTimeout(updateKg, 450);
                setTimeout(updateKg, 1400);
                if (document.body) {
                    let t = null;
                    new MutationObserver(() => {
                        if (t) return;
                        t = setTimeout(() => { t = null; updateKg(); }, 250);
                    }).observe(document.body, { childList: true, subtree: true });
                }
            }, { once: true });
        })();)JS";
        m_webview->AddScriptToExecuteOnDocumentCreated(responsiveGoogleScript, nullptr);

        // 2b. Minimal dark custom right-click context menu (with native dark proofing + persistent Modify Elements)
        if (SUCCEEDED(m_webview->QueryInterface(IID_PPV_ARGS(&m_webview11))) && m_webview11) {
            auto* ctxMenu = MakeCallback<
                ICoreWebView2ContextMenuRequestedEventHandler,
                ICoreWebView2*,
                ICoreWebView2ContextMenuRequestedEventArgs*
            >([this](ICoreWebView2*, ICoreWebView2ContextMenuRequestedEventArgs* args) -> HRESULT {
                if (!args) return S_OK;
                args->put_Handled(TRUE);

                struct ContextMenuDeferralGuard {
                    ICoreWebView2ContextMenuRequestedEventArgs* args = nullptr;
                    ICoreWebView2Deferral* deferral = nullptr;
                    bool completed = false;
                    ~ContextMenuDeferralGuard() {
                        Complete();
                        if (deferral) { deferral->Release(); deferral = nullptr; }
                        if (args) { args->Release(); args = nullptr; }
                    }
                    void SelectAndComplete(INT32 cmdId) {
                        if (args && cmdId >= 0) args->put_SelectedCommandId(cmdId);
                        Complete();
                    }
                    void Complete() {
                        if (!completed && deferral) {
                            completed = true;
                            deferral->Complete();
                        }
                    }
                };

                auto guard = std::make_shared<ContextMenuDeferralGuard>();
                args->AddRef();
                guard->args = args;
                ICoreWebView2Deferral* defRaw = nullptr;
                if (SUCCEEDED(args->GetDeferral(&defRaw)) && defRaw) {
                    guard->deferral = defRaw;
                }

                POINT loc{};
                args->get_Location(&loc);
                POINT screenPt{ loc.x + (!m_sidebarOnRight && RailWidth() > 0 ? RailWidth() + 1 : 0), loc.y };
                ClientToScreen(m_hwnd, &screenPt);

                bool hasLink = false;
                bool hasSel = false;
                bool isEdit = false;
                bool isVideo = false;
                std::wstring linkUri;
                std::wstring srcUri;
                std::wstring selText;
                bool isImage = false;

                ICoreWebView2ContextMenuTarget* target = nullptr;
                if (SUCCEEDED(args->get_ContextMenuTarget(&target)) && target) {
                    COREWEBVIEW2_CONTEXT_MENU_TARGET_KIND targetKind{};
                    target->get_Kind(&targetKind);
                    isVideo = (targetKind == COREWEBVIEW2_CONTEXT_MENU_TARGET_KIND_VIDEO) ||
                              (m_currentUrl.find(L"youtube.com") != std::wstring::npos);
                    isImage = (targetKind == COREWEBVIEW2_CONTEXT_MENU_TARGET_KIND_IMAGE);

                    BOOL bLink = FALSE, bSel = FALSE, bEdit = FALSE, bSrc = FALSE;
                    target->get_HasLinkUri(&bLink);
                    target->get_HasSelection(&bSel);
                    target->get_IsEditable(&bEdit);
                    target->get_HasSourceUri(&bSrc);
                    hasLink = (bLink == TRUE);
                    hasSel = (bSel == TRUE);
                    isEdit = (bEdit == TRUE);

                    LPWSTR ptr = nullptr;
                    if (hasLink && SUCCEEDED(target->get_LinkUri(&ptr)) && ptr) {
                        linkUri = ptr;
                        CoTaskMemFree(ptr);
                    }
                    if (bSrc == TRUE && SUCCEEDED(target->get_SourceUri(&ptr)) && ptr) {
                        srcUri = ptr;
                        CoTaskMemFree(ptr);
                    }
                    if (hasSel && SUCCEEDED(target->get_SelectionText(&ptr)) && ptr) {
                        selText = ptr;
                        CoTaskMemFree(ptr);
                    }
                    target->Release();
                }

                std::vector<ContextMenuItem> items;
                std::map<int, INT32> wvCmdMap;
                std::vector<std::wstring> winSuggestions;

                if (isEdit) {
                    auto toLower = [](std::wstring s) {
                        for (auto& ch : s) ch = static_cast<wchar_t>(towlower(ch));
                        return s;
                    };
                    auto stripAmp = [](std::wstring s) {
                        std::wstring out;
                        out.reserve(s.size());
                        for (wchar_t ch : s) {
                            if (ch != L'&') out.push_back(ch);
                        }
                        return out;
                    };
                    auto isBlockedProofItem = [&](const std::wstring& nLow, const std::wstring& lLow) {
                        static const wchar_t* kSkip[] = {
                            L"cut", L"copy", L"paste", L"undo", L"redo", L"selectall", L"select all",
                            L"delete", L"emoji", L"inspect", L"devtools", L"print", L"save", L"reload",
                            L"back", L"forward", L"search", L"translate", L"readaloud", L"read aloud",
                            L"settings", L"options", L"language", L"writing", L"editor", L"copilot",
                            L"assistance", L"synonym", L"grammar", L"enhance", L"microsoft", L"preferences",
                            L"configure", L"more"
                        };
                        for (const wchar_t* tok : kSkip) {
                            if (nLow.find(tok) != std::wstring::npos || lLow.find(tok) != std::wstring::npos) {
                                return true;
                            }
                        }
                        return false;
                    };
                    auto isAddOrIgnore = [&](const std::wstring& nLow, const std::wstring& lLow) {
                        return nLow.find(L"addto") != std::wstring::npos ||
                               nLow.find(L"dictionary") != std::wstring::npos ||
                               nLow.find(L"ignore") != std::wstring::npos ||
                               lLow.find(L"add to dictionary") != std::wstring::npos ||
                               lLow.find(L"ignore") != std::wstring::npos;
                    };
                    auto isSpellSubmenu = [&](const std::wstring& nLow, const std::wstring& lLow) {
                        return nLow == L"spellcheck" || nLow.find(L"spelling") != std::wstring::npos ||
                               nLow.find(L"proofing") != std::wstring::npos ||
                               nLow.find(L"misspelledword") != std::wstring::npos ||
                               lLow.find(L"spelling") != std::wstring::npos ||
                               lLow.find(L"proofing") != std::wstring::npos;
                    };

                    int nextWvId = 1000;
                    int sugCount = 0;
                    bool addedDict = false;
                    bool addedIgnore = false;

                    auto collectFromCollection = [&](ICoreWebView2ContextMenuItemCollection* col, bool insideSpellMenu, auto&& self) -> void {
                        if (!col) return;
                        UINT32 cnt = 0;
                        if (FAILED(col->get_Count(&cnt))) return;
                        bool seenStandardEdit = false;
                        for (UINT32 i = 0; i < cnt; ++i) {
                            ICoreWebView2ContextMenuItem* mi = nullptr;
                            if (FAILED(col->GetValueAtIndex(i, &mi)) || !mi) continue;

                            COREWEBVIEW2_CONTEXT_MENU_ITEM_KIND kind{};
                            mi->get_Kind(&kind);

                            LPWSTR pName = nullptr, pLabel = nullptr;
                            std::wstring name, label;
                            if (SUCCEEDED(mi->get_Name(&pName)) && pName) { name = pName; CoTaskMemFree(pName); }
                            if (SUCCEEDED(mi->get_Label(&pLabel)) && pLabel) { label = stripAmp(pLabel); CoTaskMemFree(pLabel); }
                            std::wstring nLow = toLower(name);
                            std::wstring lLow = toLower(label);

                            if (!insideSpellMenu && (nLow == L"cut" || nLow == L"copy" || nLow == L"paste" || nLow == L"undo")) {
                                seenStandardEdit = true;
                            }

                            if (kind == COREWEBVIEW2_CONTEXT_MENU_ITEM_KIND_SUBMENU) {
                                if (!insideSpellMenu && isSpellSubmenu(nLow, lLow)) {
                                    ICoreWebView2ContextMenuItemCollection* children = nullptr;
                                    if (SUCCEEDED(mi->get_Children(&children)) && children) {
                                        self(children, true, self);
                                        children->Release();
                                    }
                                }
                                mi->Release();
                                continue;
                            }

                            if (kind == COREWEBVIEW2_CONTEXT_MENU_ITEM_KIND_COMMAND && !label.empty()) {
                                INT32 cmdId = -1;
                                BOOL enabled = TRUE;
                                mi->get_CommandId(&cmdId);
                                mi->get_IsEnabled(&enabled);

                                if (enabled && cmdId >= 0 && isAddOrIgnore(nLow, lLow)) {
                                    bool isIgnore = (nLow.find(L"ignore") != std::wstring::npos || lLow.find(L"ignore") != std::wstring::npos);
                                    if ((isIgnore && !addedIgnore) || (!isIgnore && !addedDict)) {
                                        if (isIgnore) addedIgnore = true;
                                        else addedDict = true;
                                        int id = nextWvId++;
                                        wvCmdMap[id] = cmdId;
                                        items.push_back({ id, isIgnore ? L"Ignore word" : L"Add to dictionary", true, false, false, false });
                                    }
                                } else if (enabled && cmdId >= 0 && !seenStandardEdit && sugCount < 6 &&
                                           !isBlockedProofItem(nLow, lLow) &&
                                           (insideSpellMenu || nLow.find(L"spell") != std::wstring::npos || nLow.find(L"suggestion") != std::wstring::npos)) {
                                    int id = nextWvId++;
                                    wvCmdMap[id] = cmdId;
                                    items.push_back({ id, label, true, false, true, true });
                                    ++sugCount;
                                }
                            }
                            mi->Release();
                        }
                    };

                    ICoreWebView2ContextMenuItemCollection* menuItems = nullptr;
                    if (SUCCEEDED(args->get_MenuItems(&menuItems)) && menuItems) {
                        collectFromCollection(menuItems, false, collectFromCollection);
                        menuItems->Release();
                    }

                    // Fallback to native Windows ISpellChecker when WebView2 didn't attach suggestions
                    if (items.empty() && hasSel && NativeSpellChecker::IsSingleSpellableWord(selText)) {
                        if (m_spellChecker.GetSuggestionsIfMisspelled(selText, winSuggestions, 5)) {
                            for (size_t i = 0; i < winSuggestions.size(); ++i) {
                                items.push_back({ 2000 + static_cast<int>(i), winSuggestions[i], true, false, true, true });
                            }
                            items.push_back({ 2100, L"Add to dictionary", true, false, false, false });
                            items.push_back({ 2101, L"Ignore word", true, false, false, false });
                        }
                    }

                    if (!items.empty()) {
                        items.back().separatorAfter = true;
                    }
                }

                if (isEdit) {
                    items.push_back({ 1, L"Cut", hasSel, false });
                }
                items.push_back({ 2, L"Copy", hasSel, false });
                if (isEdit) {
                    items.push_back({ 3, L"Paste", true, false });
                    items.push_back({ 4, L"Paste as plain text", true, true });
                } else {
                    items.back().separatorAfter = true;
                }

                if (isVideo) {
                    items.push_back({ 9, L"Picture in Picture", true, true });
                }

                if (isImage && !srcUri.empty()) {
                    items.push_back({ 11, L"Open image in new window", true, false });
                    items.push_back({ 12, L"Copy image link", true, true });
                }

                if (hasLink && !linkUri.empty()) {
                    items.push_back({ 5, L"Open link in new window", true, false });
                    items.push_back({ 6, L"Copy link URL", true, true });
                } else {
                    items.push_back({ 6, L"Copy URL", !m_isStartPage && !m_currentUrl.empty(), true });
                }

                bool canModify = !m_isStartPage && !m_isShowingErrorPage;
                int modCount = CountElementModsForCurrentPage();
                std::wstring modifyLabel = modCount > 0
                    ? (L"Modify elements (" + std::to_wstring(modCount) + L")")
                    : L"Modify elements";
                items.push_back({ 7, modifyLabel, canModify, modCount == 0 });
                if (modCount > 0) {
                    items.push_back({ 10, L"Restore modified elements", canModify, true });
                }
                items.push_back({ 8, L"Open DevTools", true, false });

                if (m_contextMenu) {
                    m_contextMenu->Show(
                        screenPt,
                        items,
                        [this, loc, hasLink, linkUri, srcUri, selText, guard, wvCmdMap = std::move(wvCmdMap), winSuggestions = std::move(winSuggestions)](int id) mutable {
                            if (id >= 1000 && id < 2000) {
                                auto it = wvCmdMap.find(id);
                                if (it != wvCmdMap.end()) {
                                    guard->SelectAndComplete(it->second);
                                }
                                guard.reset();
                                FocusWebView();
                                return;
                            }
                            guard.reset();
                            if (id == -1 || !m_webview) return;

                            if (id >= 2000 && id < 2100) {
                                size_t idx = static_cast<size_t>(id - 2000);
                                if (idx < winSuggestions.size()) {
                                    std::wstring js = L"document.execCommand('insertText', false, '" + EscapeJsString(winSuggestions[idx]) + L"');";
                                    m_webview->ExecuteScript(js.c_str(), nullptr);
                                }
                                FocusWebView();
                                return;
                            }
                            if (id == 2100) {
                                m_spellChecker.AddToDictionary(selText);
                                FocusWebView();
                                return;
                            }
                            if (id == 2101) {
                                m_spellChecker.IgnoreWord(selText);
                                FocusWebView();
                                return;
                            }

                            switch (id) {
                                case 1: // Cut
                                    if (!selText.empty()) CopyTextToClipboard(selText);
                                    m_webview->ExecuteScript(L"document.execCommand('cut');", nullptr);
                                    break;
                                case 2: // Copy
                                    if (!selText.empty()) CopyTextToClipboard(selText);
                                    break;
                                case 3: // Paste
                                case 4: { // Paste as plain text
                                    std::wstring clip = ReadClipboardText();
                                    if (!clip.empty()) {
                                        std::wstring js = L"document.execCommand('insertText', false, '" + EscapeJsString(clip) + L"');";
                                        m_webview->ExecuteScript(js.c_str(), nullptr);
                                    }
                                    break;
                                }
                                case 5: // Open link in new window
                                    if (!linkUri.empty()) SpawnNewBrowserWindow(linkUri);
                                    break;
                                case 11: // Open image in new window
                                    if (!srcUri.empty()) SpawnNewBrowserWindow(srcUri);
                                    break;
                                case 12: // Copy image link
                                    if (!srcUri.empty()) CopyTextToClipboard(srcUri);
                                    break;
                                case 6: // Copy URL
                                    CopyTextToClipboard((hasLink && !linkUri.empty()) ? linkUri : m_currentUrl);
                                    break;
                                case 7: // Modify elements (persistent per-site editor & deleter)
                                    OpenElementModifierAt(loc);
                                    break;
                                case 10: // Restore modified elements
                                    OpenElementModifierRestoreList();
                                    break;
                                case 8: // Open DevTools
                                    m_webview->OpenDevToolsWindow();
                                    break;
                                case 9: { // Picture in Picture
                                    std::wstring js = L"(() => {"
                                        L"const dpr = window.devicePixelRatio || 1;"
                                        L"const hit = document.elementFromPoint(" + std::to_wstring(loc.x) + L" / dpr, " + std::to_wstring(loc.y) + L" / dpr);"
                                        L"const vid = (hit && hit.tagName === 'VIDEO') ? hit : (hit && hit.closest ? (hit.closest('#movie_player, .html5-video-player, ytd-player')?.querySelector('video') || document.querySelector('video')) : document.querySelector('video'));"
                                        L"if (!vid) return;"
                                        L"if (document.pictureInPictureElement === vid) document.exitPictureInPicture().catch(() => {});"
                                        L"else { vid.disablePictureInPicture = false; vid.requestPictureInPicture().catch(() => {}); }"
                                        L"})();";
                                    m_webview->ExecuteScript(js.c_str(), nullptr);
                                    break;
                                }
                                default:
                                    break;
                            }
                            FocusWebView();
                        }
                    );
                } else {
                    guard.reset();
                }
                return S_OK;
            });
            m_webview11->add_ContextMenuRequested(ctxMenu, &token);
            ctxMenu->Release();
        }

        // 2c. Intercept downloads: preserve 1-shot / rotating token links on WebView2's live stream,
        // and route standard HTTP/HTTPS files to our 8-segment IDM-style Split Download Manager (with auto single-stream fallback)
        if (SUCCEEDED(m_webview->QueryInterface(IID_PPV_ARGS(&m_webview4))) && m_webview4) {
            auto* dlStarting = MakeCallback<
                ICoreWebView2DownloadStartingEventHandler,
                ICoreWebView2*,
                ICoreWebView2DownloadStartingEventArgs*
            >([this](ICoreWebView2*, ICoreWebView2DownloadStartingEventArgs* args) -> HRESULT {
                if (!args) return S_OK;
                ICoreWebView2DownloadOperation* op = nullptr;
                std::wstring uri;
                std::wstring suggestedName;
                INT64 totalBytes = 0;
                if (SUCCEEDED(args->get_DownloadOperation(&op)) && op) {
                    LPWSTR uPtr = nullptr;
                    if (SUCCEEDED(op->get_Uri(&uPtr)) && uPtr) {
                        uri = uPtr;
                        CoTaskMemFree(uPtr);
                    }
                    op->get_TotalBytesToReceive(&totalBytes);
                }
                LPWSTR pPtr = nullptr;
                if (SUCCEEDED(args->get_ResultFilePath(&pPtr)) && pPtr) {
                    std::wstring full(pPtr);
                    CoTaskMemFree(pPtr);
                    size_t sl = full.find_last_of(L"\\/");
                    suggestedName = (sl == std::wstring::npos) ? full : full.substr(sl + 1);
                }

                auto isLikelySingleUseLink = [](const std::wstring& u) {
                    std::wstring low = u;
                    for (auto& ch : low) ch = static_cast<wchar_t>(towlower(ch));
                    static const wchar_t* kOneShotTokens[] = {
                        L"one_time", L"onetime", L"nonce=", L"ticket=", L"dl_token=", L"download_token=",
                        L"download_key=", L"&ot=", L"?ot=",
                        L"buzzheavier.", L"gofile.io", L"1fichier.", L"rapidgator.", L"katfile.",
                        L"uploadhaven.", L"vikingfile.", L"datanodes.", L"qiwi.gg", L"mediafire.com/file",
                        L"drive.usercontent.google.com", L"pixeldrain.com/api/file/"
                    };
                    for (const wchar_t* tok : kOneShotTokens) {
                        if (low.find(tok) != std::wstring::npos) return true;
                    }
                    return false;
                };

                auto endsWithTorrent = [](const std::wstring& text) {
                    if (text.size() < 8) return false;
                    std::wstring tail = text.substr(text.size() - 8);
                    for (auto& ch : tail) ch = static_cast<wchar_t>(towlower(ch));
                    return tail == L".torrent";
                };
                std::wstring uriPath = uri.substr(0, uri.find_first_of(L"?#"));
                bool isTorrentFile = endsWithTorrent(suggestedName) || endsWithTorrent(uriPath);
                if (isTorrentFile && op && m_downloadManager) {
                    std::wstring cacheDir = GetAppDataRoot() + L"\\torrents";
                    CreateDirectoryW(GetAppDataRoot().c_str(), nullptr);
                    CreateDirectoryW(cacheDir.c_str(), nullptr);
                    std::wstring tmpPath = cacheDir + L"\\dl_" + std::to_wstring(GetTickCount64()) + L".torrent";
                    args->put_Handled(TRUE);
                    args->put_ResultFilePath(tmpPath.c_str());
                    op->AddRef();
                    struct TorrentDlState {
                        ICoreWebView2DownloadOperation* op = nullptr;
                        EventRegistrationToken tok{};
                        ~TorrentDlState() {
                            if (op) { op->Release(); op = nullptr; }
                        }
                    };
                    auto tState = std::make_shared<TorrentDlState>();
                    tState->op = op;
                    auto* stCb = MakeCallback<
                        ICoreWebView2StateChangedEventHandler,
                        ICoreWebView2DownloadOperation*,
                        IUnknown*
                    >([this, tState, tmpPath](ICoreWebView2DownloadOperation* sender, IUnknown*) -> HRESULT {
                        if (!sender) return S_OK;
                        COREWEBVIEW2_DOWNLOAD_STATE st{};
                        sender->get_State(&st);
                        if (st == COREWEBVIEW2_DOWNLOAD_STATE_COMPLETED || st == COREWEBVIEW2_DOWNLOAD_STATE_INTERRUPTED) {
                            sender->remove_StateChanged(tState->tok);
                            if (tState->op) { tState->op->Release(); tState->op = nullptr; }
                            if (st == COREWEBVIEW2_DOWNLOAD_STATE_COMPLETED && IsWindow(m_hwnd)) {
                                StartTorrentFromSource(tmpPath);
                            }
                        }
                        return S_OK;
                    });
                    op->add_StateChanged(stCb, &tState->tok);
                    stCb->Release();
                    op->Release();
                    return S_OK;
                }

                bool isHttp = (uri.rfind(L"http://", 0) == 0 || uri.rfind(L"https://", 0) == 0);
                int activeRecaptureId = 0;
                bool recaptureHasPartial = false;
                if (m_recaptureDownloadId > 0 && isHttp && m_downloadManager) {
                    activeRecaptureId = m_recaptureDownloadId;
                    for (const auto& s : m_downloadManager->GetSnapshots()) {
                        if (s.id == activeRecaptureId && s.downloadedBytes > 0 && !s.savePath.empty()) {
                            std::wstring partFile = s.savePath + L".part";
                            std::wstring stateFile = partFile + L".nstate";
                            if (GetFileAttributesW(partFile.c_str()) != INVALID_FILE_ATTRIBUTES &&
                                GetFileAttributesW(stateFile.c_str()) != INVALID_FILE_ATTRIBUTES) {
                                recaptureHasPartial = true;
                            }
                            break;
                        }
                    }
                    CancelRecaptureMode();
                }

                bool singleUse = isLikelySingleUseLink(uri);
                if (isHttp && (!singleUse || recaptureHasPartial)) {
                    m_lastDownloadCancelTick = GetTickCount64();
                    args->put_Handled(TRUE);
                    args->put_Cancel(TRUE);
                    if (op) op->Release();
                    StartSplitDownloadWithCookies(uri, suggestedName, activeRecaptureId);
                    return S_OK;
                }

                // Preserve WebView2's already-open single stream for 1-shot/rotating links (and blob:/data:),
                // hiding Edge's native bar and tracking progress in Nanami's Downloads panel!
                if (op && m_downloadManager) {
                    args->put_Handled(TRUE);
                    std::wstring sourcePage = m_isStartPage ? L"" : m_currentUrl;

                    if (activeRecaptureId == 0 && LoadAskDownloadLocation()) {
                        ICoreWebView2Deferral* deferral = nullptr;
                        if (SUCCEEDED(args->GetDeferral(&deferral)) && deferral) {
                            auto* req = new PendingSaveAsDownload();
                            req->isExternalWebView = true;
                            req->url = uri;
                            req->suggestedName = suggestedName;
                            req->sourcePage = sourcePage;
                            req->totalBytes = totalBytes;
                            args->AddRef();
                            req->args = args;
                            op->AddRef();
                            req->op = op;
                            req->deferral = deferral;
                            if (!PostMessageW(m_hwnd, WM_APP_ASK_DOWNLOAD_SAVE, 0, reinterpret_cast<LPARAM>(req))) {
                                delete req;
                            }
                            op->Release();
                            return S_OK;
                        }
                    }

                    AttachExternalWebViewDownload(args, op, uri, suggestedName, totalBytes, sourcePage, activeRecaptureId, L"");
                    op->Release();
                } else if (op) {
                    op->Release();
                }
                return S_OK;
            });
            m_webview4->add_DownloadStarting(dlStarting, &token);
            dlStarting->Release();
        }

        // 3. Direct External App URI launches (antigravity://, discord://, steam://, mailto:, etc.) without blocking prompt
        if (SUCCEEDED(m_webview->QueryInterface(IID_PPV_ARGS(&m_webview18))) && m_webview18) {
            auto* extUri = MakeCallback<
                ICoreWebView2LaunchingExternalUriSchemeEventHandler,
                ICoreWebView2*,
                ICoreWebView2LaunchingExternalUriSchemeEventArgs*
            >([this](ICoreWebView2*, ICoreWebView2LaunchingExternalUriSchemeEventArgs* args) -> HRESULT {
                BOOL isUserInitiated = TRUE;
                args->get_IsUserInitiated(&isUserInitiated);
                LPWSTR uriPtr = nullptr;
                if (SUCCEEDED(args->get_Uri(&uriPtr)) && uriPtr) {
                    std::wstring extTarget(uriPtr);
                    CoTaskMemFree(uriPtr);
                    if (!extTarget.empty()) {
                        m_lastExternalUriTick = GetTickCount64();
                        args->put_Cancel(TRUE);
                        std::wstring scheme = extTarget.substr(0, extTarget.find(L':'));
                        for (auto& ch : scheme) ch = static_cast<wchar_t>(towlower(ch));
                        bool isExtScheme = (scheme == L"chrome-extension" || scheme == L"extension");
                        if (isExtScheme) {
                            NavigateTo(extTarget);
                            return S_OK;
                        }
                        if (scheme == L"magnet") {
                            StartTorrentFromSource(extTarget);
                            return S_OK;
                        }
                        if (!isUserInitiated || IsUnsafeExternalScheme(scheme)) {
                            return S_OK;
                        }
                        ShellExecuteW(m_hwnd, L"open", extTarget.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                    }
                }
                return S_OK;
            });
            m_webview18->add_LaunchingExternalUriScheme(extUri, &token);
            extUri->Release();
        }

        // 4. Lower-Left Prompt Card for Leave Site (unfinished upload / beforeunload), Confirm, Alert
        auto* scriptDlg = MakeCallback<
            ICoreWebView2ScriptDialogOpeningEventHandler,
            ICoreWebView2*,
            ICoreWebView2ScriptDialogOpeningEventArgs*
        >([this](ICoreWebView2*, ICoreWebView2ScriptDialogOpeningEventArgs* args) -> HRESULT {
            COREWEBVIEW2_SCRIPT_DIALOG_KIND kind{};
            args->get_Kind(&kind);
            LPWSTR msgPtr = nullptr;
            std::wstring msg;
            if (SUCCEEDED(args->get_Message(&msgPtr)) && msgPtr) {
                msg = msgPtr;
                CoTaskMemFree(msgPtr);
            }

            ICoreWebView2Deferral* deferral = nullptr;
            if (FAILED(args->GetDeferral(&deferral)) || !deferral) {
                return S_OK;
            }
            args->AddRef();

            std::wstring title = L"Page prompt";
            std::wstring body = msg;
            std::wstring pri = L"OK";
            std::wstring sec = L"Cancel";

            if (kind == COREWEBVIEW2_SCRIPT_DIALOG_KIND_BEFOREUNLOAD) {
                title = L"Leave this page?";
                body = msg.empty() ? L"Changes or uploads you made may not be saved." : msg;
                pri = L"Leave";
                sec = L"Stay";
            } else if (kind == COREWEBVIEW2_SCRIPT_DIALOG_KIND_ALERT) {
                title = L"Site message";
                pri = L"OK";
                sec = L"";
            } else if (kind == COREWEBVIEW2_SCRIPT_DIALOG_KIND_CONFIRM) {
                title = L"Confirm action";
                pri = L"OK";
                sec = L"Cancel";
            }

            if (m_prompt) {
                m_prompt->Show(
                    RailWidth(),
                    title,
                    body,
                    pri,
                    sec,
                    [this, args, deferral](bool accepted) {
                        if (accepted) args->Accept();
                        deferral->Complete();
                        deferral->Release();
                        args->Release();
                        FocusWebView();
                    }
                );
            } else {
                deferral->Complete();
                deferral->Release();
                args->Release();
            }
            return S_OK;
        });
        m_webview->add_ScriptDialogOpening(scriptDlg, &token);
        scriptDlg->Release();

        // 5. Lower-Left Prompt Card for Site Permissions (Camera, Mic, Notifications, Location, Clipboard)
        auto* permReq = MakeCallback<
            ICoreWebView2PermissionRequestedEventHandler,
            ICoreWebView2*,
            ICoreWebView2PermissionRequestedEventArgs*
        >([this](ICoreWebView2*, ICoreWebView2PermissionRequestedEventArgs* args) -> HRESULT {
            COREWEBVIEW2_PERMISSION_KIND kind{};
            args->get_PermissionKind(&kind);
            LPWSTR uriPtr = nullptr;
            std::wstring host = L"This site";
            if (SUCCEEDED(args->get_Uri(&uriPtr)) && uriPtr) {
                host = m_core.FormatHost(uriPtr);
                CoTaskMemFree(uriPtr);
            }

            ICoreWebView2PermissionRequestedEventArgs2* args2 = nullptr;
            if (SUCCEEDED(args->QueryInterface(IID_PPV_ARGS(&args2))) && args2) {
                args2->put_Handled(TRUE);
                args2->Release();
            }
            ICoreWebView2PermissionRequestedEventArgs3* args3 = nullptr;
            if (SUCCEEDED(args->QueryInterface(IID_PPV_ARGS(&args3))) && args3) {
                args3->put_SavesInProfile(TRUE);
                args3->Release();
            }

            ICoreWebView2Deferral* deferral = nullptr;
            if (FAILED(args->GetDeferral(&deferral)) || !deferral) {
                return S_OK;
            }
            args->AddRef();

            if (m_prompt) {
                m_prompt->Show(
                    RailWidth(),
                    L"Site permission",
                    host + L" wants to " + PermissionKindLabel(kind) + L".",
                    L"Allow",
                    L"Block",
                    [this, args, deferral](bool accepted) {
                        bool dismissed = (!accepted && m_prompt && m_prompt->WasDismissed());
                        if (dismissed) {
                            ICoreWebView2PermissionRequestedEventArgs3* args3 = nullptr;
                            if (SUCCEEDED(args->QueryInterface(IID_PPV_ARGS(&args3))) && args3) {
                                args3->put_SavesInProfile(FALSE);
                                args3->Release();
                            }
                            args->put_State(COREWEBVIEW2_PERMISSION_STATE_DEFAULT);
                        } else {
                            args->put_State(accepted ? COREWEBVIEW2_PERMISSION_STATE_ALLOW : COREWEBVIEW2_PERMISSION_STATE_DENY);
                        }
                        deferral->Complete();
                        deferral->Release();
                        args->Release();
                        FocusWebView();
                    }
                );
            } else {
                deferral->Complete();
                deferral->Release();
                args->Release();
            }
            return S_OK;
        });
        m_webview->add_PermissionRequested(permReq, &token);
        permReq->Release();

        // Route website notifications (Notification API) to native Windows Action Center notifications.
        ICoreWebView2_24* webview24 = nullptr;
        if (SUCCEEDED(m_webview->QueryInterface(IID_PPV_ARGS(&webview24))) && webview24) {
            auto* notifHandler = MakeCallback<
                ICoreWebView2NotificationReceivedEventHandler,
                ICoreWebView2*,
                ICoreWebView2NotificationReceivedEventArgs*
            >([this](ICoreWebView2*, ICoreWebView2NotificationReceivedEventArgs* args) -> HRESULT {
                if (!args) return S_OK;
                ICoreWebView2Notification* notif = nullptr;
                if (SUCCEEDED(args->get_Notification(&notif)) && notif) {
                    std::wstring title = L"Nanami Browser";
                    std::wstring body;
                    LPWSTR rawTitle = nullptr;
                    if (SUCCEEDED(notif->get_Title(&rawTitle)) && rawTitle) {
                        if (rawTitle[0] != L'\0') title = rawTitle;
                        CoTaskMemFree(rawTitle);
                    }
                    LPWSTR rawBody = nullptr;
                    if (SUCCEEDED(notif->get_Body(&rawBody)) && rawBody) {
                        body = rawBody;
                        CoTaskMemFree(rawBody);
                    }
                    LPWSTR rawOrigin = nullptr;
                    if (SUCCEEDED(args->get_SenderOrigin(&rawOrigin)) && rawOrigin) {
                        std::wstring host = m_core.FormatHost(rawOrigin);
                        CoTaskMemFree(rawOrigin);
                        if (!host.empty()) {
                            if (body.empty()) body = host;
                            else title += L" (" + host + L")";
                        }
                    }
                    args->put_Handled(TRUE);
                    ShowWindowsNotification(title, body.empty() ? L"New notification" : body);
                    notif->ReportShown();
                    notif->Release();
                }
                return S_OK;
            });
            webview24->add_NotificationReceived(notifHandler, &token);
            notifHandler->Release();
            webview24->Release();
        }

        auto* navStart = MakeCallback<
            ICoreWebView2NavigationStartingEventHandler,
            ICoreWebView2*,
            ICoreWebView2NavigationStartingEventArgs*
        >([this](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args) -> HRESULT {
            std::wstring u;
            std::wstring uLow;
            LPWSTR uri = nullptr;
            if (args && SUCCEEDED(args->get_Uri(&uri)) && uri) {
                u = uri;
                CoTaskMemFree(uri);
                uLow = u;
                for (auto& ch : uLow) ch = static_cast<wchar_t>(towlower(ch));
                if (uLow.rfind(L"edge://", 0) == 0 || uLow.rfind(L"chrome://", 0) == 0) {
                    args->put_Cancel(TRUE);
                    return S_OK;
                }
                if (uLow.rfind(L"magnet:", 0) == 0) {
                    args->put_Cancel(TRUE);
                    StartTorrentFromSource(u);
                    return S_OK;
                }
            }
            m_isLoading = true;
            m_loadingPhase = 0.0f;
            SetTimer(m_hwnd, kLoadingAnimTimerId, 30, nullptr);
            m_blockedOnPage = 0;
            m_isTranslated = false;
            ++m_translateGen;
            if (m_findBar && m_findBar->IsVisible()) {
                m_findBar->Hide();
            }
            UINT64 navId = 0;
            if (args && SUCCEEDED(args->get_NavigationId(&navId)) && navId != 0) {
                m_activeNavId = navId;
            }
            if (!u.empty() && (u.rfind(L"http://", 0) == 0 || u.rfind(L"https://", 0) == 0 || uLow.rfind(L"file://", 0) == 0 || uLow.rfind(L"chrome-extension://", 0) == 0)) {
                m_currentUrl = u;
                m_isStartPage = false;
                m_isShowingErrorPage = false;
                UpdateWebViewDefaultBackground(false);
            }
            InvalidateRailOnly();
            return S_OK;
        });
        m_webview->add_NavigationStarting(navStart, &token);
        navStart->Release();

        auto* navDone = MakeCallback<
            ICoreWebView2NavigationCompletedEventHandler,
            ICoreWebView2*,
            ICoreWebView2NavigationCompletedEventArgs*
        >([this](ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs* args) -> HRESULT {
            UINT64 navId = 0;
            if (args && SUCCEEDED(args->get_NavigationId(&navId)) && m_activeNavId != 0 && navId != 0 && navId != m_activeNavId) {
                return S_OK;
            }
            m_isLoading = false;
            KillTimer(m_hwnd, kLoadingAnimTimerId);
            BOOL isSuccess = TRUE;
            COREWEBVIEW2_WEB_ERROR_STATUS errStatus = COREWEBVIEW2_WEB_ERROR_STATUS_UNKNOWN;
            int httpStatus = 0;
            if (args) {
                args->get_IsSuccess(&isSuccess);
                args->get_WebErrorStatus(&errStatus);
                ICoreWebView2NavigationCompletedEventArgs2* args2 = nullptr;
                if (SUCCEEDED(args->QueryInterface(IID_PPV_ARGS(&args2))) && args2) {
                    args2->get_HttpStatusCode(&httpStatus);
                    args2->Release();
                }
            }

            std::wstring rawSource;
            LPWSTR rawUri = nullptr;
            if (m_webview && SUCCEEDED(m_webview->get_Source(&rawUri)) && rawUri) {
                rawSource = rawUri;
                CoTaskMemFree(rawUri);
            }

            if (!isSuccess && !m_isStartPage && !m_isShowingErrorPage &&
                httpStatus < 200 &&
                errStatus != COREWEBVIEW2_WEB_ERROR_STATUS_OPERATION_CANCELED &&
                errStatus != COREWEBVIEW2_WEB_ERROR_STATUS_VALID_AUTHENTICATION_CREDENTIALS_REQUIRED &&
                errStatus != COREWEBVIEW2_WEB_ERROR_STATUS_VALID_PROXY_AUTHENTICATION_REQUIRED) {
                ULONGLONG now = GetTickCount64();
                bool recentDl = (m_lastDownloadCancelTick != 0) && (now - m_lastDownloadCancelTick < 4000);
                bool recentExt = (m_lastExternalUriTick != 0) && (now - m_lastExternalUriTick < 4000);
                bool liveSource = !rawSource.empty() &&
                                  rawSource.rfind(L"chrome-error://", 0) != 0 &&
                                  (rawSource.rfind(L"http://", 0) == 0 || rawSource.rfind(L"https://", 0) == 0 || rawSource.rfind(L"file://", 0) == 0);
                bool suppressErrorPage = recentDl || recentExt ||
                    (liveSource && (errStatus == COREWEBVIEW2_WEB_ERROR_STATUS_UNKNOWN ||
                                    errStatus == COREWEBVIEW2_WEB_ERROR_STATUS_CONNECTION_ABORTED));
                if (!suppressErrorPage) {
                    ShowCustomErrorPage(errStatus);
                    InvalidateRailOnly();
                    return S_OK;
                }
            }

            SyncNavigationState();
            if (isSuccess && (rawSource.rfind(L"http://", 0) == 0 || rawSource.rfind(L"https://", 0) == 0 || rawSource.rfind(L"file://", 0) == 0)) {
                m_isShowingErrorPage = false;
            }
            RefreshWindowFavicon();
            SyncPopunderShieldFlagToPage();
            SyncStealthAndFocusFlagsToPage();
            SyncYouTubeAdblockFlagToPage();
            InjectCosmeticCss();
            InjectUserScripts(true);
            PushAutofillAccountsForCurrentPage();
            PushElementModsForCurrentPage();
            SyncRecaptureBannerToPage();
            if (!m_isStartPage && !m_isShowingErrorPage && !m_currentUrl.empty()) {
                RecordHistoryVisit(m_currentTitle, m_currentUrl);
                m_core.SyncAnnounce(m_currentUrl, m_currentTitle);
                std::wstring host = m_core.FormatHost(m_currentUrl);
                if (!host.empty() && IsAutoTranslateSite(host) && !m_isTranslated) {
                    SetPageTranslateEnabled(true);
                }
                ProbeSiteSearchOnPage();
            }
            InvalidateRailOnly();
            return S_OK;
        });
        m_webview->add_NavigationCompleted(navDone, &token);
        navDone->Release();

        auto* srcChanged = MakeCallback<
            ICoreWebView2SourceChangedEventHandler,
            ICoreWebView2*,
            ICoreWebView2SourceChangedEventArgs*
        >([this](ICoreWebView2*, ICoreWebView2SourceChangedEventArgs*) -> HRESULT {
            SyncNavigationState();
            UpdateWindowTitle();
            if (m_downloads && m_downloads->IsVisible()) {
                m_downloads->SetPageContext(m_isStartPage ? L"" : m_currentUrl, m_currentTitle);
            }
            PushAutofillAccountsForCurrentPage();
            PushElementModsForCurrentPage();
            SyncRecaptureBannerToPage();
            ProbeSiteSearchOnPage();
            InvalidateRailOnly();
            return S_OK;
        });
        m_webview->add_SourceChanged(srcChanged, &token);
        srcChanged->Release();

        auto* histChanged = MakeCallback<
            ICoreWebView2HistoryChangedEventHandler,
            ICoreWebView2*,
            IUnknown*
        >([this](ICoreWebView2*, IUnknown*) -> HRESULT {
            SyncNavigationState();
            InvalidateRailOnly();
            return S_OK;
        });
        m_webview->add_HistoryChanged(histChanged, &token);
        histChanged->Release();

        auto* titleChanged = MakeCallback<
            ICoreWebView2DocumentTitleChangedEventHandler,
            ICoreWebView2*,
            IUnknown*
        >([this](ICoreWebView2*, IUnknown*) -> HRESULT {
            UpdateWindowTitle();
            if (!m_isStartPage && !m_currentUrl.empty()) {
                RecordHistoryVisit(m_currentTitle, m_currentUrl);
                m_core.SyncAnnounce(m_currentUrl, m_currentTitle);
            }
            return S_OK;
        });
        m_webview->add_DocumentTitleChanged(titleChanged, &token);
        titleChanged->Release();

        auto* fsChanged = MakeCallback<
            ICoreWebView2ContainsFullScreenElementChangedEventHandler,
            ICoreWebView2*,
            IUnknown*
        >([this](ICoreWebView2* sender, IUnknown*) -> HRESULT {
            BOOL containsFs = FALSE;
            if (sender && SUCCEEDED(sender->get_ContainsFullScreenElement(&containsFs))) {
                SetWindowFullscreen(containsFs == TRUE);
            }
            return S_OK;
        });
        m_webview->add_ContainsFullScreenElementChanged(fsChanged, &token);
        fsChanged->Release();

        if (SUCCEEDED(m_webview->QueryInterface(IID_PPV_ARGS(&m_webview15))) && m_webview15) {
            auto* favChanged = MakeCallback<
                ICoreWebView2FaviconChangedEventHandler,
                ICoreWebView2*,
                IUnknown*
            >([this](ICoreWebView2*, IUnknown*) -> HRESULT {
                RefreshWindowFavicon();
                return S_OK;
            });
            m_webview15->add_FaviconChanged(favChanged, &token);
            favChanged->Release();
        }

        auto* newWin = MakeCallback<
            ICoreWebView2NewWindowRequestedEventHandler,
            ICoreWebView2*,
            ICoreWebView2NewWindowRequestedEventArgs*
        >([this](ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* args) -> HRESULT {
            LPWSTR uri = nullptr;
            if (SUCCEEDED(args->get_Uri(&uri)) && uri) {
                std::wstring target(uri);
                CoTaskMemFree(uri);
                if (!target.empty()) {
                    args->put_Handled(TRUE);
                    BOOL isUserInitiated = TRUE;
                    args->get_IsUserInitiated(&isUserInitiated);
                    bool authPopup = IsAuthBypassUrl(target) || IsAuthBypassUrl(m_currentUrl);
                    if ((!isUserInitiated && !authPopup) || IsPopupAdBlocked(target, m_currentUrl)) {
                        ++m_blockedOnPage;
                        if (m_shield && m_shield->IsVisible()) {
                            std::wstring host = m_core.FormatHost(m_currentUrl);
                            m_shield->UpdateState(host, !host.empty() && m_core.AdblockIsSitePaused(host), m_youtubeAdblockEnabled, m_antiAdblockStealthEnabled, m_skipTimersEnabled, m_blockedOnPage, m_core.AdblockRuleCount(), m_updatingFilters);
                        }
                        return S_OK;
                    }
                    bool isHttp = (target.rfind(L"http://", 0) == 0 || target.rfind(L"https://", 0) == 0);
                    if (!isHttp) {
                        std::wstring scheme = target.substr(0, target.find(L':'));
                        for (auto& ch : scheme) ch = static_cast<wchar_t>(towlower(ch));
                        std::wstring curLow = m_currentUrl;
                        for (auto& ch : curLow) ch = static_cast<wchar_t>(towlower(ch));
                        if (scheme == L"file") {
                            if (curLow.rfind(L"file://", 0) == 0) {
                                SpawnNewBrowserWindow(target);
                            }
                            return S_OK;
                        }
                        if (scheme == L"chrome-extension" || scheme == L"extension") {
                            if (curLow.rfind(L"chrome-extension://", 0) == 0 ||
                                curLow.find(L"chromewebstore.google.com") != std::wstring::npos) {
                                SpawnNewBrowserWindow(target);
                            }
                            return S_OK;
                        }
                        if (scheme == L"magnet") {
                            StartTorrentFromSource(target);
                            return S_OK;
                        }
                        if (!IsUnsafeExternalScheme(scheme)) {
                            m_lastExternalUriTick = GetTickCount64();
                            ShellExecuteW(m_hwnd, L"open", target.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                        }
                        return S_OK;
                    }
                    if (m_prompt) {
                        std::wstring siteDomain = ExtractRegistrableDomain(target);
                        if (siteDomain.empty()) siteDomain = m_core.FormatHost(target);
                        std::wstring openLabel = siteDomain.empty() ? L"Open window" : (L"Open " + siteDomain);
                        m_prompt->Show(
                            RailWidth(),
                            L"Open another window?",
                            L"This site wants to open another window.",
                            openLabel,
                            L"Cancel",
                            [this, target](bool accepted) {
                                if (accepted) {
                                    SpawnNewBrowserWindow(target);
                                }
                                FocusWebView();
                            }
                        );
                    } else {
                        SpawnNewBrowserWindow(target);
                    }
                }
            }
            return S_OK;
        });
        m_webview->add_NewWindowRequested(newWin, &token);
        newWin->Release();

        // Native CSP-proof sitewide translation bridge
        auto* webMsg = MakeCallback<
            ICoreWebView2WebMessageReceivedEventHandler,
            ICoreWebView2*,
            ICoreWebView2WebMessageReceivedEventArgs*
        >([this](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
            LPWSTR msgPtr = nullptr;
            if (SUCCEEDED(args->TryGetWebMessageAsString(&msgPtr)) && msgPtr) {
                std::wstring msg(msgPtr);
                CoTaskMemFree(msgPtr);
                if (msg.rfind(L"RETRY_NAV:", 0) == 0) {
                    if (!m_lastFailedUrl.empty()) {
                        NavigateTo(m_lastFailedUrl);
                    }
                } else if (msg.rfind(L"START_TYPE:", 0) == 0) {
                    if (m_isStartPage) {
                        OpenSpotlightWithTyped(msg.substr(11));
                    }
                } else if (msg == L"OPEN_SPOTLIGHT") {
                    if (!m_isStartPage && ExtractRegistrableDomain(m_currentUrl) == L"bing.com") {
                        OpenSpotlight();
                    }
                } else if (msg.rfind(L"START_PASTE:", 0) == 0) {
                    if (m_isStartPage) {
                        std::wstring clip = ReadClipboardText();
                        OpenSpotlightWithTyped(clip);
                    }
                } else if (msg.rfind(L"AF_FILL:", 0) == 0) {
                    int idx = _wtoi(msg.substr(8).c_str());
                    if (idx >= 0 && static_cast<size_t>(idx) < m_pageAutofillCreds.size()) {
                        const auto& cred = m_pageAutofillCreds[static_cast<size_t>(idx)];
                        if (CredentialMatchesPageUrl(cred, m_currentUrl)) {
                            FillCredentialIntoActivePage(cred);
                        }
                    }
                } else if (msg.rfind(L"AF_SAVE:", 0) == 0) {
                    HandleCapturedLoginPrompt(msg.substr(8));
                } else if (msg.rfind(L"ELMOD_SAVE:", 0) == 0) {
                    HandleElementModSave(msg.substr(11));
                } else if (msg.rfind(L"ELMOD_DELETE:", 0) == 0) {
                    HandleElementModDelete(msg.substr(13));
                } else if (msg.rfind(L"ELMOD_CLEAR:", 0) == 0) {
                    HandleElementModClear(msg.substr(12));
                } else if (msg.rfind(L"EXT_INSTALL:", 0) == 0) {
                    if (IsChromeWebStoreUrl(m_currentUrl)) {
                        StartChromeStoreInstall(msg.substr(12));
                    }
                } else if (msg.rfind(L"EXT_UNINSTALL:", 0) == 0) {
                    if (IsChromeWebStoreUrl(m_currentUrl)) {
                        RemoveBrowserExtension(msg.substr(14));
                    }
                } else if (msg.rfind(L"PROTO_REG:", 0) == 0) {
                    std::wstring rest = msg.substr(10);
                    size_t barPos = rest.find(L'|');
                    std::wstring rawScheme = (barPos != std::wstring::npos) ? rest.substr(0, barPos) : rest;
                    std::wstring scheme;
                    for (wchar_t ch : rawScheme) {
                        wchar_t lo = static_cast<wchar_t>(towlower(ch));
                        if ((lo >= L'a' && lo <= L'z') || (lo >= L'0' && lo <= L'9') || lo == L'+' || lo == L'-' || lo == L'.') {
                            scheme.push_back(lo);
                            if (scheme.size() >= 32) break;
                        }
                    }
                    if (!scheme.empty()) {
                        std::wstring host = m_core.FormatHost(m_currentUrl);
                        if (host.empty()) host = L"This site";
                        std::wstring what = (scheme == L"mailto") ? L"open email links"
                            : ((scheme == L"webcal") ? L"open calendar links" : (L"open " + scheme + L": links"));
                        if (m_prompt) {
                            m_prompt->Show(
                                RailWidth(),
                                L"Site permission",
                                host + L" wants to " + what + L".",
                                L"Allow",
                                L"Block",
                                [this, scheme](bool accepted) {
                                    if (m_webview) {
                                        std::wstring js = L"try{localStorage.setItem('nanami_proto_choice_" + EscapeJsString(scheme) +
                                            L"','" + (accepted ? L"allow" : L"block") + L"');}catch{}";
                                        m_webview->ExecuteScript(js.c_str(), nullptr);
                                    }
                                    FocusWebView();
                                }
                            );
                        }
                    }
                } else if (msg.rfind(L"WHATS_NEW_DISMISS:", 0) == 0) {
                    SaveDismissedWhatsNewBuildCode(GetInstalledBuildCode());
                } else if (msg.rfind(L"RECAPTURE_CANCEL:", 0) == 0) {
                    CancelRecaptureMode();
                } else if (msg.rfind(L"SITE_SEARCH:", 0) == 0) {
                    HandleSiteSearchDetectedMessage(msg.substr(12));
                } else if (msg.rfind(L"FIND_RESULT:", 0) == 0) {
                    size_t sep = msg.find(L':', 12);
                    if (sep != std::wstring::npos && m_findBar) {
                        int cur = _wtoi(msg.substr(12, sep - 12).c_str());
                        int tot = _wtoi(msg.substr(sep + 1).c_str());
                        m_findBar->UpdateMatches(cur, tot);
                    }
                } else if (msg.rfind(L"TR:", 0) == 0) {
                    size_t sep = msg.find(L':', 3);
                    if (sep != std::wstring::npos) {
                        int batchId = _wtoi(msg.substr(3, sep - 3).c_str());
                        std::wstring payload = msg.substr(sep + 1);
                        std::wstring targetLang = m_translateTargetLang;
                        uint64_t trGen = m_translateGen;
                        HWND targetHwnd = m_hwnd;
                        std::thread([targetHwnd, batchId, trGen, payload = std::move(payload), targetLang = std::move(targetLang)]() {
                            std::wstring tr = TranslateTextToLanguage(payload, targetLang);
                            if (IsWindow(targetHwnd)) {
                                auto* res = new TranslateBatchResult{ batchId, trGen, std::move(tr) };
                                PostMessageW(targetHwnd, WM_APP_TRANSLATE_RESULT, 0, reinterpret_cast<LPARAM>(res));
                            }
                        }).detach();
                    }
                }
            }
            return S_OK;
        });
        m_webview->add_WebMessageReceived(webMsg, &token);
        webMsg->Release();

        auto* accel = MakeCallback<
            ICoreWebView2AcceleratorKeyPressedEventHandler,
            ICoreWebView2Controller*,
            ICoreWebView2AcceleratorKeyPressedEventArgs*
        >([this](ICoreWebView2Controller*, ICoreWebView2AcceleratorKeyPressedEventArgs* args) -> HRESULT {
            COREWEBVIEW2_KEY_EVENT_KIND kind{};
            args->get_KeyEventKind(&kind);
            if (kind != COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN &&
                kind != COREWEBVIEW2_KEY_EVENT_KIND_SYSTEM_KEY_DOWN) {
                return S_OK;
            }
            UINT vk = 0;
            args->get_VirtualKey(&vk);
            bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
            bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;

            if (ctrl && !alt && !shift && (vk == 'K' || vk == VK_SPACE)) {
                args->put_Handled(TRUE);
                PostMessageW(m_hwnd, WM_APP_OPEN_SPOTLIGHT, 0, 0);
            } else if (ctrl && !alt && !shift && vk == 'F') {
                args->put_Handled(TRUE);
                PostMessageW(m_hwnd, WM_APP_OPEN_FIND, 0, 0);
            } else if ((vk == VK_F3 || (ctrl && !alt && vk == 'G')) && m_findBar && m_findBar->IsVisible()) {
                args->put_Handled(TRUE);
                StepFindInPage(!shift);
            } else if (ctrl && !alt && !shift && vk == 'N') {
                args->put_Handled(TRUE);
                PostMessageW(m_hwnd, WM_APP_SPAWN_WINDOW, 0, 0);
            } else if (ctrl && !alt && !shift && vk == 'H') {
                args->put_Handled(TRUE);
                TriggerRailAction(RailAction::HistoryDevices);
            } else if (ctrl && !alt && !shift && vk == 'J') {
                args->put_Handled(TRUE);
                TriggerRailAction(RailAction::Downloads);
            } else if (ctrl && !alt && !shift && vk == 'W') {
                args->put_Handled(TRUE);
                PostMessageW(m_hwnd, WM_CLOSE, 0, 0);
            } else if ((ctrl && !alt && !shift && vk == 'R') || vk == VK_F5) {
                args->put_Handled(TRUE);
                ReloadOrStop();
            } else if (alt && !ctrl && !shift && vk == VK_LEFT) {
                args->put_Handled(TRUE);
                GoBack();
            } else if (alt && !ctrl && !shift && vk == VK_RIGHT) {
                args->put_Handled(TRUE);
                GoForward();
            } else if (vk == VK_F11) {
                args->put_Handled(TRUE);
                ToggleHideRail();
            }
            return S_OK;
        });
        m_controller->add_AcceleratorKeyPressed(accel, &token);
        accel->Release();
    }

    void ClearDynamicIcons() {
        if (m_dynamicBigIcon) { DestroyIcon(m_dynamicBigIcon); m_dynamicBigIcon = nullptr; }
        if (m_dynamicSmallIcon) { DestroyIcon(m_dynamicSmallIcon); m_dynamicSmallIcon = nullptr; }
    }

    void RestoreDefaultWindowIcon() {
        if (!m_hwnd) return;
        SendMessageW(m_hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(m_defaultBigIcon));
        SendMessageW(m_hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(m_defaultSmallIcon));
        ClearDynamicIcons();
    }

    void ApplyWicFrameAsWindowIcon(IWICBitmapFrameDecode* frame) {
        if (!m_wicFactory || !frame) return;
        UINT bigSz = static_cast<UINT>((std::max)(48, GetSystemMetricsForDpi(SM_CXICON, m_dpi)));
        if (bigSz < 64) bigSz = 64;
        UINT smallSz = static_cast<UINT>((std::max)(16, GetSystemMetricsForDpi(SM_CXSMICON, m_dpi)));
        HICON newBig = CreateHIconFromWicFrame(m_wicFactory, frame, bigSz);
        HICON newSmall = CreateHIconFromWicFrame(m_wicFactory, frame, smallSz);
        if (newBig && newSmall) {
            SendMessageW(m_hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(newBig));
            SendMessageW(m_hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(newSmall));
            ClearDynamicIcons();
            m_dynamicBigIcon = newBig;
            m_dynamicSmallIcon = newSmall;
        } else {
            if (newBig) DestroyIcon(newBig);
            if (newSmall) DestroyIcon(newSmall);
        }
    }

    void TryUpgradeFaviconFromPage() {
        if (!m_webview || m_isStartPage || m_currentUrl.empty()) return;
        std::wstring pageUrl = m_currentUrl;
        const wchar_t* js = LR"JS((() => {
            const links = Array.from(document.querySelectorAll('link[rel~="icon"], link[rel="apple-touch-icon"], link[rel="apple-touch-icon-precomposed"]'));
            let bestUrl = '';
            let bestScore = 0;
            for (const l of links) {
                const href = l.href || '';
                if (!href || href.startsWith('data:') || href.toLowerCase().includes('.svg')) continue;
                const rel = (l.rel || '').toLowerCase();
                let score = rel.includes('apple-touch-icon') ? 160 : 32;
                const sz = (l.getAttribute('sizes') || '').toLowerCase();
                const m = sz.match(/(\d+)x(\d+)/);
                if (m) score = Math.max(score, parseInt(m[1], 10) || 0);
                if (href.toLowerCase().includes('.png')) score += 10;
                if (score > bestScore) { bestScore = score; bestUrl = href; }
            }
            return bestUrl;
        })();)JS";

        auto* cb = MakeCallback<
            ICoreWebView2ExecuteScriptCompletedHandler,
            HRESULT,
            LPCWSTR
        >([this, pageUrl](HRESULT hr, LPCWSTR resultJson) -> HRESULT {
            if (FAILED(hr) || !resultJson || m_isStartPage || m_currentUrl != pageUrl) return S_OK;
            std::wstring raw(resultJson);
            if (raw.size() < 4 || raw.front() != L'"' || raw.back() != L'"') return S_OK;
            std::wstring iconUrl = raw.substr(1, raw.size() - 2);
            if (iconUrl.rfind(L"http", 0) != 0) return S_OK;

            HWND targetHwnd = m_hwnd;
            std::thread([targetHwnd, pageUrl, iconUrl]() {
                std::string bytes;
                if (DownloadUrlBytes(iconUrl, bytes) && bytes.size() > 64 && IsWindow(targetHwnd)) {
                    auto* payload = new HiResIconPayload{ pageUrl, std::move(bytes) };
                    PostMessageW(targetHwnd, WM_APP_HIRES_ICON, 0, reinterpret_cast<LPARAM>(payload));
                }
            }).detach();
            return S_OK;
        });
        m_webview->ExecuteScript(js, cb);
        cb->Release();
    }

    void RefreshWindowFavicon() {
        if (m_isStartPage || m_isShowingErrorPage) {
            RestoreDefaultWindowIcon();
            return;
        }
        if (!m_webview15 || !m_wicFactory) return;

        auto* handler = MakeCallback<
            ICoreWebView2GetFaviconCompletedHandler,
            HRESULT,
            IStream*
        >([this](HRESULT hr, IStream* stream) -> HRESULT {
            if (m_isStartPage || m_isShowingErrorPage || FAILED(hr) || !stream) {
                RestoreDefaultWindowIcon();
                if (!m_isStartPage && !m_isShowingErrorPage) TryUpgradeFaviconFromPage();
                return S_OK;
            }
            LARGE_INTEGER zero{};
            stream->Seek(zero, STREAM_SEEK_SET, nullptr);

            IWICBitmapDecoder* decoder = nullptr;
            IWICBitmapFrameDecode* frame = nullptr;
            UINT srcW = 0, srcH = 0;
            if (SUCCEEDED(m_wicFactory->CreateDecoderFromStream(
                    stream, nullptr, WICDecodeMetadataCacheOnDemand, &decoder)) &&
                decoder &&
                SUCCEEDED(decoder->GetFrame(0, &frame)) &&
                frame) {
                frame->GetSize(&srcW, &srcH);
                ApplyWicFrameAsWindowIcon(frame);
            } else {
                RestoreDefaultWindowIcon();
            }

            if (frame) frame->Release();
            if (decoder) decoder->Release();

            // If WebView2 only had a tiny 16px/32px favicon, fetch the site's high-res PNG icon
            if (srcW < 48 || srcH < 48) {
                TryUpgradeFaviconFromPage();
            }
            return S_OK;
        });

        m_webview15->GetFavicon(COREWEBVIEW2_FAVICON_IMAGE_FORMAT_PNG, handler);
        handler->Release();
    }

    void ShowCustomErrorPage(COREWEBVIEW2_WEB_ERROR_STATUS status) {
        if (!m_webview) return;
        bool isSignal = false;
        std::wstring title = L"Couldn't load this page";
        std::wstring detail = L"Something went wrong while loading this address.";
        std::wstring code = L"ERR_LOAD_FAILED";

        switch (status) {
            case COREWEBVIEW2_WEB_ERROR_STATUS_DISCONNECTED:
                isSignal = true;
                title = L"No internet connection";
                detail = L"Looks like you are offline. Check your Wi-Fi or network and try again.";
                code = L"ERR_INTERNET_DISCONNECTED";
                break;
            case COREWEBVIEW2_WEB_ERROR_STATUS_HOST_NAME_NOT_RESOLVED:
                isSignal = true;
                title = L"Couldn't find this site";
                detail = L"This web address could not be resolved. Check for typos or your connection.";
                code = L"ERR_NAME_NOT_RESOLVED";
                break;
            case COREWEBVIEW2_WEB_ERROR_STATUS_TIMEOUT:
                isSignal = true;
                title = L"This site took too long to respond";
                detail = L"The connection timed out before the page could finish loading.";
                code = L"ERR_CONNECTION_TIMED_OUT";
                break;
            case COREWEBVIEW2_WEB_ERROR_STATUS_CANNOT_CONNECT:
            case COREWEBVIEW2_WEB_ERROR_STATUS_SERVER_UNREACHABLE:
                isSignal = true;
                title = L"Couldn't connect to this site";
                detail = L"The server refused or could not accept the connection.";
                code = L"ERR_CONNECTION_REFUSED";
                break;
            case COREWEBVIEW2_WEB_ERROR_STATUS_CONNECTION_RESET:
                isSignal = true;
                title = L"Connection was reset";
                detail = L"The connection dropped unexpectedly while loading this page.";
                code = L"ERR_CONNECTION_RESET";
                break;
            case COREWEBVIEW2_WEB_ERROR_STATUS_CONNECTION_ABORTED:
                isSignal = true;
                title = L"Connection was interrupted";
                detail = L"The network connection aborted before the page finished loading.";
                code = L"ERR_CONNECTION_ABORTED";
                break;
            case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_COMMON_NAME_IS_INCORRECT:
                isSignal = false;
                title = L"This connection isn't private";
                detail = L"The site's security certificate does not match this address.";
                code = L"ERR_CERT_COMMON_NAME_INVALID";
                break;
            case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_EXPIRED:
                isSignal = false;
                title = L"This connection isn't private";
                detail = L"The site's security certificate has expired.";
                code = L"ERR_CERT_DATE_INVALID";
                break;
            case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_REVOKED:
            case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_IS_INVALID:
                isSignal = false;
                title = L"This connection isn't private";
                detail = L"The site's security certificate could not be verified.";
                code = L"ERR_CERT_INVALID";
                break;
            case COREWEBVIEW2_WEB_ERROR_STATUS_REDIRECT_FAILED:
                isSignal = false;
                title = L"Too many redirects";
                detail = L"This page redirected too many times to finish loading.";
                code = L"ERR_TOO_MANY_REDIRECTS";
                break;
            case COREWEBVIEW2_WEB_ERROR_STATUS_ERROR_HTTP_INVALID_SERVER_RESPONSE:
                isSignal = false;
                title = L"Invalid server response";
                detail = L"The server sent a response that could not be read.";
                code = L"ERR_INVALID_HTTP_RESPONSE";
                break;
            case COREWEBVIEW2_WEB_ERROR_STATUS_UNEXPECTED_ERROR:
                isSignal = false;
                title = L"Couldn't load this page";
                detail = L"The browser hit an unexpected error while loading this address.";
                code = L"ERR_UNEXPECTED";
                break;
            default:
                isSignal = false;
                code = L"ERR_WEB_ERROR_" + std::to_wstring(static_cast<int>(status));
                break;
        }

        m_lastFailedUrl = m_currentUrl;
        m_isShowingErrorPage = true;
        UpdateWebViewDefaultBackground(true);
        std::wstring host = m_core.FormatHost(m_lastFailedUrl);
        SetWindowTextW(m_hwnd, host.empty() ? title.c_str() : host.c_str());
        RestoreDefaultWindowIcon();
        std::wstring html = BuildNanamiErrorPageHtml(isSignal, title, detail, code, host);
        m_webview->NavigateToString(html.c_str());
    }

    void NavigateToStartPage() {
        m_currentUrl.clear();
        m_currentTitle.clear();
        m_lastFailedUrl.clear();
        m_blockedOnPage = 0;
        m_isTranslated = false;
        ++m_translateGen;
        m_isShowingErrorPage = false;
        m_isStartPage = true;
        UpdateWebViewDefaultBackground(true);
        RestoreDefaultWindowIcon();
        if (m_webview) {
            bool showWhatsNew = (LoadDismissedWhatsNewBuildCode() < GetInstalledBuildCode());
            std::wstring html = BuildStartPageHtml(showWhatsNew, GetInstalledBuildLabel());
            m_webview->NavigateToString(html.c_str());
            FocusWebView();
        }
        SetWindowTextW(m_hwnd, L"Nanami Browser");
        InvalidateRailOnly();
    }

    void NavigateTo(const std::wstring& rawUrl) {
        if (!m_webview || rawUrl.empty()) return;
        std::wstring url = rawUrl;
        if (url.rfind(L"http://", 0) == 0 || url.rfind(L"https://", 0) == 0) {
            // Decode HTML-escaped &amp; (e.g. Facebook scontent image URLs copied from DOM/DevTools)
            size_t pos = 0;
            while ((pos = url.find(L"&amp;", pos)) != std::wstring::npos) {
                url.replace(pos, 5, L"&");
                pos += 1;
            }
        }
        m_isStartPage = false;
        m_isShowingErrorPage = false;
        m_blockedOnPage = 0;
        std::wstring lowNav = url;
        for (auto& ch : lowNav) ch = static_cast<wchar_t>(towlower(ch));
        if (lowNav.rfind(L"http://", 0) == 0 || lowNav.rfind(L"https://", 0) == 0 || lowNav.rfind(L"file://", 0) == 0) {
            UpdateWebViewDefaultBackground(false);
        }
        m_webview->Navigate(url.c_str());
    }

    void HandleSpotlightSubmit(const std::wstring& rawInput, bool openInNewWindow) {
        ResolvedNav nav = m_core.ResolveInput(rawInput);
        if (nav.kind == NavKind::Command || nav.url.rfind(L"nanami://command/", 0) == 0) {
            if (nav.url == L"nanami://command/default") {
                OpenDefaultAppsSettings(m_hwnd);
                return;
            }
            if (nav.url == L"nanami://command/new") {
                SpawnNewBrowserWindow(L"");
                return;
            }
            if (nav.url == L"nanami://command/home") {
                NavigateToStartPage();
                return;
            }
            if (nav.url == L"nanami://command/reload") {
                ReloadOrStop();
                return;
            }
        }

        std::wstring lowUrl = nav.url;
        for (auto& ch : lowUrl) ch = static_cast<wchar_t>(towlower(ch));
        if (lowUrl.rfind(L"magnet:", 0) == 0) {
            StartTorrentFromSource(nav.url);
            return;
        }

        if (openInNewWindow) {
            SpawnNewBrowserWindow(nav.url);
        } else {
            NavigateTo(nav.url);
        }
    }

    void SyncNavigationState() {
        if (!m_webview) return;
        BOOL back = FALSE, fwd = FALSE;
        m_webview->get_CanGoBack(&back);
        m_webview->get_CanGoForward(&fwd);
        m_canGoBack = (back == TRUE);
        m_canGoForward = (fwd == TRUE);

        LPWSTR uri = nullptr;
        if (SUCCEEDED(m_webview->get_Source(&uri)) && uri) {
            std::wstring s(uri);
            CoTaskMemFree(uri);
            if (s != L"about:blank" && s.rfind(L"data:", 0) != 0) {
                m_currentUrl = s;
                m_isStartPage = false;
                RecordSessionNav(s, m_currentTitle);
            }
        }
    }

    void RecordSessionNav(const std::wstring& url, const std::wstring& title) {
        if (url.empty() || (url.rfind(L"http://", 0) != 0 && url.rfind(L"https://", 0) != 0 && url.rfind(L"file://", 0) != 0)) return;
        std::wstring cleanTitle = title.empty() ? m_core.FormatHost(url) : title;
        if (m_pendingJumpIndex >= 0 && m_pendingJumpIndex < static_cast<int>(m_sessionHistory.size())) {
            m_sessionIndex = m_pendingJumpIndex;
            m_pendingJumpIndex = -1;
            m_sessionHistory[m_sessionIndex].url = url;
            if (!cleanTitle.empty()) m_sessionHistory[m_sessionIndex].title = cleanTitle;
            return;
        }
        if (m_sessionIndex >= 0 && m_sessionIndex < static_cast<int>(m_sessionHistory.size()) &&
            m_sessionHistory[m_sessionIndex].url == url) {
            if (!cleanTitle.empty()) m_sessionHistory[m_sessionIndex].title = cleanTitle;
            return;
        }
        if (m_sessionIndex > 0 && m_sessionHistory[m_sessionIndex - 1].url == url) {
            m_sessionIndex -= 1;
            if (!cleanTitle.empty()) m_sessionHistory[m_sessionIndex].title = cleanTitle;
            return;
        }
        if (m_sessionIndex + 1 < static_cast<int>(m_sessionHistory.size()) &&
            m_sessionHistory[m_sessionIndex + 1].url == url) {
            m_sessionIndex += 1;
            if (!cleanTitle.empty()) m_sessionHistory[m_sessionIndex].title = cleanTitle;
            return;
        }
        if (m_sessionIndex >= 0 && m_sessionIndex + 1 < static_cast<int>(m_sessionHistory.size())) {
            m_sessionHistory.resize(static_cast<size_t>(m_sessionIndex + 1));
        }
        m_sessionHistory.push_back(SessionNavEntry{ url, cleanTitle });
        if (m_sessionHistory.size() > 60) {
            m_sessionHistory.erase(m_sessionHistory.begin());
        }
        m_sessionIndex = static_cast<int>(m_sessionHistory.size()) - 1;
    }

    void ShowNavHistoryPopup(bool forward, int anchorY) {
        if (!m_navHistoryPopup || m_sessionIndex < 0 || m_sessionHistory.empty()) return;
        std::vector<NavHistoryChoice> choices;
        if (!forward) {
            for (int i = m_sessionIndex - 1; i >= 0; --i) {
                const auto& e = m_sessionHistory[static_cast<size_t>(i)];
                NavHistoryChoice c;
                c.targetIndex = i;
                c.steps = i - m_sessionIndex;
                c.title = e.title.empty() ? m_core.FormatHost(e.url) : e.title;
                c.subtitle = m_core.FormatHost(e.url);
                choices.push_back(std::move(c));
            }
        } else {
            for (int i = m_sessionIndex + 1; i < static_cast<int>(m_sessionHistory.size()); ++i) {
                const auto& e = m_sessionHistory[static_cast<size_t>(i)];
                NavHistoryChoice c;
                c.targetIndex = i;
                c.steps = i - m_sessionIndex;
                c.title = e.title.empty() ? m_core.FormatHost(e.url) : e.title;
                c.subtitle = m_core.FormatHost(e.url);
                choices.push_back(std::move(c));
            }
        }
        if (choices.empty()) return;
        HideAllOverlays();
        m_navHistoryPopup->Show(RailWidth(), anchorY, forward ? L"Forward history" : L"Back history", std::move(choices));
    }

    void JumpSessionHistory(int targetIndex, int steps) {
        if (!m_webview || steps == 0) return;
        if (targetIndex < 0 || targetIndex >= static_cast<int>(m_sessionHistory.size())) return;
        m_pendingJumpIndex = targetIndex;
        std::wstring js = L"window.history.go(" + std::to_wstring(steps) + L");";
        m_webview->ExecuteScript(js.c_str(), nullptr);
        FocusWebView();
    }

    void UpdateWindowTitle() {
        if (!m_webview) return;
        if (m_isStartPage) {
            m_currentTitle.clear();
            SetWindowTextW(m_hwnd, L"Nanami Browser");
            if (m_agentBridge) m_agentBridge->UpdateWindowMeta(L"", L"Nanami Browser", GetForegroundWindow() == m_hwnd);
            return;
        }
        LPWSTR title = nullptr;
        if (SUCCEEDED(m_webview->get_DocumentTitle(&title)) && title) {
            std::wstring t(title);
            CoTaskMemFree(title);
            if (!t.empty()) {
                m_currentTitle = t;
                if (m_sessionIndex >= 0 && m_sessionIndex < static_cast<int>(m_sessionHistory.size()) &&
                    m_sessionHistory[static_cast<size_t>(m_sessionIndex)].url == m_currentUrl) {
                    m_sessionHistory[static_cast<size_t>(m_sessionIndex)].title = t;
                }
                SetWindowTextW(m_hwnd, t.c_str());
                if (m_agentBridge) m_agentBridge->UpdateWindowMeta(m_currentUrl, t, GetForegroundWindow() == m_hwnd);
                return;
            }
        }
        m_currentTitle = m_core.FormatHost(m_currentUrl);
        SetWindowTextW(m_hwnd, m_currentTitle.empty() ? L"Nanami Browser" : m_currentTitle.c_str());
        if (m_agentBridge) m_agentBridge->UpdateWindowMeta(m_currentUrl, m_currentTitle, GetForegroundWindow() == m_hwnd);
    }

    void SetPageTranslateEnabled(bool enable) {
        if (!m_webview || m_isStartPage) return;
        std::wstring host = m_core.FormatHost(m_currentUrl);
        ++m_translateGen;
        if (!enable) {
            m_isTranslated = false;
            m_webview->ExecuteScript(
                L"(() => {"
                L"if (window.__nanamiTrObs) { try { window.__nanamiTrObs.disconnect(); } catch {} window.__nanamiTrObs = null; }"
                L"if (window.__nanamiOrigNodes) { for (const item of window.__nanamiOrigNodes) { try { item.node.nodeValue = item.orig; } catch {} } window.__nanamiOrigNodes = null; }"
                L"window.__nanamiTrSeen = null;"
                L"})();",
                nullptr
            );
            if (m_translate && m_translate->IsVisible()) {
                m_translate->UpdateState(host, false, m_translateTargetLang, !host.empty() && IsAutoTranslateSite(host));
            }
            InvalidateRailOnly();
            return;
        }

        m_isTranslated = true;
        if (m_translate && m_translate->IsVisible()) {
            m_translate->UpdateState(host, true, m_translateTargetLang, !host.empty() && IsAutoTranslateSite(host));
        }
        InvalidateRailOnly();
        const wchar_t* script = LR"JS((() => {
            if (!document.body || !window.chrome || !window.chrome.webview) return;
            if (window.__nanamiTrObs) { try { window.__nanamiTrObs.disconnect(); } catch {} }
            const skip = new Set(['SCRIPT','STYLE','NOSCRIPT','CODE','PRE','TEXTAREA','SVG']);
            const seen = new WeakSet();
            window.__nanamiTrSeen = seen;
            window.__nanamiOrigNodes = [];
            window.__nanamiBatches = [];

            const queueNodes = (root) => {
                if (!root) return;
                const walker = document.createTreeWalker(root, NodeFilter.SHOW_TEXT);
                const entries = [];
                let n;
                while ((n = walker.nextNode())) {
                    if (seen.has(n)) continue;
                    const p = n.parentElement;
                    if (!p || skip.has(p.tagName) || p.isContentEditable) continue;
                    const val = n.nodeValue || '';
                    if (val.trim().length < 2) continue;
                    seen.add(n);
                    const rec = { node: n, orig: val };
                    window.__nanamiOrigNodes.push(rec);
                    entries.push(rec);
                    if (entries.length >= 600) break;
                }
                let batch = [];
                let chars = 0;
                const flush = () => {
                    if (!batch.length) return;
                    const idx = window.__nanamiBatches.length;
                    window.__nanamiBatches.push(batch);
                    const payload = batch.map(e => e.orig.replace(/\n+/g, ' ').trim()).join('\n|||\n');
                    window.chrome.webview.postMessage('TR:' + idx + ':' + payload);
                    batch = [];
                    chars = 0;
                };
                for (const e of entries) {
                    const len = e.orig.length;
                    if (batch.length >= 20 || (chars + len > 900 && batch.length > 0)) flush();
                    batch.push(e);
                    chars += len + 6;
                }
                flush();
            };

            window.__nanamiApplyTr = (idx, text) => {
                const list = window.__nanamiBatches && window.__nanamiBatches[idx];
                if (!list || !text) return;
                const parts = text.split(/\s*\|\|\|\s*/);
                for (let i = 0; i < list.length && i < parts.length; i++) {
                    if (parts[i] && parts[i].trim()) list[i].node.nodeValue = parts[i];
                }
            };

            queueNodes(document.body);
            let pendingTimer = null;
            const obs = new MutationObserver(() => {
                if (pendingTimer) clearTimeout(pendingTimer);
                pendingTimer = setTimeout(() => {
                    pendingTimer = null;
                    if (window.__nanamiOrigNodes && window.__nanamiOrigNodes.length < 2500) {
                        queueNodes(document.body);
                    }
                }, 450);
            });
            obs.observe(document.body, { childList: true, subtree: true });
            window.__nanamiTrObs = obs;
        })();)JS";
        m_webview->ExecuteScript(script, nullptr);
    }

    void GoBack() {
        if (m_webview && m_canGoBack) m_webview->GoBack();
    }

    void GoForward() {
        if (m_webview && m_canGoForward) m_webview->GoForward();
    }

    void ReloadOrStop() {
        if (!m_webview) return;
        if (m_isLoading) {
            m_webview->Stop();
        } else if (m_isShowingErrorPage && !m_lastFailedUrl.empty()) {
            NavigateTo(m_lastFailedUrl);
        } else if (m_isStartPage) {
            NavigateToStartPage();
        } else {
            m_webview->Reload();
        }
    }

    void SetWindowFullscreen(bool enable) {
        if (m_isFullscreen == enable || !m_hwnd) return;
        if (enable) {
            HideAllOverlays();
            m_preFsPlacement.length = sizeof(WINDOWPLACEMENT);
            GetWindowPlacement(m_hwnd, &m_preFsPlacement);
            m_preFsStyle = static_cast<DWORD>(GetWindowLongPtrW(m_hwnd, GWL_STYLE));
            m_preFsHideRail = m_hideRail;
            m_isFullscreen = true;
            m_hideRail = true;

            MONITORINFO mi{};
            mi.cbSize = sizeof(mi);
            HMONITOR mon = MonitorFromWindow(m_hwnd, MONITOR_DEFAULTTONEAREST);
            GetMonitorInfoW(mon, &mi);

            SetWindowLongPtrW(m_hwnd, GWL_STYLE, static_cast<LONG_PTR>(m_preFsStyle & ~WS_OVERLAPPEDWINDOW));
            SetWindowPos(
                m_hwnd,
                HWND_TOP,
                mi.rcMonitor.left,
                mi.rcMonitor.top,
                mi.rcMonitor.right - mi.rcMonitor.left,
                mi.rcMonitor.bottom - mi.rcMonitor.top,
                SWP_NOOWNERZORDER | SWP_FRAMECHANGED
            );
        } else {
            m_isFullscreen = false;
            m_hideRail = m_preFsHideRail;
            SetWindowLongPtrW(m_hwnd, GWL_STYLE, static_cast<LONG_PTR>(m_preFsStyle ? m_preFsStyle : WS_OVERLAPPEDWINDOW));
            if (m_preFsPlacement.length == sizeof(WINDOWPLACEMENT)) {
                SetWindowPlacement(m_hwnd, &m_preFsPlacement);
            }
            SetWindowPos(m_hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
            if (m_webview) {
                m_webview->ExecuteScript(L"if (document.fullscreenElement) { try { document.exitFullscreen(); } catch {} }", nullptr);
            }
        }
        ResizeWebView();
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }

    void ToggleHideRail() {
        SetWindowFullscreen(!m_isFullscreen);
    }

    static std::wstring NormalizeHostForSiteSearch(const std::wstring& url) {
        std::wstring low = url;
        for (auto& ch : low) ch = static_cast<wchar_t>(towlower(ch));
        size_t scheme = low.find(L"://");
        if (scheme == std::wstring::npos) return {};
        std::wstring rest = low.substr(scheme + 3);
        size_t cut = rest.find_first_of(L"/?#");
        std::wstring auth = (cut == std::wstring::npos) ? rest : rest.substr(0, cut);
        size_t at = auth.rfind(L'@');
        if (at != std::wstring::npos) auth = auth.substr(at + 1);
        size_t colon = auth.find(L':');
        if (colon != std::wstring::npos) auth = auth.substr(0, colon);
        if (auth.rfind(L"www.", 0) == 0) auth = auth.substr(4);
        return auth;
    }

    SiteSearchContext GetEffectiveSiteSearchContext() const {
        if (!m_adaptiveSiteSearchEnabled || m_isStartPage || m_isShowingErrorPage || m_currentUrl.empty()) return {};
        std::wstring curHost = NormalizeHostForSiteSearch(m_currentUrl);
        if (curHost.empty()) return {};
        if (IsSiteSearchDisabledForHost(curHost)) return {};

        SiteSearchContext ctx = FindLearnedOrCustomSiteSearch(m_currentUrl);
        if (!ctx.valid()) {
            ctx = ResolveBuiltInSiteSearch(m_currentUrl);
        }
        if (!ctx.valid() && m_detectedSiteSearch.valid() && m_detectedSiteSearch.host == curHost && !IsSiteSearchPromptIgnored(curHost)) {
            ctx = m_detectedSiteSearch;
        }
        if (ctx.valid() && !SiteMatchesActiveDefaultEngine(ctx)) {
            return ctx;
        }
        return {};
    }

    void MaybePromptLearnSiteSearch(const SiteSearchContext& cand) {
        if (!m_adaptiveSiteSearchEnabled || !cand.valid() || !m_prompt) return;
        if (m_isStartPage || m_isShowingErrorPage || m_currentUrl.empty()) return;
        if (SiteAlreadyHasConfiguredSearch(m_currentUrl)) return;
        if (SiteMatchesActiveDefaultEngine(cand)) return;
        if (IsSiteSearchPromptIgnored(cand.host) || IsSiteSearchDisabledForHost(cand.host)) return;
        if (m_notNowSearchPromptHosts.count(cand.host) > 0) return;
        if (m_prompt->IsVisible()) return;

        m_showingSearchLearnPrompt = true;
        m_searchLearnPromptHost = cand.host;
        std::wstring body =
            L"Want to enable dynamic searching whenever on " + cand.siteName +
            L"? Dynamic searching lets Ctrl+Space search directly inside this site (press Tab anytime to use your default search engine).";
        std::vector<std::wstring> choices = {
            L"Add to search engines",
            L"Use for dynamic searching",
            L"Not now",
            L"Don't ask again"
        };
        m_prompt->ShowChoices(
            RailWidth(),
            L"This looks like a search page",
            body,
            choices,
            [this, cand](int choice) {
                m_showingSearchLearnPrompt = false;
                m_searchLearnPromptHost.clear();
                if (choice == 0) {
                    AddCustomSearchEngine(cand.siteName, cand.urlTemplate, L"bing");
                    SaveLearnedSiteSearch(cand.host, cand.siteName, cand.urlTemplate);
                    m_detectedSiteSearch = cand;
                    SyncSettingsPanelState();
                } else if (choice == 1) {
                    SaveLearnedSiteSearch(cand.host, cand.siteName, cand.urlTemplate);
                    m_detectedSiteSearch = cand;
                } else if (choice == 3) {
                    SaveIgnoredSiteSearchPromptHost(cand.host);
                } else {
                    m_notNowSearchPromptHosts.insert(cand.host);
                }
                FocusWebView();
            },
            1,
            false
        );
    }

    void HandleSiteSearchDetectedMessage(const std::wstring& payload) {
        size_t t1 = payload.find(L'\t');
        if (t1 == std::wstring::npos) return;
        size_t t2 = payload.find(L'\t', t1 + 1);
        if (t2 == std::wstring::npos) return;
        size_t t3 = payload.find(L'\t', t2 + 1);
        if (t3 == std::wstring::npos) return;

        bool isSearchPage = (payload.substr(0, t1) == L"1");
        std::wstring host = payload.substr(t1 + 1, t2 - t1 - 1);
        std::wstring name = payload.substr(t2 + 1, t3 - t2 - 1);
        std::wstring tpl = payload.substr(t3 + 1);

        for (auto& ch : host) ch = static_cast<wchar_t>(towlower(ch));
        if (host.rfind(L"www.", 0) == 0) host = host.substr(4);
        if (host.empty() || tpl.empty()) return;
        if (tpl.rfind(L"http://", 0) != 0 && tpl.rfind(L"https://", 0) != 0) return;
        if (tpl.find(L"%s") == std::wstring::npos && tpl.find(L"%S") == std::wstring::npos) return;

        std::wstring curHost = NormalizeHostForSiteSearch(m_currentUrl);
        if (curHost.empty() || curHost != host) return;

        if (name.empty()) name = host;
        if (name.size() > 28) name.resize(28);
        m_detectedSiteSearch = { name, host, tpl };
        if (isSearchPage) {
            MaybePromptLearnSiteSearch(m_detectedSiteSearch);
        }
    }

    void ProbeSiteSearchOnPage() {
        std::wstring curHost = NormalizeHostForSiteSearch(m_currentUrl);
        if (m_detectedSiteSearch.valid() && m_detectedSiteSearch.host != curHost) {
            m_detectedSiteSearch = {};
        }
        if (m_showingSearchLearnPrompt && m_searchLearnPromptHost != curHost && m_prompt && m_prompt->IsVisible()) {
            m_showingSearchLearnPrompt = false;
            m_searchLearnPromptHost.clear();
            m_prompt->DismissCancel();
        }
        if (!m_adaptiveSiteSearchEnabled || m_isStartPage || m_isShowingErrorPage || !m_webview || curHost.empty()) return;
        if (ResolveBuiltInSiteSearch(m_currentUrl).valid()) return;

        SiteSearchContext urlCand = DetectSearchPageFromUrl(m_currentUrl);
        if (urlCand.valid()) {
            m_detectedSiteSearch = urlCand;
            MaybePromptLearnSiteSearch(urlCand);
        }

        static const wchar_t* kProbeSiteSearchJs = LR"JS((() => {
            try {
                if (!window.chrome || !window.chrome.webview) return;
                const host = (location.hostname || '').toLowerCase().replace(/^www\./, '');
                if (!host) return;
                const metaName = (document.querySelector('meta[property="og:site_name"]')?.getAttribute('content') || '').trim();
                const cleanName = (metaName && metaName.length >= 2 && metaName.length <= 24) ? metaName : host;
                const post = (isSearchPage, tpl) => {
                    if (!tpl || (!tpl.startsWith('http://') && !tpl.startsWith('https://')) || !tpl.includes('%s')) return;
                    const safeName = cleanName.replace(/[\t\r\n]+/g, ' ').trim();
                    const safeTpl = tpl.replace(/[\t\r\n]+/g, '').trim();
                    window.chrome.webview.postMessage('SITE_SEARCH:' + (isSearchPage ? '1' : '0') + '\t' + host + '\t' + safeName + '\t' + safeTpl);
                };

                // 1. Check if current page has an active search input whose value appears in the URL (learns custom param/path search pages!)
                const searchInputs = [...document.querySelectorAll('input[type="search"], input[type="text"], input:not([type])')].filter(inp => {
                    if (inp.disabled) return false;
                    const nm = (inp.name || '').toLowerCase();
                    const ph = (inp.placeholder || '').toLowerCase();
                    const al = (inp.getAttribute('aria-label') || '').toLowerCase();
                    const role = (inp.closest('form')?.getAttribute('role') || '').toLowerCase();
                    return inp.type === 'search' || role === 'search' || /^(s|q|query|search|search_query|keyword|keywords|term|k|sq|find|wd|searchword|searchtext)$/i.test(nm) || ph.includes('search') || al.includes('search');
                });
                const curUrl = new URL(location.href);
                const skipParams = new Set(['page','paged','offset','start','ref','source','utm_source','utm_medium','utm_campaign','fbclid','gclid']);
                for (const inp of searchInputs) {
                    const val = (inp.value || '').trim();
                    if (val.length < 2 || val.length > 100) continue;
                    const valLow = val.toLowerCase();
                    for (const [k, v] of curUrl.searchParams.entries()) {
                        if (v.trim().toLowerCase() === valLow) {
                            const u = new URL(curUrl.origin + curUrl.pathname);
                            for (const [k2, v2] of curUrl.searchParams.entries()) {
                                if (k2 === k) u.searchParams.set(k2, '__NANAMI_Q__');
                                else if (!skipParams.has(k2.toLowerCase())) u.searchParams.set(k2, v2);
                            }
                            post(true, u.toString().replace('__NANAMI_Q__', '%s'));
                            return;
                        }
                    }
                    const pathDec = decodeURIComponent(curUrl.pathname || '');
                    const pathLow = pathDec.toLowerCase();
                    const marker = '/search/';
                    const idx = pathLow.indexOf(marker);
                    if (idx >= 0) {
                        const seg = pathDec.slice(idx + marker.length).split('/')[0];
                        if (seg.trim().toLowerCase() === valLow) {
                            const tpl = curUrl.origin + pathDec.slice(0, idx + marker.length) + '%s';
                            post(true, tpl);
                            return;
                        }
                    }
                }

                // 2. Discover standard GET search <form> on the page for instant adaptive Ctrl+Space search
                const forms = [...document.querySelectorAll('form')];
                const nameRe = /^(s|q|query|search|search_query|keyword|keywords|term|k|sq|find|wd|searchword|searchtext|text|str)$/i;
                let bestTpl = '';
                let bestScore = 0;
                for (const form of forms) {
                    const method = (form.getAttribute('method') || 'get').toLowerCase();
                    if (method === 'post') continue;
                    if (form.querySelector('input[type="password"], input[type="email"]')) continue;
                    const inputs = [...form.querySelectorAll('input')].filter(i => !i.disabled && i.name);
                    let qInput = null;
                    let score = 0;
                    const isRoleSearch = (form.getAttribute('role') || '').toLowerCase() === 'search';
                    const actionRaw = form.getAttribute('action') || '/';
                    for (const inp of inputs) {
                        const tp = (inp.type || 'text').toLowerCase();
                        if (tp !== 'search' && tp !== 'text') continue;
                        let sc = 0;
                        if (tp === 'search') sc += 4;
                        if (isRoleSearch) sc += 3;
                        if (nameRe.test(inp.name)) sc += 3;
                        if (/search|find|query/i.test(actionRaw)) sc += 2;
                        const ph = ((inp.placeholder || '') + ' ' + (inp.getAttribute('aria-label') || '')).toLowerCase();
                        if (ph.includes('search')) sc += 2;
                        if (sc > score) { score = sc; qInput = inp; }
                    }
                    if (!qInput || score < 3) continue;
                    let u;
                    try { u = new URL(actionRaw, location.href); } catch { continue; }
                    if (u.protocol !== 'http:' && u.protocol !== 'https:') continue;
                    for (const hid of form.querySelectorAll('input[type="hidden"][name]')) {
                        if (hid.name && hid.value && !/csrf|token|nonce/i.test(hid.name)) {
                            u.searchParams.set(hid.name, hid.value);
                        }
                    }
                    u.searchParams.set(qInput.name, '__NANAMI_Q__');
                    const tpl = u.toString().replace('__NANAMI_Q__', '%s');
                    if (score > bestScore) { bestScore = score; bestTpl = tpl; }
                }
                if (bestTpl) {
                    post(false, bestTpl);
                    return;
                }

                // 3. Same-origin OpenSearch XML <link rel="search"> fallback
                const osLink = document.querySelector('link[rel="search"][type*="opensearchdescription" i][href]');
                if (osLink) {
                    const osUrl = new URL(osLink.getAttribute('href'), location.href);
                    if (osUrl.origin === location.origin) {
                        fetch(osUrl.toString(), { credentials: 'omit' }).then(r => r.ok ? r.text() : '').then(xml => {
                            if (!xml) return;
                            const m = xml.match(/<Url[^>]*type=["']text\/html["'][^>]*template=["']([^"']+)["']/i)
                                || xml.match(/<Url[^>]*template=["']([^"']+)["'][^>]*type=["']text\/html["']/i);
                            if (m && m[1]) {
                                const rawTpl = m[1].replace(/&amp;/g, '&').replace(/\{searchTerms\??\}/gi, '%s');
                                post(false, rawTpl);
                            }
                        }).catch(() => {});
                    }
                }
            } catch {}
        })();)JS";
        m_webview->ExecuteScript(kProbeSiteSearchJs, nullptr);
    }

    void OpenSpotlight() {
        HideAllOverlays();
        if (m_spotlight) {
            std::wstring cur = m_isStartPage ? L"" : m_currentUrl;
            m_spotlight->Show(cur, true, cur, GetEffectiveSiteSearchContext());
        }
    }

    void OpenSpotlightWithTyped(const std::wstring& typed) {
        if (!m_spotlight) return;
        if (m_spotlight->IsVisible()) {
            m_spotlight->AppendTypedText(typed);
            return;
        }
        HideAllOverlays();
        m_spotlight->Show(typed, false, m_isStartPage ? L"" : m_currentUrl, GetEffectiveSiteSearchContext());
    }

    void OpenFindBar() {
        if (!m_findBar) return;
        if (!m_findBar->IsVisible()) {
            HideAllOverlays();
        }
        m_findBar->Show(RailWidth());
        InvalidateRailOnly();
    }

    static const wchar_t* GetFindEngineJs() {
        return LR"JS(
(() => {
  if (window.__nanamiFind) return;
  const kHighlightCss =
    '::highlight(nanami-find-all){background-color:rgba(255,214,70,0.42);color:#000;}' +
    '::highlight(nanami-find-active){background-color:#3E91FF;color:#fff;}';
  const ensureHighlightStyle = (root) => {
    try {
      if (!root) return;
      const target = root.head || root;
      if (root.querySelector && root.querySelector('#__nanami_find_style')) return;
      const st = document.createElement('style');
      st.id = '__nanami_find_style';
      st.textContent = kHighlightCss;
      target.appendChild(st);
    } catch {}
  };
  ensureHighlightStyle(document);
  const state = { ranges: [], idx: -1, q: '' };
  const post = (cur, tot) => {
    try {
      if (window.chrome && window.chrome.webview) {
        window.chrome.webview.postMessage('FIND_RESULT:' + cur + ':' + tot);
      }
    } catch {}
  };
  const applyHighlights = () => {
    if (!window.CSS || !CSS.highlights) return;
    CSS.highlights.delete('nanami-find-all');
    CSS.highlights.delete('nanami-find-active');
    if (!state.ranges.length) return;
    try {
      const live = state.ranges.filter((r) => r && r.startContainer && r.startContainer.isConnected);
      if (!live.length) return;
      CSS.highlights.set('nanami-find-all', new Highlight(...live));
      const cur = state.ranges[state.idx];
      if (cur && cur.startContainer && cur.startContainer.isConnected) {
        CSS.highlights.set('nanami-find-active', new Highlight(cur));
      }
    } catch {}
  };
  const scrollActive = () => {
    if (state.idx < 0 || state.idx >= state.ranges.length) return;
    try {
      const r = state.ranges[state.idx];
      if (!r || !r.startContainer || !r.startContainer.isConnected) return;
      const hostEl = r.startContainer.nodeType === 1 ? r.startContainer : r.startContainer.parentElement;
      if (hostEl && typeof hostEl.scrollIntoView === 'function') {
        hostEl.scrollIntoView({ behavior: 'smooth', block: 'center', inline: 'nearest' });
        return;
      }
      const rect = r.getBoundingClientRect();
      if (rect && (rect.width > 0 || rect.height > 0)) {
        const targetY = window.scrollY + rect.top - (window.innerHeight * 0.42);
        window.scrollTo({ top: Math.max(0, targetY), behavior: 'smooth' });
      }
    } catch {}
  };
  const collectMatchesInRoot = (root, needle) => {
    if (!root || state.ranges.length >= 2000) return;
    if (root instanceof ShadowRoot) ensureHighlightStyle(root);
    const walker = document.createTreeWalker(root, NodeFilter.SHOW_TEXT | NodeFilter.SHOW_ELEMENT, {
      acceptNode(node) {
        if (node.nodeType === Node.ELEMENT_NODE) {
          if (node.shadowRoot) return NodeFilter.FILTER_ACCEPT;
          return NodeFilter.FILTER_SKIP;
        }
        if (!node.nodeValue || !node.nodeValue.trim()) return NodeFilter.FILTER_REJECT;
        const p = node.parentElement;
        if (!p) return NodeFilter.FILTER_REJECT;
        const tag = p.tagName;
        if (tag === 'SCRIPT' || tag === 'STYLE' || tag === 'NOSCRIPT' || tag === 'TEMPLATE' || tag === 'TEXTAREA') {
          return NodeFilter.FILTER_REJECT;
        }
        const cs = getComputedStyle(p);
        if (cs.display === 'none' || cs.visibility === 'hidden' || cs.opacity === '0') {
          return NodeFilter.FILTER_REJECT;
        }
        return NodeFilter.FILTER_ACCEPT;
      }
    });
    let node;
    while ((node = walker.nextNode())) {
      if (node.nodeType === Node.ELEMENT_NODE) {
        if (node.shadowRoot) collectMatchesInRoot(node.shadowRoot, needle);
        continue;
      }
      const hay = node.nodeValue.toLowerCase();
      let pos = 0;
      while ((pos = hay.indexOf(needle, pos)) !== -1) {
        const r = document.createRange();
        r.setStart(node, pos);
        r.setEnd(node, pos + needle.length);
        const rect = r.getBoundingClientRect();
        if (rect.width > 0 || rect.height > 0) {
          state.ranges.push(r);
        }
        pos += needle.length;
        if (state.ranges.length >= 2000) break;
      }
      if (state.ranges.length >= 2000) break;
    }
  };
  window.__nanamiFind = {
    search(q) {
      state.q = q || '';
      state.ranges = [];
      state.idx = -1;
      if (!state.q) {
        applyHighlights();
        post(0, 0);
        return;
      }
      const needle = state.q.toLowerCase();
      const root = document.body || document.documentElement;
      if (!root) { post(0, 0); return; }
      ensureHighlightStyle(document);
      collectMatchesInRoot(root, needle);
      if (state.ranges.length > 0) {
        state.idx = 0;
        applyHighlights();
        scrollActive();
        post(1, state.ranges.length);
      } else {
        applyHighlights();
        post(0, 0);
      }
    },
    step(dir) {
      if (!state.ranges.length) { post(0, 0); return; }
      const n = state.ranges.length;
      const stepDelta = dir >= 0 ? 1 : -1;
      for (let tries = 0; tries < n; tries++) {
        state.idx = (state.idx + stepDelta + n) % n;
        const r = state.ranges[state.idx];
        if (r && r.startContainer && r.startContainer.isConnected) {
          applyHighlights();
          scrollActive();
          post(state.idx + 1, n);
          return;
        }
      }
      if (state.q) {
        window.__nanamiFind.search(state.q);
      } else {
        post(0, 0);
      }
    },
    clear() {
      state.ranges = [];
      state.idx = -1;
      state.q = '';
      applyHighlights();
    }
  };
})();
)JS";
    }

    void RunFindInPage(const std::wstring& query) {
        if (!m_webview || m_isStartPage) {
            if (m_findBar) m_findBar->UpdateMatches(0, 0);
            return;
        }
        std::wstring js = GetFindEngineJs();
        js += L"\nif (window.__nanamiFind) window.__nanamiFind.search('" + EscapeJsString(query) + L"');";
        m_webview->ExecuteScript(js.c_str(), nullptr);
    }

    void StepFindInPage(bool forward) {
        if (!m_webview || m_isStartPage) return;
        std::wstring js = GetFindEngineJs();
        js += forward
            ? L"\nif (window.__nanamiFind) window.__nanamiFind.step(1);"
            : L"\nif (window.__nanamiFind) window.__nanamiFind.step(-1);";
        m_webview->ExecuteScript(js.c_str(), nullptr);
    }

    void ClearFindInPage() {
        if (!m_webview) return;
        m_webview->ExecuteScript(L"if (window.__nanamiFind) window.__nanamiFind.clear();", nullptr);
    }

    void FocusWebView() {
        if (m_controller) {
            m_controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
        }
    }

    void ResizeWebView() {
        if (!m_hwnd) return;
        RECT rc{};
        GetClientRect(m_hwnd, &rc);
        int railW = RailWidth();
        if (m_controller) {
            RECT bounds = m_sidebarOnRight
                ? RECT{ 0, 0, railW > 0 ? (rc.right - railW - 1) : rc.right, rc.bottom }
                : RECT{ railW > 0 ? (railW + 1) : 0, 0, rc.right, rc.bottom };
            m_controller->put_Bounds(bounds);
        }
        ComputeRailLayout(rc.bottom - rc.top);

        if (m_tooltip) {
            TOOLINFOW ti{};
            ti.cbSize = sizeof(ti);
            ti.hwnd = m_hwnd;
            ti.uId = 1;
            ti.rect = m_sidebarOnRight
                ? RECT{ rc.right - railW, 0, rc.right, rc.bottom }
                : RECT{ 0, 0, railW, rc.bottom };
            SendMessageW(m_tooltip, TTM_NEWTOOLRECTW, 0, reinterpret_cast<LPARAM>(&ti));
        }
    }

    void InvalidateRailOnly() {
        if (!m_hwnd || m_hideRail) return;
        RECT rc{};
        GetClientRect(m_hwnd, &rc);
        int stripW = RailWidth() + 1;
        RECT railRect = m_sidebarOnRight
            ? RECT{ rc.right - stripW, 0, rc.right, rc.bottom }
            : RECT{ 0, 0, stripW, rc.bottom };
        InvalidateRect(m_hwnd, &railRect, FALSE);
    }

    void ComputeRailLayout(int height) {
        m_railItems.clear();
        if (m_hideRail) return;

        int railW = RailWidth();
        int padX = Scale(5);
        int btnSize = railW - padX * 2;
        int y = Scale(8);

        m_railItems.push_back({
            RailAction::Brand,
            L"",
            L"New window (Ctrl+N)",
            { padX, y, padX + btnSize, y + btnSize }
        });
        y += btnSize + Scale(10);

        int gap = Scale(4);
        auto pushTop = [&](RailAction action, const wchar_t* glyph, const wchar_t* tip) {
            m_railItems.push_back({ action, glyph, tip, { padX, y, padX + btnSize, y + btnSize } });
            y += btnSize + gap;
        };

        pushTop(RailAction::Address, L"\uE774", L"Address (Ctrl+Space)");
        pushTop(RailAction::Back, L"\uE72B", L"Back (Right-click or hold for history)");
        pushTop(RailAction::Forward, L"\uE72A", L"Forward (Right-click or hold for history)");
        pushTop(RailAction::Reload, m_isLoading ? L"\uE711" : L"\uE72C", m_isLoading ? L"Stop" : L"Reload (Ctrl+R)");
        pushTop(RailAction::Find, L"\uE721", L"Find in page (Ctrl+F)");

        // Bottom 8 tool icons: Downloads -> Translate -> Scripts & Styles -> Extensions -> Passwords -> Ad Blocking -> History & Devices -> Settings
        int bottomCount = 8;
        int bottomTotalH = bottomCount * btnSize + (bottomCount - 1) * gap;
        int bottomStart = (std::max)(y + Scale(8), height - bottomTotalH - Scale(8));

        m_railItems.push_back({
            RailAction::Downloads,
            L"\uE896",
            L"Downloads (Ctrl+J)",
            { padX, bottomStart, padX + btnSize, bottomStart + btnSize }
        });
        int trY = bottomStart + btnSize + gap;
        m_railItems.push_back({
            RailAction::Translate,
            L"\uE8C1",
            L"Translate",
            { padX, trY, padX + btnSize, trY + btnSize }
        });
        int scrY = trY + btnSize + gap;
        m_railItems.push_back({
            RailAction::Scripts,
            L"\uE943",
            L"Scripts & Styles",
            { padX, scrY, padX + btnSize, scrY + btnSize }
        });
        int extY = scrY + btnSize + gap;
        m_railItems.push_back({
            RailAction::Extensions,
            L"\uEA86",
            L"Extensions",
            { padX, extY, padX + btnSize, extY + btnSize }
        });
        int pwY = extY + btnSize + gap;
        m_railItems.push_back({
            RailAction::Passwords,
            L"\uE8D7",
            L"Password Manager",
            { padX, pwY, padX + btnSize, pwY + btnSize }
        });
        int shieldY = pwY + btnSize + gap;
        m_railItems.push_back({
            RailAction::Shield,
            L"\uEA18",
            L"Ad Blocking",
            { padX, shieldY, padX + btnSize, shieldY + btnSize }
        });
        int histY = shieldY + btnSize + gap;
        m_railItems.push_back({
            RailAction::HistoryDevices,
            L"\uE81C",
            L"History & Devices (Ctrl+H)",
            { padX, histY, padX + btnSize, histY + btnSize }
        });
        int setY = histY + btnSize + gap;
        m_railItems.push_back({
            RailAction::Settings,
            L"\uE713",
            L"Settings",
            { padX, setY, padX + btnSize, setY + btnSize }
        });
    }

    RailAction HitTestRail(int x, int y) const {
        int lx = x;
        if (m_sidebarOnRight && m_hwnd) {
            RECT rc{};
            GetClientRect(m_hwnd, &rc);
            int stripW = RailWidth() + 1;
            lx = x - (rc.right - stripW) - 1;
        }
        for (const auto& item : m_railItems) {
            if (lx >= item.rect.left && lx <= item.rect.right && y >= item.rect.top && y <= item.rect.bottom) {
                return item.action;
            }
        }
        return RailAction::None;
    }

    void TriggerRailAction(RailAction action) {
        switch (action) {
            case RailAction::Brand:
                HideAllOverlays();
                SpawnNewBrowserWindow(L"");
                break;
            case RailAction::Address: {
                bool toggleOff = m_spotlight && (m_spotlight->IsVisible() || m_spotlight->WasJustHidden());
                HideAllOverlays();
                if (!toggleOff) OpenSpotlight();
                break;
            }
            case RailAction::Back:
                GoBack();
                break;
            case RailAction::Forward:
                GoForward();
                break;
            case RailAction::Reload:
                ReloadOrStop();
                break;
            case RailAction::Find: {
                bool toggleOff = m_findBar && (m_findBar->IsVisible() || m_findBar->WasJustHidden());
                HideAllOverlays();
                if (!toggleOff) OpenFindBar();
                break;
            }
            case RailAction::Downloads: {
                bool toggleOff = m_downloads && (m_downloads->IsVisible() || m_downloads->WasJustHidden());
                HideAllOverlays();
                if (!toggleOff && m_downloads) {
                    SyncNavigationState();
                    UpdateWindowTitle();
                    if (m_downloadManager) {
                        m_downloads->SetAskLocation(LoadAskDownloadLocation());
                        m_downloads->SetDownloadLocationInfo(m_downloadManager->GetDownloadsFolder(), !LoadCustomDownloadsFolder().empty());
                    }
                    m_downloads->Show(RailWidth(), m_isStartPage ? L"" : m_currentUrl, m_currentTitle);
                }
                break;
            }
            case RailAction::Translate: {
                bool toggleOff = m_translate && (m_translate->IsVisible() || m_translate->WasJustHidden());
                HideAllOverlays();
                if (!toggleOff && m_translate) {
                    std::wstring host = m_isStartPage ? L"" : m_core.FormatHost(m_currentUrl);
                    bool autoSite = !host.empty() && IsAutoTranslateSite(host);
                    m_translate->Show(RailWidth(), host, m_isTranslated, m_translateTargetLang, autoSite);
                }
                break;
            }
            case RailAction::Scripts: {
                bool toggleOff = m_scripts && (m_scripts->IsVisible() || m_scripts->WasJustHidden());
                HideAllOverlays();
                if (!toggleOff && m_scripts) {
                    m_cachedScripts = LoadUserScripts();
                    m_scripts->Show(RailWidth(), m_isStartPage ? L"" : m_currentUrl, m_cachedScripts);
                }
                break;
            }
            case RailAction::Extensions: {
                bool toggleOff = m_extensions && (m_extensions->IsVisible() || m_extensions->WasJustHidden());
                HideAllOverlays();
                if (!toggleOff && m_extensions) {
                    m_extensions->Show(RailWidth(), m_cachedExtensions);
                    RefreshBrowserExtensions();
                }
                break;
            }
            case RailAction::Passwords: {
                bool toggleOff = m_passwords && (m_passwords->IsVisible() || m_passwords->WasJustHidden());
                HideAllOverlays();
                if (!toggleOff && m_passwords) {
                    std::wstring host = m_isStartPage ? L"" : m_core.FormatHost(m_currentUrl);
                    m_passwords->Show(RailWidth(), host, LoadSavedCredentials(), m_useOsAutofill);
                }
                break;
            }
            case RailAction::Shield: {
                bool toggleOff = m_shield && (m_shield->IsVisible() || m_shield->WasJustHidden());
                HideAllOverlays();
                if (!toggleOff && m_shield) {
                    std::wstring host = m_isStartPage ? L"" : m_core.FormatHost(m_currentUrl);
                    bool paused = !host.empty() && m_core.AdblockIsSitePaused(host);
                    m_shield->Show(RailWidth(), host, paused, m_youtubeAdblockEnabled, m_antiAdblockStealthEnabled, m_skipTimersEnabled, m_blockedOnPage, m_core.AdblockRuleCount(), m_updatingFilters, m_isStartPage ? L"" : m_currentUrl);
                }
                break;
            }
            case RailAction::HistoryDevices: {
                bool toggleOff = m_history && (m_history->IsVisible() || m_history->WasJustHidden());
                HideAllOverlays();
                if (!toggleOff && m_history) {
                    m_history->Show(RailWidth(), LoadHistoryEntries(60), m_core.SyncGetPeers(), m_lanSyncEnabled);
                }
                break;
            }
            case RailAction::Settings: {
                bool toggleOff = m_settings && (m_settings->IsVisible() || m_settings->WasJustHidden());
                HideAllOverlays();
                if (!toggleOff && m_settings) {
                    m_settings->Show(
                        RailWidth(),
                        GetDevicePresetName(m_devicePresetIndex),
                        GetBrowserPresetName(m_browserPresetIndex),
                        m_mobileSiteMode,
                        m_agentBridgeEnabled,
                        m_sidebarOnRight,
                        m_alwaysFocusEnabled,
                        m_globalSpotlightEnabled,
                        m_adaptiveSiteSearchEnabled,
                        GetInstalledBuildLabel()
                    );
                }
                break;
            }
            default:
                break;
        }
    }

    void EnsureRailBuffer(HDC screenDc, int w, int h) {
        if (m_railBufferDc && m_bufW == w && m_bufH == h) return;
        if (m_railBufferBmp) { DeleteObject(m_railBufferBmp); m_railBufferBmp = nullptr; }
        if (!m_railBufferDc) {
            m_railBufferDc = CreateCompatibleDC(screenDc);
        }
        m_railBufferBmp = CreateCompatibleBitmap(screenDc, w, h);
        SelectObject(m_railBufferDc, m_railBufferBmp);
        m_bufW = w;
        m_bufH = h;
    }

    void Paint(HDC hdc) {
        RECT rc{};
        GetClientRect(m_hwnd, &rc);
        int w = rc.right - rc.left;
        int h = rc.bottom - rc.top;
        if (w <= 0 || h <= 0) return;

        int railW = RailWidth();
        if (railW > 0) {
            ComputeRailLayout(h);
            int stripW = railW + 1;
            EnsureRailBuffer(hdc, stripW, h);

            HDC mem = m_railBufferDc;
            int offX = m_sidebarOnRight ? 1 : 0;
            RECT bgRc{ offX, 0, offX + railW, h };
            FillRect(mem, &bgRc, m_railBgBrush);

            RECT divRc = m_sidebarOnRight ? RECT{ 0, 0, 1, h } : RECT{ railW, 0, railW + 1, h };
            FillRect(mem, &divRc, m_divBrush);
            if (m_isLoading && h > 40) {
                int barH = (std::max)(Scale(54), h / 4);
                int travel = h + barH;
                int barTop = static_cast<int>(m_loadingPhase * static_cast<float>(travel)) - barH;
                int x0 = m_sidebarOnRight ? 0 : (railW - Scale(2));
                int x1 = m_sidebarOnRight ? Scale(2) : (railW + 1);
                RECT glowRc{ x0, (std::max)(0, barTop), x1, (std::min)(h, barTop + barH) };
                if (glowRc.bottom > glowRc.top) {
                    FillSmoothRoundRect(mem, glowRc, static_cast<float>(Scale(2)), kAccentFg);
                }
            }

            SetBkMode(mem, TRANSPARENT);
            HGDIOBJ oldPen = SelectObject(mem, GetStockObject(NULL_PEN));
            HGDIOBJ oldFont = SelectObject(mem, m_iconFont);

            std::wstring currentHost = m_isStartPage ? L"" : m_core.FormatHost(m_currentUrl);
            bool shieldPaused = !currentHost.empty() && m_core.AdblockIsSitePaused(currentHost);

            int corner = Scale(7);
            for (const auto& item : m_railItems) {
                RECT r = item.rect;
                OffsetRect(&r, offX, 0);
                bool hovered = (item.action == m_hoveredAction);
                bool enabled = true;
                if (item.action == RailAction::Back) enabled = m_canGoBack;
                if (item.action == RailAction::Forward) enabled = m_canGoForward;

                if (item.action == RailAction::Brand) {
                    if (hovered) {
                        HGDIOBJ oldBr = SelectObject(mem, m_hoverBrush);
                        RoundRect(mem, r.left, r.top, r.right, r.bottom, corner, corner);
                        SelectObject(mem, oldBr);
                    }
                    if (m_brandIcon) {
                        int iconSz = Scale(26);
                        int ix = r.left + ((r.right - r.left) - iconSz) / 2;
                        int iy = r.top + ((r.bottom - r.top) - iconSz) / 2;
                        DrawIconEx(mem, ix, iy, m_brandIcon, iconSz, iconSz, 0, nullptr, DI_NORMAL);
                    }
                    continue;
                }

                bool isAddress = (item.action == RailAction::Address);
                if (isAddress) {
                    HGDIOBJ oldBr = SelectObject(mem, hovered ? m_accentHoverBrush : m_accentBrush);
                    RoundRect(mem, r.left, r.top, r.right, r.bottom, corner, corner);
                    SelectObject(mem, oldBr);
                } else if (hovered && enabled) {
                    HGDIOBJ oldBr = SelectObject(mem, m_hoverBrush);
                    RoundRect(mem, r.left, r.top, r.right, r.bottom, corner, corner);
                    SelectObject(mem, oldBr);
                }

                COLORREF fg = kIconNormal;
                if (!enabled) {
                    fg = kIconMuted;
                } else if (isAddress || (item.action == RailAction::Reload && m_isLoading) || (item.action == RailAction::Translate && m_isTranslated) || (item.action == RailAction::Find && m_findBar && m_findBar->IsVisible())) {
                    fg = kAccentFg;
                } else if (item.action == RailAction::Shield) {
                    fg = shieldPaused ? kIconMuted : kAccentFg;
                } else if (item.action == RailAction::Downloads) {
                    fg = (m_downloadManager && m_downloadManager->HasActiveDownloads()) ? kAccentFg : (hovered ? kIconNormal : kIconSubtle);
                } else if (item.action == RailAction::Scripts) {
                    fg = (CountRunningScripts() > 0) ? kAccentFg : (hovered ? kIconNormal : kIconSubtle);
                } else if ((item.action == RailAction::Extensions || item.action == RailAction::Settings || item.action == RailAction::HistoryDevices || item.action == RailAction::Passwords || (item.action == RailAction::Translate && !m_isTranslated)) && !hovered) {
                    fg = kIconSubtle;
                }

                SetTextColor(mem, fg);
                RECT textRc = r;
                DrawTextW(mem, item.glyph, 1, &textRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }

            SelectObject(mem, oldFont);
            SelectObject(mem, oldPen);

            int dstX = m_sidebarOnRight ? (w - stripW) : 0;
            BitBlt(hdc, dstX, 0, stripW, h, mem, 0, 0, SRCCOPY);
        }

        if (!m_controller) {
            RECT webRc = m_sidebarOnRight
                ? RECT{ 0, 0, railW > 0 ? (w - railW - 1) : w, h }
                : RECT{ railW > 0 ? railW + 1 : 0, 0, w, h };
            FillRect(hdc, &webRc, m_blackBrush);
        }
    }

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        BrowserWindow* self = nullptr;
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            self = reinterpret_cast<BrowserWindow*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        } else {
            self = reinterpret_cast<BrowserWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }

        if (self) return self->HandleMessage(hwnd, msg, wParam, lParam);
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        switch (msg) {
            case WM_SIZE:
                if (wParam == SIZE_MINIMIZED) {
                    HideAllOverlays();
                    return 0;
                }
                ResizeWebView();
                if (m_spotlight && m_spotlight->IsVisible()) m_spotlight->Reposition();
                if (m_settings && m_settings->IsVisible()) m_settings->Reposition(RailWidth());
                if (m_shield && m_shield->IsVisible()) m_shield->Reposition(RailWidth());
                if (m_history && m_history->IsVisible()) m_history->Reposition(RailWidth());
                if (m_passwords && m_passwords->IsVisible()) m_passwords->Reposition(RailWidth());
                if (m_scripts && m_scripts->IsVisible()) m_scripts->Reposition(RailWidth());
                if (m_extensions && m_extensions->IsVisible()) m_extensions->Reposition(RailWidth());
                if (m_downloads && m_downloads->IsVisible()) m_downloads->Reposition(RailWidth());
                if (m_translate && m_translate->IsVisible()) m_translate->Reposition(RailWidth());
                if (m_findBar && m_findBar->IsVisible()) m_findBar->Reposition(RailWidth());
                if (m_prompt && m_prompt->IsVisible()) m_prompt->Reposition(RailWidth());
                InvalidateRailOnly();
                return 0;

            case WM_MOVE:
                if (m_spotlight && m_spotlight->IsVisible()) m_spotlight->Reposition();
                if (m_settings && m_settings->IsVisible()) m_settings->Reposition(RailWidth());
                if (m_shield && m_shield->IsVisible()) m_shield->Reposition(RailWidth());
                if (m_history && m_history->IsVisible()) m_history->Reposition(RailWidth());
                if (m_passwords && m_passwords->IsVisible()) m_passwords->Reposition(RailWidth());
                if (m_scripts && m_scripts->IsVisible()) m_scripts->Reposition(RailWidth());
                if (m_extensions && m_extensions->IsVisible()) m_extensions->Reposition(RailWidth());
                if (m_downloads && m_downloads->IsVisible()) m_downloads->Reposition(RailWidth());
                if (m_translate && m_translate->IsVisible()) m_translate->Reposition(RailWidth());
                if (m_findBar && m_findBar->IsVisible()) m_findBar->Reposition(RailWidth());
                if (m_prompt && m_prompt->IsVisible()) m_prompt->Reposition(RailWidth());
                return 0;

            case WM_ACTIVATE:
                if (m_agentBridge) {
                    bool active = (LOWORD(wParam) != WA_INACTIVE);
                    m_agentBridge->UpdateWindowMeta(m_isStartPage ? L"" : m_currentUrl, m_isStartPage ? L"Nanami Browser" : m_currentTitle, active);
                }
                break;

            case WM_DPICHANGED: {
                m_dpi = HIWORD(wParam);
                RebuildPaintResources();
                auto* suggested = reinterpret_cast<RECT*>(lParam);
                SetWindowPos(
                    hwnd, nullptr,
                    suggested->left, suggested->top,
                    suggested->right - suggested->left, suggested->bottom - suggested->top,
                    SWP_NOZORDER | SWP_NOACTIVATE
                );
                ResizeWebView();
                if (m_spotlight && m_spotlight->IsVisible()) m_spotlight->Reposition();
                if (m_settings && m_settings->IsVisible()) m_settings->Reposition(RailWidth());
                if (m_shield && m_shield->IsVisible()) m_shield->Reposition(RailWidth());
                if (m_history && m_history->IsVisible()) m_history->Reposition(RailWidth());
                if (m_passwords && m_passwords->IsVisible()) m_passwords->Reposition(RailWidth());
                if (m_scripts && m_scripts->IsVisible()) m_scripts->Reposition(RailWidth());
                if (m_extensions && m_extensions->IsVisible()) m_extensions->Reposition(RailWidth());
                if (m_downloads && m_downloads->IsVisible()) m_downloads->Reposition(RailWidth());
                if (m_translate && m_translate->IsVisible()) m_translate->Reposition(RailWidth());
                if (m_findBar && m_findBar->IsVisible()) m_findBar->Reposition(RailWidth());
                if (m_prompt && m_prompt->IsVisible()) m_prompt->Reposition(RailWidth());
                InvalidateRailOnly();
                return 0;
            }

            case WM_MOUSEMOVE: {
                int x = static_cast<short>(LOWORD(lParam));
                int y = static_cast<short>(HIWORD(lParam));
                RailAction hit = HitTestRail(x, y);
                if (hit != m_hoveredAction) {
                    m_hoveredAction = hit;
                    UpdateTooltip(hit);
                    InvalidateRailOnly();
                }
                if (!m_trackingMouse) {
                    TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd, 0 };
                    TrackMouseEvent(&tme);
                    m_trackingMouse = true;
                }
                return 0;
            }

            case WM_MOUSELEAVE:
                m_trackingMouse = false;
                if (m_hoveredAction != RailAction::None) {
                    m_hoveredAction = RailAction::None;
                    UpdateTooltip(RailAction::None);
                    InvalidateRailOnly();
                }
                return 0;

            case WM_LBUTTONDOWN: {
                HideAllOverlays();
                int x = static_cast<short>(LOWORD(lParam));
                int y = static_cast<short>(HIWORD(lParam));
                RailAction hit = HitTestRail(x, y);
                m_longPressFired = false;
                m_longPressAction = RailAction::None;
                if ((hit == RailAction::Back && m_canGoBack) || (hit == RailAction::Forward && m_canGoForward)) {
                    m_longPressAction = hit;
                    m_longPressY = y;
                    SetTimer(hwnd, kNavLongPressTimerId, 400, nullptr);
                }
                return 0;
            }

            case WM_TIMER: {
                if (wParam == kWinNotifCleanupTimerId) {
                    KillTimer(hwnd, kWinNotifCleanupTimerId);
                    ClearWindowsNotificationTray();
                    return 0;
                }
                if (wParam == kNavLongPressTimerId) {
                    KillTimer(hwnd, kNavLongPressTimerId);
                    if (m_longPressAction == RailAction::Back || m_longPressAction == RailAction::Forward) {
                        bool forward = (m_longPressAction == RailAction::Forward);
                        m_longPressFired = true;
                        m_longPressAction = RailAction::None;
                        ShowNavHistoryPopup(forward, m_longPressY);
                    }
                    return 0;
                }
                if (wParam == kLoadingAnimTimerId) {
                    if (!m_isLoading) {
                        KillTimer(hwnd, kLoadingAnimTimerId);
                    } else {
                        m_loadingPhase += 0.032f;
                        if (m_loadingPhase >= 1.0f) m_loadingPhase -= 1.0f;
                        InvalidateRailOnly();
                    }
                    return 0;
                }
                break;
            }

            case WM_LBUTTONUP: {
                KillTimer(hwnd, kNavLongPressTimerId);
                m_longPressAction = RailAction::None;
                if (m_longPressFired) {
                    m_longPressFired = false;
                    return 0;
                }
                int x = static_cast<short>(LOWORD(lParam));
                int y = static_cast<short>(HIWORD(lParam));
                RailAction hit = HitTestRail(x, y);
                if (hit != RailAction::None) {
                    TriggerRailAction(hit);
                }
                return 0;
            }

            case WM_RBUTTONUP: {
                int x = static_cast<short>(LOWORD(lParam));
                int y = static_cast<short>(HIWORD(lParam));
                RailAction hit = HitTestRail(x, y);
                if (hit == RailAction::Back && m_canGoBack) {
                    ShowNavHistoryPopup(false, y);
                    return 0;
                }
                if (hit == RailAction::Forward && m_canGoForward) {
                    ShowNavHistoryPopup(true, y);
                    return 0;
                }
                return 0;
            }

            case WM_CHAR: {
                if (m_isStartPage && wParam >= 32) {
                    bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
                    bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
                    if (!ctrl && !alt) {
                        OpenSpotlightWithTyped(std::wstring(1, static_cast<wchar_t>(wParam)));
                        return 0;
                    }
                }
                break;
            }

            case WM_KEYDOWN: {
                bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
                bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
                bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
                if (ctrl && !alt && !shift && wParam == 'V' && m_isStartPage) {
                    OpenSpotlightWithTyped(ReadClipboardText());
                    return 0;
                }
                if (ctrl && !alt && !shift && (wParam == 'K' || wParam == VK_SPACE)) {
                    OpenSpotlight();
                    return 0;
                }
                if (ctrl && !alt && !shift && wParam == 'F') {
                    OpenFindBar();
                    return 0;
                }
                if ((wParam == VK_F3 || (ctrl && !alt && wParam == 'G')) && m_findBar && m_findBar->IsVisible()) {
                    StepFindInPage(!shift);
                    return 0;
                }
                if (ctrl && !alt && !shift && wParam == 'N') {
                    SpawnNewBrowserWindow(L"");
                    return 0;
                }
                if (ctrl && !alt && !shift && wParam == 'H') {
                    TriggerRailAction(RailAction::HistoryDevices);
                    return 0;
                }
                if (ctrl && !alt && !shift && wParam == 'J') {
                    TriggerRailAction(RailAction::Downloads);
                    return 0;
                }
                if (ctrl && !alt && !shift && wParam == 'W') {
                    PostMessageW(hwnd, WM_CLOSE, 0, 0);
                    return 0;
                }
                if ((ctrl && !alt && !shift && wParam == 'R') || wParam == VK_F5) {
                    ReloadOrStop();
                    return 0;
                }
                if (alt && !ctrl && !shift && wParam == VK_LEFT) {
                    GoBack();
                    return 0;
                }
                if (alt && !ctrl && !shift && wParam == VK_RIGHT) {
                    GoForward();
                    return 0;
                }
                if (wParam == VK_F11) {
                    ToggleHideRail();
                    return 0;
                }
                break;
            }

            case WM_APP_OPEN_SPOTLIGHT:
                if (wParam == 1 && m_spotlight && m_spotlight->IsVisible()) {
                    m_spotlight->Hide();
                    FocusWebView();
                } else {
                    OpenSpotlight();
                }
                return 0;

            case WM_APP_OPEN_FIND:
                OpenFindBar();
                return 0;

            case WM_APP_SPAWN_WINDOW:
                SpawnNewBrowserWindow(L"");
                return 0;

            case WM_APP_FILTERS_READY: {
                m_updatingFilters = false;
                if (m_shield && m_shield->IsVisible()) {
                    std::wstring host = m_isStartPage ? L"" : m_core.FormatHost(m_currentUrl);
                    m_shield->UpdateState(host, !host.empty() && m_core.AdblockIsSitePaused(host), m_youtubeAdblockEnabled, m_antiAdblockStealthEnabled, m_skipTimersEnabled, m_blockedOnPage, m_core.AdblockRuleCount(), false);
                }
                return 0;
            }

            case WM_APP_TRANSLATE_RESULT: {
                auto* res = reinterpret_cast<TranslateBatchResult*>(lParam);
                if (res) {
                    if (m_webview && m_isTranslated && res->generation == m_translateGen && !res->translated.empty()) {
                        std::wstring js = L"if (window.__nanamiApplyTr) window.__nanamiApplyTr(" +
                            std::to_wstring(res->batchId) + L", '" + EscapeJsString(res->translated) + L"');";
                        m_webview->ExecuteScript(js.c_str(), nullptr);
                    }
                    delete res;
                }
                return 0;
            }

            case WM_APP_AGENT_CMD: {
                auto* heapPtr = reinterpret_cast<std::shared_ptr<AgentBridgeCommand>*>(lParam);
                if (heapPtr) {
                    auto cmd = *heapPtr;
                    delete heapPtr;
                    ExecuteAgentCommand(std::move(cmd));
                }
                return 0;
            }

            case WM_APP_UPDATE_READY: {
                auto* res = reinterpret_cast<UpdateCheckResult*>(lParam);
                if (res) {
                    if (m_prompt) {
                        if (!res->ok) {
                            ShowWindowsNotification(
                                res->isRotator ? L"Rotator check failed" : L"Stable check failed",
                                res->isRotator ? L"Could not reach rotator releases." : L"No stable release published yet or GitHub unreachable."
                            );
                            FocusWebView();
                        } else if (res->available) {
                            std::wstring url = res->downloadUrl;
                            std::wstring label = res->remoteLabel;
                            std::wstring curLbl = GetInstalledBuildLabel();
                            bool curIsRot = curLbl.size() >= 7 && _wcsnicmp(curLbl.c_str(), L"Rotator", 7) == 0;
                            std::wstring title = res->isRotator
                                ? (!curIsRot ? L"Install latest rotator?" : L"Rotator update available")
                                : (curIsRot ? L"Install latest stable release?" : L"Stable update available");
                            std::wstring body = label + L" is ready. Installs in-place without closing your windows.";
                            m_prompt->Show(
                                RailWidth(),
                                title,
                                body,
                                L"Update in-place",
                                L"Later",
                                [this, url, label](bool accepted) {
                                    if (accepted) {
                                        HWND targetHwnd = m_hwnd;
                                        std::thread([targetHwnd, url, label]() {
                                            bool ok = StageWindowsUpdateInPlace(url);
                                            if (IsWindow(targetHwnd)) {
                                                auto* sr = new UpdateStageResult{ ok, label };
                                                PostMessageW(targetHwnd, WM_APP_UPDATE_STAGED, 0, reinterpret_cast<LPARAM>(sr));
                                            }
                                        }).detach();
                                    }
                                    FocusWebView();
                                }
                            );
                        } else {
                            ShowWindowsNotification(
                                L"Up to date",
                                L"You are running the latest " + std::wstring(res->isRotator ? L"rotator" : L"stable") + L" build (" + GetInstalledBuildLabel() + L")."
                            );
                            FocusWebView();
                        }
                    }
                    delete res;
                }
                return 0;
            }

            case WM_APP_UPDATE_STAGED: {
                auto* sr = reinterpret_cast<UpdateStageResult*>(lParam);
                if (sr) {
                    if (sr->ok && LoadGlobalSpotlightEnabled()) {
                        StopSpotlightDaemon();
                        std::thread([]() {
                            for (int i = 0; i < 20; ++i) {
                                HANDLE h = OpenMutexW(SYNCHRONIZE, FALSE, kSpotlightDaemonMutexName);
                                if (!h) break;
                                CloseHandle(h);
                                Sleep(100);
                            }
                            EnsureSpotlightDaemonRunning();
                        }).detach();
                    }
                    if (sr->ok && m_downloadManager && !m_downloadManager->HasActiveDownloads()) {
                        HWND hDlDaemon = FindWindowW(nanami_dl_ipc::kDownloadDaemonClassName, nullptr);
                        if (hDlDaemon) PostMessageW(hDlDaemon, WM_CLOSE, 0, 0);
                    }
                    if (m_prompt) {
                        if (sr->ok) {
                            m_prompt->Show(
                                RailWidth(),
                                L"Update installed in-place",
                                sr->label + L" is ready! New windows use it immediately, or relaunch this window now (your page will reopen).",
                                L"Keep browsing",
                                L"Relaunch now",
                                [this](bool keepBrowsing) {
                                    if (!keepBrowsing) {
                                        SpawnNewBrowserWindow(m_isStartPage ? L"" : m_currentUrl);
                                        PostMessageW(m_hwnd, WM_CLOSE, 0, 0);
                                    } else {
                                        FocusWebView();
                                    }
                                }
                            );
                        } else {
                            ShowWindowsNotification(
                                L"Update failed",
                                L"Could not download or stage " + sr->label + L". Please try again."
                            );
                            FocusWebView();
                        }
                    }
                    delete sr;
                }
                return 0;
            }

            case WM_APP_HIRES_ICON: {
                auto* payload = reinterpret_cast<HiResIconPayload*>(lParam);
                if (payload) {
                    if (!m_isStartPage && !m_isShowingErrorPage && m_currentUrl == payload->pageUrl && m_wicFactory && !payload->bytes.empty()) {
                        IStream* memStream = SHCreateMemStream(
                            reinterpret_cast<const BYTE*>(payload->bytes.data()),
                            static_cast<UINT>(payload->bytes.size())
                        );
                        if (memStream) {
                            IWICBitmapDecoder* decoder = nullptr;
                            IWICBitmapFrameDecode* frame = nullptr;
                            if (SUCCEEDED(m_wicFactory->CreateDecoderFromStream(
                                    memStream, nullptr, WICDecodeMetadataCacheOnDemand, &decoder)) &&
                                decoder &&
                                SUCCEEDED(decoder->GetFrame(0, &frame)) &&
                                frame) {
                                UINT fw = 0, fh = 0;
                                frame->GetSize(&fw, &fh);
                                if (fw >= 32 && fh >= 32) {
                                    ApplyWicFrameAsWindowIcon(frame);
                                }
                            }
                            if (frame) frame->Release();
                            if (decoder) decoder->Release();
                            memStream->Release();
                        }
                    }
                    delete payload;
                }
                return 0;
            }

            case WM_APP_DOWNLOADS_CHANGED: {
                if (m_downloads && m_downloads->IsVisible()) {
                    m_downloads->RefreshLive();
                }
                InvalidateRailOnly();
                return 0;
            }

            case WM_APP_ASK_DOWNLOAD_SAVE: {
                std::unique_ptr<PendingSaveAsDownload> req(reinterpret_cast<PendingSaveAsDownload*>(lParam));
                if (!req || !m_downloadManager) return 0;
                std::wstring chosenPath;
                bool picked = PromptSaveDownloadFilePath(
                    m_hwnd,
                    m_downloadManager->GetDownloadsFolder(),
                    req->suggestedName,
                    chosenPath
                );
                if (req->isExternalWebView) {
                    if (picked && req->args && req->op) {
                        AttachExternalWebViewDownload(
                            req->args, req->op, req->url, req->suggestedName,
                            req->totalBytes, req->sourcePage, 0, chosenPath
                        );
                    } else if (req->args) {
                        m_lastDownloadCancelTick = GetTickCount64();
                        req->args->put_Cancel(TRUE);
                    }
                    req->CompleteDeferralOnce();
                } else if (picked) {
                    m_downloadManager->StartDownload(
                        req->url, req->suggestedName, req->ua, req->cookieHdr, req->sourcePage, chosenPath
                    );
                    if (m_downloads && !m_downloads->IsVisible()) {
                        HideAllOverlays();
                        ShowDownloadsPanelSynced();
                    } else if (m_downloads) {
                        m_downloads->RefreshLive();
                    }
                }
                return 0;
            }

            case WM_APP_EXT_DOWNLOAD_DONE: {
                auto* payload = reinterpret_cast<ExtDownloadPayload*>(lParam);
                m_extInstallBusy = false;
                if (payload) {
                    if (payload->ok) {
                        InstallExtensionFromFolder(payload->folderPath, false, payload->storeId);
                    } else {
                        std::wstring err = payload->error.empty() ? L"Chrome Web Store download failed." : payload->error;
                        if (m_extensions) m_extensions->SetStatus(err, true, false);
                        NotifyWebStoreHelperStatus(payload->storeId, L"error", err);
                    }
                    delete payload;
                }
                return 0;
            }

            case WM_CLOSE:
                if (!m_isFullscreen) SaveWindowState(hwnd);
                DestroyWindow(hwnd);
                return 0;

            case WM_EXITSIZEMOVE:
                if (!m_isFullscreen) SaveWindowState(hwnd);
                return 0;

            case WM_ERASEBKGND:
                return 1;

            case WM_PAINT: {
                PAINTSTRUCT ps{};
                HDC hdc = BeginPaint(hwnd, &ps);
                Paint(hdc);
                EndPaint(hwnd, &ps);
                return 0;
            }

            case WM_DESTROY:
                ClearWindowsNotificationTray();
                if (!m_isFullscreen) SaveWindowState(hwnd);
                if (m_downloadManager) m_downloadManager->NotifyOwnerClosing(GetCurrentProcessId());
                if (m_agentBridge) m_agentBridge->Stop();
                if (m_prompt) m_prompt->DismissCancel();
                PostQuitMessage(0);
                return 0;
        }
        if (msg != 0 && msg == nanami_dl_ipc::GetDownloadsBroadcastMessage()) {
            if (m_downloadManager) m_downloadManager->RequestRemoteRefresh();
            return 0;
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    void ClearWindowsNotificationTray() {
        if (!m_winNotifTrayActive || !m_hwnd) return;
        NOTIFYICONDATAW nid{};
        nid.cbSize = sizeof(nid);
        nid.hWnd = m_hwnd;
        nid.uID = kWinNotifTrayId;
        Shell_NotifyIconW(NIM_DELETE, &nid);
        m_winNotifTrayActive = false;
    }

    void ShowWindowsNotification(const std::wstring& title, const std::wstring& body) {
        if (!m_hwnd) return;
        NOTIFYICONDATAW nid{};
        nid.cbSize = sizeof(nid);
        nid.hWnd = m_hwnd;
        nid.uID = kWinNotifTrayId;
        nid.uFlags = NIF_ICON | NIF_TIP | NIF_INFO;
        nid.hIcon = m_defaultSmallIcon ? m_defaultSmallIcon : LoadIconW(nullptr, IDI_APPLICATION);
        nid.hBalloonIcon = m_defaultBigIcon ? m_defaultBigIcon : nid.hIcon;
        nid.dwInfoFlags = NIIF_USER | NIIF_LARGE_ICON;
        wcsncpy_s(nid.szTip, L"Nanami Browser", _TRUNCATE);
        wcsncpy_s(nid.szInfoTitle, title.c_str(), _TRUNCATE);
        wcsncpy_s(nid.szInfo, body.c_str(), _TRUNCATE);
        if (m_winNotifTrayActive) {
            Shell_NotifyIconW(NIM_MODIFY, &nid);
        } else {
            m_winNotifTrayActive = (Shell_NotifyIconW(NIM_ADD, &nid) != FALSE);
        }
        if (m_winNotifTrayActive) {
            SetTimer(m_hwnd, kWinNotifCleanupTimerId, 10000, nullptr);
        }
    }

    HINSTANCE m_hInstance = nullptr;
    bool m_winNotifTrayActive = false;
    HWND m_hwnd = nullptr;
    HWND m_tooltip = nullptr;
    UINT m_dpi = 96;
    UINT m_resDpi = 0;

    HDC m_railBufferDc = nullptr;
    HBITMAP m_railBufferBmp = nullptr;
    int m_bufW = 0;
    int m_bufH = 0;
    HFONT m_iconFont = nullptr;
    HICON m_brandIcon = nullptr;
    HICON m_defaultBigIcon = nullptr;
    HICON m_defaultSmallIcon = nullptr;
    HICON m_dynamicBigIcon = nullptr;
    HICON m_dynamicSmallIcon = nullptr;
    IWICImagingFactory* m_wicFactory = nullptr;

    HBRUSH m_railBgBrush = nullptr;
    HBRUSH m_divBrush = nullptr;
    HBRUSH m_hoverBrush = nullptr;
    HBRUSH m_accentBrush = nullptr;
    HBRUSH m_accentHoverBrush = nullptr;
    HBRUSH m_blackBrush = nullptr;

    std::shared_ptr<CoreBridge> m_corePtr = std::make_shared<CoreBridge>();
    CoreBridge& m_core{ *m_corePtr };
    std::unique_ptr<SpotlightWindow> m_spotlight;
    std::unique_ptr<SettingsPanel> m_settings;
    std::unique_ptr<ShieldPanel> m_shield;
    std::unique_ptr<HistoryPanel> m_history;
    std::unique_ptr<PasswordPanel> m_passwords;
    std::vector<SavedCredential> m_pageAutofillCreds;
    std::unique_ptr<ScriptsPanel> m_scripts;
    std::unique_ptr<ExtensionsPanel> m_extensions;
    std::vector<ExtensionEntry> m_cachedExtensions;
    bool m_extInstallBusy = false;
    std::unique_ptr<DownloadManager> m_downloadManager;
    std::unique_ptr<DownloadsPanel> m_downloads;
    int m_recaptureDownloadId = 0;
    std::wstring m_recaptureFilename;
    std::unique_ptr<TranslatePanel> m_translate;
    std::unique_ptr<FindBar> m_findBar;
    std::unique_ptr<PromptCard> m_prompt;
    std::unique_ptr<ContextMenuPopup> m_contextMenu;
    std::unique_ptr<NavHistoryPopup> m_navHistoryPopup;

    struct SessionNavEntry {
        std::wstring url;
        std::wstring title;
    };
    std::vector<SessionNavEntry> m_sessionHistory;
    int m_sessionIndex = -1;
    int m_pendingJumpIndex = -1;
    RailAction m_longPressAction = RailAction::None;
    int m_longPressY = 0;
    bool m_longPressFired = false;
    std::unique_ptr<AgentBridge> m_agentBridge;
    std::vector<UserScriptEntry> m_cachedScripts;

    ICoreWebView2Environment* m_env = nullptr;
    ICoreWebView2Controller* m_controller = nullptr;
    ICoreWebView2* m_webview = nullptr;
    ICoreWebView2_2* m_webview2 = nullptr;
    ICoreWebView2_4* m_webview4 = nullptr;
    ICoreWebView2_11* m_webview11 = nullptr;
    ICoreWebView2_15* m_webview15 = nullptr;
    ICoreWebView2_18* m_webview18 = nullptr;
    ICoreWebView2DevToolsProtocolEventReceiver* m_fetchPausedReceiver = nullptr;

    std::wstring m_initialUrl;
    std::wstring m_currentUrl;
    std::wstring m_currentTitle;
    std::wstring m_lastFailedUrl;
    UINT64 m_activeNavId = 0;
    ULONGLONG m_lastDownloadCancelTick = 0;
    ULONGLONG m_lastExternalUriTick = 0;
    int m_devicePresetIndex = 0;
    int m_browserPresetIndex = 0;
    int m_blockedOnPage = 0;
    bool m_lanSyncEnabled = true;
    bool m_mobileSiteMode = false;
    bool m_agentBridgeEnabled = true;
    bool m_updatingFilters = false;
    bool m_isTranslated = false;
    uint64_t m_translateGen = 0;
    bool m_youtubeAdblockEnabled = true;
    bool m_antiAdblockStealthEnabled = true;
    bool m_skipTimersEnabled = false;
    bool m_alwaysFocusEnabled = false;
    bool m_globalSpotlightEnabled = false;
    bool m_adaptiveSiteSearchEnabled = true;
    SiteSearchContext m_detectedSiteSearch;
    std::set<std::wstring> m_notNowSearchPromptHosts;
    bool m_showingSearchLearnPrompt = false;
    std::wstring m_searchLearnPromptHost;
    std::wstring m_stealthFlagsInitScriptId;
    uint64_t m_stealthFlagsGen = 0;
    bool m_sidebarOnRight = false;
    bool m_useOsAutofill = false;
    std::vector<ElementModEntry> m_cachedElementMods;
    NativeSpellChecker m_spellChecker;
    std::wstring m_autofillInitScriptId;
    uint64_t m_autofillScriptGen = 0;
    std::wstring m_translateTargetLang = L"en";
    bool m_isShowingErrorPage = false;
    bool m_isStartPage = true;
    bool m_isLoading = false;
    float m_loadingPhase = 0.0f;
    bool m_canGoBack = false;
    bool m_canGoForward = false;
    bool m_hideRail = false;
    bool m_isFullscreen = false;
    bool m_preFsHideRail = false;
    DWORD m_preFsStyle = WS_OVERLAPPEDWINDOW;
    WINDOWPLACEMENT m_preFsPlacement{};
    bool m_trackingMouse = false;
    RailAction m_hoveredAction = RailAction::None;
    std::vector<RailItem> m_railItems;
};

void SpawnNanamiProcess(const std::wstring& args) {
    wchar_t exePath[MAX_PATH]{};
    DWORD len = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) return;
    std::wstring cmd = std::wstring(L"\"") + exePath + L"\"";
    if (!args.empty()) cmd += L" " + args;
    std::vector<wchar_t> cmdBuf(cmd.begin(), cmd.end());
    cmdBuf.push_back(L'\0');
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(exePath, cmdBuf.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
}

void EnsureSpotlightDaemonRunning() {
    HANDLE hExisting = OpenMutexW(SYNCHRONIZE, FALSE, kSpotlightDaemonMutexName);
    if (hExisting) {
        CloseHandle(hExisting);
        return;
    }
    SpawnNanamiProcess(L"--spotlight-daemon");
}

void StopSpotlightDaemon() {
    HWND hDaemon = FindWindowW(kSpotlightDaemonClassName, nullptr);
    if (hDaemon) {
        PostMessageW(hDaemon, WM_CLOSE, 0, 0);
    }
}

struct SpotlightDaemonState {
    HWND hwnd = nullptr;
    NOTIFYICONDATAW nid{};
    bool trayAdded = false;
    CoreBridge core;
    std::unique_ptr<SpotlightWindow> spotlight;

    void RefreshSearchEngine() {
        SearchEngineEntry active = GetActiveSearchEngine();
        core.SetSearchEngine(active.name, active.urlTemplate);
    }

    void TriggerGlobalSpotlight() {
        HWND fg = GetForegroundWindow();
        if (fg) {
            HWND cur = fg;
            for (int depth = 0; cur && depth < 6; ++depth) {
                wchar_t cls[64]{};
                if (GetClassNameW(cur, cls, 64) > 0 && wcscmp(cls, kMainClassName) == 0) {
                    PostMessageW(cur, WM_APP_OPEN_SPOTLIGHT, (cur != fg) ? 1 : 0, 0);
                    return;
                }
                cur = GetWindow(cur, GW_OWNER);
            }
        }
        if (!spotlight) return;
        if (spotlight->IsVisible()) {
            spotlight->Hide();
        } else {
            RefreshSearchEngine();
            spotlight->Show(L"", true, L"");
        }
    }
};

LRESULT CALLBACK SpotlightDaemonWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    SpotlightDaemonState* st = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        st = reinterpret_cast<SpotlightDaemonState*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
    } else {
        st = reinterpret_cast<SpotlightDaemonState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }

    if (!st) return DefWindowProcW(hwnd, msg, wParam, lParam);

    switch (msg) {
        case WM_HOTKEY:
            if (wParam == kGlobalSpotlightHotkeyId) {
                st->TriggerGlobalSpotlight();
            }
            return 0;

        case WM_APP_TRAY_ICON:
            if (lParam == WM_LBUTTONUP) {
                st->TriggerGlobalSpotlight();
            } else if (lParam == WM_RBUTTONUP || lParam == WM_CONTEXTMENU) {
                POINT pt{};
                GetCursorPos(&pt);
                HMENU menu = CreatePopupMenu();
                if (menu) {
                    AppendMenuW(menu, MF_STRING, kTrayCmdOpenSpotlight, L"Open Spotlight (Ctrl+Space)");
                    AppendMenuW(menu, MF_STRING, kTrayCmdNewWindow, L"New Nanami Window");
                    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
                    AppendMenuW(menu, MF_STRING, kTrayCmdQuit, L"Quit Spotlight");
                    SetForegroundWindow(hwnd);
                    UINT cmd = TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_RETURNCMD, pt.x, pt.y, 0, hwnd, nullptr);
                    DestroyMenu(menu);
                    if (cmd == kTrayCmdOpenSpotlight) {
                        st->TriggerGlobalSpotlight();
                    } else if (cmd == kTrayCmdNewWindow) {
                        SpawnNanamiProcess(L"");
                    } else if (cmd == kTrayCmdQuit) {
                        PostMessageW(hwnd, WM_CLOSE, 0, 0);
                    }
                }
            }
            return 0;

        case WM_QUERYENDSESSION:
            return TRUE;

        case WM_ENDSESSION:
            if (wParam) PostMessageW(hwnd, WM_CLOSE, 0, 0);
            return 0;

        case WM_CLOSE:
            UnregisterHotKey(hwnd, kGlobalSpotlightHotkeyId);
            if (st->trayAdded) {
                Shell_NotifyIconW(NIM_DELETE, &st->nid);
                st->trayAdded = false;
            }
            DestroyWindow(hwnd);
            return 0;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int RunSpotlightDaemon(HINSTANCE hInstance) {
    HANDLE hMutex = CreateMutexW(nullptr, TRUE, kSpotlightDaemonMutexName);
    if (!hMutex || GetLastError() == ERROR_ALREADY_EXISTS) {
        if (hMutex) CloseHandle(hMutex);
        return 0;
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = SpotlightDaemonWndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = kSpotlightDaemonClassName;
    RegisterClassExW(&wc);

    SpotlightDaemonState state;
    state.RefreshSearchEngine();

    state.hwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW,
        kSpotlightDaemonClassName,
        L"Nanami Spotlight",
        WS_POPUP,
        0, 0, 0, 0,
        nullptr, nullptr, hInstance, &state
    );
    if (!state.hwnd) {
        ReleaseMutex(hMutex);
        CloseHandle(hMutex);
        return 1;
    }

    state.spotlight = std::make_unique<SpotlightWindow>(
        state.core,
        [&state](const std::wstring& rawInput, bool /*openInNewWindow*/) {
            if (rawInput.empty()) return;
            state.RefreshSearchEngine();
            ResolvedNav nav = state.core.ResolveInput(rawInput);
            if (!nav.url.empty()) {
                SpawnNanamiProcess(L"\"" + nav.url + L"\"");
            }
        },
        []() {}
    );
    state.spotlight->Create(hInstance, state.hwnd);
    state.spotlight->SetStandaloneMode(true);

    RegisterHotKey(state.hwnd, kGlobalSpotlightHotkeyId, MOD_CONTROL | MOD_NOREPEAT, VK_SPACE);

    state.nid.cbSize = sizeof(state.nid);
    state.nid.hWnd = state.hwnd;
    state.nid.uID = 1;
    state.nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    state.nid.uCallbackMessage = WM_APP_TRAY_ICON;
    state.nid.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_APP_ICON));
    wcscpy_s(state.nid.szTip, L"Nanami Spotlight (Ctrl+Space)");
    state.trayAdded = Shell_NotifyIconW(NIM_ADD, &state.nid) != FALSE;

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    state.spotlight.reset();
    ReleaseMutex(hMutex);
    CloseHandle(hMutex);
    return static_cast<int>(msg.wParam);
}

struct DownloadDaemonState {
    HWND hwnd = nullptr;
    HINSTANCE hInstance = nullptr;
    NOTIFYICONDATAW nid{};
    bool trayAdded = false;
    int idleTicks = 0;
    ULONGLONG lastBalloonTick = 0;
    CoreBridge core;
    std::unique_ptr<DownloadManager> manager;

    void UpdateBackgroundTray(bool show, const std::wstring& tip) {
        if (!hwnd) return;
        if (show) {
            nid.cbSize = sizeof(nid);
            nid.hWnd = hwnd;
            nid.uID = 2;
            nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
            nid.uCallbackMessage = WM_APP_DL_TRAY_ICON;
            nid.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_APP_ICON));
            wcsncpy_s(nid.szTip, tip.c_str(), _TRUNCATE);
            if (trayAdded) {
                Shell_NotifyIconW(NIM_MODIFY, &nid);
            } else {
                trayAdded = Shell_NotifyIconW(NIM_ADD, &nid) != FALSE;
            }
        } else if (trayAdded) {
            Shell_NotifyIconW(NIM_DELETE, &nid);
            trayAdded = false;
        }
    }

    void ShowCompletionBalloon(const std::wstring& filename) {
        if (!hwnd) return;
        if (FindWindowW(kMainClassName, nullptr) != nullptr) return;
        nid.cbSize = sizeof(nid);
        nid.hWnd = hwnd;
        nid.uID = 2;
        nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP | NIF_INFO;
        nid.uCallbackMessage = WM_APP_DL_TRAY_ICON;
        nid.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_APP_ICON));
        nid.hBalloonIcon = nid.hIcon;
        nid.dwInfoFlags = NIIF_USER | NIIF_LARGE_ICON;
        wcsncpy_s(nid.szTip, L"Nanami Downloads", _TRUNCATE);
        wcsncpy_s(nid.szInfoTitle, L"Download complete", _TRUNCATE);
        wcsncpy_s(nid.szInfo, filename.c_str(), _TRUNCATE);
        if (trayAdded) {
            Shell_NotifyIconW(NIM_MODIFY, &nid);
        } else {
            trayAdded = Shell_NotifyIconW(NIM_ADD, &nid) != FALSE;
        }
        lastBalloonTick = GetTickCount64();
    }
};

LRESULT CALLBACK DownloadDaemonWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    DownloadDaemonState* st = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        st = reinterpret_cast<DownloadDaemonState*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
    } else {
        st = reinterpret_cast<DownloadDaemonState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (!st) return DefWindowProcW(hwnd, msg, wParam, lParam);

    switch (msg) {
        case WM_TIMER:
            if (wParam == kDownloadDaemonPollTimerId) {
                bool anyBrowser = (FindWindowW(kMainClassName, nullptr) != nullptr);
                bool hasActive = st->manager && st->manager->HasActiveDownloads();
                if (!anyBrowser && hasActive) {
                    st->idleTicks = 0;
                    int activeCount = 0;
                    if (st->manager) {
                        for (const auto& s : st->manager->GetSnapshots()) {
                            if (s.status == DownloadStatus::Connecting || s.status == DownloadStatus::Downloading || s.isSeeding) {
                                ++activeCount;
                            }
                        }
                    }
                    std::wstring tip = L"Nanami Downloads (" + std::to_wstring((std::max)(1, activeCount)) + L" active in background)";
                    st->UpdateBackgroundTray(true, tip);
                } else if (anyBrowser) {
                    st->idleTicks = 0;
                    st->UpdateBackgroundTray(false, L"");
                } else {
                    bool balloonRecent = (st->lastBalloonTick != 0 && (GetTickCount64() - st->lastBalloonTick) < 10000);
                    if (!balloonRecent) {
                        st->UpdateBackgroundTray(false, L"");
                        if (++st->idleTicks >= 8) {
                            PostMessageW(hwnd, WM_CLOSE, 0, 0);
                        }
                    }
                }
            }
            return 0;

        case WM_APP_DL_DAEMON_DONE: {
            auto* fname = reinterpret_cast<std::wstring*>(lParam);
            if (fname) {
                st->ShowCompletionBalloon(*fname);
                delete fname;
            }
            return 0;
        }

        case WM_APP_DL_TRAY_ICON:
            if (lParam == WM_LBUTTONUP) {
                SpawnNanamiProcess(L"");
            } else if (lParam == WM_RBUTTONUP || lParam == WM_CONTEXTMENU) {
                POINT pt{};
                GetCursorPos(&pt);
                HMENU menu = CreatePopupMenu();
                if (menu) {
                    AppendMenuW(menu, MF_STRING, kDlTrayCmdOpenBrowser, L"Open Nanami Browser");
                    AppendMenuW(menu, MF_STRING, kDlTrayCmdOpenFolder, L"Open Downloads folder");
                    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
                    AppendMenuW(menu, MF_STRING, kDlTrayCmdQuit, L"Pause & stop background downloads");
                    SetForegroundWindow(hwnd);
                    UINT cmd = TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_RETURNCMD, pt.x, pt.y, 0, hwnd, nullptr);
                    DestroyMenu(menu);
                    if (cmd == kDlTrayCmdOpenBrowser) {
                        SpawnNanamiProcess(L"");
                    } else if (cmd == kDlTrayCmdOpenFolder && st->manager) {
                        std::wstring dir = st->manager->GetDownloadsFolder();
                        ShellExecuteW(hwnd, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                    } else if (cmd == kDlTrayCmdQuit) {
                        PostMessageW(hwnd, WM_CLOSE, 0, 0);
                    }
                }
            }
            return 0;

        case WM_QUERYENDSESSION:
            return TRUE;

        case WM_ENDSESSION:
            if (wParam) PostMessageW(hwnd, WM_CLOSE, 0, 0);
            return 0;

        case WM_CLOSE:
            KillTimer(hwnd, kDownloadDaemonPollTimerId);
            st->UpdateBackgroundTray(false, L"");
            DestroyWindow(hwnd);
            return 0;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int RunDownloadDaemon(HINSTANCE hInstance) {
    HANDLE hMutex = CreateMutexW(nullptr, TRUE, nanami_dl_ipc::kDownloadDaemonMutexName);
    if (!hMutex || GetLastError() == ERROR_ALREADY_EXISTS) {
        if (hMutex) CloseHandle(hMutex);
        return 0;
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DownloadDaemonWndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = nanami_dl_ipc::kDownloadDaemonClassName;
    RegisterClassExW(&wc);

    DownloadDaemonState state;
    state.hInstance = hInstance;
    state.hwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW,
        nanami_dl_ipc::kDownloadDaemonClassName,
        L"Nanami Downloads",
        WS_POPUP,
        0, 0, 0, 0,
        nullptr, nullptr, hInstance, &state
    );
    if (!state.hwnd) {
        ReleaseMutex(hMutex);
        CloseHandle(hMutex);
        return 1;
    }

    state.manager = std::make_unique<DownloadManager>([]() {}, /*daemonHost=*/true);
    state.manager->SetCoreBridge(&state.core);
    state.manager->SetCompletionCallback([hwnd = state.hwnd](const std::wstring& filename) {
        if (IsWindow(hwnd)) {
            auto* copy = new std::wstring(filename);
            if (!PostMessageW(hwnd, WM_APP_DL_DAEMON_DONE, 0, reinterpret_cast<LPARAM>(copy))) {
                delete copy;
            }
        }
    });
    state.manager->StartPipeServer();
    SetTimer(state.hwnd, kDownloadDaemonPollTimerId, 2000, nullptr);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (state.manager) {
        state.manager->StopPipeServer();
        state.manager.reset();
    }
    ReleaseMutex(hMutex);
    CloseHandle(hMutex);
    return static_cast<int>(msg.wParam);
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    Gdiplus::GdiplusStartupInput gdipIn;
    ULONG_PTR gdipToken = 0;
    Gdiplus::GdiplusStartup(&gdipToken, &gdipIn, nullptr);

    INITCOMMONCONTROLSEX icc{ sizeof(icc), ICC_STANDARD_CLASSES | ICC_BAR_CLASSES };
    InitCommonControlsEx(&icc);
    LoadNanamiEmbeddedFonts(hInstance);
    CleanupStagedUpdateBackups();

    bool spotlightDaemonMode = false;
    bool downloadDaemonMode = false;
    std::wstring initialUrl;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv) {
        std::vector<std::wstring> positionalArgs;
        for (int i = 1; i < argc; ++i) {
            std::wstring arg(argv[i]);
            if (arg == L"--spotlight-daemon") {
                spotlightDaemonMode = true;
                break;
            }
            if (arg == L"--download-daemon") {
                downloadDaemonMode = true;
                break;
            }
            if (arg == L"--register-default") {
                OpenDefaultAppsSettings(nullptr);
                LocalFree(argv);
                Gdiplus::GdiplusShutdown(gdipToken);
                CoUninitialize();
                return 0;
            }
            if (!arg.empty() && arg.rfind(L"--", 0) != 0) {
                positionalArgs.push_back(std::move(arg));
            }
        }
        LocalFree(argv);

        auto expandExistingLocalFile = [](const std::wstring& candidate) -> std::wstring {
            if (candidate.empty()) return {};
            DWORD attrs = GetFileAttributesW(candidate.c_str());
            if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0) return {};
            DWORD need = GetFullPathNameW(candidate.c_str(), 0, nullptr, nullptr);
            if (need == 0) return candidate;
            std::wstring full(need, L'\0');
            DWORD written = GetFullPathNameW(candidate.c_str(), need, full.data(), nullptr);
            if (written == 0) return candidate;
            full.resize(written);
            return full;
        };

        if (!positionalArgs.empty()) {
            // Handle unquoted multi-word local file paths passed by third-party shell openers
            if (positionalArgs.size() > 1) {
                std::wstring joined;
                for (size_t k = 0; k < positionalArgs.size(); ++k) {
                    if (k > 0) joined += L" ";
                    joined += positionalArgs[k];
                }
                std::wstring expandedJoined = expandExistingLocalFile(joined);
                if (!expandedJoined.empty()) {
                    initialUrl = std::move(expandedJoined);
                }
            }
            if (initialUrl.empty()) {
                std::wstring expandedFirst = expandExistingLocalFile(positionalArgs[0]);
                initialUrl = !expandedFirst.empty() ? std::move(expandedFirst) : positionalArgs[0];
            }
        }
    }

    if (spotlightDaemonMode) {
        int code = RunSpotlightDaemon(hInstance);
        Gdiplus::GdiplusShutdown(gdipToken);
        CoUninitialize();
        return code;
    }
    if (downloadDaemonMode) {
        int code = RunDownloadDaemon(hInstance);
        Gdiplus::GdiplusShutdown(gdipToken);
        CoUninitialize();
        return code;
    }

    RegisterDefaultBrowserHKCU();
    nanami_dl_ipc::EnsureDownloadDaemonProcess();
    if (LoadGlobalSpotlightEnabled()) {
        SetGlobalSpotlightStartupRegistered(true);
        EnsureSpotlightDaemonRunning();
    }

    BrowserWindow app(hInstance, std::move(initialUrl));
    if (!app.Create()) {
        Gdiplus::GdiplusShutdown(gdipToken);
        CoUninitialize();
        return 1;
    }

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    Gdiplus::GdiplusShutdown(gdipToken);
    CoUninitialize();
    return static_cast<int>(msg.wParam);
}
