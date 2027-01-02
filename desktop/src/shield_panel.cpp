#include "shield_panel.h"

#include <winhttp.h>

#include <algorithm>
#include <string>
#include <thread>

namespace {

constexpr wchar_t kShieldPanelClass[] = L"NanamiShieldSlideout";
constexpr UINT WM_SHIELD_AUDIT_DONE = WM_APP + 51;

struct AuditJobPayload {
    uint64_t seq = 0;
    SiteSecurityAudit audit;
};

// Samsung One UI Dark palette
constexpr COLORREF kPanelBg = RGB(0x0D, 0x0E, 0x12);
constexpr COLORREF kCardBg = RGB(0x19, 0x1B, 0x22);
constexpr COLORREF kCardHover = RGB(0x22, 0x25, 0x2F);
constexpr COLORREF kMasterOnBg = RGB(0x18, 0x27, 0x42);
constexpr COLORREF kMasterOnHover = RGB(0x1E, 0x31, 0x52);
constexpr COLORREF kDividerCol = RGB(0x26, 0x29, 0x34);
constexpr COLORREF kOneUiBlue = RGB(0x3E, 0x91, 0xFF);
constexpr COLORREF kSwitchOffTrack = RGB(0x4A, 0x4E, 0x5C);
constexpr COLORREF kThumbWhite = RGB(0xFA, 0xFB, 0xFF);
constexpr COLORREF kTextPrimary = RGB(0xF5, 0xF6, 0xFA);
constexpr COLORREF kTextMuted = RGB(0x90, 0x97, 0xAA);
constexpr COLORREF kOkGreen = RGB(0x3E, 0xCF, 0x8E);
constexpr COLORREF kOkGreenBg = RGB(0x15, 0x30, 0x25);
constexpr COLORREF kWarnAmber = RGB(0xFF, 0xB8, 0x4D);
constexpr COLORREF kWarnAmberBg = RGB(0x33, 0x27, 0x14);
constexpr COLORREF kBadRed = RGB(0xFF, 0x6B, 0x6B);
constexpr COLORREF kBadRedBg = RGB(0x36, 0x1A, 0x1E);

std::wstring ToLowerAuditW(std::wstring s) {
    for (wchar_t& c : s) {
        if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c - L'A' + L'a');
    }
    return s;
}

std::wstring QueryHeaderValueW(HINTERNET hRequest, const wchar_t* name) {
    DWORD size = 0;
    WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_CUSTOM, name, WINHTTP_NO_OUTPUT_BUFFER, &size, WINHTTP_NO_HEADER_INDEX);
    if (GetLastError() != ERROR_INSUFFICIENT_BUFFER || size < sizeof(wchar_t)) return {};
    std::wstring val(size / sizeof(wchar_t), L'\0');
    if (WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_CUSTOM, name, val.data(), &size, WINHTTP_NO_HEADER_INDEX)) {
        while (!val.empty() && val.back() == L'\0') val.pop_back();
        return val;
    }
    return {};
}

SiteSecurityAudit RunSiteSecurityAuditSync(const std::wstring& url) {
    SiteSecurityAudit out;
    out.url = url;
    out.audited = true;
    out.auditing = false;
    out.isHttps = (url.rfind(L"https://", 0) == 0);

    auto probe = [&](const wchar_t* method, DWORD& outStatus) -> bool {
        URL_COMPONENTSW uc{};
        uc.dwStructSize = sizeof(uc);
        wchar_t hostBuf[256]{};
        wchar_t pathBuf[2048]{};
        uc.lpszHostName = hostBuf;
        uc.dwHostNameLength = 256;
        uc.lpszUrlPath = pathBuf;
        uc.dwUrlPathLength = 2048;
        if (!WinHttpCrackUrl(url.c_str(), static_cast<DWORD>(url.size()), 0, &uc)) return false;

        HINTERNET hSession = WinHttpOpen(
            L"Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36",
            WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!hSession) return false;
        WinHttpSetTimeouts(hSession, 4000, 4000, 4000, 5000);

        HINTERNET hConnect = WinHttpConnect(hSession, hostBuf, uc.nPort, 0);
        if (!hConnect) { WinHttpCloseHandle(hSession); return false; }

        DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
        HINTERNET hReq = WinHttpOpenRequest(hConnect, method, pathBuf, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
        if (!hReq) { WinHttpCloseHandle(hConnect); WinHttpCloseHandle(hSession); return false; }

        DWORD redir = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
        WinHttpSetOption(hReq, WINHTTP_OPTION_REDIRECT_POLICY, &redir, sizeof(redir));

        bool ok = WinHttpSendRequest(hReq, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
                  WinHttpReceiveResponse(hReq, nullptr);
        if (ok) {
            DWORD stSize = sizeof(outStatus);
            WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &outStatus, &stSize, WINHTTP_NO_HEADER_INDEX);
            std::wstring hsts = QueryHeaderValueW(hReq, L"Strict-Transport-Security");
            std::wstring csp = QueryHeaderValueW(hReq, L"Content-Security-Policy");
            std::wstring xfo = QueryHeaderValueW(hReq, L"X-Frame-Options");
            std::wstring xcto = ToLowerAuditW(QueryHeaderValueW(hReq, L"X-Content-Type-Options"));
            std::wstring refPol = QueryHeaderValueW(hReq, L"Referrer-Policy");

            out.hasHsts = !hsts.empty();
            out.hasCsp = !csp.empty();
            out.hasFrameGuard = !xfo.empty() || (ToLowerAuditW(csp).find(L"frame-ancestors") != std::wstring::npos);
            out.hasNoSniff = (xcto.find(L"nosniff") != std::wstring::npos);
            out.hasReferrerPolicy = !refPol.empty();
        }

        WinHttpCloseHandle(hReq);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return ok;
    };

    DWORD status = 0;
    bool ok = probe(L"HEAD", status);
    if (!ok || status == 405 || status == 501 || status == 403) {
        DWORD st2 = 0;
        if (probe(L"GET", st2)) {
            ok = true;
            status = st2;
        }
    }

    if (!ok) {
        out.failed = true;
        out.grade = out.isHttps ? L"?" : L"F";
        out.summary = out.isHttps ? L"HTTPS active (headers blocked)" : L"Unencrypted HTTP connection";
        return out;
    }

    if (!out.isHttps) {
        out.grade = L"F";
        out.summary = L"Unencrypted HTTP connection";
        return out;
    }

    int score = 50;
    if (out.hasHsts) score += 15;
    if (out.hasCsp) score += 15;
    if (out.hasFrameGuard) score += 10;
    if (out.hasNoSniff) score += 5;
    if (out.hasReferrerPolicy) score += 5;

    if (score >= 95) { out.grade = L"A+"; out.summary = L"Strong security headers"; }
    else if (score >= 80) { out.grade = L"A"; out.summary = L"Well-protected HTTPS site"; }
    else if (score >= 65) { out.grade = L"B"; out.summary = L"HTTPS active, good baseline"; }
    else if (score >= 50) { out.grade = L"C"; out.summary = L"HTTPS active, headers missing"; }
    else { out.grade = L"D"; out.summary = L"Weak security posture"; }
    return out;
}

HFONT CreateShieldFluentFont(int px) {
    return NanamiCreateIconFont(px);
}

} // namespace

