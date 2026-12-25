#pragma once

#include <windows.h>
#include <functional>
#include <string>

#include "gdi_buffer.h"

// Floating Samsung One UI Dark Find-in-Page bar replacing Edge's built-in Ctrl+F UI.
class FindBar {
public:
    using QueryCallback = std::function<void(const std::wstring&)>;
    using StepCallback = std::function<void(bool forward)>;
    using CloseCallback = std::function<void()>;

    FindBar(QueryCallback onQuery, StepCallback onStep, CloseCallback onClose);
    ~FindBar();

    bool Create(HINSTANCE hInstance, HWND owner);
    void SetRightSide(bool rightSide) { m_rightSide = rightSide; }
    void Show(int railWidthPx);
    void Hide();
    bool IsVisible() const;
    bool WasJustHidden() const { return (GetTickCount64() - m_lastHideTick) < 280; }
    void Reposition(int railWidthPx);
    void UpdateMatches(int current, int total);
    std::wstring GetQuery() const { return m_query; }

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK EditProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData);
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    void RebuildResources();
    void ComputeLayout();
    void Paint(HDC hdc);
    int Scale(int px) const;

    QueryCallback m_onQuery;
    StepCallback m_onStep;
    CloseCallback m_onClose;

    HWND m_owner = nullptr;
    HWND m_hwnd = nullptr;
    HWND m_edit = nullptr;
    UINT m_dpi = 96;
    UINT m_resDpi = 0;
    int m_railWidth = 42;
    bool m_rightSide = false;
    bool m_isHiding = false;
    bool m_trackingMouse = false;
    bool m_queryPending = false;
    ULONGLONG m_lastHideTick = 0;

    std::wstring m_query;
    int m_currentMatch = 0;
    int m_totalMatches = 0;
    int m_hoveredBtn = 0; // 1=prev, 2=next, 3=close

    RECT m_iconRect{};
    RECT m_countRect{};
    RECT m_prevRect{};
    RECT m_nextRect{};
    RECT m_closeRect{};

    HFONT m_editFont = nullptr;
    HFONT m_countFont = nullptr;
    HFONT m_iconFont = nullptr;
    HBRUSH m_bgBrush = nullptr;
    GdiDoubleBuffer m_buf;
};
