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

#include <WebView2.h>

#include <algorithm>
#include <atomic>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "agent_bridge.h"
#include "browser_store.h"
#include "context_menu.h"
#include "core_bridge.h"
#include "default_browser.h"
#include "history_panel.h"
#include "password_panel.h"
#include "prompt_card.h"
#include "resource.h"
#include "settings_panel.h"
#include "shield_panel.h"
#include "spotlight.h"
#include "start_page.h"

namespace {

constexpr wchar_t kMainClassName[] = L"NanamiBrowserMainWindow";
constexpr UINT WM_APP_OPEN_SPOTLIGHT = WM_APP + 1;
constexpr UINT WM_APP_SPAWN_WINDOW = WM_APP + 2;
constexpr UINT WM_APP_FILTERS_READY = WM_APP + 3;
constexpr UINT WM_APP_TRANSLATE_RESULT = WM_APP + 4;
constexpr UINT WM_APP_AGENT_CMD = WM_APP + 5;

struct TranslateBatchResult {
    int batchId = 0;
    std::wstring translated;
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
    HFONT f = CreateFontW(
        -pixelHeight, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe Fluent Icons"
    );
    if (!f) {
        f = CreateFontW(
            -pixelHeight, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe MDL2 Assets"
        );
    }
    return f;
}

enum class RailAction {
    None = -1,
    Brand = 0,
    Address = 1,
    Back = 2,
    Forward = 3,
    Reload = 4,
    Translate = 5,
    Passwords = 6,
    Shield = 7,
    HistoryDevices = 8,
    Settings = 9
};

struct RailItem {
    RailAction action;
    const wchar_t* glyph;
    const wchar_t* tooltip;
    RECT rect{};
};

void SpawnNewBrowserWindow(const std::wstring& url) {
    wchar_t exePath[MAX_PATH]{};
    DWORD len = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) return;

