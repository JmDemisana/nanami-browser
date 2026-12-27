#include "spotlight.h"
#include "core_bridge.h"

#include <dwmapi.h>
#include <commctrl.h>
#include <algorithm>
#include <thread>

namespace {

constexpr wchar_t kSpotlightClassName[] = L"NanamiSpotlightPopup";
constexpr int kEditControlId = 1001;
constexpr UINT_PTR kBingDebounceTimerId = 2001;
constexpr UINT_PTR kCopyToastTimerId = 2002;
constexpr UINT WM_SPOTLIGHT_BING_READY = WM_APP + 40;

constexpr COLORREF kCardBg = RGB(0x16, 0x17, 0x1C);
constexpr COLORREF kAnswerBg = RGB(0x1B, 0x22, 0x31);
constexpr COLORREF kAnswerHover = RGB(0x21, 0x2A, 0x3D);
constexpr COLORREF kAccent = RGB(0x3E, 0x91, 0xFF);
constexpr COLORREF kPillBg = RGB(0x18, 0x27, 0x42);
constexpr COLORREF kSitePillBg = RGB(0x14, 0x33, 0x29);
constexpr COLORREF kSitePillHover = RGB(0x1B, 0x44, 0x37);
constexpr COLORREF kCopiedGreen = RGB(0x34, 0xD3, 0x99);
constexpr COLORREF kRowHover = RGB(0x22, 0x25, 0x2F);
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

struct BingFetchResult {
    uint64_t seq = 0;
    std::vector<SpotlightSuggestion> items;
    SpotlightInstantAnswer answer;
};

void CopyTextLocalClipboard(const std::wstring& text) {
    if (text.empty()) return;
    if (!OpenClipboard(nullptr)) return;
    EmptyClipboard();
    size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (hMem) {
        void* dst = GlobalLock(hMem);
        if (dst) {
            memcpy(dst, text.c_str(), bytes);
            GlobalUnlock(hMem);
            SetClipboardData(CF_UNICODETEXT, hMem);
        } else {
            GlobalFree(hMem);
        }
    }
    CloseClipboard();
}

HFONT CreateFluentIconFont(int pixelHeight) {
    HFONT f = CreateFontW(
        -pixelHeight, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe Fluent Icons"
    );
    if (!f) {
        f = CreateFontW(
            -pixelHeight, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe MDL2 Assets"
        );
    }
    return f;
}

} // namespace

SpotlightWindow::SpotlightWindow(CoreBridge& core, SubmitCallback onSubmit, DismissCallback onDismiss, CopyLinkCallback onCopyLink)
    : m_core(core), m_onSubmit(std::move(onSubmit)), m_onDismiss(std::move(onDismiss)), m_onCopyLink(std::move(onCopyLink)) {}

