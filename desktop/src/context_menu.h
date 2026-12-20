#pragma once

#include <windows.h>
#include <functional>
#include <string>
#include <vector>

#include "gdi_buffer.h"

struct ContextMenuItem {
    int id = 0;
    std::wstring label;
    bool enabled = true;
    bool separatorAfter = false;
    bool bold = false;
    bool accent = false;
};

// Minimal dark One UI custom right-click context menu for WebView2.
class ContextMenuPopup {
public:
    using SelectCallback = std::function<void(int itemId)>;

    ContextMenuPopup();
    ~ContextMenuPopup();

    bool Create(HINSTANCE hInstance, HWND owner);
    void Show(POINT screenPt, const std::vector<ContextMenuItem>& items, SelectCallback onSelect);
    void Hide();
    bool IsVisible() const;

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    void RebuildResources();
    void ComputeLayout(int& outW, int& outH);
    void Paint(HDC hdc);
    int Scale(int px) const;

    HWND m_owner = nullptr;
    HWND m_hwnd = nullptr;
    UINT m_dpi = 96;
    UINT m_resDpi = 0;
    int m_hovered = -1;
    bool m_trackingMouse = false;
    bool m_isHiding = false;

    std::vector<ContextMenuItem> m_items;
    std::vector<RECT> m_itemRects;
    SelectCallback m_onSelect;

    HFONT m_font = nullptr;
    HFONT m_boldFont = nullptr;
    HBRUSH m_bgBrush = nullptr;
    HBRUSH m_divBrush = nullptr;
    HPEN m_borderPen = nullptr;
    GdiDoubleBuffer m_buf;
};
