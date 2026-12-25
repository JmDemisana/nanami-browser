#include "history_panel.h"
#include "favicon_cache.h"

#include <algorithm>

namespace {

constexpr wchar_t kHistoryPanelClass[] = L"NanamiHistoryDevicesSlideout";

constexpr COLORREF kPanelBg = RGB(0x0D, 0x0E, 0x12);
constexpr COLORREF kRowBg = RGB(0x19, 0x1B, 0x22);
constexpr COLORREF kRowHover = RGB(0x22, 0x25, 0x2F);
constexpr COLORREF kBorderCol = RGB(0x26, 0x29, 0x34);
constexpr COLORREF kAccentPill = RGB(0x18, 0x27, 0x42);
constexpr COLORREF kAccentFg = RGB(0x3E, 0x91, 0xFF);
constexpr COLORREF kSwitchOff = RGB(0x4A, 0x4E, 0x5C);
constexpr COLORREF kThumbWhite = RGB(0xFA, 0xFB, 0xFF);
constexpr COLORREF kTextPrimary = RGB(0xF5, 0xF6, 0xFA);
constexpr COLORREF kTextMuted = RGB(0x90, 0x97, 0xAA);

HFONT CreateHistoryFluentFont(int px) {
    HFONT f = CreateFontW(
        -px, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe Fluent Icons"
    );
    if (!f) {
        f = CreateFontW(
            -px, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe MDL2 Assets"
        );
    }
    return f;
}

} // namespace

HistoryPanel::HistoryPanel(
    NavigateCallback onNavigate,
    ClearHistoryCallback onClearHistory,
    ToggleLanSyncCallback onToggleLanSync,
    DismissCallback onDismiss
)
    : m_onNavigate(std::move(onNavigate)),
      m_onClearHistory(std::move(onClearHistory)),
      m_onToggleLanSync(std::move(onToggleLanSync)),
      m_onDismiss(std::move(onDismiss)) {}

HistoryPanel::~HistoryPanel() {
    if (m_headerFont) DeleteObject(m_headerFont);
    if (m_tabFont) DeleteObject(m_tabFont);
    if (m_titleFont) DeleteObject(m_titleFont);
    if (m_subFont) DeleteObject(m_subFont);
    if (m_smallIconFont) DeleteObject(m_smallIconFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_rowBrush) DeleteObject(m_rowBrush);
    if (m_rowHoverBrush) DeleteObject(m_rowHoverBrush);
    if (m_divBrush) DeleteObject(m_divBrush);
    if (m_accentPillBrush) DeleteObject(m_accentPillBrush);
    if (m_switchOnBrush) DeleteObject(m_switchOnBrush);
    if (m_switchOffBrush) DeleteObject(m_switchOffBrush);
    if (m_thumbBrush) DeleteObject(m_thumbBrush);
    if (m_hwnd) DestroyWindow(m_hwnd);
}

int HistoryPanel::Scale(int px) const {
    return MulDiv(px, static_cast<int>(m_dpi), 96);
}