SpotlightWindow::~SpotlightWindow() {
    if (m_editFont) DeleteObject(m_editFont);
    if (m_iconFont) DeleteObject(m_iconFont);
    if (m_smallIconFont) DeleteObject(m_smallIconFont);
    if (m_badgeFont) DeleteObject(m_badgeFont);
    if (m_labelFont) DeleteObject(m_labelFont);
    if (m_answerTitleFont) DeleteObject(m_answerTitleFont);
    if (m_hintFont) DeleteObject(m_hintFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_answerBgBrush) DeleteObject(m_answerBgBrush);
    if (m_pillBrush) DeleteObject(m_pillBrush);
    if (m_rowHoverBrush) DeleteObject(m_rowHoverBrush);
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
    if (m_smallIconFont) DeleteObject(m_smallIconFont);
    if (m_badgeFont) DeleteObject(m_badgeFont);
    if (m_labelFont) DeleteObject(m_labelFont);
    if (m_answerTitleFont) DeleteObject(m_answerTitleFont);
    if (m_hintFont) DeleteObject(m_hintFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_answerBgBrush) DeleteObject(m_answerBgBrush);
    if (m_pillBrush) DeleteObject(m_pillBrush);
    if (m_rowHoverBrush) DeleteObject(m_rowHoverBrush);
    if (m_borderPen) DeleteObject(m_borderPen);
    if (m_divPen) DeleteObject(m_divPen);

    m_editFont = CreateFontW(-Scale(18), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_iconFont = CreateFluentIconFont(Scale(16));
    m_smallIconFont = CreateFluentIconFont(Scale(12));
    m_badgeFont = CreateFontW(-Scale(10), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_labelFont = CreateFontW(-Scale(12), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_answerTitleFont = CreateFontW(-Scale(16), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_hintFont = CreateFontW(-Scale(11), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");

    m_bgBrush = CreateSolidBrush(kCardBg);
    m_answerBgBrush = CreateSolidBrush(kAnswerBg);
    m_pillBrush = CreateSolidBrush(kPillBg);
    m_rowHoverBrush = CreateSolidBrush(kRowHover);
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
        owner, nullptr, hInstance, this
    );
    if (!m_hwnd) return false;

    DWORD cornerPref = 2;
    DwmSetWindowAttribute(m_hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &cornerPref, sizeof(cornerPref));
    COLORREF borderCol = kAccent;
    DwmSetWindowAttribute(m_hwnd, DWMWA_BORDER_COLOR, &borderCol, sizeof(borderCol));

    m_edit = CreateWindowExW(
        0, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | ES_LEFT,
        0, 0, 100, 26,
        m_hwnd,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(kEditControlId)),
        hInstance, nullptr
    );
    if (!m_edit) return false;

    RebuildResources();
    SetWindowSubclass(m_edit, SpotlightWindow::EditSubclassProc, 1, reinterpret_cast<DWORD_PTR>(this));
    LayoutChildren();
    return true;
}

bool SpotlightWindow::HasCopyablePageUrl() const {
    return m_pageUrl.rfind(L"http://", 0) == 0 || m_pageUrl.rfind(L"https://", 0) == 0;
}

void SpotlightWindow::LayoutChildren() {
    if (!m_hwnd || !m_edit) return;
    RECT rc{};
    GetClientRect(m_hwnd, &rc);
    int left = Scale(46);
    int top = Scale(14);
    int rightBound = (rc.right - rc.left) - Scale(18);
    if (HasCopyablePageUrl()) {
        int copyW = Scale(92);
        int copyH = Scale(28);
        int copyRight = (rc.right - rc.left) - Scale(12);
        m_copyBtnRect = { copyRight - copyW, Scale(12), copyRight, Scale(12) + copyH };
        rightBound = m_copyBtnRect.left - Scale(10);
    } else {
        m_copyBtnRect = {};
    }
    int width = (std::max)(Scale(120), rightBound - left);
    int height = Scale(28);
    RECT curEdit{};
    GetWindowRect(m_edit, &curEdit);
    MapWindowPoints(nullptr, m_hwnd, reinterpret_cast<POINT*>(&curEdit), 2);
    if (curEdit.left != left || curEdit.top != top || (curEdit.right - curEdit.left) != width || (curEdit.bottom - curEdit.top) != height) {
        MoveWindow(m_edit, left, top, width, height, FALSE);
    }
}

void SpotlightWindow::ResizeForSuggestions() {
    if (!m_hwnd) return;
    RECT bounds{};
    bool useMonitor = m_standaloneMode || !m_owner || !IsWindowVisible(m_owner);
    if (useMonitor) {
        POINT pt{};
        GetCursorPos(&pt);
        HMONITOR mon = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        if (mon && GetMonitorInfoW(mon, &mi)) {
            bounds = mi.rcWork;
        } else {
            bounds = { 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };
        }
    } else {
        GetWindowRect(m_owner, &bounds);
    }

    int ownerW = bounds.right - bounds.left;
    int ownerH = bounds.bottom - bounds.top;

    int targetW = (std::min)(Scale(600), (std::max)(Scale(340), ownerW - Scale(100)));
    int baseH = Scale(92);
    int curY = baseH;
    int pad = Scale(12);

    if (m_instantAnswer.valid) {
        int cardH = m_instantAnswer.isMath ? Scale(62) : Scale(86);
        m_answerRect = { pad, curY + Scale(8), targetW - pad, curY + Scale(8) + cardH };
        curY = m_answerRect.bottom + Scale(4);
    } else {
        m_answerRect = {};
    }

    m_sugRects.clear();
    if (!m_mergedSugs.empty()) {
        int rowY = curY + Scale(6);
        int sugPad = Scale(10);
        for (size_t i = 0; i < m_mergedSugs.size(); ++i) {
            m_sugRects.push_back({ sugPad, rowY, targetW - sugPad, rowY + Scale(34) });
            rowY += Scale(36);
        }
        curY = rowY + Scale(6);
    } else if (m_instantAnswer.valid) {
        curY += Scale(8);
    }

    int targetH = curY;
    int x = bounds.left + (ownerW - targetW) / 2;
    int y = bounds.top + (std::max)(Scale(60), ownerH / 6);

    RECT curWin{};
    GetWindowRect(m_hwnd, &curWin);
    bool isTopMost = (GetWindowLongPtrW(m_hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
    if (curWin.left != x || curWin.top != y || (curWin.right - curWin.left) != targetW || (curWin.bottom - curWin.top) != targetH || isTopMost != useMonitor) {
        SetWindowPos(m_hwnd, useMonitor ? HWND_TOPMOST : HWND_NOTOPMOST, x, y, targetW, targetH, SWP_NOACTIVATE);
    }
    LayoutChildren();
}

void SpotlightWindow::Reposition() {
    if (!m_hwnd) return;
    if (m_owner && IsWindowVisible(m_owner) && !m_standaloneMode) {
        m_dpi = GetDpiForWindow(m_owner);
    } else {
        m_dpi = GetDpiForWindow(m_hwnd);
    }
    if (m_dpi == 0) m_dpi = 96;
    RebuildResources();
    ResizeForSuggestions();
}

void SpotlightWindow::Show(const std::wstring& initialUrl, bool selectAll, const std::wstring& pageUrl, const SiteSearchContext& siteSearch) {
    if (!m_hwnd || !m_edit) return;
    m_isHiding = false;
    m_trackingMouse = false;
    m_pageUrl = pageUrl;
    m_siteSearch = m_standaloneMode ? SiteSearchContext{} : siteSearch;
    m_useSiteSearch = m_siteSearch.valid();
    m_defaultEngineName = GetActiveSearchEngine().name;
    if (m_defaultEngineName.empty()) m_defaultEngineName = L"Bing";
    m_modePillRect = {};
    m_modePillHover = false;
    m_copyHover = false;
    m_copiedFeedback = false;
    m_instantAnswer = {};
    m_answerHover = false;
    m_answerCopied = false;
    KillTimer(m_hwnd, kCopyToastTimerId);
    m_localSugs.clear();
    m_webSugs.clear();
    m_mergedSugs.clear();
    m_selectedIndex = -1;
    Reposition();

    std::wstring text = initialUrl;
    if (text == L"about:blank" || text.rfind(L"data:", 0) == 0) {
        text.clear();
    } else {
        std::wstring searchQ = ExtractSearchQueryFromUrl(text, m_siteSearch.valid() ? &m_siteSearch : nullptr);
        if (!searchQ.empty()) {
            text = searchQ;
        }
    }
    SetWindowTextW(m_edit, text.c_str());
    UpdatePreviewAndSuggestions();

    AnimateWindow(m_hwnd, 105, AW_BLEND);
    if (!IsWindowVisible(m_hwnd)) ShowWindow(m_hwnd, SW_SHOW);
    SetForegroundWindow(m_hwnd);
    SetFocus(m_edit);
    if (selectAll) {
        SendMessageW(m_edit, EM_SETSEL, 0, -1);
    } else {
        LPARAM endPos = static_cast<LPARAM>(text.size());
        SendMessageW(m_edit, EM_SETSEL, endPos, endPos);
    }
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void SpotlightWindow::AppendTypedText(const std::wstring& typed) {
    if (!m_hwnd || !m_edit || typed.empty()) return;
    if (!IsVisible()) {
        Show(typed, false);
        return;
    }
    int len = GetWindowTextLengthW(m_edit);
    std::wstring buf(static_cast<size_t>(len), L'\0');
    if (len > 0) GetWindowTextW(m_edit, buf.data(), len + 1);
    buf += typed;
    SetWindowTextW(m_edit, buf.c_str());
    LPARAM endPos = static_cast<LPARAM>(buf.size());
    SendMessageW(m_edit, EM_SETSEL, endPos, endPos);
    SetFocus(m_edit);
    UpdatePreviewAndSuggestions();
}

void SpotlightWindow::Hide() {
    if (!m_hwnd || !IsWindowVisible(m_hwnd) || m_isHiding) return;
    m_isHiding = true;
    KillTimer(m_hwnd, kBingDebounceTimerId);
    KillTimer(m_hwnd, kCopyToastTimerId);
    m_copiedFeedback = false;
    m_copyHover = false;
    m_answerHover = false;
    m_answerCopied = false;
    m_trackingMouse = false;
    ++m_querySeq;
    m_lastHideTick = GetTickCount64();
    AnimateWindow(m_hwnd, 80, AW_HIDE | AW_BLEND);
    if (IsWindowVisible(m_hwnd)) ShowWindow(m_hwnd, SW_HIDE);
    if (m_onDismiss) m_onDismiss();
    m_isHiding = false;
}

bool SpotlightWindow::IsVisible() const {
    return m_hwnd && IsWindowVisible(m_hwnd);
}

void SpotlightWindow::MergeSuggestions() {
    m_mergedSugs.clear();
    if (!m_autoDomainUrl.empty() && !m_currentQuery.empty()) {
        m_mergedSugs.push_back({ L"Search \"" + m_currentQuery + L"\"", m_currentQuery, false });
    }
    for (const auto& s : m_localSugs) {
        if (m_mergedSugs.size() >= 3) break;
        if (!m_autoDomainUrl.empty() && (s.value == m_autoDomainUrl || s.value == m_autoDomainUrl + L"/")) continue;
        m_mergedSugs.push_back(s);
    }
    for (const auto& s : m_webSugs) {
        if (m_mergedSugs.size() >= 6) break;
        m_mergedSugs.push_back(s);
    }
    if (m_selectedIndex >= static_cast<int>(m_mergedSugs.size())) {
        m_selectedIndex = -1;
    }
    ResizeForSuggestions();
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void SpotlightWindow::UpdatePreviewAndSuggestions() {
    if (!m_edit) return;
    int len = GetWindowTextLengthW(m_edit);
    std::wstring buf(static_cast<size_t>(len), L'\0');
    if (len > 0) {
        GetWindowTextW(m_edit, buf.data(), len + 1);
    }
    m_currentQuery = buf;
    m_autoDomainUrl.clear();
    m_selectedIndex = -1;
    m_answerHover = false;
    m_answerCopied = false;
    m_instantAnswer = {};

    if (buf.empty()) {
        if (m_useSiteSearch && m_siteSearch.valid()) {
            m_previewLabel = L"Search " + m_siteSearch.siteName;
        } else if (m_siteSearch.valid()) {
            m_previewLabel = L"Search " + m_defaultEngineName;
        } else {
            m_previewLabel = L"Enter address or search";
        }
        m_previewKind = static_cast<int>(NavKind::Search);
        m_localSugs.clear();
        m_webSugs.clear();
        KillTimer(m_hwnd, kBingDebounceTimerId);
        ++m_querySeq;
    } else {
        m_instantAnswer = nanami::TryEvaluateInstantMath(buf);
        ResolvedNav nav = m_core.ResolveInput(buf);
        bool siteSearchApplies = m_useSiteSearch && m_siteSearch.valid() && !m_instantAnswer.valid && nav.kind == NavKind::Search;
        if (siteSearchApplies) {
            m_previewLabel = L"Search " + m_siteSearch.siteName;
            m_previewKind = static_cast<int>(NavKind::Search);
        } else {
            m_previewLabel = m_instantAnswer.valid ? (L"= " + m_instantAnswer.title + L"  (Enter to copy)") : nav.label;
            m_previewKind = static_cast<int>(nav.kind);
            if (!m_instantAnswer.valid && nav.kind == NavKind::Search) {
                std::wstring autoHost = FindBestDomainAutocomplete(buf);
                if (!autoHost.empty()) {
                    m_autoDomainUrl = L"https://" + autoHost;
                    m_previewKind = static_cast<int>(NavKind::Url);
                    m_previewLabel = L"Open " + autoHost;
                }
            }
        }
        m_localSugs = m_instantAnswer.valid ? std::vector<SpotlightSuggestion>{} : QueryLocalSiteSuggestions(buf, 3);
        m_webSugs.clear();
        KillTimer(m_hwnd, kBingDebounceTimerId);
        if (!m_instantAnswer.valid && buf.size() >= 2 && buf[0] != L':' && buf[0] != L'!' && nav.kind != NavKind::Url) {
            SetTimer(m_hwnd, kBingDebounceTimerId, 130, nullptr);
        }
    }
    MergeSuggestions();
}

void SpotlightWindow::SubmitSelection(bool openInNewWindow) {
    if (m_selectedIndex == -1 && m_instantAnswer.valid && m_instantAnswer.isMath && !openInNewWindow) {
        CopyTextLocalClipboard(m_instantAnswer.copyText);
        m_answerCopied = true;
        InvalidateRect(m_hwnd, nullptr, FALSE);
        SetTimer(m_hwnd, kCopyToastTimerId, 420, nullptr);
        return;
    }
    std::wstring chosen;
    bool selectedIsSite = false;
    if (m_selectedIndex >= 0 && static_cast<size_t>(m_selectedIndex) < m_mergedSugs.size()) {
        chosen = m_mergedSugs[static_cast<size_t>(m_selectedIndex)].value;
        selectedIsSite = m_mergedSugs[static_cast<size_t>(m_selectedIndex)].isSite;
    } else if (!m_autoDomainUrl.empty()) {
        chosen = m_autoDomainUrl;
        selectedIsSite = true;
    } else {
        chosen = m_currentQuery;
    }
    if (!selectedIsSite && m_useSiteSearch && m_siteSearch.valid() && !chosen.empty()) {
        ResolvedNav checkNav = m_core.ResolveInput(chosen);
        if (checkNav.kind == NavKind::Search) {
            std::wstring siteUrl = BuildSiteSearchUrl(m_siteSearch.urlTemplate, chosen);
            if (!siteUrl.empty()) {
                chosen = std::move(siteUrl);
            }
        }
    }
    Hide();
    if (m_onSubmit) {
        m_onSubmit(chosen, openInNewWindow);
    }
}

void SpotlightWindow::Paint(HDC screenDc) {
    RECT rc{};
    GetClientRect(m_hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;

    HDC hdc = m_buf.Begin(screenDc, w, h);
    FillRect(hdc, &rc, m_bgBrush);

    HGDIOBJ oldPen = SelectObject(hdc, m_divPen);
    HGDIOBJ oldBrush = SelectObject(hdc, GetStockObject(NULL_BRUSH));

    int divY = Scale(52);
    MoveToEx(hdc, Scale(14), divY, nullptr);
    LineTo(hdc, w - Scale(14), divY);

    SetBkMode(hdc, TRANSPARENT);

    HGDIOBJ oldFont = SelectObject(hdc, m_iconFont);
    SetTextColor(hdc, kAccent);
    RECT iconRc{ Scale(14), Scale(12), Scale(40), Scale(42) };
    DrawTextW(hdc, L"\uE774", 1, &iconRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    if (HasCopyablePageUrl() && !IsRectEmpty(&m_copyBtnRect)) {
        COLORREF btnBg = m_copiedFeedback ? kPillBg : (m_copyHover ? kRowHover : kPillBg);
        FillSmoothRoundRect(hdc, m_copyBtnRect, static_cast<float>(Scale(8)), btnBg);

        RECT cpIcoRc{ m_copyBtnRect.left + Scale(8), m_copyBtnRect.top, m_copyBtnRect.left + Scale(24), m_copyBtnRect.bottom };
        SelectObject(hdc, m_smallIconFont);
        SetTextColor(hdc, m_copiedFeedback ? kCopiedGreen : kAccent);
        DrawTextW(hdc, m_copiedFeedback ? L"\uE73E" : L"\uE8C8", 1, &cpIcoRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        RECT cpTxtRc{ m_copyBtnRect.left + Scale(24), m_copyBtnRect.top, m_copyBtnRect.right - Scale(6), m_copyBtnRect.bottom };
        SelectObject(hdc, m_hintFont);
        SetTextColor(hdc, m_copiedFeedback ? kCopiedGreen : kTextPrimary);
        DrawTextW(hdc, m_copiedFeedback ? L"Copied!" : L"Copy link", -1, &cpTxtRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }

    bool showingSiteSearch = m_useSiteSearch && m_siteSearch.valid() &&
        (m_currentQuery.empty() || (!m_instantAnswer.valid && m_previewKind == static_cast<int>(NavKind::Search)));
    std::wstring badgeText = L"GO";
    if (showingSiteSearch) {
        badgeText = m_siteSearch.siteName;
        for (auto& ch : badgeText) ch = static_cast<wchar_t>(towupper(ch));
        if (badgeText.size() > 14) badgeText = badgeText.substr(0, 13) + L"\u2026";
    } else if (m_previewKind == static_cast<int>(NavKind::Search)) {
        badgeText = L"SEARCH";
    } else if (m_previewKind == static_cast<int>(NavKind::Bang)) {
        badgeText = L"BANG";
    } else if (m_previewKind == static_cast<int>(NavKind::Command)) {
        badgeText = L"CMD";
    }

    SelectObject(hdc, m_badgeFont);
    SIZE badgeSz{};
    GetTextExtentPoint32W(hdc, badgeText.c_str(), static_cast<int>(badgeText.size()), &badgeSz);
    int pillW = (std::clamp)(static_cast<int>(badgeSz.cx) + Scale(16), Scale(54), Scale(124));
    RECT pillRc{ Scale(14), Scale(62), Scale(14) + pillW, Scale(82) };
    m_modePillRect = m_siteSearch.valid() ? pillRc : RECT{};
    COLORREF pillFill = showingSiteSearch
        ? (m_modePillHover ? kSitePillHover : kSitePillBg)
        : (m_modePillHover && m_siteSearch.valid() ? kRowHover : kPillBg);
    FillSmoothRoundRect(hdc, pillRc, static_cast<float>(Scale(6)), pillFill);

    SetTextColor(hdc, showingSiteSearch ? kCopiedGreen : kAccent);
    DrawTextW(hdc, badgeText.c_str(), -1, &pillRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    std::wstring hintText = L"Enter  |  Shift+Enter New";
    if (m_siteSearch.valid()) {
        std::wstring altTarget = m_useSiteSearch ? m_defaultEngineName : m_siteSearch.siteName;
        if (altTarget.size() > 14) altTarget = altTarget.substr(0, 13) + L"\u2026";
        hintText = L"Tab: " + altTarget + L"  |  Shift+Enter New";
    }
    SelectObject(hdc, m_hintFont);
    SIZE hintSz{};
    GetTextExtentPoint32W(hdc, hintText.c_str(), static_cast<int>(hintText.size()), &hintSz);
    int hintW = (std::min)(Scale(240), static_cast<int>(hintSz.cx) + Scale(8));

    RECT labelRc{ pillRc.right + Scale(10), Scale(60), (std::max)(static_cast<int>(pillRc.right) + Scale(50), w - Scale(20) - hintW), Scale(84) };
    SelectObject(hdc, m_labelFont);
    SetTextColor(hdc, showingSiteSearch ? kCopiedGreen : kTextSecondary);
    DrawTextW(hdc, m_previewLabel.c_str(), -1, &labelRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    RECT hintRc{ w - Scale(14) - hintW, Scale(60), w - Scale(14), Scale(84) };
    SelectObject(hdc, m_hintFont);
    SetTextColor(hdc, kTextMuted);
    DrawTextW(hdc, hintText.c_str(), -1, &hintRc, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    // Instant Answer card (Math / Unit conversion / Definition / Quick Answer)
    if (m_instantAnswer.valid && !IsRectEmpty(&m_answerRect)) {
        int ansDivY = Scale(92);
        SelectObject(hdc, m_divPen);
        MoveToEx(hdc, Scale(14), ansDivY, nullptr);
        LineTo(hdc, w - Scale(14), ansDivY);
        SelectObject(hdc, GetStockObject(NULL_PEN));

        FillSmoothRoundRect(hdc, m_answerRect, static_cast<float>(Scale(10)), m_answerHover ? kAnswerHover : kAnswerBg);
        RECT stripeRc{ m_answerRect.left, m_answerRect.top + Scale(8), m_answerRect.left + Scale(3), m_answerRect.bottom - Scale(8) };
        FillSmoothRoundRect(hdc, stripeRc, static_cast<float>(Scale(2)), m_answerCopied ? kCopiedGreen : kAccent);

        RECT aBadgeRc{ m_answerRect.left + Scale(12), m_answerRect.top + Scale(9), m_answerRect.left + Scale(70), m_answerRect.top + Scale(26) };
        FillSmoothRoundRect(hdc, aBadgeRc, static_cast<float>(Scale(5)), kPillBg);
        SelectObject(hdc, m_badgeFont);
        SetTextColor(hdc, m_answerCopied ? kCopiedGreen : kAccent);
        DrawTextW(hdc, m_answerCopied ? L"COPIED" : m_instantAnswer.badge.c_str(), -1, &aBadgeRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        RECT aTitleRc{ m_answerRect.left + Scale(78), m_answerRect.top + Scale(6), m_answerRect.right - Scale(76), m_answerRect.top + Scale(30) };
        SelectObject(hdc, m_answerTitleFont);
        SetTextColor(hdc, kTextPrimary);
        DrawTextW(hdc, m_instantAnswer.title.c_str(), -1, &aTitleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

        RECT aHintRc{ m_answerRect.right - Scale(74), m_answerRect.top + Scale(8), m_answerRect.right - Scale(12), m_answerRect.top + Scale(26) };
        SelectObject(hdc, m_hintFont);
        SetTextColor(hdc, m_answerCopied ? kCopiedGreen : kTextMuted);
        DrawTextW(hdc, m_answerCopied ? L"Copied!" : L"Copy", -1, &aHintRc, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        RECT aSubRc{ m_answerRect.left + Scale(12), m_answerRect.top + Scale(32), m_answerRect.right - Scale(12), m_answerRect.bottom - Scale(6) };
        SelectObject(hdc, m_hintFont);
        SetTextColor(hdc, kTextSecondary);
        UINT subFlags = m_instantAnswer.isMath
            ? (DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX)
            : (DT_LEFT | DT_TOP | DT_WORDBREAK | DT_END_ELLIPSIS | DT_NOPREFIX);
        DrawTextW(hdc, m_instantAnswer.subtitle.c_str(), -1, &aSubRc, subFlags);
    }

    // Suggestions list (local bookmarks/history + live Bing autocomplete)
    if (!m_mergedSugs.empty()) {
        int sugDivY = m_instantAnswer.valid ? (m_answerRect.bottom + Scale(2)) : Scale(92);
        SelectObject(hdc, m_divPen);
        MoveToEx(hdc, Scale(14), sugDivY, nullptr);
        LineTo(hdc, w - Scale(14), sugDivY);
        SelectObject(hdc, GetStockObject(NULL_PEN));

        for (size_t i = 0; i < m_mergedSugs.size() && i < m_sugRects.size(); ++i) {
            const RECT& r = m_sugRects[i];
            const auto& item = m_mergedSugs[i];
            bool sel = (static_cast<int>(i) == m_selectedIndex);

            if (sel) {
                SelectObject(hdc, m_rowHoverBrush);
                RoundRect(hdc, r.left, r.top, r.right, r.bottom, Scale(8), Scale(8));
            }

            RECT gRc{ r.left + Scale(8), r.top, r.left + Scale(30), r.bottom };
            SelectObject(hdc, m_smallIconFont);
            SetTextColor(hdc, item.isSite ? kAccent : kTextMuted);
            DrawTextW(hdc, item.isSite ? L"\uE774" : L"\uE721", 1, &gRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

            if (item.isSite) {
                int midX = r.left + ((r.right - r.left) * 58) / 100;
                RECT tRc{ r.left + Scale(34), r.top, midX, r.bottom };
                SelectObject(hdc, m_labelFont);
                SetTextColor(hdc, kTextPrimary);
                DrawTextW(hdc, item.title.c_str(), -1, &tRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

                RECT uRc{ midX + Scale(8), r.top, r.right - Scale(10), r.bottom };
                SelectObject(hdc, m_hintFont);
                SetTextColor(hdc, kTextMuted);
                std::wstring host = m_core.FormatHost(item.value);
                DrawTextW(hdc, host.c_str(), -1, &uRc, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            } else {
                RECT tRc{ r.left + Scale(34), r.top, r.right - Scale(10), r.bottom };
                SelectObject(hdc, m_labelFont);
                SetTextColor(hdc, sel ? kTextPrimary : kTextSecondary);
                DrawTextW(hdc, item.title.c_str(), -1, &tRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            }
        }
    }

    SelectObject(hdc, oldFont);
    SelectObject(hdc, oldBrush);
    SelectObject(hdc, oldPen);
    m_buf.End(screenDc, w, h);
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
        if (wParam == VK_DOWN && !self->m_mergedSugs.empty()) {
            int n = static_cast<int>(self->m_mergedSugs.size());
            if (self->m_selectedIndex + 1 >= n) self->m_selectedIndex = -1;
            else ++self->m_selectedIndex;
            InvalidateRect(self->m_hwnd, nullptr, FALSE);
            return 0;
        }
        if (wParam == VK_UP && !self->m_mergedSugs.empty()) {
            int n = static_cast<int>(self->m_mergedSugs.size());
            if (self->m_selectedIndex < 0) self->m_selectedIndex = n - 1;
            else --self->m_selectedIndex;
            InvalidateRect(self->m_hwnd, nullptr, FALSE);
            return 0;
        }
        if (wParam == VK_TAB) {
            if (self->m_siteSearch.valid()) {
                self->m_useSiteSearch = !self->m_useSiteSearch;
                self->UpdatePreviewAndSuggestions();
            }
            return 0;
        }
        if (wParam == VK_RETURN) {
            bool newWindow = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
            self->SubmitSelection(newWindow);
            return 0;
        }
    } else if (msg == WM_CHAR && (wParam == VK_RETURN || wParam == VK_ESCAPE || wParam == VK_TAB)) {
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
    if (self) return self->HandleMessage(hwnd, msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT SpotlightWindow::HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_ACTIVATE:
            if (LOWORD(wParam) == WA_INACTIVE) Hide();
            return 0;

        case WM_TIMER:
            if (wParam == kCopyToastTimerId) {
                KillTimer(hwnd, kCopyToastTimerId);
                m_copiedFeedback = false;
                Hide();
                return 0;
            }
            if (wParam == kBingDebounceTimerId) {
                KillTimer(hwnd, kBingDebounceTimerId);
                uint64_t seq = ++m_querySeq;
                std::wstring query = m_currentQuery;
                HWND targetHwnd = m_hwnd;
                std::thread([targetHwnd, seq, query = std::move(query)]() {
                    auto items = FetchBingSuggestions(query, 4);
                    auto ans = nanami::FetchQuickAnswer(query);
                    if (IsWindow(targetHwnd)) {
                        auto* res = new BingFetchResult{ seq, std::move(items), std::move(ans) };
                        PostMessageW(targetHwnd, WM_SPOTLIGHT_BING_READY, 0, reinterpret_cast<LPARAM>(res));
                    }
                }).detach();
            }
            return 0;

        case WM_SPOTLIGHT_BING_READY: {
            auto* res = reinterpret_cast<BingFetchResult*>(lParam);
            if (res) {
                if (res->seq == m_querySeq.load() && IsVisible()) {
                    m_webSugs = std::move(res->items);
                    if (!m_instantAnswer.isMath && res->answer.valid) {
                        m_instantAnswer = std::move(res->answer);
                    }
                    MergeSuggestions();
                }
                delete res;
            }
            return 0;
        }

        case WM_MOUSEMOVE: {
            int x = static_cast<short>(LOWORD(lParam));
            int y = static_cast<short>(HIWORD(lParam));
            bool newCopyHov = HasCopyablePageUrl() &&
                x >= m_copyBtnRect.left && x <= m_copyBtnRect.right &&
                y >= m_copyBtnRect.top && y <= m_copyBtnRect.bottom;
            bool newPillHov = m_siteSearch.valid() && !IsRectEmpty(&m_modePillRect) &&
                x >= m_modePillRect.left && x <= m_modePillRect.right &&
                y >= m_modePillRect.top && y <= m_modePillRect.bottom;
            bool newAnsHov = m_instantAnswer.valid &&
                x >= m_answerRect.left && x <= m_answerRect.right &&
                y >= m_answerRect.top && y <= m_answerRect.bottom;
            int newSel = -1;
            for (size_t i = 0; i < m_sugRects.size(); ++i) {
                const RECT& r = m_sugRects[i];
                if (x >= r.left && x <= r.right && y >= r.top && y <= r.bottom) {
                    newSel = static_cast<int>(i);
                    break;
                }
            }
            if (newSel != m_selectedIndex || newCopyHov != m_copyHover || newPillHov != m_modePillHover || newAnsHov != m_answerHover) {
                m_selectedIndex = newSel;
                m_copyHover = newCopyHov;
                m_modePillHover = newPillHov;
                m_answerHover = newAnsHov;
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
            if (m_copyHover || m_modePillHover || m_answerHover || m_selectedIndex != -1) {
                m_copyHover = false;
                m_modePillHover = false;
                m_answerHover = false;
                m_selectedIndex = -1;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;

        case WM_LBUTTONUP: {
            int x = static_cast<short>(LOWORD(lParam));
            int y = static_cast<short>(HIWORD(lParam));
            if (m_siteSearch.valid() && !IsRectEmpty(&m_modePillRect) &&
                x >= m_modePillRect.left && x <= m_modePillRect.right &&
                y >= m_modePillRect.top && y <= m_modePillRect.bottom) {
                m_useSiteSearch = !m_useSiteSearch;
                UpdatePreviewAndSuggestions();
                if (m_edit) SetFocus(m_edit);
                return 0;
            }
            if (HasCopyablePageUrl() &&
                x >= m_copyBtnRect.left && x <= m_copyBtnRect.right &&
                y >= m_copyBtnRect.top && y <= m_copyBtnRect.bottom) {
                if (m_onCopyLink) {
                    m_onCopyLink(m_pageUrl);
                }
                m_copiedFeedback = true;
                InvalidateRect(hwnd, nullptr, FALSE);
                SetTimer(hwnd, kCopyToastTimerId, 420, nullptr);
                return 0;
            }
            if (m_instantAnswer.valid &&
                x >= m_answerRect.left && x <= m_answerRect.right &&
                y >= m_answerRect.top && y <= m_answerRect.bottom) {
                CopyTextLocalClipboard(m_instantAnswer.copyText);
                m_answerCopied = true;
                InvalidateRect(hwnd, nullptr, FALSE);
                SetTimer(hwnd, kCopyToastTimerId, 420, nullptr);
                return 0;
            }
            bool newWin = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
            for (size_t i = 0; i < m_sugRects.size(); ++i) {
                const RECT& r = m_sugRects[i];
                if (x >= r.left && x <= r.right && y >= r.top && y <= r.bottom) {
                    m_selectedIndex = static_cast<int>(i);
                    SubmitSelection(newWin);
                    return 0;
                }
            }
            return 0;
        }

        case WM_CTLCOLOREDIT: {
            HDC editDc = reinterpret_cast<HDC>(wParam);
            SetTextColor(editDc, kTextPrimary);
            SetBkColor(editDc, kCardBg);
            return reinterpret_cast<LRESULT>(m_bgBrush);
        }

        case WM_COMMAND:
            if (LOWORD(wParam) == kEditControlId && HIWORD(wParam) == EN_CHANGE) {
                UpdatePreviewAndSuggestions();
            }
            return 0;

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
