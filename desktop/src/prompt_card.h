#pragma once

#include <windows.h>
#include <functional>
#include <string>

#include "gdi_buffer.h"

// Compact lower-left floating prompt card for external app launches,
// leave-page / unfinished-upload confirmations, JS dialogs, and permissions.
class PromptCard {
public:
    using DecisionCallback = std::function<void(bool accepted)>;

    PromptCard();
    ~PromptCard();

    bool Create(HINSTANCE hInstance, HWND owner);
    void SetRightSide(bool rightSide) { m_rightSide = rightSide; }
    void Show(
        int railWidthPx,
        const std::wstring& title,
        const std::wstring& body,
        const std::wstring& primaryBtn,
        const std::wstring& secondaryBtn,
        DecisionCallback onDecision,
        bool destructive = false
    );
    void DismissCancel();
    bool IsVisible() const;
    bool WasDismissed() const { return m_wasDismissed; }
    void Reposition(int railWidthPx);

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    void RebuildResources();
    void ComputeLayout();
    void Paint(HDC hdc);
    void Resolve(bool accepted, bool dismissed = false);
    int Scale(int px) const;

    HWND m_owner = nullptr;
    HWND m_hwnd = nullptr;
    UINT m_dpi = 96;
    UINT m_resDpi = 0;
    int m_railWidth = 42;
    bool m_rightSide = false;
    bool m_destructive = false;
    bool m_wasDismissed = false;
    bool m_isResolving = false;
    int m_hoveredBtn = 0; // 1 = primary, 2 = secondary
    bool m_trackingMouse = false;

    std::wstring m_title;
    std::wstring m_body;
    std::wstring m_primaryLabel;
    std::wstring m_secondaryLabel;
    DecisionCallback m_onDecision;

    HFONT m_titleFont = nullptr;
    HFONT m_bodyFont = nullptr;
    HFONT m_btnFont = nullptr;
    HBRUSH m_bgBrush = nullptr;
    HBRUSH m_primaryBrush = nullptr;
    HBRUSH m_primaryHoverBrush = nullptr;
    HBRUSH m_dangerBrush = nullptr;
    HBRUSH m_dangerHoverBrush = nullptr;
    HBRUSH m_secondaryBrush = nullptr;
    HBRUSH m_secondaryHoverBrush = nullptr;
    HPEN m_borderPen = nullptr;
    GdiDoubleBuffer m_buf;

    RECT m_primaryRect{};
    RECT m_secondaryRect{};
};
