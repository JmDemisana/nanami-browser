#include "extensions_panel.h"

#include <commctrl.h>
#include <algorithm>

namespace {

constexpr wchar_t kExtensionsPanelClass[] = L"NanamiExtensionsSlideout";
constexpr int kExtUrlEditId = 3401;

// Samsung One UI Dark palette
constexpr COLORREF kPanelBg = RGB(0x0D, 0x0E, 0x12);
constexpr COLORREF kCardBg = RGB(0x19, 0x1B, 0x22);
constexpr COLORREF kCardHover = RGB(0x22, 0x25, 0x2F);
constexpr COLORREF kEditBg = RGB(0x12, 0x14, 0x1A);
constexpr COLORREF kDividerCol = RGB(0x26, 0x29, 0x34);
constexpr COLORREF kOneUiBlue = RGB(0x3E, 0x91, 0xFF);
constexpr COLORREF kOneUiBlueHover = RGB(0x5A, 0xA3, 0xFF);
constexpr COLORREF kSwitchOff = RGB(0x4A, 0x4E, 0x5C);
constexpr COLORREF kThumbWhite = RGB(0xFA, 0xFB, 0xFF);
constexpr COLORREF kTextPrimary = RGB(0xF5, 0xF6, 0xFA);
constexpr COLORREF kTextMuted = RGB(0x90, 0x97, 0xAA);
constexpr COLORREF kDangerCol = RGB(0xFF, 0x6B, 0x6B);
constexpr COLORREF kSuccessCol = RGB(0x3E, 0xCF, 0x8E);
constexpr COLORREF kStoreBadgeBg = RGB(0x18, 0x2B, 0x49);
constexpr COLORREF kUnpackedBadgeBg = RGB(0x26, 0x22, 0x38);
constexpr COLORREF kUnpackedBadgeFg = RGB(0xC0, 0xA4, 0xFF);

HFONT CreateExtFluentFont(int px) {
    return NanamiCreateIconFont(px);
}

std::wstring ReadEditTextW(HWND edit) {
    if (!edit) return {};
    int len = GetWindowTextLengthW(edit);
    if (len <= 0) return {};
    std::wstring buf(static_cast<size_t>(len), L'\0');
    GetWindowTextW(edit, buf.data(), len + 1);
    return buf;
}

} // namespace

ExtensionsPanel::ExtensionsPanel(
    OpenStoreCallback onOpenStore,
    InstallUrlCallback onInstallUrl,
    LoadUnpackedCallback onLoadUnpacked,
    ToggleCallback onToggle,
    OpenPageCallback onOpenPage,
    RemoveCallback onRemove,
    DismissCallback onDismiss
)
    : m_onOpenStore(std::move(onOpenStore)),
      m_onInstallUrl(std::move(onInstallUrl)),
      m_onLoadUnpacked(std::move(onLoadUnpacked)),
      m_onToggle(std::move(onToggle)),
      m_onOpenPage(std::move(onOpenPage)),
      m_onRemove(std::move(onRemove)),
      m_onDismiss(std::move(onDismiss)) {}

ExtensionsPanel::~ExtensionsPanel() {
    if (m_hwnd) {
        ResetOneUiTogglesForWindow(m_hwnd);
        DestroyWindow(m_hwnd);
        m_hwnd = nullptr;
    }
    if (m_headerFont) DeleteObject(m_headerFont);
    if (m_titleFont) DeleteObject(m_titleFont);
    if (m_subFont) DeleteObject(m_subFont);
    if (m_badgeFont) DeleteObject(m_badgeFont);
    if (m_editFont) DeleteObject(m_editFont);
    if (m_smallIconFont) DeleteObject(m_smallIconFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_cardBrush) DeleteObject(m_cardBrush);
    if (m_editBrush) DeleteObject(m_editBrush);
    if (m_divBrush) DeleteObject(m_divBrush);
}

int ExtensionsPanel::Scale(int px) const {
    return MulDiv(px, static_cast<int>(m_dpi), 96);
}

