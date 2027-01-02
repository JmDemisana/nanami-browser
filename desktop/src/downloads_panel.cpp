#include "downloads_panel.h"
#include "browser_store.h"

#include <algorithm>
#include <cstdio>

namespace {

constexpr wchar_t kDownloadsPanelClass[] = L"NanamiDownloadsSlideout";
constexpr UINT_PTR kLiveRefreshTimerId = 901;
constexpr UINT_PTR kCopyResetTimerId = 902;

constexpr COLORREF kPanelBg = RGB(0x0D, 0x0E, 0x12);
constexpr COLORREF kCardBg = RGB(0x19, 0x1B, 0x22);
constexpr COLORREF kCardHover = RGB(0x22, 0x25, 0x2F);
constexpr COLORREF kActiveBg = RGB(0x16, 0x23, 0x39);
constexpr COLORREF kDividerCol = RGB(0x26, 0x29, 0x34);
constexpr COLORREF kOneUiBlue = RGB(0x3E, 0x91, 0xFF);
constexpr COLORREF kTrackBg = RGB(0x2A, 0x2F, 0x3D);
constexpr COLORREF kPillBg = RGB(0x24, 0x28, 0x34);
constexpr COLORREF kPillAccentBg = RGB(0x1D, 0x32, 0x52);
constexpr COLORREF kGreenFg = RGB(0x3E, 0xCF, 0x8E);
constexpr COLORREF kAmberFg = RGB(0xF5, 0xB8, 0x41);
constexpr COLORREF kRedFg = RGB(0xFF, 0x6B, 0x6B);
constexpr COLORREF kTextPrimary = RGB(0xF5, 0xF6, 0xFA);
constexpr COLORREF kTextMuted = RGB(0x90, 0x97, 0xAA);

HFONT CreateDlFluentFont(int px) {
    return NanamiCreateIconFont(px);
}

std::wstring FormatBytes(int64_t bytes) {
    if (bytes <= 0) return L"0 B";
    wchar_t buf[48]{};
    if (bytes >= 1024LL * 1024 * 1024) {
        swprintf_s(buf, L"%.2f GB", static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0));
    } else if (bytes >= 1024LL * 1024) {
        swprintf_s(buf, L"%.1f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
    } else if (bytes >= 1024LL) {
        swprintf_s(buf, L"%.0f KB", static_cast<double>(bytes) / 1024.0);
    } else {
        swprintf_s(buf, L"%lld B", static_cast<long long>(bytes));
    }
    return buf;
}

std::wstring FormatSpeed(double bps) {
    if (bps < 1024.0) return L"";
    wchar_t buf[48]{};
    if (bps >= 1024.0 * 1024.0) {
        swprintf_s(buf, L"%.1f MB/s", bps / (1024.0 * 1024.0));
    } else {
        swprintf_s(buf, L"%.0f KB/s", bps / 1024.0);
    }
    return buf;
}

void ClassifyYouTubeUrl(const std::wstring& rawUrl, bool& outIsVideo, bool& outIsMusic) {
    outIsVideo = false;
    outIsMusic = false;
    if (rawUrl.empty()) return;
    std::wstring low = rawUrl;
    for (auto& c : low) c = static_cast<wchar_t>(towlower(c));
    size_t scheme = low.find(L"://");
    if (scheme == std::wstring::npos) return;
    std::wstring after = low.substr(scheme + 3);
    size_t slash = after.find(L'/');
    std::wstring host = (slash == std::wstring::npos) ? after : after.substr(0, slash);
    std::wstring pathAndQuery = (slash == std::wstring::npos) ? L"" : after.substr(slash);

    bool hasWatchV = (pathAndQuery.rfind(L"/watch", 0) == 0) &&
        (pathAndQuery.find(L"?v=") != std::wstring::npos || pathAndQuery.find(L"&v=") != std::wstring::npos);

    if (host == L"music.youtube.com") {
        if (hasWatchV) outIsMusic = true;
        return;
    }
    if (host == L"youtube.com" || host == L"www.youtube.com" || host == L"m.youtube.com") {
        if (hasWatchV || pathAndQuery.rfind(L"/shorts/", 0) == 0 || pathAndQuery.rfind(L"/live/", 0) == 0) {
            outIsVideo = true;
        }
        return;
    }
    if (host == L"youtu.be") {
        if (pathAndQuery.size() > 2 && pathAndQuery[0] == L'/' && pathAndQuery[1] != L'?') {
            outIsVideo = true;
        }
    }
}

} // namespace

DownloadsPanel::DownloadsPanel(
    DownloadManager& manager,
    ActionCallback onAction,
    FooterCallback onFooter,
    YouTubeCallback onYouTube,
    SeedToggleCallback onSeedToggle,
    SingleNodeToggleCallback onSingleNodeToggle,
    AskLocationToggleCallback onAskLocationToggle,
    ChangeFolderCallback onChangeFolder,
    DismissCallback onDismiss
)
    : m_manager(manager),
      m_onAction(std::move(onAction)),
      m_onFooter(std::move(onFooter)),
      m_onYouTube(std::move(onYouTube)),
      m_onSeedToggle(std::move(onSeedToggle)),
      m_onSingleNodeToggle(std::move(onSingleNodeToggle)),
      m_onAskLocationToggle(std::move(onAskLocationToggle)),
      m_onChangeFolder(std::move(onChangeFolder)),
      m_onDismiss(std::move(onDismiss)) {}

DownloadsPanel::~DownloadsPanel() {
    if (m_hwnd) {
        DestroyWindow(m_hwnd);
        m_hwnd = nullptr;
    }
    if (m_headerFont) DeleteObject(m_headerFont);
    if (m_titleFont) DeleteObject(m_titleFont);
    if (m_subFont) DeleteObject(m_subFont);
    if (m_btnFont) DeleteObject(m_btnFont);
    if (m_smallIconFont) DeleteObject(m_smallIconFont);
    if (m_cardIconFont) DeleteObject(m_cardIconFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_divBrush) DeleteObject(m_divBrush);
}

int DownloadsPanel::Scale(int px) const {
    return MulDiv(px, static_cast<int>(m_dpi), 96);
}

