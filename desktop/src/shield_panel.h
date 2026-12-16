#pragma once

#include <windows.h>
#include <functional>
#include <string>

class ShieldPanel {
public:
    using ToggleSiteCallback = std::function<void()>;
    using UpdateListsCallback = std::function<void()>;
    using DismissCallback = std::function<void()>;

    ShieldPanel(ToggleSiteCallback onToggle, UpdateListsCallback onUpdate, DismissCallback onDismiss);
    ~ShieldPanel();

    bool Create(HINSTANCE hInstance, HWND owner);
    void Show(int railWidthPx, const std::wstring& host, bool paused, int blockedOnPage, int totalRules, bool updating);
    void UpdateState(const std::wstring& host, bool paused, int blockedOnPage, int totalRules, bool updating);
    void Hide();
    bool IsVisible() const;
    void Reposition(int railWidthPx);

private:
    enum class HitZone { None, Close, PowerBtn, UpdateBtn };

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    void RebuildResources();
    void ComputeLayout();
    void Paint(HDC hdc);
    HitZone HitTest(int x, int y) const;
    int Scale(int px) const;

    ToggleSiteCallback m_onToggle;
    UpdateListsCallback m_onUpdate;
    DismissCallback m_onDismiss;

    HWND m_owner = nullptr;
    HWND m_hwnd = nullptr;
    UINT m_dpi = 96;
    UINT m_resDpi = 0;
    int m_railWidth = 42;
    bool m_isHiding = false;
    bool m_trackingMouse = false;
    HitZone m_hovered = HitZone::None;

    std::wstring m_host;
    bool m_paused = false;
    int m_blockedOnPage = 0;
    int m_totalRules = 0;
    bool m_updating = false;

    HFONT m_headerFont = nullptr;
    HFONT m_hostFont = nullptr;
    HFONT m_bigNumFont = nullptr;
    HFONT m_titleFont = nullptr;
    HFONT m_subFont = nullptr;
    HFONT m_powerIconFont = nullptr;
    HFONT m_smallIconFont = nullptr;
    HBRUSH m_bgBrush = nullptr;
    HBRUSH m_cardBrush = nullptr;
    HBRUSH m_cardHoverBrush = nullptr;
    HBRUSH m_divBrush = nullptr;
    HBRUSH m_accentBrush = nullptr;
    HBRUSH m_accentHoverBrush = nullptr;
    HBRUSH m_mutedBtnBrush = nullptr;

    RECT m_closeRect{};
    RECT m_powerRect{};
    RECT m_updateRect{};
};
