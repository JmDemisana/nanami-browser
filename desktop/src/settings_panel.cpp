#include "settings_panel.h"
#include "build_info.h"

#include <algorithm>

namespace {

constexpr wchar_t kSettingsPanelClass[] = L"NanamiSettingsSlideout";

// Samsung One UI Dark palette
constexpr COLORREF kPanelBg = RGB(0x0D, 0x0E, 0x12);
constexpr COLORREF kCardBg = RGB(0x19, 0x1B, 0x22);
constexpr COLORREF kCardHover = RGB(0x22, 0x25, 0x2F);
constexpr COLORREF kDividerCol = RGB(0x26, 0x29, 0x34);
constexpr COLORREF kOneUiBlue = RGB(0x3E, 0x91, 0xFF);
constexpr COLORREF kSwitchOff = RGB(0x4A, 0x4E, 0x5C);
constexpr COLORREF kThumbWhite = RGB(0xFA, 0xFB, 0xFF);
constexpr COLORREF kTextPrimary = RGB(0xF5, 0xF6, 0xFA);
constexpr COLORREF kTextMuted = RGB(0x90, 0x97, 0xAA);

HFONT CreatePanelFluentFont(int px) {
    HFONT f = CreateFontW(
        -px, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe Fluent Icons"
    );
    if (!f) {
        f = CreateFontW(
            -px, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe MDL2 Assets"
        );
    }
    return f;
}

} // namespace

SettingsPanel::SettingsPanel(ActionCallback onAction, DismissCallback onDismiss)
    : m_onAction(std::move(onAction)), m_onDismiss(std::move(onDismiss)) {}

SettingsPanel::~SettingsPanel() {
    if (m_headerFont) DeleteObject(m_headerFont);
    if (m_sectionFont) DeleteObject(m_sectionFont);
    if (m_titleFont) DeleteObject(m_titleFont);
    if (m_subFont) DeleteObject(m_subFont);
    if (m_smallIconFont) DeleteObject(m_smallIconFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_cardBrush) DeleteObject(m_cardBrush);
    if (m_cardHoverBrush) DeleteObject(m_cardHoverBrush);
    if (m_divBrush) DeleteObject(m_divBrush);
    if (m_switchOnBrush) DeleteObject(m_switchOnBrush);
    if (m_switchOffBrush) DeleteObject(m_switchOffBrush);
    if (m_thumbBrush) DeleteObject(m_thumbBrush);
    if (m_hwnd) DestroyWindow(m_hwnd);
}

int SettingsPanel::Scale(int px) const {
    return MulDiv(px, static_cast<int>(m_dpi), 96);
}

