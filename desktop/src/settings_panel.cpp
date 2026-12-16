#include "settings_panel.h"

#include <dwmapi.h>
#include <algorithm>

namespace {

constexpr wchar_t kSettingsPanelClass[] = L"NanamiSettingsSlideout";

constexpr COLORREF kPanelBg = RGB(0x14, 0x15, 0x19);
constexpr COLORREF kRowBg = RGB(0x1B, 0x1D, 0x24);
constexpr COLORREF kRowHover = RGB(0x24, 0x28, 0x34);
constexpr COLORREF kBorderCol = RGB(0x27, 0x2A, 0x36);
constexpr COLORREF kAccentPill = RGB(0x1D, 0x2D, 0x47);
constexpr COLORREF kAccentFg = RGB(0x4D, 0x9A, 0xFF);
constexpr COLORREF kTextPrimary = RGB(0xF3, 0xF4, 0xF8);
constexpr COLORREF kTextMuted = RGB(0x8E, 0x95, 0xA8);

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
    if (m_titleFont) DeleteObject(m_titleFont);
    if (m_subFont) DeleteObject(m_subFont);
    if (m_iconFont) DeleteObject(m_iconFont);
    if (m_smallIconFont) DeleteObject(m_smallIconFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_rowBrush) DeleteObject(m_rowBrush);
    if (m_rowHoverBrush) DeleteObject(m_rowHoverBrush);
    if (m_divBrush) DeleteObject(m_divBrush);
    if (m_accentPillBrush) DeleteObject(m_accentPillBrush);
    if (m_hwnd) DestroyWindow(m_hwnd);
}

int SettingsPanel::Scale(int px) const {
    return MulDiv(px, static_cast<int>(m_dpi), 96);
}