void DownloadsPanel::RebuildResources() {
    if (m_resDpi == m_dpi && m_headerFont) return;
    m_resDpi = m_dpi;

    if (m_headerFont) DeleteObject(m_headerFont);
    if (m_titleFont) DeleteObject(m_titleFont);
    if (m_subFont) DeleteObject(m_subFont);
    if (m_btnFont) DeleteObject(m_btnFont);
    if (m_smallIconFont) DeleteObject(m_smallIconFont);
    if (m_cardIconFont) DeleteObject(m_cardIconFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_divBrush) DeleteObject(m_divBrush);

    m_headerFont = CreateFontW(-Scale(17), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_titleFont = CreateFontW(-Scale(13), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_subFont = CreateFontW(-Scale(11), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_btnFont = CreateFontW(-Scale(11), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_smallIconFont = CreateDlFluentFont(Scale(11));
    m_cardIconFont = CreateDlFluentFont(Scale(13));

    m_bgBrush = CreateSolidBrush(kPanelBg);
    m_divBrush = CreateSolidBrush(kDividerCol);
}

bool DownloadsPanel::Create(HINSTANCE hInstance, HWND owner) {
    m_owner = owner;
    m_dpi = GetDpiForWindow(owner);
    if (m_dpi == 0) m_dpi = 96;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DROPSHADOW;
    wc.lpfnWndProc = DownloadsPanel::WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kDownloadsPanelClass;
    RegisterClassExW(&wc);

    m_hwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW,
        kDownloadsPanelClass,
        L"",
        WS_POPUP | WS_CLIPCHILDREN,
        0, 0, Scale(322), Scale(520),
        owner, nullptr, hInstance, this
    );
    if (!m_hwnd) return false;
    RebuildResources();
    return true;
}

void DownloadsPanel::Reposition(int railWidthPx) {
    if (!m_hwnd || !m_owner) return;
    m_railWidth = railWidthPx;
    m_dpi = GetDpiForWindow(m_owner);
    if (m_dpi == 0) m_dpi = 96;
    RebuildResources();

    RECT client{};
    GetClientRect(m_owner, &client);
    int panelW = (std::min)(Scale(324), (std::max)(Scale(250), static_cast<int>(client.right - client.left) - railWidthPx - Scale(24)));
    int panelH = (std::max)(Scale(300), static_cast<int>(client.bottom - client.top));
    POINT topLeft{ m_rightSide ? ((client.right - client.left) - railWidthPx - 1 - panelW) : (railWidthPx + 1), 0 };
    ClientToScreen(m_owner, &topLeft);

    SetWindowPos(m_hwnd, HWND_TOP, topLeft.x, topLeft.y, panelW, panelH, SWP_NOACTIVATE);
    ComputeLayout();
}

void DownloadsPanel::UpdateTimerState() {
    if (!m_hwnd) return;
    if (IsVisible() && m_manager.HasActiveDownloads()) {
        SetTimer(m_hwnd, kLiveRefreshTimerId, 120, nullptr);
    } else {
        KillTimer(m_hwnd, kLiveRefreshTimerId);
    }
}

void DownloadsPanel::SetPageContext(const std::wstring& url, const std::wstring&) {
    ClassifyYouTubeUrl(url, m_isYtVideo, m_isYtMusic);
    if (IsVisible()) {
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }
}

void DownloadsPanel::SetSeedTorrentsOnWifi(bool enabled) {
    m_seedOnWifi = enabled;
    m_seedNetOk = m_manager.IsWifiUnmeteredForSeeding();
    if (IsVisible()) {
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }
}

void DownloadsPanel::SetSingleNodeMode(bool enabled) {
    m_singleNode = enabled;
    if (IsVisible()) {
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }
}

void DownloadsPanel::SetAskLocation(bool enabled) {
    m_askLocation = enabled;
    if (IsVisible()) {
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }
}

void DownloadsPanel::SetDownloadLocationInfo(const std::wstring& folderPath, bool isCustom) {
    m_downloadFolderPath = folderPath;
    m_hasCustomFolder = isCustom;
    if (IsVisible()) {
        ComputeLayout();
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }
}

void DownloadsPanel::SetRecapturingDownloadId(int id) {
    m_recapturingId = id;
    if (IsVisible()) {
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }
}

void DownloadsPanel::ShowConfirm(
    const std::wstring& title,
    const std::wstring& body,
    const std::wstring& confirmLabel,
    std::function<void(bool)> onDecision,
    bool destructive
) {
    if (!m_hwnd) {
        if (onDecision) onDecision(false);
        return;
    }
    m_confirmTitle = title;
    m_confirmBody = body;
    m_confirmPrimary = confirmLabel.empty() ? L"Confirm" : confirmLabel;
    m_confirmCallback = std::move(onDecision);
    m_confirmDestructive = destructive;
    m_confirmOpen = true;
    m_confirmHover = 0;
    m_hoveredSpecial = 0;
    m_hoveredCard = -1;
    m_hoveredCardBtn = -1;
    ComputeConfirmLayout();
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void DownloadsPanel::DismissConfirm(bool confirmed) {
    if (!m_confirmOpen) return;
    auto cb = std::move(m_confirmCallback);
    m_confirmCallback = nullptr;
    m_confirmOpen = false;
    m_confirmHover = 0;
    m_confirmTitle.clear();
    m_confirmBody.clear();
    m_confirmPrimary.clear();
    if (cb) cb(confirmed);
    if (IsVisible()) {
        RefreshLive();
    }
}

void DownloadsPanel::ComputeConfirmLayout() {
    if (!m_hwnd || !m_confirmOpen) return;
    RECT rc{};
    GetClientRect(m_hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    int margin = Scale(14);
    int cardW = (std::max)(Scale(220), w - margin * 2);
    int pad = Scale(16);
    int btnH = Scale(34);
    int bodyH = Scale(36);

    if (m_subFont && !m_confirmBody.empty()) {
        HDC hdc = GetDC(m_hwnd);
        if (hdc) {
            HGDIOBJ oldF = SelectObject(hdc, m_subFont);
            RECT calc{ 0, 0, cardW - pad * 2, 0 };
            DrawTextW(hdc, m_confirmBody.c_str(), -1, &calc, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_CALCRECT | DT_NOPREFIX);
            SelectObject(hdc, oldF);
            ReleaseDC(m_hwnd, hdc);
            bodyH = (std::clamp)(static_cast<int>(calc.bottom - calc.top) + Scale(4), Scale(22), Scale(150));
        }
    }

    int cardH = pad + Scale(22) + Scale(8) + bodyH + Scale(16) + btnH + pad;
    int cardX = (w - cardW) / 2;
    int cardY = (std::max)(Scale(52), (h - cardH) / 2);
    m_confirmCardRect = { cardX, cardY, cardX + cardW, cardY + cardH };

    int gap = Scale(8);
    int btnW = (cardW - pad * 2 - gap) / 2;
    int btnY = m_confirmCardRect.bottom - pad - btnH;
    m_confirmCancelRect = { m_confirmCardRect.left + pad, btnY, m_confirmCardRect.left + pad + btnW, btnY + btnH };
    m_confirmPrimaryRect = { m_confirmCancelRect.right + gap, btnY, m_confirmCardRect.right - pad, btnY + btnH };
}

void DownloadsPanel::PaintConfirmOverlay(HDC hdc, int w, int h) {
    if (!m_confirmOpen) return;
    ComputeConfirmLayout();
    FlushNanamiDWrite();

    {
        Gdiplus::Graphics g(hdc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        Gdiplus::SolidBrush scrim(Gdiplus::Color(180, 6, 7, 10));
        g.FillRectangle(&scrim, 0, 0, w, h);
    }

    // Card background + subtle border
    RECT borderRc{ m_confirmCardRect.left - 1, m_confirmCardRect.top - 1, m_confirmCardRect.right + 1, m_confirmCardRect.bottom + 1 };
    FillSmoothRoundRect(hdc, borderRc, static_cast<float>(Scale(17)), RGB(0x32, 0x37, 0x48));
    FillSmoothRoundRect(hdc, m_confirmCardRect, static_cast<float>(Scale(16)), RGB(0x16, 0x18, 0x20));

    int pad = Scale(16);
    SelectObject(hdc, m_titleFont);
    SetTextColor(hdc, kTextPrimary);
    RECT titleRc{ m_confirmCardRect.left + pad, m_confirmCardRect.top + pad, m_confirmCardRect.right - pad, m_confirmCardRect.top + pad + Scale(22) };
    DrawTextW(hdc, m_confirmTitle.c_str(), -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    SelectObject(hdc, m_subFont);
    SetTextColor(hdc, RGB(0xB8, 0xBF, 0xD2));
    RECT bodyRc{ m_confirmCardRect.left + pad, titleRc.bottom + Scale(8), m_confirmCardRect.right - pad, m_confirmCancelRect.top - Scale(12) };
    DrawTextW(hdc, m_confirmBody.c_str(), -1, &bodyRc, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX);

    COLORREF cancelBg = (m_confirmHover == 1) ? RGB(0x30, 0x35, 0x45) : RGB(0x24, 0x28, 0x35);
    COLORREF primaryBg = m_confirmDestructive
        ? ((m_confirmHover == 2) ? RGB(0xEA, 0x4A, 0x4A) : RGB(0xD6, 0x3B, 0x3B))
        : ((m_confirmHover == 2) ? RGB(0x4E, 0x9C, 0xFF) : kOneUiBlue);

    FillSmoothRoundRect(hdc, m_confirmCancelRect, static_cast<float>(Scale(10)), cancelBg);
    FillSmoothRoundRect(hdc, m_confirmPrimaryRect, static_cast<float>(Scale(10)), primaryBg);

    SelectObject(hdc, m_btnFont);
    SetTextColor(hdc, kTextPrimary);
    RECT cRc = m_confirmCancelRect;
    DrawTextW(hdc, L"Cancel", -1, &cRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SetTextColor(hdc, RGB(0xFF, 0xFF, 0xFF));
    RECT pRc = m_confirmPrimaryRect;
    DrawTextW(hdc, m_confirmPrimary.c_str(), -1, &pRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
}

void DownloadsPanel::Show(int railWidthPx, const std::wstring& currentUrl, const std::wstring& currentTitle) {
    if (!m_hwnd) return;
    if (IsWindowVisible(m_hwnd)) {
        Hide();
        return;
    }
    SetPageContext(currentUrl, currentTitle);
    m_manager.RefreshNow();
    m_seedOnWifi = m_manager.IsSeedTorrentsOnWifiEnabled();
    m_singleNode = m_manager.IsSingleNodeModeEnabled();
    m_seedNetOk = m_manager.IsWifiUnmeteredForSeeding();
    m_askLocation = LoadAskDownloadLocation();
    {
        std::wstring activeDir = m_manager.GetDownloadsFolder();
        std::wstring customDir = LoadCustomDownloadsFolder();
        m_downloadFolderPath = activeDir;
        m_hasCustomFolder = !customDir.empty() && _wcsicmp(customDir.c_str(), activeDir.c_str()) == 0;
    }
    m_items = m_manager.GetSnapshots();
    m_optionsMode = false;
    m_optionsScroll = 0;
    m_scrollOffset = 0;
    m_hoveredSpecial = 0;
    m_hoveredCard = -1;
    m_hoveredCardBtn = -1;
    m_copiedCardId = 0;
    m_confirmOpen = false;
    m_confirmCallback = nullptr;
    m_confirmHover = 0;
    KillTimer(m_hwnd, kCopyResetTimerId);
    m_isHiding = false;
    Reposition(railWidthPx);

    AnimateWindow(m_hwnd, 110, AW_SLIDE | (m_rightSide ? AW_HOR_NEGATIVE : AW_HOR_POSITIVE));
    if (!IsWindowVisible(m_hwnd)) ShowWindow(m_hwnd, SW_SHOW);
    SetForegroundWindow(m_hwnd);
    SetFocus(m_hwnd);
    UpdateTimerState();
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void DownloadsPanel::RefreshLive() {
    if (!IsVisible()) return;
    m_seedOnWifi = m_manager.IsSeedTorrentsOnWifiEnabled();
    m_singleNode = m_manager.IsSingleNodeModeEnabled();
    m_seedNetOk = m_manager.IsWifiUnmeteredForSeeding();
    m_askLocation = LoadAskDownloadLocation();
    {
        std::wstring activeDir = m_manager.GetDownloadsFolder();
        std::wstring customDir = LoadCustomDownloadsFolder();
        m_downloadFolderPath = activeDir;
        m_hasCustomFolder = !customDir.empty() && _wcsicmp(customDir.c_str(), activeDir.c_str()) == 0;
    }
    m_items = m_manager.GetSnapshots();
    ComputeLayout();
    // Re-hit-test cursor so hover tooltips never stick on wrong buttons after status/order updates
    if (!m_confirmOpen && !m_optionsMode && m_hoveredCard >= 0) {
        POINT pt{};
        if (GetCursorPos(&pt) && ScreenToClient(m_hwnd, &pt)) {
            int newCard = -1;
            int newBtn = -1;
            if (pt.x >= m_listViewport.left && pt.x <= m_listViewport.right &&
                pt.y >= m_listViewport.top && pt.y <= m_listViewport.bottom) {
                for (size_t i = 0; i < m_cards.size(); ++i) {
                    for (size_t k = 0; k < m_cards[i].actions.size(); ++k) {
                        const RECT& r = m_cards[i].actions[k].rect;
                        if (pt.x >= r.left && pt.x <= r.right && pt.y >= r.top && pt.y <= r.bottom) {
                            newCard = static_cast<int>(i);
                            newBtn = static_cast<int>(k);
                            break;
                        }
                    }
                    if (newCard >= 0) break;
                }
            }
            m_hoveredCard = newCard;
            m_hoveredCardBtn = newBtn;
        } else {
            m_hoveredCard = -1;
            m_hoveredCardBtn = -1;
        }
    }
    UpdateTimerState();
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void DownloadsPanel::Hide() {
    if (!m_hwnd || !IsWindowVisible(m_hwnd) || m_isHiding) return;
    m_isHiding = true;
    KillTimer(m_hwnd, kLiveRefreshTimerId);
    KillTimer(m_hwnd, kCopyResetTimerId);
    m_copiedCardId = 0;
    m_confirmOpen = false;
    m_confirmCallback = nullptr;
    m_confirmHover = 0;
    m_lastHideTick = GetTickCount64();
    AnimateWindow(m_hwnd, 95, AW_HIDE | AW_SLIDE | (m_rightSide ? AW_HOR_POSITIVE : AW_HOR_NEGATIVE));
    if (IsWindowVisible(m_hwnd)) ShowWindow(m_hwnd, SW_HIDE);
    m_optionsMode = false;
    m_lastHideTick = GetTickCount64();
    if (m_onDismiss) m_onDismiss();
    m_isHiding = false;
}

bool DownloadsPanel::IsVisible() const {
    return m_hwnd && IsWindowVisible(m_hwnd);
}

void DownloadsPanel::ComputeLayout() {
    RECT rc{};
    GetClientRect(m_hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    int pad = Scale(14);

    int closeSz = Scale(28);
    m_closeRect = { w - pad - closeSz, Scale(12), w - pad, Scale(12) + closeSz };
    m_backRect = { pad, Scale(12), pad + closeSz, Scale(12) + closeSz };

    m_ytCardRect = {};
    m_ytMp4Rect = {};
    m_ytM4aRect = {};
    m_ytMp3Rect = {};
    m_folderCardRect = {};
    m_folderBtnRect = {};
    m_changeFolderBtnRect = {};
    m_resetFolderBtnRect = {};
    m_askLocationCardRect = {};
    m_singleNodeCardRect = {};
    m_seedCardRect = {};
    m_clearBtnRect = {};
    m_optionsEntryRect = {};

    if (m_optionsMode) {
        m_cards.clear();
        m_listViewport = { 0, Scale(52), w, h };

        int y = Scale(58) - m_optionsScroll;
        int startY = y;

        // Downloads folder card (path + Open folder + Change location + optional Reset)
        int fCardH = m_hasCustomFolder ? Scale(118) : Scale(86);
        m_folderCardRect = { pad, y, w - pad, y + fCardH };
        int fInnerL = m_folderCardRect.left + Scale(10);
        int fInnerR = m_folderCardRect.right - Scale(10);
        int fBtnH = Scale(28);
        int fGap = Scale(7);
        int fHalfW = (fInnerR - fInnerL - fGap) / 2;
        int fRow1Top = m_folderCardRect.top + Scale(48);
        m_folderBtnRect = { fInnerL, fRow1Top, fInnerL + fHalfW, fRow1Top + fBtnH };
        m_changeFolderBtnRect = { m_folderBtnRect.right + fGap, fRow1Top, fInnerR, fRow1Top + fBtnH };
        if (m_hasCustomFolder) {
            int fRow2Top = fRow1Top + fBtnH + Scale(6);
            m_resetFolderBtnRect = { fInnerL, fRow2Top, fInnerR, fRow2Top + Scale(26) };
        }
        y += fCardH + Scale(10);

        int toggleH = Scale(46);
        m_askLocationCardRect = { pad, y, w - pad, y + toggleH };
        y += toggleH + Scale(8);

        m_singleNodeCardRect = { pad, y, w - pad, y + toggleH };
        y += toggleH + Scale(8);

        m_seedCardRect = { pad, y, w - pad, y + toggleH };
        y += toggleH + Scale(10);

        // YouTube / YouTube Music card inside Options
        int ytCardH = Scale(94);
        m_ytCardRect = { pad, y, w - pad, y + ytCardH };
        int ytInnerL = m_ytCardRect.left + Scale(10);
        int ytInnerR = m_ytCardRect.right - Scale(10);
        int ytBtnH = Scale(28);
        int ytGap = Scale(7);
        m_ytMp4Rect = { ytInnerL, m_ytCardRect.top + Scale(24), ytInnerR, m_ytCardRect.top + Scale(24) + ytBtnH };
        int row2Top = m_ytMp4Rect.bottom + ytGap;
        int halfW = (ytInnerR - ytInnerL - ytGap) / 2;
        m_ytM4aRect = { ytInnerL, row2Top, ytInnerL + halfW, row2Top + ytBtnH };
        m_ytMp3Rect = { m_ytM4aRect.right + ytGap, row2Top, ytInnerR, row2Top + ytBtnH };
        y += ytCardH + Scale(10);

        m_clearBtnRect = { pad, y, w - pad, y + Scale(34) };
        y += Scale(34) + Scale(14);

        int totalH = y - startY;
        int viewH = (std::max)(1, static_cast<int>(m_listViewport.bottom - m_listViewport.top));
        m_optionsMaxScroll = (std::max)(0, totalH - viewH);
        int prevScroll = m_optionsScroll;
        m_optionsScroll = (std::clamp)(m_optionsScroll, 0, m_optionsMaxScroll);
        if (m_optionsScroll != prevScroll) {
            int dy = prevScroll - m_optionsScroll;
            OffsetRect(&m_folderCardRect, 0, dy);
            OffsetRect(&m_folderBtnRect, 0, dy);
            OffsetRect(&m_changeFolderBtnRect, 0, dy);
            if (m_hasCustomFolder) OffsetRect(&m_resetFolderBtnRect, 0, dy);
            OffsetRect(&m_askLocationCardRect, 0, dy);
            OffsetRect(&m_singleNodeCardRect, 0, dy);
            OffsetRect(&m_seedCardRect, 0, dy);
            OffsetRect(&m_ytCardRect, 0, dy);
            OffsetRect(&m_ytMp4Rect, 0, dy);
            OffsetRect(&m_ytM4aRect, 0, dy);
            OffsetRect(&m_ytMp3Rect, 0, dy);
            OffsetRect(&m_clearBtnRect, 0, dy);
        }
        return;
    }

    int listTop = Scale(52);
    int footerH = Scale(62);
    m_listViewport = { 0, listTop, w, h - footerH };

    m_cards.clear();
    int y = m_listViewport.top + Scale(6) - m_scrollOffset;
    int totalH = Scale(12);
    int gap = Scale(10);

    for (const auto& item : m_items) {
        bool hasBar = (item.status == DownloadStatus::Connecting ||
                       item.status == DownloadStatus::Downloading ||
                       item.status == DownloadStatus::Paused);
        bool canRecapture = !item.isTorrent && !item.isYouTube &&
            (item.status != DownloadStatus::Completed || item.fileMissing);
        bool isRecapturing = canRecapture && (m_recapturingId == item.id && item.id > 0);
        bool copied = (m_copiedCardId == item.id && item.id > 0);
        bool hasPath = !item.savePath.empty();
        int cardH = hasBar ? Scale(98) : Scale(85);

        CardLayout c;
        c.id = item.id;
        c.cardRect = { pad, y, w - pad, y + cardH };
        c.fileMissing = item.fileMissing;
        c.isSeeding = item.isSeeding;

        auto pushAction = [&](int kind, const wchar_t* glyph, const wchar_t* tip, bool accent = false, bool danger = false, bool active = false) {
            CardAction a;
            a.actionKind = kind;
            a.glyph = glyph;
            a.tip = tip;
            a.accent = accent;
            a.danger = danger;
            a.active = active;
            c.actions.push_back(a);
        };

        if (item.status == DownloadStatus::Connecting || item.status == DownloadStatus::Downloading) {
            if (!item.isYouTube) {
                pushAction(1, L"\uE769", L"Pause", true);
            }
            if (canRecapture) {
                pushAction(11, L"\uE71B", isRecapturing ? L"Cancel link recapture" : L"Recapture link", false, false, isRecapturing);
            }
            if (hasPath) {
                pushAction(8, copied ? L"\uE73E" : L"\uE8C8", copied ? L"Copied path" : L"Copy path");
            }
            pushAction(3, L"\uE711", L"Cancel", false, true);
        } else if (item.status == DownloadStatus::Paused) {
            pushAction(2, L"\uE768", L"Resume", true);
            if (canRecapture) {
                pushAction(11, L"\uE71B", isRecapturing ? L"Cancel link recapture" : L"Recapture link", false, false, isRecapturing);
            }
            if (hasPath) {
                pushAction(8, copied ? L"\uE73E" : L"\uE8C8", copied ? L"Copied path" : L"Copy path");
            }
            pushAction(3, L"\uE711", L"Cancel", false, true);
        } else if (item.status == DownloadStatus::Completed && !item.fileMissing) {
            pushAction(5, L"\uE8A7", L"Open", true);
            if (item.isSeeding) {
                pushAction(1, L"\uE71A", L"Stop seeding");
            }
            pushAction(6, L"\uE8B7", L"Show in folder");
            if (hasPath) {
                pushAction(8, copied ? L"\uE73E" : L"\uE8C8", copied ? L"Copied path" : L"Copy path");
                pushAction(9, L"\uE74D", L"Delete file (Shift: forever)", false, true);
            }
            pushAction(7, L"\uE711", L"Remove");
        } else if (item.status == DownloadStatus::Completed && item.fileMissing) {
            pushAction(4, L"\uE72C", L"Re-download", true);
            if (canRecapture) {
                pushAction(11, L"\uE71B", isRecapturing ? L"Cancel link recapture" : L"Recapture link", false, false, isRecapturing);
            }
            pushAction(7, L"\uE711", L"Remove");
        } else {
            pushAction(4, L"\uE72C", L"Retry", true);
            if (canRecapture) {
                pushAction(11, L"\uE71B", isRecapturing ? L"Cancel link recapture" : L"Recapture link", false, false, isRecapturing);
            }
            pushAction(7, L"\uE711", L"Remove");
        }

        int btnH = Scale(28);
        int btnGap = Scale(6);
        int btnY = c.cardRect.bottom - Scale(9) - btnH;
        int innerL = c.cardRect.left + Scale(12);
        int innerR = c.cardRect.right - Scale(12);
        int count = static_cast<int>(c.actions.size());
        if (count > 0) {
            int totalW = innerR - innerL;
            int btnW = (totalW - btnGap * (count - 1)) / count;
            int ax = innerL;
            for (int k = 0; k < count; ++k) {
                int right = (k == count - 1) ? innerR : (ax + btnW);
                c.actions[static_cast<size_t>(k)].rect = { ax, btnY, right, btnY + btnH };
                ax = right + btnGap;
            }
        }

        m_cards.push_back(std::move(c));
        y += cardH + gap;
        totalH += cardH + gap;
    }

    int viewH = m_listViewport.bottom - m_listViewport.top;
    m_maxScroll = (std::max)(0, totalH - viewH);
    int prevScroll = m_scrollOffset;
    if (m_scrollOffset > m_maxScroll) m_scrollOffset = m_maxScroll;
    if (m_scrollOffset < 0) m_scrollOffset = 0;
    if (m_scrollOffset != prevScroll) {
        int dy = prevScroll - m_scrollOffset;
        for (auto& c : m_cards) {
            OffsetRect(&c.cardRect, 0, dy);
            for (auto& act : c.actions) {
                OffsetRect(&act.rect, 0, dy);
            }
        }
    }

    m_optionsEntryRect = { pad, h - footerH + Scale(8), w - pad, h - Scale(10) };
}

void DownloadsPanel::Paint(HDC screenDc) {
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

    auto drawYtBtn = [&](const RECT& r, const wchar_t* label, bool enabled, bool hovered) {
        COLORREF bg = !enabled ? RGB(0x14, 0x16, 0x1C) : (hovered ? kCardHover : kPillAccentBg);
        COLORREF fg = !enabled ? RGB(0x55, 0x5B, 0x6C) : kOneUiBlue;
        FillSmoothRoundRect(hdc, r, static_cast<float>(Scale(8)), bg);
        SelectObject(hdc, m_btnFont);
        SetTextColor(hdc, fg);
        RECT tr = r;
        DrawTextW(hdc, label, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    };

    auto drawToggleCard = [&](const RECT& cardRc, bool checked, bool hovered, const wchar_t* title, const wchar_t* sub, COLORREF subColor) {
        COLORREF cardBg = checked ? (hovered ? RGB(0x1C, 0x2B, 0x45) : kActiveBg)
                                  : (hovered ? kCardHover : kCardBg);
        FillSmoothRoundRect(hdc, cardRc, static_cast<float>(Scale(14)), cardBg);
        int swW = Scale(34);
        int swH = Scale(18);
        int swRight = cardRc.right - Scale(12);
        int swTop = cardRc.top + ((cardRc.bottom - cardRc.top) - swH) / 2;
        RECT swTrack{ swRight - swW, swTop, swRight, swTop + swH };
        FillSmoothRoundRect(hdc, swTrack, static_cast<float>(swH / 2), checked ? kOneUiBlue : kTrackBg);
        int thumbPad = Scale(3);
        int thumbD = swH - thumbPad * 2;
        int thumbX = checked ? (swTrack.right - thumbPad - thumbD) : (swTrack.left + thumbPad);
        RECT swThumb{ thumbX, swTrack.top + thumbPad, thumbX + thumbD, swTrack.top + thumbPad + thumbD };
        FillSmoothRoundRect(hdc, swThumb, static_cast<float>(thumbD / 2), RGB(0xFF, 0xFF, 0xFF));

        SelectObject(hdc, m_btnFont);
        SetTextColor(hdc, checked ? kOneUiBlue : kTextPrimary);
        RECT tRc{ cardRc.left + Scale(12), cardRc.top + Scale(6), swTrack.left - Scale(8), cardRc.top + Scale(23) };
        DrawTextW(hdc, title, -1, &tRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

        SelectObject(hdc, m_subFont);
        SetTextColor(hdc, subColor);
        RECT sRc{ cardRc.left + Scale(12), cardRc.top + Scale(23), swTrack.left - Scale(8), cardRc.bottom - Scale(5) };
        DrawTextW(hdc, sub, -1, &sRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    };

    if (m_optionsMode) {
        // Back button + "Download Options" header
        if (m_hoveredSpecial == 10) {
            FillSmoothRoundRect(hdc, m_backRect, static_cast<float>(Scale(8)), kCardHover);
        }
        SelectObject(hdc, m_smallIconFont);
        SetTextColor(hdc, m_hoveredSpecial == 10 ? kTextPrimary : kTextMuted);
        DrawTextW(hdc, L"\uE72B", 1, &m_backRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        SelectObject(hdc, m_headerFont);
        SetTextColor(hdc, kTextPrimary);
        RECT titleRc{ m_backRect.right + Scale(8), Scale(12), w - Scale(52), Scale(42) };
        DrawTextW(hdc, L"Download Options", -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        if (m_hoveredSpecial == 1) {
            FillSmoothRoundRect(hdc, m_closeRect, static_cast<float>(Scale(8)), kCardHover);
        }
        SelectObject(hdc, m_smallIconFont);
        SetTextColor(hdc, m_hoveredSpecial == 1 ? kTextPrimary : kTextMuted);
        DrawTextW(hdc, L"\uE711", 1, &m_closeRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        int savedOpt = SaveDC(hdc);
        IntersectClipRect(hdc, m_listViewport.left, m_listViewport.top, m_listViewport.right, m_listViewport.bottom);

        // Downloads folder card
        FillSmoothRoundRect(hdc, m_folderCardRect, static_cast<float>(Scale(16)), kCardBg);
        SelectObject(hdc, m_titleFont);
        SetTextColor(hdc, kTextPrimary);
        RECT fTitle{ m_folderCardRect.left + Scale(12), m_folderCardRect.top + Scale(9), m_folderCardRect.right - Scale(12), m_folderCardRect.top + Scale(26) };
        DrawTextW(hdc, L"Downloads folder", -1, &fTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        SelectObject(hdc, m_subFont);
        SetTextColor(hdc, m_hasCustomFolder ? kOneUiBlue : kTextMuted);
        std::wstring shownFolder = m_downloadFolderPath.empty() ? m_manager.GetDownloadsFolder() : m_downloadFolderPath;
        RECT fPath{ m_folderCardRect.left + Scale(12), m_folderCardRect.top + Scale(26), m_folderCardRect.right - Scale(12), m_folderCardRect.top + Scale(43) };
        DrawTextW(hdc, shownFolder.c_str(), -1, &fPath, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_PATH_ELLIPSIS | DT_NOPREFIX);

        FillSmoothRoundRect(hdc, m_folderBtnRect, static_cast<float>(Scale(8)), m_hoveredSpecial == 2 ? kCardHover : kPillBg);
        SelectObject(hdc, m_btnFont);
        SetTextColor(hdc, kTextPrimary);
        RECT fr = m_folderBtnRect;
        DrawTextW(hdc, L"Open folder", -1, &fr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        FillSmoothRoundRect(hdc, m_changeFolderBtnRect, static_cast<float>(Scale(8)), m_hoveredSpecial == 12 ? kCardHover : kPillAccentBg);
        SetTextColor(hdc, kOneUiBlue);
        RECT chgR = m_changeFolderBtnRect;
        DrawTextW(hdc, L"Change location", -1, &chgR, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        if (m_hasCustomFolder) {
            FillSmoothRoundRect(hdc, m_resetFolderBtnRect, static_cast<float>(Scale(8)), m_hoveredSpecial == 13 ? kCardHover : kPillBg);
            SetTextColor(hdc, kTextMuted);
            RECT rstR = m_resetFolderBtnRect;
            DrawTextW(hdc, L"Reset to default Downloads", -1, &rstR, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }

        // Always ask where to save
        drawToggleCard(
            m_askLocationCardRect,
            m_askLocation,
            m_hoveredSpecial == 11,
            L"Always ask where to save",
            m_askLocation ? L"Prompt before starting each download" : L"Save directly to Downloads folder",
            kTextMuted
        );

        // Single-node download
        drawToggleCard(
            m_singleNodeCardRect,
            m_singleNode,
            m_hoveredSpecial == 8,
            L"Single-node download",
            m_singleNode ? L"Single connection (1 part)" : L"Multi-part (up to 8 connections)",
            kTextMuted
        );

        // Seed torrents on non-metered networks
        const wchar_t* seedSub = !m_seedOnWifi
            ? L"Auto-stops seeding when finished"
            : (m_seedNetOk ? L"Seeding downloads on non-metered networks" : L"Paused on metered network");
        drawToggleCard(
            m_seedCardRect,
            m_seedOnWifi,
            m_hoveredSpecial == 7,
            L"Seed on non-metered networks",
            seedSub,
            (m_seedOnWifi && !m_seedNetOk) ? kAmberFg : kTextMuted
        );

        // YouTube / YTM Downloader card
        FillSmoothRoundRect(hdc, m_ytCardRect, static_cast<float>(Scale(16)), kCardBg);
        SelectObject(hdc, m_subFont);
        bool canAudio = (m_isYtVideo || m_isYtMusic);
        SetTextColor(hdc, canAudio ? kOneUiBlue : kTextMuted);
        RECT ytHdrRc{ m_ytCardRect.left + Scale(12), m_ytCardRect.top + Scale(6), m_ytCardRect.right - Scale(12), m_ytCardRect.top + Scale(22) };
        const wchar_t* ytHdrTxt = m_isYtVideo ? L"YouTube video detected" : (m_isYtMusic ? L"YouTube Music detected" : L"Open a YouTube or YTM video to download");
        DrawTextW(hdc, ytHdrTxt, -1, &ytHdrRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        drawYtBtn(m_ytMp4Rect, L"MP4 Video", m_isYtVideo, m_hoveredSpecial == 4);
        drawYtBtn(m_ytM4aRect, L"M4A Audio", canAudio, m_hoveredSpecial == 5);
        drawYtBtn(m_ytMp3Rect, L"MP3 Audio", canAudio, m_hoveredSpecial == 6);

        // Clear finished
        FillSmoothRoundRect(hdc, m_clearBtnRect, static_cast<float>(Scale(10)), m_hoveredSpecial == 3 ? kCardHover : kCardBg);
        SelectObject(hdc, m_btnFont);
        SetTextColor(hdc, kTextMuted);
        RECT cr = m_clearBtnRect;
        DrawTextW(hdc, L"Clear finished downloads", -1, &cr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        RestoreDC(hdc, savedOpt);
        PaintConfirmOverlay(hdc, w, h);
        SelectObject(hdc, oldFont);
        SelectObject(hdc, oldPen);
        m_buf.End(screenDc, w, h);
        return;
    }

    // Main Downloads Header
    SetTextColor(hdc, kTextPrimary);
    RECT titleRc{ Scale(16), Scale(12), w - Scale(52), Scale(42) };
    DrawTextW(hdc, L"Downloads", -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    if (m_hoveredSpecial == 1) {
        FillSmoothRoundRect(hdc, m_closeRect, static_cast<float>(Scale(8)), kCardHover);
    }
    SelectObject(hdc, m_smallIconFont);
    SetTextColor(hdc, m_hoveredSpecial == 1 ? kTextPrimary : kTextMuted);
    DrawTextW(hdc, L"\uE711", 1, &m_closeRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // Scrollable list
    int saved = SaveDC(hdc);
    IntersectClipRect(hdc, m_listViewport.left, m_listViewport.top, m_listViewport.right, m_listViewport.bottom);

    if (m_items.empty()) {
        SelectObject(hdc, m_subFont);
        SetTextColor(hdc, kTextMuted);
        RECT emptyRc{ Scale(18), m_listViewport.top + Scale(48), w - Scale(18), m_listViewport.top + Scale(130) };
        DrawTextW(
            hdc,
            L"No downloads yet.\n\nFiles you download are automatically split into up to 8 fast parallel parts.",
            -1, &emptyRc, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX
        );
    } else {
        for (size_t i = 0; i < m_items.size() && i < m_cards.size(); ++i) {
            const auto& item = m_items[i];
            const auto& lay = m_cards[i];
            if (lay.cardRect.bottom < m_listViewport.top || lay.cardRect.top > m_listViewport.bottom) continue;

            bool isActive = (item.status == DownloadStatus::Connecting || item.status == DownloadStatus::Downloading);
            FillSmoothRoundRect(hdc, lay.cardRect, static_cast<float>(Scale(16)), isActive ? kActiveBg : kCardBg);

            // Full-width filename
            SelectObject(hdc, m_titleFont);
            SetTextColor(hdc, item.fileMissing ? kTextMuted : kTextPrimary);
            RECT nameRc{ lay.cardRect.left + Scale(12), lay.cardRect.top + Scale(9), lay.cardRect.right - Scale(12), lay.cardRect.top + Scale(27) };
            DrawTextW(hdc, item.filename.c_str(), -1, &nameRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

            // Status / Speed / Segments subtitle (or hovered icon action hint)
            std::wstring sub;
            COLORREF subCol = kTextMuted;
            const CardAction* hovAction = nullptr;
            if (m_hoveredCard == static_cast<int>(i) &&
                m_hoveredCardBtn >= 0 &&
                static_cast<size_t>(m_hoveredCardBtn) < lay.actions.size()) {
                hovAction = &lay.actions[static_cast<size_t>(m_hoveredCardBtn)];
            }
            if (hovAction) {
                sub = hovAction->tip;
                if (hovAction->danger) subCol = kRedFg;
                else if (hovAction->accent || hovAction->active) subCol = kOneUiBlue;
                else if (hovAction->actionKind == 8 && m_copiedCardId == item.id) subCol = kGreenFg;
                else subCol = kTextPrimary;
            } else if (m_recapturingId == item.id && item.id > 0) {
                sub = L"Waiting for link... click link icon to cancel";
                subCol = kOneUiBlue;
            } else if (item.status == DownloadStatus::Connecting) {
                sub = item.statusDetail.empty() ? L"Connecting..." : item.statusDetail;
                if (item.totalBytes > 0 && item.downloadedBytes > 0) {
                    sub += L" (" + FormatBytes(item.downloadedBytes) + L" / " + FormatBytes(item.totalBytes) + L")";
                }
                subCol = kOneUiBlue;
            } else if (item.status == DownloadStatus::Downloading) {
                bool isPhaseMsg = !item.statusDetail.empty() &&
                    (item.downloadedBytes <= 0 || item.statusDetail.find(L"...") != std::wstring::npos);
                if (isPhaseMsg) {
                    sub = item.statusDetail;
                } else {
                    sub = FormatBytes(item.downloadedBytes);
                    if (item.totalBytes > 0) sub += L" / " + FormatBytes(item.totalBytes);
                    std::wstring sp = FormatSpeed(item.speedBytesPerSec);
                    if (!sp.empty()) sub += L"  \u2022  " + sp;
                    int parts = item.activeConnections > 0 ? item.activeConnections : item.segmentCount;
                    if (parts > 1) {
                        sub += L"  \u2022  " + std::to_wstring(parts) + L" parts";
                    } else if (!item.statusDetail.empty()) {
                        sub += L"  \u2022  " + item.statusDetail;
                    }
                }
                subCol = kOneUiBlue;
            } else if (item.status == DownloadStatus::Paused) {
                sub = L"Paused  \u2022  " + FormatBytes(item.downloadedBytes);
                if (item.totalBytes > 0) sub += L" / " + FormatBytes(item.totalBytes);
            } else if (item.status == DownloadStatus::Completed && item.fileMissing) {
                sub = L"File deleted  \u2022  " + FormatBytes(item.totalBytes > 0 ? item.totalBytes : item.downloadedBytes);
                subCol = kAmberFg;
            } else if (item.status == DownloadStatus::Completed && item.isSeeding) {
                sub = L"Seeding  \u2022  " + FormatBytes(item.totalBytes > 0 ? item.totalBytes : item.downloadedBytes);
                std::wstring upSp = FormatSpeed(item.uploadSpeedBytesPerSec);
                if (!upSp.empty()) sub += L"  \u2022  \u2191" + upSp;
                if (item.peerCount > 0) sub += L"  \u2022  " + std::to_wstring(item.peerCount) + L"p";
                subCol = kGreenFg;
            } else if (item.status == DownloadStatus::Completed) {
                sub = L"Completed  \u2022  " + FormatBytes(item.totalBytes > 0 ? item.totalBytes : item.downloadedBytes);
                if (item.isTorrent) sub += L"  \u2022  Torrent";
                subCol = kGreenFg;
            } else if (item.status == DownloadStatus::Failed) {
                sub = item.errorMessage.empty() ? L"Download failed" : item.errorMessage;
                subCol = kRedFg;
            } else {
                sub = L"Canceled";
            }

            SelectObject(hdc, m_subFont);
            SetTextColor(hdc, subCol);
            RECT subRc{ lay.cardRect.left + Scale(12), lay.cardRect.top + Scale(27), lay.cardRect.right - Scale(12), lay.cardRect.top + Scale(43) };
            DrawTextW(hdc, sub.c_str(), -1, &subRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

            // IDM-style multi-segment progress bar for active/paused downloads
            if (item.status == DownloadStatus::Connecting ||
                item.status == DownloadStatus::Downloading ||
                item.status == DownloadStatus::Paused) {
                int barLeft = lay.cardRect.left + Scale(12);
                int barRight = lay.cardRect.right - Scale(12);
                int barTop = lay.cardRect.top + Scale(48);
                int barH = Scale(7);
                int totalBarW = barRight - barLeft;

                if (item.segments.size() > 1 && item.totalBytes > 0) {
                    RECT track{ barLeft, barTop, barRight, barTop + barH };
                    FillSmoothRoundRect(hdc, track, static_cast<float>(Scale(3)), kTrackBg);
                    COLORREF fillCol = (item.status == DownloadStatus::Paused) ? kTextMuted : kOneUiBlue;
                    double tot = static_cast<double>(item.totalBytes);
                    for (const auto& seg : item.segments) {
                        if (seg.downloaded <= 0) continue;
                        int64_t endByte = seg.start + seg.downloaded;
                        if (seg.end >= seg.start && endByte > seg.end + 1) endByte = seg.end + 1;
                        int x1 = barLeft + static_cast<int>((static_cast<double>(seg.start) / tot) * totalBarW);
                        int x2 = barLeft + static_cast<int>((static_cast<double>(endByte) / tot) * totalBarW);
                        x1 = std::clamp(x1, barLeft, barRight - 1);
                        x2 = std::clamp(x2, x1 + 1, barRight);
                        RECT fillRc{ x1, barTop, x2, barTop + barH };
                        FillSmoothRoundRect(hdc, fillRc, static_cast<float>(Scale(2)), fillCol);
                    }
                } else {
                    RECT track{ barLeft, barTop, barRight, barTop + barH };
                    FillSmoothRoundRect(hdc, track, static_cast<float>(Scale(3)), kTrackBg);
                    if (item.totalBytes > 0 && item.downloadedBytes > 0) {
                        double frac = (std::min)(1.0, static_cast<double>(item.downloadedBytes) / static_cast<double>(item.totalBytes));
                        int fillW = static_cast<int>(totalBarW * frac);
                        if (fillW > 1) {
                            RECT fillRc{ barLeft, barTop, barLeft + fillW, barTop + barH };
                            FillSmoothRoundRect(hdc, fillRc, static_cast<float>(Scale(3)), item.status == DownloadStatus::Paused ? kTextMuted : kOneUiBlue);
                        }
                    } else if (item.status == DownloadStatus::Downloading && item.downloadedBytes > 0) {
                        int segW = (std::max)(Scale(36), totalBarW / 4);
                        int travel = (std::max)(1, totalBarW - segW);
                        int pos = static_cast<int>((GetTickCount64() / 16) % static_cast<ULONGLONG>(travel * 2));
                        if (pos > travel) pos = travel * 2 - pos;
                        RECT fillRc{ barLeft + pos, barTop, barLeft + pos + segW, barTop + barH };
                        FillSmoothRoundRect(hdc, fillRc, static_cast<float>(Scale(3)), kOneUiBlue);
                    }
                }
            }

            // Single horizontal row of crisp icon action buttons
            SelectObject(hdc, m_cardIconFont);
            for (size_t k = 0; k < lay.actions.size(); ++k) {
                const auto& act = lay.actions[k];
                bool hov = (m_hoveredCard == static_cast<int>(i) && m_hoveredCardBtn == static_cast<int>(k));
                bool isCopiedIcon = (act.actionKind == 8 && m_copiedCardId == item.id && item.id > 0);
                COLORREF bg = kPillBg;
                COLORREF fg = hov ? kTextPrimary : RGB(0xC8, 0xCE, 0xDC);
                if (act.active || act.accent) {
                    bg = hov ? RGB(0x24, 0x3D, 0x63) : kPillAccentBg;
                    fg = kOneUiBlue;
                } else if (act.danger) {
                    bg = hov ? RGB(0x3B, 0x1F, 0x24) : RGB(0x2A, 0x1D, 0x22);
                    fg = kRedFg;
                } else if (isCopiedIcon) {
                    bg = hov ? kCardHover : kPillBg;
                    fg = kGreenFg;
                } else if (hov) {
                    bg = kCardHover;
                }
                FillSmoothRoundRect(hdc, act.rect, static_cast<float>(Scale(8)), bg);
                SetTextColor(hdc, fg);
                RECT ir = act.rect;
                DrawTextW(hdc, act.glyph, 1, &ir, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }
        }
    }

    RestoreDC(hdc, saved);

    // Compact footer -> Download Options sub-page
    RECT footDiv{ 0, m_listViewport.bottom, w, m_listViewport.bottom + 1 };
    FillRect(hdc, &footDiv, m_divBrush);

    FillSmoothRoundRect(hdc, m_optionsEntryRect, static_cast<float>(Scale(14)), m_hoveredSpecial == 9 ? kCardHover : kCardBg);
    SelectObject(hdc, m_titleFont);
    SetTextColor(hdc, kTextPrimary);
    RECT optTitle{ m_optionsEntryRect.left + Scale(12), m_optionsEntryRect.top + Scale(5), m_optionsEntryRect.right - Scale(30), m_optionsEntryRect.top + Scale(23) };
    DrawTextW(hdc, L"Download Options", -1, &optTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    std::wstring optSub;
    if (m_askLocation) optSub += L"Ask location";
    if (m_singleNode) { if (!optSub.empty()) optSub += L" \u2022 "; optSub += L"Single-node"; }
    if (m_seedOnWifi) { if (!optSub.empty()) optSub += L" \u2022 "; optSub += L"Seeding"; }
    if (optSub.empty()) optSub = L"Folder, ask location, single-node & seeding";

    SelectObject(hdc, m_subFont);
    SetTextColor(hdc, kTextMuted);
    RECT optSubRc{ m_optionsEntryRect.left + Scale(12), m_optionsEntryRect.top + Scale(23), m_optionsEntryRect.right - Scale(30), m_optionsEntryRect.bottom - Scale(4) };
    DrawTextW(hdc, optSub.c_str(), -1, &optSubRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    SelectObject(hdc, m_smallIconFont);
    SetTextColor(hdc, kTextMuted);
    RECT chevRc{ m_optionsEntryRect.right - Scale(26), m_optionsEntryRect.top, m_optionsEntryRect.right - Scale(8), m_optionsEntryRect.bottom };
    DrawTextW(hdc, L"\uE76C", 1, &chevRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    PaintConfirmOverlay(hdc, w, h);

    SelectObject(hdc, oldFont);
    SelectObject(hdc, oldPen);
    m_buf.End(screenDc, w, h);
}

LRESULT CALLBACK DownloadsPanel::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    DownloadsPanel* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<DownloadsPanel*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<DownloadsPanel*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) return self->HandleMessage(hwnd, msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT DownloadsPanel::HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_ACTIVATE:
            if (LOWORD(wParam) == WA_INACTIVE && !m_suppressDeactivate) Hide();
            return 0;

        case WM_KILLFOCUS:
            if (!m_suppressDeactivate) Hide();
            return 0;

        case WM_TIMER:
            if (wParam == kLiveRefreshTimerId) {
                RefreshLive();
            } else if (wParam == kCopyResetTimerId) {
                KillTimer(hwnd, kCopyResetTimerId);
                m_copiedCardId = 0;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;

        case WM_KEYDOWN:
            if (m_confirmOpen) {
                if (wParam == VK_ESCAPE) {
                    DismissConfirm(false);
                    return 0;
                }
                if (wParam == VK_RETURN) {
                    DismissConfirm(true);
                    return 0;
                }
                return 0;
            }
            if (wParam == VK_ESCAPE) {
                if (m_optionsMode) {
                    m_optionsMode = false;
                    m_hoveredSpecial = 0;
                    ComputeLayout();
                    InvalidateRect(hwnd, nullptr, FALSE);
                } else {
                    Hide();
                }
                return 0;
            }
            break;

        case WM_MOUSEWHEEL: {
            if (m_confirmOpen) return 0;
            int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            int step = MulDiv(delta, Scale(44), WHEEL_DELTA);
            if (step == 0 && delta != 0) step = (delta > 0 ? Scale(12) : -Scale(12));
            if (m_optionsMode) {
                m_optionsScroll = (std::clamp)(m_optionsScroll - step, 0, m_optionsMaxScroll);
            } else {
                m_scrollOffset -= step;
                if (m_scrollOffset < 0) m_scrollOffset = 0;
                if (m_scrollOffset > m_maxScroll) m_scrollOffset = m_maxScroll;
            }
            ComputeLayout();
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        case WM_MOUSEMOVE: {
            int x = static_cast<short>(LOWORD(lParam));
            int y = static_cast<short>(HIWORD(lParam));
            auto inRect = [&](const RECT& r) { return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom; };

            if (m_confirmOpen) {
                int newHov = 0;
                if (inRect(m_confirmCancelRect)) newHov = 1;
                else if (inRect(m_confirmPrimaryRect)) newHov = 2;
                if (newHov != m_confirmHover) {
                    m_confirmHover = newHov;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                if (!m_trackingMouse) {
                    TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd, 0 };
                    TrackMouseEvent(&tme);
                    m_trackingMouse = true;
                }
                return 0;
            }

            int newSpec = 0;
            int newCard = -1;
            int newBtn = -1;
            if (inRect(m_closeRect)) newSpec = 1;
            else if (m_optionsMode) {
                if (inRect(m_backRect)) newSpec = 10;
                else if (inRect(m_listViewport)) {
                    if (inRect(m_folderBtnRect)) newSpec = 2;
                    else if (inRect(m_changeFolderBtnRect)) newSpec = 12;
                    else if (m_hasCustomFolder && inRect(m_resetFolderBtnRect)) newSpec = 13;
                    else if (inRect(m_askLocationCardRect)) newSpec = 11;
                    else if (inRect(m_singleNodeCardRect)) newSpec = 8;
                    else if (inRect(m_seedCardRect)) newSpec = 7;
                    else if (inRect(m_clearBtnRect)) newSpec = 3;
                    else if (m_isYtVideo && inRect(m_ytMp4Rect)) newSpec = 4;
                    else if ((m_isYtVideo || m_isYtMusic) && inRect(m_ytM4aRect)) newSpec = 5;
                    else if ((m_isYtVideo || m_isYtMusic) && inRect(m_ytMp3Rect)) newSpec = 6;
                }
            } else {
                if (inRect(m_optionsEntryRect)) newSpec = 9;
                else if (inRect(m_listViewport)) {
                    for (size_t i = 0; i < m_cards.size(); ++i) {
                        for (size_t k = 0; k < m_cards[i].actions.size(); ++k) {
                            if (inRect(m_cards[i].actions[k].rect)) {
                                newCard = static_cast<int>(i);
                                newBtn = static_cast<int>(k);
                                break;
                            }
                        }
                        if (newCard >= 0) break;
                    }
                }
            }

            if (newSpec != m_hoveredSpecial || newCard != m_hoveredCard || newBtn != m_hoveredCardBtn) {
                m_hoveredSpecial = newSpec;
                m_hoveredCard = newCard;
                m_hoveredCardBtn = newBtn;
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
            m_hoveredCard = -1;
            m_hoveredCardBtn = -1;
            m_confirmHover = 0;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;

        case WM_LBUTTONUP: {
            int x = static_cast<short>(LOWORD(lParam));
            int y = static_cast<short>(HIWORD(lParam));
            auto inRect = [&](const RECT& r) { return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom; };

            if (m_confirmOpen) {
                if (inRect(m_confirmPrimaryRect)) {
                    DismissConfirm(true);
                } else if (inRect(m_confirmCancelRect) || !inRect(m_confirmCardRect)) {
                    DismissConfirm(false);
                }
                return 0;
            }

            if (inRect(m_closeRect)) {
                Hide();
                return 0;
            }
            if (m_optionsMode) {
                if (inRect(m_backRect)) {
                    m_optionsMode = false;
                    m_hoveredSpecial = 0;
                    ComputeLayout();
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                if (!inRect(m_listViewport)) return 0;
                if (inRect(m_folderBtnRect)) {
                    if (m_onFooter) m_onFooter(true);
                    return 0;
                }
                if (inRect(m_changeFolderBtnRect)) {
                    if (m_onChangeFolder) {
                        m_suppressDeactivate = true;
                        m_onChangeFolder(false);
                        m_suppressDeactivate = false;
                        if (IsVisible()) {
                            SetForegroundWindow(m_hwnd);
                            SetFocus(m_hwnd);
                            ComputeLayout();
                            InvalidateRect(m_hwnd, nullptr, FALSE);
                        }
                    }
                    return 0;
                }
                if (m_hasCustomFolder && inRect(m_resetFolderBtnRect)) {
                    if (m_onChangeFolder) m_onChangeFolder(true);
                    ComputeLayout();
                    InvalidateRect(m_hwnd, nullptr, FALSE);
                    return 0;
                }
                if (inRect(m_askLocationCardRect)) {
                    m_askLocation = !m_askLocation;
                    if (m_onAskLocationToggle) m_onAskLocationToggle(m_askLocation);
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                if (inRect(m_singleNodeCardRect)) {
                    m_singleNode = !m_singleNode;
                    if (m_onSingleNodeToggle) m_onSingleNodeToggle(m_singleNode);
                    RefreshLive();
                    return 0;
                }
                if (inRect(m_seedCardRect)) {
                    m_seedOnWifi = !m_seedOnWifi;
                    m_seedNetOk = m_manager.IsWifiUnmeteredForSeeding();
                    if (m_onSeedToggle) m_onSeedToggle(m_seedOnWifi);
                    RefreshLive();
                    return 0;
                }
                if (inRect(m_clearBtnRect)) {
                    if (m_onFooter) m_onFooter(false);
                    return 0;
                }
                if (m_isYtVideo && inRect(m_ytMp4Rect)) {
                    m_optionsMode = false;
                    if (m_onYouTube) m_onYouTube(L"mp4");
                    RefreshLive();
                    return 0;
                }
                if ((m_isYtVideo || m_isYtMusic) && inRect(m_ytM4aRect)) {
                    m_optionsMode = false;
                    if (m_onYouTube) m_onYouTube(L"m4a");
                    RefreshLive();
                    return 0;
                }
                if ((m_isYtVideo || m_isYtMusic) && inRect(m_ytMp3Rect)) {
                    m_optionsMode = false;
                    if (m_onYouTube) m_onYouTube(L"mp3");
                    RefreshLive();
                    return 0;
                }
                return 0;
            }

            if (inRect(m_optionsEntryRect)) {
                m_optionsMode = true;
                m_optionsScroll = 0;
                m_hoveredSpecial = 0;
                m_hoveredCard = -1;
                m_hoveredCardBtn = -1;
                ComputeLayout();
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (inRect(m_listViewport)) {
                for (const auto& c : m_cards) {
                    for (const auto& act : c.actions) {
                        if (!inRect(act.rect)) continue;
                        if (act.actionKind == 8) {
                            m_copiedCardId = c.id;
                            SetTimer(hwnd, kCopyResetTimerId, 1600, nullptr);
                            InvalidateRect(hwnd, nullptr, FALSE);
                            if (m_onAction) m_onAction(c.id, 8);
                            return 0;
                        }
                        if (act.actionKind == 9) {
                            bool permanent = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
                            if (m_onAction) m_onAction(c.id, permanent ? 10 : 9);
                            return 0;
                        }
                        if (m_onAction) m_onAction(c.id, act.actionKind);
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