void SettingsPanel::RebuildResources() {
    if (m_resDpi == m_dpi && m_headerFont) return;
    m_resDpi = m_dpi;

    if (m_headerFont) DeleteObject(m_headerFont);
    if (m_sectionFont) DeleteObject(m_sectionFont);
    if (m_titleFont) DeleteObject(m_titleFont);
    if (m_subFont) DeleteObject(m_subFont);
    if (m_smallIconFont) DeleteObject(m_smallIconFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_cardBrush) DeleteObject(m_cardBrush);
    if (m_cardHoverBrush) DeleteObject(m_cardHoverBrush);
    if (m_divBrush) DeleteObject(m_divBrush);
    if (m_switchOnBrush) DeleteObject(m_switchOnBrush);
    if (m_switchOffBrush) DeleteObject(m_switchOffBrush);
    if (m_thumbBrush) DeleteObject(m_thumbBrush);

    m_headerFont = CreateFontW(-Scale(17), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    m_sectionFont = CreateFontW(-Scale(11), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    m_titleFont = CreateFontW(-Scale(13), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    m_subFont = CreateFontW(-Scale(11), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    m_smallIconFont = CreatePanelFluentFont(Scale(11));

    m_bgBrush = CreateSolidBrush(kPanelBg);
    m_cardBrush = CreateSolidBrush(kCardBg);
    m_cardHoverBrush = CreateSolidBrush(kCardHover);
    m_divBrush = CreateSolidBrush(kDividerCol);
    m_switchOnBrush = CreateSolidBrush(kOneUiBlue);
    m_switchOffBrush = CreateSolidBrush(kSwitchOff);
    m_thumbBrush = CreateSolidBrush(kThumbWhite);
}

bool SettingsPanel::Create(HINSTANCE hInstance, HWND owner) {
    m_owner = owner;
    m_dpi = GetDpiForWindow(owner);
    if (m_dpi == 0) m_dpi = 96;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DROPSHADOW;
    wc.lpfnWndProc = SettingsPanel::WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kSettingsPanelClass;
    RegisterClassExW(&wc);

    m_hwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW,
        kSettingsPanelClass,
        L"",
        WS_POPUP | WS_CLIPCHILDREN,
        0, 0, Scale(296), Scale(480),
        owner, nullptr, hInstance, this
    );
    if (!m_hwnd) return false;

    RebuildResources();
    return true;
}

void SettingsPanel::Reposition(int railWidthPx) {
    if (!m_hwnd || !m_owner) return;
    m_railWidth = railWidthPx;
    m_dpi = GetDpiForWindow(m_owner);
    if (m_dpi == 0) m_dpi = 96;
    RebuildResources();

    RECT client{};
    GetClientRect(m_owner, &client);
    int panelW = (std::min)(Scale(296), (std::max)(Scale(226), static_cast<int>(client.right - client.left) - railWidthPx - Scale(24)));
    int panelH = (std::max)(Scale(280), static_cast<int>(client.bottom - client.top));
    POINT topLeft{ m_rightSide ? ((client.right - client.left) - railWidthPx - 1 - panelW) : (railWidthPx + 1), 0 };
    ClientToScreen(m_owner, &topLeft);

    SetWindowPos(m_hwnd, HWND_TOP, topLeft.x, topLeft.y, panelW, panelH, SWP_NOACTIVATE);
    ComputeLayout();
}

void SettingsPanel::ComputeLayout() {
    RECT rc{};
    GetClientRect(m_hwnd, &rc);
    int w = rc.right - rc.left;
    int pad = Scale(14);
    int rowH = Scale(48);

    int closeSz = Scale(28);
    m_closeRect = { w - pad - closeSz, Scale(12), w - pad, Scale(12) + closeSz };

    m_rows.clear();

    // Group 0: Identity (Mobile Site toggle + Device User Agent + Broadcast Browser As)
    int g0Top = Scale(68);
    m_group0Rect = { pad, g0Top, w - pad, g0Top + rowH * 3 };
    m_rows.push_back({
        SettingsItemId::ToggleMobileSite,
        L"Mobile site",
        m_mobileSiteMode ? L"Requesting mobile pages" : L"Requesting desktop pages",
        m_mobileSiteMode, 0, true, false,
        { pad, g0Top, w - pad, g0Top + rowH }
    });
    m_rows.push_back({
        SettingsItemId::CycleDeviceUa,
        L"Change user agent",
        m_deviceName,
        true, 0, false, false,
        { pad, g0Top + rowH, w - pad, g0Top + rowH * 2 }
    });
    m_rows.push_back({
        SettingsItemId::CycleBrowserAs,
        L"Broadcast browser as",
        m_browserName,
        true, 0, false, true,
        { pad, g0Top + rowH * 2, w - pad, g0Top + rowH * 3 }
    });

    // Group 1: General (Sidebar position + Default Browser + Allow Antigravity + Check for Updates + Install Latest Rotator + New Window)
    int g1Top = m_group0Rect.bottom + Scale(24);
    m_group1Rect = { pad, g1Top, w - pad, g1Top + rowH * 6 };
    m_rows.push_back({
        SettingsItemId::ToggleSidebarSide,
        L"Sidebar position",
        m_sidebarOnRight ? L"Right side" : L"Left side",
        true, 1, true, false,
        { pad, g1Top, w - pad, g1Top + rowH }
    });
    m_rows.push_back({
        SettingsItemId::SetDefaultBrowser,
        L"Default browser",
        L"Set Nanami as your Windows default",
        false, 1, false, false,
        { pad, g1Top + rowH, w - pad, g1Top + rowH * 2 }
    });
    m_rows.push_back({
        SettingsItemId::ToggleAgentBridge,
        L"Allow Antigravity control",
        m_agentBridgeEnabled ? L"Ready: just ask Antigravity in chat" : L"Turned off",
        m_agentBridgeEnabled, 1, false, false,
        { pad, g1Top + rowH * 2, w - pad, g1Top + rowH * 3 }
    });
    m_rows.push_back({
        SettingsItemId::CheckUpdates,
        L"Check for updates",
        L"Install latest stable release",
        false, 1, false, false,
        { pad, g1Top + rowH * 3, w - pad, g1Top + rowH * 4 }
    });
    m_rows.push_back({
        SettingsItemId::InstallRotator,
        L"Install latest rotator",
        m_buildLabel,
        true, 1, false, false,
        { pad, g1Top + rowH * 4, w - pad, g1Top + rowH * 5 }
    });
    m_rows.push_back({
        SettingsItemId::NewWindow,
        L"New window",
        L"Open a separate browser window (Ctrl+N)",
        false, 1, false, true,
        { pad, g1Top + rowH * 5, w - pad, g1Top + rowH * 6 }
    });
}

void SettingsPanel::Show(int railWidthPx, const std::wstring& deviceName, const std::wstring& browserName, bool mobileSiteMode, bool agentBridgeEnabled, bool sidebarOnRight, const std::wstring& buildLabel) {
    if (!m_hwnd) return;
    if (IsWindowVisible(m_hwnd)) {
        Hide();
        return;
    }
    m_deviceName = deviceName;
    m_browserName = browserName;
    m_mobileSiteMode = mobileSiteMode;
    m_agentBridgeEnabled = agentBridgeEnabled;
    m_sidebarOnRight = sidebarOnRight;
    m_rightSide = sidebarOnRight;
    m_buildLabel = buildLabel;
    m_isHiding = false;
    m_hovered = SettingsItemId::None;
    Reposition(railWidthPx);

    AnimateWindow(m_hwnd, 110, AW_SLIDE | (m_rightSide ? AW_HOR_NEGATIVE : AW_HOR_POSITIVE));
    SetForegroundWindow(m_hwnd);
    SetFocus(m_hwnd);
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void SettingsPanel::UpdateState(const std::wstring& deviceName, const std::wstring& browserName, bool mobileSiteMode, bool agentBridgeEnabled, bool sidebarOnRight) {
    m_deviceName = deviceName;
    m_browserName = browserName;
    m_mobileSiteMode = mobileSiteMode;
    m_agentBridgeEnabled = agentBridgeEnabled;
    m_sidebarOnRight = sidebarOnRight;
    m_rightSide = sidebarOnRight;
    if (IsVisible()) {
        Reposition(m_railWidth);
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }
}

void SettingsPanel::Hide() {
    if (!m_hwnd || !IsWindowVisible(m_hwnd) || m_isHiding) return;
    m_isHiding = true;
    m_lastHideTick = GetTickCount64();
    AnimateWindow(m_hwnd, 95, AW_HIDE | AW_SLIDE | (m_rightSide ? AW_HOR_POSITIVE : AW_HOR_NEGATIVE));
    if (IsWindowVisible(m_hwnd)) ShowWindow(m_hwnd, SW_HIDE);
    m_lastHideTick = GetTickCount64();
    if (m_onDismiss) m_onDismiss();
    m_isHiding = false;
}

bool SettingsPanel::IsVisible() const {
    return m_hwnd && IsWindowVisible(m_hwnd);
}

SettingsItemId SettingsPanel::HitTest(int x, int y) const {
    if (x >= m_closeRect.left && x <= m_closeRect.right && y >= m_closeRect.top && y <= m_closeRect.bottom) {
        return SettingsItemId::Close;
    }
    for (const auto& row : m_rows) {
        if (x >= row.rect.left && x <= row.rect.right && y >= row.rect.top && y <= row.rect.bottom) {
            return row.id;
        }
    }
    return SettingsItemId::None;
}

void SettingsPanel::Paint(HDC screenDc) {
    RECT rc{};
    GetClientRect(m_hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;

    HDC hdc = m_buf.Begin(screenDc, w, h);
    ComputeLayout();

    FillRect(hdc, &rc, m_bgBrush);
    RECT rightBorder{ w - 1, 0, w, h };
    FillRect(hdc, &rightBorder, m_divBrush);

    SetBkMode(hdc, TRANSPARENT);
    HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(NULL_PEN));
    HGDIOBJ oldFont = SelectObject(hdc, m_headerFont);

    // Header
    SetTextColor(hdc, kTextPrimary);
    RECT titleRc{ Scale(16), Scale(12), w - Scale(52), Scale(42) };
    DrawTextW(hdc, L"Settings", -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    if (m_hovered == SettingsItemId::Close) {
        FillSmoothRoundRect(hdc, m_closeRect, static_cast<float>(Scale(8)), kCardHover);
    }
    SelectObject(hdc, m_smallIconFont);
    SetTextColor(hdc, m_hovered == SettingsItemId::Close ? kTextPrimary : kTextMuted);
    DrawTextW(hdc, L"\uE711", 1, &m_closeRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // Section labels (One UI style)
    SelectObject(hdc, m_sectionFont);
    SetTextColor(hdc, kTextMuted);
    RECT sec0{ Scale(22), m_group0Rect.top - Scale(20), w - Scale(16), m_group0Rect.top - Scale(4) };
    DrawTextW(hdc, L"Identity", -1, &sec0, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    RECT sec1{ Scale(22), m_group1Rect.top - Scale(20), w - Scale(16), m_group1Rect.top - Scale(4) };
    DrawTextW(hdc, L"General", -1, &sec1, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    float cardR = static_cast<float>(Scale(16));
    FillSmoothRoundRect(hdc, m_group0Rect, cardR, kCardBg);
    FillSmoothRoundRect(hdc, m_group1Rect, cardR, kCardBg);

    for (const auto& row : m_rows) {
        bool hov = (m_hovered == row.id);
        if (hov) {
            if (!row.isFirstInGroup && !row.isLastInGroup) {
                FillRect(hdc, &row.rect, m_cardHoverBrush);
            } else {
                FillSmoothRoundRect(hdc, row.rect, cardR, kCardHover);
                if (row.isFirstInGroup) {
                    RECT sq{ row.rect.left, row.rect.bottom - Scale(10), row.rect.right, row.rect.bottom };
                    FillRect(hdc, &sq, m_cardHoverBrush);
                } else if (row.isLastInGroup) {
                    RECT sq{ row.rect.left, row.rect.top, row.rect.right, row.rect.top + Scale(10) };
                    FillRect(hdc, &sq, m_cardHoverBrush);
                }
            }
        }

        if (!row.isFirstInGroup) {
            RECT div{ row.rect.left + Scale(16), row.rect.top, row.rect.right - Scale(16), row.rect.top + 1 };
            FillRect(hdc, &div, m_divBrush);
        }

        bool isSwitch = (row.id == SettingsItemId::ToggleAgentBridge || row.id == SettingsItemId::ToggleMobileSite);
        int rightPad = isSwitch ? Scale(62) : Scale(34);
        RECT rTitle{ row.rect.left + Scale(16), row.rect.top + Scale(7), row.rect.right - rightPad, row.rect.top + Scale(25) };
        SelectObject(hdc, m_titleFont);
        SetTextColor(hdc, kTextPrimary);
        DrawTextW(hdc, row.title.c_str(), -1, &rTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

        RECT rSub{ row.rect.left + Scale(16), row.rect.top + Scale(25), row.rect.right - rightPad, row.rect.bottom - Scale(6) };
        SelectObject(hdc, m_subFont);
        SetTextColor(hdc, row.accentSubtitle ? kOneUiBlue : kTextMuted);
        DrawTextW(hdc, row.subtitle.c_str(), -1, &rSub, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

        if (isSwitch) {
            bool onState = (row.id == SettingsItemId::ToggleMobileSite) ? m_mobileSiteMode : m_agentBridgeEnabled;
            int swW = Scale(38);
            int swH = Scale(22);
            int swX = row.rect.right - Scale(14) - swW;
            int swY = row.rect.top + ((row.rect.bottom - row.rect.top) - swH) / 2;
            DrawOneUiToggle(hdc, { swX, swY, swX + swW, swY + swH }, onState, kOneUiBlue, kSwitchOff, kThumbWhite, Scale(3));
        } else {
            RECT chevRc{ row.rect.right - Scale(28), row.rect.top, row.rect.right - Scale(10), row.rect.bottom };
            SelectObject(hdc, m_smallIconFont);
            SetTextColor(hdc, hov ? kTextPrimary : kTextMuted);
            DrawTextW(hdc, L"\uE76C", 1, &chevRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
    }

    // Subtle installed build footer at the bottom of Settings
    std::wstring verFooter = L"Nanami Browser  \u2022  " + m_buildLabel + L" (" + std::to_wstring(NANAMI_BUILD_CODE) + L")";
    SelectObject(hdc, m_subFont);
    SetTextColor(hdc, kTextMuted);
    int footY = (std::max)(static_cast<int>(m_group1Rect.bottom) + Scale(14), h - Scale(34));
    RECT footRc{ Scale(14), footY, w - Scale(14), footY + Scale(22) };
    DrawTextW(hdc, verFooter.c_str(), -1, &footRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    SelectObject(hdc, oldFont);
    SelectObject(hdc, oldPen);
    m_buf.End(screenDc, w, h);
}

LRESULT CALLBACK SettingsPanel::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    SettingsPanel* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<SettingsPanel*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<SettingsPanel*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) return self->HandleMessage(hwnd, msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT SettingsPanel::HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_ACTIVATE:
            if (LOWORD(wParam) == WA_INACTIVE) Hide();
            return 0;

        case WM_KILLFOCUS:
            Hide();
            return 0;

        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                Hide();
                return 0;
            }
            break;

        case WM_MOUSEMOVE: {
            int x = static_cast<short>(LOWORD(lParam));
            int y = static_cast<short>(HIWORD(lParam));
            SettingsItemId hit = HitTest(x, y);
            if (hit != m_hovered) {
                m_hovered = hit;
                InvalidateRect(hwnd, nullptr, FALSE);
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
            if (m_hovered != SettingsItemId::None) {
                m_hovered = SettingsItemId::None;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;

        case WM_LBUTTONUP: {
            int x = static_cast<short>(LOWORD(lParam));
            int y = static_cast<short>(HIWORD(lParam));
            SettingsItemId hit = HitTest(x, y);
            if (hit == SettingsItemId::Close) {
                Hide();
            } else if (hit == SettingsItemId::ToggleMobileSite || hit == SettingsItemId::CycleDeviceUa || hit == SettingsItemId::CycleBrowserAs || hit == SettingsItemId::ToggleAgentBridge || hit == SettingsItemId::ToggleSidebarSide) {
                if (m_onAction) m_onAction(hit);
            } else if (hit != SettingsItemId::None) {
                Hide();
                if (m_onAction) m_onAction(hit);
            }
            return 0;
        }

        case WM_ERASEBKGND:
            return 1;

        case WM_PRINTCLIENT:
            Paint(reinterpret_cast<HDC>(wParam));
            return 0;

        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC hdc = BeginPaint(hwnd, &ps);
            Paint(hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
