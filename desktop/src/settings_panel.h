#pragma once

#include <windows.h>
#include <functional>
#include <string>
#include <vector>

#include "browser_store.h"
#include "gdi_buffer.h"

enum class SettingsItemId {
    None = -1,
    Close = 0,
    ToggleMobileSite = 1,
    CycleDeviceUa = 2,
    CycleBrowserAs = 3,
    SetDefaultBrowser = 4,
    ToggleAgentBridge = 5,
    CheckUpdates = 6,
    InstallRotator = 7,
    NewWindow = 8,
    ToggleSidebarSide = 9,
    OpenSearchEngines = 10,
    ToggleAlwaysFocus = 11,
    ToggleGlobalSpotlight = 12,
    OpenMicrosoftReferral = 13,
    OpenSitePermissions = 14,
    ToggleAdaptiveSiteSearch = 15,
    OpenDynamicSearch = 16
};

struct SitePermissionEntry {
    std::wstring origin;
    std::wstring hostLabel;
    int kind = 0; // COREWEBVIEW2_PERMISSION_KIND
    std::wstring kindLabel;
    bool allowed = false;
};

// Samsung One UI inspired Settings slideout with grouped rounded cards + Search Engine sub-page.
class SettingsPanel {
public:
    using ActionCallback = std::function<void(SettingsItemId)>;
    using SearchEngineChangedCallback = std::function<void()>;
    using DeleteEngineCallback = std::function<void(const std::wstring& id, const std::wstring& name)>;
    using PermissionChangeCallback = std::function<void(const SitePermissionEntry& entry, int newState)>; // 0=Reset, 1=Allow, 2=Block
    using DismissCallback = std::function<void()>;

    SettingsPanel(ActionCallback onAction, SearchEngineChangedCallback onSearchEngineChanged, DeleteEngineCallback onDeleteEngine, DismissCallback onDismiss);
    ~SettingsPanel();

    bool Create(HINSTANCE hInstance, HWND owner);
    void SetRightSide(bool rightSide) { m_rightSide = rightSide; }
    void SetPermissionChangeCallback(PermissionChangeCallback cb) { m_onPermissionChange = std::move(cb); }
    void UpdateSitePermissions(std::vector<SitePermissionEntry> perms);
    void Show(int railWidthPx, const std::wstring& deviceName, const std::wstring& browserName, bool mobileSiteMode, bool agentBridgeEnabled, bool sidebarOnRight, bool alwaysFocusEnabled, bool globalSpotlightEnabled, bool adaptiveSiteSearchEnabled, const std::wstring& buildLabel);
    void UpdateState(const std::wstring& deviceName, const std::wstring& browserName, bool mobileSiteMode, bool agentBridgeEnabled, bool sidebarOnRight, bool alwaysFocusEnabled, bool globalSpotlightEnabled, bool adaptiveSiteSearchEnabled);
    void Hide();
    bool IsVisible() const;
    bool WasJustHidden() const { return (GetTickCount64() - m_lastHideTick) < 280; }
    void Reposition(int railWidthPx);

private:
    struct RowItem {
        SettingsItemId id;
        std::wstring title;
        std::wstring subtitle;
        bool accentSubtitle = false;
        int groupIndex = 0;
        bool isFirstInGroup = false;
        bool isLastInGroup = false;
        RECT rect{};
        int titleH = 18;
    };

    struct EngineRowRect {
        std::wstring id;
        bool isBuiltIn = false;
        RECT cardRect{};
        RECT deleteRect{};
    };

    struct PermRowRect {
        size_t permIndex = 0;
        RECT cardRect{};
        RECT badgeRect{};
        RECT resetRect{};
    };