ShieldPanel::ShieldPanel(ToggleSiteCallback onToggle, ToggleYouTubeCallback onToggleYouTube, ToggleStealthCallback onToggleStealth, ToggleSkipTimersCallback onToggleSkipTimers, UpdateListsCallback onUpdate, DismissCallback onDismiss)
    : m_onToggle(std::move(onToggle)), m_onToggleYouTube(std::move(onToggleYouTube)), m_onToggleStealth(std::move(onToggleStealth)), m_onToggleSkipTimers(std::move(onToggleSkipTimers)), m_onUpdate(std::move(onUpdate)), m_onDismiss(std::move(onDismiss)) {}

ShieldPanel::~ShieldPanel() {
    if (m_hwnd) {
        ResetOneUiTogglesForWindow(m_hwnd);
        DestroyWindow(m_hwnd);
        m_hwnd = nullptr;
    }
    if (m_headerFont) DeleteObject(m_headerFont);
    if (m_masterFont) DeleteObject(m_masterFont);
    if (m_titleFont) DeleteObject(m_titleFont);
    if (m_subFont) DeleteObject(m_subFont);
    if (m_valFont) DeleteObject(m_valFont);
    if (m_smallIconFont) DeleteObject(m_smallIconFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_cardBrush) DeleteObject(m_cardBrush);
    if (m_cardHoverBrush) DeleteObject(m_cardHoverBrush);
    if (m_masterOnBrush) DeleteObject(m_masterOnBrush);
    if (m_masterOnHoverBrush) DeleteObject(m_masterOnHoverBrush);
    if (m_divBrush) DeleteObject(m_divBrush);
    if (m_switchOnBrush) DeleteObject(m_switchOnBrush);
    if (m_switchOffBrush) DeleteObject(m_switchOffBrush);
    if (m_thumbBrush) DeleteObject(m_thumbBrush);
}

int ShieldPanel::Scale(int px) const {
    return MulDiv(px, static_cast<int>(m_dpi), 96);
}

