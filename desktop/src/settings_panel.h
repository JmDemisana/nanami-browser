#pragma once

#include <windows.h>
#include <functional>
#include <string>
#include <vector>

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
    ToggleSidebarSide = 9
};

// Samsung One UI inspired Settings slideout with grouped rounded cards.
class SettingsPanel {
public:
    using ActionCallback = std::function<void(SettingsItemId)>;
    using DismissCallback = std::function<void()>;

    SettingsPanel(ActionCallback onAction, DismissCallback onDismiss);
    ~SettingsPanel();

    bool Create(HINSTANCE hInstance, HWND owner);
    void SetRightSide(bool rightSide) { m_rightSide = rightSide; }
    void Show(int railWidthPx, const std::wstring& deviceName, const std::wstring& browserName, bool mobileSiteMode, bool agentBridgeEnabled, bool sidebarOnRight, const std::wstring& buildLabel);
    void UpdateState(const std::wstring& deviceName, const std::wstring& browserName, bool mobileSiteMode, bool agentBridgeEnabled, bool sidebarOnRight);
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
    };

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    void RebuildResources();
    void ComputeLayout();
    void Paint(HDC hdc);
    SettingsItemId HitTest(int x, int y) const;
    int Scale(int px) const;

    ActionCallback m_onAction;
    DismissCallback m_onDismiss;

    HWND m_owner = nullptr;
    HWND m_hwnd = nullptr;
    UINT m_dpi = 96;
    UINT m_resDpi = 0;
    int m_railWidth = 42;
    bool m_isHiding = false;
    ULONGLONG m_lastHideTick = 0;
    bool m_trackingMouse = false;
    SettingsItemId m_hovered = SettingsItemId::None;

    std::wstring m_deviceName = L"My PC (Windows)";
    std::wstring m_browserName = L"Nanami Browser";
    std::wstring m_buildLabel = L"Rotator 2-01";
    bool m_mobileSiteMode = false;
    bool m_agentBridgeEnabled = true;
    bool m_sidebarOnRight = false;
    bool m_rightSide = false;

    HFONT m_headerFont = nullptr;
    HFONT m_sectionFont = nullptr;
    HFONT m_titleFont = nullptr;
    HFONT m_subFont = nullptr;
    HFONT m_smallIconFont = nullptr;
    HBRUSH m_bgBrush = nullptr;
    HBRUSH m_cardBrush = nullptr;
    HBRUSH m_cardHoverBrush = nullptr;
    HBRUSH m_divBrush = nullptr;
    HBRUSH m_switchOnBrush = nullptr;
    HBRUSH m_switchOffBrush = nullptr;
    HBRUSH m_thumbBrush = nullptr;
    GdiDoubleBuffer m_buf;

    RECT m_closeRect{};
    RECT m_group0Rect{};
    RECT m_group1Rect{};
    std::vector<RowItem> m_rows;
};
