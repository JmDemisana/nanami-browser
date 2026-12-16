#pragma once

#include <windows.h>
#include <functional>
#include <string>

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
    void Reposition();

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK EditSubclassProc(
        HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData
    );

    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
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
    HFONT m_editFont = nullptr;
    HBRUSH m_editBgBrush = nullptr;
    UINT m_dpi = 96;

    std::wstring m_previewLabel = L"Search Google";
    std::wstring m_previewUrl;
    int m_previewKind = 1;
    bool m_isHiding = false;
};
