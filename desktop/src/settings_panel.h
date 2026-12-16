#pragma once

#include <windows.h>
#include <functional>
#include <string>
#include <vector>

enum class SettingsItemId {
    None = -1,
    Close = 0,
    SetDefaultBrowser = 1,
    CycleUserAgent = 2,
    NewWindow = 3
};

class SettingsPanel {
public:
    using ActionCallback = std::function<void(SettingsItemId)>;
    using DismissCallback = std::function<void()>;

    SettingsPanel(ActionCallback onAction, DismissCallback onDismiss);
    ~SettingsPanel();

    bool Create(HINSTANCE hInstance, HWND owner);
    void Show(int railWidthPx, const std::wstring& activeBrowserName);
    void UpdateActiveBrowser(const std::wstring& activeBrowserName);
    void Hide();
    bool IsVisible() const;
    void Reposition(int railWidthPx);

private:
    struct RowItem {
        SettingsItemId id;
        const wchar_t* glyph;
        std::wstring title;
        std::wstring subtitle;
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
    bool m_trackingMouse = false;
    SettingsItemId m_hovered = SettingsItemId::None;
    std::wstring m_activeBrowserName = L"Nanami Browser";

    HFONT m_headerFont = nullptr;
    HFONT m_titleFont = nullptr;
    HFONT m_subFont = nullptr;
    HFONT m_iconFont = nullptr;
    HFONT m_smallIconFont = nullptr;
    HBRUSH m_bgBrush = nullptr;
    HBRUSH m_rowBrush = nullptr;
    HBRUSH m_rowHoverBrush = nullptr;
    HBRUSH m_divBrush = nullptr;
    HBRUSH m_accentPillBrush = nullptr;

    RECT m_closeRect{};
    std::vector<RowItem> m_rows;
};
