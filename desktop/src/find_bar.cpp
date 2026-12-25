#include "find_bar.h"

#include <commctrl.h>
#include <algorithm>

namespace {

constexpr wchar_t kFindBarClass[] = L"NanamiFindBarPopup";
constexpr int kFindEditId = 4101;
constexpr UINT_PTR kFindDebounceTimerId = 4105;

constexpr COLORREF kBarBg = RGB(0x14, 0x16, 0x1D);
constexpr COLORREF kBarBorder = RGB(0x2A, 0x2E, 0x3B);
constexpr COLORREF kFocusBorder = RGB(0x3E, 0x91, 0xFF);
constexpr COLORREF kBtnHover = RGB(0x24, 0x28, 0x34);
constexpr COLORREF kTextPrimary = RGB(0xF5, 0xF6, 0xFA);
constexpr COLORREF kTextMuted = RGB(0x8C, 0x93, 0xA8);
constexpr COLORREF kNoMatchCol = RGB(0xFF, 0x70, 0x70);

HFONT CreateFindFluentFont(int px) {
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

std::wstring ReadFindEditText(HWND edit) {
    if (!edit) return {};
    int len = GetWindowTextLengthW(edit);
    if (len <= 0) return {};
    std::wstring buf(static_cast<size_t>(len), L'\0');
    GetWindowTextW(edit, buf.data(), len + 1);
    return buf;
}

} // namespace

FindBar::FindBar(QueryCallback onQuery, StepCallback onStep, CloseCallback onClose)
    : m_onQuery(std::move(onQuery)),
      m_onStep(std::move(onStep)),
      m_onClose(std::move(onClose)) {}

FindBar::~FindBar() {
    if (m_edit) RemoveWindowSubclass(m_edit, FindBar::EditProc, 1);
    if (m_hwnd) DestroyWindow(m_hwnd);
    if (m_editFont) DeleteObject(m_editFont);
    if (m_countFont) DeleteObject(m_countFont);
    if (m_iconFont) DeleteObject(m_iconFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);
}

int FindBar::Scale(int px) const {
    return MulDiv(px, static_cast<int>(m_dpi), 96);
}

void FindBar::RebuildResources() {
    if (m_resDpi == m_dpi && m_editFont && m_bgBrush) return;
    m_resDpi = m_dpi;

    if (m_editFont) DeleteObject(m_editFont);
    if (m_countFont) DeleteObject(m_countFont);
    if (m_iconFont) DeleteObject(m_iconFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);

    m_editFont = CreateFontW(-Scale(14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Plus Jakarta Sans");
    m_countFont = CreateFontW(-Scale(12), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Plus Jakarta Sans");
    m_iconFont = CreateFindFluentFont(Scale(13));
    m_bgBrush = CreateSolidBrush(kBarBg);

    if (m_edit && m_editFont) {
        SendMessageW(m_edit, WM_SETFONT, reinterpret_cast<WPARAM>(m_editFont), TRUE);
    }
}

bool FindBar::Create(HINSTANCE hInstance, HWND owner) {
    m_owner = owner;
    m_dpi = GetDpiForWindow(owner);
    if (m_dpi == 0) m_dpi = 96;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DROPSHADOW;
    wc.lpfnWndProc = FindBar::WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kFindBarClass;
    RegisterClassExW(&wc);

    m_hwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW,
        kFindBarClass,
        L"",
        WS_POPUP | WS_CLIPCHILDREN,
        0, 0, Scale(344), Scale(46),
        owner, nullptr, hInstance, this
    );
    if (!m_hwnd) return false;

    m_edit = CreateWindowExW(
        0, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | ES_LEFT,
        0, 0, 100, 24,
        m_hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kFindEditId)), hInstance, nullptr
    );
    if (m_edit) {
        SetWindowSubclass(m_edit, FindBar::EditProc, 1, reinterpret_cast<DWORD_PTR>(this));
    }

    RebuildResources();
    ComputeLayout();
    return true;
}

void FindBar::ComputeLayout() {
    if (!m_hwnd) return;
    RECT rc{};
    GetClientRect(m_hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;

    int padX = Scale(10);
    int btnSz = Scale(28);
    int btnY = (h - btnSz) / 2;
    int gap = Scale(4);

    m_closeRect = { w - padX - btnSz, btnY, w - padX, btnY + btnSz };
    m_nextRect = { m_closeRect.left - gap - btnSz, btnY, m_closeRect.left - gap, btnY + btnSz };
    m_prevRect = { m_nextRect.left - gap - btnSz, btnY, m_nextRect.left - gap, btnY + btnSz };

    int countW = Scale(68);
    m_countRect = { m_prevRect.left - Scale(6) - countW, 0, m_prevRect.left - Scale(6), h };

    int iconSz = Scale(24);
    m_iconRect = { padX, (h - iconSz) / 2, padX + iconSz, (h + iconSz) / 2 };

    if (m_edit) {
        int editLeft = m_iconRect.right + Scale(4);
        int editRight = m_countRect.left - Scale(6);
        int editH = Scale(22);
        int editY = (h - editH) / 2;
        int editW = (std::max)(Scale(60), editRight - editLeft);
        RECT cur{};
        GetWindowRect(m_edit, &cur);
        MapWindowPoints(nullptr, m_hwnd, reinterpret_cast<POINT*>(&cur), 2);
        if (cur.left != editLeft || cur.top != editY || (cur.right - cur.left) != editW || (cur.bottom - cur.top) != editH) {
            MoveWindow(m_edit, editLeft, editY, editW, editH, FALSE);
        }
    }
}

void FindBar::Reposition(int railWidthPx) {
    if (!m_hwnd || !m_owner) return;
    m_railWidth = railWidthPx;
    UINT newDpi = GetDpiForWindow(m_owner);
    if (newDpi > 0 && newDpi != m_dpi) {
        m_dpi = newDpi;
        RebuildResources();
    }

    RECT ownerClient{};
    GetClientRect(m_owner, &ownerClient);
    POINT tl{ ownerClient.left, ownerClient.top };
    POINT br{ ownerClient.right, ownerClient.bottom };
    ClientToScreen(m_owner, &tl);
    ClientToScreen(m_owner, &br);

    int barW = Scale(348);
    int barH = Scale(46);
    int margin = Scale(14);
    int contentLeft = m_rightSide ? tl.x : (tl.x + m_railWidth + 1);
    int contentRight = m_rightSide ? (br.x - m_railWidth - 1) : br.x;
    int availW = (std::max)(Scale(220), contentRight - contentLeft - margin * 2);
    if (barW > availW) barW = availW;

    int x = m_rightSide ? (contentLeft + margin) : (contentRight - barW - margin);
    int y = tl.y + margin;

    SetWindowPos(m_hwnd, HWND_TOP, x, y, barW, barH, SWP_NOACTIVATE);
    HRGN rgn = CreateRoundRectRgn(0, 0, barW + 1, barH + 1, Scale(28), Scale(28));
    SetWindowRgn(m_hwnd, rgn, TRUE);
    ComputeLayout();
}

void FindBar::Show(int railWidthPx) {
    if (!m_hwnd) return;
    bool wasVisible = IsVisible();
    Reposition(railWidthPx);
    if (!wasVisible) {
        ShowWindow(m_hwnd, SW_SHOW);
    }
    SetForegroundWindow(m_hwnd);
    if (m_edit) {
        SetFocus(m_edit);
        SendMessageW(m_edit, EM_SETSEL, 0, -1);
    }
    InvalidateRect(m_hwnd, nullptr, FALSE);
    if (!wasVisible && !m_query.empty() && m_onQuery) {
        KillTimer(m_hwnd, kFindDebounceTimerId);
        m_queryPending = false;
        m_onQuery(m_query);
    }
}

void FindBar::Hide() {
    if (!m_hwnd || !IsWindowVisible(m_hwnd) || m_isHiding) return;
    m_isHiding = true;
    KillTimer(m_hwnd, kFindDebounceTimerId);
    m_queryPending = false;
    m_currentMatch = 0;
    m_totalMatches = 0;
    m_lastHideTick = GetTickCount64();
    ShowWindow(m_hwnd, SW_HIDE);
    m_hoveredBtn = 0;
    if (m_onClose) m_onClose();
    m_isHiding = false;
}

bool FindBar::IsVisible() const {
    return m_hwnd && IsWindowVisible(m_hwnd);
}

void FindBar::UpdateMatches(int current, int total) {
    m_currentMatch = current;
    m_totalMatches = total;
    if (IsVisible()) {
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }
}

void FindBar::Paint(HDC hdc) {
    RECT rc{};
    GetClientRect(m_hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;

    bool focused = (m_edit && GetFocus() == m_edit);
    FillRect(hdc, &rc, m_bgBrush);

    // Subtle 1px rounded outline
    RECT outer{ 0, 0, w, h };
    FillSmoothRoundRect(hdc, outer, static_cast<float>(Scale(14)), focused ? kFocusBorder : kBarBorder);
    RECT inner{ 1, 1, w - 1, h - 1 };
    FillSmoothRoundRect(hdc, inner, static_cast<float>(Scale(13)), kBarBg);

    SetBkMode(hdc, TRANSPARENT);

    // Magnifying glass icon
    HGDIOBJ oldFont = SelectObject(hdc, m_iconFont);
    SetTextColor(hdc, focused ? kFocusBorder : kTextMuted);
    DrawTextW(hdc, L"\uE721", 1, &m_iconRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // Match counter
    if (!m_query.empty()) {
        std::wstring cnt = std::to_wstring(m_currentMatch) + L" / " + std::to_wstring(m_totalMatches);
        SelectObject(hdc, m_countFont);
        SetTextColor(hdc, m_totalMatches == 0 ? kNoMatchCol : kTextMuted);
        DrawTextW(hdc, cnt.c_str(), -1, &m_countRect, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }

    auto drawBtn = [&](const RECT& r, const wchar_t* glyph, int id, bool enabled) {
        if (m_hoveredBtn == id && enabled) {
            FillSmoothRoundRect(hdc, r, static_cast<float>(Scale(8)), kBtnHover);
        }
        SelectObject(hdc, m_iconFont);
        SetTextColor(hdc, !enabled ? RGB(0x4A, 0x4F, 0x5E) : (m_hoveredBtn == id ? kTextPrimary : kTextMuted));
        RECT tr = r;
        DrawTextW(hdc, glyph, 1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    };

    bool hasMatches = (m_totalMatches > 0);
    drawBtn(m_prevRect, L"\uE70E", 1, hasMatches);
    drawBtn(m_nextRect, L"\uE70D", 2, hasMatches);
    drawBtn(m_closeRect, L"\uE711", 3, true);
    SelectObject(hdc, oldFont);
}

LRESULT CALLBACK FindBar::EditProc(
    HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData
) {
    auto* self = reinterpret_cast<FindBar*>(dwRefData);
    if (msg == WM_SETFOCUS || msg == WM_KILLFOCUS) {
        if (self && self->m_hwnd) InvalidateRect(self->m_hwnd, nullptr, FALSE);
    }
    if (msg == WM_KEYDOWN && self) {
        bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        if (wParam == VK_ESCAPE) {
            self->Hide();
            return 0;
        }
        if (wParam == VK_RETURN || wParam == VK_F3 || (ctrl && wParam == 'G')) {
            if (self->m_queryPending) {
                KillTimer(self->m_hwnd, kFindDebounceTimerId);
                self->m_queryPending = false;
                if (self->m_onQuery) self->m_onQuery(self->m_query);
                return 0;
            }
            if (self->m_onStep) self->m_onStep(!shift);
            return 0;
        }
        if (ctrl && wParam == 'F') {
            SendMessageW(hwnd, EM_SETSEL, 0, -1);
            return 0;
        }
    }
    if (msg == WM_CHAR && (wParam == VK_RETURN || wParam == VK_ESCAPE)) {
        return 0; // suppress system beep
    }
    if (msg == WM_NCDESTROY) {
        RemoveWindowSubclass(hwnd, FindBar::EditProc, uIdSubclass);
    }
    if (msg == WM_PAINT && self) {
        LRESULT res = DefSubclassProc(hwnd, msg, wParam, lParam);
        if (GetWindowTextLengthW(hwnd) == 0) {
            HideCaret(hwnd);
            HDC hdc = GetDC(hwnd);
            if (hdc) {
                RECT rc{};
                GetClientRect(hwnd, &rc);
                SetBkMode(hdc, TRANSPARENT);
                SetTextColor(hdc, RGB(0x76, 0x7E, 0x92));
                HGDIOBJ oldF = SelectObject(hdc, self->m_editFont);
                DrawTextW(hdc, L"Find in page...", -1, &rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
                SelectObject(hdc, oldF);
                ReleaseDC(hwnd, hdc);
            }
            ShowCaret(hwnd);
        }
        return res;
    }
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK FindBar::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    FindBar* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<FindBar*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<FindBar*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) return self->HandleMessage(hwnd, msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT FindBar::HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_COMMAND: {
            if (LOWORD(wParam) == kFindEditId && HIWORD(wParam) == EN_CHANGE) {
                m_query = ReadFindEditText(m_edit);
                if (m_query.empty()) {
                    KillTimer(hwnd, kFindDebounceTimerId);
                    m_queryPending = false;
                    m_currentMatch = 0;
                    m_totalMatches = 0;
                    if (m_onQuery) m_onQuery(m_query);
                } else {
                    m_queryPending = true;
                    SetTimer(hwnd, kFindDebounceTimerId, 70, nullptr);
                }
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            break;
        }

        case WM_TIMER: {
            if (wParam == kFindDebounceTimerId) {
                KillTimer(hwnd, kFindDebounceTimerId);
                if (m_queryPending) {
                    m_queryPending = false;
                    if (m_onQuery) m_onQuery(m_query);
                }
                return 0;
            }
            break;
        }

        case WM_CTLCOLOREDIT: {
            HDC editDc = reinterpret_cast<HDC>(wParam);
            SetTextColor(editDc, kTextPrimary);
            SetBkColor(editDc, kBarBg);
            return reinterpret_cast<LRESULT>(m_bgBrush);
        }

        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                Hide();
                return 0;
            }
            break;

        case WM_MOUSEMOVE: {
            int x = static_cast<short>(LOWORD(lParam));
            int y = static_cast<short>(HIWORD(lParam));
            auto inRect = [&](const RECT& r) { return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom; };
            int nextHov = 0;
            if (inRect(m_prevRect)) nextHov = 1;
            else if (inRect(m_nextRect)) nextHov = 2;
            else if (inRect(m_closeRect)) nextHov = 3;
            if (nextHov != m_hoveredBtn) {
                m_hoveredBtn = nextHov;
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
            if (m_hoveredBtn != 0) {
                m_hoveredBtn = 0;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;

        case WM_LBUTTONUP: {
            int x = static_cast<short>(LOWORD(lParam));
            int y = static_cast<short>(HIWORD(lParam));
            auto inRect = [&](const RECT& r) { return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom; };
            if (inRect(m_closeRect)) {
                Hide();
                return 0;
            }
            if (inRect(m_prevRect) && m_totalMatches > 0) {
                if (m_onStep) m_onStep(false);
                return 0;
            }
            if (inRect(m_nextRect) && m_totalMatches > 0) {
                if (m_onStep) m_onStep(true);
                return 0;
            }
            if (m_edit) SetFocus(m_edit);
            return 0;
        }

        case WM_ERASEBKGND:
            return 1;

        case WM_PRINTCLIENT: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            if (hdc) {
                RECT rc{};
                GetClientRect(hwnd, &rc);
                int w = rc.right - rc.left;
                int h = rc.bottom - rc.top;
                HDC mem = m_buf.Begin(hdc, w, h);
                Paint(mem ? mem : hdc);
                if (mem) m_buf.End(hdc, w, h);
            }
            return 0;
        }

        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc{};
            GetClientRect(hwnd, &rc);
            int w = rc.right - rc.left;
            int h = rc.bottom - rc.top;
            HDC mem = m_buf.Begin(hdc, w, h);
            Paint(mem ? mem : hdc);
            if (mem) m_buf.End(hdc, w, h);
            EndPaint(hwnd, &ps);
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
