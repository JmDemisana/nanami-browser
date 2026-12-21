#include "context_menu.h"

#include <dwmapi.h>
#include <algorithm>

namespace {

constexpr wchar_t kContextMenuClass[] = L"NanamiCustomContextMenu";

constexpr COLORREF kMenuBg = RGB(0x16, 0x17, 0x1D);
constexpr COLORREF kMenuHover = RGB(0x24, 0x28, 0x34);
constexpr COLORREF kMenuBorder = RGB(0x2D, 0x31, 0x40);
constexpr COLORREF kMenuDivider = RGB(0x26, 0x29, 0x34);
constexpr COLORREF kTextPrimary = RGB(0xF3, 0xF4, 0xF8);
constexpr COLORREF kTextAccent = RGB(0x7D, 0xB4, 0xFF);
constexpr COLORREF kTextMuted = RGB(0x5B, 0x61, 0x73);

#ifndef DWMWA_WINDOW_CORNER_PREFERENCE
#define DWMWA_WINDOW_CORNER_PREFERENCE 33
#endif
#ifndef DWMWA_BORDER_COLOR
#define DWMWA_BORDER_COLOR 34
#endif

} // namespace

ContextMenuPopup::ContextMenuPopup() = default;

ContextMenuPopup::~ContextMenuPopup() {
    if (m_onSelect) {
        auto cb = std::move(m_onSelect);
        m_onSelect = nullptr;
        cb(-1);
    }
    if (m_font) DeleteObject(m_font);
    if (m_boldFont) DeleteObject(m_boldFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_divBrush) DeleteObject(m_divBrush);
    if (m_borderPen) DeleteObject(m_borderPen);
    if (m_hwnd) DestroyWindow(m_hwnd);
}

int ContextMenuPopup::Scale(int px) const {
    return MulDiv(px, static_cast<int>(m_dpi), 96);
}

void ContextMenuPopup::RebuildResources() {
    if (m_resDpi == m_dpi && m_font) return;
    m_resDpi = m_dpi;

    if (m_font) DeleteObject(m_font);
    if (m_boldFont) DeleteObject(m_boldFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_divBrush) DeleteObject(m_divBrush);
    if (m_borderPen) DeleteObject(m_borderPen);

    m_font = CreateFontW(
        -Scale(13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans"
    );
    m_boldFont = CreateFontW(
        -Scale(13), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans"
    );
    m_bgBrush = CreateSolidBrush(kMenuBg);
    m_divBrush = CreateSolidBrush(kMenuDivider);
    m_borderPen = CreatePen(PS_SOLID, 1, kMenuBorder);
}

bool ContextMenuPopup::Create(HINSTANCE hInstance, HWND owner) {
    m_owner = owner;
    m_dpi = GetDpiForWindow(owner);
    if (m_dpi == 0) m_dpi = 96;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DROPSHADOW;
    wc.lpfnWndProc = ContextMenuPopup::WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kContextMenuClass;
    RegisterClassExW(&wc);

    m_hwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW,
        kContextMenuClass,
        L"",
        WS_POPUP | WS_CLIPCHILDREN,
        0, 0, Scale(200), Scale(200),
        owner, nullptr, hInstance, this
    );
    if (!m_hwnd) return false;

    DWORD cornerPref = 2;
    DwmSetWindowAttribute(m_hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &cornerPref, sizeof(cornerPref));
    COLORREF bcol = kMenuBorder;
    DwmSetWindowAttribute(m_hwnd, DWMWA_BORDER_COLOR, &bcol, sizeof(bcol));

    RebuildResources();
    return true;
}

void ContextMenuPopup::ComputeLayout(int& outW, int& outH) {
    int minW = Scale(210);
    int maxW = Scale(320);
    outW = minW;

    if (m_hwnd) {
        HDC hdc = GetDC(m_hwnd);
        if (hdc) {
            HGDIOBJ oldFont = SelectObject(hdc, m_font);
            for (const auto& item : m_items) {
                SelectObject(hdc, item.bold && m_boldFont ? m_boldFont : m_font);
                SIZE sz{};
                if (GetTextExtentPoint32W(hdc, item.label.c_str(), static_cast<int>(item.label.size()), &sz)) {
                    int needed = sz.cx + Scale(36);
                    if (needed > outW) outW = needed;
                }
            }
            SelectObject(hdc, oldFont);
            ReleaseDC(m_hwnd, hdc);
        }
    }
    if (outW > maxW) outW = maxW;

    int pad = Scale(6);
    int rowH = Scale(30);
    int sepH = Scale(9);
    int y = pad;

    m_itemRects.clear();
    for (size_t i = 0; i < m_items.size(); ++i) {
        m_itemRects.push_back({ pad, y, outW - pad, y + rowH });
        y += rowH;
        if (m_items[i].separatorAfter && i + 1 < m_items.size()) {
            y += sepH;
        }
    }
    outH = y + pad;
}