void ShieldPanel::RebuildResources() {
    if (m_resDpi == m_dpi && m_headerFont) return;
    m_resDpi = m_dpi;

    if (m_headerFont) DeleteObject(m_headerFont);
    if (m_masterFont) DeleteObject(m_masterFont);
    if (m_titleFont) DeleteObject(m_titleFont);
    if (m_subFont) DeleteObject(m_subFont);
    if (m_valFont) DeleteObject(m_valFont);
    if (m_smallIconFont) DeleteObject(m_smallIconFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_cardBrush) DeleteObject(m_cardBrush);
    if (m_cardHoverBrush) DeleteObject(m_cardHoverBrush);
    if (m_masterOnBrush) DeleteObject(m_masterOnBrush);
    if (m_masterOnHoverBrush) DeleteObject(m_masterOnHoverBrush);
    if (m_divBrush) DeleteObject(m_divBrush);
    if (m_switchOnBrush) DeleteObject(m_switchOnBrush);
    if (m_switchOffBrush) DeleteObject(m_switchOffBrush);
    if (m_thumbBrush) DeleteObject(m_thumbBrush);

    m_headerFont = CreateFontW(-Scale(17), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_masterFont = CreateFontW(-Scale(15), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_titleFont = CreateFontW(-Scale(13), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_subFont = CreateFontW(-Scale(11), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_valFont = CreateFontW(-Scale(14), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_smallIconFont = CreateShieldFluentFont(Scale(11));

    m_bgBrush = CreateSolidBrush(kPanelBg);
    m_cardBrush = CreateSolidBrush(kCardBg);
    m_cardHoverBrush = CreateSolidBrush(kCardHover);
    m_masterOnBrush = CreateSolidBrush(kMasterOnBg);
    m_masterOnHoverBrush = CreateSolidBrush(kMasterOnHover);
    m_divBrush = CreateSolidBrush(kDividerCol);
    m_switchOnBrush = CreateSolidBrush(kOneUiBlue);
    m_switchOffBrush = CreateSolidBrush(kSwitchOffTrack);
    m_thumbBrush = CreateSolidBrush(kThumbWhite);
}

bool ShieldPanel::Create(HINSTANCE hInstance, HWND owner) {
    m_owner = owner;
    m_dpi = GetDpiForWindow(owner);
    if (m_dpi == 0) m_dpi = 96;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DROPSHADOW;
    wc.lpfnWndProc = ShieldPanel::WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kShieldPanelClass;
    RegisterClassExW(&wc);

    m_hwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW,
        kShieldPanelClass,
        L"",
        WS_POPUP | WS_CLIPCHILDREN,
        0, 0, Scale(292), Scale(480),
        owner, nullptr, hInstance, this
    );
    if (!m_hwnd) return false;
    RebuildResources();
    return true;
}

void ShieldPanel::Reposition(int railWidthPx) {
    if (!m_hwnd || !m_owner) return;
    m_railWidth = railWidthPx;
    m_dpi = GetDpiForWindow(m_owner);
    if (m_dpi == 0) m_dpi = 96;
    RebuildResources();

    RECT client{};
    GetClientRect(m_owner, &client);
    int panelW = (std::min)(Scale(296), (std::max)(Scale(226), static_cast<int>(client.right - client.left) - railWidthPx - Scale(24)));
    int panelH = (std::max)(Scale(260), static_cast<int>(client.bottom - client.top));
    POINT topLeft{ m_rightSide ? ((client.right - client.left) - railWidthPx - 1 - panelW) : (railWidthPx + 1), 0 };
    ClientToScreen(m_owner, &topLeft);

    SetWindowPos(m_hwnd, HWND_TOP, topLeft.x, topLeft.y, panelW, panelH, SWP_NOACTIVATE);
    ComputeLayout();
}

void ShieldPanel::ComputeLayout() {
    RECT rc{};
    GetClientRect(m_hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    int pad = Scale(14);

    int closeSz = Scale(28);
    m_closeRect = { w - pad - closeSz, Scale(12), w - pad, Scale(12) + closeSz };
    m_backRect = { pad, Scale(12), pad + closeSz, Scale(12) + closeSz };

    m_masterRect = {};
    m_statsRowRect = {};
    m_auditCardRect = {};
    m_optionsEntryRect = {};
    m_groupRect = {};
    m_youtubeRowRect = {};
    m_stealthRowRect = {};
    m_skipTimersRowRect = {};
    m_updateRowRect = {};

    int rowH = Scale(56);
    if (m_optionsMode) {
        int contentTotalH = Scale(60) + rowH * 4 + Scale(16);
        m_maxScrollY = (std::max)(0, contentTotalH - h);
        m_scrollY = (std::clamp)(m_scrollY, 0, m_maxScrollY);

        int groupTop = Scale(60) - m_scrollY;
        m_youtubeRowRect = { pad, groupTop, w - pad, groupTop + rowH };
        m_stealthRowRect = { pad, groupTop + rowH, w - pad, groupTop + rowH * 2 };
        m_skipTimersRowRect = { pad, groupTop + rowH * 2, w - pad, groupTop + rowH * 3 };
        m_updateRowRect = { pad, groupTop + rowH * 3, w - pad, groupTop + rowH * 4 };
        m_groupRect = { pad, groupTop, w - pad, groupTop + rowH * 4 };
        return;
    }

    int contentTotalH = Scale(60) + Scale(54) + Scale(12) + Scale(54) + Scale(14) + Scale(196) + Scale(14) + Scale(54) + Scale(16);
    m_maxScrollY = (std::max)(0, contentTotalH - h);
    m_scrollY = (std::clamp)(m_scrollY, 0, m_maxScrollY);

    int y = Scale(60) - m_scrollY;
    m_masterRect = { pad, y, w - pad, y + Scale(54) };
    y = m_masterRect.bottom + Scale(12);

    m_statsRowRect = { pad, y, w - pad, y + Scale(54) };
    y = m_statsRowRect.bottom + Scale(14);

    m_auditCardRect = { pad, y, w - pad, y + Scale(196) };
    y = m_auditCardRect.bottom + Scale(14);

    m_optionsEntryRect = { pad, y, w - pad, y + Scale(54) };
}

void ShieldPanel::DrawOneUiSwitch(HDC hdc, uint64_t switchId, RECT trackRc, bool isOn) const {
    DrawOneUiToggleAnimated(m_hwnd, hdc, switchId, trackRc, isOn, kOneUiBlue, kSwitchOffTrack, kThumbWhite, Scale(3));
}

void ShieldPanel::StartAuditForUrl(const std::wstring& url) {
    if (url.empty() || (url.rfind(L"http://", 0) != 0 && url.rfind(L"https://", 0) != 0)) {
        ++m_auditSeq;
        m_audit = {};
        if (IsVisible()) InvalidateRect(m_hwnd, nullptr, FALSE);
        return;
    }
    if (m_audit.url == url && (m_audit.audited || m_audit.auditing)) return;

    uint64_t seq = ++m_auditSeq;
    m_audit = {};
    m_audit.url = url;
    m_audit.auditing = true;
    m_audit.isHttps = (url.rfind(L"https://", 0) == 0);
    m_audit.summary = L"Auditing security headers...";
    if (IsVisible()) InvalidateRect(m_hwnd, nullptr, FALSE);

    HWND targetHwnd = m_hwnd;
    std::thread([targetHwnd, seq, url]() {
        auto* payload = new AuditJobPayload{ seq, RunSiteSecurityAuditSync(url) };
        if (IsWindow(targetHwnd)) {
            PostMessageW(targetHwnd, WM_SHIELD_AUDIT_DONE, 0, reinterpret_cast<LPARAM>(payload));
        } else {
            delete payload;
        }
    }).detach();
}

void ShieldPanel::Show(int railWidthPx, const std::wstring& host, bool paused, bool youtubeBlockOn, bool stealthOn, bool skipTimersOn, int blockedOnPage, int totalRules, bool updating, const std::wstring& currentUrl) {
    if (!m_hwnd) return;
    if (IsWindowVisible(m_hwnd)) {
        Hide();
        return;
    }
    m_host = host;
    m_paused = paused;
    m_youtubeBlockOn = youtubeBlockOn;
    m_stealthOn = stealthOn;
    m_skipTimersOn = skipTimersOn;
    m_blockedOnPage = blockedOnPage;
    m_totalRules = totalRules;
    m_updating = updating;
    m_optionsMode = false;
    m_scrollY = 0;
    m_hovered = HitZone::None;
    m_isHiding = false;
    m_scrollY = 0;
    ResetOneUiTogglesForWindow(m_hwnd);
    Reposition(railWidthPx);
    StartAuditForUrl(currentUrl);

    AnimateWindow(m_hwnd, 110, AW_SLIDE | (m_rightSide ? AW_HOR_NEGATIVE : AW_HOR_POSITIVE));
    if (!IsWindowVisible(m_hwnd)) ShowWindow(m_hwnd, SW_SHOW);
    SetForegroundWindow(m_hwnd);
    SetFocus(m_hwnd);
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void ShieldPanel::UpdateState(const std::wstring& host, bool paused, bool youtubeBlockOn, bool stealthOn, bool skipTimersOn, int blockedOnPage, int totalRules, bool updating) {
    m_host = host;
    m_paused = paused;
    m_youtubeBlockOn = youtubeBlockOn;
    m_stealthOn = stealthOn;
    m_skipTimersOn = skipTimersOn;
    m_blockedOnPage = blockedOnPage;
    m_totalRules = totalRules;
    m_updating = updating;
    if (IsVisible()) {
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }
}

void ShieldPanel::Hide() {
    if (!m_hwnd || !IsWindowVisible(m_hwnd) || m_isHiding) return;
    m_isHiding = true;
    m_lastHideTick = GetTickCount64();
    AnimateWindow(m_hwnd, 95, AW_HIDE | AW_SLIDE | (m_rightSide ? AW_HOR_POSITIVE : AW_HOR_NEGATIVE));
    if (IsWindowVisible(m_hwnd)) ShowWindow(m_hwnd, SW_HIDE);
    m_optionsMode = false;
    m_lastHideTick = GetTickCount64();
    if (m_onDismiss) m_onDismiss();
    m_isHiding = false;
}

bool ShieldPanel::IsVisible() const {
    return m_hwnd && IsWindowVisible(m_hwnd);
}

ShieldPanel::HitZone ShieldPanel::HitTest(int x, int y) const {
    auto inRect = [&](const RECT& r) { return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom; };
    if (inRect(m_closeRect)) return HitZone::Close;
    if (m_optionsMode) {
        if (inRect(m_backRect)) return HitZone::Back;
        if (y < Scale(52)) return HitZone::None;
        if (inRect(m_youtubeRowRect)) return HitZone::YouTubeToggle;
        if (inRect(m_stealthRowRect)) return HitZone::StealthToggle;
        if (inRect(m_skipTimersRowRect)) return HitZone::SkipTimersToggle;
        if (inRect(m_updateRowRect)) return HitZone::UpdateRow;
        return HitZone::None;
    }
    if (y < Scale(52)) return HitZone::None;
    if (inRect(m_masterRect)) return HitZone::MasterToggle;
    if (inRect(m_optionsEntryRect)) return HitZone::OptionsEntry;
    return HitZone::None;
}

void ShieldPanel::Paint(HDC screenDc) {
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

    // Header (drawn after clipped scrollable content so scrolling never paints over header)
    int bodyTop = Scale(52);
    int savedBody = SaveDC(hdc);
    IntersectClipRect(hdc, m_rightSide ? 1 : 0, bodyTop, m_rightSide ? w : (w - 1), h);

    if (m_optionsMode) {
        // Grouped Samsung One UI Rounded Card: Block YouTube ads, Anti-Adblock Stealth, Skip page timers, Update filters
        FillSmoothRoundRect(hdc, m_groupRect, static_cast<float>(Scale(16)), kCardBg);

        if (m_hovered == HitZone::YouTubeToggle) {
            FillSmoothRoundRect(hdc, m_youtubeRowRect, static_cast<float>(Scale(16)), kCardHover);
            RECT botFill{ m_youtubeRowRect.left, m_youtubeRowRect.bottom - Scale(10), m_youtubeRowRect.right, m_youtubeRowRect.bottom };
            FillRect(hdc, &botFill, m_cardHoverBrush);
        } else if (m_hovered == HitZone::StealthToggle) {
            FillRect(hdc, &m_stealthRowRect, m_cardHoverBrush);
        } else if (m_hovered == HitZone::SkipTimersToggle) {
            FillRect(hdc, &m_skipTimersRowRect, m_cardHoverBrush);
        } else if (m_hovered == HitZone::UpdateRow) {
            FillSmoothRoundRect(hdc, m_updateRowRect, static_cast<float>(Scale(16)), kCardHover);
            RECT topFill{ m_updateRowRect.left, m_updateRowRect.top, m_updateRowRect.right, m_updateRowRect.top + Scale(10) };
            FillRect(hdc, &topFill, m_cardHoverBrush);
        }

        int ytSwW = Scale(38);
        int ytSwH = Scale(22);
        int ytSwX = m_youtubeRowRect.right - Scale(14) - ytSwW;

        // Row 1: Block YouTube ads
        SelectObject(hdc, m_titleFont);
        SetTextColor(hdc, kTextPrimary);
        RECT ytTitle{ m_youtubeRowRect.left + Scale(16), m_youtubeRowRect.top + Scale(10), m_youtubeRowRect.right - Scale(64), m_youtubeRowRect.top + Scale(30) };
        DrawTextW(hdc, L"Block YouTube ads", -1, &ytTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        SelectObject(hdc, m_subFont);
        SetTextColor(hdc, m_youtubeBlockOn ? kOneUiBlue : kTextMuted);
        RECT ytSub{ m_youtubeRowRect.left + Scale(16), m_youtubeRowRect.top + Scale(30), m_youtubeRowRect.right - Scale(64), m_youtubeRowRect.bottom - Scale(8) };
        DrawTextW(hdc, m_youtubeBlockOn ? L"Turn off if playback is blocked" : L"Off (YouTube ads allowed)", -1, &ytSub, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

        int ytSwY = m_youtubeRowRect.top + ((m_youtubeRowRect.bottom - m_youtubeRowRect.top) - ytSwH) / 2;
        DrawOneUiSwitch(hdc, 2, { ytSwX, ytSwY, ytSwX + ytSwW, ytSwY + ytSwH }, m_youtubeBlockOn);

        RECT insetDivSt{ m_groupRect.left + Scale(16), m_stealthRowRect.top, m_groupRect.right - Scale(16), m_stealthRowRect.top + 1 };
        FillRect(hdc, &insetDivSt, m_divBrush);

        // Row 2: Anti-Adblock Stealth
        SelectObject(hdc, m_titleFont);
        SetTextColor(hdc, kTextPrimary);
        RECT stTitle{ m_stealthRowRect.left + Scale(16), m_stealthRowRect.top + Scale(10), m_stealthRowRect.right - Scale(64), m_stealthRowRect.top + Scale(30) };
        DrawTextW(hdc, L"Anti-Adblock Stealth", -1, &stTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        SelectObject(hdc, m_subFont);
        SetTextColor(hdc, m_stealthOn ? kOneUiBlue : kTextMuted);
        RECT stSub{ m_stealthRowRect.left + Scale(16), m_stealthRowRect.top + Scale(30), m_stealthRowRect.right - Scale(64), m_stealthRowRect.bottom - Scale(8) };
        DrawTextW(hdc, m_stealthOn ? L"Hide adblock from site detectors" : L"Off (standard ad blocking)", -1, &stSub, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

        int stSwY = m_stealthRowRect.top + ((m_stealthRowRect.bottom - m_stealthRowRect.top) - ytSwH) / 2;
        DrawOneUiSwitch(hdc, 3, { ytSwX, stSwY, ytSwX + ytSwW, stSwY + ytSwH }, m_stealthOn);

        RECT insetDivTm{ m_groupRect.left + Scale(16), m_skipTimersRowRect.top, m_groupRect.right - Scale(16), m_skipTimersRowRect.top + 1 };
        FillRect(hdc, &insetDivTm, m_divBrush);

        // Row 3: Skip page timers
        SelectObject(hdc, m_titleFont);
        SetTextColor(hdc, kTextPrimary);
        RECT tmTitle{ m_skipTimersRowRect.left + Scale(16), m_skipTimersRowRect.top + Scale(10), m_skipTimersRowRect.right - Scale(64), m_skipTimersRowRect.top + Scale(30) };
        DrawTextW(hdc, L"Skip page timers", -1, &tmTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        SelectObject(hdc, m_subFont);
        SetTextColor(hdc, m_skipTimersOn ? kOneUiBlue : kTextMuted);
        RECT tmSub{ m_skipTimersRowRect.left + Scale(16), m_skipTimersRowRect.top + Scale(30), m_skipTimersRowRect.right - Scale(64), m_skipTimersRowRect.bottom - Scale(8) };
        DrawTextW(hdc, m_skipTimersOn ? L"Fast-forward wait countdowns" : L"Off (normal wait timers)", -1, &tmSub, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

        int tmSwY = m_skipTimersRowRect.top + ((m_skipTimersRowRect.bottom - m_skipTimersRowRect.top) - ytSwH) / 2;
        DrawOneUiSwitch(hdc, 4, { ytSwX, tmSwY, ytSwX + ytSwW, tmSwY + ytSwH }, m_skipTimersOn);

        RECT insetDiv2{ m_groupRect.left + Scale(16), m_updateRowRect.top, m_groupRect.right - Scale(16), m_updateRowRect.top + 1 };
        FillRect(hdc, &insetDiv2, m_divBrush);

        // Row 4: Update filters
        SelectObject(hdc, m_titleFont);
        SetTextColor(hdc, kTextPrimary);
        RECT r2Title{ m_updateRowRect.left + Scale(16), m_updateRowRect.top + Scale(10), m_updateRowRect.right - Scale(34), m_updateRowRect.top + Scale(30) };
        DrawTextW(hdc, m_updating ? L"Updating filters..." : L"Update filters", -1, &r2Title, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        SelectObject(hdc, m_subFont);
        SetTextColor(hdc, kTextMuted);
        RECT r2Sub{ m_updateRowRect.left + Scale(16), m_updateRowRect.top + Scale(30), m_updateRowRect.right - Scale(34), m_updateRowRect.bottom - Scale(8) };
        DrawTextW(hdc, L"Check for the latest block lists", -1, &r2Sub, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

        RECT chevRc{ m_updateRowRect.right - Scale(28), m_updateRowRect.top, m_updateRowRect.right - Scale(10), m_updateRowRect.bottom };
        SelectObject(hdc, m_smallIconFont);
        SetTextColor(hdc, kTextMuted);
        DrawTextW(hdc, L"\uE76C", 1, &chevRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    } else {
        // Samsung One UI Master Toggle Pill Bar
        bool isOn = !m_paused;
        COLORREF masterCol = isOn
            ? (m_hovered == HitZone::MasterToggle ? kMasterOnHover : kMasterOnBg)
            : (m_hovered == HitZone::MasterToggle ? kCardHover : kCardBg);
        FillSmoothRoundRect(hdc, m_masterRect, static_cast<float>(Scale(18)), masterCol);

        std::wstring masterLabel = isOn ? L"On" : L"Off";
        std::wstring masterSub = m_host.empty()
            ? L"Block ads and trackers"
            : (isOn ? L"Active on " + m_host : L"Paused on " + m_host);

        SelectObject(hdc, m_masterFont);
        SetTextColor(hdc, isOn ? kOneUiBlue : kTextPrimary);
        RECT mTitleRc{ m_masterRect.left + Scale(18), m_masterRect.top + Scale(8), m_masterRect.right - Scale(68), m_masterRect.top + Scale(30) };
        DrawTextW(hdc, masterLabel.c_str(), -1, &mTitleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        SelectObject(hdc, m_subFont);
        SetTextColor(hdc, kTextMuted);
        RECT mSubRc{ m_masterRect.left + Scale(18), m_masterRect.top + Scale(30), m_masterRect.right - Scale(68), m_masterRect.bottom - Scale(7) };
        DrawTextW(hdc, masterSub.c_str(), -1, &mSubRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

        int swW = Scale(42);
        int swH = Scale(24);
        int swX = m_masterRect.right - Scale(16) - swW;
        int swY = m_masterRect.top + ((m_masterRect.bottom - m_masterRect.top) - swH) / 2;
        DrawOneUiSwitch(hdc, 1, { swX, swY, swX + swW, swY + swH }, isOn);

        // Compact Blocked on this page card
        FillSmoothRoundRect(hdc, m_statsRowRect, static_cast<float>(Scale(16)), kCardBg);
        SelectObject(hdc, m_titleFont);
        SetTextColor(hdc, kTextPrimary);
        RECT r1Title{ m_statsRowRect.left + Scale(16), m_statsRowRect.top + Scale(9), m_statsRowRect.right - Scale(56), m_statsRowRect.top + Scale(29) };
        DrawTextW(hdc, L"Blocked on this page", -1, &r1Title, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        SelectObject(hdc, m_subFont);
        SetTextColor(hdc, kTextMuted);
        RECT r1Sub{ m_statsRowRect.left + Scale(16), m_statsRowRect.top + Scale(29), m_statsRowRect.right - Scale(56), m_statsRowRect.bottom - Scale(7) };
        DrawTextW(hdc, isOn ? L"Ads and trackers blocked" : L"Paused for this site", -1, &r1Sub, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        std::wstring blockedStr = std::to_wstring(m_blockedOnPage);
        SelectObject(hdc, m_valFont);
        SetTextColor(hdc, isOn ? kOneUiBlue : kTextMuted);
        RECT r1Val{ m_statsRowRect.right - Scale(56), m_statsRowRect.top, m_statsRowRect.right - Scale(16), m_statsRowRect.bottom };
        DrawTextW(hdc, blockedStr.c_str(), -1, &r1Val, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        // Site Security Audit One UI Card (immediately visible without scrolling!)
        FillSmoothRoundRect(hdc, m_auditCardRect, static_cast<float>(Scale(16)), kCardBg);

        int ax = m_auditCardRect.left + Scale(16);
        int ay = m_auditCardRect.top + Scale(12);
        int aRight = m_auditCardRect.right - Scale(16);

        SelectObject(hdc, m_titleFont);
        SetTextColor(hdc, kTextPrimary);
        RECT aTitleRc{ ax, ay, aRight - Scale(46), ay + Scale(20) };
        DrawTextW(hdc, L"Site security audit", -1, &aTitleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        SelectObject(hdc, m_subFont);
        SetTextColor(hdc, kTextMuted);
        std::wstring aSub = m_host.empty()
            ? L"Open a website to inspect headers"
            : (m_audit.auditing ? L"Auditing security headers..." : (m_audit.summary.empty() ? m_host : m_audit.summary));
        RECT aSubRc{ ax, ay + Scale(20), aRight - Scale(46), ay + Scale(36) };
        DrawTextW(hdc, aSub.c_str(), -1, &aSubRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

        if (!m_host.empty() && (m_audit.audited || m_audit.auditing)) {
            std::wstring gText = m_audit.auditing ? L"..." : (m_audit.grade.empty() ? L"?" : m_audit.grade);
            COLORREF gBg = kMasterOnBg;
            COLORREF gFg = kOneUiBlue;
            if (gText == L"A+" || gText == L"A") { gBg = kOkGreenBg; gFg = kOkGreen; }
            else if (gText == L"B") { gBg = kMasterOnBg; gFg = kOneUiBlue; }
            else if (gText == L"C" || gText == L"?") { gBg = kWarnAmberBg; gFg = kWarnAmber; }
            else if (gText == L"D" || gText == L"F") { gBg = kBadRedBg; gFg = kBadRed; }

            RECT badgeRc{ aRight - Scale(38), ay + Scale(2), aRight, ay + Scale(30) };
            FillSmoothRoundRect(hdc, badgeRc, static_cast<float>(Scale(9)), gBg);
            SelectObject(hdc, m_titleFont);
            SetTextColor(hdc, gFg);
            DrawTextW(hdc, gText.c_str(), -1, &badgeRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }

        RECT aDiv{ ax, ay + Scale(44), aRight, ay + Scale(45) };
        FillRect(hdc, &aDiv, m_divBrush);

        auto drawAuditRow = [&](int rowIdx, const wchar_t* label, const wchar_t* val, int state) {
            int ry = ay + Scale(52) + rowIdx * Scale(25);
            COLORREF col = (state == 1) ? kOkGreen : (state == 2 ? kWarnAmber : (state == 3 ? kBadRed : kTextMuted));
            const wchar_t* glyph = (state == 1) ? L"\uE73E" : (state == 2 ? L"\uE7BA" : (state == 3 ? L"\uE711" : L"\uE946"));

            SelectObject(hdc, m_smallIconFont);
            SetTextColor(hdc, col);
            RECT gRc{ ax, ry, ax + Scale(16), ry + Scale(20) };
            DrawTextW(hdc, glyph, 1, &gRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

            SelectObject(hdc, m_subFont);
            SetTextColor(hdc, kTextPrimary);
            RECT lRc{ ax + Scale(22), ry, aRight - Scale(74), ry + Scale(20) };
            DrawTextW(hdc, label, -1, &lRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

            SetTextColor(hdc, col);
            RECT vRc{ aRight - Scale(74), ry, aRight, ry + Scale(20) };
            DrawTextW(hdc, val, -1, &vRc, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        };

        if (m_host.empty()) {
            drawAuditRow(0, L"HTTPS encryption", L"-", 0);
            drawAuditRow(1, L"HSTS transport lock", L"-", 0);
            drawAuditRow(2, L"Content Security Policy", L"-", 0);
            drawAuditRow(3, L"Clickjacking guard", L"-", 0);
            drawAuditRow(4, L"MIME sniff & Referrer", L"-", 0);
        } else if (m_audit.auditing) {
            drawAuditRow(0, L"HTTPS encryption", m_audit.isHttps ? L"Active" : L"HTTP", m_audit.isHttps ? 1 : 3);
            drawAuditRow(1, L"HSTS transport lock", L"Checking...", 0);
            drawAuditRow(2, L"Content Security Policy", L"Checking...", 0);
            drawAuditRow(3, L"Clickjacking guard", L"Checking...", 0);
            drawAuditRow(4, L"MIME sniff & Referrer", L"Checking...", 0);
        } else {
            drawAuditRow(0, L"HTTPS encryption", m_audit.isHttps ? L"Active" : L"Insecure", m_audit.isHttps ? 1 : 3);
            drawAuditRow(1, L"HSTS transport lock", m_audit.failed ? L"Unknown" : (m_audit.hasHsts ? L"Enabled" : L"Missing"), m_audit.failed ? 0 : (m_audit.hasHsts ? 1 : 2));
            drawAuditRow(2, L"Content Security Policy", m_audit.failed ? L"Unknown" : (m_audit.hasCsp ? L"Active" : L"Missing"), m_audit.failed ? 0 : (m_audit.hasCsp ? 1 : 2));
            drawAuditRow(3, L"Clickjacking guard", m_audit.failed ? L"Unknown" : (m_audit.hasFrameGuard ? L"Protected" : L"Missing"), m_audit.failed ? 0 : (m_audit.hasFrameGuard ? 1 : 2));
            int mrState = m_audit.failed ? 0 : ((m_audit.hasNoSniff && m_audit.hasReferrerPolicy) ? 1 : 2);
            const wchar_t* mrVal = m_audit.failed ? L"Unknown" : ((m_audit.hasNoSniff && m_audit.hasReferrerPolicy) ? L"Hardened" : ((m_audit.hasNoSniff || m_audit.hasReferrerPolicy) ? L"Partial" : L"Missing"));
            drawAuditRow(4, L"MIME sniff & Referrer", mrVal, mrState);
        }

        // Compact Shield Options entry row
        FillSmoothRoundRect(hdc, m_optionsEntryRect, static_cast<float>(Scale(16)), m_hovered == HitZone::OptionsEntry ? kCardHover : kCardBg);
        SelectObject(hdc, m_titleFont);
        SetTextColor(hdc, kTextPrimary);
        RECT oTitle{ m_optionsEntryRect.left + Scale(16), m_optionsEntryRect.top + Scale(9), m_optionsEntryRect.right - Scale(34), m_optionsEntryRect.top + Scale(29) };
        DrawTextW(hdc, L"Shield Options", -1, &oTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        std::wstring optSub;
        if (m_youtubeBlockOn) optSub += L"YouTube";
        if (m_stealthOn) { if (!optSub.empty()) optSub += L" \u2022 "; optSub += L"Stealth"; }
        if (m_skipTimersOn) { if (!optSub.empty()) optSub += L" \u2022 "; optSub += L"Skip timers"; }
        if (optSub.empty()) optSub = L"Filters & extra protections";

        SelectObject(hdc, m_subFont);
        SetTextColor(hdc, kTextMuted);
        RECT oSub{ m_optionsEntryRect.left + Scale(16), m_optionsEntryRect.top + Scale(29), m_optionsEntryRect.right - Scale(34), m_optionsEntryRect.bottom - Scale(7) };
        DrawTextW(hdc, optSub.c_str(), -1, &oSub, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

        RECT oChev{ m_optionsEntryRect.right - Scale(28), m_optionsEntryRect.top, m_optionsEntryRect.right - Scale(10), m_optionsEntryRect.bottom };
        SelectObject(hdc, m_smallIconFont);
        SetTextColor(hdc, kTextMuted);
        DrawTextW(hdc, L"\uE76C", 1, &oChev, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    RestoreDC(hdc, savedBody);

    // Sticky header bar above scrolled cards
    RECT hdrBg = m_rightSide ? RECT{ 1, 0, w, bodyTop } : RECT{ 0, 0, w - 1, bodyTop };
    FillRect(hdc, &hdrBg, m_bgBrush);
    if (m_optionsMode) {
        if (m_hovered == HitZone::Back) {
            FillSmoothRoundRect(hdc, m_backRect, static_cast<float>(Scale(8)), kCardHover);
        }
        SelectObject(hdc, m_smallIconFont);
        SetTextColor(hdc, m_hovered == HitZone::Back ? kTextPrimary : kTextMuted);
        DrawTextW(hdc, L"\uE72B", 1, &m_backRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    SelectObject(hdc, m_headerFont);
    SetTextColor(hdc, kTextPrimary);
    RECT titleRc{ m_optionsMode ? (m_backRect.right + Scale(8)) : Scale(16), Scale(12), w - Scale(52), Scale(42) };
    DrawTextW(hdc, m_optionsMode ? L"Shield Options" : L"Ad Blocking", -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    if (m_hovered == HitZone::Close) {
        FillSmoothRoundRect(hdc, m_closeRect, static_cast<float>(Scale(8)), kCardHover);
    }
    SelectObject(hdc, m_smallIconFont);
    SetTextColor(hdc, m_hovered == HitZone::Close ? kTextPrimary : kTextMuted);
    DrawTextW(hdc, L"\uE711", 1, &m_closeRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, oldFont);
    SelectObject(hdc, oldPen);
    m_buf.End(screenDc, w, h);
}

LRESULT CALLBACK ShieldPanel::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    ShieldPanel* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<ShieldPanel*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<ShieldPanel*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) return self->HandleMessage(hwnd, msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT ShieldPanel::HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_SHIELD_AUDIT_DONE: {
            auto* payload = reinterpret_cast<AuditJobPayload*>(lParam);
            if (payload) {
                if (payload->seq == m_auditSeq.load()) {
                    m_audit = std::move(payload->audit);
                    if (IsVisible()) InvalidateRect(hwnd, nullptr, FALSE);
                }
                delete payload;
            }
            return 0;
        }

        case WM_ACTIVATE:
            if (LOWORD(wParam) == WA_INACTIVE) Hide();
            return 0;

        case WM_KILLFOCUS:
            Hide();
            return 0;

        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                if (m_optionsMode) {
                    m_optionsMode = false;
                    m_scrollY = 0;
                    m_hovered = HitZone::None;
                    ComputeLayout();
                    InvalidateRect(hwnd, nullptr, FALSE);
                } else {
                    Hide();
                }
                return 0;
            }
            break;

        case WM_MOUSEWHEEL: {
            int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            int step = MulDiv(delta, Scale(44), WHEEL_DELTA);
            if (step == 0 && delta != 0) step = (delta > 0 ? Scale(12) : -Scale(12));
            m_scrollY = (std::clamp)(m_scrollY - step, 0, m_maxScrollY);
            ComputeLayout();
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        case WM_MOUSEMOVE: {
            int x = static_cast<short>(LOWORD(lParam));
            int y = static_cast<short>(HIWORD(lParam));
            HitZone hit = HitTest(x, y);
            if (hit != m_hovered) {
                m_hovered = hit;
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
            if (m_hovered != HitZone::None) {
                m_hovered = HitZone::None;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;

        case WM_LBUTTONUP: {
            int x = static_cast<short>(LOWORD(lParam));
            int y = static_cast<short>(HIWORD(lParam));
            HitZone hit = HitTest(x, y);
            if (hit == HitZone::Close) {
                Hide();
            } else if (hit == HitZone::Back) {
                m_optionsMode = false;
                m_scrollY = 0;
                m_hovered = HitZone::None;
                ResetOneUiTogglesForWindow(m_hwnd);
                ComputeLayout();
                InvalidateRect(hwnd, nullptr, FALSE);
            } else if (hit == HitZone::OptionsEntry) {
                m_optionsMode = true;
                m_scrollY = 0;
                m_hovered = HitZone::None;
                ResetOneUiTogglesForWindow(m_hwnd);
                ComputeLayout();
                InvalidateRect(hwnd, nullptr, FALSE);
            } else if (hit == HitZone::MasterToggle && !m_host.empty()) {
                if (m_onToggle) m_onToggle();
            } else if (hit == HitZone::YouTubeToggle) {
                if (m_onToggleYouTube) m_onToggleYouTube();
            } else if (hit == HitZone::StealthToggle) {
                if (m_onToggleStealth) m_onToggleStealth();
            } else if (hit == HitZone::SkipTimersToggle) {
                if (m_onToggleSkipTimers) m_onToggleSkipTimers();
            } else if (hit == HitZone::UpdateRow && !m_updating) {
                if (m_onUpdate) m_onUpdate();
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