void ExtensionsPanel::RebuildResources() {
    if (m_resDpi == m_dpi && m_headerFont) return;
    m_resDpi = m_dpi;

    if (m_headerFont) DeleteObject(m_headerFont);
    if (m_titleFont) DeleteObject(m_titleFont);
    if (m_subFont) DeleteObject(m_subFont);
    if (m_badgeFont) DeleteObject(m_badgeFont);
    if (m_editFont) DeleteObject(m_editFont);
    if (m_smallIconFont) DeleteObject(m_smallIconFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_cardBrush) DeleteObject(m_cardBrush);
    if (m_editBrush) DeleteObject(m_editBrush);
    if (m_divBrush) DeleteObject(m_divBrush);

    m_headerFont = CreateFontW(-Scale(17), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_titleFont = CreateFontW(-Scale(13), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_subFont = CreateFontW(-Scale(11), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_badgeFont = CreateFontW(-Scale(10), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_editFont = CreateFontW(-Scale(12), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_smallIconFont = CreateExtFluentFont(Scale(12));

    m_bgBrush = CreateSolidBrush(kPanelBg);
    m_cardBrush = CreateSolidBrush(kCardBg);
    m_editBrush = CreateSolidBrush(kEditBg);
    m_divBrush = CreateSolidBrush(kDividerCol);

    if (m_urlEdit && m_editFont) {
        SendMessageW(m_urlEdit, WM_SETFONT, reinterpret_cast<WPARAM>(m_editFont), TRUE);
    }
}

bool ExtensionsPanel::Create(HINSTANCE hInstance, HWND owner) {
    m_owner = owner;
    m_dpi = GetDpiForWindow(owner);
    if (m_dpi == 0) m_dpi = 96;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DROPSHADOW;
    wc.lpfnWndProc = ExtensionsPanel::WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kExtensionsPanelClass;
    RegisterClassExW(&wc);

    m_hwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW,
        kExtensionsPanelClass,
        L"",
        WS_POPUP | WS_CLIPCHILDREN,
        0, 0, Scale(348), Scale(600),
        owner,
        nullptr,
        hInstance,
        this
    );
    if (!m_hwnd) return false;

    RebuildResources();

    m_urlEdit = CreateWindowExW(
        0,
        L"EDIT",
        L"",
        WS_CHILD | ES_AUTOHSCROLL,
        0, 0, 100, 24,
        m_hwnd,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(kExtUrlEditId)),
        hInstance,
        nullptr
    );
    if (m_urlEdit) {
        SendMessageW(m_urlEdit, WM_SETFONT, reinterpret_cast<WPARAM>(m_editFont), TRUE);
        SendMessageW(m_urlEdit, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"Chrome Web Store URL or ID"));
        SetWindowSubclass(m_urlEdit, ExtensionsPanel::UrlEditProc, 1, reinterpret_cast<DWORD_PTR>(this));
    }

    return true;
}

void ExtensionsPanel::Reposition(int railWidthPx) {
    if (!m_hwnd || !m_owner) return;
    m_railWidth = railWidthPx;
    m_dpi = GetDpiForWindow(m_owner);
    if (m_dpi == 0) m_dpi = 96;
    RebuildResources();

    RECT rc{};
    GetClientRect(m_owner, &rc);
    POINT tl{ 0, 0 };
    ClientToScreen(m_owner, &tl);

    int clientW = static_cast<int>(rc.right - rc.left);
    int panelW = (std::min)(Scale(348), (std::max)(Scale(250), clientW - railWidthPx - Scale(24)));
    int panelH = (std::max)(Scale(320), static_cast<int>(rc.bottom - rc.top));
    int x = m_rightSide
        ? (tl.x + clientW - railWidthPx - 1 - panelW)
        : (tl.x + railWidthPx + 1);
    int y = tl.y;

    SetWindowPos(m_hwnd, HWND_TOP, x, y, panelW, panelH, SWP_NOACTIVATE);
    ComputeLayout();
    LayoutUrlEdit();
}

void ExtensionsPanel::ComputeLayout() {
    if (!m_hwnd) return;
    RECT rc{};
    GetClientRect(m_hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    int pad = Scale(14);

    int closeSz = Scale(28);
    m_closeRect = { w - pad - closeSz, Scale(12), w - pad, Scale(12) + closeSz };
    m_backRect = { pad, Scale(12), pad + closeSz, Scale(12) + closeSz };
    m_storeBtnRect = {};
    m_unpackedBtnRect = {};
    m_urlBoxRect = {};
    m_installBtnRect = {};
    m_statusRect = {};
    m_optionsEntryRect = {};

    if (m_optionsMode) {
        m_rows.clear();
        m_listViewport = {};
        int y = Scale(60);
        int btnH = Scale(38);
        m_storeBtnRect = { pad, y, w - pad, y + btnH };
        y += btnH + Scale(8);
        m_unpackedBtnRect = { pad, y, w - pad, y + btnH };
        y += btnH + Scale(28);

        int barH = Scale(36);
        int installW = Scale(74);
        m_urlBoxRect = { pad, y, w - pad - installW - Scale(6), y + barH };
        m_installBtnRect = { m_urlBoxRect.right + Scale(6), y, w - pad, y + barH };
        y += barH + Scale(10);

        if (!m_statusText.empty()) {
            m_statusRect = { pad, y, w - pad, y + Scale(34) };
        }
        return;
    }

    int listTop = Scale(52);
    if (!m_statusText.empty()) {
        int stH = Scale(30);
        m_statusRect = { pad, listTop, w - pad, listTop + stH };
        listTop += stH + Scale(8);
    }

    int footerH = Scale(62);
    m_listViewport = { 0, listTop, w, h - footerH };
    m_optionsEntryRect = { pad, h - footerH + Scale(8), w - pad, h - Scale(10) };

    int cardH = Scale(88);
    int cardGap = Scale(8);
    int totalH = static_cast<int>(m_extensions.size()) * (cardH + cardGap);
    int availH = (std::max)(1, static_cast<int>(m_listViewport.bottom - m_listViewport.top));
    m_maxScrollY = (std::max)(0, totalH - availH);
    if (m_scrollY > m_maxScrollY) m_scrollY = m_maxScrollY;
    if (m_scrollY < 0) m_scrollY = 0;

    m_rows.clear();
    int y = m_listViewport.top - m_scrollY;
    for (size_t i = 0; i < m_extensions.size(); ++i) {
        const auto& ext = m_extensions[i];
        RowLayout row;
        row.extIndex = i;
        row.cardRect = { pad, y, w - pad, y + cardH };

        int swW = Scale(38);
        int swH = Scale(22);
        int swX = row.cardRect.right - Scale(12) - swW;
        int swY = row.cardRect.top + Scale(12);
        row.toggleRect = { swX, swY, swX + swW, swY + swH };

        int iconSz = Scale(24);
        int botY = row.cardRect.bottom - Scale(10) - iconSz;
        row.removeRect = { row.cardRect.right - Scale(12) - iconSz, botY, row.cardRect.right - Scale(12), botY + iconSz };

        bool hasPopup = !ext.popupPage.empty();
        std::wstring targetPage = hasPopup ? ext.popupPage : ext.optionsPage;
        if (!targetPage.empty() && !ext.id.empty()) {
            while (!targetPage.empty() && targetPage[0] == L'/') targetPage.erase(0, 1);
            row.hasPage = true;
            row.isPopup = hasPopup;
            row.pageUrl = L"chrome-extension://" + ext.id + L"/" + targetPage;
            int pillW = Scale(hasPopup ? 56 : 64);
            int openRight = row.removeRect.left - Scale(6);
            row.openRect = { openRight - pillW, botY, openRight, botY + iconSz };
        }

        m_rows.push_back(std::move(row));
        y += cardH + cardGap;
    }
}

void ExtensionsPanel::LayoutUrlEdit() {
    if (!m_urlEdit) return;
    if (!m_optionsMode || !IsWindowVisible(m_hwnd)) {
        ShowWindow(m_urlEdit, SW_HIDE);
        return;
    }
    int innerPadX = Scale(10);
    int editH = Scale(18);
    int editY = m_urlBoxRect.top + ((m_urlBoxRect.bottom - m_urlBoxRect.top) - editH) / 2;
    SetWindowPos(
        m_urlEdit,
        nullptr,
        m_urlBoxRect.left + innerPadX,
        editY,
        (std::max)(Scale(40), static_cast<int>(m_urlBoxRect.right - m_urlBoxRect.left) - innerPadX * 2),
        editH,
        SWP_NOZORDER | SWP_NOACTIVATE
    );
    ShowWindow(m_urlEdit, SW_SHOW);
}

void ExtensionsPanel::Show(int railWidthPx, std::vector<ExtensionEntry> extensions) {
    if (!m_hwnd) return;
    if (IsWindowVisible(m_hwnd)) {
        Hide();
        return;
    }
    m_extensions = std::move(extensions);
    m_optionsMode = false;
    m_scrollY = 0;
    m_hoveredBtn = 0;
    m_hoveredRow = -1;
    m_hoveredRowAction = 0;
    if (!m_busy) {
        m_statusText.clear();
        m_statusIsError = false;
    }
    m_isHiding = false;
    Reposition(railWidthPx);

    ResetOneUiTogglesForWindow(m_hwnd);
    if (m_urlEdit) ShowWindow(m_urlEdit, SW_HIDE);
    AnimateWindow(m_hwnd, 110, AW_SLIDE | (m_rightSide ? AW_HOR_NEGATIVE : AW_HOR_POSITIVE));
    if (!IsWindowVisible(m_hwnd)) ShowWindow(m_hwnd, SW_SHOW);
    LayoutUrlEdit();
    SetForegroundWindow(m_hwnd);
    SetFocus(m_hwnd);
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void ExtensionsPanel::UpdateExtensions(std::vector<ExtensionEntry> extensions) {
    m_extensions = std::move(extensions);
    // Evict stale icon cache entries so removed/reinstalled extensions never hold outdated bitmaps
    for (auto it = m_iconCache.begin(); it != m_iconCache.end(); ) {
        bool stillPresent = false;
        for (const auto& e : m_extensions) {
            if (e.id == it->first) { stillPresent = true; break; }
        }
        if (!stillPresent) it = m_iconCache.erase(it);
        else ++it;
    }
    ComputeLayout();
    LayoutUrlEdit();
    if (IsVisible()) {
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }
}

void ExtensionsPanel::SetStatus(const std::wstring& text, bool isError, bool busy) {
    m_statusText = text;
    m_statusError = isError;
    m_busy = busy;
    if (!busy && !isError && !text.empty() && m_urlEdit) {
        SetWindowTextW(m_urlEdit, L"");
    }
    ComputeLayout();
    LayoutUrlEdit();
    if (IsVisible()) {
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }
}

void ExtensionsPanel::Hide() {
    if (!m_hwnd || !IsWindowVisible(m_hwnd) || m_isHiding) return;
    m_isHiding = true;
    m_lastHideTick = GetTickCount64();
    if (m_urlEdit) ShowWindow(m_urlEdit, SW_HIDE);
    AnimateWindow(m_hwnd, 95, AW_HIDE | AW_SLIDE | (m_rightSide ? AW_HOR_POSITIVE : AW_HOR_NEGATIVE));
    if (IsWindowVisible(m_hwnd)) ShowWindow(m_hwnd, SW_HIDE);
    m_optionsMode = false;
    m_lastHideTick = GetTickCount64();
    if (m_onDismiss) m_onDismiss();
    m_isHiding = false;
}

bool ExtensionsPanel::IsVisible() const {
    return m_hwnd && IsWindowVisible(m_hwnd);
}

void ExtensionsPanel::TriggerInstallFromEdit() {
    if (m_busy || !m_urlEdit) return;
    std::wstring val = ReadEditTextW(m_urlEdit);
    if (val.empty()) {
        SetStatus(L"Paste a Chrome Web Store URL or extension ID first.", true, false);
        return;
    }
    if (m_onInstallUrl) m_onInstallUrl(val);
}

void ExtensionsPanel::Paint(HDC hdc) {
    RECT rc{};
    GetClientRect(m_hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;

    HDC mem = m_buf.Begin(hdc, w, h);
    if (!mem) mem = hdc;

    FillRect(mem, &rc, m_bgBrush);
    SetBkMode(mem, TRANSPARENT);

    // Subtle edge divider
    RECT edge = m_rightSide ? RECT{ 0, 0, 1, h } : RECT{ w - 1, 0, w, h };
    FillRect(mem, &edge, m_divBrush);

    // Header
    HGDIOBJ oldFont = SelectObject(mem, m_headerFont);
    if (m_optionsMode) {
        if (m_hoveredBtn == 6) {
            FillSmoothRoundRect(mem, m_backRect, static_cast<float>(Scale(8)), kCardHover);
        }
        SelectObject(mem, m_smallIconFont);
        SetTextColor(mem, m_hoveredBtn == 6 ? kTextPrimary : kTextMuted);
        DrawTextW(mem, L"\uE72B", 1, &m_backRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        SelectObject(mem, m_headerFont);
        SetTextColor(mem, kTextPrimary);
        RECT titleRc{ m_backRect.right + Scale(8), Scale(12), w - Scale(52), Scale(42) };
        DrawTextW(mem, L"Extension Options", -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        if (m_hoveredBtn == 1) {
            FillSmoothRoundRect(mem, m_closeRect, static_cast<float>(Scale(8)), kCardHover);
        }
        SelectObject(mem, m_smallIconFont);
        SetTextColor(mem, m_hoveredBtn == 1 ? kTextPrimary : kTextMuted);
        DrawTextW(mem, L"\uE711", 1, &m_closeRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        float pillR = static_cast<float>(Scale(12));
        FillSmoothRoundRect(mem, m_storeBtnRect, pillR, m_hoveredBtn == 2 ? kCardHover : kStoreBadgeBg);
        SelectObject(mem, m_titleFont);
        SetTextColor(mem, kOneUiBlue);
        DrawTextW(mem, L"Browse Chrome Web Store", -1, &m_storeBtnRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        FillSmoothRoundRect(mem, m_unpackedBtnRect, pillR, m_hoveredBtn == 3 ? kCardHover : kCardBg);
        SetTextColor(mem, kTextPrimary);
        DrawTextW(mem, L"Load unpacked extension", -1, &m_unpackedBtnRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        SelectObject(mem, m_subFont);
        SetTextColor(mem, kTextMuted);
        RECT lblRc{ Scale(16), m_urlBoxRect.top - Scale(20), w - Scale(16), m_urlBoxRect.top - Scale(4) };
        DrawTextW(mem, L"Install by Chrome Web Store URL or ID", -1, &lblRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        FillSmoothRoundRect(mem, m_urlBoxRect, static_cast<float>(Scale(9)), kEditBg);
        COLORREF installCol = m_busy ? kSwitchOff : (m_hoveredBtn == 4 ? kOneUiBlueHover : kOneUiBlue);
        FillSmoothRoundRect(mem, m_installBtnRect, static_cast<float>(Scale(9)), installCol);
        SelectObject(mem, m_subFont);
        SetTextColor(mem, kThumbWhite);
        DrawTextW(mem, m_busy ? L"..." : L"Install", -1, &m_installBtnRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        if (!m_statusText.empty()) {
            FillSmoothRoundRect(mem, m_statusRect, static_cast<float>(Scale(9)), kCardBg);
            SelectObject(mem, m_subFont);
            SetTextColor(mem, m_statusError ? kDangerCol : (m_busy ? kOneUiBlue : kSuccessCol));
            RECT stText{ m_statusRect.left + Scale(10), m_statusRect.top, m_statusRect.right - Scale(10), m_statusRect.bottom };
            DrawTextW(mem, m_statusText.c_str(), -1, &stText, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        }

        if (mem != hdc) {
            SelectObject(mem, oldFont);
            m_buf.End(hdc, w, h);
        }
        return;
    }

    SetTextColor(mem, kTextPrimary);
    RECT titleRc{ Scale(16), Scale(12), w - Scale(52), Scale(42) };
    DrawTextW(mem, L"Extensions", -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    if (m_hoveredBtn == 1) {
        FillSmoothRoundRect(mem, m_closeRect, static_cast<float>(Scale(8)), kCardHover);
    }
    SelectObject(mem, m_smallIconFont);
    SetTextColor(mem, m_hoveredBtn == 1 ? kTextPrimary : kTextMuted);
    DrawTextW(mem, L"\uE711", 1, &m_closeRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // Optional status banner
    if (!m_statusText.empty()) {
        FillSmoothRoundRect(mem, m_statusRect, static_cast<float>(Scale(9)), kCardBg);
        SelectObject(mem, m_subFont);
        SetTextColor(mem, m_statusError ? kDangerCol : (m_busy ? kOneUiBlue : kSuccessCol));
        RECT stText{ m_statusRect.left + Scale(10), m_statusRect.top, m_statusRect.right - Scale(10), m_statusRect.bottom };
        DrawTextW(mem, m_statusText.c_str(), -1, &stText, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    }

    // Extension list
    int saved = SaveDC(mem);
    IntersectClipRect(mem, m_listViewport.left, m_listViewport.top, m_listViewport.right, m_listViewport.bottom);

    if (m_extensions.empty()) {
        SelectObject(mem, m_titleFont);
        SetTextColor(mem, kTextPrimary);
        RECT emptyTitle{ Scale(24), m_listViewport.top + Scale(44), w - Scale(24), m_listViewport.top + Scale(68) };
        DrawTextW(mem, L"No extensions installed", -1, &emptyTitle, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        SelectObject(mem, m_subFont);
        SetTextColor(mem, kTextMuted);
        RECT emptySub{ Scale(26), emptyTitle.bottom + Scale(6), w - Scale(26), emptyTitle.bottom + Scale(90) };
        DrawTextW(
            mem,
            L"Open Extension Options below to browse the Chrome Web Store, paste an extension URL or ID, or load an unpacked folder.",
            -1,
            &emptySub,
            DT_CENTER | DT_TOP | DT_WORDBREAK | DT_NOPREFIX
        );
    } else {
        float cardR = static_cast<float>(Scale(14));
        for (size_t i = 0; i < m_rows.size() && i < m_extensions.size(); ++i) {
            const auto& row = m_rows[i];
            const auto& ext = m_extensions[row.extIndex];
            if (row.cardRect.bottom < m_listViewport.top || row.cardRect.top > m_listViewport.bottom) continue;

            bool hov = (m_hoveredRow == static_cast<int>(i));
            FillSmoothRoundRect(mem, row.cardRect, cardR, hov ? kCardHover : kCardBg);

            // Extension icon box on the left (36x36 rounded slot)
            int icoBox = Scale(36);
            int icoX = row.cardRect.left + Scale(12);
            int icoY = row.cardRect.top + Scale(12);
            RECT icoRc{ icoX, icoY, icoX + icoBox, icoY + icoBox };
            FillSmoothRoundRect(mem, icoRc, static_cast<float>(Scale(10)), kEditBg);

            bool drewIcon = false;
            if (!ext.iconPath.empty()) {
                auto it = m_iconCache.find(ext.id);
                if (it == m_iconCache.end()) {
                    std::unique_ptr<Gdiplus::Bitmap> memBmp;
                    auto fileBmp = std::unique_ptr<Gdiplus::Bitmap>(Gdiplus::Bitmap::FromFile(ext.iconPath.c_str()));
                    if (fileBmp && fileBmp->GetLastStatus() == Gdiplus::Ok) {
                        UINT bw = fileBmp->GetWidth();
                        UINT bh = fileBmp->GetHeight();
                        if (bw > 0 && bh > 0) {
                            auto cloned = std::make_unique<Gdiplus::Bitmap>(static_cast<INT>(bw), static_cast<INT>(bh), PixelFormat32bppARGB);
                            if (cloned && cloned->GetLastStatus() == Gdiplus::Ok) {
                                Gdiplus::Graphics cg(cloned.get());
                                cg.DrawImage(fileBmp.get(), 0, 0, static_cast<INT>(bw), static_cast<INT>(bh));
                                memBmp = std::move(cloned);
                            }
                        }
                    }
                    it = m_iconCache.emplace(ext.id, std::move(memBmp)).first;
                }
                if (it != m_iconCache.end() && it->second) {
                    FlushNanamiDWrite();
                    Gdiplus::Graphics g(mem);
                    g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
                    g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
                    int inset = Scale(4);
                    g.DrawImage(it->second.get(), icoX + inset, icoY + inset, icoBox - inset * 2, icoBox - inset * 2);
                    drewIcon = true;
                }
            }
            if (!drewIcon) {
                SelectObject(mem, m_smallIconFont);
                SetTextColor(mem, ext.enabled ? kOneUiBlue : kTextMuted);
                DrawTextW(mem, L"\uEA86", 1, &icoRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }

            int textLeft = icoRc.right + Scale(10);
            int topRight = row.toggleRect.left - Scale(8);
            int botRight = (row.hasPage ? row.openRect.left : row.removeRect.left) - Scale(8);

            // Title
            SelectObject(mem, m_titleFont);
            SetTextColor(mem, ext.enabled ? kTextPrimary : kTextMuted);
            RECT nameRc{ textLeft, row.cardRect.top + Scale(10), topRight, row.cardRect.top + Scale(29) };
            std::wstring displayName = ext.name.empty() ? ext.id : ext.name;
            DrawTextW(mem, displayName.c_str(), -1, &nameRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

            // Source pill + version row
            std::wstring badgeText = ext.isUnpacked ? L"Unpacked" : L"Web Store";
            SelectObject(mem, m_badgeFont);
            RECT badgeCalc{ 0, 0, Scale(100), Scale(16) };
            DrawTextW(mem, badgeText.c_str(), -1, &badgeCalc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_CALCRECT | DT_NOPREFIX);
            int badgeW = (badgeCalc.right - badgeCalc.left) + Scale(10);
            int badgeTop = row.cardRect.top + Scale(32);
            RECT badgeRc{ textLeft, badgeTop, (std::min)(topRight, textLeft + badgeW), badgeTop + Scale(16) };
            FillSmoothRoundRect(mem, badgeRc, static_cast<float>(Scale(5)), ext.isUnpacked ? kUnpackedBadgeBg : kStoreBadgeBg);
            SetTextColor(mem, ext.isUnpacked ? kUnpackedBadgeFg : kOneUiBlue);
            DrawTextW(mem, badgeText.c_str(), -1, &badgeRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

            if (!ext.version.empty() && badgeRc.right + Scale(6) < topRight) {
                SelectObject(mem, m_subFont);
                SetTextColor(mem, kTextMuted);
                RECT verRc{ badgeRc.right + Scale(6), badgeTop - Scale(1), topRight, badgeTop + Scale(17) };
                std::wstring vStr = L"v" + ext.version;
                DrawTextW(mem, vStr.c_str(), -1, &verRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            }

            // Description or ID line
            SelectObject(mem, m_subFont);
            SetTextColor(mem, kTextMuted);
            RECT descRc{ icoX, row.cardRect.bottom - Scale(30), botRight, row.cardRect.bottom - Scale(10) };
            std::wstring descText = !ext.description.empty() ? ext.description : ext.id;
            DrawTextW(mem, descText.c_str(), -1, &descRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

            // Optional Open Popup ("Menu") / "Options" pill button
            if (row.hasPage) {
                COLORREF pillBg = (hov && m_hoveredRowAction == 1) ? kOneUiBlue : kStoreBadgeBg;
                COLORREF pillFg = (hov && m_hoveredRowAction == 1) ? kThumbWhite : kOneUiBlue;
                FillSmoothRoundRect(mem, row.openRect, static_cast<float>(Scale(8)), pillBg);
                SelectObject(mem, m_badgeFont);
                SetTextColor(mem, pillFg);
                RECT oRc = row.openRect;
                DrawTextW(mem, row.isPopup ? L"Menu" : L"Options", -1, &oRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            }

            // Remove trash button
            if (hov && m_hoveredRowAction == 2) {
                FillSmoothRoundRect(mem, row.removeRect, static_cast<float>(Scale(7)), kDividerCol);
            }
            SelectObject(mem, m_smallIconFont);
            SetTextColor(mem, (hov && m_hoveredRowAction == 2) ? kDangerCol : kTextMuted);
            RECT rRc = row.removeRect;
            DrawTextW(mem, L"\uE74D", 1, &rRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

            // Animated One UI toggle switch
            uint64_t animKey = 0x4558540000000000ull ^ std::hash<std::wstring>{}(ext.id);
            DrawOneUiToggleAnimated(m_hwnd, mem, animKey, row.toggleRect, ext.enabled, kOneUiBlue, kSwitchOff, kThumbWhite, Scale(3));
        }
    }

    RestoreDC(mem, saved);

    // Compact footer -> Extension Options sub-page
    RECT footDiv{ 0, m_listViewport.bottom, w, m_listViewport.bottom + 1 };
    FillRect(mem, &footDiv, m_divBrush);
    FillSmoothRoundRect(mem, m_optionsEntryRect, static_cast<float>(Scale(14)), m_hoveredBtn == 5 ? kCardHover : kCardBg);
    SelectObject(mem, m_titleFont);
    SetTextColor(mem, kTextPrimary);
    RECT oTitle{ m_optionsEntryRect.left + Scale(12), m_optionsEntryRect.top + Scale(5), m_optionsEntryRect.right - Scale(28), m_optionsEntryRect.top + Scale(23) };
    DrawTextW(mem, L"Extension Options", -1, &oTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(mem, m_subFont);
    SetTextColor(mem, kTextMuted);
    RECT oSub{ m_optionsEntryRect.left + Scale(12), m_optionsEntryRect.top + Scale(23), m_optionsEntryRect.right - Scale(28), m_optionsEntryRect.bottom - Scale(4) };
    DrawTextW(mem, L"Web Store, load unpacked & install by ID", -1, &oSub, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    SelectObject(mem, m_smallIconFont);
    SetTextColor(mem, kTextMuted);
    RECT oChev{ m_optionsEntryRect.right - Scale(26), m_optionsEntryRect.top, m_optionsEntryRect.right - Scale(8), m_optionsEntryRect.bottom };
    DrawTextW(mem, L"\uE76C", 1, &oChev, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    if (mem != hdc) {
        SelectObject(mem, oldFont);
        m_buf.End(hdc, w, h);
    }
}

LRESULT CALLBACK ExtensionsPanel::UrlEditProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData) {
    auto* self = reinterpret_cast<ExtensionsPanel*>(dwRefData);
    if (msg == WM_KEYDOWN) {
        if (wParam == VK_RETURN && self) {
            self->TriggerInstallFromEdit();
            return 0;
        }
        if (wParam == VK_ESCAPE && self) {
            if (self->m_optionsMode) {
                self->m_optionsMode = false;
                self->m_hoveredBtn = 0;
                self->ComputeLayout();
                self->LayoutUrlEdit();
                SetFocus(self->m_hwnd);
                InvalidateRect(self->m_hwnd, nullptr, FALSE);
            } else {
                self->Hide();
            }
            return 0;
        }
    } else if (msg == WM_CHAR && (wParam == VK_RETURN || wParam == VK_ESCAPE)) {
        return 0;
    } else if (msg == WM_NCDESTROY) {
        RemoveWindowSubclass(hwnd, ExtensionsPanel::UrlEditProc, uIdSubclass);
    }
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK ExtensionsPanel::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    ExtensionsPanel* self = reinterpret_cast<ExtensionsPanel*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<ExtensionsPanel*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (self) return self->HandleMessage(hwnd, msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT ExtensionsPanel::HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_ACTIVATE: {
            if (LOWORD(wParam) == WA_INACTIVE && !m_suppressDeactivate) {
                HWND next = reinterpret_cast<HWND>(lParam);
                if (next != m_urlEdit && next != m_hwnd) {
                    Hide();
                }
            }
            return 0;
        }

        case WM_KILLFOCUS: {
            if (!m_suppressDeactivate) {
                HWND next = reinterpret_cast<HWND>(wParam);
                if (next != m_urlEdit && next != m_hwnd) {
                    Hide();
                }
            }
            return 0;
        }

        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                if (m_optionsMode) {
                    m_optionsMode = false;
                    m_hoveredBtn = 0;
                    ComputeLayout();
                    LayoutUrlEdit();
                    InvalidateRect(hwnd, nullptr, FALSE);
                } else {
                    Hide();
                }
                return 0;
            }
            break;

        case WM_CTLCOLOREDIT: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            SetTextColor(hdc, kTextPrimary);
            SetBkColor(hdc, kEditBg);
            return reinterpret_cast<LRESULT>(m_editBrush);
        }

        case WM_MOUSEWHEEL: {
            if (m_optionsMode) return 0;
            int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            int step = MulDiv(delta, Scale(44), WHEEL_DELTA);
            if (step == 0 && delta != 0) step = (delta > 0 ? Scale(12) : -Scale(12));
            m_scrollY -= step;
            if (m_scrollY < 0) m_scrollY = 0;
            if (m_scrollY > m_maxScrollY) m_scrollY = m_maxScrollY;
            ComputeLayout();
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        case WM_MOUSEMOVE: {
            int x = static_cast<short>(LOWORD(lParam));
            int y = static_cast<short>(HIWORD(lParam));
            auto inRect = [&](const RECT& r) { return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom; };

            int newBtn = 0;
            int newRow = -1;
            int newAct = 0;
            if (inRect(m_closeRect)) newBtn = 1;
            else if (m_optionsMode) {
                if (inRect(m_backRect)) newBtn = 6;
                else if (inRect(m_storeBtnRect)) newBtn = 2;
                else if (inRect(m_unpackedBtnRect)) newBtn = 3;
                else if (inRect(m_installBtnRect)) newBtn = 4;
            } else {
                if (inRect(m_optionsEntryRect)) newBtn = 5;
                else if (y >= m_listViewport.top && y <= m_listViewport.bottom) {
                    for (size_t i = 0; i < m_rows.size(); ++i) {
                        if (inRect(m_rows[i].cardRect)) {
                            newRow = static_cast<int>(i);
                            if (m_rows[i].hasPage && inRect(m_rows[i].openRect)) newAct = 1;
                            else if (inRect(m_rows[i].removeRect)) newAct = 2;
                            else if (inRect(m_rows[i].toggleRect)) newAct = 3;
                            break;
                        }
                    }
                }
            }

            if (newBtn != m_hoveredBtn || newRow != m_hoveredRow || newAct != m_hoveredRowAction) {
                m_hoveredBtn = newBtn;
                m_hoveredRow = newRow;
                m_hoveredRowAction = newAct;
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
            m_hoveredBtn = 0;
            m_hoveredRow = -1;
            m_hoveredRowAction = 0;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;

        case WM_LBUTTONUP: {
            int x = static_cast<short>(LOWORD(lParam));
            int y = static_cast<short>(HIWORD(lParam));
            auto inRect = [&](const RECT& r) { return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom; };

            if (inRect(m_closeRect)) {
                Hide();
                return 0;
            }
            if (m_optionsMode) {
                if (inRect(m_backRect)) {
                    m_optionsMode = false;
                    m_hoveredBtn = 0;
                    ComputeLayout();
                    LayoutUrlEdit();
                    SetFocus(m_hwnd);
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                if (inRect(m_storeBtnRect)) {
                    Hide();
                    if (m_onOpenStore) m_onOpenStore();
                    return 0;
                }
                if (inRect(m_unpackedBtnRect)) {
                    if (m_onLoadUnpacked) {
                        m_suppressDeactivate = true;
                        m_onLoadUnpacked();
                        m_suppressDeactivate = false;
                        if (IsVisible()) {
                            SetForegroundWindow(m_hwnd);
                            SetFocus(m_hwnd);
                            InvalidateRect(m_hwnd, nullptr, FALSE);
                        }
                    }
                    return 0;
                }
                if (inRect(m_urlBoxRect) && m_urlEdit) {
                    SetFocus(m_urlEdit);
                    return 0;
                }
                if (inRect(m_installBtnRect)) {
                    TriggerInstallFromEdit();
                    return 0;
                }
                return 0;
            }

            if (inRect(m_optionsEntryRect)) {
                m_optionsMode = true;
                m_hoveredBtn = 0;
                m_hoveredRow = -1;
                m_hoveredRowAction = 0;
                ComputeLayout();
                LayoutUrlEdit();
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }

            if (y >= m_listViewport.top && y <= m_listViewport.bottom) {
                for (size_t i = 0; i < m_rows.size() && i < m_extensions.size(); ++i) {
                    const auto& row = m_rows[i];
                    if (!inRect(row.cardRect)) continue;
                    const auto& ext = m_extensions[row.extIndex];
                    if (row.hasPage && inRect(row.openRect)) {
                        std::wstring url = row.pageUrl;
                        Hide();
                        if (m_onOpenPage) m_onOpenPage(url);
                    } else if (inRect(row.removeRect)) {
                        // Keep panel open while removing an extension
                        if (m_onRemove) m_onRemove(ext.id);
                    } else if (inRect(row.toggleRect)) {
                        // Keep panel open when toggling an extension switch
                        if (m_onToggle) m_onToggle(ext.id, !ext.enabled);
                    } else if (row.hasPage) {
                        std::wstring url = row.pageUrl;
                        Hide();
                        if (m_onOpenPage) m_onOpenPage(url);
                    } else {
                        if (m_onToggle) m_onToggle(ext.id, !ext.enabled);
                    }
                    return 0;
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
