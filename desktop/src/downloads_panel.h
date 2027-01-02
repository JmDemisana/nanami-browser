#pragma once

#include <windows.h>
#include <functional>
#include <string>
#include <vector>

#include "download_manager.h"
#include "gdi_buffer.h"

class DownloadsPanel {
public:
    // 1=pause, 2=resume, 3=cancel, 4=retry/redownload, 5=open, 6=folder,
    // 7=clear entry, 8=copy path, 9=delete file, 10=permanent delete, 11=recapture link
    using ActionCallback = std::function<void(int id, int actionKind)>;
    using FooterCallback = std::function<void(bool openFolder)>;       // true=open folder, false=clear finished
    using YouTubeCallback = std::function<void(const std::wstring& format)>; // "mp4" | "m4a" | "mp3"
    using SeedToggleCallback = std::function<void(bool enabled)>;
    using SingleNodeToggleCallback = std::function<void(bool enabled)>;
    using AskLocationToggleCallback = std::function<void(bool enabled)>;
    using ChangeFolderCallback = std::function<void(bool resetToDefault)>;
    using DismissCallback = std::function<void()>;

    DownloadsPanel(
        DownloadManager& manager,
        ActionCallback onAction,
        FooterCallback onFooter,
        YouTubeCallback onYouTube,
        SeedToggleCallback onSeedToggle,
        SingleNodeToggleCallback onSingleNodeToggle,
        AskLocationToggleCallback onAskLocationToggle,
        ChangeFolderCallback onChangeFolder,
        DismissCallback onDismiss
    );
    ~DownloadsPanel();

    bool Create(HINSTANCE hInstance, HWND owner);
    void SetRightSide(bool rightSide) { m_rightSide = rightSide; }
    void SetPageContext(const std::wstring& url, const std::wstring& title);
    void SetSeedTorrentsOnWifi(bool enabled);
    void SetSingleNodeMode(bool enabled);
    void SetAskLocation(bool enabled);
    void SetDownloadLocationInfo(const std::wstring& folderPath, bool isCustom);
    void SetRecapturingDownloadId(int id);
    void ShowConfirm(
        const std::wstring& title,
        const std::wstring& body,
        const std::wstring& confirmLabel,
        std::function<void(bool)> onDecision,
        bool destructive = true
    );
    void Show(int railWidthPx, const std::wstring& currentUrl = L"", const std::wstring& currentTitle = L"");
    void RefreshLive();
    void Reposition(int railWidthPx);
    void Hide();
    bool IsVisible() const;
    bool WasJustHidden() const { return (GetTickCount64() - m_lastHideTick) < 280; }

private:
    struct CardAction {
        RECT rect{};
        int actionKind = 0;
        const wchar_t* glyph = L"";
        const wchar_t* tip = L"";
        bool accent = false;
        bool danger = false;
        bool active = false;
    };

    struct CardLayout {
        int id = 0;
        RECT cardRect{};
        bool fileMissing = false;
        bool isSeeding = false;
        std::vector<CardAction> actions;
    };

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    int Scale(int px) const;
    void RebuildResources();
    void ComputeLayout();
    void ComputeConfirmLayout();
    void PaintConfirmOverlay(HDC hdc, int w, int h);
    void DismissConfirm(bool confirmed);
    void Paint(HDC hdc);
    void UpdateTimerState();

    DownloadManager& m_manager;
    ActionCallback m_onAction;
    FooterCallback m_onFooter;
    YouTubeCallback m_onYouTube;
    SeedToggleCallback m_onSeedToggle;
    SingleNodeToggleCallback m_onSingleNodeToggle;
    AskLocationToggleCallback m_onAskLocationToggle;
    ChangeFolderCallback m_onChangeFolder;
    DismissCallback m_onDismiss;

    bool m_optionsMode = false;
    bool m_suppressDeactivate = false;
    bool m_askLocation = false;
    std::wstring m_downloadFolderPath;
    bool m_hasCustomFolder = false;
    bool m_singleNode = false;
    RECT m_singleNodeCardRect{};
    bool m_seedOnWifi = false;
    bool m_seedNetOk = true;
    RECT m_seedCardRect{};
    RECT m_askLocationCardRect{};
    RECT m_folderCardRect{};
    RECT m_changeFolderBtnRect{};
    RECT m_resetFolderBtnRect{};
    RECT m_optionsEntryRect{};
    RECT m_backRect{};
    int m_optionsScroll = 0;
    int m_optionsMaxScroll = 0;
    int m_recapturingId = 0;

    bool m_isYtVideo = false;
    bool m_isYtMusic = false;
    RECT m_ytCardRect{};
    RECT m_ytMp4Rect{};
    RECT m_ytM4aRect{};
    RECT m_ytMp3Rect{};

    HWND m_owner = nullptr;
    HWND m_hwnd = nullptr;
    UINT m_dpi = 96;
    UINT m_resDpi = 0;
    int m_railWidth = 42;
    bool m_rightSide = false;
    bool m_isHiding = false;
    bool m_trackingMouse = false;
    ULONGLONG m_lastHideTick = 0;

    std::vector<DownloadItemSnapshot> m_items;
    std::vector<CardLayout> m_cards;
    int m_scrollOffset = 0;
    int m_maxScroll = 0;

    RECT m_closeRect{};
    RECT m_listViewport{};
    RECT m_folderBtnRect{};
    RECT m_clearBtnRect{};

    int m_hoveredSpecial = 0; // 1=close, 2=folder, 3=clear, 4=ytMp4, 5=ytM4a, 6=ytMp3, 7=seedWifi, 8=singleNode, 9=optionsEntry, 10=back, 11=askLocation, 12=changeFolder, 13=resetFolder
    int m_hoveredCard = -1;
    int m_hoveredCardBtn = -1; // index into m_cards[m_hoveredCard].actions
    int m_copiedCardId = 0;

    bool m_confirmOpen = false;
    bool m_confirmDestructive = true;
    std::wstring m_confirmTitle;
    std::wstring m_confirmBody;
    std::wstring m_confirmPrimary;
    std::function<void(bool)> m_confirmCallback;
    RECT m_confirmCardRect{};
    RECT m_confirmCancelRect{};
    RECT m_confirmPrimaryRect{};
    int m_confirmHover = 0; // 0=none, 1=cancel, 2=primary

    GdiDoubleBuffer m_buf;
    HFONT m_headerFont = nullptr;
    HFONT m_titleFont = nullptr;
    HFONT m_subFont = nullptr;
    HFONT m_btnFont = nullptr;
    HFONT m_smallIconFont = nullptr;
    HFONT m_cardIconFont = nullptr;
    HBRUSH m_bgBrush = nullptr;
    HBRUSH m_divBrush = nullptr;
};
