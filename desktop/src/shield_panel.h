#pragma once

#include <windows.h>
#include <atomic>
#include <functional>
#include <string>

#include "gdi_buffer.h"

struct SiteSecurityAudit {
    std::wstring url;
    bool audited = false;
    bool auditing = false;
    bool failed = false;
    bool isHttps = false;
    bool hasHsts = false;
    bool hasCsp = false;
    bool hasFrameGuard = false;
    bool hasNoSniff = false;
    bool hasReferrerPolicy = false;
    std::wstring grade;
    std::wstring summary;
};

// Samsung One UI inspired Ad Blocking slideout with master pill toggle slider, grouped cards, and Site Security Audit.
class ShieldPanel {
public:
    using ToggleSiteCallback = std::function<void()>;
    using ToggleYouTubeCallback = std::function<void()>;
    using ToggleStealthCallback = std::function<void()>;
    using ToggleSkipTimersCallback = std::function<void()>;
    using UpdateListsCallback = std::function<void()>;
    using DismissCallback = std::function<void()>;

    ShieldPanel(ToggleSiteCallback onToggle, ToggleYouTubeCallback onToggleYouTube, ToggleStealthCallback onToggleStealth, ToggleSkipTimersCallback onToggleSkipTimers, UpdateListsCallback onUpdate, DismissCallback onDismiss);
    ~ShieldPanel();

    bool Create(HINSTANCE hInstance, HWND owner);
    void SetRightSide(bool rightSide) { m_rightSide = rightSide; }
    void Show(int railWidthPx, const std::wstring& host, bool paused, bool youtubeBlockOn, bool stealthOn, bool skipTimersOn, int blockedOnPage, int totalRules, bool updating, const std::wstring& currentUrl = L"");
    void UpdateState(const std::wstring& host, bool paused, bool youtubeBlockOn, bool stealthOn, bool skipTimersOn, int blockedOnPage, int totalRules, bool updating);
    void StartAuditForUrl(const std::wstring& url);
    void Hide();
    bool IsVisible() const;
    bool WasJustHidden() const { return (GetTickCount64() - m_lastHideTick) < 280; }
    void Reposition(int railWidthPx);

private:
    enum class HitZone { None, Close, Back, OptionsEntry, MasterToggle, YouTubeToggle, StealthToggle, SkipTimersToggle, UpdateRow };

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    void RebuildResources();
    void ComputeLayout();
    void Paint(HDC hdc);
    void DrawOneUiSwitch(HDC hdc, uint64_t switchId, RECT trackRc, bool isOn) const;
    HitZone HitTest(int x, int y) const;
    int Scale(int px) const;

    ToggleSiteCallback m_onToggle;
    ToggleYouTubeCallback m_onToggleYouTube;
    ToggleStealthCallback m_onToggleStealth;
    ToggleSkipTimersCallback m_onToggleSkipTimers;
    UpdateListsCallback m_onUpdate;
    DismissCallback m_onDismiss;

    HWND m_owner = nullptr;
    HWND m_hwnd = nullptr;
    UINT m_dpi = 96;
    UINT m_resDpi = 0;
    int m_railWidth = 42;
    bool m_rightSide = false;
    bool m_isHiding = false;
    ULONGLONG m_lastHideTick = 0;
    bool m_trackingMouse = false;
    bool m_optionsMode = false;
    HitZone m_hovered = HitZone::None;
    int m_scrollY = 0;
    int m_maxScrollY = 0;

    std::wstring m_host;
    bool m_paused = false;
    bool m_youtubeBlockOn = true;
    bool m_stealthOn = true;
    bool m_skipTimersOn = false;
    int m_blockedOnPage = 0;
    int m_totalRules = 0;
    bool m_updating = false;

    HFONT m_headerFont = nullptr;
    HFONT m_masterFont = nullptr;
    HFONT m_titleFont = nullptr;
    HFONT m_subFont = nullptr;
    HFONT m_valFont = nullptr;
    HFONT m_smallIconFont = nullptr;
    HBRUSH m_bgBrush = nullptr;
    HBRUSH m_cardBrush = nullptr;
    HBRUSH m_cardHoverBrush = nullptr;
    HBRUSH m_masterOnBrush = nullptr;
    HBRUSH m_masterOnHoverBrush = nullptr;
    HBRUSH m_divBrush = nullptr;
    HBRUSH m_switchOnBrush = nullptr;
    HBRUSH m_switchOffBrush = nullptr;
    HBRUSH m_thumbBrush = nullptr;
    GdiDoubleBuffer m_buf;

    RECT m_closeRect{};
    RECT m_backRect{};
    RECT m_optionsEntryRect{};
    RECT m_masterRect{};
    RECT m_groupRect{};
    RECT m_statsRowRect{};
    RECT m_youtubeRowRect{};
    RECT m_stealthRowRect{};
    RECT m_skipTimersRowRect{};
    RECT m_updateRowRect{};
    RECT m_auditCardRect{};

    SiteSecurityAudit m_audit;
    std::atomic<uint64_t> m_auditSeq{ 0 };
};
