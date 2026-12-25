#include "translate_panel.h"

#include <algorithm>

namespace {

constexpr wchar_t kTranslatePanelClass[] = L"NanamiTranslateSlideout";

constexpr COLORREF kPanelBg = RGB(0x0D, 0x0E, 0x12);
constexpr COLORREF kCardBg = RGB(0x19, 0x1B, 0x22);
constexpr COLORREF kCardHover = RGB(0x22, 0x25, 0x2F);
constexpr COLORREF kMasterOnBg = RGB(0x18, 0x27, 0x42);
constexpr COLORREF kMasterOnHover = RGB(0x1E, 0x31, 0x52);
constexpr COLORREF kDividerCol = RGB(0x26, 0x29, 0x34);
constexpr COLORREF kOneUiBlue = RGB(0x3E, 0x91, 0xFF);
constexpr COLORREF kSwitchOff = RGB(0x4A, 0x4E, 0x5C);
constexpr COLORREF kThumbWhite = RGB(0xFA, 0xFB, 0xFF);
constexpr COLORREF kTextPrimary = RGB(0xF5, 0xF6, 0xFA);
constexpr COLORREF kTextMuted = RGB(0x90, 0x97, 0xAA);

HFONT CreateTrFluentFont(int px) {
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

const std::vector<TranslateLangOption>& TranslatePanel::Languages() {
    static const std::vector<TranslateLangOption> kLangs = {
        { L"en", L"English" },
        { L"tl", L"Filipino (Tagalog)" },
        { L"ja", L"Japanese" },
        { L"ko", L"Korean" },
        { L"zh-CN", L"Chinese (Simplified)" },
        { L"es", L"Spanish" },
        { L"fr", L"French" },
        { L"de", L"German" },
        { L"id", L"Indonesian" },
        { L"vi", L"Vietnamese" }
    };
    return kLangs;
}

std::wstring TranslatePanel::LanguageDisplayName(const std::wstring& code) {
    for (const auto& l : Languages()) {
        if (code == l.code) return l.name;
    }
    return L"English";
}

TranslatePanel::TranslatePanel(
    ToggleTranslateCallback onToggleTranslate,
    SelectLangCallback onSelectLang,
    ToggleAutoSiteCallback onToggleAutoSite,
    DismissCallback onDismiss
)
    : m_onToggleTranslate(std::move(onToggleTranslate)),
      m_onSelectLang(std::move(onSelectLang)),
      m_onToggleAutoSite(std::move(onToggleAutoSite)),
      m_onDismiss(std::move(onDismiss)) {}

TranslatePanel::~TranslatePanel() {
    if (m_headerFont) DeleteObject(m_headerFont);
    if (m_masterFont) DeleteObject(m_masterFont);
    if (m_sectionFont) DeleteObject(m_sectionFont);
    if (m_titleFont) DeleteObject(m_titleFont);
    if (m_subFont) DeleteObject(m_subFont);
    if (m_smallIconFont) DeleteObject(m_smallIconFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_divBrush) DeleteObject(m_divBrush);
    if (m_hwnd) DestroyWindow(m_hwnd);
}

int TranslatePanel::Scale(int px) const {
    return MulDiv(px, static_cast<int>(m_dpi), 96);
}

void TranslatePanel::RebuildResources() {
    if (m_resDpi == m_dpi && m_headerFont) return;
    m_resDpi = m_dpi;

    if (m_headerFont) DeleteObject(m_headerFont);
    if (m_masterFont) DeleteObject(m_masterFont);
    if (m_sectionFont) DeleteObject(m_sectionFont);
    if (m_titleFont) DeleteObject(m_titleFont);
    if (m_subFont) DeleteObject(m_subFont);
    if (m_smallIconFont) DeleteObject(m_smallIconFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_divBrush) DeleteObject(m_divBrush);

    m_headerFont = CreateFontW(-Scale(17), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_masterFont = CreateFontW(-Scale(14), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_sectionFont = CreateFontW(-Scale(11), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_titleFont = CreateFontW(-Scale(13), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_subFont = CreateFontW(-Scale(11), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_smallIconFont = CreateTrFluentFont(Scale(11));

    m_bgBrush = CreateSolidBrush(kPanelBg);
    m_divBrush = CreateSolidBrush(kDividerCol);
}

bool TranslatePanel::Create(HINSTANCE hInstance, HWND owner) {
    m_owner = owner;
    m_dpi = GetDpiForWindow(owner);
    if (m_dpi == 0) m_dpi = 96;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DROPSHADOW;
    wc.lpfnWndProc = TranslatePanel::WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kTranslatePanelClass;
    RegisterClassExW(&wc);

    m_hwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW,
        kTranslatePanelClass,
        L"",
        WS_POPUP | WS_CLIPCHILDREN,
        0, 0, Scale(296), Scale(500),
        owner, nullptr, hInstance, this
    );
    if (!m_hwnd) return false;
    RebuildResources();
    return true;
}

void TranslatePanel::Reposition(int railWidthPx) {
    if (!m_hwnd || !m_owner) return;
    m_railWidth = railWidthPx;
    m_dpi = GetDpiForWindow(m_owner);
    if (m_dpi == 0) m_dpi = 96;
    RebuildResources();

    RECT client{};
    GetClientRect(m_owner, &client);
    int panelW = (std::min)(Scale(296), (std::max)(Scale(230), static_cast<int>(client.right - client.left) - railWidthPx - Scale(24)));
    int panelH = (std::max)(Scale(280), static_cast<int>(client.bottom - client.top));
    POINT topLeft{ m_rightSide ? ((client.right - client.left) - railWidthPx - 1 - panelW) : (railWidthPx + 1), 0 };
    ClientToScreen(m_owner, &topLeft);

    SetWindowPos(m_hwnd, HWND_TOP, topLeft.x, topLeft.y, panelW, panelH, SWP_NOACTIVATE);
    ComputeLayout();
}

void TranslatePanel::ComputeLayout() {
    RECT rc{};
    GetClientRect(m_hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    int pad = Scale(14);

    int closeSz = Scale(28);
    m_closeRect = { w - pad - closeSz, Scale(12), w - pad, Scale(12) + closeSz };

    m_masterRect = { pad, Scale(58), w - pad, Scale(112) };
    m_autoSiteRect = { pad, Scale(122), w - pad, Scale(172) };

    m_langViewport = { 0, Scale(204), w, h - Scale(12) };
    m_langRects.clear();

    const auto& langs = Languages();
    int rowH = Scale(40);
    int gap = Scale(6);
    int totalH = static_cast<int>(langs.size()) * (rowH + gap) + Scale(8);
    int viewH = m_langViewport.bottom - m_langViewport.top;
    m_maxScroll = (std::max)(0, totalH - viewH);
    m_scrollOffset = (std::clamp)(m_scrollOffset, 0, m_maxScroll);

    int y = m_langViewport.top + Scale(2) - m_scrollOffset;
    for (size_t i = 0; i < langs.size(); ++i) {
        m_langRects.push_back({ pad, y, w - pad, y + rowH });
        y += rowH + gap;
    }
}

void TranslatePanel::Show(int railWidthPx, const std::wstring& host, bool translated, const std::wstring& targetLang, bool autoSite) {
    if (!m_hwnd) return;
    if (IsWindowVisible(m_hwnd)) {
        Hide();
        return;
    }
    m_host = host;
    m_translated = translated;
    m_targetLang = targetLang.empty() ? L"en" : targetLang;
    m_autoSite = autoSite;
    m_hoveredSpecial = 0;
    m_hoveredLang = -1;
    m_scrollOffset = 0;
    m_isHiding = false;
    Reposition(railWidthPx);

    AnimateWindow(m_hwnd, 110, AW_SLIDE | (m_rightSide ? AW_HOR_NEGATIVE : AW_HOR_POSITIVE));
    if (!IsWindowVisible(m_hwnd)) ShowWindow(m_hwnd, SW_SHOW);
    SetForegroundWindow(m_hwnd);
    SetFocus(m_hwnd);
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void TranslatePanel::UpdateState(const std::wstring& host, bool translated, const std::wstring& targetLang, bool autoSite) {
    m_host = host;
    m_translated = translated;
    m_targetLang = targetLang.empty() ? L"en" : targetLang;
    m_autoSite = autoSite;
    if (IsVisible()) InvalidateRect(m_hwnd, nullptr, FALSE);
}

void TranslatePanel::Hide() {
    if (!m_hwnd || !IsWindowVisible(m_hwnd) || m_isHiding) return;
    m_isHiding = true;
    m_lastHideTick = GetTickCount64();
    AnimateWindow(m_hwnd, 95, AW_HIDE | AW_SLIDE | (m_rightSide ? AW_HOR_POSITIVE : AW_HOR_NEGATIVE));
    if (IsWindowVisible(m_hwnd)) ShowWindow(m_hwnd, SW_HIDE);
    m_lastHideTick = GetTickCount64();
    if (m_onDismiss) m_onDismiss();
    m_isHiding = false;
}

bool TranslatePanel::IsVisible() const {
    return m_hwnd && IsWindowVisible(m_hwnd);
}

void TranslatePanel::Paint(HDC screenDc) {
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

    SetTextColor(hdc, kTextPrimary);
    RECT titleRc{ Scale(16), Scale(12), w - Scale(52), Scale(42) };
    DrawTextW(hdc, L"Translate", -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    if (m_hoveredSpecial == 1) {
        FillSmoothRoundRect(hdc, m_closeRect, static_cast<float>(Scale(8)), kCardHover);
    }
    SelectObject(hdc, m_smallIconFont);
    SetTextColor(hdc, m_hoveredSpecial == 1 ? kTextPrimary : kTextMuted);
    DrawTextW(hdc, L"\uE711", 1, &m_closeRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    int swW = Scale(40);
    int swH = Scale(22);

    // Master toggle card
    COLORREF mBg = m_translated
        ? (m_hoveredSpecial == 2 ? kMasterOnHover : kMasterOnBg)
        : (m_hoveredSpecial == 2 ? kCardHover : kCardBg);
    FillSmoothRoundRect(hdc, m_masterRect, static_cast<float>(Scale(18)), mBg);

    SelectObject(hdc, m_masterFont);
    SetTextColor(hdc, m_translated ? kOneUiBlue : kTextPrimary);
    RECT mTitle{ m_masterRect.left + Scale(14), m_masterRect.top + Scale(8), m_masterRect.right - Scale(64), m_masterRect.top + Scale(28) };
    DrawTextW(hdc, m_translated ? L"Translated" : L"Translate page", -1, &mTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(hdc, m_subFont);
    SetTextColor(hdc, kTextMuted);
    std::wstring mSub = m_host.empty()
        ? L"Open a webpage to translate"
        : (m_translated ? (L"Showing in " + LanguageDisplayName(m_targetLang)) : (L"Auto-detect to " + LanguageDisplayName(m_targetLang)));
    RECT mSubRc{ m_masterRect.left + Scale(14), m_masterRect.top + Scale(28), m_masterRect.right - Scale(64), m_masterRect.bottom - Scale(6) };
    DrawTextW(hdc, mSub.c_str(), -1, &mSubRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    int mSwX = m_masterRect.right - Scale(14) - swW;
    int mSwY = m_masterRect.top + ((m_masterRect.bottom - m_masterRect.top) - swH) / 2;
    DrawOneUiToggleAnimated(m_hwnd, hdc, 1, { mSwX, mSwY, mSwX + swW, mSwY + swH }, m_translated, kOneUiBlue, kSwitchOff, kThumbWhite, Scale(3));

    // Per-site Auto-Translate card
    COLORREF aBg = m_hoveredSpecial == 3 ? kCardHover : kCardBg;
    FillSmoothRoundRect(hdc, m_autoSiteRect, static_cast<float>(Scale(16)), aBg);
    SelectObject(hdc, m_titleFont);
    SetTextColor(hdc, m_host.empty() ? kTextMuted : kTextPrimary);
    RECT aTitle{ m_autoSiteRect.left + Scale(14), m_autoSiteRect.top + Scale(7), m_autoSiteRect.right - Scale(64), m_autoSiteRect.top + Scale(25) };
    DrawTextW(hdc, L"Always translate site", -1, &aTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(hdc, m_subFont);
    SetTextColor(hdc, m_autoSite ? kOneUiBlue : kTextMuted);
    std::wstring aSub = m_host.empty() ? L"No active site" : m_host;
    RECT aSubRc{ m_autoSiteRect.left + Scale(14), m_autoSiteRect.top + Scale(25), m_autoSiteRect.right - Scale(64), m_autoSiteRect.bottom - Scale(6) };
    DrawTextW(hdc, aSub.c_str(), -1, &aSubRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    int aSwX = m_autoSiteRect.right - Scale(14) - swW;
    int aSwY = m_autoSiteRect.top + ((m_autoSiteRect.bottom - m_autoSiteRect.top) - swH) / 2;
    DrawOneUiToggleAnimated(m_hwnd, hdc, 2, { aSwX, aSwY, aSwX + swW, aSwY + swH }, m_autoSite, kOneUiBlue, kSwitchOff, kThumbWhite, Scale(3));

    // Section title
    SelectObject(hdc, m_sectionFont);
    SetTextColor(hdc, kTextMuted);
    RECT secRc{ Scale(18), Scale(182), w - Scale(14), Scale(200) };
    DrawTextW(hdc, L"Translate into", -1, &secRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    // Language list
    int saved = SaveDC(hdc);
    IntersectClipRect(hdc, m_langViewport.left, m_langViewport.top, m_langViewport.right, m_langViewport.bottom);

    const auto& langs = Languages();
    for (size_t i = 0; i < langs.size() && i < m_langRects.size(); ++i) {
        const RECT& r = m_langRects[i];
        if (r.bottom < m_langViewport.top || r.top > m_langViewport.bottom) continue;
        bool selected = (m_targetLang == langs[i].code);
        bool hov = (static_cast<int>(i) == m_hoveredLang);
        COLORREF bg = selected ? kMasterOnBg : (hov ? kCardHover : kCardBg);
        FillSmoothRoundRect(hdc, r, static_cast<float>(Scale(12)), bg);

        SelectObject(hdc, m_titleFont);
        SetTextColor(hdc, selected ? kOneUiBlue : kTextPrimary);
        RECT nameRc{ r.left + Scale(14), r.top, r.right - Scale(38), r.bottom };
        DrawTextW(hdc, langs[i].name, -1, &nameRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        if (selected) {
            SelectObject(hdc, m_smallIconFont);
            SetTextColor(hdc, kOneUiBlue);
            RECT chkRc{ r.right - Scale(34), r.top, r.right - Scale(10), r.bottom };
            DrawTextW(hdc, L"\uE73E", 1, &chkRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
    }

    RestoreDC(hdc, saved);
    SelectObject(hdc, oldFont);
    SelectObject(hdc, oldPen);
    m_buf.End(screenDc, w, h);
}

LRESULT CALLBACK TranslatePanel::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    TranslatePanel* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<TranslatePanel*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<TranslatePanel*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) return self->HandleMessage(hwnd, msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT TranslatePanel::HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_ACTIVATE:
            if (LOWORD(wParam) == WA_INACTIVE) Hide();
            return 0;
        case WM_KILLFOCUS:
            Hide();
            return 0;
        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) { Hide(); return 0; }
            break;
        case WM_MOUSEWHEEL: {
            int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            int step = MulDiv(delta, Scale(44), WHEEL_DELTA);
            if (step == 0 && delta != 0) step = (delta > 0 ? Scale(12) : -Scale(12));
            m_scrollOffset -= step;
            m_scrollOffset = (std::clamp)(m_scrollOffset, 0, m_maxScroll);
            ComputeLayout();
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_MOUSEMOVE: {
            int x = static_cast<short>(LOWORD(lParam));
            int y = static_cast<short>(HIWORD(lParam));
            auto inRect = [&](const RECT& r) { return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom; };
            int newSpec = 0;
            int newLang = -1;
            if (inRect(m_closeRect)) newSpec = 1;
            else if (inRect(m_masterRect)) newSpec = 2;
            else if (inRect(m_autoSiteRect)) newSpec = 3;
            else if (inRect(m_langViewport)) {
                for (size_t i = 0; i < m_langRects.size(); ++i) {
                    if (inRect(m_langRects[i])) { newLang = static_cast<int>(i); break; }
                }
            }
            if (newSpec != m_hoveredSpecial || newLang != m_hoveredLang) {
                m_hoveredSpecial = newSpec;
                m_hoveredLang = newLang;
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
            m_hoveredLang = -1;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_LBUTTONUP: {
            int x = static_cast<short>(LOWORD(lParam));
            int y = static_cast<short>(HIWORD(lParam));
            auto inRect = [&](const RECT& r) { return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom; };
            if (inRect(m_closeRect)) {
                Hide();
            } else if (inRect(m_masterRect) && !m_host.empty()) {
                if (m_onToggleTranslate) m_onToggleTranslate(!m_translated);
            } else if (inRect(m_autoSiteRect) && !m_host.empty()) {
                if (m_onToggleAutoSite) m_onToggleAutoSite(!m_autoSite);
            } else if (inRect(m_langViewport)) {
                const auto& langs = Languages();
                for (size_t i = 0; i < m_langRects.size() && i < langs.size(); ++i) {
                    if (inRect(m_langRects[i])) {
                        if (m_onSelectLang) m_onSelectLang(langs[i].code);
                        break;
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
