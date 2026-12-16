#include "shield_panel.h"

#include <algorithm>
#include <string>

namespace {

constexpr wchar_t kShieldPanelClass[] = L"NanamiShieldSlideout";

constexpr COLORREF kPanelBg = RGB(0x14, 0x15, 0x19);
constexpr COLORREF kCardBg = RGB(0x1B, 0x1D, 0x24);
constexpr COLORREF kCardHover = RGB(0x24, 0x28, 0x34);
constexpr COLORREF kBorderCol = RGB(0x27, 0x2A, 0x36);
constexpr COLORREF kAccentBg = RGB(0x1D, 0x37, 0x62);
constexpr COLORREF kAccentHover = RGB(0x25, 0x47, 0x7E);
constexpr COLORREF kAccentFg = RGB(0x4D, 0x9A, 0xFF);
constexpr COLORREF kMutedBtn = RGB(0x26, 0x29, 0x33);
constexpr COLORREF kTextPrimary = RGB(0xF3, 0xF4, 0xF8);
constexpr COLORREF kTextMuted = RGB(0x8E, 0x95, 0xA8);

HFONT CreateShieldFluentFont(int px) {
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

ShieldPanel::ShieldPanel(ToggleSiteCallback onToggle, UpdateListsCallback onUpdate, DismissCallback onDismiss)
    : m_onToggle(std::move(onToggle)), m_onUpdate(std::move(onUpdate)), m_onDismiss(std::move(onDismiss)) {}

ShieldPanel::~ShieldPanel() {
    if (m_headerFont) DeleteObject(m_headerFont);
    if (m_hostFont) DeleteObject(m_hostFont);
    if (m_bigNumFont) DeleteObject(m_bigNumFont);
    if (m_titleFont) DeleteObject(m_titleFont);
    if (m_subFont) DeleteObject(m_subFont);
    if (m_powerIconFont) DeleteObject(m_powerIconFont);
    if (m_smallIconFont) DeleteObject(m_smallIconFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_cardBrush) DeleteObject(m_cardBrush);
    if (m_cardHoverBrush) DeleteObject(m_cardHoverBrush);
    if (m_divBrush) DeleteObject(m_divBrush);
    if (m_accentBrush) DeleteObject(m_accentBrush);
    if (m_accentHoverBrush) DeleteObject(m_accentHoverBrush);
    if (m_mutedBtnBrush) DeleteObject(m_mutedBtnBrush);
    if (m_hwnd) DestroyWindow(m_hwnd);
}

int ShieldPanel::Scale(int px) const {
    return MulDiv(px, static_cast<int>(m_dpi), 96);
}

void ShieldPanel::RebuildResources() {
    if (m_resDpi == m_dpi && m_headerFont) return;
    m_resDpi = m_dpi;

    if (m_headerFont) DeleteObject(m_headerFont);
    if (m_hostFont) DeleteObject(m_hostFont);
    if (m_bigNumFont) DeleteObject(m_bigNumFont);
    if (m_titleFont) DeleteObject(m_titleFont);
    if (m_subFont) DeleteObject(m_subFont);
    if (m_powerIconFont) DeleteObject(m_powerIconFont);
    if (m_smallIconFont) DeleteObject(m_smallIconFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_cardBrush) DeleteObject(m_cardBrush);
    if (m_cardHoverBrush) DeleteObject(m_cardHoverBrush);
    if (m_divBrush) DeleteObject(m_divBrush);
    if (m_accentBrush) DeleteObject(m_accentBrush);
    if (m_accentHoverBrush) DeleteObject(m_accentHoverBrush);
    if (m_mutedBtnBrush) DeleteObject(m_mutedBtnBrush);

    m_headerFont = CreateFontW(-Scale(16), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    m_hostFont = CreateFontW(-Scale(12), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    m_bigNumFont = CreateFontW(-Scale(28), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    m_titleFont = CreateFontW(-Scale(13), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    m_subFont = CreateFontW(-Scale(11), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    m_powerIconFont = CreateShieldFluentFont(Scale(34));
    m_smallIconFont = CreateShieldFluentFont(Scale(11));

    m_bgBrush = CreateSolidBrush(kPanelBg);
    m_cardBrush = CreateSolidBrush(kCardBg);
    m_cardHoverBrush = CreateSolidBrush(kCardHover);
    m_divBrush = CreateSolidBrush(kBorderCol);
    m_accentBrush = CreateSolidBrush(kAccentBg);
    m_accentHoverBrush = CreateSolidBrush(kAccentHover);
    m_mutedBtnBrush = CreateSolidBrush(kMutedBtn);
}

bool ShieldPanel::Create(HINSTANCE hInstance, HWND owner) {
    m_owner = owner;
    m_dpi = GetDpiForWindow(owner);
    if (m_dpi == 0) m_dpi = 96;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DROPSHADOW;
    wc.lpfnWndProc = ShieldPanel::WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kShieldPanelClass;
    RegisterClassExW(&wc);

    m_hwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW,
        kShieldPanelClass,
        L"",
        WS_POPUP | WS_CLIPCHILDREN,
        0, 0, Scale(286), Scale(480),
        owner, nullptr, hInstance, this
    );
    if (!m_hwnd) return false;
    RebuildResources();
    return true;
}

void ShieldPanel::Reposition(int railWidthPx) {
    if (!m_hwnd || !m_owner) return;
    m_railWidth = railWidthPx;
    m_dpi = GetDpiForWindow(m_owner);
    if (m_dpi == 0) m_dpi = 96;
    RebuildResources();

    RECT client{};
    GetClientRect(m_owner, &client);
    POINT topLeft{ railWidthPx + 1, 0 };
    ClientToScreen(m_owner, &topLeft);

    int panelW = (std::min)(Scale(286), (std::max)(Scale(220), static_cast<int>(client.right - client.left) - railWidthPx - Scale(24)));
    int panelH = (std::max)(Scale(260), static_cast<int>(client.bottom - client.top));

    SetWindowPos(m_hwnd, HWND_TOP, topLeft.x, topLeft.y, panelW, panelH, SWP_NOACTIVATE);
    ComputeLayout();
}

void ShieldPanel::ComputeLayout() {
    RECT rc{};
    GetClientRect(m_hwnd, &rc);
    int w = rc.right - rc.left;
    int pad = Scale(14);

    int closeSz = Scale(28);
    m_closeRect = { w - pad - closeSz, Scale(12), w - pad, Scale(12) + closeSz };

    int pwrSz = Scale(88);
    int pwrX = (w - pwrSz) / 2;
    int pwrY = Scale(78);
    m_powerRect = { pwrX, pwrY, pwrX + pwrSz, pwrY + pwrSz };

    m_updateRect = { pad, Scale(292), w - pad, Scale(342) };
}

void ShieldPanel::Show(int railWidthPx, const std::wstring& host, bool paused, int blockedOnPage, int totalRules, bool updating) {
    if (!m_hwnd) return;
    if (IsWindowVisible(m_hwnd)) {
        Hide();
        return;
    }
    m_host = host;
    m_paused = paused;
    m_blockedOnPage = blockedOnPage;
    m_totalRules = totalRules;
    m_updating = updating;
    m_hovered = HitZone::None;
    m_isHiding = false;
    Reposition(railWidthPx);

    AnimateWindow(m_hwnd, 110, AW_SLIDE | AW_HOR_POSITIVE);
    SetForegroundWindow(m_hwnd);
    SetFocus(m_hwnd);
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void ShieldPanel::UpdateState(const std::wstring& host, bool paused, int blockedOnPage, int totalRules, bool updating) {
    m_host = host;
    m_paused = paused;
    m_blockedOnPage = blockedOnPage;
    m_totalRules = totalRules;
    m_updating = updating;
    if (IsVisible()) {
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }
}

void ShieldPanel::Hide() {
    if (!m_hwnd || !IsWindowVisible(m_hwnd) || m_isHiding) return;
    m_isHiding = true;
    ShowWindow(m_hwnd, SW_HIDE);
    if (m_onDismiss) m_onDismiss();
    m_isHiding = false;
}

bool ShieldPanel::IsVisible() const {
    return m_hwnd && IsWindowVisible(m_hwnd);
}

ShieldPanel::HitZone ShieldPanel::HitTest(int x, int y) const {
    auto inRect = [&](const RECT& r) { return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom; };
    if (inRect(m_closeRect)) return HitZone::Close;
    if (inRect(m_powerRect)) return HitZone::PowerBtn;
    if (inRect(m_updateRect)) return HitZone::UpdateBtn;
    return HitZone::None;
}

void ShieldPanel::Paint(HDC hdc) {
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

    // Header
    SetTextColor(hdc, kTextPrimary);
    RECT titleRc{ Scale(16), Scale(10), w - Scale(52), Scale(42) };
    DrawTextW(hdc, L"Ad Blocking", -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    if (m_hovered == HitZone::Close) {
        HGDIOBJ oldBr = SelectObject(hdc, m_cardHoverBrush);
        RoundRect(hdc, m_closeRect.left, m_closeRect.top, m_closeRect.right, m_closeRect.bottom, Scale(7), Scale(7));
        SelectObject(hdc, oldBr);
    }
    SelectObject(hdc, m_smallIconFont);
    SetTextColor(hdc, m_hovered == HitZone::Close ? kTextPrimary : kTextMuted);
    DrawTextW(hdc, L"\uE711", 1, &m_closeRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // Big uBO-style circular Power Button
    HBRUSH pwrBrush = m_paused
        ? (m_hovered == HitZone::PowerBtn ? m_cardHoverBrush : m_mutedBtnBrush)
        : (m_hovered == HitZone::PowerBtn ? m_accentHoverBrush : m_accentBrush);
    HGDIOBJ oldBr = SelectObject(hdc, pwrBrush);
    Ellipse(hdc, m_powerRect.left, m_powerRect.top, m_powerRect.right, m_powerRect.bottom);
    SelectObject(hdc, oldBr);

    SelectObject(hdc, m_powerIconFont);
    SetTextColor(hdc, m_paused ? kTextMuted : kAccentFg);
    RECT pwrGlyphRc = m_powerRect;
    DrawTextW(hdc, L"\uE7E8", 1, &pwrGlyphRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // Site status under power button
    std::wstring hostText = m_host.empty() ? L"No active site" : m_host;
    std::wstring stateText = m_host.empty()
        ? L"Protection ready"
        : (m_paused ? L"Paused on " + hostText : L"Active on " + hostText);
    SelectObject(hdc, m_hostFont);
    SetTextColor(hdc, m_paused ? kTextMuted : kTextPrimary);
    RECT stateRc{ Scale(14), m_powerRect.bottom + Scale(10), w - Scale(14), m_powerRect.bottom + Scale(30) };
    DrawTextW(hdc, stateText.c_str(), -1, &stateRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    // Blocked Counter Card
    RECT statsRc{ Scale(14), Scale(210), w - Scale(14), Scale(278) };
    oldBr = SelectObject(hdc, m_cardBrush);
    RoundRect(hdc, statsRc.left, statsRc.top, statsRc.right, statsRc.bottom, Scale(10), Scale(10));
    SelectObject(hdc, oldBr);

    std::wstring countStr = std::to_wstring(m_blockedOnPage);
    SelectObject(hdc, m_bigNumFont);
    SetTextColor(hdc, m_paused ? kTextMuted : kAccentFg);
    RECT numRc{ statsRc.left, statsRc.top + Scale(6), statsRc.right, statsRc.top + Scale(40) };
    DrawTextW(hdc, countStr.c_str(), -1, &numRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    std::wstring subStats = L"blocked on this page  |  " + std::to_wstring(m_totalRules) + L" rules";
    SelectObject(hdc, m_subFont);
    SetTextColor(hdc, kTextMuted);
    RECT subStatsRc{ statsRc.left + Scale(8), statsRc.top + Scale(42), statsRc.right - Scale(8), statsRc.bottom - Scale(6) };
    DrawTextW(hdc, subStats.c_str(), -1, &subStatsRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    // Update Filter Lists button
    oldBr = SelectObject(hdc, m_hovered == HitZone::UpdateBtn ? m_cardHoverBrush : m_cardBrush);
    RoundRect(hdc, m_updateRect.left, m_updateRect.top, m_updateRect.right, m_updateRect.bottom, Scale(10), Scale(10));
    SelectObject(hdc, oldBr);

    SelectObject(hdc, m_titleFont);
    SetTextColor(hdc, kTextPrimary);
    RECT upTitleRc{ m_updateRect.left + Scale(14), m_updateRect.top + Scale(7), m_updateRect.right - Scale(14), m_updateRect.top + Scale(26) };
    DrawTextW(hdc, m_updating ? L"Updating Filter Lists..." : L"Update Filter Lists", -1, &upTitleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, m_subFont);
    SetTextColor(hdc, kTextMuted);
    RECT upSubRc{ m_updateRect.left + Scale(14), m_updateRect.top + Scale(26), m_updateRect.right - Scale(14), m_updateRect.bottom - Scale(6) };
    DrawTextW(hdc, L"uBlock, EasyList, EasyPrivacy, Peter Lowe", -1, &upSubRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    // Footer
    RECT footerDiv{ Scale(14), h - Scale(46), w - Scale(14), h - Scale(45) };
    FillRect(hdc, &footerDiv, m_divBrush);

    RECT footerRc{ Scale(16), h - Scale(40), w - Scale(16), h - Scale(12) };
    SelectObject(hdc, m_subFont);
    SetTextColor(hdc, kTextMuted);
    DrawTextW(hdc, L"Native Nanami Filter Engine (Rust)", -1, &footerRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, oldFont);
    SelectObject(hdc, oldPen);
}

LRESULT CALLBACK ShieldPanel::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    ShieldPanel* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<ShieldPanel*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<ShieldPanel*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) return self->HandleMessage(hwnd, msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT ShieldPanel::HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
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
            HitZone hit = HitTest(x, y);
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
            if (m_hovered != HitZone::None) {
                m_hovered = HitZone::None;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;

        case WM_LBUTTONUP: {
            int x = static_cast<short>(LOWORD(lParam));
            int y = static_cast<short>(HIWORD(lParam));
            HitZone hit = HitTest(x, y);
            if (hit == HitZone::Close) {
                Hide();
            } else if (hit == HitZone::PowerBtn && !m_host.empty()) {
                if (m_onToggle) m_onToggle();
            } else if (hit == HitZone::UpdateBtn && !m_updating) {
                if (m_onUpdate) m_onUpdate();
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
