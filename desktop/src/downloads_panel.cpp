#include "downloads_panel.h"

#include <algorithm>
#include <cstdio>

namespace {

constexpr wchar_t kDownloadsPanelClass[] = L"NanamiDownloadsSlideout";
constexpr UINT_PTR kLiveRefreshTimerId = 901;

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
    DismissCallback onDismiss
)
    : m_manager(manager),
      m_onAction(std::move(onAction)),
      m_onFooter(std::move(onFooter)),
      m_onYouTube(std::move(onYouTube)),
      m_onSeedToggle(std::move(onSeedToggle)),
      m_onSingleNodeToggle(std::move(onSingleNodeToggle)),
      m_onDismiss(std::move(onDismiss)) {}

DownloadsPanel::~DownloadsPanel() {
    if (m_headerFont) DeleteObject(m_headerFont);
    if (m_titleFont) DeleteObject(m_titleFont);
    if (m_subFont) DeleteObject(m_subFont);
    if (m_btnFont) DeleteObject(m_btnFont);
    if (m_smallIconFont) DeleteObject(m_smallIconFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_divBrush) DeleteObject(m_divBrush);
    if (m_hwnd) DestroyWindow(m_hwnd);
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
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_divBrush) DeleteObject(m_divBrush);

    m_headerFont = CreateFontW(-Scale(17), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_titleFont = CreateFontW(-Scale(13), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_subFont = CreateFontW(-Scale(11), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_btnFont = CreateFontW(-Scale(11), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_smallIconFont = CreateDlFluentFont(Scale(11));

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

void DownloadsPanel::SetRecapturingDownloadId(int id) {
    m_recapturingId = id;
    if (IsVisible()) {
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }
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
    m_items = m_manager.GetSnapshots();
    m_scrollOffset = 0;
    m_hoveredSpecial = 0;
    m_hoveredCard = -1;
    m_hoveredCardBtn = 0;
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
    m_items = m_manager.GetSnapshots();
    UpdateTimerState();
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void DownloadsPanel::Hide() {
    if (!m_hwnd || !IsWindowVisible(m_hwnd) || m_isHiding) return;
    m_isHiding = true;
    KillTimer(m_hwnd, kLiveRefreshTimerId);
    m_lastHideTick = GetTickCount64();
    AnimateWindow(m_hwnd, 95, AW_HIDE | AW_SLIDE | (m_rightSide ? AW_HOR_POSITIVE : AW_HOR_NEGATIVE));
    if (IsWindowVisible(m_hwnd)) ShowWindow(m_hwnd, SW_HIDE);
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

    // YouTube / YouTube Music quick download card right below the header
    int ytCardTop = Scale(52);
    int ytCardH = Scale(94);
    m_ytCardRect = { pad, ytCardTop, w - pad, ytCardTop + ytCardH };
    int ytInnerL = m_ytCardRect.left + Scale(10);
    int ytInnerR = m_ytCardRect.right - Scale(10);
    int ytBtnH = Scale(28);
    int ytGap = Scale(7);
    m_ytMp4Rect = { ytInnerL, ytCardTop + Scale(24), ytInnerR, ytCardTop + Scale(24) + ytBtnH };
    int row2Top = m_ytMp4Rect.bottom + ytGap;
    int halfW = (ytInnerR - ytInnerL - ytGap) / 2;
    m_ytM4aRect = { ytInnerL, row2Top, ytInnerL + halfW, row2Top + ytBtnH };
    m_ytMp3Rect = { m_ytM4aRect.right + ytGap, row2Top, ytInnerR, row2Top + ytBtnH };

    int footerH = Scale(154);
    m_listViewport = { 0, m_ytCardRect.bottom + Scale(8), w, h - footerH };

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
        int cardH = (hasBar ? Scale(102) : Scale(86)) + (canRecapture ? Scale(30) : 0);

        CardLayout c;
        c.id = item.id;
        c.cardRect = { pad, y, w - pad, y + cardH };
        c.fileMissing = item.fileMissing;
        c.isSeeding = item.isSeeding;
        c.hasRecapture = canRecapture;

        // Top-right quick icon buttons: [Copy path] [Delete file] [Clear entry]
        int icoSz = Scale(22);
        int icoGap = Scale(4);
        int icoY = c.cardRect.top + Scale(8);
        int rx = c.cardRect.right - Scale(10);

        bool isFinished = (item.status == DownloadStatus::Completed ||
                           item.status == DownloadStatus::Failed ||
                           item.status == DownloadStatus::Canceled);
        if (isFinished) {
            c.hasClearEntry = true;
            c.clearEntryBtn = { rx - icoSz, icoY, rx, icoY + icoSz };
            rx -= icoSz + icoGap;
        }
        if (item.status == DownloadStatus::Completed && !item.fileMissing && !item.savePath.empty()) {
            c.hasDeleteFile = true;
            c.deleteFileBtn = { rx - icoSz, icoY, rx, icoY + icoSz };
            rx -= icoSz + icoGap;
        }
        if (!item.savePath.empty()) {
            c.hasCopyPath = true;
            c.copyPathBtn = { rx - icoSz, icoY, rx, icoY + icoSz };
        }

        int btnH = Scale(24);
        int btnGap = Scale(8);
        int btnY = c.cardRect.bottom - Scale(34) - (canRecapture ? Scale(30) : 0);
        int innerL = c.cardRect.left + Scale(12);
        int innerR = c.cardRect.right - Scale(12);
        int innerW = innerR - innerL;
        int btnW = (innerW - btnGap) / 2;

        if (item.isYouTube && (item.status == DownloadStatus::Connecting || item.status == DownloadStatus::Downloading)) {
            c.hasSecondary = false;
            c.primaryBtn = { innerL, btnY, innerR, btnY + btnH };
            c.primaryAction = 3; // Cancel
            c.secondaryAction = 0;
        } else {
            c.hasSecondary = true;
            c.primaryBtn = { innerL, btnY, innerL + btnW, btnY + btnH };
            c.secondaryBtn = { c.primaryBtn.right + btnGap, btnY, innerR, btnY + btnH };

            if (item.status == DownloadStatus::Connecting || item.status == DownloadStatus::Downloading) {
                c.primaryAction = 1;   // Pause
                c.secondaryAction = 3; // Cancel
            } else if (item.status == DownloadStatus::Paused) {
                c.primaryAction = 2;   // Resume
                c.secondaryAction = 3; // Cancel
            } else if (item.status == DownloadStatus::Completed && !item.fileMissing) {
                c.primaryAction = 5;   // Open
                c.secondaryAction = item.isSeeding ? 1 : 6; // Stop seed (Pause) if actively seeding, else Show in folder
            } else if (item.status == DownloadStatus::Completed && item.fileMissing) {
                c.primaryAction = 4;   // Re-download
                c.secondaryAction = 7; // Clear entry
            } else {
                c.primaryAction = 4;   // Retry
                c.secondaryAction = 7; // Clear entry
            }
        }

        if (canRecapture) {
            int recY = btnY + btnH + Scale(6);
            c.recaptureBtn = { innerL, recY, innerR, recY + btnH };
        }

        m_cards.push_back(c);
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
            OffsetRect(&c.primaryBtn, 0, dy);
            OffsetRect(&c.secondaryBtn, 0, dy);
            OffsetRect(&c.recaptureBtn, 0, dy);
            OffsetRect(&c.copyPathBtn, 0, dy);
            OffsetRect(&c.deleteFileBtn, 0, dy);
            OffsetRect(&c.clearEntryBtn, 0, dy);
        }
    }

    int toggleH = Scale(42);
    int toggleGap = Scale(6);
    int snTop = h - footerH + Scale(8);
    m_singleNodeCardRect = { pad, snTop, w - pad, snTop + toggleH };
    int seedTop = m_singleNodeCardRect.bottom + toggleGap;
    m_seedCardRect = { pad, seedTop, w - pad, seedTop + toggleH };

    int fGap = Scale(8);
    int fBtnW = (w - pad * 2 - fGap) / 2;
    int fTop = m_seedCardRect.bottom + Scale(8);
    int fBot = h - Scale(10);
    m_folderBtnRect = { pad, fTop, pad + fBtnW, fBot };
    m_clearBtnRect = { pad + fBtnW + fGap, fTop, w - pad, fBot };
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

    // Header
    SetTextColor(hdc, kTextPrimary);
    RECT titleRc{ Scale(16), Scale(12), w - Scale(52), Scale(42) };
    DrawTextW(hdc, L"Downloads", -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    if (m_hoveredSpecial == 1) {
        FillSmoothRoundRect(hdc, m_closeRect, static_cast<float>(Scale(8)), kCardHover);
    }
    SelectObject(hdc, m_smallIconFont);
    SetTextColor(hdc, m_hoveredSpecial == 1 ? kTextPrimary : kTextMuted);
    DrawTextW(hdc, L"\uE711", 1, &m_closeRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // YouTube / YouTube Music Downloader Card (yt-dlp)
    FillSmoothRoundRect(hdc, m_ytCardRect, static_cast<float>(Scale(16)), kCardBg);
    SelectObject(hdc, m_subFont);
    bool canAudio = (m_isYtVideo || m_isYtMusic);
    SetTextColor(hdc, canAudio ? kOneUiBlue : kTextMuted);
    RECT ytHdrRc{ m_ytCardRect.left + Scale(12), m_ytCardRect.top + Scale(6), m_ytCardRect.right - Scale(12), m_ytCardRect.top + Scale(22) };
    const wchar_t* ytHdrTxt = m_isYtVideo ? L"YouTube video detected" : (m_isYtMusic ? L"YouTube Music detected" : L"Open a YouTube or YTM video to download");
    DrawTextW(hdc, ytHdrTxt, -1, &ytHdrRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    auto drawYtBtn = [&](const RECT& r, const wchar_t* label, bool enabled, bool hovered) {
        COLORREF bg = !enabled ? RGB(0x14, 0x16, 0x1C) : (hovered ? kCardHover : kPillAccentBg);
        COLORREF fg = !enabled ? RGB(0x55, 0x5B, 0x6C) : kOneUiBlue;
        FillSmoothRoundRect(hdc, r, static_cast<float>(Scale(8)), bg);
        SelectObject(hdc, m_btnFont);
        SetTextColor(hdc, fg);
        RECT tr = r;
        DrawTextW(hdc, label, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    };
    drawYtBtn(m_ytMp4Rect, L"Download YouTube Video (MP4)", m_isYtVideo, m_hoveredSpecial == 4);
    drawYtBtn(m_ytM4aRect, L"Download M4A", canAudio, m_hoveredSpecial == 5);
    drawYtBtn(m_ytMp3Rect, L"Download MP3", canAudio, m_hoveredSpecial == 6);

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

            // Filename (clipped before top-right quick icons)
            int titleRight = lay.cardRect.right - Scale(12);
            if (lay.hasCopyPath) titleRight = lay.copyPathBtn.left - Scale(6);
            else if (lay.hasDeleteFile) titleRight = lay.deleteFileBtn.left - Scale(6);
            else if (lay.hasClearEntry) titleRight = lay.clearEntryBtn.left - Scale(6);

            SelectObject(hdc, m_titleFont);
            SetTextColor(hdc, item.fileMissing ? kTextMuted : kTextPrimary);
            RECT nameRc{ lay.cardRect.left + Scale(12), lay.cardRect.top + Scale(10), titleRight, lay.cardRect.top + Scale(29) };
            DrawTextW(hdc, item.filename.c_str(), -1, &nameRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

            // Top-right quick icon buttons: Copy path, Delete file, Clear entry
            auto drawQuickIcon = [&](const RECT& r, const wchar_t* glyph, int btnCode, COLORREF hoverFg, COLORREF normalFg) {
                bool h = (m_hoveredCard == static_cast<int>(i) && m_hoveredCardBtn == btnCode);
                if (h) FillSmoothRoundRect(hdc, r, static_cast<float>(Scale(6)), kCardHover);
                SelectObject(hdc, m_smallIconFont);
                SetTextColor(hdc, h ? hoverFg : normalFg);
                RECT tr = r;
                DrawTextW(hdc, glyph, 1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            };
            if (lay.hasCopyPath) {
                bool justCopied = (m_copiedCardId == item.id);
                drawQuickIcon(lay.copyPathBtn, justCopied ? L"\uE73E" : L"\uE8C8", 3, kOneUiBlue, justCopied ? kGreenFg : kTextMuted);
            }
            if (lay.hasDeleteFile) {
                drawQuickIcon(lay.deleteFileBtn, L"\uE74D", 4, kRedFg, kTextMuted);
            }
            if (lay.hasClearEntry) {
                drawQuickIcon(lay.clearEntryBtn, L"\uE711", 5, kTextPrimary, kTextMuted);
            }

            // Status / Speed / Segments subtitle
            std::wstring sub;
            COLORREF subCol = kTextMuted;
            if (item.status == DownloadStatus::Connecting) {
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
            RECT subRc{ lay.cardRect.left + Scale(12), lay.cardRect.top + Scale(30), lay.cardRect.right - Scale(12), lay.cardRect.top + Scale(47) };
            DrawTextW(hdc, sub.c_str(), -1, &subRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

            // IDM-style multi-segment progress bar for active/paused downloads
            if (item.status == DownloadStatus::Connecting ||
                item.status == DownloadStatus::Downloading ||
                item.status == DownloadStatus::Paused) {
                int barLeft = lay.cardRect.left + Scale(12);
                int barRight = lay.cardRect.right - Scale(12);
                int barTop = lay.cardRect.top + Scale(52);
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

            // Action pills
            auto btnLabel = [&](int act) -> const wchar_t* {
                switch (act) {
                    case 1: return lay.isSeeding ? L"Stop seed" : L"Pause";
                    case 2: return L"Resume";
                    case 3: return L"Cancel";
                    case 4: return lay.fileMissing ? L"Re-download" : L"Retry";
                    case 5: return L"Open";
                    case 6: return L"Folder";
                    case 7: return L"Clear entry";
                    default: return L"";
                }
            };

            bool hov1 = (m_hoveredCard == static_cast<int>(i) && m_hoveredCardBtn == 1);
            bool hov2 = (m_hoveredCard == static_cast<int>(i) && m_hoveredCardBtn == 2);
            bool hovRec = (m_hoveredCard == static_cast<int>(i) && m_hoveredCardBtn == 6);

            FillSmoothRoundRect(hdc, lay.primaryBtn, static_cast<float>(Scale(8)), hov1 ? kCardHover : (lay.hasSecondary ? kPillAccentBg : kPillBg));
            SelectObject(hdc, m_btnFont);
            SetTextColor(hdc, lay.hasSecondary ? kOneUiBlue : kTextPrimary);
            RECT pRc = lay.primaryBtn;
            DrawTextW(hdc, btnLabel(lay.primaryAction), -1, &pRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

            if (lay.hasSecondary) {
                FillSmoothRoundRect(hdc, lay.secondaryBtn, static_cast<float>(Scale(8)), hov2 ? kCardHover : kPillBg);
                SetTextColor(hdc, kTextPrimary);
                RECT sRc = lay.secondaryBtn;
                DrawTextW(hdc, btnLabel(lay.secondaryAction), -1, &sRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            }

            if (lay.hasRecapture) {
                bool isRecapturingThis = (m_recapturingId == item.id && item.id > 0);
                COLORREF recBg = isRecapturingThis ? kPillAccentBg : (hovRec ? kCardHover : kPillBg);
                COLORREF recFg = isRecapturingThis ? kOneUiBlue : (hovRec ? kOneUiBlue : kTextPrimary);
                FillSmoothRoundRect(hdc, lay.recaptureBtn, static_cast<float>(Scale(8)), recBg);
                SelectObject(hdc, m_btnFont);
                SetTextColor(hdc, recFg);
                RECT rRc = lay.recaptureBtn;
                DrawTextW(hdc, isRecapturingThis ? L"Waiting for link (Cancel)" : L"Recapture download link", -1, &rRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            }
        }
    }

    RestoreDC(hdc, saved);

    // Footer divider, Single-node & Seed toggles & action buttons
    RECT footDiv{ 0, m_listViewport.bottom, w, m_listViewport.bottom + 1 };
    FillRect(hdc, &footDiv, m_divBrush);

    auto drawToggleCard = [&](const RECT& cardRc, bool checked, bool hovered, const wchar_t* title, const wchar_t* sub, COLORREF subColor) {
        COLORREF cardBg = checked ? (hovered ? RGB(0x1C, 0x2B, 0x45) : kActiveBg)
                                  : (hovered ? kCardHover : kCardBg);
        FillSmoothRoundRect(hdc, cardRc, static_cast<float>(Scale(12)), cardBg);
        int swW = Scale(34);
        int swH = Scale(18);
        int swRight = cardRc.right - Scale(10);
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
        RECT tRc{ cardRc.left + Scale(10), cardRc.top + Scale(5), swTrack.left - Scale(8), cardRc.top + Scale(21) };
        DrawTextW(hdc, title, -1, &tRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

        SelectObject(hdc, m_subFont);
        SetTextColor(hdc, subColor);
        RECT sRc{ cardRc.left + Scale(10), cardRc.top + Scale(21), swTrack.left - Scale(8), cardRc.bottom - Scale(4) };
        DrawTextW(hdc, sub, -1, &sRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    };

    drawToggleCard(
        m_singleNodeCardRect,
        m_singleNode,
        m_hoveredSpecial == 8,
        L"Single-node download",
        m_singleNode ? L"Single connection (1 part)" : L"Multi-part (up to 8 connections)",
        kTextMuted
    );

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

    FillSmoothRoundRect(hdc, m_folderBtnRect, static_cast<float>(Scale(10)), m_hoveredSpecial == 2 ? kCardHover : kCardBg);
    SelectObject(hdc, m_btnFont);
    SetTextColor(hdc, kTextPrimary);
    RECT fr = m_folderBtnRect;
    DrawTextW(hdc, L"Open folder", -1, &fr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    FillSmoothRoundRect(hdc, m_clearBtnRect, static_cast<float>(Scale(10)), m_hoveredSpecial == 3 ? kCardHover : kCardBg);
    SetTextColor(hdc, kTextMuted);
    RECT cr = m_clearBtnRect;
    DrawTextW(hdc, L"Clear finished", -1, &cr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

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
            if (LOWORD(wParam) == WA_INACTIVE) Hide();
            return 0;

        case WM_KILLFOCUS:
            Hide();
            return 0;

        case WM_TIMER:
            if (wParam == kLiveRefreshTimerId) {
                RefreshLive();
            }
            return 0;

        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                Hide();
                return 0;
            }
            break;

        case WM_MOUSEWHEEL: {
            int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            int step = MulDiv(delta, Scale(44), WHEEL_DELTA);
            if (step == 0 && delta != 0) step = (delta > 0 ? Scale(12) : -Scale(12));
            m_scrollOffset -= step;
            if (m_scrollOffset < 0) m_scrollOffset = 0;
            if (m_scrollOffset > m_maxScroll) m_scrollOffset = m_maxScroll;
            ComputeLayout();
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        case WM_MOUSEMOVE: {
            int x = static_cast<short>(LOWORD(lParam));
            int y = static_cast<short>(HIWORD(lParam));
            auto inRect = [&](const RECT& r) { return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom; };

            int newSpec = 0;
            int newCard = -1;
            int newBtn = 0;
            if (inRect(m_closeRect)) newSpec = 1;
            else if (inRect(m_folderBtnRect)) newSpec = 2;
            else if (inRect(m_clearBtnRect)) newSpec = 3;
            else if (inRect(m_singleNodeCardRect)) newSpec = 8;
            else if (inRect(m_seedCardRect)) newSpec = 7;
            else if (m_isYtVideo && inRect(m_ytMp4Rect)) newSpec = 4;
            else if ((m_isYtVideo || m_isYtMusic) && inRect(m_ytM4aRect)) newSpec = 5;
            else if ((m_isYtVideo || m_isYtMusic) && inRect(m_ytMp3Rect)) newSpec = 6;
            else if (inRect(m_listViewport)) {
                for (size_t i = 0; i < m_cards.size(); ++i) {
                    if (m_cards[i].hasCopyPath && inRect(m_cards[i].copyPathBtn)) { newCard = static_cast<int>(i); newBtn = 3; break; }
                    if (m_cards[i].hasDeleteFile && inRect(m_cards[i].deleteFileBtn)) { newCard = static_cast<int>(i); newBtn = 4; break; }
                    if (m_cards[i].hasClearEntry && inRect(m_cards[i].clearEntryBtn)) { newCard = static_cast<int>(i); newBtn = 5; break; }
                    if (inRect(m_cards[i].primaryBtn)) { newCard = static_cast<int>(i); newBtn = 1; break; }
                    if (m_cards[i].hasSecondary && inRect(m_cards[i].secondaryBtn)) { newCard = static_cast<int>(i); newBtn = 2; break; }
                    if (m_cards[i].hasRecapture && inRect(m_cards[i].recaptureBtn)) { newCard = static_cast<int>(i); newBtn = 6; break; }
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
            m_hoveredCardBtn = 0;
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
            if (inRect(m_folderBtnRect)) {
                if (m_onFooter) m_onFooter(true);
                return 0;
            }
            if (inRect(m_clearBtnRect)) {
                if (m_onFooter) m_onFooter(false);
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
            if (m_isYtVideo && inRect(m_ytMp4Rect)) {
                if (m_onYouTube) m_onYouTube(L"mp4");
                RefreshLive();
                return 0;
            }
            if ((m_isYtVideo || m_isYtMusic) && inRect(m_ytM4aRect)) {
                if (m_onYouTube) m_onYouTube(L"m4a");
                RefreshLive();
                return 0;
            }
            if ((m_isYtVideo || m_isYtMusic) && inRect(m_ytMp3Rect)) {
                if (m_onYouTube) m_onYouTube(L"mp3");
                RefreshLive();
                return 0;
            }
            if (inRect(m_listViewport)) {
                for (const auto& c : m_cards) {
                    if (c.hasCopyPath && inRect(c.copyPathBtn)) {
                        m_copiedCardId = c.id;
                        InvalidateRect(hwnd, nullptr, FALSE);
                        if (m_onAction) m_onAction(c.id, 8);
                        return 0;
                    }
                    if (c.hasDeleteFile && inRect(c.deleteFileBtn)) {
                        bool permanent = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
                        if (m_onAction) m_onAction(c.id, permanent ? 10 : 9);
                        return 0;
                    }
                    if (c.hasClearEntry && inRect(c.clearEntryBtn)) {
                        if (m_onAction) m_onAction(c.id, 7);
                        return 0;
                    }
                    if (inRect(c.primaryBtn)) {
                        if (m_onAction) m_onAction(c.id, c.primaryAction);
                        return 0;
                    }
                    if (c.hasSecondary && inRect(c.secondaryBtn)) {
                        if (m_onAction) m_onAction(c.id, c.secondaryAction);
                        return 0;
                    }
                    if (c.hasRecapture && inRect(c.recaptureBtn)) {
                        if (m_onAction) m_onAction(c.id, 11);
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
