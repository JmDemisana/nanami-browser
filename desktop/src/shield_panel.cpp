#include "shield_panel.h"

#include <algorithm>
#include <string>

namespace {

constexpr wchar_t kShieldPanelClass[] = L"NanamiShieldSlideout";

// Samsung One UI Dark palette
constexpr COLORREF kPanelBg = RGB(0x0D, 0x0E, 0x12);
constexpr COLORREF kCardBg = RGB(0x19, 0x1B, 0x22);
constexpr COLORREF kCardHover = RGB(0x22, 0x25, 0x2F);
constexpr COLORREF kMasterOnBg = RGB(0x18, 0x27, 0x42);
constexpr COLORREF kMasterOnHover = RGB(0x1E, 0x31, 0x52);
constexpr COLORREF kDividerCol = RGB(0x26, 0x29, 0x34);
constexpr COLORREF kOneUiBlue = RGB(0x3E, 0x91, 0xFF);
constexpr COLORREF kSwitchOffTrack = RGB(0x4A, 0x4E, 0x5C);
constexpr COLORREF kThumbWhite = RGB(0xFA, 0xFB, 0xFF);
constexpr COLORREF kTextPrimary = RGB(0xF5, 0xF6, 0xFA);
constexpr COLORREF kTextMuted = RGB(0x90, 0x97, 0xAA);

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

ShieldPanel::ShieldPanel(ToggleSiteCallback onToggle, ToggleYouTubeCallback onToggleYouTube, ToggleStealthCallback onToggleStealth, UpdateListsCallback onUpdate, DismissCallback onDismiss)
    : m_onToggle(std::move(onToggle)), m_onToggleYouTube(std::move(onToggleYouTube)), m_onToggleStealth(std::move(onToggleStealth)), m_onUpdate(std::move(onUpdate)), m_onDismiss(std::move(onDismiss)) {}

ShieldPanel::~ShieldPanel() {
    if (m_headerFont) DeleteObject(m_headerFont);
    if (m_masterFont) DeleteObject(m_masterFont);
    if (m_titleFont) DeleteObject(m_titleFont);
    if (m_subFont) DeleteObject(m_subFont);
    if (m_valFont) DeleteObject(m_valFont);
    if (m_smallIconFont) DeleteObject(m_smallIconFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_cardBrush) DeleteObject(m_cardBrush);
    if (m_cardHoverBrush) DeleteObject(m_cardHoverBrush);
    if (m_masterOnBrush) DeleteObject(m_masterOnBrush);
    if (m_masterOnHoverBrush) DeleteObject(m_masterOnHoverBrush);
    if (m_divBrush) DeleteObject(m_divBrush);
    if (m_switchOnBrush) DeleteObject(m_switchOnBrush);
    if (m_switchOffBrush) DeleteObject(m_switchOffBrush);
    if (m_thumbBrush) DeleteObject(m_thumbBrush);
    if (m_hwnd) DestroyWindow(m_hwnd);
}

int ShieldPanel::Scale(int px) const {
    return MulDiv(px, static_cast<int>(m_dpi), 96);
}

void ShieldPanel::RebuildResources() {
    if (m_resDpi == m_dpi && m_headerFont) return;
    m_resDpi = m_dpi;

    if (m_headerFont) DeleteObject(m_headerFont);
    if (m_masterFont) DeleteObject(m_masterFont);
    if (m_titleFont) DeleteObject(m_titleFont);
    if (m_subFont) DeleteObject(m_subFont);
    if (m_valFont) DeleteObject(m_valFont);
    if (m_smallIconFont) DeleteObject(m_smallIconFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_cardBrush) DeleteObject(m_cardBrush);
    if (m_cardHoverBrush) DeleteObject(m_cardHoverBrush);
    if (m_masterOnBrush) DeleteObject(m_masterOnBrush);
    if (m_masterOnHoverBrush) DeleteObject(m_masterOnHoverBrush);
    if (m_divBrush) DeleteObject(m_divBrush);
    if (m_switchOnBrush) DeleteObject(m_switchOnBrush);
    if (m_switchOffBrush) DeleteObject(m_switchOffBrush);
    if (m_thumbBrush) DeleteObject(m_thumbBrush);

    m_headerFont = CreateFontW(-Scale(17), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    m_masterFont = CreateFontW(-Scale(15), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    m_titleFont = CreateFontW(-Scale(13), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    m_subFont = CreateFontW(-Scale(11), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    m_valFont = CreateFontW(-Scale(14), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    m_smallIconFont = CreateShieldFluentFont(Scale(11));

    m_bgBrush = CreateSolidBrush(kPanelBg);
    m_cardBrush = CreateSolidBrush(kCardBg);
    m_cardHoverBrush = CreateSolidBrush(kCardHover);
    m_masterOnBrush = CreateSolidBrush(kMasterOnBg);
    m_masterOnHoverBrush = CreateSolidBrush(kMasterOnHover);
    m_divBrush = CreateSolidBrush(kDividerCol);
    m_switchOnBrush = CreateSolidBrush(kOneUiBlue);
    m_switchOffBrush = CreateSolidBrush(kSwitchOffTrack);
    m_thumbBrush = CreateSolidBrush(kThumbWhite);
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
        0, 0, Scale(292), Scale(480),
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
    int panelW = (std::min)(Scale(296), (std::max)(Scale(226), static_cast<int>(client.right - client.left) - railWidthPx - Scale(24)));
    int panelH = (std::max)(Scale(260), static_cast<int>(client.bottom - client.top));
    POINT topLeft{ m_rightSide ? ((client.right - client.left) - railWidthPx - 1 - panelW) : (railWidthPx + 1), 0 };
    ClientToScreen(m_owner, &topLeft);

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

    // Top Samsung One UI Master Toggle Pill
    m_masterRect = { pad, Scale(60), w - pad, Scale(114) };

    // Grouped One UI Rounded Card (4 rows: Blocked stats + Block YouTube ads + Anti-Adblock Stealth + Update filters)
    int groupTop = Scale(132);
    int rowH = Scale(56);
    m_statsRowRect = { pad, groupTop, w - pad, groupTop + rowH };
    m_youtubeRowRect = { pad, groupTop + rowH, w - pad, groupTop + rowH * 2 };
    m_stealthRowRect = { pad, groupTop + rowH * 2, w - pad, groupTop + rowH * 3 };
    m_updateRowRect = { pad, groupTop + rowH * 3, w - pad, groupTop + rowH * 4 };
    m_groupRect = { pad, groupTop, w - pad, groupTop + rowH * 4 };
}

void ShieldPanel::DrawOneUiSwitch(HDC hdc, RECT trackRc, bool isOn) const {
    DrawOneUiToggleAnimated(m_hwnd, hdc, static_cast<uint64_t>(trackRc.top), trackRc, isOn, kOneUiBlue, kSwitchOffTrack, kThumbWhite, Scale(3));
}

void ShieldPanel::Show(int railWidthPx, const std::wstring& host, bool paused, bool youtubeBlockOn, bool stealthOn, int blockedOnPage, int totalRules, bool updating) {
    if (!m_hwnd) return;
    if (IsWindowVisible(m_hwnd)) {
        Hide();
        return;
    }
    m_host = host;
    m_paused = paused;
    m_youtubeBlockOn = youtubeBlockOn;
    m_stealthOn = stealthOn;
    m_blockedOnPage = blockedOnPage;
    m_totalRules = totalRules;
    m_updating = updating;
    m_hovered = HitZone::None;
    m_isHiding = false;
    Reposition(railWidthPx);

    AnimateWindow(m_hwnd, 110, AW_SLIDE | (m_rightSide ? AW_HOR_NEGATIVE : AW_HOR_POSITIVE));
    SetForegroundWindow(m_hwnd);
    SetFocus(m_hwnd);
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void ShieldPanel::UpdateState(const std::wstring& host, bool paused, bool youtubeBlockOn, bool stealthOn, int blockedOnPage, int totalRules, bool updating) {
    m_host = host;
    m_paused = paused;
    m_youtubeBlockOn = youtubeBlockOn;
    m_stealthOn = stealthOn;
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
    m_lastHideTick = GetTickCount64();
    AnimateWindow(m_hwnd, 95, AW_HIDE | AW_SLIDE | (m_rightSide ? AW_HOR_POSITIVE : AW_HOR_NEGATIVE));
    if (IsWindowVisible(m_hwnd)) ShowWindow(m_hwnd, SW_HIDE);
    m_lastHideTick = GetTickCount64();
    if (m_onDismiss) m_onDismiss();
    m_isHiding = false;
}

bool ShieldPanel::IsVisible() const {
    return m_hwnd && IsWindowVisible(m_hwnd);
}

ShieldPanel::HitZone ShieldPanel::HitTest(int x, int y) const {
    auto inRect = [&](const RECT& r) { return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom; };
    if (inRect(m_closeRect)) return HitZone::Close;
    if (inRect(m_masterRect)) return HitZone::MasterToggle;
    if (inRect(m_youtubeRowRect)) return HitZone::YouTubeToggle;
    if (inRect(m_stealthRowRect)) return HitZone::StealthToggle;
    if (inRect(m_updateRowRect)) return HitZone::UpdateRow;
    return HitZone::None;
}

void ShieldPanel::Paint(HDC screenDc) {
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
    DrawTextW(hdc, L"Ad Blocking", -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    if (m_hovered == HitZone::Close) {
        FillSmoothRoundRect(hdc, m_closeRect, static_cast<float>(Scale(8)), kCardHover);
    }
    SelectObject(hdc, m_smallIconFont);
    SetTextColor(hdc, m_hovered == HitZone::Close ? kTextPrimary : kTextMuted);
    DrawTextW(hdc, L"\uE711", 1, &m_closeRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // Samsung One UI Master Toggle Pill Bar
    bool isOn = !m_paused;
    COLORREF masterCol = isOn
        ? (m_hovered == HitZone::MasterToggle ? kMasterOnHover : kMasterOnBg)
        : (m_hovered == HitZone::MasterToggle ? kCardHover : kCardBg);
    FillSmoothRoundRect(hdc, m_masterRect, static_cast<float>(Scale(18)), masterCol);

    std::wstring masterLabel = isOn ? L"On" : L"Off";
    std::wstring masterSub = m_host.empty()
        ? L"Block ads and trackers"
        : (isOn ? L"Active on " + m_host : L"Paused on " + m_host);

    SelectObject(hdc, m_masterFont);
    SetTextColor(hdc, isOn ? kOneUiBlue : kTextPrimary);
    RECT mTitleRc{ m_masterRect.left + Scale(18), m_masterRect.top + Scale(8), m_masterRect.right - Scale(68), m_masterRect.top + Scale(30) };
    DrawTextW(hdc, masterLabel.c_str(), -1, &mTitleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(hdc, m_subFont);
    SetTextColor(hdc, kTextMuted);
    RECT mSubRc{ m_masterRect.left + Scale(18), m_masterRect.top + Scale(30), m_masterRect.right - Scale(68), m_masterRect.bottom - Scale(7) };
    DrawTextW(hdc, masterSub.c_str(), -1, &mSubRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    int swW = Scale(42);
    int swH = Scale(24);
    int swX = m_masterRect.right - Scale(16) - swW;
    int swY = m_masterRect.top + ((m_masterRect.bottom - m_masterRect.top) - swH) / 2;
    DrawOneUiSwitch(hdc, { swX, swY, swX + swW, swY + swH }, isOn);

    // Grouped Samsung One UI Rounded Card
    FillSmoothRoundRect(hdc, m_groupRect, static_cast<float>(Scale(16)), kCardBg);

    if (m_hovered == HitZone::YouTubeToggle) {
        FillRect(hdc, &m_youtubeRowRect, m_cardHoverBrush);
    } else if (m_hovered == HitZone::StealthToggle) {
        FillRect(hdc, &m_stealthRowRect, m_cardHoverBrush);
    } else if (m_hovered == HitZone::UpdateRow) {
        FillSmoothRoundRect(hdc, m_updateRowRect, static_cast<float>(Scale(16)), kCardHover);
        RECT topFill{ m_updateRowRect.left, m_updateRowRect.top, m_updateRowRect.right, m_updateRowRect.top + Scale(10) };
        FillRect(hdc, &topFill, m_cardHoverBrush);
    }

    // Row 1: Blocked on this page
    SelectObject(hdc, m_titleFont);
    SetTextColor(hdc, kTextPrimary);
    RECT r1Title{ m_statsRowRect.left + Scale(16), m_statsRowRect.top + Scale(10), m_statsRowRect.right - Scale(56), m_statsRowRect.top + Scale(30) };
    DrawTextW(hdc, L"Blocked on this page", -1, &r1Title, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(hdc, m_subFont);
    SetTextColor(hdc, kTextMuted);
    RECT r1Sub{ m_statsRowRect.left + Scale(16), m_statsRowRect.top + Scale(30), m_statsRowRect.right - Scale(56), m_statsRowRect.bottom - Scale(8) };
    DrawTextW(hdc, isOn ? L"Ads and trackers blocked" : L"Paused for this site", -1, &r1Sub, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    std::wstring blockedStr = std::to_wstring(m_blockedOnPage);
    SelectObject(hdc, m_valFont);
    SetTextColor(hdc, isOn ? kOneUiBlue : kTextMuted);
    RECT r1Val{ m_statsRowRect.right - Scale(56), m_statsRowRect.top, m_statsRowRect.right - Scale(16), m_statsRowRect.bottom };
    DrawTextW(hdc, blockedStr.c_str(), -1, &r1Val, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    RECT insetDiv1{ m_groupRect.left + Scale(16), m_youtubeRowRect.top, m_groupRect.right - Scale(16), m_youtubeRowRect.top + 1 };
    FillRect(hdc, &insetDiv1, m_divBrush);

    // Row 2: Block YouTube ads (separate toggle for anti-adblock safety)
    SelectObject(hdc, m_titleFont);
    SetTextColor(hdc, kTextPrimary);
    RECT ytTitle{ m_youtubeRowRect.left + Scale(16), m_youtubeRowRect.top + Scale(10), m_youtubeRowRect.right - Scale(64), m_youtubeRowRect.top + Scale(30) };
    DrawTextW(hdc, L"Block YouTube ads", -1, &ytTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(hdc, m_subFont);
    SetTextColor(hdc, m_youtubeBlockOn ? kOneUiBlue : kTextMuted);
    RECT ytSub{ m_youtubeRowRect.left + Scale(16), m_youtubeRowRect.top + Scale(30), m_youtubeRowRect.right - Scale(64), m_youtubeRowRect.bottom - Scale(8) };
    DrawTextW(hdc, m_youtubeBlockOn ? L"Turn off if playback is blocked" : L"Off (YouTube ads allowed)", -1, &ytSub, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    int ytSwW = Scale(38);
    int ytSwH = Scale(22);
    int ytSwX = m_youtubeRowRect.right - Scale(14) - ytSwW;
    int ytSwY = m_youtubeRowRect.top + ((m_youtubeRowRect.bottom - m_youtubeRowRect.top) - ytSwH) / 2;
    DrawOneUiSwitch(hdc, { ytSwX, ytSwY, ytSwX + ytSwW, ytSwY + ytSwH }, m_youtubeBlockOn);

    RECT insetDivSt{ m_groupRect.left + Scale(16), m_stealthRowRect.top, m_groupRect.right - Scale(16), m_stealthRowRect.top + 1 };
    FillRect(hdc, &insetDivSt, m_divBrush);

    // Row 3: Anti-Adblock Stealth (disguises adblock from site detectors)
    SelectObject(hdc, m_titleFont);
    SetTextColor(hdc, kTextPrimary);
    RECT stTitle{ m_stealthRowRect.left + Scale(16), m_stealthRowRect.top + Scale(10), m_stealthRowRect.right - Scale(64), m_stealthRowRect.top + Scale(30) };
    DrawTextW(hdc, L"Anti-Adblock Stealth", -1, &stTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(hdc, m_subFont);
    SetTextColor(hdc, m_stealthOn ? kOneUiBlue : kTextMuted);
    RECT stSub{ m_stealthRowRect.left + Scale(16), m_stealthRowRect.top + Scale(30), m_stealthRowRect.right - Scale(64), m_stealthRowRect.bottom - Scale(8) };
    DrawTextW(hdc, m_stealthOn ? L"Hide adblock from site detectors" : L"Off (standard ad blocking)", -1, &stSub, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    int stSwY = m_stealthRowRect.top + ((m_stealthRowRect.bottom - m_stealthRowRect.top) - ytSwH) / 2;
    DrawOneUiSwitch(hdc, { ytSwX, stSwY, ytSwX + ytSwW, stSwY + ytSwH }, m_stealthOn);

    RECT insetDiv2{ m_groupRect.left + Scale(16), m_updateRowRect.top, m_groupRect.right - Scale(16), m_updateRowRect.top + 1 };
    FillRect(hdc, &insetDiv2, m_divBrush);

    // Row 3: Update filters
    SelectObject(hdc, m_titleFont);
    SetTextColor(hdc, kTextPrimary);
    RECT r2Title{ m_updateRowRect.left + Scale(16), m_updateRowRect.top + Scale(10), m_updateRowRect.right - Scale(34), m_updateRowRect.top + Scale(30) };
    DrawTextW(hdc, m_updating ? L"Updating filters..." : L"Update filters", -1, &r2Title, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(hdc, m_subFont);
    SetTextColor(hdc, kTextMuted);
    RECT r2Sub{ m_updateRowRect.left + Scale(16), m_updateRowRect.top + Scale(30), m_updateRowRect.right - Scale(34), m_updateRowRect.bottom - Scale(8) };
    DrawTextW(hdc, L"Check for the latest block lists", -1, &r2Sub, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    RECT chevRc{ m_updateRowRect.right - Scale(28), m_updateRowRect.top, m_updateRowRect.right - Scale(10), m_updateRowRect.bottom };
    SelectObject(hdc, m_smallIconFont);
    SetTextColor(hdc, kTextMuted);
    DrawTextW(hdc, L"\uE76C", 1, &chevRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, oldFont);
    SelectObject(hdc, oldPen);
    m_buf.End(screenDc, w, h);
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
            } else if (hit == HitZone::MasterToggle && !m_host.empty()) {
                if (m_onToggle) m_onToggle();
            } else if (hit == HitZone::YouTubeToggle) {
                if (m_onToggleYouTube) m_onToggleYouTube();
            } else if (hit == HitZone::StealthToggle) {
                if (m_onToggleStealth) m_onToggleStealth();
            } else if (hit == HitZone::UpdateRow && !m_updating) {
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