void SettingsPanel::RebuildResources() {
    if (m_resDpi == m_dpi && m_headerFont) return;
    m_resDpi = m_dpi;

    if (m_headerFont) DeleteObject(m_headerFont);
    if (m_titleFont) DeleteObject(m_titleFont);
    if (m_subFont) DeleteObject(m_subFont);
    if (m_iconFont) DeleteObject(m_iconFont);
    if (m_smallIconFont) DeleteObject(m_smallIconFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_rowBrush) DeleteObject(m_rowBrush);
    if (m_rowHoverBrush) DeleteObject(m_rowHoverBrush);
    if (m_divBrush) DeleteObject(m_divBrush);
    if (m_accentPillBrush) DeleteObject(m_accentPillBrush);

    m_headerFont = CreateFontW(-Scale(16), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    m_titleFont = CreateFontW(-Scale(13), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    m_subFont = CreateFontW(-Scale(11), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    m_iconFont = CreatePanelFluentFont(Scale(15));
    m_smallIconFont = CreatePanelFluentFont(Scale(11));

    m_bgBrush = CreateSolidBrush(kPanelBg);
    m_rowBrush = CreateSolidBrush(kRowBg);
    m_rowHoverBrush = CreateSolidBrush(kRowHover);
    m_divBrush = CreateSolidBrush(kBorderCol);
    m_accentPillBrush = CreateSolidBrush(kAccentPill);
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
        0, 0, Scale(286), Scale(480),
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
    POINT topLeft{ railWidthPx + 1, 0 };
    ClientToScreen(m_owner, &topLeft);

    int panelW = (std::min)(Scale(292), (std::max)(Scale(220), static_cast<int>(client.right - client.left) - railWidthPx - Scale(24)));
    int panelH = (std::max)(Scale(240), static_cast<int>(client.bottom - client.top));

    SetWindowPos(m_hwnd, HWND_TOP, topLeft.x, topLeft.y, panelW, panelH, SWP_NOACTIVATE);
    ComputeLayout();
}

void SettingsPanel::ComputeLayout() {
    RECT rc{};
    GetClientRect(m_hwnd, &rc);
    int w = rc.right - rc.left;
    int pad = Scale(14);

    int closeSz = Scale(28);
    m_closeRect = { w - pad - closeSz, Scale(12), w - pad, Scale(12) + closeSz };

    m_rows.clear();
    int y = Scale(60);
    int rowH = Scale(56);
    int gap = Scale(8);

    m_rows.push_back({
        SettingsItemId::SetDefaultBrowser,
        L"\uE774",
        L"Default Browser",
        L"Set Nanami as your Windows default",
        { pad, y, w - pad, y + rowH }
    });
    y += rowH + gap;

    m_rows.push_back({
        SettingsItemId::CycleUserAgent,
        L"\uE77B",
        L"Broadcast Browser As",
        m_activeBrowserName + L" (click to switch)",
        { pad, y, w - pad, y + rowH }
    });
    y += rowH + gap;

    m_rows.push_back({
        SettingsItemId::NewWindow,
        L"\uE710",
        L"New Window",
        L"Open another window (Ctrl+N)",
        { pad, y, w - pad, y + rowH }
    });
}

void SettingsPanel::Show(int railWidthPx, const std::wstring& activeBrowserName) {
    if (!m_hwnd) return;
    if (IsWindowVisible(m_hwnd)) {
        Hide();
        return;
    }
    m_activeBrowserName = activeBrowserName;
    m_isHiding = false;
    m_hovered = SettingsItemId::None;
    Reposition(railWidthPx);

    AnimateWindow(m_hwnd, 110, AW_SLIDE | AW_HOR_POSITIVE);
    SetForegroundWindow(m_hwnd);
    SetFocus(m_hwnd);
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void SettingsPanel::UpdateActiveBrowser(const std::wstring& activeBrowserName) {
    m_activeBrowserName = activeBrowserName;
    if (IsVisible()) {
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }
}

void SettingsPanel::Hide() {
    if (!m_hwnd || !IsWindowVisible(m_hwnd) || m_isHiding) return;
    m_isHiding = true;
    ShowWindow(m_hwnd, SW_HIDE);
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

void SettingsPanel::Paint(HDC hdc) {
    RECT rc{};
    GetClientRect(m_hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;

    ComputeLayout();

    FillRect(hdc, &rc, m_bgBrush);
    RECT rightBorder{ w - 1, 0, w, h };
    FillRect(hdc, &rightBorder, m_divBrush);

    RECT hdrDiv{ 0, Scale(48), w - 1, Scale(49) };
    FillRect(hdc, &hdrDiv, m_divBrush);

    SetBkMode(hdc, TRANSPARENT);
    HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(NULL_PEN));
    HGDIOBJ oldFont = SelectObject(hdc, m_headerFont);

    SetTextColor(hdc, kTextPrimary);
    RECT titleRc{ Scale(16), Scale(10), w - Scale(52), Scale(42) };
    DrawTextW(hdc, L"Settings", -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    if (m_hovered == SettingsItemId::Close) {
        HGDIOBJ oldBr = SelectObject(hdc, m_rowHoverBrush);
        RoundRect(hdc, m_closeRect.left, m_closeRect.top, m_closeRect.right, m_closeRect.bottom, Scale(7), Scale(7));
        SelectObject(hdc, oldBr);
    }
    SelectObject(hdc, m_smallIconFont);
    SetTextColor(hdc, m_hovered == SettingsItemId::Close ? kTextPrimary : kTextMuted);
    DrawTextW(hdc, L"\uE711", 1, &m_closeRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    int radius = Scale(10);
    for (const auto& row : m_rows) {
        bool hov = (m_hovered == row.id);
        HGDIOBJ oldBr = SelectObject(hdc, hov ? m_rowHoverBrush : m_rowBrush);
        RoundRect(hdc, row.rect.left, row.rect.top, row.rect.right, row.rect.bottom, radius, radius);
        SelectObject(hdc, oldBr);

        int badgeSz = Scale(34);
        int bx = row.rect.left + Scale(10);
        int by = row.rect.top + ((row.rect.bottom - row.rect.top) - badgeSz) / 2;
        RECT badgeRc{ bx, by, bx + badgeSz, by + badgeSz };
        HGDIOBJ oldBadge = SelectObject(hdc, m_accentPillBrush);
        RoundRect(hdc, badgeRc.left, badgeRc.top, badgeRc.right, badgeRc.bottom, Scale(8), Scale(8));
        SelectObject(hdc, oldBadge);

        SelectObject(hdc, m_iconFont);
        SetTextColor(hdc, kAccentFg);
        DrawTextW(hdc, row.glyph, 1, &badgeRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        int textLeft = badgeRc.right + Scale(10);
        int textRight = row.rect.right - Scale(26);
        RECT rowTitleRc{ textLeft, row.rect.top + Scale(10), textRight, row.rect.top + Scale(30) };
        SelectObject(hdc, m_titleFont);
        SetTextColor(hdc, kTextPrimary);
        DrawTextW(hdc, row.title.c_str(), -1, &rowTitleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

        RECT rowSubRc{ textLeft, row.rect.top + Scale(30), textRight, row.rect.bottom - Scale(8) };
        SelectObject(hdc, m_subFont);
        SetTextColor(hdc, row.id == SettingsItemId::CycleUserAgent ? kAccentFg : kTextMuted);
        DrawTextW(hdc, row.subtitle.c_str(), -1, &rowSubRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

        RECT chevRc{ row.rect.right - Scale(24), row.rect.top, row.rect.right - Scale(8), row.rect.bottom };
        SelectObject(hdc, m_smallIconFont);
        SetTextColor(hdc, hov ? kTextPrimary : kTextMuted);
        DrawTextW(hdc, L"\uE76C", 1, &chevRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    RECT footerDiv{ Scale(14), h - Scale(46), w - Scale(14), h - Scale(45) };
    FillRect(hdc, &footerDiv, m_divBrush);

    RECT footerRc{ Scale(16), h - Scale(40), w - Scale(16), h - Scale(12) };
    SelectObject(hdc, m_subFont);
    SetTextColor(hdc, kTextMuted);
    DrawTextW(hdc, L"Search: Bing   |   Nanami Browser v0.2", -1, &footerRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, oldFont);
    SelectObject(hdc, oldPen);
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
            } else if (hit == SettingsItemId::CycleUserAgent) {
                // Keep panel open while cycling through browser presets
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
