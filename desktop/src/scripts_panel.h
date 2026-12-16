#pragma once

#include <windows.h>
#include <functional>
#include <string>
#include <vector>

#include "browser_store.h"
#include "gdi_buffer.h"

class ScriptsPanel {
public:
    using ToggleCallback = std::function<void(const std::wstring& id, bool newEnabled)>;
    using EditCallback = std::function<void(const std::wstring& fullPath)>;
    using NewCallback = std::function<void(bool isCss)>;
    using ImportCallback = std::function<void()>;
    using OpenFolderCallback = std::function<void()>;
    using DismissCallback = std::function<void()>;

    ScriptsPanel(
        ToggleCallback onToggle,
        EditCallback onEdit,
        NewCallback onNew,
        ImportCallback onImport,
        OpenFolderCallback onOpenFolder,
        DismissCallback onDismiss
    );
    ~ScriptsPanel();

    bool Create(HINSTANCE hInstance, HWND owner);
    void Show(int railWidthPx, const std::wstring& currentUrl, std::vector<UserScriptEntry> scripts);
    void UpdateScripts(const std::wstring& currentUrl, std::vector<UserScriptEntry> scripts);
    void Reposition(int railWidthPx);
    void Hide();
    bool IsVisible() const;
    bool WasJustHidden() const { return (GetTickCount64() - m_lastHideTick) < 280; }

private:
    struct DisplayRow {
        bool isHeader = false;
        std::wstring headerText;
        size_t scriptIndex = 0;
        bool runningHere = false;
        RECT rowRect{};
        RECT toggleRect{};
    };

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    int Scale(int px) const;
    void RebuildResources();
    void RebuildDisplayRows();
    void ComputeLayout();
    void Paint(HDC hdc);

    ToggleCallback m_onToggle;
    EditCallback m_onEdit;
    NewCallback m_onNew;
    ImportCallback m_onImport;
    OpenFolderCallback m_onOpenFolder;
    DismissCallback m_onDismiss;

    HWND m_owner = nullptr;
    HWND m_hwnd = nullptr;
    UINT m_dpi = 96;
    UINT m_resDpi = 0;
    int m_railWidth = 42;
    bool m_trackingMouse = false;
    bool m_isHiding = false;
    ULONGLONG m_lastHideTick = 0;

    std::wstring m_currentUrl;
    std::vector<UserScriptEntry> m_scripts;
    std::vector<DisplayRow> m_rows;
    int m_scrollOffset = 0;
    int m_maxScroll = 0;

    RECT m_closeRect{};
    RECT m_listViewport{};
    RECT m_newCssRect{};
    RECT m_newJsRect{};
    RECT m_importRect{};
    RECT m_folderRect{};

    int m_hoveredRow = -1;
    int m_hoveredBtn = 0; // 0 none, 1 close, 2 newCss, 3 newJs, 4 import, 5 folder

    GdiDoubleBuffer m_buf;
    HFONT m_headerFont = nullptr;
    HFONT m_sectionFont = nullptr;
    HFONT m_titleFont = nullptr;
    HFONT m_subFont = nullptr;
    HFONT m_badgeFont = nullptr;
    HFONT m_smallIconFont = nullptr;
    HBRUSH m_bgBrush = nullptr;
    HBRUSH m_divBrush = nullptr;
};
