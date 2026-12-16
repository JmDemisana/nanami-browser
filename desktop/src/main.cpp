#include <windows.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <commctrl.h>

#include <WebView2.h>

#include <algorithm>
#include <atomic>
#include <memory>
#include <string>
#include <vector>

#include "core_bridge.h"
#include "default_browser.h"
#include "resource.h"
#include "spotlight.h"
#include "start_page.h"

namespace {

constexpr wchar_t kMainClassName[] = L"NanamiBrowserMainWindow";
constexpr UINT WM_APP_OPEN_SPOTLIGHT = WM_APP + 1;
constexpr UINT WM_APP_SPAWN_WINDOW = WM_APP + 2;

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

// Zero-WRL COM callback helper for WebView2 handlers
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
    NewWindow = 2,
    Back = 3,
    Forward = 4,
    Reload = 5,
    DefaultBrowser = 6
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
    PWSTR localAppData = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &localAppData))) {
        std::wstring path(localAppData);
        CoTaskMemFree(localAppData);
        path += L"\\NanamiBrowser\\Profile";
        return path;
    }
    return L"NanamiBrowserProfile";
}

class BrowserWindow {
public:
    BrowserWindow(HINSTANCE hInstance, std::wstring initialUrl)
        : m_hInstance(hInstance), m_initialUrl(std::move(initialUrl)) {}

    ~BrowserWindow() {
        FreePaintResources();
        if (m_webview) m_webview->Release();
        if (m_controller) {
            m_controller->Close();
            m_controller->Release();
        }
        if (m_env) m_env->Release();
    }

