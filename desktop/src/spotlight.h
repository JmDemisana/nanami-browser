#pragma once

#include <windows.h>
#include <atomic>
#include <functional>
#include <string>
#include <vector>

#include "browser_store.h"
#include "gdi_buffer.h"
#include "instant_answers.h"

class CoreBridge;

class SpotlightWindow {
public:
    using SubmitCallback = std::function<void(const std::wstring& rawInput, bool openInNewWindow)>;
    using DismissCallback = std::function<void()>;
    using CopyLinkCallback = std::function<void(const std::wstring& url)>;

    SpotlightWindow(CoreBridge& core, SubmitCallback onSubmit, DismissCallback onDismiss, CopyLinkCallback onCopyLink = nullptr);
    ~SpotlightWindow();

    bool Create(HINSTANCE hInstance, HWND owner);
    void SetStandaloneMode(bool standalone) { m_standaloneMode = standalone; }
    void Show(const std::wstring& initialUrl, bool selectAll = true, const std::wstring& pageUrl = L"", const SiteSearchContext& siteSearch = {});
    void AppendTypedText(const std::wstring& typed);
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
    void UpdatePreviewAndSuggestions();
    void MergeSuggestions();
    void ResizeForSuggestions();
    void SubmitSelection(bool openInNewWindow);
    void LayoutChildren();
    bool HasCopyablePageUrl() const;
    int Scale(int px) const;

    CoreBridge& m_core;
    SubmitCallback m_onSubmit;
    DismissCallback m_onDismiss;
    CopyLinkCallback m_onCopyLink;

    HWND m_owner = nullptr;
    HWND m_hwnd = nullptr;
    HWND m_edit = nullptr;
    UINT m_dpi = 96;
    UINT m_resDpi = 0;

    HFONT m_editFont = nullptr;
    HFONT m_iconFont = nullptr;
    HFONT m_smallIconFont = nullptr;
    HFONT m_badgeFont = nullptr;
    HFONT m_labelFont = nullptr;
    HFONT m_answerTitleFont = nullptr;
    HFONT m_hintFont = nullptr;
    HBRUSH m_bgBrush = nullptr;
    HBRUSH m_answerBgBrush = nullptr;
    HBRUSH m_pillBrush = nullptr;
    HBRUSH m_rowHoverBrush = nullptr;
    HPEN m_borderPen = nullptr;
    HPEN m_divPen = nullptr;
    GdiDoubleBuffer m_buf;

    bool m_standaloneMode = false;
    SiteSearchContext m_siteSearch;
    bool m_useSiteSearch = false;
    std::wstring m_defaultEngineName = L"Bing";
    RECT m_modePillRect{};
    bool m_modePillHover = false;
    std::wstring m_currentQuery;
    std::wstring m_pageUrl;
    std::wstring m_autoDomainUrl;
    std::wstring m_previewLabel = L"Search Bing";
    int m_previewKind = 1;
    bool m_isHiding = false;
    bool m_trackingMouse = false;
    ULONGLONG m_lastHideTick = 0;
    RECT m_copyBtnRect{};
    bool m_copyHover = false;
    bool m_copiedFeedback = false;

    SpotlightInstantAnswer m_instantAnswer;
    RECT m_answerRect{};
    bool m_answerHover = false;
    bool m_answerCopied = false;

    std::vector<SpotlightSuggestion> m_localSugs;
    std::vector<SpotlightSuggestion> m_webSugs;
    std::vector<SpotlightSuggestion> m_mergedSugs;
    std::vector<RECT> m_sugRects;
    int m_selectedIndex = -1;
    std::atomic<uint64_t> m_querySeq{ 0 };
};
