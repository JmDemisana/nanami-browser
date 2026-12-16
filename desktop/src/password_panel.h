#pragma once

#include <windows.h>
#include <functional>
#include <string>
#include <vector>

#include "browser_store.h"
#include "gdi_buffer.h"

class PasswordPanel {
public:
    using FillCallback = std::function<void(const SavedCredential& cred, bool copyOnly)>;
    using ImportCsvCallback = std::function<void()>;
    using DismissCallback = std::function<void()>;

    PasswordPanel(FillCallback onFill, ImportCsvCallback onImportCsv, DismissCallback onDismiss);
    ~PasswordPanel();

    bool Create(HINSTANCE hInstance, HWND owner);
    void Show(int railWidthPx, const std::wstring& currentHost, const std::vector<SavedCredential>& creds);
    void Refresh(const std::wstring& currentHost, const std::vector<SavedCredential>& creds);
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

    FillCallback m_onFill;
    ImportCsvCallback m_onImportCsv;
    DismissCallback m_onDismiss;

    HWND m_owner = nullptr;
    HWND m_hwnd = nullptr;
    UINT m_dpi = 96;
    UINT m_resDpi = 0;
    int m_railWidth = 42;
    bool m_isHiding = false;
    ULONGLONG m_lastHideTick = 0;
    bool m_trackingMouse = false;
    int m_hoveredRow = -1;
    int m_hoveredSpecial = 0; // 1=close, 2=importCsv, 3=revealToggle
    int m_scrollOffset = 0;
    bool m_revealed = false;

    std::wstring m_currentHost;
    std::vector<SavedCredential> m_sortedCreds;
    size_t m_matchingCount = 0;

    HFONT m_headerFont = nullptr;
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
    RECT m_revealRect{};
    RECT m_importRect{};
    std::vector<RECT> m_itemRects;
};