void ContextMenuPopup::Show(POINT screenPt, const std::vector<ContextMenuItem>& items, SelectCallback onSelect) {
    if (!m_hwnd || items.empty()) {
        if (onSelect) onSelect(-1);
        return;
    }
    if (m_onSelect) {
        auto prevCb = std::move(m_onSelect);
        m_onSelect = nullptr;
        prevCb(-1);
    }
    m_dpi = GetDpiForWindow(m_owner);
    if (m_dpi == 0) m_dpi = 96;
    RebuildResources();

    m_items = items;
    m_onSelect = std::move(onSelect);
    m_hovered = -1;
    m_isHiding = false;

    int w = 0, h = 0;
    ComputeLayout(w, h);

    // Clamp cleanly onto the current monitor work area
    HMONITOR mon = MonitorFromPoint(screenPt, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    int x = screenPt.x;
    int y = screenPt.y;
    if (mon && GetMonitorInfoW(mon, &mi)) {
        if (x + w > mi.rcWork.right) x = (std::max)(static_cast<int>(mi.rcWork.left), x - w);
        if (y + h > mi.rcWork.bottom) y = (std::max)(static_cast<int>(mi.rcWork.top), y - h);
    }

    SetWindowPos(m_hwnd, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE);
    AnimateWindow(m_hwnd, 85, AW_BLEND);
    if (!IsWindowVisible(m_hwnd)) ShowWindow(m_hwnd, SW_SHOW);
    SetForegroundWindow(m_hwnd);
    SetFocus(m_hwnd);
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void ContextMenuPopup::Hide() {
    if (!m_hwnd) return;
    if (IsWindowVisible(m_hwnd) && !m_isHiding) {
        m_isHiding = true;
        AnimateWindow(m_hwnd, 65, AW_HIDE | AW_BLEND);
        if (IsWindowVisible(m_hwnd)) ShowWindow(m_hwnd, SW_HIDE);
        m_isHiding = false;
    }
    if (m_onSelect) {
        auto cb = std::move(m_onSelect);
        m_onSelect = nullptr;
        cb(-1);
    }
}

bool ContextMenuPopup::IsVisible() const {
    return m_hwnd && IsWindowVisible(m_hwnd);
}

void ContextMenuPopup::Paint(HDC screenDc) {
    RECT rc{};
    GetClientRect(m_hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;

    HDC hdc = m_buf.Begin(screenDc, w, h);
    FillRect(hdc, &rc, m_bgBrush);

    HGDIOBJ oldPen = SelectObject(hdc, m_borderPen);
    HGDIOBJ oldBr = SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Rectangle(hdc, 0, 0, w, h);

    SetBkMode(hdc, TRANSPARENT);
    HGDIOBJ oldFont = SelectObject(hdc, m_font);

    for (size_t i = 0; i < m_items.size() && i < m_itemRects.size(); ++i) {
        const auto& item = m_items[i];
        const RECT& r = m_itemRects[i];

        if (static_cast<int>(i) == m_hovered && item.enabled) {
            FillSmoothRoundRect(hdc, r, static_cast<float>(Scale(7)), kMenuHover);
        }

        RECT tRc{ r.left + Scale(10), r.top, r.right - Scale(10), r.bottom };
        SelectObject(hdc, (item.bold && m_boldFont) ? m_boldFont : m_font);
        COLORREF fg = item.enabled ? (item.accent ? kTextAccent : kTextPrimary) : kTextMuted;
        SetTextColor(hdc, fg);
        DrawTextW(hdc, item.label.c_str(), -1, &tRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

        if (item.separatorAfter && i + 1 < m_items.size()) {
            int divY = r.bottom + Scale(4);
            RECT divRc{ Scale(10), divY, w - Scale(10), divY + 1 };
            FillRect(hdc, &divRc, m_divBrush);
        }
    }

    SelectObject(hdc, oldFont);
    SelectObject(hdc, oldBr);
    SelectObject(hdc, oldPen);
    m_buf.End(screenDc, w, h);
}

LRESULT CALLBACK ContextMenuPopup::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    ContextMenuPopup* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<ContextMenuPopup*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<ContextMenuPopup*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) return self->HandleMessage(hwnd, msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT ContextMenuPopup::HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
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
            int hov = -1;
            for (size_t i = 0; i < m_itemRects.size(); ++i) {
                const RECT& r = m_itemRects[i];
                if (x >= r.left && x <= r.right && y >= r.top && y <= r.bottom) {
                    hov = static_cast<int>(i);
                    break;
                }
            }
            if (hov != m_hovered) {
                m_hovered = hov;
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
            if (m_hovered != -1) {
                m_hovered = -1;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;

        case WM_LBUTTONUP: {
            int x = static_cast<short>(LOWORD(lParam));
            int y = static_cast<short>(HIWORD(lParam));
            for (size_t i = 0; i < m_itemRects.size() && i < m_items.size(); ++i) {
                const RECT& r = m_itemRects[i];
                if (x >= r.left && x <= r.right && y >= r.top && y <= r.bottom && m_items[i].enabled) {
                    int id = m_items[i].id;
                    auto cb = std::move(m_onSelect);
                    m_onSelect = nullptr;
                    Hide();
                    if (cb) cb(id);
                    return 0;
                }
            }
            Hide();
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
