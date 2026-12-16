#include "spotlight.h"
#include "core_bridge.h"

#include <dwmapi.h>
#include <commctrl.h>
#include <algorithm>

namespace {

constexpr wchar_t kSpotlightClassName[] = L"NanamiSpotlightPopup";
constexpr int kEditControlId = 1001;

constexpr COLORREF kCardBg = RGB(0x16, 0x17, 0x1C);
constexpr COLORREF kAccent = RGB(0x2A, 0x7F, 0xFF);
constexpr COLORREF kPillBg = RGB(0x1D, 0x2A, 0x42);
constexpr COLORREF kDivider = RGB(0x25, 0x28, 0x33);
constexpr COLORREF kTextPrimary = RGB(0xF3, 0xF4, 0xF8);
constexpr COLORREF kTextSecondary = RGB(0xC8, 0xCD, 0xDC);
constexpr COLORREF kTextMuted = RGB(0x7D, 0x84, 0x98);

#ifndef DWMWA_WINDOW_CORNER_PREFERENCE
#define DWMWA_WINDOW_CORNER_PREFERENCE 33
#endif
#ifndef DWMWA_BORDER_COLOR
#define DWMWA_BORDER_COLOR 34
#endif

enum DwmCornerPref : DWORD {
    kDwmCornerRound = 2
};

HFONT CreateFluentIconFont(int pixelHeight) {
    HFONT f = CreateFontW(
        -pixelHeight, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe Fluent Icons"
    );
    if (!f) {
        f = CreateFontW(
            -pixelHeight, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe MDL2 Assets"
        );
    }
    return f;
}

} // namespace

SpotlightWindow::SpotlightWindow(CoreBridge& core, SubmitCallback onSubmit, DismissCallback onDismiss)
    : m_core(core), m_onSubmit(std::move(onSubmit)), m_onDismiss(std::move(onDismiss)) {}

SpotlightWindow::~SpotlightWindow() {
    if (m_editFont) DeleteObject(m_editFont);
    if (m_iconFont) DeleteObject(m_iconFont);
    if (m_badgeFont) DeleteObject(m_badgeFont);
    if (m_labelFont) DeleteObject(m_labelFont);
    if (m_hintFont) DeleteObject(m_hintFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_pillBrush) DeleteObject(m_pillBrush);
    if (m_borderPen) DeleteObject(m_borderPen);
    if (m_divPen) DeleteObject(m_divPen);
    if (m_hwnd) DestroyWindow(m_hwnd);
}

int SpotlightWindow::Scale(int px) const {
    return MulDiv(px, static_cast<int>(m_dpi), 96);
}

void SpotlightWindow::RebuildResources() {
    if (m_resDpi == m_dpi && m_editFont) return;
    m_resDpi = m_dpi;

    if (m_editFont) DeleteObject(m_editFont);
    if (m_iconFont) DeleteObject(m_iconFont);
    if (m_badgeFont) DeleteObject(m_badgeFont);
    if (m_labelFont) DeleteObject(m_labelFont);
    if (m_hintFont) DeleteObject(m_hintFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_pillBrush) DeleteObject(m_pillBrush);
    if (m_borderPen) DeleteObject(m_borderPen);
    if (m_divPen) DeleteObject(m_divPen);

    m_editFont = CreateFontW(
        -Scale(18), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI"
    );
    m_iconFont = CreateFluentIconFont(Scale(16));
    m_badgeFont = CreateFontW(
        -Scale(10), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI"
    );
    m_labelFont = CreateFontW(
        -Scale(12), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI"
    );
    m_hintFont = CreateFontW(
        -Scale(11), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI"
    );

    m_bgBrush = CreateSolidBrush(kCardBg);
    m_pillBrush = CreateSolidBrush(kPillBg);
    m_borderPen = CreatePen(PS_SOLID, 1, kAccent);
    m_divPen = CreatePen(PS_SOLID, 1, kDivider);

    if (m_edit && m_editFont) {
        SendMessageW(m_edit, WM_SETFONT, reinterpret_cast<WPARAM>(m_editFont), TRUE);
    }
}

