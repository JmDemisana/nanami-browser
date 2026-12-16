#include "spotlight.h"
#include "core_bridge.h"

#include <objidl.h>
#include <gdiplus.h>
#include <dwmapi.h>
#include <commctrl.h>
#include <algorithm>

namespace {

constexpr wchar_t kSpotlightClassName[] = L"NanamiSpotlightPopup";
constexpr int kEditControlId = 1001;

// DWM attributes (compatible with Windows 10/11 SDK headers)
#ifndef DWMWA_WINDOW_CORNER_PREFERENCE
#define DWMWA_WINDOW_CORNER_PREFERENCE 33
#endif
#ifndef DWMWA_BORDER_COLOR
#define DWMWA_BORDER_COLOR 34
#endif

enum DwmCornerPref : DWORD {
    kDwmCornerRound = 2
};

void AddRoundedRectPath(Gdiplus::GraphicsPath& path, Gdiplus::RectF r, float radius) {
    float d = radius * 2.0f;
    path.AddArc(r.X, r.Y, d, d, 180.0f, 90.0f);
    path.AddArc(r.X + r.Width - d, r.Y, d, d, 270.0f, 90.0f);
    path.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0.0f, 90.0f);
    path.AddArc(r.X, r.Y + r.Height - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

} // namespace

SpotlightWindow::SpotlightWindow(CoreBridge& core, SubmitCallback onSubmit, DismissCallback onDismiss)
    : m_core(core), m_onSubmit(std::move(onSubmit)), m_onDismiss(std::move(onDismiss)) {}

SpotlightWindow::~SpotlightWindow() {
    if (m_editFont) DeleteObject(m_editFont);
    if (m_editBgBrush) DeleteObject(m_editBgBrush);
    if (m_hwnd) DestroyWindow(m_hwnd);
}

int SpotlightWindow::Scale(int px) const {
    return MulDiv(px, static_cast<int>(m_dpi), 96);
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
        0, 0, Scale(620), Scale(112),
        owner,
        nullptr,
        hInstance,
        this
    );
    if (!m_hwnd) return false;

    DWORD cornerPref = kDwmCornerRound;
    DwmSetWindowAttribute(m_hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &cornerPref, sizeof(cornerPref));
    COLORREF borderCol = RGB(0x28, 0x2C, 0x3A);
    DwmSetWindowAttribute(m_hwnd, DWMWA_BORDER_COLOR, &borderCol, sizeof(borderCol));

    m_editBgBrush = CreateSolidBrush(RGB(0x12, 0x12, 0x18));
    m_editFont = CreateFontW(
        -Scale(20), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI"
    );

    m_edit = CreateWindowExW(
        0,
        L"EDIT",
        L"",
        WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | ES_LEFT,
        0, 0, 100, 30,
        m_hwnd,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(kEditControlId)),
        hInstance,
        nullptr
    );
    if (!m_edit) return false;

    SendMessageW(m_edit, WM_SETFONT, reinterpret_cast<WPARAM>(m_editFont), TRUE);
    SetWindowSubclass(m_edit, SpotlightWindow::EditSubclassProc, 1, reinterpret_cast<DWORD_PTR>(this));

    LayoutChildren();
    return true;
}

void SpotlightWindow::LayoutChildren() {
    if (!m_hwnd || !m_edit) return;
    RECT rc{};
    GetClientRect(m_hwnd, &rc);
    int left = Scale(52);
    int top = Scale(18);
    int width = (std::max)(Scale(120), static_cast<int>(rc.right - rc.left) - left - Scale(22));
    int height = Scale(30);
    MoveWindow(m_edit, left, top, width, height, TRUE);
}

