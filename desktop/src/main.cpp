#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <commctrl.h>

#include <WebView2.h>

#include <algorithm>
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "core_bridge.h"
#include "default_browser.h"
#include "spotlight.h"
#include "start_page.h"

namespace {

constexpr wchar_t kMainClassName[] = L"NanamiBrowserMainWindow";
constexpr UINT WM_APP_OPEN_SPOTLIGHT = WM_APP + 1;
constexpr UINT WM_APP_SPAWN_WINDOW = WM_APP + 2;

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

void AddRoundedRect(Gdiplus::GraphicsPath& path, Gdiplus::RectF r, float radius) {
    float d = radius * 2.0f;
    path.AddArc(r.X, r.Y, d, d, 180.0f, 90.0f);
    path.AddArc(r.X + r.Width - d, r.Y, d, d, 270.0f, 90.0f);
    path.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0.0f, 90.0f);
    path.AddArc(r.X, r.Y + r.Height - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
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
    const wchar_t* label;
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
        if (m_webview) m_webview->Release();
        if (m_controller) {
            m_controller->Close();
            m_controller->Release();
        }
        if (m_env) m_env->Release();
    }

    bool Create() {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = BrowserWindow::WndProc;
        wc.hInstance = m_hInstance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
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

    HWND Handle() const { return m_hwnd; }

private:
    int Scale(int px) const { return MulDiv(px, static_cast<int>(m_dpi), 96); }
    int RailWidth() const { return m_compactRail ? Scale(52) : Scale(78); }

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

        // Match dark OLED canvas before first paint
        ICoreWebView2Controller2* ctrl2 = nullptr;
        if (SUCCEEDED(m_controller->QueryInterface(IID_PPV_ARGS(&ctrl2))) && ctrl2) {
            COREWEBVIEW2_COLOR bg{ 255, 0x0A, 0x0A, 0x0D };
            ctrl2->put_DefaultBackgroundColor(bg);
            ctrl2->Release();
        }

        EventRegistrationToken token{};

        auto* navStart = MakeCallback<
            ICoreWebView2NavigationStartingEventHandler,
            ICoreWebView2*,
            ICoreWebView2NavigationStartingEventArgs*
        >([this](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs*) -> HRESULT {
            m_isLoading = true;
            InvalidateRailAndBar();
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
            InvalidateRailAndBar();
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
            InvalidateRailAndBar();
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
            InvalidateRailAndBar();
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

        // Intercept target="_blank" / middle-click and open a new Nanami Browser window!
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

        // Receive click from Start Page Spotlight button
        auto* webMsg = MakeCallback<
            ICoreWebView2WebMessageReceivedEventHandler,
            ICoreWebView2*,
            ICoreWebView2WebMessageReceivedEventArgs*
        >([this](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
            LPWSTR msg = nullptr;
            if (SUCCEEDED(args->TryGetWebMessageAsString(&msg)) && msg) {
                if (wcscmp(msg, L"open-spotlight") == 0) {
                    PostMessageW(m_hwnd, WM_APP_OPEN_SPOTLIGHT, 0, 0);
                }
                CoTaskMemFree(msg);
            }
            return S_OK;
        });
        m_webview->add_WebMessageReceived(webMsg, &token);
        webMsg->Release();

        // Global shortcuts even while WebView2 holds keyboard focus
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
                ToggleCompactRail();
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
        InvalidateRailAndBar();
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
                SetWindowTextW(m_hwnd, (t + L" | Nanami Browser").c_str());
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

    void ToggleCompactRail() {
        m_compactRail = !m_compactRail;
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
        int topPad = m_isLoading ? Scale(2) : 0;
        if (m_controller) {
            RECT bounds{ railW + 1, topPad, rc.right, rc.bottom };
            m_controller->put_Bounds(bounds);
        }
        ComputeRailLayout(rc.bottom - rc.top);
    }

    void InvalidateRailAndBar() {
        if (!m_hwnd) return;
        RECT rc{};
        GetClientRect(m_hwnd, &rc);
        RECT railRect{ 0, 0, RailWidth() + 2, rc.bottom };
        InvalidateRect(m_hwnd, &railRect, FALSE);
        RECT topBar{ RailWidth(), 0, rc.right, Scale(4) };
        InvalidateRect(m_hwnd, &topBar, FALSE);
        ResizeWebView();
    }

    void ComputeRailLayout(int height) {
        m_railItems.clear();
        int railW = RailWidth();
        int padX = Scale(8);
        int y = Scale(12);

        // Brand badge
        int brandSize = m_compactRail ? Scale(34) : Scale(44);
        int brandX = (railW - brandSize) / 2;
        m_railItems.push_back({ RailAction::Brand, L"Nanami", { brandX, y, brandX + brandSize, y + brandSize } });
        y += brandSize + Scale(16);

        int itemH = m_compactRail ? Scale(38) : Scale(54);
        int gap = Scale(6);

        auto pushItem = [&](RailAction action, const wchar_t* label) {
            m_railItems.push_back({ action, label, { padX, y, railW - padX, y + itemH } });
            y += itemH + gap;
        };

        pushItem(RailAction::Address, L"Go");
        pushItem(RailAction::NewWindow, L"New");
        pushItem(RailAction::Back, L"Back");
        pushItem(RailAction::Forward, L"Next");
        pushItem(RailAction::Reload, m_isLoading ? L"Stop" : L"Reload");

        // Bottom rail item: Default Browser quick settings
        int bottomH = m_compactRail ? Scale(36) : Scale(48);
        int bottomY = (std::max)(y + Scale(12), height - bottomH - Scale(12));
        m_railItems.push_back({
            RailAction::DefaultBrowser,
            L"Default",
            { padX, bottomY, railW - padX, bottomY + bottomH }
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
                ToggleCompactRail();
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

    void DrawRailIcon(Gdiplus::Graphics& g, RailAction action, float cx, float cy, Gdiplus::Color color) const {
        float s = static_cast<float>(Scale(8));
        Gdiplus::Pen pen(color, static_cast<Gdiplus::REAL>(Scale(2)));
        pen.SetStartCap(Gdiplus::LineCapRound);
        pen.SetEndCap(Gdiplus::LineCapRound);
        pen.SetLineJoin(Gdiplus::LineJoinRound);

        switch (action) {
            case RailAction::Address: {
                float r = s * 0.72f;
                g.DrawEllipse(&pen, cx - r - 1.5f, cy - r - 1.5f, r * 2.0f, r * 2.0f);
                g.DrawLine(&pen, cx + r * 0.52f, cy + r * 0.52f, cx + s * 1.05f, cy + s * 1.05f);
                break;
            }
            case RailAction::NewWindow: {
                g.DrawLine(&pen, cx - s * 0.85f, cy, cx + s * 0.85f, cy);
                g.DrawLine(&pen, cx, cy - s * 0.85f, cx, cy + s * 0.85f);
                break;
            }
            case RailAction::Back: {
                Gdiplus::PointF pts[3] = {
                    { cx + s * 0.35f, cy - s * 0.75f },
                    { cx - s * 0.45f, cy },
                    { cx + s * 0.35f, cy + s * 0.75f }
                };
                g.DrawLines(&pen, pts, 3);
                break;
            }
            case RailAction::Forward: {
                Gdiplus::PointF pts[3] = {
                    { cx - s * 0.35f, cy - s * 0.75f },
                    { cx + s * 0.45f, cy },
                    { cx - s * 0.35f, cy + s * 0.75f }
                };
                g.DrawLines(&pen, pts, 3);
                break;
            }
            case RailAction::Reload: {
                if (m_isLoading) {
                    g.DrawLine(&pen, cx - s * 0.65f, cy - s * 0.65f, cx + s * 0.65f, cy + s * 0.65f);
                    g.DrawLine(&pen, cx + s * 0.65f, cy - s * 0.65f, cx - s * 0.65f, cy + s * 0.65f);
                } else {
                    float r = s * 0.8f;
                    g.DrawArc(&pen, cx - r, cy - r, r * 2.0f, r * 2.0f, -45.0f, 290.0f);
                    g.DrawLine(&pen, cx + r * 0.65f, cy - r * 0.85f, cx + r * 0.85f, cy - r * 0.2f);
                    g.DrawLine(&pen, cx + r * 0.85f, cy - r * 0.2f, cx + r * 0.2f, cy - r * 0.25f);
                }
                break;
            }
            case RailAction::DefaultBrowser: {
                // Minimal star/globe check icon
                float r = s * 0.82f;
                g.DrawEllipse(&pen, cx - r, cy - r, r * 2.0f, r * 2.0f);
                g.DrawLine(&pen, cx - r, cy, cx + r, cy);
                g.DrawEllipse(&pen, cx - r * 0.45f, cy - r, r * 0.9f, r * 2.0f);
                break;
            }
            default:
                break;
        }
    }

    void Paint(HDC hdc) {
        RECT rc{};
        GetClientRect(m_hwnd, &rc);
        int w = rc.right - rc.left;
        int h = rc.bottom - rc.top;
        if (w <= 0 || h <= 0) return;

        int railW = RailWidth();
        ComputeRailLayout(h);

        // Paint only the sidebar rail + top loading bar into an offscreen buffer
        Gdiplus::Bitmap buffer(railW + 2, h, PixelFormat32bppARGB);
        Gdiplus::Graphics g(&buffer);
        g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

        // OLED pitch-dark rail matching Nanami Movies / Nanami Anime
        g.Clear(Gdiplus::Color(255, 0x0A, 0x0A, 0x0D));

        // 1px vertical divider
        Gdiplus::SolidBrush divBrush(Gdiplus::Color(255, 0x1A, 0x1A, 0x22));
        g.FillRectangle(&divBrush, railW, 0, 1, h);

        Gdiplus::Font brandFont(L"Segoe UI", static_cast<Gdiplus::REAL>(Scale(m_compactRail ? 16 : 20)), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::Font labelFont(L"Segoe UI", static_cast<Gdiplus::REAL>(Scale(10)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);

        Gdiplus::StringFormat centerFmt;
        centerFmt.SetAlignment(Gdiplus::StringAlignmentCenter);
        centerFmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);

        for (const auto& item : m_railItems) {
            bool hovered = (item.action == m_hoveredAction);
            bool enabled = true;
            if (item.action == RailAction::Back) enabled = m_canGoBack;
            if (item.action == RailAction::Forward) enabled = m_canGoForward;

            Gdiplus::RectF r(
                static_cast<Gdiplus::REAL>(item.rect.left),
                static_cast<Gdiplus::REAL>(item.rect.top),
                static_cast<Gdiplus::REAL>(item.rect.right - item.rect.left),
                static_cast<Gdiplus::REAL>(item.rect.bottom - item.rect.top)
            );

            if (item.action == RailAction::Brand) {
                Gdiplus::GraphicsPath p;
                AddRoundedRect(p, r, static_cast<Gdiplus::REAL>(Scale(11)));
                Gdiplus::SolidBrush bg(hovered ? Gdiplus::Color(68, 0x10, 0xB9, 0x81) : Gdiplus::Color(42, 0x10, 0xB9, 0x81));
                g.FillPath(&bg, &p);
                Gdiplus::Pen border(Gdiplus::Color(115, 0x10, 0xB9, 0x81), 1.0f);
                g.DrawPath(&border, &p);
                Gdiplus::SolidBrush fg(Gdiplus::Color(255, 0x10, 0xB9, 0x81));
                g.DrawString(L"N", -1, &brandFont, r, &centerFmt, &fg);
                continue;
            }

            // Highlight pill
            bool accent = (item.action == RailAction::Address);
            if (hovered && enabled) {
                Gdiplus::GraphicsPath p;
                AddRoundedRect(p, r, static_cast<Gdiplus::REAL>(Scale(10)));
                Gdiplus::SolidBrush bg(accent ? Gdiplus::Color(52, 0x10, 0xB9, 0x81) : Gdiplus::Color(22, 255, 255, 255));
                g.FillPath(&bg, &p);
            } else if (accent) {
                Gdiplus::GraphicsPath p;
                AddRoundedRect(p, r, static_cast<Gdiplus::REAL>(Scale(10)));
                Gdiplus::SolidBrush bg(Gdiplus::Color(30, 0x10, 0xB9, 0x81));
                g.FillPath(&bg, &p);
            }

            Gdiplus::Color fgColor = Gdiplus::Color(255, 0xD5, 0xD7, 0xDF);
            if (!enabled) {
                fgColor = Gdiplus::Color(90, 0x8A, 0x8E, 0x9E);
            } else if (accent) {
                fgColor = Gdiplus::Color(255, 0x10, 0xB9, 0x81);
            } else if (hovered) {
                fgColor = Gdiplus::Color(255, 255, 255, 255);
            }

            float cx = r.X + r.Width * 0.5f;
            float iconCy = m_compactRail ? (r.Y + r.Height * 0.5f) : (r.Y + r.Height * 0.36f);
            DrawRailIcon(g, item.action, cx, iconCy, fgColor);

            if (!m_compactRail) {
                Gdiplus::RectF textRect(r.X, r.Y + r.Height * 0.58f, r.Width, r.Height * 0.38f);
                Gdiplus::SolidBrush textBrush(fgColor);
                g.DrawString(item.label, -1, &labelFont, textRect, &centerFmt, &textBrush);
            }
        }

        Gdiplus::Graphics screen(hdc);
        screen.DrawImage(&buffer, 0, 0);

        // Background behind WebView2 + subtle emerald loading bar
        RECT webBg{ railW + 1, 0, w, h };
        HBRUSH darkBrush = CreateSolidBrush(RGB(0x0A, 0x0A, 0x0D));
        FillRect(hdc, &webBg, darkBrush);
        DeleteObject(darkBrush);

        if (m_isLoading) {
            RECT prog{ railW + 1, 0, w, Scale(2) };
            HBRUSH accentBrush = CreateSolidBrush(RGB(0x10, 0xB9, 0x81));
            FillRect(hdc, &prog, accentBrush);
            DeleteObject(accentBrush);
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
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;

            case WM_MOVE:
                if (m_spotlight && m_spotlight->IsVisible()) m_spotlight->Reposition();
                return 0;

            case WM_DPICHANGED: {
                m_dpi = HIWORD(wParam);
                auto* suggested = reinterpret_cast<RECT*>(lParam);
                SetWindowPos(
                    hwnd, nullptr,
                    suggested->left, suggested->top,
                    suggested->right - suggested->left, suggested->bottom - suggested->top,
                    SWP_NOZORDER | SWP_NOACTIVATE
                );
                ResizeWebView();
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }

            case WM_MOUSEMOVE: {
                int x = static_cast<short>(LOWORD(lParam));
                int y = static_cast<short>(HIWORD(lParam));
                RailAction hit = HitTestRail(x, y);
                if (hit != m_hoveredAction) {
                    m_hoveredAction = hit;
                    RECT railRect{ 0, 0, RailWidth() + 2, 4096 };
                    InvalidateRect(hwnd, &railRect, FALSE);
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
                    RECT railRect{ 0, 0, RailWidth() + 2, 4096 };
                    InvalidateRect(hwnd, &railRect, FALSE);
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
                    ToggleCompactRail();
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
    UINT m_dpi = 96;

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
    bool m_compactRail = false;
    bool m_trackingMouse = false;
    RailAction m_hoveredAction = RailAction::None;
    std::vector<RailItem> m_railItems;
};

} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    INITCOMMONCONTROLSEX icc{ sizeof(icc), ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);

    Gdiplus::GdiplusStartupInput gdipInput;
    ULONG_PTR gdipToken = 0;
    Gdiplus::GdiplusStartup(&gdipToken, &gdipInput, nullptr);

    // Keep HKCU default-browser registration fresh on every launch (instant, no admin needed)
    RegisterDefaultBrowserHKCU();

    // Parse optional CLI URL or --register-default flag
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