bool SpotlightWindow::Create(HINSTANCE hInstance, HWND owner) {
    m_owner = owner;
    m_dpi = GetDpiForWindow(owner);
    if (m_dpi == 0) m_dpi = 96;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DROPSHADOW;
    wc.lpfnWndProc = SpotlightWindow::WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kSpotlightClassName;
    RegisterClassExW(&wc);

    m_hwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW,
        kSpotlightClassName,
        L"",
        WS_POPUP | WS_CLIPCHILDREN,
        0, 0, Scale(580), Scale(92),
        owner,
        nullptr,
        hInstance,
        this
    );
    if (!m_hwnd) return false;

    DWORD cornerPref = kDwmCornerRound;
    DwmSetWindowAttribute(m_hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &cornerPref, sizeof(cornerPref));
    COLORREF borderCol = RGB(0x2F, 0x35, 0x45);
    DwmSetWindowAttribute(m_hwnd, DWMWA_BORDER_COLOR, &borderCol, sizeof(borderCol));

    m_edit = CreateWindowExW(
        0,
        L"EDIT",
        L"",
        WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | ES_LEFT,
        0, 0, 100, 26,
        m_hwnd,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(kEditControlId)),
        hInstance,
        nullptr
    );
    if (!m_edit) return false;

    RebuildResources();
    SetWindowSubclass(m_edit, SpotlightWindow::EditSubclassProc, 1, reinterpret_cast<DWORD_PTR>(this));
    LayoutChildren();
    return true;
}

void SpotlightWindow::LayoutChildren() {
    if (!m_hwnd || !m_edit) return;
    RECT rc{};
    GetClientRect(m_hwnd, &rc);
    int left = Scale(46);
    int top = Scale(14);
    int width = (std::max)(Scale(120), static_cast<int>(rc.right - rc.left) - left - Scale(18));
    int height = Scale(26);
    MoveWindow(m_edit, left, top, width, height, TRUE);
}

void SpotlightWindow::Reposition() {
    if (!m_hwnd || !m_owner) return;
    m_dpi = GetDpiForWindow(m_owner);
    if (m_dpi == 0) m_dpi = 96;
    RebuildResources();

    RECT ownerRect{};
    GetWindowRect(m_owner, &ownerRect);
    int ownerW = ownerRect.right - ownerRect.left;
    int ownerH = ownerRect.bottom - ownerRect.top;

    int targetW = (std::min)(Scale(580), (std::max)(Scale(320), ownerW - Scale(100)));
    int targetH = Scale(92);

    int x = ownerRect.left + (ownerW - targetW) / 2;
    int y = ownerRect.top + (std::max)(Scale(64), ownerH / 5);

    SetWindowPos(m_hwnd, HWND_TOP, x, y, targetW, targetH, SWP_NOACTIVATE);
    LayoutChildren();
}