    bool Create() {
        HICON bigIcon = static_cast<HICON>(LoadImageW(
            m_hInstance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, 48, 48, LR_DEFAULTCOLOR
        ));
        HICON smallIcon = static_cast<HICON>(LoadImageW(
            m_hInstance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR
        ));

        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = BrowserWindow::WndProc;
        wc.hInstance = m_hInstance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = bigIcon ? bigIcon : LoadIconW(nullptr, IDI_APPLICATION);
        wc.hIconSm = smallIcon ? smallIcon : wc.hIcon;
        wc.lpszClassName = kMainClassName;
        RegisterClassExW(&wc);

        m_hwnd = CreateWindowExW(
            0,
            kMainClassName,
            L"Nanami Browser",
            WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
            CW_USEDEFAULT, CW_USEDEFAULT, 1240, 820,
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
            [this]() {
                FocusWebView();
            }
        );
        m_spotlight->Create(m_hInstance, m_hwnd);

        ShowWindow(m_hwnd, SW_SHOW);
        UpdateWindow(m_hwnd);

        InitWebView2();
        return true;
    }

private:
    int Scale(int px) const { return MulDiv(px, static_cast<int>(m_dpi), 96); }
    int RailWidth() const { return m_hideRail ? 0 : Scale(42); }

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
        const wchar_t* tip = L"";
        for (const auto& item : m_railItems) {
            if (item.action == action) {
                tip = item.tooltip;
                break;
            }
        }
        TOOLINFOW ti{};
        ti.cbSize = sizeof(ti);
        ti.hwnd = m_hwnd;
        ti.uId = 1;
        ti.lpszText = const_cast<LPWSTR>(tip);
        SendMessageW(m_tooltip, TTM_UPDATETIPTEXTW, 0, reinterpret_cast<LPARAM>(&ti));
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
            settings->Release();
        }

        // Solid black default background matching blank homepage (zero white flash)
        ICoreWebView2Controller2* ctrl2 = nullptr;
        if (SUCCEEDED(m_controller->QueryInterface(IID_PPV_ARGS(&ctrl2))) && ctrl2) {
            COREWEBVIEW2_COLOR bg{ 255, 0x00, 0x00, 0x00 };
            ctrl2->put_DefaultBackgroundColor(bg);
            ctrl2->Release();
        }

        EventRegistrationToken token{};

        // NOTE: Never call ResizeWebView() on navigation events to avoid WebView2 GPU resize stutter!
        auto* navStart = MakeCallback<
            ICoreWebView2NavigationStartingEventHandler,
            ICoreWebView2*,
            ICoreWebView2NavigationStartingEventArgs*
        >([this](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs*) -> HRESULT {
            m_isLoading = true;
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
            return S_OK;
        });
        m_webview->add_DocumentTitleChanged(titleChanged, &token);
        titleChanged->Release();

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

            if (ctrl && (vk == 'L' || vk == 'K')) {
                args->put_Handled(TRUE);
                PostMessageW(m_hwnd, WM_APP_OPEN_SPOTLIGHT, 0, 0);
            } else if (ctrl && vk == 'N') {
                args->put_Handled(TRUE);
                PostMessageW(m_hwnd, WM_APP_SPAWN_WINDOW, 0, 0);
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

    void NavigateToStartPage() {
        m_currentUrl.clear();
        m_isStartPage = true;
        if (m_webview) {
            m_webview->NavigateToString(kStartPageHtml);
        }
        SetWindowTextW(m_hwnd, L"Nanami Browser");
        InvalidateRailOnly();
    }

    void NavigateTo(const std::wstring& url) {
        if (!m_webview || url.empty()) return;
        m_isStartPage = false;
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
            SetWindowTextW(m_hwnd, L"Nanami Browser");
            return;
        }
        LPWSTR title = nullptr;
        if (SUCCEEDED(m_webview->get_DocumentTitle(&title)) && title) {
            std::wstring t(title);
            CoTaskMemFree(title);
            if (!t.empty()) {
                SetWindowTextW(m_hwnd, (t + L" - Nanami Browser").c_str());
                return;
            }
        }
        SetWindowTextW(m_hwnd, L"Nanami Browser");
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

        // Top Nami globe icon
        m_railItems.push_back({
            RailAction::Brand,
            L"",
            L"Nanami Browser (Home)",
            { padX, y, padX + btnSize, y + btnSize }
        });
        y += btnSize + Scale(10);

        int gap = Scale(4);
        auto pushItem = [&](RailAction action, const wchar_t* glyph, const wchar_t* tip) {
            m_railItems.push_back({ action, glyph, tip, { padX, y, padX + btnSize, y + btnSize } });
            y += btnSize + gap;
        };

        pushItem(RailAction::Address, L"\uE721", L"Address (Ctrl+L)");
        pushItem(RailAction::NewWindow, L"\uE710", L"New Window (Ctrl+N)");
        pushItem(RailAction::Back, L"\uE72B", L"Back (Alt+Left)");
        pushItem(RailAction::Forward, L"\uE72A", L"Forward (Alt+Right)");
        pushItem(RailAction::Reload, m_isLoading ? L"\uE711" : L"\uE72C", m_isLoading ? L"Stop" : L"Reload (Ctrl+R)");

        int bottomY = (std::max)(y + Scale(8), height - btnSize - Scale(8));
        m_railItems.push_back({
            RailAction::DefaultBrowser,
            L"\uE774",
            L"Set as Default Browser (:default)",
            { padX, bottomY, padX + btnSize, bottomY + btnSize }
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
                NavigateToStartPage();
                break;
            case RailAction::Address:
                OpenSpotlight();
                break;
            case RailAction::NewWindow:
                SpawnNewBrowserWindow(L"");
                break;
            case RailAction::Back:
                GoBack();
                break;
            case RailAction::Forward:
                GoForward();
                break;
            case RailAction::Reload:
                ReloadOrStop();
                break;
            case RailAction::DefaultBrowser:
                OpenDefaultAppsSettings(m_hwnd);
                break;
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
                } else if (isAddress || (item.action == RailAction::Reload && m_isLoading)) {
                    fg = kAccentFg;
                } else if (item.action == RailAction::DefaultBrowser && !hovered) {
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

        // Only fill WebView area before WebView2 finishes attaching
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

        if (self) {
            return self->HandleMessage(hwnd, msg, wParam, lParam);
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        switch (msg) {
            case WM_SIZE:
                ResizeWebView();
                if (m_spotlight && m_spotlight->IsVisible()) m_spotlight->Reposition();
                InvalidateRailOnly();
                return 0;

            case WM_MOVE:
                if (m_spotlight && m_spotlight->IsVisible()) m_spotlight->Reposition();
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
                if (ctrl && (wParam == 'L' || wParam == 'K')) {
                    OpenSpotlight();
                    return 0;
                }
                if (ctrl && wParam == 'N') {
                    SpawnNewBrowserWindow(L"");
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

    // Cached pure-GDI resources (zero per-frame heap allocations)
    HDC m_railBufferDc = nullptr;
    HBITMAP m_railBufferBmp = nullptr;
    int m_bufW = 0;
    int m_bufH = 0;
    HFONT m_iconFont = nullptr;
    HICON m_brandIcon = nullptr;
    HBRUSH m_railBgBrush = nullptr;
    HBRUSH m_divBrush = nullptr;
    HBRUSH m_hoverBrush = nullptr;
    HBRUSH m_accentBrush = nullptr;
    HBRUSH m_accentHoverBrush = nullptr;
    HBRUSH m_blackBrush = nullptr;

    CoreBridge m_core;
    std::unique_ptr<SpotlightWindow> m_spotlight;

    ICoreWebView2Environment* m_env = nullptr;
    ICoreWebView2Controller* m_controller = nullptr;
    ICoreWebView2* m_webview = nullptr;

    std::wstring m_initialUrl;
    std::wstring m_currentUrl;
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
        CoUninitialize();
        return 1;
    }

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    CoUninitialize();
    return static_cast<int>(msg.wParam);
}