    std::wstring cmd = L"\"";
    cmd.append(exePath, len);
    cmd.push_back(L'"');
    if (!url.empty()) {
        cmd.append(L" \"");
        cmd.append(url);
        cmd.push_back(L'"');
    }

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::vector<wchar_t> mutableCmd(cmd.begin(), cmd.end());
    mutableCmd.push_back(L'\0');
    if (CreateProcessW(nullptr, mutableCmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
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

int MapWebResourceContext(COREWEBVIEW2_WEB_RESOURCE_CONTEXT ctx) {
    switch (ctx) {
        case COREWEBVIEW2_WEB_RESOURCE_CONTEXT_DOCUMENT: return 1;
        case COREWEBVIEW2_WEB_RESOURCE_CONTEXT_SCRIPT: return 2;
        case COREWEBVIEW2_WEB_RESOURCE_CONTEXT_IMAGE: return 3;
        case COREWEBVIEW2_WEB_RESOURCE_CONTEXT_STYLESHEET: return 4;
        case COREWEBVIEW2_WEB_RESOURCE_CONTEXT_XML_HTTP_REQUEST:
        case COREWEBVIEW2_WEB_RESOURCE_CONTEXT_FETCH: return 5;
        case COREWEBVIEW2_WEB_RESOURCE_CONTEXT_MEDIA: return 7;
        default: return 0;
    }
}

std::wstring PermissionKindLabel(COREWEBVIEW2_PERMISSION_KIND kind) {
    switch (kind) {
        case COREWEBVIEW2_PERMISSION_KIND_MICROPHONE: return L"use your microphone";
        case COREWEBVIEW2_PERMISSION_KIND_CAMERA: return L"use your camera";
        case COREWEBVIEW2_PERMISSION_KIND_GEOLOCATION: return L"know your location";
        case COREWEBVIEW2_PERMISSION_KIND_NOTIFICATIONS: return L"show notifications";
        case COREWEBVIEW2_PERMISSION_KIND_CLIPBOARD_READ: return L"read your clipboard";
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
        SUCCEEDED(scaler->Initialize(frame, size, size, WICBitmapInterpolationModeFant)) &&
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
        if (m_webview18) m_webview18->Release();
        if (m_webview15) m_webview15->Release();
        if (m_webview11) m_webview11->Release();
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
        LoadPausedDomainsIntoCore(m_core);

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
        DwmSetWindowAttribute(m_hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &darkTitleBar, sizeof(darkTitleBar));

        RebuildPaintResources();
        CreateTooltipControl();

        m_spotlight = std::make_unique<SpotlightWindow>(
            m_core,
            [this](const std::wstring& rawInput, bool openInNewWindow) {
                HandleSpotlightSubmit(rawInput, openInNewWindow);
            },
            [this]() { FocusWebView(); }
        );
        m_spotlight->Create(m_hInstance, m_hwnd);

        m_settings = std::make_unique<SettingsPanel>(
            [this](SettingsItemId item) {
                if (item == SettingsItemId::SetDefaultBrowser) {
                    OpenDefaultAppsSettings(m_hwnd);
                } else if (item == SettingsItemId::CycleDeviceUa) {
                    CycleDevicePreset();
                } else if (item == SettingsItemId::CycleBrowserAs) {
                    CycleBrowserPreset();
                } else if (item == SettingsItemId::ToggleAgentBridge) {
                    ToggleAgentBridge();
                } else if (item == SettingsItemId::NewWindow) {
                    SpawnNewBrowserWindow(L"");
                }
            },
            [this]() { FocusWebView(); }
        );
        m_settings->Create(m_hInstance, m_hwnd);

        m_shield = std::make_unique<ShieldPanel>(
            [this]() { ToggleShieldForCurrentSite(); },
            [this]() { StartFilterListUpdate(); },
            [this]() { FocusWebView(); }
        );
        m_shield->Create(m_hInstance, m_hwnd);

        m_history = std::make_unique<HistoryPanel>(
            [this](const std::wstring& url, bool newWin) {
                if (newWin) SpawnNewBrowserWindow(url);
                else NavigateTo(url);
            },
            []() { ClearHistoryEntries(); },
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
            [this](const SavedCredential& cred, bool copyOnly) {
                HandleCredentialAction(cred, copyOnly);
            },
            [this]() { PromptImportPasswordsCsv(); },
            [this]() { FocusWebView(); }
        );
        m_passwords->Create(m_hInstance, m_hwnd);

        m_prompt = std::make_unique<PromptCard>();
        m_prompt->Create(m_hInstance, m_hwnd);

        m_contextMenu = std::make_unique<ContextMenuPopup>();
        m_contextMenu->Create(m_hInstance, m_hwnd);

        m_agentBridge = std::make_unique<AgentBridge>([this](AgentBridgeCommand* cmd) {
            if (IsWindow(m_hwnd)) {
                PostMessageW(m_hwnd, WM_APP_AGENT_CMD, 0, reinterpret_cast<LPARAM>(cmd));
            } else if (cmd && cmd->doneEvent) {
                SetEvent(cmd->doneEvent);
            }
        });
        if (m_agentBridgeEnabled) {
            m_agentBridge->Start();
        }

        ShowWindow(m_hwnd, (winState.valid && winState.maximized) ? SW_SHOWMAXIMIZED : SW_SHOW);
        UpdateWindow(m_hwnd);

        // Load cached official filter lists in the background (and auto-fetch once if empty)
        HWND targetHwnd = m_hwnd;
        const CoreBridge* corePtr = &m_core;
        std::thread([targetHwnd, corePtr]() {
            if (HasCachedFilterFiles()) {
                LoadCachedFiltersIntoCore(*corePtr);
            } else {
                DownloadAndReloadOfficialFilters(*corePtr);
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
        if (m_contextMenu && m_contextMenu->IsVisible()) m_contextMenu->Hide();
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

    void HandleCredentialAction(const SavedCredential& cred, bool copyOnly) {
        if (copyOnly || !m_webview || m_isStartPage) {
            CopyTextToClipboard(cred.password);
            if (m_prompt) {
                m_prompt->Show(
                    RailWidth(),
                    L"Password copied",
                    L"Copied password for " + cred.siteName + L" to clipboard.",
                    L"OK",
                    L"",
                    [this](bool) { FocusWebView(); }
                );
            }
            return;
        }

        std::wstring script = L"(() => {"
            L"const u = '" + EscapeJsString(cred.username) + L"';"
            L"const p = '" + EscapeJsString(cred.password) + L"';"
            L"const setVal = (el, val) => { if (!el) return; const d = Object.getOwnPropertyDescriptor(HTMLInputElement.prototype, 'value'); if (d && d.set) d.set.call(el, val); else el.value = val; el.dispatchEvent(new Event('input', {bubbles:true})); el.dispatchEvent(new Event('change', {bubbles:true})); };"
            L"const pw = document.querySelector('input[type=\"password\"]');"
            L"const user = document.querySelector('input[type=\"email\"], input[autocomplete=\"username\"], input[name*=\"user\" i], input[name*=\"email\" i], input[type=\"text\"]');"
            L"setVal(user, u); setVal(pw, p);"
            L"})();";
        m_webview->ExecuteScript(script.c_str(), nullptr);
        FocusWebView();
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
        ofn.lpstrTitle = L"Import Passwords CSV (Samsung Internet / Chrome / Edge)";

        if (GetOpenFileNameW(&ofn)) {
            int imported = ImportCredentialsFromCsv(fileBuf);
            if (m_prompt) {
                m_prompt->Show(
                    RailWidth(),
                    L"Passwords imported",
                    L"Saved " + std::to_wstring(imported) + L" login(s).",
                    L"OK",
                    L"",
                    [this](bool) { FocusWebView(); }
                );
            }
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
                std::wstring ua = ComposeUserAgent(m_devicePresetIndex, m_browserPresetIndex);
                settings2->put_UserAgent(ua.c_str());
                settings2->Release();
            }
            settings->Release();
        }
    }

    void CycleDevicePreset() {
        m_devicePresetIndex = (m_devicePresetIndex + 1) % GetDevicePresetCount();
        SaveDevicePresetIndex(m_devicePresetIndex);
        ApplyUserAgentToWebView();
        if (m_settings) {
            m_settings->UpdateState(GetDevicePresetName(m_devicePresetIndex), GetBrowserPresetName(m_browserPresetIndex), m_agentBridgeEnabled);
        }
        if (!m_isStartPage && m_webview) m_webview->Reload();
    }

    void CycleBrowserPreset() {
        m_browserPresetIndex = (m_browserPresetIndex + 1) % GetBrowserPresetCount();
        SaveBrowserPresetIndex(m_browserPresetIndex);
        ApplyUserAgentToWebView();
        if (m_settings) {
            m_settings->UpdateState(GetDevicePresetName(m_devicePresetIndex), GetBrowserPresetName(m_browserPresetIndex), m_agentBridgeEnabled);
        }
        if (!m_isStartPage && m_webview) m_webview->Reload();
    }

    void ToggleAgentBridge() {
        m_agentBridgeEnabled = !m_agentBridgeEnabled;
        SaveAgentBridgeEnabled(m_agentBridgeEnabled);
        if (m_agentBridge) {
            if (m_agentBridgeEnabled) m_agentBridge->Start();
            else m_agentBridge->Stop();
        }
        if (m_settings) {
            m_settings->UpdateState(GetDevicePresetName(m_devicePresetIndex), GetBrowserPresetName(m_browserPresetIndex), m_agentBridgeEnabled);
        }
    }

    void ExecuteAgentCommand(AgentBridgeCommand* cmd) {
        if (!cmd) return;
        auto finish = [cmd](std::string json) {
            cmd->response = std::move(json);
            if (cmd->doneEvent) SetEvent(cmd->doneEvent);
        };

        if (cmd->path == "/status") {
            std::string url = JsonEscapeUtf8(WideToUtf8(m_currentUrl));
            std::string title = JsonEscapeUtf8(WideToUtf8(m_currentTitle));
            finish(
                std::string("{\"ok\":true,\"url\":\"") + url +
                "\",\"title\":\"" + title +
                "\",\"loading\":" + (m_isLoading ? "true" : "false") +
                ",\"canGoBack\":" + (m_canGoBack ? "true" : "false") +
                ",\"canGoForward\":" + (m_canGoForward ? "true" : "false") +
                ",\"blockedOnPage\":" + std::to_string(m_blockedOnPage) + "}"
            );
            return;
        }
        if (cmd->path == "/navigate") {
            std::wstring raw = Utf8ToWide(cmd->body);
            ResolvedNav nav = m_core.ResolveInput(raw);
            NavigateTo(nav.url);
            finish("{\"ok\":true,\"url\":\"" + JsonEscapeUtf8(WideToUtf8(nav.url)) + "\"}");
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
                    cmd->response = "{\"ok\":true,\"result\":" + WideToUtf8(resultJson) + "}";
                } else {
                    cmd->response = "{\"ok\":false,\"error\":\"eval_failed\"}";
                }
                if (cmd->doneEvent) SetEvent(cmd->doneEvent);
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
                    cmd->response = "{\"ok\":true,\"path\":\"" + JsonEscapeUtf8(WideToUtf8(outPath)) + "\"}";
                } else {
                    cmd->response = "{\"ok\":false,\"error\":\"capture_failed\"}";
                }
                if (cmd->doneEvent) SetEvent(cmd->doneEvent);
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

    void ToggleShieldForCurrentSite() {
        if (m_isStartPage || m_currentUrl.empty()) return;
        std::wstring host = m_core.FormatHost(m_currentUrl);
        if (host.empty()) return;
        bool nowPaused = !m_core.AdblockIsSitePaused(host);
        m_core.AdblockSetSitePaused(host, nowPaused);
        SavePausedDomainToggle(host, nowPaused);
        if (m_shield) {
            m_shield->UpdateState(host, nowPaused, m_blockedOnPage, m_core.AdblockRuleCount(), m_updatingFilters);
        }
        InvalidateRailOnly();
        if (m_webview) m_webview->Reload();
    }

    void StartFilterListUpdate() {
        if (m_updatingFilters) return;
        m_updatingFilters = true;
        std::wstring host = m_isStartPage ? L"" : m_core.FormatHost(m_currentUrl);
        if (m_shield) {
            m_shield->UpdateState(host, !host.empty() && m_core.AdblockIsSitePaused(host), m_blockedOnPage, m_core.AdblockRuleCount(), true);
        }

        HWND targetHwnd = m_hwnd;
        const CoreBridge* corePtr = &m_core;
        std::thread([targetHwnd, corePtr]() {
            DownloadAndReloadOfficialFilters(*corePtr);
            if (IsWindow(targetHwnd)) {
                PostMessageW(targetHwnd, WM_APP_FILTERS_READY, 0, 0);
            }
        }).detach();
    }

    void InjectCosmeticCss() {
        if (!m_webview || m_isStartPage || m_currentUrl.empty()) return;
        std::wstring css = m_core.AdblockGetCosmeticCss(m_currentUrl);
        if (css.empty()) return;

        std::wstring script = L"(() => {"
            L"let s = document.getElementById('nanami-shield-css');"
            L"if (!s) { s = document.createElement('style'); s.id = 'nanami-shield-css'; (document.head || document.documentElement).appendChild(s); }"
            L"s.textContent = '" + EscapeJsString(css) + L"';"
            L"})();";
        m_webview->ExecuteScript(script.c_str(), nullptr);
    }

    void InitWebView2() {
        std::wstring userData = GetProfileDataFolder();
        auto* envHandler = MakeCallback<
            ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler,
            HRESULT,
            ICoreWebView2Environment*
        >([this](HRESULT result, ICoreWebView2Environment* env) -> HRESULT {
            if (FAILED(result) || !env) {
                MessageBoxW(
                    m_hwnd,
                    L"Microsoft Edge WebView2 Runtime is required to run Nanami Browser.",
                    L"Nanami Browser",
                    MB_OK | MB_ICONERROR
                );
                return result;
            }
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
                        NavigateTo(nav.url);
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

        HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(nullptr, userData.c_str(), nullptr, envHandler);
        envHandler->Release();
        if (FAILED(hr)) {
            MessageBoxW(
                m_hwnd,
                L"Failed to initialize Microsoft Edge WebView2.",
                L"Nanami Browser",
                MB_OK | MB_ICONERROR
            );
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
            // Intercept JS alerts / confirms / beforeunload leave-page prompts in our lower-left card
            settings->put_AreDefaultScriptDialogsEnabled(FALSE);
            settings->Release();
        }
        ApplyUserAgentToWebView();

        ICoreWebView2Controller2* ctrl2 = nullptr;
        if (SUCCEEDED(m_controller->QueryInterface(IID_PPV_ARGS(&ctrl2))) && ctrl2) {
            COREWEBVIEW2_COLOR bg{ 255, 0x00, 0x00, 0x00 };
            ctrl2->put_DefaultBackgroundColor(bg);
            ctrl2->Release();
        }

        EventRegistrationToken token{};

        // 1. Native Rust Ad & Tracker Blocking on every subresource
        m_webview->AddWebResourceRequestedFilter(L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
        auto* resReq = MakeCallback<
            ICoreWebView2WebResourceRequestedEventHandler,
            ICoreWebView2*,
            ICoreWebView2WebResourceRequestedEventArgs*
        >([this](ICoreWebView2*, ICoreWebView2WebResourceRequestedEventArgs* args) -> HRESULT {
            COREWEBVIEW2_WEB_RESOURCE_CONTEXT ctx{};
            args->get_ResourceContext(&ctx);
            int rt = MapWebResourceContext(ctx);
            if (rt == 1) return S_OK; // Never block top-level user navigations

            ICoreWebView2WebResourceRequest* req = nullptr;
            if (SUCCEEDED(args->get_Request(&req)) && req) {
                LPWSTR uri = nullptr;
                if (SUCCEEDED(req->get_Uri(&uri)) && uri) {
                    if (m_core.AdblockShouldBlock(uri, m_currentUrl, rt)) {
                        ICoreWebView2WebResourceResponse* emptyResp = nullptr;
                        if (m_env && SUCCEEDED(m_env->CreateWebResourceResponse(
                                nullptr, 403, L"Blocked", L"Content-Type: text/plain", &emptyResp)) && emptyResp) {
                            args->put_Response(emptyResp);
                            emptyResp->Release();
                        }
                        ++m_blockedOnPage;
                        if (m_shield && m_shield->IsVisible()) {
                            std::wstring host = m_core.FormatHost(m_currentUrl);
                            m_shield->UpdateState(host, m_core.AdblockIsSitePaused(host), m_blockedOnPage, m_core.AdblockRuleCount(), m_updatingFilters);
                        }
                    }
                    CoTaskMemFree(uri);
                }
                req->Release();
            }
            return S_OK;
        });
        m_webview->add_WebResourceRequested(resReq, &token);
        resReq->Release();

        // 2. Cosmetic CSS hiding on DOMContentLoaded
        if (SUCCEEDED(m_webview->QueryInterface(IID_PPV_ARGS(&m_webview2))) && m_webview2) {
            auto* domLoaded = MakeCallback<
                ICoreWebView2DOMContentLoadedEventHandler,
                ICoreWebView2*,
                ICoreWebView2DOMContentLoadedEventArgs*
            >([this](ICoreWebView2*, ICoreWebView2DOMContentLoadedEventArgs*) -> HRESULT {
                InjectCosmeticCss();
                return S_OK;
            });
            m_webview2->add_DOMContentLoaded(domLoaded, &token);
            domLoaded->Release();
        }

        // 2b. Minimal dark custom right-click context menu
        if (SUCCEEDED(m_webview->QueryInterface(IID_PPV_ARGS(&m_webview11))) && m_webview11) {
            auto* ctxMenu = MakeCallback<
                ICoreWebView2ContextMenuRequestedEventHandler,
                ICoreWebView2*,
                ICoreWebView2ContextMenuRequestedEventArgs*
            >([this](ICoreWebView2*, ICoreWebView2ContextMenuRequestedEventArgs* args) -> HRESULT {
                args->put_Handled(TRUE);

                POINT loc{};
                args->get_Location(&loc);
                POINT screenPt{ loc.x + (RailWidth() > 0 ? RailWidth() + 1 : 0), loc.y };
                ClientToScreen(m_hwnd, &screenPt);

                bool hasLink = false;
                bool hasSel = false;
                bool isEdit = false;
                std::wstring linkUri;
                std::wstring selText;

                ICoreWebView2ContextMenuTarget* target = nullptr;
                if (SUCCEEDED(args->get_ContextMenuTarget(&target)) && target) {
                    BOOL bLink = FALSE, bSel = FALSE, bEdit = FALSE;
                    target->get_HasLinkUri(&bLink);
                    target->get_HasSelection(&bSel);
                    target->get_IsEditable(&bEdit);
                    hasLink = (bLink == TRUE);
                    hasSel = (bSel == TRUE);
                    isEdit = (bEdit == TRUE);

                    LPWSTR ptr = nullptr;
                    if (hasLink && SUCCEEDED(target->get_LinkUri(&ptr)) && ptr) {
                        linkUri = ptr;
                        CoTaskMemFree(ptr);
                    }
                    if (hasSel && SUCCEEDED(target->get_SelectionText(&ptr)) && ptr) {
                        selText = ptr;
                        CoTaskMemFree(ptr);
                    }
                    target->Release();
                }

                std::vector<ContextMenuItem> items;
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

                if (hasLink && !linkUri.empty()) {
                    items.push_back({ 5, L"Open link in new window", true, false });
                    items.push_back({ 6, L"Copy link URL", true, true });
                } else {
                    items.push_back({ 6, L"Copy URL", !m_isStartPage && !m_currentUrl.empty(), true });
                }

                items.push_back({ 7, L"Delete element", !m_isStartPage, false });
                items.push_back({ 8, L"Inspect element", true, false });

                if (m_contextMenu) {
                    m_contextMenu->Show(screenPt, items, [this, loc, hasLink, linkUri, selText](int id) {
                        if (!m_webview) return;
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
                            case 6: // Copy URL
                                CopyTextToClipboard((hasLink && !linkUri.empty()) ? linkUri : m_currentUrl);
                                break;
                            case 7: { // Delete element under cursor
                                std::wstring js = L"(() => { const dpr = window.devicePixelRatio || 1; const el = document.elementFromPoint(" +
                                    std::to_wstring(loc.x) + L" / dpr, " + std::to_wstring(loc.y) +
                                    L" / dpr); if (el && el !== document.body && el !== document.documentElement) el.remove(); })();";
                                m_webview->ExecuteScript(js.c_str(), nullptr);
                                break;
                            }
                            case 8: // Inspect element
                                m_webview->OpenDevToolsWindow();
                                break;
                            default:
                                break;
                        }
                        FocusWebView();
                    });
                }
                return S_OK;
            });
            m_webview11->add_ContextMenuRequested(ctxMenu, &token);
            ctxMenu->Release();
        }

        // 3. Lower-Left Prompt Card for External App URI launches (discord://, steam://, mailto:, etc.)
        if (SUCCEEDED(m_webview->QueryInterface(IID_PPV_ARGS(&m_webview18))) && m_webview18) {
            auto* extUri = MakeCallback<
                ICoreWebView2LaunchingExternalUriSchemeEventHandler,
                ICoreWebView2*,
                ICoreWebView2LaunchingExternalUriSchemeEventArgs*
            >([this](ICoreWebView2*, ICoreWebView2LaunchingExternalUriSchemeEventArgs* args) -> HRESULT {
                LPWSTR uriPtr = nullptr;
                if (SUCCEEDED(args->get_Uri(&uriPtr)) && uriPtr) {
                    std::wstring extTarget(uriPtr);
                    CoTaskMemFree(uriPtr);
                    if (!extTarget.empty()) {
                        args->put_Cancel(TRUE);
                        std::wstring scheme = extTarget.substr(0, extTarget.find(L':'));
                        std::wstring title = L"Open external app?";
                        std::wstring body = L"This site wants to open \"" + scheme + L"\": " + extTarget;
                        if (m_prompt) {
                            m_prompt->Show(
                                RailWidth(),
                                title,
                                body,
                                L"Open App",
                                L"Cancel",
                                [this, extTarget](bool accepted) {
                                    if (accepted) {
                                        ShellExecuteW(m_hwnd, L"open", extTarget.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                                    }
                                    FocusWebView();
                                }
                            );
                        }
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
                        args->put_State(accepted ? COREWEBVIEW2_PERMISSION_STATE_ALLOW : COREWEBVIEW2_PERMISSION_STATE_DENY);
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

        auto* navStart = MakeCallback<
            ICoreWebView2NavigationStartingEventHandler,
            ICoreWebView2*,
            ICoreWebView2NavigationStartingEventArgs*
        >([this](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args) -> HRESULT {
            m_isLoading = true;
            m_blockedOnPage = 0;
            m_isTranslated = false;
            LPWSTR uri = nullptr;
            if (SUCCEEDED(args->get_Uri(&uri)) && uri) {
                std::wstring u(uri);
                CoTaskMemFree(uri);
                if (u != L"about:blank" && u.rfind(L"data:", 0) != 0) {
                    m_currentUrl = u;
                    m_isStartPage = false;
                }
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
        >([this](ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs*) -> HRESULT {
            m_isLoading = false;
            SyncNavigationState();
            RefreshWindowFavicon();
            InjectCosmeticCss();
            if (!m_isStartPage && !m_currentUrl.empty()) {
                RecordHistoryVisit(m_currentTitle, m_currentUrl);
                m_core.SyncAnnounce(m_currentUrl, m_currentTitle);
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
        >([](ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* args) -> HRESULT {
            LPWSTR uri = nullptr;
            if (SUCCEEDED(args->get_Uri(&uri)) && uri) {
                std::wstring target(uri);
                CoTaskMemFree(uri);
                if (!target.empty()) {
                    args->put_Handled(TRUE);
                    SpawnNewBrowserWindow(target);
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
                if (msg.rfind(L"TR:", 0) == 0) {
                    size_t sep = msg.find(L':', 3);
                    if (sep != std::wstring::npos) {
                        int batchId = _wtoi(msg.substr(3, sep - 3).c_str());
                        std::wstring payload = msg.substr(sep + 1);
                        HWND targetHwnd = m_hwnd;
                        std::thread([targetHwnd, batchId, payload = std::move(payload)]() {
                            std::wstring tr = TranslateTextToEnglish(payload);
                            if (IsWindow(targetHwnd)) {
                                auto* res = new TranslateBatchResult{ batchId, std::move(tr) };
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

            if (ctrl && !alt && !shift && (vk == 'L' || vk == 'K' || vk == VK_SPACE)) {
                args->put_Handled(TRUE);
                PostMessageW(m_hwnd, WM_APP_OPEN_SPOTLIGHT, 0, 0);
            } else if (ctrl && vk == 'N') {
                args->put_Handled(TRUE);
                PostMessageW(m_hwnd, WM_APP_SPAWN_WINDOW, 0, 0);
            } else if (ctrl && vk == 'H') {
                args->put_Handled(TRUE);
                TriggerRailAction(RailAction::HistoryDevices);
            } else if (ctrl && vk == 'W') {
                args->put_Handled(TRUE);
                PostMessageW(m_hwnd, WM_CLOSE, 0, 0);
            } else if ((ctrl && vk == 'R') || vk == VK_F5) {
                args->put_Handled(TRUE);
                ReloadOrStop();
            } else if (alt && vk == VK_LEFT) {
                args->put_Handled(TRUE);
                GoBack();
            } else if (alt && vk == VK_RIGHT) {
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

    void RefreshWindowFavicon() {
        if (m_isStartPage) {
            RestoreDefaultWindowIcon();
            return;
        }
        if (!m_webview15 || !m_wicFactory) return;

        auto* handler = MakeCallback<
            ICoreWebView2GetFaviconCompletedHandler,
            HRESULT,
            IStream*
        >([this](HRESULT hr, IStream* stream) -> HRESULT {
            if (m_isStartPage || FAILED(hr) || !stream) {
                RestoreDefaultWindowIcon();
                return S_OK;
            }
            LARGE_INTEGER zero{};
            stream->Seek(zero, STREAM_SEEK_SET, nullptr);

            IWICBitmapDecoder* decoder = nullptr;
            IWICBitmapFrameDecode* frame = nullptr;
            if (SUCCEEDED(m_wicFactory->CreateDecoderFromStream(
                    stream, nullptr, WICDecodeMetadataCacheOnDemand, &decoder)) &&
                decoder &&
                SUCCEEDED(decoder->GetFrame(0, &frame)) &&
                frame) {
                HICON newBig = CreateHIconFromWicFrame(m_wicFactory, frame, 32);
                HICON newSmall = CreateHIconFromWicFrame(m_wicFactory, frame, 16);
                if (newBig && newSmall) {
                    SendMessageW(m_hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(newBig));
                    SendMessageW(m_hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(newSmall));
                    ClearDynamicIcons();
                    m_dynamicBigIcon = newBig;
                    m_dynamicSmallIcon = newSmall;
                } else {
                    if (newBig) DestroyIcon(newBig);
                    if (newSmall) DestroyIcon(newSmall);
                    RestoreDefaultWindowIcon();
                }
            } else {
                RestoreDefaultWindowIcon();
            }

            if (frame) frame->Release();
            if (decoder) decoder->Release();
            return S_OK;
        });

        m_webview15->GetFavicon(COREWEBVIEW2_FAVICON_IMAGE_FORMAT_PNG, handler);
        handler->Release();
    }

    void NavigateToStartPage() {
        m_currentUrl.clear();
        m_currentTitle.clear();
        m_blockedOnPage = 0;
        m_isTranslated = false;
        m_isStartPage = true;
        RestoreDefaultWindowIcon();
        if (m_webview) {
            m_webview->NavigateToString(kStartPageHtml);
        }
        SetWindowTextW(m_hwnd, L"Nanami Browser");
        InvalidateRailOnly();
    }

    void NavigateTo(const std::wstring& url) {
        if (!m_webview || url.empty()) return;
        m_isStartPage = false;
        m_blockedOnPage = 0;
        m_webview->Navigate(url.c_str());
    }

    void HandleSpotlightSubmit(const std::wstring& rawInput, bool openInNewWindow) {
        ResolvedNav nav = m_core.ResolveInput(rawInput);
        if (nav.kind == NavKind::Command) {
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
            }
        }
    }

    void UpdateWindowTitle() {
        if (!m_webview) return;
        if (m_isStartPage) {
            m_currentTitle.clear();
            SetWindowTextW(m_hwnd, L"Nanami Browser");
            return;
        }
        LPWSTR title = nullptr;
        if (SUCCEEDED(m_webview->get_DocumentTitle(&title)) && title) {
            std::wstring t(title);
            CoTaskMemFree(title);
            if (!t.empty()) {
                m_currentTitle = t;
                SetWindowTextW(m_hwnd, (t + L" - Nanami Browser").c_str());
                return;
            }
        }
        m_currentTitle = m_core.FormatHost(m_currentUrl);
        SetWindowTextW(m_hwnd, L"Nanami Browser");
    }

    void TogglePageTranslate() {
        if (!m_webview || m_isStartPage) return;
        if (m_isTranslated) {
            m_isTranslated = false;
            m_webview->ExecuteScript(
                L"(() => { if (window.__nanamiOrigNodes) { for (const item of window.__nanamiOrigNodes) { item.node.nodeValue = item.orig; } window.__nanamiOrigNodes = null; } })();",
                nullptr
            );
            InvalidateRailOnly();
            return;
        }

        m_isTranslated = true;
        InvalidateRailOnly();
        const wchar_t* script = LR"JS((() => {
            if (!document.body || !window.chrome || !window.chrome.webview) return;
            const skip = new Set(['SCRIPT','STYLE','NOSCRIPT','CODE','PRE','TEXTAREA','SVG']);
            const walker = document.createTreeWalker(document.body, NodeFilter.SHOW_TEXT);
            const entries = [];
            let n;
            while ((n = walker.nextNode())) {
                const p = n.parentElement;
                if (!p || skip.has(p.tagName) || p.isContentEditable) continue;
                const val = n.nodeValue || '';
                const trimmed = val.trim();
                if (trimmed.length < 2) continue;
                entries.push({ node: n, orig: val });
                if (entries.length >= 600) break;
            }
            window.__nanamiOrigNodes = entries;
            window.__nanamiBatches = [];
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
            window.__nanamiApplyTr = (idx, text) => {
                const list = window.__nanamiBatches && window.__nanamiBatches[idx];
                if (!list || !text) return;
                const parts = text.split(/\s*\|\|\|\s*/);
                for (let i = 0; i < list.length && i < parts.length; i++) {
                    if (parts[i] && parts[i].trim()) list[i].node.nodeValue = parts[i];
                }
            };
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
        } else if (m_isStartPage) {
            NavigateToStartPage();
        } else {
            m_webview->Reload();
        }
    }

    void ToggleHideRail() {
        m_hideRail = !m_hideRail;
        ResizeWebView();
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }

    void OpenSpotlight() {
        HideAllOverlays();
        if (m_spotlight) {
            m_spotlight->Show(m_isStartPage ? L"" : m_currentUrl);
        }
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
        int webLeft = railW > 0 ? (railW + 1) : 0;
        if (m_controller) {
            RECT bounds{ webLeft, 0, rc.right, rc.bottom };
            m_controller->put_Bounds(bounds);
        }
        ComputeRailLayout(rc.bottom - rc.top);

        if (m_tooltip) {
            TOOLINFOW ti{};
            ti.cbSize = sizeof(ti);
            ti.hwnd = m_hwnd;
            ti.uId = 1;
            ti.rect = { 0, 0, railW, rc.bottom };
            SendMessageW(m_tooltip, TTM_NEWTOOLRECTW, 0, reinterpret_cast<LPARAM>(&ti));
        }
    }

    void InvalidateRailOnly() {
        if (!m_hwnd || m_hideRail) return;
        RECT rc{};
        GetClientRect(m_hwnd, &rc);
        RECT railRect{ 0, 0, RailWidth() + 1, rc.bottom };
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
            L"Nanami Browser (Home)",
            { padX, y, padX + btnSize, y + btnSize }
        });
        y += btnSize + Scale(10);

        int gap = Scale(4);
        auto pushTop = [&](RailAction action, const wchar_t* glyph, const wchar_t* tip) {
            m_railItems.push_back({ action, glyph, tip, { padX, y, padX + btnSize, y + btnSize } });
            y += btnSize + gap;
        };

        pushTop(RailAction::Address, L"\uE774", L"Address (Ctrl+L or Ctrl+Space)");
        pushTop(RailAction::Back, L"\uE72B", L"Back (Alt+Left)");
        pushTop(RailAction::Forward, L"\uE72A", L"Forward (Alt+Right)");
        pushTop(RailAction::Reload, m_isLoading ? L"\uE711" : L"\uE72C", m_isLoading ? L"Stop" : L"Reload (Ctrl+R)");

        // Bottom 5 tool icons: Translate -> Passwords -> Ad Blocking -> History & Devices -> Settings
        int bottomCount = 5;
        int bottomTotalH = bottomCount * btnSize + (bottomCount - 1) * gap;
        int bottomStart = (std::max)(y + Scale(8), height - bottomTotalH - Scale(8));

        m_railItems.push_back({
            RailAction::Translate,
            L"\uE8C1",
            m_isTranslated ? L"Show original page" : L"Translate page to English",
            { padX, bottomStart, padX + btnSize, bottomStart + btnSize }
        });
        int pwY = bottomStart + btnSize + gap;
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
        for (const auto& item : m_railItems) {
            if (x >= item.rect.left && x <= item.rect.right && y >= item.rect.top && y <= item.rect.bottom) {
                return item.action;
            }
        }
        return RailAction::None;
    }

    void TriggerRailAction(RailAction action) {
        switch (action) {
            case RailAction::Brand:
                HideAllOverlays();
                NavigateToStartPage();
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
            case RailAction::Translate:
                TogglePageTranslate();
                break;
            case RailAction::Passwords: {
                bool toggleOff = m_passwords && (m_passwords->IsVisible() || m_passwords->WasJustHidden());
                HideAllOverlays();
                if (!toggleOff && m_passwords) {
                    std::wstring host = m_isStartPage ? L"" : m_core.FormatHost(m_currentUrl);
                    m_passwords->Show(RailWidth(), host, LoadSavedCredentials());
                }
                break;
            }
            case RailAction::Shield: {
                bool toggleOff = m_shield && (m_shield->IsVisible() || m_shield->WasJustHidden());
                HideAllOverlays();
                if (!toggleOff && m_shield) {
                    std::wstring host = m_isStartPage ? L"" : m_core.FormatHost(m_currentUrl);
                    bool paused = !host.empty() && m_core.AdblockIsSitePaused(host);
                    m_shield->Show(RailWidth(), host, paused, m_blockedOnPage, m_core.AdblockRuleCount(), m_updatingFilters);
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
                        m_agentBridgeEnabled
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
            RECT bgRc{ 0, 0, railW, h };
            FillRect(mem, &bgRc, m_railBgBrush);

            RECT divRc{ railW, 0, railW + 1, h };
            FillRect(mem, &divRc, m_divBrush);

            SetBkMode(mem, TRANSPARENT);
            HGDIOBJ oldPen = SelectObject(mem, GetStockObject(NULL_PEN));
            HGDIOBJ oldFont = SelectObject(mem, m_iconFont);

            std::wstring currentHost = m_isStartPage ? L"" : m_core.FormatHost(m_currentUrl);
            bool shieldPaused = !currentHost.empty() && m_core.AdblockIsSitePaused(currentHost);

            int corner = Scale(7);
            for (const auto& item : m_railItems) {
                bool hovered = (item.action == m_hoveredAction);
                bool enabled = true;
                if (item.action == RailAction::Back) enabled = m_canGoBack;
                if (item.action == RailAction::Forward) enabled = m_canGoForward;

                if (item.action == RailAction::Brand) {
                    if (hovered) {
                        HGDIOBJ oldBr = SelectObject(mem, m_hoverBrush);
                        RoundRect(mem, item.rect.left, item.rect.top, item.rect.right, item.rect.bottom, corner, corner);
                        SelectObject(mem, oldBr);
                    }
                    if (m_brandIcon) {
                        int iconSz = Scale(26);
                        int ix = item.rect.left + ((item.rect.right - item.rect.left) - iconSz) / 2;
                        int iy = item.rect.top + ((item.rect.bottom - item.rect.top) - iconSz) / 2;
                        DrawIconEx(mem, ix, iy, m_brandIcon, iconSz, iconSz, 0, nullptr, DI_NORMAL);
                    }
                    continue;
                }

                bool isAddress = (item.action == RailAction::Address);
                if (isAddress) {
                    HGDIOBJ oldBr = SelectObject(mem, hovered ? m_accentHoverBrush : m_accentBrush);
                    RoundRect(mem, item.rect.left, item.rect.top, item.rect.right, item.rect.bottom, corner, corner);
                    SelectObject(mem, oldBr);
                } else if (hovered && enabled) {
                    HGDIOBJ oldBr = SelectObject(mem, m_hoverBrush);
                    RoundRect(mem, item.rect.left, item.rect.top, item.rect.right, item.rect.bottom, corner, corner);
                    SelectObject(mem, oldBr);
                }

                COLORREF fg = kIconNormal;
                if (!enabled) {
                    fg = kIconMuted;
                } else if (isAddress || (item.action == RailAction::Reload && m_isLoading) || (item.action == RailAction::Translate && m_isTranslated)) {
                    fg = kAccentFg;
                } else if (item.action == RailAction::Shield) {
                    fg = shieldPaused ? kIconMuted : kAccentFg;
                } else if ((item.action == RailAction::Settings || item.action == RailAction::HistoryDevices || item.action == RailAction::Passwords || (item.action == RailAction::Translate && !m_isTranslated)) && !hovered) {
                    fg = kIconSubtle;
                }

                SetTextColor(mem, fg);
                RECT textRc = item.rect;
                DrawTextW(mem, item.glyph, 1, &textRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }

            SelectObject(mem, oldFont);
            SelectObject(mem, oldPen);

            BitBlt(hdc, 0, 0, stripW, h, mem, 0, 0, SRCCOPY);
        }

        if (!m_controller) {
            RECT webRc{ railW > 0 ? railW + 1 : 0, 0, w, h };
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
                ResizeWebView();
                if (m_spotlight && m_spotlight->IsVisible()) m_spotlight->Reposition();
                if (m_settings && m_settings->IsVisible()) m_settings->Reposition(RailWidth());
                if (m_shield && m_shield->IsVisible()) m_shield->Reposition(RailWidth());
                if (m_history && m_history->IsVisible()) m_history->Reposition(RailWidth());
                if (m_passwords && m_passwords->IsVisible()) m_passwords->Reposition(RailWidth());
                if (m_prompt && m_prompt->IsVisible()) m_prompt->Reposition(RailWidth());
                InvalidateRailOnly();
                return 0;

            case WM_MOVE:
                if (m_spotlight && m_spotlight->IsVisible()) m_spotlight->Reposition();
                if (m_settings && m_settings->IsVisible()) m_settings->Reposition(RailWidth());
                if (m_shield && m_shield->IsVisible()) m_shield->Reposition(RailWidth());
                if (m_history && m_history->IsVisible()) m_history->Reposition(RailWidth());
                if (m_passwords && m_passwords->IsVisible()) m_passwords->Reposition(RailWidth());
                if (m_prompt && m_prompt->IsVisible()) m_prompt->Reposition(RailWidth());
                return 0;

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

            case WM_LBUTTONDOWN:
                HideAllOverlays();
                return 0;

            case WM_LBUTTONUP: {
                int x = static_cast<short>(LOWORD(lParam));
                int y = static_cast<short>(HIWORD(lParam));
                RailAction hit = HitTestRail(x, y);
                if (hit != RailAction::None) {
                    TriggerRailAction(hit);
                }
                return 0;
            }

            case WM_KEYDOWN: {
                bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
                bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
                bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
                if (ctrl && !alt && !shift && (wParam == 'L' || wParam == 'K' || wParam == VK_SPACE)) {
                    OpenSpotlight();
                    return 0;
                }
                if (ctrl && wParam == 'N') {
                    SpawnNewBrowserWindow(L"");
                    return 0;
                }
                if (ctrl && wParam == 'H') {
                    TriggerRailAction(RailAction::HistoryDevices);
                    return 0;
                }
                if (ctrl && wParam == 'W') {
                    PostMessageW(hwnd, WM_CLOSE, 0, 0);
                    return 0;
                }
                if ((ctrl && wParam == 'R') || wParam == VK_F5) {
                    ReloadOrStop();
                    return 0;
                }
                if (alt && wParam == VK_LEFT) {
                    GoBack();
                    return 0;
                }
                if (alt && wParam == VK_RIGHT) {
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
                OpenSpotlight();
                return 0;

            case WM_APP_SPAWN_WINDOW:
                SpawnNewBrowserWindow(L"");
                return 0;

            case WM_APP_FILTERS_READY: {
                m_updatingFilters = false;
                if (m_shield && m_shield->IsVisible()) {
                    std::wstring host = m_isStartPage ? L"" : m_core.FormatHost(m_currentUrl);
                    m_shield->UpdateState(host, !host.empty() && m_core.AdblockIsSitePaused(host), m_blockedOnPage, m_core.AdblockRuleCount(), false);
                }
                return 0;
            }

            case WM_APP_TRANSLATE_RESULT: {
                auto* res = reinterpret_cast<TranslateBatchResult*>(lParam);
                if (res) {
                    if (m_webview && m_isTranslated && !res->translated.empty()) {
                        std::wstring js = L"if (window.__nanamiApplyTr) window.__nanamiApplyTr(" +
                            std::to_wstring(res->batchId) + L", '" + EscapeJsString(res->translated) + L"');";
                        m_webview->ExecuteScript(js.c_str(), nullptr);
                    }
                    delete res;
                }
                return 0;
            }

            case WM_APP_AGENT_CMD: {
                auto* cmd = reinterpret_cast<AgentBridgeCommand*>(lParam);
                ExecuteAgentCommand(cmd);
                return 0;
            }

            case WM_CLOSE:
                SaveWindowState(hwnd);
                DestroyWindow(hwnd);
                return 0;

            case WM_EXITSIZEMOVE:
                SaveWindowState(hwnd);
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
                SaveWindowState(hwnd);
                if (m_agentBridge) m_agentBridge->Stop();
                if (m_prompt) m_prompt->DismissCancel();
                PostQuitMessage(0);
                return 0;
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    HINSTANCE m_hInstance = nullptr;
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

    CoreBridge m_core;
    std::unique_ptr<SpotlightWindow> m_spotlight;
    std::unique_ptr<SettingsPanel> m_settings;
    std::unique_ptr<ShieldPanel> m_shield;
    std::unique_ptr<HistoryPanel> m_history;
    std::unique_ptr<PasswordPanel> m_passwords;
    std::unique_ptr<PromptCard> m_prompt;
    std::unique_ptr<ContextMenuPopup> m_contextMenu;
    std::unique_ptr<AgentBridge> m_agentBridge;

    ICoreWebView2Environment* m_env = nullptr;
    ICoreWebView2Controller* m_controller = nullptr;
    ICoreWebView2* m_webview = nullptr;
    ICoreWebView2_2* m_webview2 = nullptr;
    ICoreWebView2_11* m_webview11 = nullptr;
    ICoreWebView2_15* m_webview15 = nullptr;
    ICoreWebView2_18* m_webview18 = nullptr;

    std::wstring m_initialUrl;
    std::wstring m_currentUrl;
    std::wstring m_currentTitle;
    int m_devicePresetIndex = 0;
    int m_browserPresetIndex = 0;
    int m_blockedOnPage = 0;
    bool m_lanSyncEnabled = true;
    bool m_agentBridgeEnabled = true;
    bool m_updatingFilters = false;
    bool m_isTranslated = false;
    bool m_isStartPage = true;
    bool m_isLoading = false;
    bool m_canGoBack = false;
    bool m_canGoForward = false;
    bool m_hideRail = false;
    bool m_trackingMouse = false;
    RailAction m_hoveredAction = RailAction::None;
    std::vector<RailItem> m_railItems;
};

} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    Gdiplus::GdiplusStartupInput gdipIn;
    ULONG_PTR gdipToken = 0;
    Gdiplus::GdiplusStartup(&gdipToken, &gdipIn, nullptr);

    INITCOMMONCONTROLSEX icc{ sizeof(icc), ICC_STANDARD_CLASSES | ICC_BAR_CLASSES };
    InitCommonControlsEx(&icc);

    RegisterDefaultBrowserHKCU();

    std::wstring initialUrl;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv) {
        for (int i = 1; i < argc; ++i) {
            std::wstring arg(argv[i]);
            if (arg == L"--register-default") {
                OpenDefaultAppsSettings(nullptr);
                LocalFree(argv);
                Gdiplus::GdiplusShutdown(gdipToken);
                CoUninitialize();
                return 0;
            }
            if (!arg.empty() && arg[0] != L'-' && initialUrl.empty()) {
                initialUrl = arg;
            }
        }
        LocalFree(argv);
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
