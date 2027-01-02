#include "prompt_card.h"

#include <dwmapi.h>
#include <algorithm>

namespace {

constexpr wchar_t kPromptCardClass[] = L"NanamiLowerLeftPromptCard";

constexpr COLORREF kCardBg = RGB(0x16, 0x17, 0x1D);
constexpr COLORREF kBorderCol = RGB(0x2F, 0x35, 0x45);
constexpr COLORREF kPrimaryBg = RGB(0x2A, 0x7F, 0xFF);
constexpr COLORREF kPrimaryHover = RGB(0x3D, 0x8D, 0xFF);
constexpr COLORREF kDangerBg = RGB(0xD9, 0x3A, 0x3A);
constexpr COLORREF kDangerHover = RGB(0xEC, 0x4D, 0x4D);
constexpr COLORREF kSecondaryBg = RGB(0x23, 0x26, 0x30);
constexpr COLORREF kSecondaryHover = RGB(0x2E, 0x32, 0x40);
constexpr COLORREF kTextPrimary = RGB(0xF5, 0xF6, 0xFA);
constexpr COLORREF kTextMuted = RGB(0xA4, 0xAB, 0xBE);

#ifndef DWMWA_WINDOW_CORNER_PREFERENCE
#define DWMWA_WINDOW_CORNER_PREFERENCE 33
#endif
#ifndef DWMWA_BORDER_COLOR
#define DWMWA_BORDER_COLOR 34
#endif

} // namespace

PromptCard::PromptCard() = default;

PromptCard::~PromptCard() {
    DismissCancel();
    if (m_hwnd) {
        DestroyWindow(m_hwnd);
        m_hwnd = nullptr;
    }
    if (m_titleFont) DeleteObject(m_titleFont);
    if (m_bodyFont) DeleteObject(m_bodyFont);
    if (m_btnFont) DeleteObject(m_btnFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_primaryBrush) DeleteObject(m_primaryBrush);
    if (m_primaryHoverBrush) DeleteObject(m_primaryHoverBrush);
    if (m_dangerBrush) DeleteObject(m_dangerBrush);
    if (m_dangerHoverBrush) DeleteObject(m_dangerHoverBrush);
    if (m_secondaryBrush) DeleteObject(m_secondaryBrush);
    if (m_secondaryHoverBrush) DeleteObject(m_secondaryHoverBrush);
    if (m_borderPen) DeleteObject(m_borderPen);
}

int PromptCard::Scale(int px) const {
    return MulDiv(px, static_cast<int>(m_dpi), 96);
}