void SpotlightWindow::Reposition() {
    if (!m_hwnd || !m_owner) return;
    m_dpi = GetDpiForWindow(m_owner);
    if (m_dpi == 0) m_dpi = 96;

    RECT ownerRect{};
    GetWindowRect(m_owner, &ownerRect);
    int ownerW = ownerRect.right - ownerRect.left;
    int ownerH = ownerRect.bottom - ownerRect.top;

    int targetW = (std::min)(Scale(640), (std::max)(Scale(340), ownerW - Scale(120)));
    int targetH = Scale(112);

    int x = ownerRect.left + (ownerW - targetW) / 2;
    int y = ownerRect.top + (std::max)(Scale(72), ownerH / 5);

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
        m_previewLabel = L"Type a URL, search, !yt / !gh, or :default";
        m_previewUrl.clear();
        m_previewKind = static_cast<int>(NavKind::Search);
    } else {
        ResolvedNav nav = m_core.ResolveInput(buf);
        m_previewLabel = nav.label;
        m_previewUrl = nav.url;
        m_previewKind = static_cast<int>(nav.kind);
    }
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void SpotlightWindow::Paint(HDC hdc) {
    RECT rc{};
    GetClientRect(m_hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;

    Gdiplus::Bitmap buffer(w, h, PixelFormat32bppARGB);
    Gdiplus::Graphics g(&buffer);
    g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

    // Card background
    g.Clear(Gdiplus::Color(255, 0x12, 0x12, 0x18));

    // Subtle emerald top glow border
    Gdiplus::Pen borderPen(Gdiplus::Color(150, 0x10, 0xB9, 0x81), static_cast<Gdiplus::REAL>(Scale(1)));
    g.DrawRectangle(&borderPen, 0, 0, w - 1, h - 1);

    // Search icon on left of input
    float cx = static_cast<float>(Scale(26));
    float cy = static_cast<float>(Scale(30));
    float r = static_cast<float>(Scale(7));
    Gdiplus::Pen iconPen(Gdiplus::Color(255, 0x10, 0xB9, 0x81), static_cast<Gdiplus::REAL>(Scale(2)));
    iconPen.SetStartCap(Gdiplus::LineCapRound);
    iconPen.SetEndCap(Gdiplus::LineCapRound);
    g.DrawEllipse(&iconPen, cx - r, cy - r, r * 2.0f, r * 2.0f);
    g.DrawLine(&iconPen, cx + r * 0.72f, cy + r * 0.72f, cx + r * 1.45f, cy + r * 1.45f);

    // Divider line between input and preview strip
    int divY = Scale(62);
    Gdiplus::Pen divPen(Gdiplus::Color(255, 0x22, 0x24, 0x30), 1.0f);
    g.DrawLine(&divPen, Scale(16), divY, w - Scale(16), divY);

    // Action kind pill + preview label
    Gdiplus::Color badgeBg(38, 0x10, 0xB9, 0x81);
    Gdiplus::Color badgeFg(255, 0x10, 0xB9, 0x81);
    const wchar_t* badgeText = L"GO";
    if (m_previewKind == static_cast<int>(NavKind::Search)) {
        badgeText = L"SEARCH";
    } else if (m_previewKind == static_cast<int>(NavKind::Bang)) {
        badgeText = L"BANG";
    } else if (m_previewKind == static_cast<int>(NavKind::Command)) {
        badgeText = L"CMD";
    }

    Gdiplus::Font badgeFont(L"Segoe UI", static_cast<Gdiplus::REAL>(Scale(9)), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font labelFont(L"Segoe UI", static_cast<Gdiplus::REAL>(Scale(13)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font hintFont(L"Segoe UI", static_cast<Gdiplus::REAL>(Scale(11)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);

    Gdiplus::RectF pillRect(
        static_cast<Gdiplus::REAL>(Scale(18)),
        static_cast<Gdiplus::REAL>(Scale(75)),
        static_cast<Gdiplus::REAL>(Scale(56)),
        static_cast<Gdiplus::REAL>(Scale(22))
    );
    Gdiplus::GraphicsPath pillPath;
    AddRoundedRectPath(pillPath, pillRect, static_cast<Gdiplus::REAL>(Scale(6)));
    Gdiplus::SolidBrush pillBrush(badgeBg);
    g.FillPath(&pillBrush, &pillPath);

    Gdiplus::StringFormat centerFmt;
    centerFmt.SetAlignment(Gdiplus::StringAlignmentCenter);
    centerFmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    Gdiplus::SolidBrush badgeTextBrush(badgeFg);
    g.DrawString(badgeText, -1, &badgeFont, pillRect, &centerFmt, &badgeTextBrush);

    // Preview text
    Gdiplus::RectF labelRect(
        static_cast<Gdiplus::REAL>(Scale(84)),
        static_cast<Gdiplus::REAL>(Scale(74)),
        static_cast<Gdiplus::REAL>((std::max)(Scale(100), w - Scale(310))),
        static_cast<Gdiplus::REAL>(Scale(24))
    );
    Gdiplus::StringFormat leftFmt;
    leftFmt.SetAlignment(Gdiplus::StringAlignmentNear);
    leftFmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    leftFmt.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    leftFmt.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    Gdiplus::SolidBrush labelBrush(Gdiplus::Color(255, 0xDF, 0xE3, 0xEE));
    g.DrawString(m_previewLabel.c_str(), -1, &labelFont, labelRect, &leftFmt, &labelBrush);

    // Right hotkey hint
    Gdiplus::RectF hintRect(
        static_cast<Gdiplus::REAL>(w - Scale(220)),
        static_cast<Gdiplus::REAL>(Scale(74)),
        static_cast<Gdiplus::REAL>(Scale(202)),
        static_cast<Gdiplus::REAL>(Scale(24))
    );
    Gdiplus::StringFormat rightFmt;
    rightFmt.SetAlignment(Gdiplus::StringAlignmentFar);
    rightFmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    rightFmt.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    Gdiplus::SolidBrush hintBrush(Gdiplus::Color(255, 0x7A, 0x80, 0x94));
    g.DrawString(L"Enter  |  Shift+Enter New", -1, &hintFont, hintRect, &rightFmt, &hintBrush);

    Gdiplus::Graphics screen(hdc);
    screen.DrawImage(&buffer, 0, 0);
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
        // Suppress system beep on Enter/Escape in single-line EDIT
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
            SetTextColor(editDc, RGB(0xF4, 0xF5, 0xFA));
            SetBkColor(editDc, RGB(0x12, 0x12, 0x18));
            return reinterpret_cast<LRESULT>(m_editBgBrush);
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
