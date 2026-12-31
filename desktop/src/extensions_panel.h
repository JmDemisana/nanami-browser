#pragma once

#include <windows.h>
#include <gdiplus.h>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "extension_manager.h"
#include "gdi_buffer.h"

class ExtensionsPanel {
public:
    using OpenStoreCallback = std::function<void()>;
    using InstallUrlCallback = std::function<void(const std::wstring& urlOrId)>;
    using LoadUnpackedCallback = std::function<void()>;
    using ToggleCallback = std::function<void(const std::wstring& id, bool newEnabled)>;
    using OpenPageCallback = std::function<void(const std::wstring& extUrl)>;
    using RemoveCallback = std::function<void(const std::wstring& id)>;
    using DismissCallback = std::function<void()>;

    ExtensionsPanel(
        OpenStoreCallback onOpenStore,
        InstallUrlCallback onInstallUrl,
        LoadUnpackedCallback onLoadUnpacked,
        ToggleCallback onToggle,
        OpenPageCallback onOpenPage,
        RemoveCallback onRemove,
        DismissCallback onDismiss
    );
    ~ExtensionsPanel();

    bool Create(HINSTANCE hInstance, HWND owner);
    void SetRightSide(bool rightSide) { m_rightSide = rightSide; }
    void Show(int railWidthPx, std::vector<ExtensionEntry> extensions);
    void UpdateExtensions(std::vector<ExtensionEntry> extensions);
    void SetStatus(const std::wstring& text, bool isError, bool busy = false);
    void Reposition(int railWidthPx);
    void Hide();
    bool IsVisible() const;
    bool WasJustHidden() const { return (GetTickCount64() - m_lastHideTick) < 280; }

private:
    struct RowLayout {
        size_t extIndex = 0;
        RECT cardRect{};
        RECT openRect{};
        RECT removeRect{};
        RECT toggleRect{};
        bool hasPage = false;
        bool isPopup = false;
        std::wstring pageUrl;
    };

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK UrlEditProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData);
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    int Scale(int px) const;
    void RebuildResources();
    void ComputeLayout();
    void LayoutUrlEdit();
    void TriggerInstallFromEdit();
    void Paint(HDC hdc);

    OpenStoreCallback m_onOpenStore;
    InstallUrlCallback m_onInstallUrl;
    LoadUnpackedCallback m_onLoadUnpacked;
    ToggleCallback m_onToggle;
    OpenPageCallback m_onOpenPage;
    RemoveCallback m_onRemove;
    DismissCallback m_onDismiss;

    HWND m_owner = nullptr;
    HWND m_hwnd = nullptr;
    HWND m_urlEdit = nullptr;
    UINT m_dpi = 96;
    UINT m_resDpi = 0;
    int m_railWidth = 42;
    bool m_rightSide = false;
    bool m_trackingMouse = false;
    bool m_isHiding = false;
    bool m_suppressDeactivate = false;
    bool m_optionsMode = false;
    ULONGLONG m_lastHideTick = 0;

    std::vector<ExtensionEntry> m_extensions;
    std::vector<RowLayout> m_rows;
    int m_scrollY = 0;
    int m_maxScrollY = 0;

    std::wstring m_statusText;
    bool m_statusError = false;
    bool m_busy = false;

    RECT m_closeRect{};
    RECT m_backRect{};
    RECT m_optionsEntryRect{};
    RECT m_storeBtnRect{};
    RECT m_unpackedBtnRect{};
    RECT m_urlBoxRect{};
    RECT m_installBtnRect{};
    RECT m_statusRect{};
    RECT m_listViewport{};

    int m_hoveredBtn = 0;      // 0 none, 1 close, 2 store, 3 unpacked, 4 install, 5 optionsEntry, 6 back
    int m_hoveredRow = -1;
    int m_hoveredRowAction = 0; // 0 none, 1 open, 2 remove, 3 toggle

    GdiDoubleBuffer m_buf;
    std::map<std::wstring, std::unique_ptr<Gdiplus::Bitmap>> m_iconCache;
    HFONT m_headerFont = nullptr;
    HFONT m_titleFont = nullptr;
    HFONT m_subFont = nullptr;
    HFONT m_badgeFont = nullptr;
    HFONT m_editFont = nullptr;
    HFONT m_smallIconFont = nullptr;
    HBRUSH m_bgBrush = nullptr;
    HBRUSH m_cardBrush = nullptr;
    HBRUSH m_editBrush = nullptr;
    HBRUSH m_divBrush = nullptr;
};
