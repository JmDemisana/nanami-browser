#include "settings_panel.h"
#include "build_info.h"

#include <commctrl.h>
#include <algorithm>
#include <cwctype>

namespace {

constexpr wchar_t kSettingsPanelClass[] = L"NanamiSettingsSlideout";
constexpr int kNameEditId = 3101;
constexpr int kUrlEditId = 3102;
constexpr int kPermSearchEditId = 3103;

std::wstring ToLowerCopy(const std::wstring& s) {
    std::wstring out = s;
    for (wchar_t& ch : out) ch = static_cast<wchar_t>(std::towlower(ch));
    return out;
}

// Samsung One UI Dark palette
constexpr COLORREF kPanelBg = RGB(0x0D, 0x0E, 0x12);
constexpr COLORREF kCardBg = RGB(0x19, 0x1B, 0x22);
constexpr COLORREF kCardHover = RGB(0x22, 0x25, 0x2F);
constexpr COLORREF kMasterOnBg = RGB(0x16, 0x26, 0x42);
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

HFONT CreatePanelFluentFont(int px) {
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

std::wstring ReadEditText(HWND edit) {
    if (!edit) return {};
    int len = GetWindowTextLengthW(edit);
    if (len <= 0) return {};
    std::wstring buf(static_cast<size_t>(len), L'\0');
    GetWindowTextW(edit, buf.data(), len + 1);
    return buf;
}

std::wstring ShortHostPreview(const std::wstring& tpl) {
    std::wstring s = tpl;
    size_t pos = s.find(L"://");
    if (pos != std::wstring::npos) s = s.substr(pos + 3);
    if (s.size() > 34) s = s.substr(0, 34) + L"...";
    return s;
}

} // namespace

SettingsPanel::SettingsPanel(ActionCallback onAction, SearchEngineChangedCallback onSearchEngineChanged, DeleteEngineCallback onDeleteEngine, DismissCallback onDismiss)
    : m_onAction(std::move(onAction)),
      m_onSearchEngineChanged(std::move(onSearchEngineChanged)),
      m_onDeleteEngine(std::move(onDeleteEngine)),
      m_onDismiss(std::move(onDismiss)) {}

SettingsPanel::~SettingsPanel() {
    if (m_headerFont) DeleteObject(m_headerFont);
    if (m_sectionFont) DeleteObject(m_sectionFont);
    if (m_titleFont) DeleteObject(m_titleFont);
    if (m_subFont) DeleteObject(m_subFont);
    if (m_editFont) DeleteObject(m_editFont);
    if (m_smallIconFont) DeleteObject(m_smallIconFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_cardBrush) DeleteObject(m_cardBrush);
    if (m_cardHoverBrush) DeleteObject(m_cardHoverBrush);
    if (m_divBrush) DeleteObject(m_divBrush);
    if (m_editBrush) DeleteObject(m_editBrush);
    if (m_switchOnBrush) DeleteObject(m_switchOnBrush);
    if (m_switchOffBrush) DeleteObject(m_switchOffBrush);
    if (m_thumbBrush) DeleteObject(m_thumbBrush);
    if (m_hwnd) DestroyWindow(m_hwnd);
}

int SettingsPanel::Scale(int px) const {
    return MulDiv(px, static_cast<int>(m_dpi), 96);
}

void SettingsPanel::RebuildResources() {
    if (m_resDpi == m_dpi && m_headerFont) return;
    m_resDpi = m_dpi;

    if (m_headerFont) DeleteObject(m_headerFont);
    if (m_sectionFont) DeleteObject(m_sectionFont);
    if (m_titleFont) DeleteObject(m_titleFont);
    if (m_subFont) DeleteObject(m_subFont);
    if (m_editFont) DeleteObject(m_editFont);
    if (m_smallIconFont) DeleteObject(m_smallIconFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_cardBrush) DeleteObject(m_cardBrush);
    if (m_cardHoverBrush) DeleteObject(m_cardHoverBrush);
    if (m_divBrush) DeleteObject(m_divBrush);
    if (m_editBrush) DeleteObject(m_editBrush);
    if (m_switchOnBrush) DeleteObject(m_switchOnBrush);
    if (m_switchOffBrush) DeleteObject(m_switchOffBrush);
    if (m_thumbBrush) DeleteObject(m_thumbBrush);

    m_headerFont = CreateFontW(-Scale(17), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_sectionFont = CreateFontW(-Scale(11), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_titleFont = CreateFontW(-Scale(13), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_subFont = CreateFontW(-Scale(11), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_editFont = CreateFontW(-Scale(12), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_smallIconFont = CreatePanelFluentFont(Scale(11));

    m_bgBrush = CreateSolidBrush(kPanelBg);
    m_cardBrush = CreateSolidBrush(kCardBg);
    m_cardHoverBrush = CreateSolidBrush(kCardHover);
    m_divBrush = CreateSolidBrush(kDividerCol);
    m_editBrush = CreateSolidBrush(kEditBg);
    m_switchOnBrush = CreateSolidBrush(kOneUiBlue);
    m_switchOffBrush = CreateSolidBrush(kSwitchOff);
    m_thumbBrush = CreateSolidBrush(kThumbWhite);

    if (m_nameEdit && m_editFont) SendMessageW(m_nameEdit, WM_SETFONT, reinterpret_cast<WPARAM>(m_editFont), TRUE);
    if (m_urlEdit && m_editFont) SendMessageW(m_urlEdit, WM_SETFONT, reinterpret_cast<WPARAM>(m_editFont), TRUE);
    if (m_permSearchEdit && m_editFont) SendMessageW(m_permSearchEdit, WM_SETFONT, reinterpret_cast<WPARAM>(m_editFont), TRUE);
}

void SettingsPanel::ReloadEngines() {
    m_engines = LoadSearchEngines();
    m_activeEngineId = LoadActiveSearchEngineId();
    m_activeEngineName = L"Bing";
    m_activeIsCustom = false;
    m_activeCustomAcGoogle = false;
    for (const auto& e : m_engines) {
        if (e.id == m_activeEngineId) {
            m_activeEngineName = e.name;
            m_activeIsCustom = !e.isBuiltIn;
            m_activeCustomAcGoogle = (e.autocompleteSource == L"google");
            break;
        }
    }
}

void SettingsPanel::ReloadDynamicSearchData() {
    m_learnedSites = LoadLearnedSiteSearches();
    m_builtInSites = GetBuiltInSiteSearchList();
    m_ignoredSites = LoadIgnoredSiteSearchPromptHosts();
    m_disabledSites = LoadDisabledSiteSearchHosts();
}

bool SettingsPanel::Create(HINSTANCE hInstance, HWND owner) {
    m_owner = owner;
    m_dpi = GetDpiForWindow(owner);
    if (m_dpi == 0) m_dpi = 96;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DROPSHADOW;
    wc.lpfnWndProc = SettingsPanel::WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kSettingsPanelClass;
    RegisterClassExW(&wc);

    m_hwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW,
        kSettingsPanelClass,
        L"",
        WS_POPUP | WS_CLIPCHILDREN,
        0, 0, Scale(296), Scale(480),
        owner, nullptr, hInstance, this
    );
    if (!m_hwnd) return false;

    m_nameEdit = CreateWindowExW(
        0, L"EDIT", L"",
        WS_CHILD | ES_AUTOHSCROLL | ES_LEFT,
        0, 0, 100, 24,
        m_hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kNameEditId)), hInstance, nullptr
    );
    m_urlEdit = CreateWindowExW(
        0, L"EDIT", L"",
        WS_CHILD | ES_AUTOHSCROLL | ES_LEFT,
        0, 0, 100, 24,
        m_hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kUrlEditId)), hInstance, nullptr
    );
    m_permSearchEdit = CreateWindowExW(
        0, L"EDIT", L"",
        WS_CHILD | ES_AUTOHSCROLL | ES_LEFT,
        0, 0, 100, 24,
        m_hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kPermSearchEditId)), hInstance, nullptr
    );
    if (m_nameEdit) {
        SetWindowSubclass(m_nameEdit, SettingsPanel::ChildEditProc, 1, reinterpret_cast<DWORD_PTR>(this));
    }
    if (m_urlEdit) {
        SetWindowSubclass(m_urlEdit, SettingsPanel::ChildEditProc, 2, reinterpret_cast<DWORD_PTR>(this));
    }
    if (m_permSearchEdit) {
        SetWindowSubclass(m_permSearchEdit, SettingsPanel::ChildEditProc, 3, reinterpret_cast<DWORD_PTR>(this));
    }

    RebuildResources();
    ReloadEngines();
    return true;
}

