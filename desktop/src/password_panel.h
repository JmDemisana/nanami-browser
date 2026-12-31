#pragma once

#include <windows.h>
#include <functional>
#include <string>
#include <vector>

#include "browser_store.h"
#include "core_bridge.h"
#include "gdi_buffer.h"

class PasswordPanel {
public:
    using FillCallback = std::function<void(const SavedCredential& cred, bool copyOnly)>;
    using ImportCsvCallback = std::function<void()>;
    using ExportCsvCallback = std::function<void()>;
    using VaultChangedCallback = std::function<void()>;
    using AutofillModeCallback = std::function<void(bool useOsAutofill)>;
    using DismissCallback = std::function<void()>;

    PasswordPanel(
        const CoreBridge& core,
        FillCallback onFill,
        ImportCsvCallback onImportCsv,
        ExportCsvCallback onExportCsv,
        VaultChangedCallback onVaultChanged,
        AutofillModeCallback onAutofillModeChanged,
        DismissCallback onDismiss
    );
    ~PasswordPanel();

    bool Create(HINSTANCE hInstance, HWND owner);
    void SetRightSide(bool rightSide) { m_rightSide = rightSide; }
    void Show(int railWidthPx, const std::wstring& currentHost, const std::vector<SavedCredential>& creds, bool useOsAutofill);
    void Refresh(const std::wstring& currentHost, const std::vector<SavedCredential>& creds);
    void Hide();
    bool IsVisible() const;
    bool WasJustHidden() const { return (GetTickCount64() - m_lastHideTick) < 280; }
    void Reposition(int railWidthPx);

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK ChildEditProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData);
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    void RebuildResources();
    void ApplyFilter();
    void ComputeLayout();
    void LayoutChildEdits();
    void BeginWindowsHelloUnlock(int pendingAction); // 1 = reveal vault, 2 = start sharing, 3 = push to phone
    void StartSharingNow();
    void StopSharingNow();
    void StartPushToPhone();
    void StartPullFromSelectedPeer();
    void UpdateSyncTimer();
    void Paint(HDC hdc);
    void PaintOptionsView(HDC hdc, int w, int h);
    void PaintSyncView(HDC hdc, int w, int h);
    int Scale(int px) const;

    const CoreBridge& m_core;
    FillCallback m_onFill;
    ImportCsvCallback m_onImportCsv;
    ExportCsvCallback m_onExportCsv;
    VaultChangedCallback m_onVaultChanged;
    AutofillModeCallback m_onAutofillModeChanged;
    DismissCallback m_onDismiss;

    HWND m_owner = nullptr;
    HWND m_hwnd = nullptr;
    HWND m_searchEdit = nullptr;
    HWND m_addrEdit = nullptr;
    HWND m_codeEdit = nullptr;
    UINT m_dpi = 96;
    UINT m_resDpi = 0;
    int m_railWidth = 42;
    bool m_rightSide = false;
    bool m_isHiding = false;
    bool m_authenticating = false;
    int m_pendingHelloAction = 1; // 1 = reveal, 2 = share
    ULONGLONG m_lastHideTick = 0;
    bool m_trackingMouse = false;
    int m_hoveredRow = -1;
    int m_hoveredSpecial = 0; // 1=close, 2=importCsv, 3=revealToggle, 4=syncBtn, 5=backBtn, 6=shareBtn, 7=pullBtn, 8=exportCsv, 9=afInApp, 10=afOs, 11=optionsEntry
    int m_scrollOffset = 0;
    bool m_revealed = false;
    bool m_useOsAutofill = false;
    bool m_optionsMode = false;
    std::wstring m_authError;

    // Sync from other devices state
    bool m_syncMode = false;
    int m_syncTab = 0; // 0 = Send to phone (Public Wi-Fi safe outbound TCP), 1 = Pull from device
    bool m_pulling = false;
    bool m_pushing = false;
    std::wstring m_shareCode;
    int m_shareCount = 0;
    std::vector<VaultPeerEntry> m_vaultPeers;
    int m_selectedPeerIdx = -1;
    std::wstring m_addrInput;
    std::wstring m_codeInput;
    std::wstring m_syncStatus;
    bool m_syncStatusError = false;
    bool m_syncStatusOk = false;

    std::wstring m_currentHost;
    std::wstring m_searchQuery;
    std::vector<SavedCredential> m_allSortedCreds;
    std::vector<SavedCredential> m_filteredCreds;
    size_t m_matchingCount = 0;

    HFONT m_headerFont = nullptr;
    HFONT m_codeFont = nullptr;
    HFONT m_titleFont = nullptr;
    HFONT m_subFont = nullptr;
    HFONT m_searchFont = nullptr;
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
    RECT m_backRect{};
    RECT m_revealRect{};
    RECT m_optionsEntryRect{};
    RECT m_afInAppRect{};
    RECT m_afOsRect{};
    RECT m_searchRect{};
    RECT m_syncBtnRect{};
    RECT m_importRect{};
    RECT m_exportRect{};
    RECT m_shareCardRect{};
    RECT m_shareActionRect{};
    RECT m_syncTab0Rect{};
    RECT m_syncTab1Rect{};
    RECT m_addrBoxRect{};
    RECT m_codeBoxRect{};
    RECT m_pullBtnRect{};
    std::vector<RECT> m_itemRects;
    std::vector<RECT> m_peerRects;
};
