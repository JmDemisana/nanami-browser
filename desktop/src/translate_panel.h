#pragma once

#include <windows.h>
#include <functional>
#include <string>
#include <vector>

#include "gdi_buffer.h"

struct TranslateLangOption {
    const wchar_t* code;
    const wchar_t* name;
};

// Samsung One UI Translate slideout panel with target language picker and per-site auto-translate.
class TranslatePanel {
public:
    using ToggleTranslateCallback = std::function<void(bool enable)>;
    using SelectLangCallback = std::function<void(const std::wstring& langCode)>;
    using ToggleAutoSiteCallback = std::function<void(bool autoSite)>;
    using DismissCallback = std::function<void()>;

    TranslatePanel(
        ToggleTranslateCallback onToggleTranslate,
        SelectLangCallback onSelectLang,
        ToggleAutoSiteCallback onToggleAutoSite,
        DismissCallback onDismiss
    );
    ~TranslatePanel();

    bool Create(HINSTANCE hInstance, HWND owner);
    void SetRightSide(bool rightSide) { m_rightSide = rightSide; }
    void Show(int railWidthPx, const std::wstring& host, bool translated, const std::wstring& targetLang, bool autoSite);
    void UpdateState(const std::wstring& host, bool translated, const std::wstring& targetLang, bool autoSite);
    void Hide();
    bool IsVisible() const;
    bool WasJustHidden() const { return (GetTickCount64() - m_lastHideTick) < 280; }
    void Reposition(int railWidthPx);

    static const std::vector<TranslateLangOption>& Languages();
    static std::wstring LanguageDisplayName(const std::wstring& code);

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    void RebuildResources();
    void ComputeLayout();
    void Paint(HDC hdc);
    int Scale(int px) const;

    ToggleTranslateCallback m_onToggleTranslate;
    SelectLangCallback m_onSelectLang;
    ToggleAutoSiteCallback m_onToggleAutoSite;
    DismissCallback m_onDismiss;

    HWND m_owner = nullptr;
    HWND m_hwnd = nullptr;
    UINT m_dpi = 96;
    UINT m_resDpi = 0;
    int m_railWidth = 42;
    bool m_rightSide = false;
    bool m_isHiding = false;
    ULONGLONG m_lastHideTick = 0;
    bool m_trackingMouse = false;

    std::wstring m_host;
    bool m_translated = false;
    std::wstring m_targetLang = L"en";
    bool m_autoSite = false;

    int m_hoveredSpecial = 0; // 1=close, 2=masterToggle, 3=autoSiteToggle
    int m_hoveredLang = -1;
    int m_scrollOffset = 0;
    int m_maxScroll = 0;

    RECT m_closeRect{};
    RECT m_masterRect{};
    RECT m_autoSiteRect{};
    RECT m_langViewport{};
    std::vector<RECT> m_langRects;

    GdiDoubleBuffer m_buf;
    HFONT m_headerFont = nullptr;
    HFONT m_masterFont = nullptr;
    HFONT m_sectionFont = nullptr;
    HFONT m_titleFont = nullptr;
    HFONT m_subFont = nullptr;
    HFONT m_smallIconFont = nullptr;
    HBRUSH m_bgBrush = nullptr;
    HBRUSH m_divBrush = nullptr;
};
