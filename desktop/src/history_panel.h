#pragma once

#include <windows.h>
#include <functional>
#include <string>
#include <vector>

#include "browser_store.h"
#include "core_bridge.h"
#include "gdi_buffer.h"

class HistoryPanel {
public:
    using NavigateCallback = std::function<void(const std::wstring& url, bool newWindow)>;
    using ClearHistoryCallback = std::function<void()>;
    using ToggleLanSyncCallback = std::function<void(bool enabled)>;
    using DismissCallback = std::function<void()>;

    HistoryPanel(
        NavigateCallback onNavigate,
        ClearHistoryCallback onClearHistory,
        ToggleLanSyncCallback onToggleLanSync,
        DismissCallback onDismiss
    );
    ~HistoryPanel();

    bool Create(HINSTANCE hInstance, HWND owner);
    void SetRightSide(bool rightSide) { m_rightSide = rightSide; }
    void Show(int railWidthPx, const std::vector<HistoryEntry>& history, const std::vector<LanPeerEntry>& peers, bool lanSyncEnabled);
    void RefreshData(const std::vector<HistoryEntry>& history, const std::vector<LanPeerEntry>& peers, bool lanSyncEnabled);
    void Hide();
    bool IsVisible() const;
    bool WasJustHidden() const { return (GetTickCount64() - m_lastHideTick) < 280; }
    void Reposition(int railWidthPx);

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    void RebuildResources();
    void ComputeLayout();
    void Paint(HDC hdc);
    int Scale(int px) const;

    NavigateCallback m_onNavigate;
    ClearHistoryCallback m_onClearHistory;
    ToggleLanSyncCallback m_onToggleLanSync;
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
    int m_activeTab = 0; // 0 = History, 1 = Devices (LAN)
    int m_hoveredRow = -1;
    int m_hoveredSpecial = 0; // 1=close, 2=tab0, 3=tab1, 4=actionBtn
    int m_scrollOffset = 0;
    bool m_lanSyncEnabled = true;

    std::vector<HistoryEntry> m_history;
    std::vector<LanPeerEntry> m_peers;

    HFONT m_headerFont = nullptr;
    HFONT m_tabFont = nullptr;
    HFONT m_titleFont = nullptr;
    HFONT m_subFont = nullptr;
    HFONT m_smallIconFont = nullptr;
    HBRUSH m_bgBrush = nullptr;
    HBRUSH m_rowBrush = nullptr;
    HBRUSH m_rowHoverBrush = nullptr;
    HBRUSH m_divBrush = nullptr;
    HBRUSH m_accentPillBrush = nullptr;
    HBRUSH m_switchOnBrush = nullptr;
    HBRUSH m_switchOffBrush = nullptr;
    HBRUSH m_thumbBrush = nullptr;
    GdiDoubleBuffer m_buf;

    RECT m_closeRect{};
    RECT m_tab0Rect{};
    RECT m_tab1Rect{};
    RECT m_actionBtnRect{};
    std::vector<RECT> m_itemRects;
};
