#pragma once

#include <windows.h>
#include <functional>
#include <string>

#include "gdi_buffer.h"

class CoreBridge;

class SpotlightWindow {
public:
    using SubmitCallback = std::function<void(const std::wstring& rawInput, bool openInNewWindow)>;
    using DismissCallback = std::function<void()>;

    SpotlightWindow(CoreBridge& core, SubmitCallback onSubmit, DismissCallback onDismiss);
    ~SpotlightWindow();

    bool Create(HINSTANCE hInstance, HWND owner);
    void Show(const std::wstring& initialUrl);
    void Hide();
    bool IsVisible() const;
    bool WasJustHidden() const { return (GetTickCount64() - m_lastHideTick) < 280; }
    void Reposition();

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK EditSubclassProc(
        HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData
    );

    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    void RebuildResources();
    void Paint(HDC hdc);
    void UpdatePreview();
    void LayoutChildren();
    int Scale(int px) const;

    CoreBridge& m_core;
    SubmitCallback m_onSubmit;
    DismissCallback m_onDismiss;

    HWND m_owner = nullptr;
    HWND m_hwnd = nullptr;
    HWND m_edit = nullptr;
    UINT m_dpi = 96;
    UINT m_resDpi = 0;

    // Pre-created cached GDI resources (zero per-keystroke allocations)
    HFONT m_editFont = nullptr;
    HFONT m_iconFont = nullptr;
    HFONT m_badgeFont = nullptr;
    HFONT m_labelFont = nullptr;
    HFONT m_hintFont = nullptr;
    HBRUSH m_bgBrush = nullptr;
    HBRUSH m_pillBrush = nullptr;
    HPEN m_borderPen = nullptr;
    HPEN m_divPen = nullptr;
    GdiDoubleBuffer m_buf;

    std::wstring m_previewLabel = L"Search Bing";
    int m_previewKind = 1;
    bool m_isHiding = false;
    ULONGLONG m_lastHideTick = 0;
};
