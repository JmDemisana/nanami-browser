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
    using SaveCallback = std::function<void(const std::wstring& id, const std::wstring& newCode)>;
    using DeleteCallback = std::function<void(const std::wstring& id)>;
    using NewCallback = std::function<void(bool isCss)>;
    using ImportCallback = std::function<void()>;
    using OpenFolderCallback = std::function<void()>;
    using DismissCallback = std::function<void()>;

    ScriptsPanel(
        ToggleCallback onToggle,
        SaveCallback onSave,
        DeleteCallback onDelete,
        NewCallback onNew,
        ImportCallback onImport,
        OpenFolderCallback onOpenFolder,
        DismissCallback onDismiss
    );
    ~ScriptsPanel();

    bool Create(HINSTANCE hInstance, HWND owner);
    void SetRightSide(bool rightSide) { m_rightSide = rightSide; }
    void Show(int railWidthPx, const std::wstring& currentUrl, std::vector<UserScriptEntry> scripts);
    void UpdateScripts(const std::wstring& currentUrl, std::vector<UserScriptEntry> scripts);
    void OpenEditorById(const std::wstring& id);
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
        RECT editRect{};
        RECT deleteRect{};
        RECT toggleRect{};
    };

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK EditorEditProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData);
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    int Scale(int px) const;
    void RebuildResources();
    void RebuildDisplayRows();
    void ComputeLayout();
    void LayoutEditorControl();
    void EnterEditor(size_t scriptIndex);
    void ExitEditor();
    void Paint(HDC hdc);
    void PaintEditor(HDC hdc, int w, int h);

    ToggleCallback m_onToggle;
    SaveCallback m_onSave;
    DeleteCallback m_onDelete;
    NewCallback m_onNew;
    ImportCallback m_onImport;
    OpenFolderCallback m_onOpenFolder;
    DismissCallback m_onDismiss;

    HWND m_owner = nullptr;
    HWND m_hwnd = nullptr;
    HWND m_codeEdit = nullptr;
    UINT m_dpi = 96;
    UINT m_resDpi = 0;
    int m_railWidth = 42;
    bool m_rightSide = false;
    bool m_trackingMouse = false;
    bool m_isHiding = false;
    bool m_suppressDeactivate = false;
    ULONGLONG m_lastHideTick = 0;

    std::wstring m_currentUrl;
    std::vector<UserScriptEntry> m_scripts;
    std::vector<DisplayRow> m_rows;
    int m_scrollOffset = 0;
    int m_maxScroll = 0;

    bool m_editMode = false;
    std::wstring m_editingId;
    std::wstring m_editingName;
    bool m_editingIsCss = true;

    RECT m_closeRect{};
    RECT m_backRect{};
    RECT m_listViewport{};
    RECT m_newCssRect{};
    RECT m_newJsRect{};
    RECT m_importRect{};
    RECT m_folderRect{};
    RECT m_editorBoxRect{};
    RECT m_saveBtnRect{};
    RECT m_delBtnRect{};

    int m_hoveredRow = -1;
    int m_hoveredRowIcon = 0; // 0 none, 1 edit, 2 delete
    int m_hoveredBtn = 0;     // 0 none, 1 close, 2 newCss, 3 newJs, 4 import, 5 folder, 6 back, 7 save, 8 deleteInEditor

    GdiDoubleBuffer m_buf;
    HFONT m_headerFont = nullptr;
    HFONT m_sectionFont = nullptr;
    HFONT m_titleFont = nullptr;
    HFONT m_subFont = nullptr;
    HFONT m_badgeFont = nullptr;
    HFONT m_codeFont = nullptr;
    HFONT m_smallIconFont = nullptr;
    HBRUSH m_bgBrush = nullptr;
    HBRUSH m_cardBrush = nullptr;
    HBRUSH m_divBrush = nullptr;
};