    struct DynamicRowRect {
        int kind = 0; // 0 = learned site (toggle + delete), 1 = ignored prompt (delete/unmute), 2 = built-in site (toggle)
        std::wstring host;
        std::wstring title;
        std::wstring subtitle;
        bool enabled = true;
        RECT cardRect{};
        RECT deleteRect{};
    };

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK ChildEditProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData);
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    void RebuildResources();
    void ReloadEngines();
    void ReloadDynamicSearchData();
    void SetSearchEngineMode(bool enable);
    void SetPermissionsMode(bool enable);
    void SetDynamicSearchMode(bool enable);
    void HandleAddCustomEngine();
    void ComputeLayout();
    void Paint(HDC hdc);
    void PaintMainSettings(HDC hdc, int w, int h);
    void PaintSearchEngines(HDC hdc, int w, int h);
    void PaintSitePermissions(HDC hdc, int w, int h);
    void PaintDynamicSearch(HDC hdc, int w, int h);
    SettingsItemId HitTest(int x, int y) const;
    int Scale(int px) const;

    ActionCallback m_onAction;
    SearchEngineChangedCallback m_onSearchEngineChanged;
    DeleteEngineCallback m_onDeleteEngine;
    PermissionChangeCallback m_onPermissionChange;
    DismissCallback m_onDismiss;

    HWND m_owner = nullptr;
    HWND m_hwnd = nullptr;
    HWND m_nameEdit = nullptr;
    HWND m_urlEdit = nullptr;
    HWND m_permSearchEdit = nullptr;
    UINT m_dpi = 96;
    UINT m_resDpi = 0;
    int m_railWidth = 42;
    bool m_isHiding = false;
    ULONGLONG m_lastHideTick = 0;
    bool m_trackingMouse = false;
    SettingsItemId m_hovered = SettingsItemId::None;

    bool m_searchEngineMode = false;
    bool m_permissionsMode = false;
    bool m_dynamicSearchMode = false;
    int m_scrollY = 0;
    int m_maxScrollY = 0;
    int m_engineScrollY = 0;
    int m_engineMaxScrollY = 0;
    int m_permScrollY = 0;
    int m_permMaxScrollY = 0;
    int m_dynScrollY = 0;
    int m_dynMaxScrollY = 0;
    std::vector<SiteSearchContext> m_learnedSites;
    std::vector<SiteSearchContext> m_builtInSites;
    std::vector<std::wstring> m_ignoredSites;
    std::vector<std::wstring> m_disabledSites;
    std::vector<DynamicRowRect> m_dynRects;
    RECT m_dynMasterRect{};
    RECT m_dynLearnedHdrRect{};
    RECT m_dynIgnoredHdrRect{};
    RECT m_dynBuiltInHdrRect{};
    bool m_hoveredDynMaster = false;
    int m_hoveredDynIdx = -1;
    bool m_hoveredDynDelete = false;
    std::vector<SitePermissionEntry> m_perms;
    std::vector<PermRowRect> m_permRects;
    std::wstring m_permQuery;
    RECT m_permSearchBoxRect{};
    int m_hoveredPermIdx = -1;
    bool m_hoveredPermReset = false;

    std::wstring m_deviceName = L"My PC (Windows)";
    std::wstring m_browserName = L"Nanami Browser";
    std::wstring m_buildLabel = L"Rotator 2-01";
    std::wstring m_activeEngineId = L"bing";
    std::wstring m_activeEngineName = L"Bing";
    std::vector<SearchEngineEntry> m_engines;
    std::vector<EngineRowRect> m_engineRects;
    std::wstring m_engineStatus;
    bool m_engineStatusError = false;
    bool m_newAutocompleteGoogle = false;
    bool m_activeIsCustom = false;
    bool m_activeCustomAcGoogle = false;
    int m_hoveredEngineIdx = -1;
    bool m_hoveredEngineDelete = false;
    bool m_hoveredBack = false;
    bool m_hoveredAddBtn = false;
    int m_hoveredAcPill = 0; // 1=newBing, 2=newGoogle, 3=activeBing, 4=activeGoogle

    bool m_mobileSiteMode = false;
    bool m_agentBridgeEnabled = true;
    bool m_sidebarOnRight = false;
    bool m_alwaysFocusEnabled = false;
    bool m_globalSpotlightEnabled = false;
    bool m_adaptiveSiteSearchEnabled = true;
    bool m_rightSide = false;

    HFONT m_headerFont = nullptr;
    HFONT m_sectionFont = nullptr;
    HFONT m_titleFont = nullptr;
    HFONT m_subFont = nullptr;
    HFONT m_editFont = nullptr;
    HFONT m_smallIconFont = nullptr;
    HBRUSH m_bgBrush = nullptr;
    HBRUSH m_cardBrush = nullptr;
    HBRUSH m_cardHoverBrush = nullptr;
    HBRUSH m_divBrush = nullptr;
    HBRUSH m_editBrush = nullptr;
    HBRUSH m_switchOnBrush = nullptr;
    HBRUSH m_switchOffBrush = nullptr;
    HBRUSH m_thumbBrush = nullptr;
    GdiDoubleBuffer m_buf;

    RECT m_closeRect{};
    RECT m_backRect{};
    RECT m_activeAcCardRect{};
    RECT m_activeAcBingRect{};
    RECT m_activeAcGoogleRect{};
    RECT m_addCardRect{};
    RECT m_nameBoxRect{};
    RECT m_urlBoxRect{};
    RECT m_newAcBingRect{};
    RECT m_newAcGoogleRect{};
    RECT m_addBtnRect{};
    struct SettingsGroup {
        std::wstring title;
        RECT rect{};
    };
    std::vector<SettingsGroup> m_groups;
    std::vector<RowItem> m_rows;
};
