#pragma once

#include <windows.h>
#include <dwmapi.h>
#include <algorithm>
#include <functional>
#include <string>
#include <vector>

#include "favicon_cache.h"
#include "gdi_buffer.h"

struct NavHistoryChoice {
    int targetIndex = 0;
    int steps = 0; // negative for back, positive for forward
    std::wstring title;
    std::wstring subtitle;
};

// Samsung One UI Dark floating popup for jumping multiple pages Back or Forward
// via right-click or long-press on the Back/Forward rail buttons.
class NavHistoryPopup {
public:
    using PickCallback = std::function<void(int targetIndex, int steps)>;
    using DismissCallback = std::function<void()>;

    NavHistoryPopup(PickCallback onPick, DismissCallback onDismiss)
        : m_onPick(std::move(onPick)), m_onDismiss(std::move(onDismiss)) {}

    ~NavHistoryPopup() {
        FreeResources();
        if (m_hwnd) DestroyWindow(m_hwnd);
    }

    bool Create(HINSTANCE hInstance, HWND owner) {
        m_owner = owner;
        m_dpi = GetDpiForWindow(owner);
        if (m_dpi == 0) m_dpi = 96;

        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW | CS_DROPSHADOW;
        wc.lpfnWndProc = NavHistoryPopup::WndProc;
        wc.hInstance = hInstance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"NanamiNavHistoryPopup";
        RegisterClassExW(&wc);

        m_hwnd = CreateWindowExW(
            WS_EX_TOOLWINDOW,
            L"NanamiNavHistoryPopup",
            L"",
            WS_POPUP | WS_CLIPCHILDREN,
            0, 0, Scale(310), Scale(220),
            owner, nullptr, hInstance, this
        );
        if (!m_hwnd) return false;

        DWORD cornerPref = 2; // DWMWCP_ROUND
        DwmSetWindowAttribute(m_hwnd, 33 /*DWMWA_WINDOW_CORNER_PREFERENCE*/, &cornerPref, sizeof(cornerPref));
        COLORREF bcol = RGB(0x2E, 0x34, 0x44);
        DwmSetWindowAttribute(m_hwnd, 34 /*DWMWA_BORDER_COLOR*/, &bcol, sizeof(bcol));

        RebuildResources();
        return true;
    }

    void SetRightSide(bool rightSide) { m_rightSide = rightSide; }

    void Show(int railWidthPx, int anchorClientY, const std::wstring& headerTitle, std::vector<NavHistoryChoice> items) {
        if (!m_hwnd || !m_owner || items.empty()) return;
        m_dpi = GetDpiForWindow(m_owner);
        if (m_dpi == 0) m_dpi = 96;
        RebuildResources();

        m_headerTitle = headerTitle;
        m_items = std::move(items);
        m_scrollOffset = 0;
        m_hoveredRow = -1;

        RECT client{};
        GetClientRect(m_owner, &client);
        int cw = client.right - client.left;
        int ch = client.bottom - client.top;

        int popW = (std::min)(Scale(324), (std::max)(Scale(230), cw - railWidthPx - Scale(24)));
        int headerH = Scale(36);
        int rowH = Scale(46);
        int padB = Scale(8);
        int maxVis = (std::min)(static_cast<int>(m_items.size()), 7);
        int popH = (std::min)(headerH + maxVis * rowH + padB, (std::max)(Scale(120), ch - Scale(24)));

        int x = m_rightSide ? (cw - railWidthPx - Scale(6) - popW) : (railWidthPx + Scale(6));
        int y = (std::clamp)(anchorClientY - Scale(6), Scale(8), (std::max)(Scale(8), ch - popH - Scale(8)));
        POINT pt{ x, y };
        ClientToScreen(m_owner, &pt);

        SetWindowPos(m_hwnd, HWND_TOP, pt.x, pt.y, popW, popH, SWP_NOACTIVATE);
        ComputeLayout();
        AnimateWindow(m_hwnd, 95, AW_SLIDE | (m_rightSide ? AW_HOR_NEGATIVE : AW_HOR_POSITIVE));
        if (!IsWindowVisible(m_hwnd)) ShowWindow(m_hwnd, SW_SHOW);
        SetForegroundWindow(m_hwnd);
        SetFocus(m_hwnd);
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }

    void Hide() {
        if (!m_hwnd || !IsWindowVisible(m_hwnd) || m_isHiding) return;
        m_isHiding = true;
        AnimateWindow(m_hwnd, 75, AW_HIDE | AW_SLIDE | (m_rightSide ? AW_HOR_POSITIVE : AW_HOR_NEGATIVE));
        if (IsWindowVisible(m_hwnd)) ShowWindow(m_hwnd, SW_HIDE);
        if (m_onDismiss) m_onDismiss();
        m_isHiding = false;
    }