void HistoryPanel::RebuildResources() {
    if (m_resDpi == m_dpi && m_headerFont) return;
    m_resDpi = m_dpi;

    if (m_headerFont) DeleteObject(m_headerFont);
    if (m_tabFont) DeleteObject(m_tabFont);
    if (m_titleFont) DeleteObject(m_titleFont);
    if (m_subFont) DeleteObject(m_subFont);
    if (m_smallIconFont) DeleteObject(m_smallIconFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_rowBrush) DeleteObject(m_rowBrush);
    if (m_rowHoverBrush) DeleteObject(m_rowHoverBrush);
    if (m_divBrush) DeleteObject(m_divBrush);
    if (m_accentPillBrush) DeleteObject(m_accentPillBrush);
    if (m_switchOnBrush) DeleteObject(m_switchOnBrush);
    if (m_switchOffBrush) DeleteObject(m_switchOffBrush);
    if (m_thumbBrush) DeleteObject(m_thumbBrush);

    m_headerFont = CreateFontW(-Scale(17), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_tabFont = CreateFontW(-Scale(12), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_titleFont = CreateFontW(-Scale(12), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_subFont = CreateFontW(-Scale(11), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_smallIconFont = CreateHistoryFluentFont(Scale(11));

    m_bgBrush = CreateSolidBrush(kPanelBg);
    m_rowBrush = CreateSolidBrush(kRowBg);
    m_rowHoverBrush = CreateSolidBrush(kRowHover);
    m_divBrush = CreateSolidBrush(kBorderCol);
    m_accentPillBrush = CreateSolidBrush(kAccentPill);
    m_switchOnBrush = CreateSolidBrush(kAccentFg);
    m_switchOffBrush = CreateSolidBrush(kSwitchOff);
    m_thumbBrush = CreateSolidBrush(kThumbWhite);
}

bool HistoryPanel::Create(HINSTANCE hInstance, HWND owner) {
    m_owner = owner;
    m_dpi = GetDpiForWindow(owner);
    if (m_dpi == 0) m_dpi = 96;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DROPSHADOW;
    wc.lpfnWndProc = HistoryPanel::WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kHistoryPanelClass;
    RegisterClassExW(&wc);

    m_hwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW,
        kHistoryPanelClass,
        L"",
        WS_POPUP | WS_CLIPCHILDREN,
        0, 0, Scale(304), Scale(520),
        owner, nullptr, hInstance, this
    );
    if (!m_hwnd) return false;
    RebuildResources();
    return true;
}

void HistoryPanel::Reposition(int railWidthPx) {
    if (!m_hwnd || !m_owner) return;
    m_railWidth = railWidthPx;
    m_dpi = GetDpiForWindow(m_owner);
    if (m_dpi == 0) m_dpi = 96;
    RebuildResources();

    RECT client{};
    GetClientRect(m_owner, &client);
    int panelW = (std::min)(Scale(306), (std::max)(Scale(230), static_cast<int>(client.right - client.left) - railWidthPx - Scale(24)));
    int panelH = (std::max)(Scale(260), static_cast<int>(client.bottom - client.top));
    POINT topLeft{ m_rightSide ? ((client.right - client.left) - railWidthPx - 1 - panelW) : (railWidthPx + 1), 0 };
    ClientToScreen(m_owner, &topLeft);

    SetWindowPos(m_hwnd, HWND_TOP, topLeft.x, topLeft.y, panelW, panelH, SWP_NOACTIVATE);
    ComputeLayout();
}

void HistoryPanel::ComputeLayout() {
    RECT rc{};
    GetClientRect(m_hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    int pad = Scale(14);

    int closeSz = Scale(28);
    m_closeRect = { w - pad - closeSz, Scale(12), w - pad, Scale(12) + closeSz };

    int tabW = (w - pad * 2 - Scale(6)) / 2;
    m_tab0Rect = { pad, Scale(58), pad + tabW, Scale(88) };
    m_tab1Rect = { pad + tabW + Scale(6), Scale(58), w - pad, Scale(88) };

    m_actionBtnRect = { pad, h - Scale(46), w - pad, h - Scale(12) };

    m_itemRects.clear();
    int listTop = Scale(98);
    int listBottom = h - Scale(56);
    int rowH = Scale(50);
    int gap = Scale(6);

    size_t count = (m_activeTab == 0) ? m_history.size() : m_peers.size();
    int maxScroll = (std::max)(0, static_cast<int>(count) * (rowH + gap) - (listBottom - listTop));
    m_scrollOffset = (std::clamp)(m_scrollOffset, 0, maxScroll);

    for (size_t i = 0; i < count; ++i) {
        int y = listTop + static_cast<int>(i) * (rowH + gap) - m_scrollOffset;
        m_itemRects.push_back({ pad, y, w - pad, y + rowH });
    }
}

void HistoryPanel::Show(int railWidthPx, const std::vector<HistoryEntry>& history, const std::vector<LanPeerEntry>& peers, bool lanSyncEnabled) {
    if (!m_hwnd) return;
    if (IsWindowVisible(m_hwnd)) {
        Hide();
        return;
    }
    m_history = history;
    m_peers = peers;
    m_lanSyncEnabled = lanSyncEnabled;
    m_scrollOffset = 0;
    m_hoveredRow = -1;
    m_hoveredSpecial = 0;
    m_isHiding = false;
    Reposition(railWidthPx);

    AnimateWindow(m_hwnd, 110, AW_SLIDE | (m_rightSide ? AW_HOR_NEGATIVE : AW_HOR_POSITIVE));
    if (!IsWindowVisible(m_hwnd)) ShowWindow(m_hwnd, SW_SHOW);
    SetForegroundWindow(m_hwnd);
    SetFocus(m_hwnd);
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void HistoryPanel::RefreshData(const std::vector<HistoryEntry>& history, const std::vector<LanPeerEntry>& peers, bool lanSyncEnabled) {
    m_history = history;
    m_peers = peers;
    m_lanSyncEnabled = lanSyncEnabled;
    if (IsVisible()) {
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }
}

void HistoryPanel::Hide() {
    if (!m_hwnd || !IsWindowVisible(m_hwnd) || m_isHiding) return;
    m_isHiding = true;
    m_lastHideTick = GetTickCount64();
    AnimateWindow(m_hwnd, 95, AW_HIDE | AW_SLIDE | (m_rightSide ? AW_HOR_POSITIVE : AW_HOR_NEGATIVE));
    if (IsWindowVisible(m_hwnd)) ShowWindow(m_hwnd, SW_HIDE);
    m_lastHideTick = GetTickCount64();
    if (m_onDismiss) m_onDismiss();
    m_isHiding = false;
}

bool HistoryPanel::IsVisible() const {
    return m_hwnd && IsWindowVisible(m_hwnd);
}

void HistoryPanel::Paint(HDC screenDc) {
    RECT rc{};
    GetClientRect(m_hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;

    HDC hdc = m_buf.Begin(screenDc, w, h);
    ComputeLayout();
    FillRect(hdc, &rc, m_bgBrush);

    RECT edgeBorder = m_rightSide ? RECT{ 0, 0, 1, h } : RECT{ w - 1, 0, w, h };
    FillRect(hdc, &edgeBorder, m_divBrush);

    SetBkMode(hdc, TRANSPARENT);
    HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(NULL_PEN));
    HGDIOBJ oldFont = SelectObject(hdc, m_headerFont);

    // Header title (DT_NOPREFIX prevents '&' turning into '_')
    SetTextColor(hdc, kTextPrimary);
    RECT titleRc{ Scale(16), Scale(12), w - Scale(52), Scale(42) };
    DrawTextW(hdc, L"History & Devices", -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    // Close button
    if (m_hoveredSpecial == 1) {
        FillSmoothRoundRect(hdc, m_closeRect, static_cast<float>(Scale(8)), kRowHover);
    }
    SelectObject(hdc, m_smallIconFont);
    SetTextColor(hdc, m_hoveredSpecial == 1 ? kTextPrimary : kTextMuted);
    DrawTextW(hdc, L"\uE711", 1, &m_closeRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // One UI pill tabs: History | Devices
    auto drawTab = [&](const RECT& tr, const wchar_t* label, bool active, bool hov) {
        COLORREF col = active ? kAccentPill : (hov ? kRowHover : kRowBg);
        FillSmoothRoundRect(hdc, tr, static_cast<float>(Scale(12)), col);
        SelectObject(hdc, m_tabFont);
        SetTextColor(hdc, active ? kAccentFg : kTextMuted);
        RECT copy = tr;
        DrawTextW(hdc, label, -1, &copy, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    };
    drawTab(m_tab0Rect, L"History", m_activeTab == 0, m_hoveredSpecial == 2);
    std::wstring devLabel = L"Devices (" + std::to_wstring(m_peers.size()) + L")";
    drawTab(m_tab1Rect, devLabel.c_str(), m_activeTab == 1, m_hoveredSpecial == 3);

    int listTop = Scale(96);
    int listBottom = h - Scale(56);
    int saved = SaveDC(hdc);
    IntersectClipRect(hdc, m_rightSide ? 1 : 0, listTop, m_rightSide ? w : (w - 1), listBottom);

    size_t count = (m_activeTab == 0) ? m_history.size() : m_peers.size();
    if (count == 0) {
        SelectObject(hdc, m_subFont);
        SetTextColor(hdc, kTextMuted);
        RECT emptyRc{ Scale(20), listTop + Scale(28), w - Scale(20), listTop + Scale(96) };
        const wchar_t* msg = (m_activeTab == 0)
            ? L"No history yet.\nSites you visit will appear here."
            : (m_lanSyncEnabled
                ? L"Looking for nearby devices on Wi-Fi...\nOther devices with Nanami Browser open will show up here."
                : L"Nearby device sync is turned off.");
        DrawTextW(hdc, msg, -1, &emptyRc, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
    } else {
        for (size_t i = 0; i < count && i < m_itemRects.size(); ++i) {
            const RECT& r = m_itemRects[i];
            if (r.bottom < listTop || r.top > listBottom) continue;

            bool hov = (static_cast<int>(i) == m_hoveredRow);
            FillSmoothRoundRect(hdc, r, static_cast<float>(Scale(12)), hov ? kRowHover : kRowBg);

            std::wstring line1, line2, rightTag, favUrl;
            if (m_activeTab == 0) {
                line1 = m_history[i].title;
                line2 = m_history[i].url;
                favUrl = m_history[i].url;
                rightTag = m_history[i].timeLabel;
            } else {
                line1 = m_peers[i].title;
                line2 = m_peers[i].deviceName + L"  |  " + m_peers[i].url;
                favUrl = m_peers[i].url;
                rightTag = m_peers[i].platform;
            }

            int icoSz = Scale(18);
            int icoX = r.left + Scale(10);
            int icoY = r.top + ((r.bottom - r.top) - icoSz) / 2;
            RECT icoRc{ icoX, icoY, icoX + icoSz, icoY + icoSz };
            nanami::FaviconCache::Instance().DrawFavicon(hdc, m_hwnd, favUrl, icoRc, m_smallIconFont, kTextMuted);

            int textX = icoRc.right + Scale(10);
            RECT r1{ textX, r.top + Scale(6), r.right - Scale(74), r.top + Scale(25) };
            SelectObject(hdc, m_titleFont);
            SetTextColor(hdc, kTextPrimary);
            DrawTextW(hdc, line1.c_str(), -1, &r1, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

            RECT rTag{ r.right - Scale(72), r.top + Scale(6), r.right - Scale(10), r.top + Scale(25) };
            SelectObject(hdc, m_subFont);
            SetTextColor(hdc, m_activeTab == 1 ? kAccentFg : kTextMuted);
            DrawTextW(hdc, rightTag.c_str(), -1, &rTag, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

            RECT r2{ textX, r.top + Scale(26), r.right - Scale(12), r.bottom - Scale(5) };
            SetTextColor(hdc, kTextMuted);
            DrawTextW(hdc, line2.c_str(), -1, &r2, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        }
    }

    RestoreDC(hdc, saved);

    // Bottom One UI action pill (Clear history OR Sync nearby devices toggle slider)
    COLORREF actCol = (m_activeTab == 1 && m_lanSyncEnabled)
        ? kAccentPill
        : (m_hoveredSpecial == 4 ? kRowHover : kRowBg);
    FillSmoothRoundRect(hdc, m_actionBtnRect, static_cast<float>(Scale(14)), actCol);

    if (m_activeTab == 0) {
        SelectObject(hdc, m_tabFont);
        SetTextColor(hdc, kTextPrimary);
        RECT actCopy = m_actionBtnRect;
        DrawTextW(hdc, L"Clear history", -1, &actCopy, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    } else {
        SelectObject(hdc, m_tabFont);
        SetTextColor(hdc, m_lanSyncEnabled ? kAccentFg : kTextPrimary);
        RECT lblRc{ m_actionBtnRect.left + Scale(14), m_actionBtnRect.top, m_actionBtnRect.right - Scale(60), m_actionBtnRect.bottom };
        DrawTextW(hdc, L"Sync nearby devices", -1, &lblRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        int swW = Scale(38);
        int swH = Scale(22);
        int swX = m_actionBtnRect.right - Scale(12) - swW;
        int swY = m_actionBtnRect.top + ((m_actionBtnRect.bottom - m_actionBtnRect.top) - swH) / 2;
        DrawOneUiToggleAnimated(m_hwnd, hdc, 1, { swX, swY, swX + swW, swY + swH }, m_lanSyncEnabled, kAccentFg, kSwitchOff, kThumbWhite, Scale(3));
    }

    SelectObject(hdc, oldFont);
    SelectObject(hdc, oldPen);
    m_buf.End(screenDc, w, h);
}

LRESULT CALLBACK HistoryPanel::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    HistoryPanel* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<HistoryPanel*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<HistoryPanel*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) return self->HandleMessage(hwnd, msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT HistoryPanel::HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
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

        case WM_MOUSEWHEEL: {
            int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            int step = MulDiv(delta, Scale(44), WHEEL_DELTA);
            if (step == 0 && delta != 0) step = (delta > 0 ? Scale(12) : -Scale(12));
            m_scrollOffset -= step;
            if (m_scrollOffset < 0) m_scrollOffset = 0;
            ComputeLayout();
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        case WM_MOUSEMOVE: {
            int x = static_cast<short>(LOWORD(lParam));
            int y = static_cast<short>(HIWORD(lParam));
            auto inRect = [&](const RECT& r) { return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom; };

            int newSpec = 0;
            int newRow = -1;
            if (inRect(m_closeRect)) newSpec = 1;
            else if (inRect(m_tab0Rect)) newSpec = 2;
            else if (inRect(m_tab1Rect)) newSpec = 3;
            else if (inRect(m_actionBtnRect)) newSpec = 4;
            else {
                RECT rc{};
                GetClientRect(hwnd, &rc);
                int listTop = Scale(96);
                int listBottom = (rc.bottom - rc.top) - Scale(54);
                if (y >= listTop && y <= listBottom) {
                    for (size_t i = 0; i < m_itemRects.size(); ++i) {
                        if (inRect(m_itemRects[i])) {
                            newRow = static_cast<int>(i);
                            break;
                        }
                    }
                }
            }

            if (newSpec != m_hoveredSpecial || newRow != m_hoveredRow) {
                m_hoveredSpecial = newSpec;
                m_hoveredRow = newRow;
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
            m_hoveredSpecial = 0;
            m_hoveredRow = -1;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;

        case WM_LBUTTONUP: {
            int x = static_cast<short>(LOWORD(lParam));
            int y = static_cast<short>(HIWORD(lParam));
            auto inRect = [&](const RECT& r) { return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom; };

            if (inRect(m_closeRect)) {
                Hide();
            } else if (inRect(m_tab0Rect)) {
                m_activeTab = 0;
                m_scrollOffset = 0;
                m_hoveredRow = -1;
                ComputeLayout();
                InvalidateRect(hwnd, nullptr, FALSE);
            } else if (inRect(m_tab1Rect)) {
                m_activeTab = 1;
                m_scrollOffset = 0;
                m_hoveredRow = -1;
                ComputeLayout();
                InvalidateRect(hwnd, nullptr, FALSE);
            } else if (inRect(m_actionBtnRect)) {
                if (m_activeTab == 0) {
                    if (!m_history.empty() && m_onClearHistory) {
                        m_onClearHistory();
                    }
                } else {
                    m_lanSyncEnabled = !m_lanSyncEnabled;
                    if (!m_lanSyncEnabled) m_peers.clear();
                    if (m_onToggleLanSync) m_onToggleLanSync(m_lanSyncEnabled);
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            } else {
                RECT rc{};
                GetClientRect(hwnd, &rc);
                int listTop = Scale(96);
                int listBottom = (rc.bottom - rc.top) - Scale(54);
                if (y >= listTop && y <= listBottom) {
                    bool newWin = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
                    for (size_t i = 0; i < m_itemRects.size(); ++i) {
                        if (inRect(m_itemRects[i])) {
                            std::wstring targetUrl;
                            if (m_activeTab == 0 && i < m_history.size()) targetUrl = m_history[i].url;
                            else if (m_activeTab == 1 && i < m_peers.size()) targetUrl = m_peers[i].url;
                            if (!targetUrl.empty()) {
                                Hide();
                                if (m_onNavigate) m_onNavigate(targetUrl, newWin);
                            }
                            break;
                        }
                    }
                }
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