void SpotlightWindow::Show(const std::wstring& initialUrl) {
    if (!m_hwnd || !m_edit) return;
    m_isHiding = false;
    Reposition();

    std::wstring text = initialUrl;
    if (text == L"about:blank" || text.rfind(L"data:", 0) == 0) {
        text.clear();
    }
    SetWindowTextW(m_edit, text.c_str());
    UpdatePreview();

    ShowWindow(m_hwnd, SW_SHOW);
    SetForegroundWindow(m_hwnd);
    SetFocus(m_edit);
    SendMessageW(m_edit, EM_SETSEL, 0, -1);
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void SpotlightWindow::Hide() {
    if (!m_hwnd || !IsWindowVisible(m_hwnd) || m_isHiding) return;
    m_isHiding = true;
    ShowWindow(m_hwnd, SW_HIDE);
    if (m_onDismiss) {
        m_onDismiss();
    }
    m_isHiding = false;
}

bool SpotlightWindow::IsVisible() const {
    return m_hwnd && IsWindowVisible(m_hwnd);
}

void SpotlightWindow::UpdatePreview() {
    if (!m_edit) return;
    int len = GetWindowTextLengthW(m_edit);
    std::wstring buf(static_cast<size_t>(len), L'\0');
    if (len > 0) {
        GetWindowTextW(m_edit, buf.data(), len + 1);
    }

    if (buf.empty()) {
        m_previewLabel = L"Enter address, search, !yt / !gh, or :default";
        m_previewKind = static_cast<int>(NavKind::Search);
    } else {
        ResolvedNav nav = m_core.ResolveInput(buf);
        m_previewLabel = nav.label;
        m_previewKind = static_cast<int>(nav.kind);
    }

    // Repaint only the bottom preview strip (zero edit-box flicker)
    RECT rc{};
    GetClientRect(m_hwnd, &rc);
    RECT strip{ 1, Scale(52), rc.right - 1, rc.bottom - 1 };
    InvalidateRect(m_hwnd, &strip, FALSE);
}

void SpotlightWindow::Paint(HDC hdc) {
    RECT rc{};
    GetClientRect(m_hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;

    // Ultra-fast pure GDI paint (zero per-frame heap/bitmap allocations)
    FillRect(hdc, &rc, m_bgBrush);

    // Subtle 1px accent frame
    HGDIOBJ oldPen = SelectObject(hdc, m_borderPen);
    HGDIOBJ oldBrush = SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Rectangle(hdc, 0, 0, w, h);

    // Divider line
    int divY = Scale(52);
    SelectObject(hdc, m_divPen);
    MoveToEx(hdc, Scale(14), divY, nullptr);
    LineTo(hdc, w - Scale(14), divY);

    SetBkMode(hdc, TRANSPARENT);

    // Fluent search icon glyph on left
    HGDIOBJ oldFont = SelectObject(hdc, m_iconFont);
    SetTextColor(hdc, kAccent);
    RECT iconRc{ Scale(14), Scale(12), Scale(40), Scale(42) };
    DrawTextW(hdc, L"\uE721", 1, &iconRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // Action badge pill
    const wchar_t* badgeText = L"GO";
    if (m_previewKind == static_cast<int>(NavKind::Search)) badgeText = L"SEARCH";
    else if (m_previewKind == static_cast<int>(NavKind::Bang)) badgeText = L"BANG";
    else if (m_previewKind == static_cast<int>(NavKind::Command)) badgeText = L"CMD";

    RECT pillRc{ Scale(14), Scale(62), Scale(68), Scale(82) };
    SelectObject(hdc, GetStockObject(NULL_PEN));
    SelectObject(hdc, m_pillBrush);
    RoundRect(hdc, pillRc.left, pillRc.top, pillRc.right, pillRc.bottom, Scale(6), Scale(6));

    SelectObject(hdc, m_badgeFont);
    SetTextColor(hdc, kAccent);
    DrawTextW(hdc, badgeText, -1, &pillRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // Preview text
    RECT labelRc{ Scale(76), Scale(60), (std::max)(Scale(120), w - Scale(196)), Scale(84) };
    SelectObject(hdc, m_labelFont);
    SetTextColor(hdc, kTextSecondary);
    DrawTextW(hdc, m_previewLabel.c_str(), -1, &labelRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    // Hotkey hint
    RECT hintRc{ w - Scale(190), Scale(60), w - Scale(14), Scale(84) };
    SelectObject(hdc, m_hintFont);
    SetTextColor(hdc, kTextMuted);
    DrawTextW(hdc, L"Enter  |  Shift+Enter New", -1, &hintRc, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(hdc, oldFont);
    SelectObject(hdc, oldBrush);
    SelectObject(hdc, oldPen);
}

LRESULT CALLBACK SpotlightWindow::EditSubclassProc(
    HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData
) {
    auto* self = reinterpret_cast<SpotlightWindow*>(dwRefData);
    if (msg == WM_KEYDOWN) {
        if (wParam == VK_ESCAPE) {
            self->Hide();
            return 0;
        }
        if (wParam == VK_RETURN) {
            bool newWindow = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
            int len = GetWindowTextLengthW(hwnd);
            std::wstring input(static_cast<size_t>(len), L'\0');
            if (len > 0) {
                GetWindowTextW(hwnd, input.data(), len + 1);
            }
            self->Hide();
            if (self->m_onSubmit) {
                self->m_onSubmit(input, newWindow);
            }
            return 0;
        }
    } else if (msg == WM_CHAR && (wParam == VK_RETURN || wParam == VK_ESCAPE)) {
        return 0;
    } else if (msg == WM_NCDESTROY) {
        RemoveWindowSubclass(hwnd, EditSubclassProc, uIdSubclass);
    }
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK SpotlightWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    SpotlightWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<SpotlightWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<SpotlightWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }

    if (self) {
        return self->HandleMessage(hwnd, msg, wParam, lParam);
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT SpotlightWindow::HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_ACTIVATE:
            if (LOWORD(wParam) == WA_INACTIVE) {
                Hide();
            }
            return 0;

        case WM_CTLCOLOREDIT: {
            HDC editDc = reinterpret_cast<HDC>(wParam);
            SetTextColor(editDc, kTextPrimary);
            SetBkColor(editDc, kCardBg);
            return reinterpret_cast<LRESULT>(m_bgBrush);
        }

        case WM_COMMAND:
            if (LOWORD(wParam) == kEditControlId && HIWORD(wParam) == EN_CHANGE) {
                UpdatePreview();
            }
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
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