    bool IsVisible() const {
        return m_hwnd && IsWindowVisible(m_hwnd);
    }

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        NavHistoryPopup* self = nullptr;
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            self = reinterpret_cast<NavHistoryPopup*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        } else {
            self = reinterpret_cast<NavHistoryPopup*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }
        if (self) return self->HandleMessage(hwnd, msg, wParam, lParam);
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    int Scale(int px) const {
        return MulDiv(px, static_cast<int>(m_dpi), 96);
    }

    void FreeResources() {
        if (m_headerFont) { DeleteObject(m_headerFont); m_headerFont = nullptr; }
        if (m_titleFont) { DeleteObject(m_titleFont); m_titleFont = nullptr; }
        if (m_subFont) { DeleteObject(m_subFont); m_subFont = nullptr; }
        if (m_badgeFont) { DeleteObject(m_badgeFont); m_badgeFont = nullptr; }
        if (m_iconFont) { DeleteObject(m_iconFont); m_iconFont = nullptr; }
        if (m_bgBrush) { DeleteObject(m_bgBrush); m_bgBrush = nullptr; }
        if (m_divBrush) { DeleteObject(m_divBrush); m_divBrush = nullptr; }
    }

    void RebuildResources() {
        if (m_resDpi == m_dpi && m_headerFont) return;
        FreeResources();
        m_resDpi = m_dpi;

        m_headerFont = CreateFontW(-Scale(11), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
        m_titleFont = CreateFontW(-Scale(12), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
        m_subFont = CreateFontW(-Scale(11), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
        m_badgeFont = CreateFontW(-Scale(10), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
        m_iconFont = CreateFontW(-Scale(13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe Fluent Icons");
        if (!m_iconFont) m_iconFont = CreateFontW(-Scale(13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe MDL2 Assets");
        m_bgBrush = CreateSolidBrush(RGB(0x14, 0x16, 0x1D));
        m_divBrush = CreateSolidBrush(RGB(0x25, 0x29, 0x36));
    }

    void ComputeLayout() {
        RECT rc{};
        GetClientRect(m_hwnd, &rc);
        int w = rc.right - rc.left;
        int h = rc.bottom - rc.top;
        int headerH = Scale(36);
        int rowH = Scale(46);
        int padX = Scale(8);
        int viewH = (std::max)(0, h - headerH - Scale(6));
        int totalH = static_cast<int>(m_items.size()) * rowH;
        m_maxScroll = (std::max)(0, totalH - viewH);
        m_scrollOffset = (std::clamp)(m_scrollOffset, 0, m_maxScroll);

        m_rowRects.clear();
        m_rowRects.reserve(m_items.size());
        int y = headerH - m_scrollOffset;
        for (size_t i = 0; i < m_items.size(); ++i) {
            m_rowRects.push_back(RECT{ padX, y + Scale(2), w - padX, y + rowH - Scale(2) });
            y += rowH;
        }
    }

    void Paint(HDC screenDc) {
        RECT rc{};
        GetClientRect(m_hwnd, &rc);
        int w = rc.right - rc.left;
        int h = rc.bottom - rc.top;
        if (w <= 0 || h <= 0) return;

        HDC hdc = m_buf.Begin(screenDc, w, h);
        ComputeLayout();
        FillRect(hdc, &rc, m_bgBrush);
        SetBkMode(hdc, TRANSPARENT);

        int headerH = Scale(36);
        HGDIOBJ oldFont = SelectObject(hdc, m_headerFont);
        SetTextColor(hdc, RGB(0x90, 0x98, 0xAC));
        RECT hdrRc{ Scale(14), Scale(6), w - Scale(14), headerH - Scale(4) };
        DrawTextW(hdc, m_headerTitle.c_str(), -1, &hdrRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

        RECT divRc{ Scale(10), headerH - 1, w - Scale(10), headerH };
        FillRect(hdc, &divRc, m_divBrush);

        int saved = SaveDC(hdc);
        IntersectClipRect(hdc, 0, headerH, w, h - Scale(4));
        for (size_t i = 0; i < m_items.size() && i < m_rowRects.size(); ++i) {
            const RECT& r = m_rowRects[i];
            if (r.bottom < headerH || r.top > h) continue;
            bool hov = (static_cast<int>(i) == m_hoveredRow);
            if (hov) {
                FillSmoothRoundRect(hdc, r, static_cast<float>(Scale(10)), RGB(0x22, 0x27, 0x35));
            }
            int badgeW = Scale(48);
            RECT badgeRc{ r.right - Scale(8) - badgeW, r.top + Scale(10), r.right - Scale(8), r.bottom - Scale(10) };
            FillSmoothRoundRect(hdc, badgeRc, static_cast<float>(Scale(7)), hov ? RGB(0x1D, 0x35, 0x5E) : RGB(0x1B, 0x20, 0x2C));
            int absSteps = m_items[i].steps < 0 ? -m_items[i].steps : m_items[i].steps;
            std::wstring badgeTxt = (m_items[i].steps < 0 ? L"-" : L"+") + std::to_wstring(absSteps);
            SelectObject(hdc, m_badgeFont);
            SetTextColor(hdc, RGB(0x4D, 0x9B, 0xFF));
            DrawTextW(hdc, badgeTxt.c_str(), -1, &badgeRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

            int icoSz = Scale(18);
            int icoX = r.left + Scale(10);
            int icoY = r.top + ((r.bottom - r.top) - icoSz) / 2;
            RECT icoRc{ icoX, icoY, icoX + icoSz, icoY + icoSz };
            nanami::FaviconCache::Instance().DrawFavicon(hdc, m_hwnd, m_items[i].subtitle, icoRc, m_iconFont, RGB(0x8E, 0x96, 0xAA));

            int textX = icoRc.right + Scale(10);
            RECT titleRc{ textX, r.top + Scale(4), badgeRc.left - Scale(8), r.top + Scale(22) };
            SelectObject(hdc, m_titleFont);
            SetTextColor(hdc, RGB(0xF5, 0xF6, 0xFA));
            DrawTextW(hdc, m_items[i].title.c_str(), -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

            RECT subRc{ textX, r.top + Scale(22), badgeRc.left - Scale(8), r.bottom - Scale(4) };
            SelectObject(hdc, m_subFont);
            SetTextColor(hdc, RGB(0x8E, 0x96, 0xAA));
            DrawTextW(hdc, m_items[i].subtitle.c_str(), -1, &subRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        }
        RestoreDC(hdc, saved);

        SelectObject(hdc, oldFont);
        m_buf.End(screenDc, w, h);
    }

    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        switch (msg) {
            case WM_ACTIVATE:
                if (LOWORD(wParam) == WA_INACTIVE) {
                    Hide();
                }
                return 0;

            case WM_KEYDOWN:
                if (wParam == VK_ESCAPE) {
                    Hide();
                    return 0;
                }
                break;

            case WM_MOUSEWHEEL: {
                int delta = GET_WHEEL_DELTA_WPARAM(wParam);
                int step = Scale(36);
                m_scrollOffset = (std::clamp)(m_scrollOffset - (delta > 0 ? step : -step), 0, m_maxScroll);
                ComputeLayout();
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }

            case WM_MOUSEMOVE: {
                int x = static_cast<short>(LOWORD(lParam));
                int y = static_cast<short>(HIWORD(lParam));
                int hov = -1;
                if (y >= Scale(36)) {
                    for (size_t i = 0; i < m_rowRects.size(); ++i) {
                        const RECT& r = m_rowRects[i];
                        if (x >= r.left && x <= r.right && y >= r.top && y <= r.bottom) {
                            hov = static_cast<int>(i);
                            break;
                        }
                    }
                }
                if (hov != m_hoveredRow) {
                    m_hoveredRow = hov;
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
                if (m_hoveredRow != -1) {
                    m_hoveredRow = -1;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;

            case WM_LBUTTONUP: {
                int x = static_cast<short>(LOWORD(lParam));
                int y = static_cast<short>(HIWORD(lParam));
                if (y >= Scale(36)) {
                    for (size_t i = 0; i < m_rowRects.size(); ++i) {
                        const RECT& r = m_rowRects[i];
                        if (x >= r.left && x <= r.right && y >= r.top && y <= r.bottom) {
                            int targetIdx = m_items[i].targetIndex;
                            int steps = m_items[i].steps;
                            Hide();
                            if (m_onPick) m_onPick(targetIdx, steps);
                            return 0;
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

    PickCallback m_onPick;
    DismissCallback m_onDismiss;
    HWND m_owner = nullptr;
    HWND m_hwnd = nullptr;
    UINT m_dpi = 96;
    UINT m_resDpi = 0;
    bool m_rightSide = false;
    bool m_isHiding = false;
    bool m_trackingMouse = false;
    int m_hoveredRow = -1;
    int m_scrollOffset = 0;
    int m_maxScroll = 0;

    std::wstring m_headerTitle;
    std::vector<NavHistoryChoice> m_items;
    std::vector<RECT> m_rowRects;

    HFONT m_headerFont = nullptr;
    HFONT m_titleFont = nullptr;
    HFONT m_subFont = nullptr;
    HFONT m_badgeFont = nullptr;
    HFONT m_iconFont = nullptr;
    HBRUSH m_bgBrush = nullptr;
    HBRUSH m_divBrush = nullptr;
    GdiDoubleBuffer m_buf;
};
