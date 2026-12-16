#include "scripts_panel.h"

#include <algorithm>

namespace {

constexpr wchar_t kScriptsPanelClass[] = L"NanamiScriptsSlideout";

constexpr COLORREF kPanelBg = RGB(0x0D, 0x0E, 0x12);
constexpr COLORREF kCardBg = RGB(0x19, 0x1B, 0x22);
constexpr COLORREF kCardHover = RGB(0x22, 0x25, 0x2F);
constexpr COLORREF kRunningBg = RGB(0x16, 0x23, 0x39);
constexpr COLORREF kRunningHover = RGB(0x1C, 0x2D, 0x4A);
constexpr COLORREF kDividerCol = RGB(0x26, 0x29, 0x34);
constexpr COLORREF kOneUiBlue = RGB(0x3E, 0x91, 0xFF);
constexpr COLORREF kCssBadgeBg = RGB(0x1D, 0x31, 0x4C);
constexpr COLORREF kCssBadgeFg = RGB(0x63, 0xB0, 0xFF);
constexpr COLORREF kJsBadgeBg = RGB(0x33, 0x2B, 0x16);
constexpr COLORREF kJsBadgeFg = RGB(0xF5, 0xC4, 0x51);
constexpr COLORREF kSwitchOffTrack = RGB(0x4A, 0x4E, 0x5C);
constexpr COLORREF kThumbWhite = RGB(0xFA, 0xFB, 0xFF);
constexpr COLORREF kTextPrimary = RGB(0xF5, 0xF6, 0xFA);
constexpr COLORREF kTextMuted = RGB(0x90, 0x97, 0xAA);

HFONT CreateScriptsFluentFont(int px) {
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

ScriptsPanel::ScriptsPanel(
    ToggleCallback onToggle,
    EditCallback onEdit,
    NewCallback onNew,
    ImportCallback onImport,
    OpenFolderCallback onOpenFolder,
    DismissCallback onDismiss
)
    : m_onToggle(std::move(onToggle)),
      m_onEdit(std::move(onEdit)),
      m_onNew(std::move(onNew)),
      m_onImport(std::move(onImport)),
      m_onOpenFolder(std::move(onOpenFolder)),
      m_onDismiss(std::move(onDismiss)) {}

ScriptsPanel::~ScriptsPanel() {
    if (m_headerFont) DeleteObject(m_headerFont);
    if (m_sectionFont) DeleteObject(m_sectionFont);
    if (m_titleFont) DeleteObject(m_titleFont);
    if (m_subFont) DeleteObject(m_subFont);
    if (m_badgeFont) DeleteObject(m_badgeFont);
    if (m_smallIconFont) DeleteObject(m_smallIconFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_divBrush) DeleteObject(m_divBrush);
    if (m_hwnd) DestroyWindow(m_hwnd);
}

int ScriptsPanel::Scale(int px) const {
    return MulDiv(px, static_cast<int>(m_dpi), 96);
}

void ScriptsPanel::RebuildResources() {
    if (m_resDpi == m_dpi && m_headerFont) return;
    m_resDpi = m_dpi;

    if (m_headerFont) DeleteObject(m_headerFont);
    if (m_sectionFont) DeleteObject(m_sectionFont);
    if (m_titleFont) DeleteObject(m_titleFont);
    if (m_subFont) DeleteObject(m_subFont);
    if (m_badgeFont) DeleteObject(m_badgeFont);
    if (m_smallIconFont) DeleteObject(m_smallIconFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_divBrush) DeleteObject(m_divBrush);

    m_headerFont = CreateFontW(-Scale(17), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    m_sectionFont = CreateFontW(-Scale(11), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    m_titleFont = CreateFontW(-Scale(13), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    m_subFont = CreateFontW(-Scale(11), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    m_badgeFont = CreateFontW(-Scale(9), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    m_smallIconFont = CreateScriptsFluentFont(Scale(11));

    m_bgBrush = CreateSolidBrush(kPanelBg);
    m_divBrush = CreateSolidBrush(kDividerCol);
}

bool ScriptsPanel::Create(HINSTANCE hInstance, HWND owner) {
    m_owner = owner;
    m_dpi = GetDpiForWindow(owner);
    if (m_dpi == 0) m_dpi = 96;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DROPSHADOW;
    wc.lpfnWndProc = ScriptsPanel::WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kScriptsPanelClass;
    RegisterClassExW(&wc);

    m_hwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW,
        kScriptsPanelClass,
        L"",
        WS_POPUP | WS_CLIPCHILDREN,
        0, 0, Scale(310), Scale(520),
        owner, nullptr, hInstance, this
    );
    if (!m_hwnd) return false;
    RebuildResources();
    return true;
}

void ScriptsPanel::RebuildDisplayRows() {
    m_rows.clear();
    std::vector<size_t> runningIdx;
    std::vector<size_t> otherIdx;

    for (size_t i = 0; i < m_scripts.size(); ++i) {
        if (m_scripts[i].enabled && DoesScriptMatchUrl(m_scripts[i], m_currentUrl)) {
            runningIdx.push_back(i);
        } else {
            otherIdx.push_back(i);
        }
    }

    if (!runningIdx.empty()) {
        DisplayRow hdr;
        hdr.isHeader = true;
        hdr.headerText = L"Running on this page (" + std::to_wstring(runningIdx.size()) + L")";
        m_rows.push_back(std::move(hdr));
        for (size_t idx : runningIdx) {
            DisplayRow r;
            r.scriptIndex = idx;
            r.runningHere = true;
            m_rows.push_back(r);
        }
    }

    DisplayRow hdr2;
    hdr2.isHeader = true;
    hdr2.headerText = runningIdx.empty()
        ? (L"All scripts & styles (" + std::to_wstring(otherIdx.size()) + L")")
        : (L"Off & other sites (" + std::to_wstring(otherIdx.size()) + L")");
    m_rows.push_back(std::move(hdr2));

    for (size_t idx : otherIdx) {
        DisplayRow r;
        r.scriptIndex = idx;
        r.runningHere = false;
        m_rows.push_back(r);
    }
}

void ScriptsPanel::Reposition(int railWidthPx) {
    if (!m_hwnd || !m_owner) return;
    m_railWidth = railWidthPx;
    m_dpi = GetDpiForWindow(m_owner);
    if (m_dpi == 0) m_dpi = 96;
    RebuildResources();

    RECT client{};
    GetClientRect(m_owner, &client);
    POINT topLeft{ railWidthPx + 1, 0 };
    ClientToScreen(m_owner, &topLeft);

    int panelW = (std::min)(Scale(312), (std::max)(Scale(240), static_cast<int>(client.right - client.left) - railWidthPx - Scale(24)));
    int panelH = (std::max)(Scale(300), static_cast<int>(client.bottom - client.top));

    SetWindowPos(m_hwnd, HWND_TOP, topLeft.x, topLeft.y, panelW, panelH, SWP_NOACTIVATE);
    ComputeLayout();
}

void ScriptsPanel::ComputeLayout() {
    RECT rc{};
    GetClientRect(m_hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    int pad = Scale(14);

    int closeSz = Scale(28);
    m_closeRect = { w - pad - closeSz, Scale(12), w - pad, Scale(12) + closeSz };

    int footerH = Scale(88);
    m_listViewport = { 0, Scale(54), w, h - footerH };

    int y = m_listViewport.top + Scale(4) - m_scrollOffset;
    int totalContentH = Scale(8);
    int swW = Scale(40);
    int swH = Scale(22);

    for (auto& row : m_rows) {
        if (row.isHeader) {
            int hh = Scale(24);
            row.rowRect = { pad, y, w - pad, y + hh };
            row.toggleRect = { 0, 0, 0, 0 };
            y += hh + Scale(4);
            totalContentH += hh + Scale(4);
        } else {
            int rh = Scale(58);
            row.rowRect = { pad, y, w - pad, y + rh };
            int swX = row.rowRect.right - Scale(12) - swW;
            int swY = row.rowRect.top + (rh - swH) / 2;
            row.toggleRect = { swX - Scale(6), row.rowRect.top, row.rowRect.right, row.rowRect.bottom };
            y += rh + Scale(8);
            totalContentH += rh + Scale(8);
        }
    }

    int viewH = m_listViewport.bottom - m_listViewport.top;
    m_maxScroll = (std::max)(0, totalContentH - viewH);
    if (m_scrollOffset > m_maxScroll) m_scrollOffset = m_maxScroll;
    if (m_scrollOffset < 0) m_scrollOffset = 0;

    // 2x2 footer buttons: [+ New CSS] [+ New JS] / [Import file] [Open folder]
    int gap = Scale(8);
    int btnW = (w - pad * 2 - gap) / 2;
    int btnH = Scale(32);
    int row1Y = h - footerH + Scale(10);
    int row2Y = row1Y + btnH + Scale(6);

    m_newCssRect = { pad, row1Y, pad + btnW, row1Y + btnH };
    m_newJsRect = { pad + btnW + gap, row1Y, w - pad, row1Y + btnH };
    m_importRect = { pad, row2Y, pad + btnW, row2Y + btnH };
    m_folderRect = { pad + btnW + gap, row2Y, w - pad, row2Y + btnH };
}

void ScriptsPanel::Show(int railWidthPx, const std::wstring& currentUrl, std::vector<UserScriptEntry> scripts) {
    if (!m_hwnd) return;
    if (IsWindowVisible(m_hwnd)) {
        Hide();
        return;
    }
    m_currentUrl = currentUrl;
    m_scripts = std::move(scripts);
    m_scrollOffset = 0;
    m_hoveredRow = -1;
    m_hoveredBtn = 0;
    m_isHiding = false;
    RebuildDisplayRows();
    Reposition(railWidthPx);

    AnimateWindow(m_hwnd, 110, AW_SLIDE | AW_HOR_POSITIVE);
    SetForegroundWindow(m_hwnd);
    SetFocus(m_hwnd);
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void ScriptsPanel::UpdateScripts(const std::wstring& currentUrl, std::vector<UserScriptEntry> scripts) {
    m_currentUrl = currentUrl;
    m_scripts = std::move(scripts);
    RebuildDisplayRows();
    ComputeLayout();
    if (IsVisible()) {
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }
}

void ScriptsPanel::Hide() {
    if (!m_hwnd || !IsWindowVisible(m_hwnd) || m_isHiding) return;
    m_isHiding = true;
    m_lastHideTick = GetTickCount64();
    AnimateWindow(m_hwnd, 95, AW_HIDE | AW_SLIDE | AW_HOR_NEGATIVE);
    if (IsWindowVisible(m_hwnd)) ShowWindow(m_hwnd, SW_HIDE);
    m_lastHideTick = GetTickCount64();
    if (m_onDismiss) m_onDismiss();
    m_isHiding = false;
}

bool ScriptsPanel::IsVisible() const {
    return m_hwnd && IsWindowVisible(m_hwnd);
}

void ScriptsPanel::Paint(HDC screenDc) {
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
    DrawTextW(hdc, L"Scripts & Styles", -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    if (m_hoveredBtn == 1) {
        FillSmoothRoundRect(hdc, m_closeRect, static_cast<float>(Scale(8)), kCardHover);
    }
    SelectObject(hdc, m_smallIconFont);
    SetTextColor(hdc, m_hoveredBtn == 1 ? kTextPrimary : kTextMuted);
    DrawTextW(hdc, L"\uE711", 1, &m_closeRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // Scrollable list area clipped to viewport
    int saved = SaveDC(hdc);
    IntersectClipRect(hdc, m_listViewport.left, m_listViewport.top, m_listViewport.right, m_listViewport.bottom);

    int swW = Scale(40);
    int swH = Scale(22);

    for (size_t i = 0; i < m_rows.size(); ++i) {
        const auto& row = m_rows[i];
        if (row.rowRect.bottom < m_listViewport.top || row.rowRect.top > m_listViewport.bottom) continue;

        if (row.isHeader) {
            SelectObject(hdc, m_sectionFont);
            SetTextColor(hdc, kTextMuted);
            RECT hdrRc{ row.rowRect.left + Scale(4), row.rowRect.top, row.rowRect.right, row.rowRect.bottom };
            DrawTextW(hdc, row.headerText.c_str(), -1, &hdrRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            continue;
        }

        const auto& s = m_scripts[row.scriptIndex];
        bool hovered = (static_cast<int>(i) == m_hoveredRow);
        COLORREF cardCol = row.runningHere
            ? (hovered ? kRunningHover : kRunningBg)
            : (hovered ? kCardHover : kCardBg);

        FillSmoothRoundRect(hdc, row.rowRect, static_cast<float>(Scale(14)), cardCol);

        // CSS / JS type badge
        RECT badgeRc{ row.rowRect.left + Scale(12), row.rowRect.top + Scale(11), row.rowRect.left + Scale(42), row.rowRect.top + Scale(27) };
        FillSmoothRoundRect(hdc, badgeRc, static_cast<float>(Scale(5)), s.isCss ? kCssBadgeBg : kJsBadgeBg);
        SelectObject(hdc, m_badgeFont);
        SetTextColor(hdc, s.isCss ? kCssBadgeFg : kJsBadgeFg);
        DrawTextW(hdc, s.isCss ? L"CSS" : L"JS", -1, &badgeRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        // Name
        SelectObject(hdc, m_titleFont);
        SetTextColor(hdc, s.enabled ? kTextPrimary : kTextMuted);
        RECT nameRc{ badgeRc.right + Scale(8), row.rowRect.top + Scale(8), row.toggleRect.left - Scale(6), row.rowRect.top + Scale(30) };
        DrawTextW(hdc, s.name.c_str(), -1, &nameRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

        // Subtitle (match pattern + status)
        std::wstring sub = s.matchLabel + (row.runningHere ? L"  Running" : (s.enabled ? L"  Ready" : L"  Off"));
        SelectObject(hdc, m_subFont);
        SetTextColor(hdc, row.runningHere ? kOneUiBlue : kTextMuted);
        RECT subRc{ row.rowRect.left + Scale(12), row.rowRect.top + Scale(32), row.toggleRect.left - Scale(6), row.rowRect.bottom - Scale(7) };
        DrawTextW(hdc, sub.c_str(), -1, &subRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

        // Samsung One UI toggle slider
        int swX = row.rowRect.right - Scale(12) - swW;
        int swY = row.rowRect.top + ((row.rowRect.bottom - row.rowRect.top) - swH) / 2;
        DrawOneUiToggle(hdc, { swX, swY, swX + swW, swY + swH }, s.enabled, kOneUiBlue, kSwitchOffTrack, kThumbWhite, Scale(3));
    }

    if (m_scripts.empty()) {
        SelectObject(hdc, m_subFont);
        SetTextColor(hdc, kTextMuted);
        RECT emptyRc{ Scale(16), m_listViewport.top + Scale(40), w - Scale(16), m_listViewport.top + Scale(90) };
        DrawTextW(hdc, L"No scripts or styles yet.\nCreate one below or import a .js / .css file.", -1, &emptyRc, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
    }

    RestoreDC(hdc, saved);

    // Footer divider & action buttons
    RECT footDiv{ 0, m_listViewport.bottom, w, m_listViewport.bottom + 1 };
    FillRect(hdc, &footDiv, m_divBrush);

    auto drawBtn = [&](const RECT& r, const wchar_t* label, int btnId, bool primary) {
        bool hov = (m_hoveredBtn == btnId);
        COLORREF bg = primary
            ? (hov ? kRunningHover : kRunningBg)
            : (hov ? kCardHover : kCardBg);
        FillSmoothRoundRect(hdc, r, static_cast<float>(Scale(10)), bg);
        SelectObject(hdc, m_subFont);
        SetTextColor(hdc, primary ? kOneUiBlue : kTextPrimary);
        RECT tr = r;
        DrawTextW(hdc, label, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    };

    drawBtn(m_newCssRect, L"+ New CSS", 2, true);
    drawBtn(m_newJsRect, L"+ New JS", 3, true);
    drawBtn(m_importRect, L"Import file", 4, false);
    drawBtn(m_folderRect, L"Open folder", 5, false);

    SelectObject(hdc, oldFont);
    SelectObject(hdc, oldPen);
    m_buf.End(screenDc, w, h);
}

LRESULT CALLBACK ScriptsPanel::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    ScriptsPanel* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<ScriptsPanel*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<ScriptsPanel*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) return self->HandleMessage(hwnd, msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT ScriptsPanel::HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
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
            m_scrollOffset -= (delta / WHEEL_DELTA) * Scale(44);
            if (m_scrollOffset < 0) m_scrollOffset = 0;
            if (m_scrollOffset > m_maxScroll) m_scrollOffset = m_maxScroll;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        case WM_MOUSEMOVE: {
            int x = static_cast<short>(LOWORD(lParam));
            int y = static_cast<short>(HIWORD(lParam));
            auto inRect = [&](const RECT& r) { return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom; };

            int newBtn = 0;
            int newRow = -1;
            if (inRect(m_closeRect)) newBtn = 1;
            else if (inRect(m_newCssRect)) newBtn = 2;
            else if (inRect(m_newJsRect)) newBtn = 3;
            else if (inRect(m_importRect)) newBtn = 4;
            else if (inRect(m_folderRect)) newBtn = 5;
            else if (inRect(m_listViewport)) {
                for (size_t i = 0; i < m_rows.size(); ++i) {
                    if (!m_rows[i].isHeader && inRect(m_rows[i].rowRect)) {
                        newRow = static_cast<int>(i);
                        break;
                    }
                }
            }

            if (newBtn != m_hoveredBtn || newRow != m_hoveredRow) {
                m_hoveredBtn = newBtn;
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
            if (m_hoveredBtn != 0 || m_hoveredRow != -1) {
                m_hoveredBtn = 0;
                m_hoveredRow = -1;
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
            if (inRect(m_newCssRect)) {
                if (m_onNew) m_onNew(true);
                return 0;
            }
            if (inRect(m_newJsRect)) {
                if (m_onNew) m_onNew(false);
                return 0;
            }
            if (inRect(m_importRect)) {
                if (m_onImport) m_onImport();
                return 0;
            }
            if (inRect(m_folderRect)) {
                if (m_onOpenFolder) m_onOpenFolder();
                return 0;
            }
            if (inRect(m_listViewport)) {
                for (const auto& row : m_rows) {
                    if (row.isHeader) continue;
                    if (inRect(row.rowRect)) {
                        const auto& s = m_scripts[row.scriptIndex];
                        if (inRect(row.toggleRect)) {
                            if (m_onToggle) m_onToggle(s.id, !s.enabled);
                        } else {
                            if (m_onEdit) m_onEdit(s.fullPath);
                        }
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