void PromptCard::RebuildResources() {
    if (m_resDpi == m_dpi && m_titleFont) return;
    m_resDpi = m_dpi;

    if (m_titleFont) DeleteObject(m_titleFont);
    if (m_bodyFont) DeleteObject(m_bodyFont);
    if (m_btnFont) DeleteObject(m_btnFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_primaryBrush) DeleteObject(m_primaryBrush);
    if (m_primaryHoverBrush) DeleteObject(m_primaryHoverBrush);
    if (m_dangerBrush) DeleteObject(m_dangerBrush);
    if (m_dangerHoverBrush) DeleteObject(m_dangerHoverBrush);
    if (m_secondaryBrush) DeleteObject(m_secondaryBrush);
    if (m_secondaryHoverBrush) DeleteObject(m_secondaryHoverBrush);
    if (m_borderPen) DeleteObject(m_borderPen);

    m_titleFont = CreateFontW(-Scale(14), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_bodyFont = CreateFontW(-Scale(12), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_btnFont = CreateFontW(-Scale(12), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");

    m_bgBrush = CreateSolidBrush(kCardBg);
    m_primaryBrush = CreateSolidBrush(kPrimaryBg);
    m_primaryHoverBrush = CreateSolidBrush(kPrimaryHover);
    m_dangerBrush = CreateSolidBrush(kDangerBg);
    m_dangerHoverBrush = CreateSolidBrush(kDangerHover);
    m_secondaryBrush = CreateSolidBrush(kSecondaryBg);
    m_secondaryHoverBrush = CreateSolidBrush(kSecondaryHover);
    m_borderPen = CreatePen(PS_SOLID, 1, kBorderCol);
}

bool PromptCard::Create(HINSTANCE hInstance, HWND owner) {
    m_owner = owner;
    m_dpi = GetDpiForWindow(owner);
    if (m_dpi == 0) m_dpi = 96;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DROPSHADOW;
    wc.lpfnWndProc = PromptCard::WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kPromptCardClass;
    RegisterClassExW(&wc);

    m_hwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW,
        kPromptCardClass,
        L"",
        WS_POPUP | WS_CLIPCHILDREN,
        0, 0, Scale(350), Scale(138),
        owner, nullptr, hInstance, this
    );
    if (!m_hwnd) return false;

    DWORD cornerPref = 2; // DWMWCP_ROUND
    DwmSetWindowAttribute(m_hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &cornerPref, sizeof(cornerPref));
    COLORREF bcol = kBorderCol;
    DwmSetWindowAttribute(m_hwnd, DWMWA_BORDER_COLOR, &bcol, sizeof(bcol));

    RebuildResources();
    return true;
}

void PromptCard::Reposition(int railWidthPx) {
    if (!m_hwnd || !m_owner) return;
    m_railWidth = railWidthPx;
    m_dpi = GetDpiForWindow(m_owner);
    if (m_dpi == 0) m_dpi = 96;
    RebuildResources();

    RECT client{};
    GetClientRect(m_owner, &client);
    int cw = client.right - client.left;
    int ch = client.bottom - client.top;

    int maxCardW = m_choiceMode ? Scale(396) : Scale(360);
    int cardW = (std::min)(maxCardW, (std::max)(Scale(250), cw - railWidthPx - Scale(32)));
    int btnAreaH = Scale(58);
    if (m_choiceMode) {
        int rows = (static_cast<int>(m_choiceLabels.size()) + 1) / 2;
        if (rows < 1) rows = 1;
        btnAreaH = rows * Scale(30) + (rows - 1) * Scale(8) + Scale(24);
    }
    int minH = Scale(80) + btnAreaH;
    int cardH = minH;
    if (m_hwnd && m_bodyFont && !m_body.empty()) {
        HDC hdc = GetDC(m_hwnd);
        if (hdc) {
            HGDIOBJ oldF = SelectObject(hdc, m_bodyFont);
            RECT calc{ 0, 0, cardW - Scale(28), 0 };
            DrawTextW(hdc, m_body.c_str(), -1, &calc, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_CALCRECT | DT_NOPREFIX);
            SelectObject(hdc, oldF);
            ReleaseDC(m_hwnd, hdc);
            int neededH = Scale(38) + (calc.bottom - calc.top) + btnAreaH;
            cardH = (std::clamp)(neededH, minH, Scale(260));
        }
    }

    int cardX = m_rightSide ? (cw - railWidthPx - Scale(14) - cardW) : (railWidthPx + Scale(14));
    POINT pos{ cardX, (std::max)(Scale(14), ch - cardH - Scale(14)) };
    ClientToScreen(m_owner, &pos);

    SetWindowPos(m_hwnd, HWND_TOP, pos.x, pos.y, cardW, cardH, SWP_NOACTIVATE);
    ComputeLayout();
}

void PromptCard::ComputeLayout() {
    RECT rc{};
    GetClientRect(m_hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    int pad = Scale(14);
    int btnH = Scale(30);
    int btnY = h - pad - btnH;

    m_choiceRects.clear();
    if (m_choiceMode) {
        m_primaryRect = { 0, 0, 0, 0 };
        m_secondaryRect = { 0, 0, 0, 0 };
        size_t n = m_choiceLabels.size();
        if (n == 0) return;
        int gap = Scale(8);
        int rows = (static_cast<int>(n) + 1) / 2;
        int totalBtnH = rows * btnH + (rows - 1) * gap;
        int startY = h - pad - totalBtnH;
        int innerW = w - pad * 2;
        for (size_t i = 0; i < n; ++i) {
            int row = static_cast<int>(i / 2);
            int col = static_cast<int>(i % 2);
            bool singleInRow = (col == 0 && i + 1 == n);
            int yTop = startY + row * (btnH + gap);
            if (singleInRow) {
                m_choiceRects.push_back({ pad, yTop, w - pad, yTop + btnH });
            } else {
                int halfW = (innerW - gap) / 2;
                int xLeft = (col == 0) ? pad : (pad + halfW + gap);
                int xRight = (col == 0) ? (pad + halfW) : (w - pad);
                m_choiceRects.push_back({ xLeft, yTop, xRight, yTop + btnH });
            }
        }
        return;
    }

    auto measureBtn = [&](const std::wstring& txt, int minW, int maxW) -> int {
        int out = minW;
        if (m_hwnd && m_btnFont && !txt.empty()) {
            HDC hdc = GetDC(m_hwnd);
            if (hdc) {
                HGDIOBJ oldF = SelectObject(hdc, m_btnFont);
                SIZE sz{};
                if (GetTextExtentPoint32W(hdc, txt.c_str(), static_cast<int>(txt.size()), &sz)) {
                    int needed = sz.cx + Scale(24);
                    if (needed > out) out = needed;
                }
                SelectObject(hdc, oldF);
                ReleaseDC(m_hwnd, hdc);
            }
        }
        return (std::min)(maxW, out);
    };

    if (m_secondaryLabel.empty()) {
        int btnW = measureBtn(m_primaryLabel, Scale(92), (std::max)(Scale(92), w - pad * 2));
        m_primaryRect = { w - pad - btnW, btnY, w - pad, btnY + btnH };
        m_secondaryRect = { 0, 0, 0, 0 };
    } else {
        int gap = Scale(8);
        int btnW2 = measureBtn(m_secondaryLabel, Scale(80), Scale(116));
        int maxPriW = (std::max)(Scale(116), w - pad * 2 - gap - btnW2);
        int btnW1 = measureBtn(m_primaryLabel, Scale(116), maxPriW);
        m_primaryRect = { w - pad - btnW1, btnY, w - pad, btnY + btnH };
        m_secondaryRect = { m_primaryRect.left - gap - btnW2, btnY, m_primaryRect.left - gap, btnY + btnH };
    }
}

void PromptCard::Show(
    int railWidthPx,
    const std::wstring& title,
    const std::wstring& body,
    const std::wstring& primaryBtn,
    const std::wstring& secondaryBtn,
    DecisionCallback onDecision,
    bool destructive
) {
    // Cancel any existing pending prompt cleanly so deferrals never leak
    if (m_onDecision) {
        m_wasDismissed = true;
        auto prev = std::move(m_onDecision);
        m_onDecision = nullptr;
        prev(false);
    }
    if (m_onChoice) {
        m_wasDismissed = true;
        auto prev = std::move(m_onChoice);
        m_onChoice = nullptr;
        prev(-1);
    }

    m_choiceMode = false;
    m_choiceLabels.clear();
    m_choiceRects.clear();
    m_title = title;
    m_body = body;
    m_primaryLabel = primaryBtn;
    m_secondaryLabel = secondaryBtn;
    m_onDecision = std::move(onDecision);
    m_destructive = destructive;
    m_wasDismissed = false;
    m_isResolving = false;
    m_hoveredBtn = 0;

    Reposition(railWidthPx);
    AnimateWindow(m_hwnd, 115, AW_SLIDE | AW_VER_NEGATIVE);
    if (!IsWindowVisible(m_hwnd)) ShowWindow(m_hwnd, SW_SHOW);
    SetForegroundWindow(m_hwnd);
    SetFocus(m_hwnd);
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void PromptCard::ShowChoices(
    int railWidthPx,
    const std::wstring& title,
    const std::wstring& body,
    const std::vector<std::wstring>& buttons,
    ChoiceCallback onChoice,
    int primaryIndex,
    bool stealFocus
) {
    if (m_onDecision) {
        m_wasDismissed = true;
        auto prev = std::move(m_onDecision);
        m_onDecision = nullptr;
        prev(false);
    }
    if (m_onChoice) {
        m_wasDismissed = true;
        auto prev = std::move(m_onChoice);
        m_onChoice = nullptr;
        prev(-1);
    }

    m_choiceMode = true;
    m_choiceLabels = buttons;
    m_choicePrimaryIndex = primaryIndex;
    m_onChoice = std::move(onChoice);
    m_title = title;
    m_body = body;
    m_primaryLabel.clear();
    m_secondaryLabel.clear();
    m_destructive = false;
    m_wasDismissed = false;
    m_isResolving = false;
    m_hoveredBtn = 0;

    Reposition(railWidthPx);
    if (stealFocus) {
        AnimateWindow(m_hwnd, 115, AW_SLIDE | AW_VER_NEGATIVE);
        if (!IsWindowVisible(m_hwnd)) ShowWindow(m_hwnd, SW_SHOW);
        SetForegroundWindow(m_hwnd);
        SetFocus(m_hwnd);
    } else {
        ShowWindow(m_hwnd, SW_SHOWNOACTIVATE);
    }
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void PromptCard::DismissCancel() {
    if (IsVisible()) {
        if (m_choiceMode) ResolveChoice(-1, true);
        else Resolve(false, true);
    } else if (m_onDecision) {
        m_wasDismissed = true;
        auto cb = std::move(m_onDecision);
        m_onDecision = nullptr;
        cb(false);
    } else if (m_onChoice) {
        m_wasDismissed = true;
        auto cb = std::move(m_onChoice);
        m_onChoice = nullptr;
        cb(-1);
    }
}

void PromptCard::Resolve(bool accepted, bool dismissed) {
    if (m_isResolving) return;
    m_isResolving = true;
    m_wasDismissed = dismissed;
    if (m_hwnd && IsWindowVisible(m_hwnd)) {
        AnimateWindow(m_hwnd, 85, AW_HIDE | AW_SLIDE | AW_VER_POSITIVE);
        if (IsWindowVisible(m_hwnd)) ShowWindow(m_hwnd, SW_HIDE);
    }
    auto cb = std::move(m_onDecision);
    m_onDecision = nullptr;
    m_isResolving = false;
    if (cb) {
        cb(accepted);
    }
}

void PromptCard::ResolveChoice(int choiceIndex, bool dismissed) {
    if (m_isResolving) return;
    m_isResolving = true;
    m_wasDismissed = dismissed;
    if (m_hwnd && IsWindowVisible(m_hwnd)) {
        ShowWindow(m_hwnd, SW_HIDE);
    }
    auto cb = std::move(m_onChoice);
    m_onChoice = nullptr;
    m_isResolving = false;
    if (cb) {
        cb(choiceIndex);
    }
}

bool PromptCard::IsVisible() const {
    return m_hwnd && IsWindowVisible(m_hwnd);
}

void PromptCard::Paint(HDC screenDc) {
    RECT rc{};
    GetClientRect(m_hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;

    HDC hdc = m_buf.Begin(screenDc, w, h);
    ComputeLayout();
    FillRect(hdc, &rc, m_bgBrush);

    HGDIOBJ oldPen = SelectObject(hdc, m_borderPen);
    HGDIOBJ oldBr = SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Rectangle(hdc, 0, 0, w, h);

    SetBkMode(hdc, TRANSPARENT);
    HGDIOBJ oldFont = SelectObject(hdc, m_titleFont);

    int pad = Scale(14);
    RECT titleRc{ pad, Scale(12), w - pad, Scale(34) };
    SetTextColor(hdc, kTextPrimary);
    DrawTextW(hdc, m_title.c_str(), -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    int bodyBottom = m_choiceMode && !m_choiceRects.empty()
        ? (m_choiceRects[0].top - Scale(10))
        : (h - Scale(52));
    RECT bodyRc{ pad, Scale(36), w - pad, bodyBottom };
    SelectObject(hdc, m_bodyFont);
    SetTextColor(hdc, kTextMuted);
    DrawTextW(hdc, m_body.c_str(), -1, &bodyRc, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS | DT_NOPREFIX);

    SelectObject(hdc, GetStockObject(NULL_PEN));
    SelectObject(hdc, m_btnFont);

    if (m_choiceMode) {
        for (size_t i = 0; i < m_choiceLabels.size() && i < m_choiceRects.size(); ++i) {
            bool isPri = (static_cast<int>(i) == m_choicePrimaryIndex);
            bool hov = (m_hoveredBtn == static_cast<int>(i) + 1);
            HBRUSH br = isPri
                ? (hov ? m_primaryHoverBrush : m_primaryBrush)
                : (hov ? m_secondaryHoverBrush : m_secondaryBrush);
            SelectObject(hdc, br);
            const RECT& r = m_choiceRects[i];
            RoundRect(hdc, r.left, r.top, r.right, r.bottom, Scale(7), Scale(7));
            SetTextColor(hdc, kTextPrimary);
            RECT txtRc = r;
            txtRc.left += Scale(6);
            txtRc.right -= Scale(6);
            DrawTextW(hdc, m_choiceLabels[i].c_str(), -1, &txtRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        }
    } else {
        if (!m_secondaryLabel.empty()) {
            SelectObject(hdc, m_hoveredBtn == 2 ? m_secondaryHoverBrush : m_secondaryBrush);
            RoundRect(hdc, m_secondaryRect.left, m_secondaryRect.top, m_secondaryRect.right, m_secondaryRect.bottom, Scale(7), Scale(7));
            SetTextColor(hdc, kTextPrimary);
            RECT secCopy = m_secondaryRect;
            secCopy.left += Scale(6);
            secCopy.right -= Scale(6);
            DrawTextW(hdc, m_secondaryLabel.c_str(), -1, &secCopy, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        }

        HBRUSH priBrush = m_destructive
            ? (m_hoveredBtn == 1 ? m_dangerHoverBrush : m_dangerBrush)
            : (m_hoveredBtn == 1 ? m_primaryHoverBrush : m_primaryBrush);
        SelectObject(hdc, priBrush);
        RoundRect(hdc, m_primaryRect.left, m_primaryRect.top, m_primaryRect.right, m_primaryRect.bottom, Scale(7), Scale(7));
        SetTextColor(hdc, kTextPrimary);
        RECT priCopy = m_primaryRect;
        priCopy.left += Scale(6);
        priCopy.right -= Scale(6);
        DrawTextW(hdc, m_primaryLabel.c_str(), -1, &priCopy, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    }

    SelectObject(hdc, oldFont);
    SelectObject(hdc, oldBr);
    SelectObject(hdc, oldPen);
    m_buf.End(screenDc, w, h);
}

LRESULT CALLBACK PromptCard::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    PromptCard* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<PromptCard*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<PromptCard*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) return self->HandleMessage(hwnd, msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT PromptCard::HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                if (m_choiceMode) ResolveChoice(-1, true);
                else Resolve(false, true);
                return 0;
            }
            if (wParam == VK_RETURN) {
                if (m_choiceMode) ResolveChoice(m_choicePrimaryIndex, false);
                else Resolve(true);
                return 0;
            }
            break;

        case WM_MOUSEMOVE: {
            int x = static_cast<short>(LOWORD(lParam));
            int y = static_cast<short>(HIWORD(lParam));
            auto inRect = [&](const RECT& r) { return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom; };
            int hov = 0;
            if (m_choiceMode) {
                for (size_t i = 0; i < m_choiceRects.size(); ++i) {
                    if (inRect(m_choiceRects[i])) {
                        hov = static_cast<int>(i) + 1;
                        break;
                    }
                }
            } else {
                if (inRect(m_primaryRect)) hov = 1;
                else if (!m_secondaryLabel.empty() && inRect(m_secondaryRect)) hov = 2;
            }
            if (hov != m_hoveredBtn) {
                m_hoveredBtn = hov;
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
            if (m_choiceMode) {
                for (size_t i = 0; i < m_choiceRects.size(); ++i) {
                    if (inRect(m_choiceRects[i])) {
                        ResolveChoice(static_cast<int>(i), false);
                        break;
                    }
                }
            } else {
                if (inRect(m_primaryRect)) {
                    Resolve(true);
                } else if (!m_secondaryLabel.empty() && inRect(m_secondaryRect)) {
                    Resolve(false);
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