void SettingsPanel::SetSearchEngineMode(bool enable) {
    m_searchEngineMode = enable;
    if (enable) {
        m_permissionsMode = false;
        m_dynamicSearchMode = false;
        if (m_permSearchEdit) ShowWindow(m_permSearchEdit, SW_HIDE);
    }
    m_engineScrollY = 0;
    m_engineStatus.clear();
    m_engineStatusError = false;
    m_hoveredEngineIdx = -1;
    m_hoveredEngineDelete = false;
    m_hoveredBack = false;
    m_hoveredAddBtn = false;
    if (enable) {
        ReloadEngines();
    } else {
        if (m_nameEdit) ShowWindow(m_nameEdit, SW_HIDE);
        if (m_urlEdit) ShowWindow(m_urlEdit, SW_HIDE);
        SetFocus(m_hwnd);
    }
    ComputeLayout();
    if (enable) {
        if (m_nameEdit) ShowWindow(m_nameEdit, SW_SHOW);
        if (m_urlEdit) ShowWindow(m_urlEdit, SW_SHOW);
    }
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void SettingsPanel::HandleAddCustomEngine() {
    std::wstring name = ReadEditText(m_nameEdit);
    std::wstring url = ReadEditText(m_urlEdit);
    std::wstring newId = AddCustomSearchEngine(name, url, m_newAutocompleteGoogle ? L"google" : L"bing");
    if (newId.empty()) {
        m_engineStatus = L"Enter a name and a valid URL (use %s for query)";
        m_engineStatusError = true;
        InvalidateRect(m_hwnd, nullptr, FALSE);
        return;
    }
    SaveActiveSearchEngineId(newId);
    ReloadEngines();
    if (m_nameEdit) SetWindowTextW(m_nameEdit, L"");
    if (m_urlEdit) SetWindowTextW(m_urlEdit, L"");
    m_engineStatus = L"Added & set as default search engine!";
    m_engineStatusError = false;
    if (m_onSearchEngineChanged) m_onSearchEngineChanged();
    ComputeLayout();
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void SettingsPanel::Reposition(int railWidthPx) {
    if (!m_hwnd || !m_owner) return;
    m_railWidth = railWidthPx;
    m_dpi = GetDpiForWindow(m_owner);
    if (m_dpi == 0) m_dpi = 96;
    RebuildResources();

    RECT client{};
    GetClientRect(m_owner, &client);
    int panelW = (std::min)(Scale(296), (std::max)(Scale(226), static_cast<int>(client.right - client.left) - railWidthPx - Scale(24)));
    int panelH = (std::max)(Scale(280), static_cast<int>(client.bottom - client.top));
    POINT topLeft{ m_rightSide ? ((client.right - client.left) - railWidthPx - 1 - panelW) : (railWidthPx + 1), 0 };
    ClientToScreen(m_owner, &topLeft);

    SetWindowPos(m_hwnd, HWND_TOP, topLeft.x, topLeft.y, panelW, panelH, SWP_NOACTIVATE);
    ComputeLayout();
}

void SettingsPanel::ComputeLayout() {
    RECT rc{};
    GetClientRect(m_hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    int pad = Scale(14);
    int rowH = Scale(46);

    int closeSz = Scale(28);
    m_closeRect = { w - pad - closeSz, Scale(12), w - pad, Scale(12) + closeSz };
    m_backRect = { Scale(10), Scale(12), Scale(10) + closeSz, Scale(12) + closeSz };

    if (m_searchEngineMode) {
        int addCardH = Scale(216);
        int addTop = (std::max)(Scale(112), h - addCardH - pad);
        m_addCardRect = { pad, addTop, w - pad, addTop + addCardH };

        int editPadX = pad + Scale(12);
        int editW = (w - pad) - editPadX - Scale(12);
        int boxH = Scale(34);
        int innerH = Scale(18);
        int innerPadX = Scale(10);
        int nameTop = addTop + Scale(32);
        int urlTop = nameTop + boxH + Scale(8);
        m_nameBoxRect = { editPadX, nameTop, editPadX + editW, nameTop + boxH };
        m_urlBoxRect = { editPadX, urlTop, editPadX + editW, urlTop + boxH };
        if (m_nameEdit) {
            MoveWindow(m_nameEdit, m_nameBoxRect.left + innerPadX, m_nameBoxRect.top + (boxH - innerH) / 2, (std::max)(Scale(40), editW - innerPadX * 2), innerH, TRUE);
        }
        if (m_urlEdit) {
            MoveWindow(m_urlEdit, m_urlBoxRect.left + innerPadX, m_urlBoxRect.top + (boxH - innerH) / 2, (std::max)(Scale(40), editW - innerPadX * 2), innerH, TRUE);
        }

        int acRowTop = urlTop + boxH + Scale(10);
        int pillGap = Scale(6);
        int pillW = (editW - Scale(82) - pillGap) / 2;
        int pillX = editPadX + Scale(82);
        m_newAcBingRect = { pillX, acRowTop, pillX + pillW, acRowTop + Scale(26) };
        m_newAcGoogleRect = { pillX + pillW + pillGap, acRowTop, editPadX + editW, acRowTop + Scale(26) };

        int btnTop = acRowTop + Scale(34);
        m_addBtnRect = { editPadX, btnTop, editPadX + editW, btnTop + Scale(34) };

        int listBottom = addTop - Scale(10);
        if (m_activeIsCustom) {
            int acCardH = Scale(62);
            int acCardTop = listBottom - acCardH;
            m_activeAcCardRect = { pad, acCardTop, w - pad, acCardTop + acCardH };
            int apTop = acCardTop + Scale(28);
            int apW = (editW - pillGap) / 2;
            m_activeAcBingRect = { editPadX, apTop, editPadX + apW, apTop + Scale(24) };
            m_activeAcGoogleRect = { editPadX + apW + pillGap, apTop, editPadX + editW, apTop + Scale(24) };
            listBottom = acCardTop - Scale(10);
        } else {
            m_activeAcCardRect = {};
            m_activeAcBingRect = {};
            m_activeAcGoogleRect = {};
        }

        int listTop = Scale(56);
        int itemH = Scale(48);
        int gap = Scale(8);
        int totalListH = static_cast<int>(m_engines.size()) * (itemH + gap);
        int availH = (std::max)(1, listBottom - listTop);
        m_engineMaxScrollY = (std::max)(0, totalListH - availH);
        m_engineScrollY = (std::min)(m_engineScrollY, m_engineMaxScrollY);

        m_engineRects.clear();
        int y = listTop - m_engineScrollY;
        for (const auto& e : m_engines) {
            EngineRowRect r;
            r.id = e.id;
            r.isBuiltIn = e.isBuiltIn;
            r.cardRect = { pad, y, w - pad, y + itemH };
            if (!e.isBuiltIn) {
                int delSz = Scale(26);
                r.deleteRect = { r.cardRect.right - Scale(10) - delSz, y + (itemH - delSz) / 2, r.cardRect.right - Scale(10), y + (itemH + delSz) / 2 };
            }
            m_engineRects.push_back(std::move(r));
            y += itemH + gap;
        }
        return;
    }

    if (m_permissionsMode) {
        m_backRect = { Scale(10), Scale(12), Scale(38), Scale(40) };
        int boxH = Scale(34);
        m_permSearchBoxRect = { pad, Scale(54), w - pad, Scale(54) + boxH };
        if (m_permSearchEdit) {
            int innerH = Scale(18);
            int leftIconW = Scale(30);
            int rightPadX = Scale(10);
            int editW = (m_permSearchBoxRect.right - m_permSearchBoxRect.left) - leftIconW - rightPadX;
            MoveWindow(
                m_permSearchEdit,
                m_permSearchBoxRect.left + leftIconW,
                m_permSearchBoxRect.top + (boxH - innerH) / 2,
                (std::max)(Scale(40), editW),
                innerH,
                TRUE
            );
        }

        std::vector<size_t> matched;
        matched.reserve(m_perms.size());
        for (size_t i = 0; i < m_perms.size(); ++i) {
            if (!m_permQuery.empty()) {
                const auto& p = m_perms[i];
                std::wstring hay = ToLowerCopy(p.hostLabel + L" " + p.origin + L" " + p.kindLabel + L" " + (p.allowed ? L"allowed" : L"blocked"));
                if (hay.find(m_permQuery) == std::wstring::npos) continue;
            }
            matched.push_back(i);
        }

        int listTop = Scale(98);
        int listBottom = h - Scale(14);
        int itemH = Scale(54);
        int gap = Scale(8);
        int totalH = static_cast<int>(matched.size()) * (itemH + gap);
        int availH = (std::max)(1, listBottom - listTop);
        m_permMaxScrollY = (std::max)(0, totalH - availH);
        m_permScrollY = (std::min)(m_permScrollY, m_permMaxScrollY);
        if (m_permScrollY < 0) m_permScrollY = 0;

        m_permRects.clear();
        int y = listTop - m_permScrollY;
        for (size_t idx : matched) {
            PermRowRect pr;
            pr.permIndex = idx;
            pr.cardRect = { pad, y, w - pad, y + itemH };
            int delSz = Scale(26);
            pr.resetRect = { pr.cardRect.right - Scale(10) - delSz, y + (itemH - delSz) / 2, pr.cardRect.right - Scale(10), y + (itemH + delSz) / 2 };
            int badgeW = Scale(62);
            int badgeH = Scale(24);
            pr.badgeRect = { pr.resetRect.left - Scale(6) - badgeW, y + (itemH - badgeH) / 2, pr.resetRect.left - Scale(6), y + (itemH + badgeH) / 2 };
            m_permRects.push_back(pr);
            y += itemH + gap;
        }
        return;
    }

    if (m_dynamicSearchMode) {
        m_backRect = { Scale(10), Scale(12), Scale(38), Scale(40) };
        int listTop = Scale(56);
        int y = listTop - m_dynScrollY;
        int masterH = Scale(78);
        m_dynMasterRect = { pad, y, w - pad, y + masterH };
        y += masterH + Scale(16);

        m_dynRects.clear();
        m_dynLearnedHdrRect = {};
        m_dynIgnoredHdrRect = {};
        m_dynBuiltInHdrRect = {};
        int itemH = Scale(48);
        int gap = Scale(8);
        int delSz = Scale(26);

        auto isDisabledHost = [&](const std::wstring& host) {
            return std::find(m_disabledSites.begin(), m_disabledSites.end(), host) != m_disabledSites.end();
        };

        if (!m_learnedSites.empty()) {
            m_dynLearnedHdrRect = { Scale(22), y, w - Scale(16), y + Scale(16) };
            y += Scale(20);
            for (const auto& s : m_learnedSites) {
                DynamicRowRect dr;
                dr.kind = 0;
                dr.host = s.host;
                dr.title = s.siteName.empty() ? s.host : s.siteName;
                dr.subtitle = ShortHostPreview(s.urlTemplate);
                dr.enabled = !isDisabledHost(s.host);
                dr.cardRect = { pad, y, w - pad, y + itemH };
                dr.deleteRect = { dr.cardRect.right - Scale(10) - delSz, y + (itemH - delSz) / 2, dr.cardRect.right - Scale(10), y + (itemH + delSz) / 2 };
                m_dynRects.push_back(std::move(dr));
                y += itemH + gap;
            }
            y += Scale(8);
        }

        if (!m_ignoredSites.empty()) {
            m_dynIgnoredHdrRect = { Scale(22), y, w - Scale(16), y + Scale(16) };
            y += Scale(20);
            for (const auto& host : m_ignoredSites) {
                DynamicRowRect dr;
                dr.kind = 1;
                dr.host = host;
                dr.title = host;
                dr.subtitle = L"Prompt muted (tap trash to ask again)";
                dr.enabled = false;
                dr.cardRect = { pad, y, w - pad, y + itemH };
                dr.deleteRect = { dr.cardRect.right - Scale(10) - delSz, y + (itemH - delSz) / 2, dr.cardRect.right - Scale(10), y + (itemH + delSz) / 2 };
                m_dynRects.push_back(std::move(dr));
                y += itemH + gap;
            }
            y += Scale(8);
        }

        if (!m_builtInSites.empty()) {
            m_dynBuiltInHdrRect = { Scale(22), y, w - Scale(16), y + Scale(16) };
            y += Scale(20);
            for (const auto& b : m_builtInSites) {
                DynamicRowRect dr;
                dr.kind = 2;
                dr.host = b.host;
                dr.title = b.siteName;
                dr.subtitle = b.host;
                dr.enabled = !isDisabledHost(b.host);
                dr.cardRect = { pad, y, w - pad, y + itemH };
                m_dynRects.push_back(std::move(dr));
                y += itemH + gap;
            }
        }

        int totalBottom = (y + m_dynScrollY) + Scale(20);
        m_dynMaxScrollY = (std::max)(0, totalBottom - h);
        if (m_dynScrollY > m_dynMaxScrollY) {
            int dy = m_dynScrollY - m_dynMaxScrollY;
            m_dynScrollY = m_dynMaxScrollY;
            OffsetRect(&m_dynMasterRect, 0, dy);
            if (!IsRectEmpty(&m_dynLearnedHdrRect)) OffsetRect(&m_dynLearnedHdrRect, 0, dy);
            if (!IsRectEmpty(&m_dynIgnoredHdrRect)) OffsetRect(&m_dynIgnoredHdrRect, 0, dy);
            if (!IsRectEmpty(&m_dynBuiltInHdrRect)) OffsetRect(&m_dynBuiltInHdrRect, 0, dy);
            for (auto& dr : m_dynRects) {
                OffsetRect(&dr.cardRect, 0, dy);
                if (!IsRectEmpty(&dr.deleteRect)) OffsetRect(&dr.deleteRect, 0, dy);
            }
        }
        return;
    }

    int contentTop = Scale(66);
    int curY = contentTop - m_scrollY;
    m_rows.clear();
    m_groups.clear();

    // Measure wrapped title + subtitle height dynamically so long titles/descriptions never clip or truncate
    auto measureRowLayout = [&](const std::wstring& title, const std::wstring& sub, bool isSwitch, int& outTitleH) -> int {
        int rightPad = isSwitch ? Scale(62) : Scale(34);
        int textW = (std::max)(Scale(80), (w - pad * 2) - Scale(16) - rightPad);
        int titleH = Scale(18);
        int subH = Scale(16);
        if (m_hwnd) {
            HDC hdc = GetDC(m_hwnd);
            if (hdc) {
                if (m_titleFont && !title.empty()) {
                    HGDIOBJ oldF = SelectObject(hdc, m_titleFont);
                    RECT calc{ 0, 0, textW, 0 };
                    DrawTextW(hdc, title.c_str(), -1, &calc, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_CALCRECT | DT_NOPREFIX);
                    SelectObject(hdc, oldF);
                    if (calc.bottom > titleH) titleH = calc.bottom;
                }
                if (m_subFont && !sub.empty()) {
                    HGDIOBJ oldF = SelectObject(hdc, m_subFont);
                    RECT calc{ 0, 0, textW, 0 };
                    DrawTextW(hdc, sub.c_str(), -1, &calc, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_CALCRECT | DT_NOPREFIX);
                    SelectObject(hdc, oldF);
                    if (calc.bottom > subH) subH = calc.bottom;
                }
                ReleaseDC(m_hwnd, hdc);
            }
        }
        outTitleH = titleH;
        return (std::max)(rowH, Scale(8) + titleH + Scale(2) + subH + Scale(8));
    };

    auto pushRow = [&](int groupIdx, SettingsItemId id, std::wstring title, std::wstring sub, bool accent, bool isSwitch, bool isFirst, bool isLast) {
        int tH = Scale(18);
        int hRow = measureRowLayout(title, sub, isSwitch, tH);
        m_rows.push_back({ id, std::move(title), std::move(sub), accent, groupIdx, isFirst, isLast, { pad, curY, w - pad, curY + hRow }, tH });
        curY += hRow;
    };

    auto beginGroup = [&](std::wstring groupTitle) -> int {
        if (!m_groups.empty()) curY += Scale(24);
        int idx = static_cast<int>(m_groups.size());
        m_groups.push_back({ std::move(groupTitle), { pad, curY, w - pad, curY } });
        return idx;
    };
    auto endGroup = [&](int idx) {
        m_groups[static_cast<size_t>(idx)].rect.bottom = curY;
    };

    std::wstring adaptiveSub;
    if (!m_adaptiveSiteSearchEnabled) {
        adaptiveSub = L"Off (always uses default search engine)";
    } else if (!m_learnedSites.empty() || !m_ignoredSites.empty() || !m_disabledSites.empty()) {
        adaptiveSub = L"On  \u2022  ";
        bool sep = false;
        if (!m_learnedSites.empty()) {
            adaptiveSub += std::to_wstring(m_learnedSites.size()) + L" learned";
            sep = true;
        }
        if (!m_disabledSites.empty()) {
            if (sep) adaptiveSub += L", ";
            adaptiveSub += std::to_wstring(m_disabledSites.size()) + L" off";
            sep = true;
        }
        if (!m_ignoredSites.empty()) {
            if (sep) adaptiveSub += L", ";
            adaptiveSub += std::to_wstring(m_ignoredSites.size()) + L" muted";
        }
    } else {
        adaptiveSub = L"On  \u2022  Manage per-site search rules";
    }
    std::wstring alwaysFocusSub = L"Do not broadcast to the website that this window is out of focus or minimized.";
    std::wstring referralSub = L"Consider signing up to Microsoft with our Rewards referral. This allows us to have rewards when you search as well. This is not a requirement.";

    // Group 0: Search & Spotlight
    int g0 = beginGroup(L"Search & Spotlight");
    pushRow(g0, SettingsItemId::OpenSearchEngines, L"Search engine", m_activeEngineName, true, false, true, false);
    pushRow(g0, SettingsItemId::OpenDynamicSearch, L"Dynamic searching", adaptiveSub, m_adaptiveSiteSearchEnabled, false, false, false);
    pushRow(g0, SettingsItemId::ToggleGlobalSpotlight, L"Allow Ctrl+Space trigger globally", m_globalSpotlightEnabled ? L"Summon Spotlight anywhere on Windows" : L"Off (only inside browser windows)", m_globalSpotlightEnabled, true, false, true);
    endGroup(g0);

    // Group 1: Appearance & Behavior
    int g1 = beginGroup(L"Appearance & Behavior");
    pushRow(g1, SettingsItemId::ToggleSidebarSide, L"Sidebar position", m_sidebarOnRight ? L"Right side" : L"Left side", true, false, true, false);
    pushRow(g1, SettingsItemId::ToggleAlwaysFocus, L"Make site always in focus", alwaysFocusSub, m_alwaysFocusEnabled, true, false, false);
    pushRow(g1, SettingsItemId::NewWindow, L"New window", L"Open a separate browser window (Ctrl+N)", false, false, false, true);
    endGroup(g1);

    // Group 2: Browser Identity
    int g2 = beginGroup(L"Browser Identity");
    pushRow(g2, SettingsItemId::ToggleMobileSite, L"Mobile site", m_mobileSiteMode ? L"Requesting mobile pages" : L"Requesting desktop pages", m_mobileSiteMode, true, true, false);
    pushRow(g2, SettingsItemId::CycleDeviceUa, L"Change user agent", m_deviceName, true, false, false, false);
    pushRow(g2, SettingsItemId::CycleBrowserAs, L"Broadcast browser as", m_browserName, true, false, false, true);
    endGroup(g2);

    // Group 3: Privacy & Control
    int g3 = beginGroup(L"Privacy & Control");
    pushRow(g3, SettingsItemId::OpenSitePermissions, L"Site permissions", L"Manage saved Allow / Block choices", false, false, true, false);
    pushRow(g3, SettingsItemId::SetDefaultBrowser, L"Default browser", L"Set Nanami as your Windows default", false, false, false, false);
    pushRow(g3, SettingsItemId::ToggleAgentBridge, L"Allow Antigravity control", m_agentBridgeEnabled ? L"Ready: just ask Antigravity in chat" : L"Turned off", m_agentBridgeEnabled, true, false, true);
    endGroup(g3);

    // Group 4: Updates & Support
    int g4 = beginGroup(L"Updates & Support");
    pushRow(g4, SettingsItemId::CheckUpdates, L"Check for updates", L"Install latest stable release", false, false, true, false);
    pushRow(g4, SettingsItemId::InstallRotator, L"Install latest rotator", L"Install latest testing build", true, false, false, false);
    pushRow(g4, SettingsItemId::OpenMicrosoftReferral, L"Our Microsoft Referral", referralSub, false, false, false, true);
    endGroup(g4);

    int lastBottom = m_groups.empty() ? contentTop : m_groups.back().rect.bottom;
    int contentBottom = (lastBottom + m_scrollY) + Scale(44);
    m_maxScrollY = (std::max)(0, contentBottom - h);
    if (m_scrollY > m_maxScrollY) {
        int dy = m_scrollY - m_maxScrollY;
        m_scrollY = m_maxScrollY;
        for (auto& g : m_groups) OffsetRect(&g.rect, 0, dy);
        for (auto& r : m_rows) OffsetRect(&r.rect, 0, dy);
    }
}

void SettingsPanel::Show(int railWidthPx, const std::wstring& deviceName, const std::wstring& browserName, bool mobileSiteMode, bool agentBridgeEnabled, bool sidebarOnRight, bool alwaysFocusEnabled, bool globalSpotlightEnabled, bool adaptiveSiteSearchEnabled, const std::wstring& buildLabel) {
    if (!m_hwnd) return;
    if (IsWindowVisible(m_hwnd)) {
        Hide();
        return;
    }
    m_deviceName = deviceName;
    m_browserName = browserName;
    m_mobileSiteMode = mobileSiteMode;
    m_agentBridgeEnabled = agentBridgeEnabled;
    m_sidebarOnRight = sidebarOnRight;
    m_alwaysFocusEnabled = alwaysFocusEnabled;
    m_globalSpotlightEnabled = globalSpotlightEnabled;
    m_adaptiveSiteSearchEnabled = adaptiveSiteSearchEnabled;
    m_rightSide = sidebarOnRight;
    m_buildLabel = buildLabel;
    m_searchEngineMode = false;
    m_permissionsMode = false;
    m_dynamicSearchMode = false;
    m_scrollY = 0;
    m_engineScrollY = 0;
    m_permScrollY = 0;
    m_dynScrollY = 0;
    m_engineStatus.clear();
    if (m_nameEdit) ShowWindow(m_nameEdit, SW_HIDE);
    if (m_urlEdit) ShowWindow(m_urlEdit, SW_HIDE);
    if (m_permSearchEdit) ShowWindow(m_permSearchEdit, SW_HIDE);
    ReloadEngines();
    ReloadDynamicSearchData();
    m_isHiding = false;
    m_hovered = SettingsItemId::None;
    Reposition(railWidthPx);

    ResetOneUiTogglesForWindow(m_hwnd);
    AnimateWindow(m_hwnd, 110, AW_SLIDE | (m_rightSide ? AW_HOR_NEGATIVE : AW_HOR_POSITIVE));
    if (!IsWindowVisible(m_hwnd)) ShowWindow(m_hwnd, SW_SHOW);
    SetForegroundWindow(m_hwnd);
    SetFocus(m_hwnd);
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void SettingsPanel::UpdateState(const std::wstring& deviceName, const std::wstring& browserName, bool mobileSiteMode, bool agentBridgeEnabled, bool sidebarOnRight, bool alwaysFocusEnabled, bool globalSpotlightEnabled, bool adaptiveSiteSearchEnabled) {
    m_deviceName = deviceName;
    m_browserName = browserName;
    m_mobileSiteMode = mobileSiteMode;
    m_agentBridgeEnabled = agentBridgeEnabled;
    m_sidebarOnRight = sidebarOnRight;
    m_alwaysFocusEnabled = alwaysFocusEnabled;
    m_globalSpotlightEnabled = globalSpotlightEnabled;
    m_adaptiveSiteSearchEnabled = adaptiveSiteSearchEnabled;
    m_rightSide = sidebarOnRight;
    ReloadEngines();
    ReloadDynamicSearchData();
    if (IsVisible()) {
        Reposition(m_railWidth);
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }
}

void SettingsPanel::Hide() {
    if (!m_hwnd || !IsWindowVisible(m_hwnd) || m_isHiding) return;
    m_isHiding = true;
    m_lastHideTick = GetTickCount64();
    if (m_nameEdit) ShowWindow(m_nameEdit, SW_HIDE);
    if (m_urlEdit) ShowWindow(m_urlEdit, SW_HIDE);
    if (m_permSearchEdit) ShowWindow(m_permSearchEdit, SW_HIDE);
    AnimateWindow(m_hwnd, 95, AW_HIDE | AW_SLIDE | (m_rightSide ? AW_HOR_POSITIVE : AW_HOR_NEGATIVE));
    if (IsWindowVisible(m_hwnd)) ShowWindow(m_hwnd, SW_HIDE);
    m_lastHideTick = GetTickCount64();
    if (m_onDismiss) m_onDismiss();
    m_isHiding = false;
}

bool SettingsPanel::IsVisible() const {
    return m_hwnd && IsWindowVisible(m_hwnd);
}

SettingsItemId SettingsPanel::HitTest(int x, int y) const {
    if (x >= m_closeRect.left && x <= m_closeRect.right && y >= m_closeRect.top && y <= m_closeRect.bottom) {
        return SettingsItemId::Close;
    }
    if (y < Scale(50)) return SettingsItemId::None;
    for (const auto& row : m_rows) {
        if (x >= row.rect.left && x <= row.rect.right && y >= row.rect.top && y <= row.rect.bottom) {
            return row.id;
        }
    }
    return SettingsItemId::None;
}

void SettingsPanel::PaintMainSettings(HDC hdc, int w, int h) {
    // Clip scrollable body under the sticky header
    int headerH = Scale(50);
    int saved = SaveDC(hdc);
    IntersectClipRect(hdc, 0, headerH, w, h);

    float cardR = static_cast<float>(Scale(16));
    for (const auto& grp : m_groups) {
        SelectObject(hdc, m_sectionFont);
        SetTextColor(hdc, kTextMuted);
        RECT secRc{ Scale(22), grp.rect.top - Scale(18), w - Scale(16), grp.rect.top - Scale(3) };
        DrawTextW(hdc, grp.title.c_str(), -1, &secRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        FillSmoothRoundRect(hdc, grp.rect, cardR, kCardBg);
    }

    for (const auto& row : m_rows) {
        bool hov = (m_hovered == row.id);
        if (hov) {
            if (!row.isFirstInGroup && !row.isLastInGroup) {
                FillRect(hdc, &row.rect, m_cardHoverBrush);
            } else {
                FillSmoothRoundRect(hdc, row.rect, cardR, kCardHover);
                if (row.isFirstInGroup) {
                    RECT sq{ row.rect.left, row.rect.bottom - Scale(10), row.rect.right, row.rect.bottom };
                    FillRect(hdc, &sq, m_cardHoverBrush);
                } else if (row.isLastInGroup) {
                    RECT sq{ row.rect.left, row.rect.top, row.rect.right, row.rect.top + Scale(10) };
                    FillRect(hdc, &sq, m_cardHoverBrush);
                }
            }
        }

        if (!row.isFirstInGroup) {
            RECT div{ row.rect.left + Scale(16), row.rect.top, row.rect.right - Scale(16), row.rect.top + 1 };
            FillRect(hdc, &div, m_divBrush);
        }

        bool isSwitch = (row.id == SettingsItemId::ToggleAgentBridge || row.id == SettingsItemId::ToggleMobileSite || row.id == SettingsItemId::ToggleAlwaysFocus || row.id == SettingsItemId::ToggleGlobalSpotlight || row.id == SettingsItemId::ToggleAdaptiveSiteSearch);
        int rightPad = isSwitch ? Scale(62) : Scale(34);
        int tH = (row.titleH > 0) ? row.titleH : Scale(18);
        RECT rTitle{ row.rect.left + Scale(16), row.rect.top + Scale(8), row.rect.right - rightPad, row.rect.top + Scale(8) + tH };
        SelectObject(hdc, m_titleFont);
        SetTextColor(hdc, kTextPrimary);
        DrawTextW(hdc, row.title.c_str(), -1, &rTitle, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX);

        RECT rSub{ row.rect.left + Scale(16), rTitle.bottom + Scale(2), row.rect.right - rightPad, row.rect.bottom - Scale(6) };
        SelectObject(hdc, m_subFont);
        SetTextColor(hdc, row.accentSubtitle ? kOneUiBlue : kTextMuted);
        DrawTextW(hdc, row.subtitle.c_str(), -1, &rSub, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX);

        if (isSwitch) {
            bool onState = false;
            if (row.id == SettingsItemId::ToggleMobileSite) onState = m_mobileSiteMode;
            else if (row.id == SettingsItemId::ToggleAlwaysFocus) onState = m_alwaysFocusEnabled;
            else if (row.id == SettingsItemId::ToggleGlobalSpotlight) onState = m_globalSpotlightEnabled;
            else if (row.id == SettingsItemId::ToggleAdaptiveSiteSearch) onState = m_adaptiveSiteSearchEnabled;
            else onState = m_agentBridgeEnabled;
            int swW = Scale(38);
            int swH = Scale(22);
            int swX = row.rect.right - Scale(14) - swW;
            int swY = row.rect.top + ((row.rect.bottom - row.rect.top) - swH) / 2;
            DrawOneUiToggleAnimated(m_hwnd, hdc, static_cast<uint64_t>(row.id), { swX, swY, swX + swW, swY + swH }, onState, kOneUiBlue, kSwitchOff, kThumbWhite, Scale(3));
        } else {
            RECT chevRc{ row.rect.right - Scale(28), row.rect.top, row.rect.right - Scale(10), row.rect.bottom };
            SelectObject(hdc, m_smallIconFont);
            SetTextColor(hdc, hov ? kTextPrimary : kTextMuted);
            DrawTextW(hdc, L"\uE76C", 1, &chevRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
    }

    // Subtle installed build footer at the bottom of Settings
    std::wstring verFooter = L"Nanami Browser  \u2022  " + m_buildLabel + L" (" + std::to_wstring(NANAMI_BUILD_CODE) + L")";
    SelectObject(hdc, m_subFont);
    SetTextColor(hdc, kTextMuted);
    int lastGrpBot = m_groups.empty() ? Scale(66) : static_cast<int>(m_groups.back().rect.bottom);
    int footY = (std::max)(lastGrpBot + Scale(12), h - Scale(34));
    RECT footRc{ Scale(14), footY, w - Scale(14), footY + Scale(22) };
    DrawTextW(hdc, verFooter.c_str(), -1, &footRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    RestoreDC(hdc, saved);

    // Sticky header bar
    RECT hdrBg = m_rightSide ? RECT{ 1, 0, w, headerH } : RECT{ 0, 0, w - 1, headerH };
    FillRect(hdc, &hdrBg, m_bgBrush);
    SelectObject(hdc, m_headerFont);
    SetTextColor(hdc, kTextPrimary);
    RECT titleRc{ Scale(16), Scale(12), w - Scale(52), Scale(42) };
    DrawTextW(hdc, L"Settings", -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    if (m_hovered == SettingsItemId::Close) {
        FillSmoothRoundRect(hdc, m_closeRect, static_cast<float>(Scale(8)), kCardHover);
    }
    SelectObject(hdc, m_smallIconFont);
    SetTextColor(hdc, m_hovered == SettingsItemId::Close ? kTextPrimary : kTextMuted);
    DrawTextW(hdc, L"\uE711", 1, &m_closeRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

void SettingsPanel::PaintSearchEngines(HDC hdc, int w, int h) {
    int listTop = Scale(52);
    int listBottom = m_activeIsCustom ? (m_activeAcCardRect.top - Scale(6)) : (m_addCardRect.top - Scale(8));

    // Scrollable engine cards
    int saved = SaveDC(hdc);
    IntersectClipRect(hdc, 0, listTop, w, listBottom);
    float cardR = static_cast<float>(Scale(14));
    for (size_t i = 0; i < m_engines.size() && i < m_engineRects.size(); ++i) {
        const auto& eng = m_engines[i];
        const auto& rr = m_engineRects[i];
        bool active = (eng.id == m_activeEngineId);
        bool hov = (m_hoveredEngineIdx == static_cast<int>(i));

        COLORREF bg = active ? kMasterOnBg : (hov ? kCardHover : kCardBg);
        FillSmoothRoundRect(hdc, rr.cardRect, cardR, bg);

        int rightPad = eng.isBuiltIn ? Scale(38) : Scale(66);
        RECT nameRc{ rr.cardRect.left + Scale(14), rr.cardRect.top + Scale(7), rr.cardRect.right - rightPad, rr.cardRect.top + Scale(25) };
        SelectObject(hdc, m_titleFont);
        SetTextColor(hdc, active ? kOneUiBlue : kTextPrimary);
        DrawTextW(hdc, eng.name.c_str(), -1, &nameRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

        std::wstring sub = ShortHostPreview(eng.urlTemplate);
        if (!eng.isBuiltIn) {
            sub += (eng.autocompleteSource == L"google") ? L"  •  Google suggest" : L"  •  Bing suggest";
        }
        RECT subRc{ rr.cardRect.left + Scale(14), rr.cardRect.top + Scale(25), rr.cardRect.right - rightPad, rr.cardRect.bottom - Scale(6) };
        SelectObject(hdc, m_subFont);
        SetTextColor(hdc, kTextMuted);
        DrawTextW(hdc, sub.c_str(), -1, &subRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

        if (active) {
            int chkRight = eng.isBuiltIn ? (rr.cardRect.right - Scale(12)) : (rr.deleteRect.left - Scale(6));
            RECT chkRc{ chkRight - Scale(22), rr.cardRect.top, chkRight, rr.cardRect.bottom };
            SelectObject(hdc, m_smallIconFont);
            SetTextColor(hdc, kOneUiBlue);
            DrawTextW(hdc, L"\uE73E", 1, &chkRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }

        if (!eng.isBuiltIn) {
            if (hov && m_hoveredEngineDelete) {
                FillSmoothRoundRect(hdc, rr.deleteRect, static_cast<float>(Scale(7)), kCardHover);
            }
            SelectObject(hdc, m_smallIconFont);
            SetTextColor(hdc, (hov && m_hoveredEngineDelete) ? kDangerCol : kTextMuted);
            RECT delRc = rr.deleteRect;
            DrawTextW(hdc, L"\uE74D", 1, &delRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
    }
    RestoreDC(hdc, saved);

    // Sticky header with Back arrow
    RECT hdrBg = m_rightSide ? RECT{ 1, 0, w, listTop } : RECT{ 0, 0, w - 1, listTop };
    FillRect(hdc, &hdrBg, m_bgBrush);
    if (m_hoveredBack) {
        FillSmoothRoundRect(hdc, m_backRect, static_cast<float>(Scale(8)), kCardHover);
    }
    SelectObject(hdc, m_smallIconFont);
    SetTextColor(hdc, m_hoveredBack ? kTextPrimary : kTextMuted);
    DrawTextW(hdc, L"\uE72B", 1, &m_backRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, m_headerFont);
    SetTextColor(hdc, kTextPrimary);
    RECT titleRc{ m_backRect.right + Scale(6), Scale(12), w - Scale(52), Scale(42) };
    DrawTextW(hdc, L"Search engine", -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    if (m_hovered == SettingsItemId::Close) {
        FillSmoothRoundRect(hdc, m_closeRect, static_cast<float>(Scale(8)), kCardHover);
    }
    SelectObject(hdc, m_smallIconFont);
    SetTextColor(hdc, m_hovered == SettingsItemId::Close ? kTextPrimary : kTextMuted);
    DrawTextW(hdc, L"\uE711", 1, &m_closeRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    auto drawChoicePill = [&](const RECT& pr, const wchar_t* label, bool selected, bool hovered) {
        COLORREF pbg = selected ? kMasterOnBg : (hovered ? kCardHover : kEditBg);
        FillSmoothRoundRect(hdc, pr, static_cast<float>(Scale(8)), pbg);
        SelectObject(hdc, m_subFont);
        SetTextColor(hdc, selected ? kOneUiBlue : kTextPrimary);
        DrawTextW(hdc, label, -1, const_cast<RECT*>(&pr), DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    };

    // Active custom engine Autocomplete source selector
    if (m_activeIsCustom) {
        FillSmoothRoundRect(hdc, m_activeAcCardRect, static_cast<float>(Scale(14)), kCardBg);
        SelectObject(hdc, m_sectionFont);
        SetTextColor(hdc, kTextMuted);
        RECT acTitle{ m_activeAcCardRect.left + Scale(12), m_activeAcCardRect.top + Scale(6), m_activeAcCardRect.right - Scale(12), m_activeAcCardRect.top + Scale(24) };
        std::wstring acLbl = L"Autocomplete for " + m_activeEngineName;
        DrawTextW(hdc, acLbl.c_str(), -1, &acTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        drawChoicePill(m_activeAcBingRect, L"Bing", !m_activeCustomAcGoogle, m_hoveredAcPill == 3);
        drawChoicePill(m_activeAcGoogleRect, L"Google", m_activeCustomAcGoogle, m_hoveredAcPill == 4);
    }

    // Add Custom Search Engine card pinned at bottom
    FillSmoothRoundRect(hdc, m_addCardRect, static_cast<float>(Scale(16)), kCardBg);
    SelectObject(hdc, m_sectionFont);
    SetTextColor(hdc, kTextPrimary);
    RECT addTitle{ m_addCardRect.left + Scale(12), m_addCardRect.top + Scale(10), m_addCardRect.right - Scale(12), m_addCardRect.top + Scale(26) };
    DrawTextW(hdc, L"Add custom engine", -1, &addTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    // Polished rounded One UI input pill frames around Name and URL text boxes
    auto drawInputPill = [&](const RECT& box, HWND editHwnd) {
        bool focused = (editHwnd && GetFocus() == editHwnd);
        RECT borderRc{ box.left - 1, box.top - 1, box.right + 1, box.bottom + 1 };
        FillSmoothRoundRect(hdc, borderRc, static_cast<float>(Scale(11)), focused ? kOneUiBlue : kDividerCol);
        FillSmoothRoundRect(hdc, box, static_cast<float>(Scale(10)), kEditBg);
    };
    drawInputPill(m_nameBoxRect, m_nameEdit);
    drawInputPill(m_urlBoxRect, m_urlEdit);

    SelectObject(hdc, m_subFont);
    SetTextColor(hdc, kTextMuted);
    RECT acRowLbl{ m_addCardRect.left + Scale(12), m_newAcBingRect.top, m_newAcBingRect.left - Scale(4), m_newAcBingRect.bottom };
    DrawTextW(hdc, L"Autocomplete", -1, &acRowLbl, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    drawChoicePill(m_newAcBingRect, L"Bing", !m_newAutocompleteGoogle, m_hoveredAcPill == 1);
    drawChoicePill(m_newAcGoogleRect, L"Google", m_newAutocompleteGoogle, m_hoveredAcPill == 2);

    // Add & use button
    FillSmoothRoundRect(hdc, m_addBtnRect, static_cast<float>(Scale(10)), m_hoveredAddBtn ? kOneUiBlueHover : kOneUiBlue);
    SelectObject(hdc, m_titleFont);
    SetTextColor(hdc, kThumbWhite);
    DrawTextW(hdc, L"+ Add & use", -1, &m_addBtnRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    if (!m_engineStatus.empty()) {
        SelectObject(hdc, m_subFont);
        SetTextColor(hdc, m_engineStatusError ? kDangerCol : kSuccessCol);
        RECT stRc{ m_addCardRect.left + Scale(12), m_addBtnRect.bottom + Scale(4), m_addCardRect.right - Scale(12), m_addCardRect.bottom - Scale(4) };
        DrawTextW(hdc, m_engineStatus.c_str(), -1, &stRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    }
}

void SettingsPanel::SetPermissionsMode(bool enable) {
    m_permissionsMode = enable;
    if (enable) {
        m_searchEngineMode = false;
        m_dynamicSearchMode = false;
        if (m_nameEdit) ShowWindow(m_nameEdit, SW_HIDE);
        if (m_urlEdit) ShowWindow(m_urlEdit, SW_HIDE);
        m_permScrollY = 0;
        m_permQuery.clear();
        if (m_permSearchEdit) SetWindowTextW(m_permSearchEdit, L"");
    } else {
        if (m_permSearchEdit) ShowWindow(m_permSearchEdit, SW_HIDE);
        SetFocus(m_hwnd);
    }
    m_hoveredPermIdx = -1;
    m_hoveredPermReset = false;
    m_hoveredBack = false;
    ComputeLayout();
    if (enable && m_permSearchEdit) {
        ShowWindow(m_permSearchEdit, SW_SHOW);
        SetFocus(m_permSearchEdit);
    }
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void SettingsPanel::SetDynamicSearchMode(bool enable) {
    m_dynamicSearchMode = enable;
    if (enable) {
        m_searchEngineMode = false;
        m_permissionsMode = false;
        if (m_nameEdit) ShowWindow(m_nameEdit, SW_HIDE);
        if (m_urlEdit) ShowWindow(m_urlEdit, SW_HIDE);
        if (m_permSearchEdit) ShowWindow(m_permSearchEdit, SW_HIDE);
        m_dynScrollY = 0;
        ReloadDynamicSearchData();
    } else {
        ReloadDynamicSearchData();
        SetFocus(m_hwnd);
    }
    m_hoveredDynMaster = false;
    m_hoveredDynIdx = -1;
    m_hoveredDynDelete = false;
    m_hoveredBack = false;
    ResetOneUiTogglesForWindow(m_hwnd);
    ComputeLayout();
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void SettingsPanel::UpdateSitePermissions(std::vector<SitePermissionEntry> perms) {
    m_perms = std::move(perms);
    ComputeLayout();
    if (IsVisible()) {
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }
}

void SettingsPanel::PaintSitePermissions(HDC hdc, int w, int h) {
    int listTop = Scale(96);
    int listBottom = h - Scale(12);

    int saved = SaveDC(hdc);
    IntersectClipRect(hdc, 0, listTop, w, listBottom);
    if (m_perms.empty()) {
        SelectObject(hdc, m_titleFont);
        SetTextColor(hdc, kTextPrimary);
        RECT et{ Scale(20), listTop + Scale(36), w - Scale(20), listTop + Scale(60) };
        DrawTextW(hdc, L"No saved permissions", -1, &et, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        SelectObject(hdc, m_subFont);
        SetTextColor(hdc, kTextMuted);
        RECT es{ Scale(24), et.bottom + Scale(6), w - Scale(24), et.bottom + Scale(84) };
        DrawTextW(hdc, L"Permissions you Allow or Block on websites (location, camera, mic, notifications, etc.) will appear here.", -1, &es, DT_CENTER | DT_TOP | DT_WORDBREAK | DT_NOPREFIX);
    } else if (m_permRects.empty()) {
        SelectObject(hdc, m_titleFont);
        SetTextColor(hdc, kTextPrimary);
        RECT et{ Scale(20), listTop + Scale(36), w - Scale(20), listTop + Scale(60) };
        DrawTextW(hdc, L"No matching permissions", -1, &et, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        SelectObject(hdc, m_subFont);
        SetTextColor(hdc, kTextMuted);
        RECT es{ Scale(24), et.bottom + Scale(6), w - Scale(24), et.bottom + Scale(54) };
        DrawTextW(hdc, L"Try a different site or permission name.", -1, &es, DT_CENTER | DT_TOP | DT_WORDBREAK | DT_NOPREFIX);
    } else {
        float cardR = static_cast<float>(Scale(14));
        for (size_t i = 0; i < m_permRects.size(); ++i) {
            const auto& pr = m_permRects[i];
            if (pr.permIndex >= m_perms.size()) continue;
            const auto& p = m_perms[pr.permIndex];
            if (pr.cardRect.bottom < listTop || pr.cardRect.top > listBottom) continue;

            bool hov = (m_hoveredPermIdx == static_cast<int>(i));
            FillSmoothRoundRect(hdc, pr.cardRect, cardR, hov ? kCardHover : kCardBg);

            int textRight = pr.badgeRect.left - Scale(8);
            RECT hostRc{ pr.cardRect.left + Scale(14), pr.cardRect.top + Scale(8), textRight, pr.cardRect.top + Scale(27) };
            SelectObject(hdc, m_titleFont);
            SetTextColor(hdc, kTextPrimary);
            std::wstring hostDisp = p.hostLabel.empty() ? p.origin : p.hostLabel;
            DrawTextW(hdc, hostDisp.c_str(), -1, &hostRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

            RECT kindRc{ pr.cardRect.left + Scale(14), pr.cardRect.top + Scale(28), textRight, pr.cardRect.bottom - Scale(6) };
            SelectObject(hdc, m_subFont);
            SetTextColor(hdc, kTextMuted);
            DrawTextW(hdc, p.kindLabel.c_str(), -1, &kindRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

            // Allow / Block status pill (click row or pill to toggle)
            COLORREF pillBg = p.allowed ? RGB(0x15, 0x30, 0x25) : RGB(0x36, 0x1A, 0x1E);
            COLORREF pillFg = p.allowed ? kSuccessCol : kDangerCol;
            FillSmoothRoundRect(hdc, pr.badgeRect, static_cast<float>(Scale(8)), pillBg);
            SelectObject(hdc, m_subFont);
            SetTextColor(hdc, pillFg);
            RECT bRc = pr.badgeRect;
            DrawTextW(hdc, p.allowed ? L"Allowed" : L"Blocked", -1, &bRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

            // Trash / Reset to Ask icon
            if (hov && m_hoveredPermReset) {
                FillSmoothRoundRect(hdc, pr.resetRect, static_cast<float>(Scale(7)), kDividerCol);
            }
            SelectObject(hdc, m_smallIconFont);
            SetTextColor(hdc, (hov && m_hoveredPermReset) ? kDangerCol : kTextMuted);
            RECT rRc = pr.resetRect;
            DrawTextW(hdc, L"\uE74D", 1, &rRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
    }
    RestoreDC(hdc, saved);

    // Sticky header with Back arrow + title + Close + Search box
    RECT hdrBg = m_rightSide ? RECT{ 1, 0, w, listTop } : RECT{ 0, 0, w - 1, listTop };
    FillRect(hdc, &hdrBg, m_bgBrush);
    if (m_hoveredBack) {
        FillSmoothRoundRect(hdc, m_backRect, static_cast<float>(Scale(8)), kCardHover);
    }
    SelectObject(hdc, m_smallIconFont);
    SetTextColor(hdc, m_hoveredBack ? kTextPrimary : kTextMuted);
    DrawTextW(hdc, L"\uE72B", 1, &m_backRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, m_headerFont);
    SetTextColor(hdc, kTextPrimary);
    RECT titleRc{ Scale(44), Scale(12), w - Scale(52), Scale(42) };
    DrawTextW(hdc, L"Site permissions", -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    // Search input pill
    bool searchFocused = (m_permSearchEdit && GetFocus() == m_permSearchEdit);
    RECT borderRc = m_permSearchBoxRect;
    InflateRect(&borderRc, 1, 1);
    FillSmoothRoundRect(hdc, borderRc, static_cast<float>(Scale(11)), searchFocused ? kOneUiBlue : kDividerCol);
    FillSmoothRoundRect(hdc, m_permSearchBoxRect, static_cast<float>(Scale(10)), kEditBg);
    RECT iconRc{ m_permSearchBoxRect.left + Scale(8), m_permSearchBoxRect.top, m_permSearchBoxRect.left + Scale(28), m_permSearchBoxRect.bottom };
    SelectObject(hdc, m_smallIconFont);
    SetTextColor(hdc, searchFocused ? kOneUiBlue : kTextMuted);
    DrawTextW(hdc, L"\uE721", 1, &iconRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    if (m_hovered == SettingsItemId::Close) {
        FillSmoothRoundRect(hdc, m_closeRect, static_cast<float>(Scale(8)), kCardHover);
    }
    SelectObject(hdc, m_smallIconFont);
    SetTextColor(hdc, m_hovered == SettingsItemId::Close ? kTextPrimary : kTextMuted);
    DrawTextW(hdc, L"\uE711", 1, &m_closeRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

void SettingsPanel::PaintDynamicSearch(HDC hdc, int w, int h) {
    int listTop = Scale(52);
    int saved = SaveDC(hdc);
    IntersectClipRect(hdc, 0, listTop, w, h);

    float cardR = static_cast<float>(Scale(16));
    COLORREF masterBg = m_adaptiveSiteSearchEnabled
        ? (m_hoveredDynMaster ? RGB(0x1C, 0x2F, 0x52) : kMasterOnBg)
        : (m_hoveredDynMaster ? kCardHover : kCardBg);
    FillSmoothRoundRect(hdc, m_dynMasterRect, cardR, masterBg);

    int swW = Scale(38);
    int swH = Scale(22);
    int swX = m_dynMasterRect.right - Scale(14) - swW;
    int swY = m_dynMasterRect.top + ((m_dynMasterRect.bottom - m_dynMasterRect.top) - swH) / 2;
    DrawOneUiToggleAnimated(m_hwnd, hdc, static_cast<uint64_t>(SettingsItemId::ToggleAdaptiveSiteSearch), { swX, swY, swX + swW, swY + swH }, m_adaptiveSiteSearchEnabled, kOneUiBlue, kSwitchOff, kThumbWhite, Scale(3));

    int textRight = swX - Scale(10);
    RECT mTitleRc{ m_dynMasterRect.left + Scale(14), m_dynMasterRect.top + Scale(10), textRight, m_dynMasterRect.top + Scale(29) };
    SelectObject(hdc, m_titleFont);
    SetTextColor(hdc, m_adaptiveSiteSearchEnabled ? kOneUiBlue : kTextPrimary);
    DrawTextW(hdc, m_adaptiveSiteSearchEnabled ? L"Dynamic searching On" : L"Dynamic searching Off", -1, &mTitleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    RECT mSubRc{ m_dynMasterRect.left + Scale(14), mTitleRc.bottom + Scale(2), textRight, m_dynMasterRect.bottom - Scale(8) };
    SelectObject(hdc, m_subFont);
    SetTextColor(hdc, kTextMuted);
    DrawTextW(hdc, L"Ctrl+Space searches inside supported or learned sites. Press Tab for default search.", -1, &mSubRc, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX);

    if (!IsRectEmpty(&m_dynLearnedHdrRect)) {
        SelectObject(hdc, m_sectionFont);
        SetTextColor(hdc, kTextMuted);
        DrawTextW(hdc, L"Learned sites", -1, &m_dynLearnedHdrRect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
    if (!IsRectEmpty(&m_dynIgnoredHdrRect)) {
        SelectObject(hdc, m_sectionFont);
        SetTextColor(hdc, kTextMuted);
        DrawTextW(hdc, L"Don't ask again sites", -1, &m_dynIgnoredHdrRect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
    if (!IsRectEmpty(&m_dynBuiltInHdrRect)) {
        SelectObject(hdc, m_sectionFont);
        SetTextColor(hdc, kTextMuted);
        DrawTextW(hdc, L"Built-in sites (per-site on / off)", -1, &m_dynBuiltInHdrRect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }

    auto hostAnimKey = [](const std::wstring& host, uint64_t salt) -> uint64_t {
        uint64_t h = 1469598103934665603ULL ^ salt;
        for (wchar_t c : host) {
            h ^= static_cast<uint64_t>(c);
            h *= 1099511628211ULL;
        }
        return h;
    };

    float itemR = static_cast<float>(Scale(14));
    for (size_t i = 0; i < m_dynRects.size(); ++i) {
        const auto& dr = m_dynRects[i];
        if (dr.cardRect.bottom < listTop || dr.cardRect.top > h) continue;
        bool hov = (m_hoveredDynIdx == static_cast<int>(i));
        FillSmoothRoundRect(hdc, dr.cardRect, itemR, hov ? kCardHover : kCardBg);

        int tr = dr.cardRect.right - Scale(14);
        if (dr.kind == 0) {
            // Learned site: toggle switch + delete icon
            int itemSwW = Scale(34);
            int itemSwH = Scale(20);
            int itemSwX = dr.deleteRect.left - Scale(8) - itemSwW;
            int itemSwY = dr.cardRect.top + ((dr.cardRect.bottom - dr.cardRect.top) - itemSwH) / 2;
            uint64_t animKey = hostAnimKey(dr.host, 0xD1000000ULL);
            DrawOneUiToggleAnimated(m_hwnd, hdc, animKey, { itemSwX, itemSwY, itemSwX + itemSwW, itemSwY + itemSwH }, dr.enabled && m_adaptiveSiteSearchEnabled, kOneUiBlue, kSwitchOff, kThumbWhite, Scale(3));
            tr = itemSwX - Scale(8);
        } else if (dr.kind == 1) {
            // Ignored prompt site: delete/unmute icon
            tr = dr.deleteRect.left - Scale(8);
        } else {
            // Built-in site: per-site toggle switch
            int itemSwW = Scale(34);
            int itemSwH = Scale(20);
            int itemSwX = dr.cardRect.right - Scale(12) - itemSwW;
            int itemSwY = dr.cardRect.top + ((dr.cardRect.bottom - dr.cardRect.top) - itemSwH) / 2;
            uint64_t animKey = hostAnimKey(dr.host, 0xD2000000ULL);
            DrawOneUiToggleAnimated(m_hwnd, hdc, animKey, { itemSwX, itemSwY, itemSwX + itemSwW, itemSwY + itemSwH }, dr.enabled && m_adaptiveSiteSearchEnabled, kOneUiBlue, kSwitchOff, kThumbWhite, Scale(3));
            tr = itemSwX - Scale(8);
        }

        RECT tRc{ dr.cardRect.left + Scale(14), dr.cardRect.top + Scale(7), tr, dr.cardRect.top + Scale(25) };
        SelectObject(hdc, m_titleFont);
        SetTextColor(hdc, (dr.kind != 1 && (!dr.enabled || !m_adaptiveSiteSearchEnabled)) ? kTextMuted : kTextPrimary);
        DrawTextW(hdc, dr.title.c_str(), -1, &tRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

        RECT sRc{ dr.cardRect.left + Scale(14), dr.cardRect.top + Scale(25), tr, dr.cardRect.bottom - Scale(6) };
        SelectObject(hdc, m_subFont);
        SetTextColor(hdc, (dr.kind == 0 && dr.enabled && m_adaptiveSiteSearchEnabled) ? kOneUiBlue : kTextMuted);
        DrawTextW(hdc, dr.subtitle.c_str(), -1, &sRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

        if ((dr.kind == 0 || dr.kind == 1) && !IsRectEmpty(&dr.deleteRect)) {
            if (hov && m_hoveredDynDelete) {
                FillSmoothRoundRect(hdc, dr.deleteRect, static_cast<float>(Scale(7)), kDividerCol);
            }
            SelectObject(hdc, m_smallIconFont);
            SetTextColor(hdc, (hov && m_hoveredDynDelete) ? kDangerCol : kTextMuted);
            RECT dRc = dr.deleteRect;
            DrawTextW(hdc, L"\uE74D", 1, &dRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
    }

    RestoreDC(hdc, saved);

    // Sticky header
    RECT hdrBg = m_rightSide ? RECT{ 1, 0, w, listTop } : RECT{ 0, 0, w - 1, listTop };
    FillRect(hdc, &hdrBg, m_bgBrush);
    if (m_hoveredBack) {
        FillSmoothRoundRect(hdc, m_backRect, static_cast<float>(Scale(8)), kCardHover);
    }
    SelectObject(hdc, m_smallIconFont);
    SetTextColor(hdc, m_hoveredBack ? kTextPrimary : kTextMuted);
    DrawTextW(hdc, L"\uE72B", 1, &m_backRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, m_headerFont);
    SetTextColor(hdc, kTextPrimary);
    RECT titleRc{ Scale(44), Scale(12), w - Scale(52), Scale(42) };
    DrawTextW(hdc, L"Dynamic searching", -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    if (m_hovered == SettingsItemId::Close) {
        FillSmoothRoundRect(hdc, m_closeRect, static_cast<float>(Scale(8)), kCardHover);
    }
    SelectObject(hdc, m_smallIconFont);
    SetTextColor(hdc, m_hovered == SettingsItemId::Close ? kTextPrimary : kTextMuted);
    DrawTextW(hdc, L"\uE711", 1, &m_closeRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

void SettingsPanel::Paint(HDC screenDc) {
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

    if (m_searchEngineMode) {
        PaintSearchEngines(hdc, w, h);
    } else if (m_permissionsMode) {
        PaintSitePermissions(hdc, w, h);
    } else if (m_dynamicSearchMode) {
        PaintDynamicSearch(hdc, w, h);
    } else {
        PaintMainSettings(hdc, w, h);
    }

    SelectObject(hdc, oldFont);
    SelectObject(hdc, oldPen);
    m_buf.End(screenDc, w, h);
}

LRESULT CALLBACK SettingsPanel::ChildEditProc(
    HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData
) {
    auto* self = reinterpret_cast<SettingsPanel*>(dwRefData);
    if (msg == WM_SETFOCUS || msg == WM_KILLFOCUS) {
        if (self && self->m_hwnd) InvalidateRect(self->m_hwnd, nullptr, FALSE);
    }
    if (msg == WM_KEYDOWN && wParam == VK_ESCAPE && self) {
        if (uIdSubclass == 3) {
            if (GetWindowTextLengthW(hwnd) > 0) {
                SetWindowTextW(hwnd, L"");
            } else {
                self->SetPermissionsMode(false);
            }
            return 0;
        }
        self->SetSearchEngineMode(false);
        return 0;
    }
    if (msg == WM_KEYDOWN && wParam == VK_RETURN && self) {
        if (uIdSubclass == 3) return 0;
        if (uIdSubclass == 1 && self->m_urlEdit) SetFocus(self->m_urlEdit);
        else self->HandleAddCustomEngine();
        return 0;
    }
    if (msg == WM_CHAR && (wParam == VK_RETURN || wParam == VK_ESCAPE)) {
        return 0;
    }
    if (msg == WM_NCDESTROY) {
        RemoveWindowSubclass(hwnd, SettingsPanel::ChildEditProc, uIdSubclass);
    }
    if (msg == WM_PAINT && self) {
        LRESULT res = DefSubclassProc(hwnd, msg, wParam, lParam);
        if (GetWindowTextLengthW(hwnd) == 0) {
            const wchar_t* ph = (uIdSubclass == 1)
                ? L"Engine name (e.g. DuckDuckGo)"
                : (uIdSubclass == 3 ? L"Search sites or permissions..." : L"https://example.com/search?q=%s");
            HideCaret(hwnd);
            HDC hdc = GetDC(hwnd);
            if (hdc) {
                RECT rc{};
                GetClientRect(hwnd, &rc);
                SetBkMode(hdc, TRANSPARENT);
                SetTextColor(hdc, RGB(0x76, 0x7E, 0x92));
                HGDIOBJ oldF = SelectObject(hdc, self->m_subFont ? self->m_subFont : self->m_editFont);
                DrawTextW(hdc, ph, -1, &rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
                SelectObject(hdc, oldF);
                ReleaseDC(hwnd, hdc);
            }
            ShowCaret(hwnd);
        }
        return res;
    }
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK SettingsPanel::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    SettingsPanel* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<SettingsPanel*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<SettingsPanel*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) return self->HandleMessage(hwnd, msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT SettingsPanel::HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_ACTIVATE: {
            if (LOWORD(wParam) == WA_INACTIVE) {
                HWND other = reinterpret_cast<HWND>(lParam);
                if (other && (other == hwnd || IsChild(hwnd, other))) return 0;
                Hide();
            }
            return 0;
        }

        case WM_KILLFOCUS: {
            HWND next = reinterpret_cast<HWND>(wParam);
            if (next && (next == hwnd || IsChild(hwnd, next))) return 0;
            Hide();
            return 0;
        }

        case WM_COMMAND: {
            if (LOWORD(wParam) == kPermSearchEditId && HIWORD(wParam) == EN_CHANGE && m_permissionsMode) {
                m_permQuery = ToLowerCopy(ReadEditText(m_permSearchEdit));
                m_permScrollY = 0;
                m_hoveredPermIdx = -1;
                m_hoveredPermReset = false;
                ComputeLayout();
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            break;
        }

        case WM_CTLCOLOREDIT: {
            HDC editDc = reinterpret_cast<HDC>(wParam);
            SetTextColor(editDc, kTextPrimary);
            SetBkColor(editDc, kEditBg);
            return reinterpret_cast<LRESULT>(m_editBrush);
        }

        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                if (m_searchEngineMode) SetSearchEngineMode(false);
                else if (m_permissionsMode) SetPermissionsMode(false);
                else if (m_dynamicSearchMode) SetDynamicSearchMode(false);
                else Hide();
                return 0;
            }
            break;

        case WM_MOUSEWHEEL: {
            int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            int step = Scale(36);
            if (m_searchEngineMode) {
                m_engineScrollY = (std::clamp)(m_engineScrollY - (delta > 0 ? step : -step), 0, m_engineMaxScrollY);
            } else if (m_permissionsMode) {
                m_permScrollY = (std::clamp)(m_permScrollY - (delta > 0 ? step : -step), 0, m_permMaxScrollY);
            } else if (m_dynamicSearchMode) {
                m_dynScrollY = (std::clamp)(m_dynScrollY - (delta > 0 ? step : -step), 0, m_dynMaxScrollY);
            } else {
                m_scrollY = (std::clamp)(m_scrollY - (delta > 0 ? step : -step), 0, m_maxScrollY);
            }
            ComputeLayout();
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        case WM_MOUSEMOVE: {
            int x = static_cast<short>(LOWORD(lParam));
            int y = static_cast<short>(HIWORD(lParam));
            if (m_searchEngineMode) {
                bool prevBack = m_hoveredBack;
                bool prevAdd = m_hoveredAddBtn;
                int prevIdx = m_hoveredEngineIdx;
                bool prevDel = m_hoveredEngineDelete;
                int prevPill = m_hoveredAcPill;
                SettingsItemId prevClose = m_hovered;

                auto inRect = [&](const RECT& r) { return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom; };
                m_hoveredBack = inRect(m_backRect);
                m_hovered = inRect(m_closeRect) ? SettingsItemId::Close : SettingsItemId::None;
                m_hoveredAddBtn = inRect(m_addBtnRect);
                m_hoveredAcPill = 0;
                if (inRect(m_newAcBingRect)) m_hoveredAcPill = 1;
                else if (inRect(m_newAcGoogleRect)) m_hoveredAcPill = 2;
                else if (m_activeIsCustom && inRect(m_activeAcBingRect)) m_hoveredAcPill = 3;
                else if (m_activeIsCustom && inRect(m_activeAcGoogleRect)) m_hoveredAcPill = 4;

                m_hoveredEngineIdx = -1;
                m_hoveredEngineDelete = false;
                int listBot = m_activeIsCustom ? (m_activeAcCardRect.top - Scale(6)) : (m_addCardRect.top - Scale(8));
                if (y >= Scale(52) && y < listBot) {
                    for (size_t i = 0; i < m_engineRects.size(); ++i) {
                        const auto& rr = m_engineRects[i];
                        if (inRect(rr.cardRect)) {
                            m_hoveredEngineIdx = static_cast<int>(i);
                            if (!rr.isBuiltIn && inRect(rr.deleteRect)) {
                                m_hoveredEngineDelete = true;
                            }
                            break;
                        }
                    }
                }
                if (prevBack != m_hoveredBack || prevAdd != m_hoveredAddBtn || prevIdx != m_hoveredEngineIdx || prevDel != m_hoveredEngineDelete || prevPill != m_hoveredAcPill || prevClose != m_hovered) {
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            } else if (m_permissionsMode) {
                bool prevBack = m_hoveredBack;
                int prevIdx = m_hoveredPermIdx;
                bool prevReset = m_hoveredPermReset;
                SettingsItemId prevClose = m_hovered;
                auto inRect = [&](const RECT& r) { return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom; };
                m_hoveredBack = inRect(m_backRect);
                m_hovered = inRect(m_closeRect) ? SettingsItemId::Close : SettingsItemId::None;
                m_hoveredPermIdx = -1;
                m_hoveredPermReset = false;
                if (y >= Scale(96)) {
                    for (size_t i = 0; i < m_permRects.size(); ++i) {
                        if (inRect(m_permRects[i].cardRect)) {
                            m_hoveredPermIdx = static_cast<int>(i);
                            if (inRect(m_permRects[i].resetRect)) m_hoveredPermReset = true;
                            break;
                        }
                    }
                }
                if (prevBack != m_hoveredBack || prevIdx != m_hoveredPermIdx || prevReset != m_hoveredPermReset || prevClose != m_hovered) {
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            } else if (m_dynamicSearchMode) {
                bool prevBack = m_hoveredBack;
                bool prevMaster = m_hoveredDynMaster;
                int prevIdx = m_hoveredDynIdx;
                bool prevDel = m_hoveredDynDelete;
                SettingsItemId prevClose = m_hovered;
                auto inRect = [&](const RECT& r) { return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom; };
                m_hoveredBack = inRect(m_backRect);
                m_hovered = inRect(m_closeRect) ? SettingsItemId::Close : SettingsItemId::None;
                m_hoveredDynMaster = (y >= Scale(52)) && inRect(m_dynMasterRect);
                m_hoveredDynIdx = -1;
                m_hoveredDynDelete = false;
                if (y >= Scale(52)) {
                    for (size_t i = 0; i < m_dynRects.size(); ++i) {
                        if (inRect(m_dynRects[i].cardRect)) {
                            m_hoveredDynIdx = static_cast<int>(i);
                            if (!IsRectEmpty(&m_dynRects[i].deleteRect) && inRect(m_dynRects[i].deleteRect)) {
                                m_hoveredDynDelete = true;
                            }
                            break;
                        }
                    }
                }
                if (prevBack != m_hoveredBack || prevMaster != m_hoveredDynMaster || prevIdx != m_hoveredDynIdx || prevDel != m_hoveredDynDelete || prevClose != m_hovered) {
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            } else {
                SettingsItemId hit = HitTest(x, y);
                if (hit != m_hovered) {
                    m_hovered = hit;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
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
            m_hovered = SettingsItemId::None;
            m_hoveredBack = false;
            m_hoveredAddBtn = false;
            m_hoveredEngineIdx = -1;
            m_hoveredEngineDelete = false;
            m_hoveredPermIdx = -1;
            m_hoveredPermReset = false;
            m_hoveredDynMaster = false;
            m_hoveredDynIdx = -1;
            m_hoveredDynDelete = false;
            m_hoveredAcPill = 0;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;

        case WM_LBUTTONUP: {
            int x = static_cast<short>(LOWORD(lParam));
            int y = static_cast<short>(HIWORD(lParam));
            if (m_searchEngineMode) {
                auto inRect = [&](const RECT& r) { return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom; };
                if (inRect(m_closeRect)) {
                    Hide();
                    return 0;
                }
                if (inRect(m_backRect)) {
                    SetSearchEngineMode(false);
                    return 0;
                }
                if (inRect(m_newAcBingRect)) {
                    m_newAutocompleteGoogle = false;
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                if (inRect(m_newAcGoogleRect)) {
                    m_newAutocompleteGoogle = true;
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                if (m_activeIsCustom && inRect(m_activeAcBingRect)) {
                    UpdateCustomSearchEngineAutocomplete(m_activeEngineId, L"bing");
                    ReloadEngines();
                    if (m_onSearchEngineChanged) m_onSearchEngineChanged();
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                if (m_activeIsCustom && inRect(m_activeAcGoogleRect)) {
                    UpdateCustomSearchEngineAutocomplete(m_activeEngineId, L"google");
                    ReloadEngines();
                    if (m_onSearchEngineChanged) m_onSearchEngineChanged();
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                if (inRect(m_nameBoxRect) && m_nameEdit) {
                    SetFocus(m_nameEdit);
                    return 0;
                }
                if (inRect(m_urlBoxRect) && m_urlEdit) {
                    SetFocus(m_urlEdit);
                    return 0;
                }
                if (inRect(m_addBtnRect)) {
                    HandleAddCustomEngine();
                    return 0;
                }
                int listBot = m_activeIsCustom ? (m_activeAcCardRect.top - Scale(6)) : (m_addCardRect.top - Scale(8));
                if (y >= Scale(52) && y < listBot) {
                    for (const auto& rr : m_engineRects) {
                        if (inRect(rr.cardRect)) {
                            if (!rr.isBuiltIn && inRect(rr.deleteRect)) {
                                std::wstring delId = rr.id;
                                std::wstring delName = delId;
                                for (const auto& eng : m_engines) {
                                    if (eng.id == delId) {
                                        delName = eng.name;
                                        break;
                                    }
                                }
                                if (m_onDeleteEngine) {
                                    Hide();
                                    m_onDeleteEngine(delId, delName);
                                } else {
                                    DeleteCustomSearchEngine(delId);
                                    ReloadEngines();
                                    m_engineStatus = L"Removed custom engine";
                                    m_engineStatusError = false;
                                    if (m_onSearchEngineChanged) m_onSearchEngineChanged();
                                    ComputeLayout();
                                    InvalidateRect(hwnd, nullptr, FALSE);
                                }
                            } else {
                                SaveActiveSearchEngineId(rr.id);
                                ReloadEngines();
                                m_engineStatus.clear();
                                if (m_onSearchEngineChanged) m_onSearchEngineChanged();
                                ComputeLayout();
                                InvalidateRect(hwnd, nullptr, FALSE);
                            }
                            return 0;
                        }
                    }
                }
                return 0;
            }

            if (m_permissionsMode) {
                auto inRect = [&](const RECT& r) { return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom; };
                if (inRect(m_closeRect)) {
                    Hide();
                    return 0;
                }
                if (inRect(m_backRect)) {
                    SetPermissionsMode(false);
                    return 0;
                }
                if (inRect(m_permSearchBoxRect) && m_permSearchEdit) {
                    SetFocus(m_permSearchEdit);
                    return 0;
                }
                if (y >= Scale(96)) {
                    for (size_t i = 0; i < m_permRects.size(); ++i) {
                        const auto& pr = m_permRects[i];
                        if (!inRect(pr.cardRect) || pr.permIndex >= m_perms.size()) continue;
                        const auto& p = m_perms[pr.permIndex];
                        if (inRect(pr.resetRect)) {
                            if (m_onPermissionChange) m_onPermissionChange(p, 0); // Reset to default
                        } else {
                            if (m_onPermissionChange) m_onPermissionChange(p, p.allowed ? 2 : 1); // Toggle Allow <-> Block
                        }
                        return 0;
                    }
                }
                return 0;
            }

            if (m_dynamicSearchMode) {
                auto inRect = [&](const RECT& r) { return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom; };
                if (inRect(m_closeRect)) {
                    Hide();
                    return 0;
                }
                if (inRect(m_backRect)) {
                    SetDynamicSearchMode(false);
                    return 0;
                }
                if (y >= Scale(52) && inRect(m_dynMasterRect)) {
                    if (m_onAction) m_onAction(SettingsItemId::ToggleAdaptiveSiteSearch);
                    return 0;
                }
                if (y >= Scale(52)) {
                    for (const auto& dr : m_dynRects) {
                        if (!inRect(dr.cardRect)) continue;
                        if (dr.kind == 1) {
                            RemoveIgnoredSiteSearchPromptHost(dr.host);
                        } else if (dr.kind == 0 && !IsRectEmpty(&dr.deleteRect) && inRect(dr.deleteRect)) {
                            DeleteLearnedSiteSearch(dr.host);
                            SetSiteSearchDisabledForHost(dr.host, false);
                        } else {
                            // Toggle per-site Dynamic searching On/Off for this learned or built-in site
                            SetSiteSearchDisabledForHost(dr.host, dr.enabled);
                        }
                        ReloadDynamicSearchData();
                        ComputeLayout();
                        InvalidateRect(hwnd, nullptr, FALSE);
                        return 0;
                    }
                }
                return 0;
            }

            SettingsItemId hit = HitTest(x, y);
            if (hit == SettingsItemId::Close) {
                Hide();
            } else if (hit == SettingsItemId::OpenSearchEngines) {
                SetSearchEngineMode(true);
            } else if (hit == SettingsItemId::OpenDynamicSearch) {
                SetDynamicSearchMode(true);
            } else if (hit == SettingsItemId::OpenSitePermissions) {
                SetPermissionsMode(true);
                if (m_onAction) m_onAction(hit);
            } else if (hit == SettingsItemId::ToggleMobileSite ||
                       hit == SettingsItemId::CycleDeviceUa ||
                       hit == SettingsItemId::CycleBrowserAs ||
                       hit == SettingsItemId::ToggleAgentBridge ||
                       hit == SettingsItemId::ToggleSidebarSide ||
                       hit == SettingsItemId::ToggleGlobalSpotlight ||
                       hit == SettingsItemId::ToggleAdaptiveSiteSearch ||
                       hit == SettingsItemId::ToggleAlwaysFocus) {
                if (m_onAction) m_onAction(hit);
            } else if (hit != SettingsItemId::None) {
                Hide();
                if (m_onAction) m_onAction(hit);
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
