#include "password_panel.h"

#include <commctrl.h>
#include <roapi.h>
#include <userconsentverifierinterop.h>
#include <windows.foundation.h>
#include <windows.security.credentials.ui.h>

#include <algorithm>
#include <atomic>
#include <thread>

namespace {

constexpr wchar_t kPasswordPanelClass[] = L"NanamiPasswordSlideout";
constexpr int kSearchEditId = 4101;
constexpr UINT WM_APP_HELLO_DONE = WM_APP + 51;

constexpr COLORREF kPanelBg = RGB(0x0D, 0x0E, 0x12);
constexpr COLORREF kRowBg = RGB(0x19, 0x1B, 0x22);
constexpr COLORREF kRowHover = RGB(0x22, 0x25, 0x2F);
constexpr COLORREF kBorderCol = RGB(0x26, 0x29, 0x34);
constexpr COLORREF kAccentPill = RGB(0x18, 0x27, 0x42);
constexpr COLORREF kAccentFg = RGB(0x3E, 0x91, 0xFF);
constexpr COLORREF kSwitchOff = RGB(0x4A, 0x4E, 0x5C);
constexpr COLORREF kThumbWhite = RGB(0xFA, 0xFB, 0xFF);
constexpr COLORREF kTextPrimary = RGB(0xF5, 0xF6, 0xFA);
constexpr COLORREF kTextMuted = RGB(0x90, 0x97, 0xAA);

HFONT CreatePwFluentFont(int px) {
    HFONT f = CreateFontW(
        -px, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe Fluent Icons"
    );
    if (!f) {
        f = CreateFontW(
            -px, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe MDL2 Assets"
        );
    }
    return f;
}

bool ContainsIgnoreCase(const std::wstring& hay, const std::wstring& needle) {
    if (needle.empty()) return false;
    std::wstring h = hay;
    std::wstring n = needle;
    for (auto& c : h) c = static_cast<wchar_t>(towlower(c));
    for (auto& c : n) c = static_cast<wchar_t>(towlower(c));
    return h.find(n) != std::wstring::npos;
}

using ConsentResult = ABI::Windows::Security::Credentials::UI::UserConsentVerificationResult;
using ConsentOp = ABI::Windows::Foundation::IAsyncOperation<ConsentResult>;
using ConsentHandler = ABI::Windows::Foundation::IAsyncOperationCompletedHandler<ConsentResult>;

class HelloCompletedHandler final : public ConsentHandler {
public:
    explicit HelloCompletedHandler(HANDLE ev) : m_event(ev) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == IID_IUnknown || riid == __uuidof(ConsentHandler)) {
            *ppv = static_cast<ConsentHandler*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }

    ULONG STDMETHODCALLTYPE AddRef() override { return static_cast<ULONG>(++m_ref); }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG c = static_cast<ULONG>(--m_ref);
        if (c == 0) delete this;
        return c;
    }

    HRESULT STDMETHODCALLTYPE Invoke(ConsentOp* op, AsyncStatus status) override {
        if (status == AsyncStatus::Completed && op) {
            op->GetResults(&m_result);
            m_hasResult = true;
        }
        SetEvent(m_event);
        return S_OK;
    }

    bool m_hasResult = false;
    ConsentResult m_result = ABI::Windows::Security::Credentials::UI::UserConsentVerificationResult_Canceled;

private:
    std::atomic<long> m_ref{ 1 };
    HANDLE m_event = nullptr;
};

// Returns: 1 = Verified (or device has no lock configured), 0 = Canceled / Failed
int PromptWindowsHelloSync(HWND ownerHwnd) {
    HRESULT initHr = RoInitialize(RO_INIT_MULTITHREADED);
    bool uninit = SUCCEEDED(initHr);

    int verified = 0;
    HSTRING classId = nullptr;
    const wchar_t* className = RuntimeClass_Windows_Security_Credentials_UI_UserConsentVerifier;
    if (SUCCEEDED(WindowsCreateString(className, static_cast<UINT32>(wcslen(className)), &classId))) {
        IUserConsentVerifierInterop* interop = nullptr;
        if (SUCCEEDED(RoGetActivationFactory(classId, IID_PPV_ARGS(&interop))) && interop) {
            HSTRING msgStr = nullptr;
            const wchar_t* msg = L"Verify your identity to view saved passwords in Nanami Browser";
            if (SUCCEEDED(WindowsCreateString(msg, static_cast<UINT32>(wcslen(msg)), &msgStr))) {
                ConsentOp* op = nullptr;
                HRESULT reqHr = interop->RequestVerificationForWindowAsync(ownerHwnd, msgStr, IID_PPV_ARGS(&op));
                if (SUCCEEDED(reqHr) && op) {
                    HANDLE ev = CreateEventW(nullptr, TRUE, FALSE, nullptr);
                    if (ev) {
                        auto* handler = new HelloCompletedHandler(ev);
                        if (SUCCEEDED(op->put_Completed(handler))) {
                            WaitForSingleObject(ev, 120000);
                            if (handler->m_hasResult) {
                                auto r = handler->m_result;
                                if (r == ABI::Windows::Security::Credentials::UI::UserConsentVerificationResult_Verified ||
                                    r == ABI::Windows::Security::Credentials::UI::UserConsentVerificationResult_DeviceNotPresent ||
                                    r == ABI::Windows::Security::Credentials::UI::UserConsentVerificationResult_NotConfiguredForUser) {
                                    verified = 1;
                                }
                            }
                        }
                        handler->Release();
                        CloseHandle(ev);
                    }
                    op->Release();
                } else {
                    // Older Windows without UserConsentVerifierInterop
                    verified = 1;
                }
                WindowsDeleteString(msgStr);
            }
            interop->Release();
        } else {
            verified = 1;
        }
        WindowsDeleteString(classId);
    } else {
        verified = 1;
    }

    if (uninit) RoUninitialize();
    return verified;
}

} // namespace

PasswordPanel::PasswordPanel(FillCallback onFill, ImportCsvCallback onImportCsv, DismissCallback onDismiss)
    : m_onFill(std::move(onFill)), m_onImportCsv(std::move(onImportCsv)), m_onDismiss(std::move(onDismiss)) {}

PasswordPanel::~PasswordPanel() {
    if (m_headerFont) DeleteObject(m_headerFont);
    if (m_titleFont) DeleteObject(m_titleFont);
    if (m_subFont) DeleteObject(m_subFont);
    if (m_searchFont) DeleteObject(m_searchFont);
    if (m_smallIconFont) DeleteObject(m_smallIconFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_rowBrush) DeleteObject(m_rowBrush);
    if (m_rowHoverBrush) DeleteObject(m_rowHoverBrush);
    if (m_divBrush) DeleteObject(m_divBrush);
    if (m_accentPillBrush) DeleteObject(m_accentPillBrush);
    if (m_switchOnBrush) DeleteObject(m_switchOnBrush);
    if (m_switchOffBrush) DeleteObject(m_switchOffBrush);
    if (m_thumbBrush) DeleteObject(m_thumbBrush);
    if (m_hwnd) DestroyWindow(m_hwnd);
}

int PasswordPanel::Scale(int px) const {
    return MulDiv(px, static_cast<int>(m_dpi), 96);
}

void PasswordPanel::RebuildResources() {
    if (m_resDpi == m_dpi && m_headerFont) return;
    m_resDpi = m_dpi;

    if (m_headerFont) DeleteObject(m_headerFont);
    if (m_titleFont) DeleteObject(m_titleFont);
    if (m_subFont) DeleteObject(m_subFont);
    if (m_searchFont) DeleteObject(m_searchFont);
    if (m_smallIconFont) DeleteObject(m_smallIconFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_rowBrush) DeleteObject(m_rowBrush);
    if (m_rowHoverBrush) DeleteObject(m_rowHoverBrush);
    if (m_divBrush) DeleteObject(m_divBrush);
    if (m_accentPillBrush) DeleteObject(m_accentPillBrush);
    if (m_switchOnBrush) DeleteObject(m_switchOnBrush);
    if (m_switchOffBrush) DeleteObject(m_switchOffBrush);
    if (m_thumbBrush) DeleteObject(m_thumbBrush);

    m_headerFont = CreateFontW(-Scale(17), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    m_titleFont = CreateFontW(-Scale(12), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    m_subFont = CreateFontW(-Scale(11), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    m_searchFont = CreateFontW(-Scale(13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    m_smallIconFont = CreatePwFluentFont(Scale(11));

    m_bgBrush = CreateSolidBrush(kPanelBg);
    m_rowBrush = CreateSolidBrush(kRowBg);
    m_rowHoverBrush = CreateSolidBrush(kRowHover);
    m_divBrush = CreateSolidBrush(kBorderCol);
    m_accentPillBrush = CreateSolidBrush(kAccentPill);
    m_switchOnBrush = CreateSolidBrush(kAccentFg);
    m_switchOffBrush = CreateSolidBrush(kSwitchOff);
    m_thumbBrush = CreateSolidBrush(kThumbWhite);

    if (m_searchEdit) {
        SendMessageW(m_searchEdit, WM_SETFONT, reinterpret_cast<WPARAM>(m_searchFont), TRUE);
    }
}

bool PasswordPanel::Create(HINSTANCE hInstance, HWND owner) {
    m_owner = owner;
    m_dpi = GetDpiForWindow(owner);
    if (m_dpi == 0) m_dpi = 96;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DROPSHADOW;
    wc.lpfnWndProc = PasswordPanel::WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kPasswordPanelClass;
    RegisterClassExW(&wc);

    m_hwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW,
        kPasswordPanelClass,
        L"",
        WS_POPUP | WS_CLIPCHILDREN,
        0, 0, Scale(310), Scale(520),
        owner, nullptr, hInstance, this
    );
    if (!m_hwnd) return false;

    m_searchEdit = CreateWindowExW(
        0, L"EDIT", L"",
        WS_CHILD | ES_AUTOHSCROLL | ES_LEFT,
        0, 0, 100, 22,
        m_hwnd,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(kSearchEditId)),
        hInstance, nullptr
    );
    if (m_searchEdit) {
        SetWindowSubclass(m_searchEdit, PasswordPanel::SearchEditProc, 1, reinterpret_cast<DWORD_PTR>(this));
    }

    RebuildResources();
    return true;
}

void PasswordPanel::Reposition(int railWidthPx) {
    if (!m_hwnd || !m_owner) return;
    m_railWidth = railWidthPx;
    m_dpi = GetDpiForWindow(m_owner);
    if (m_dpi == 0) m_dpi = 96;
    RebuildResources();

    RECT client{};
    GetClientRect(m_owner, &client);
    POINT topLeft{ railWidthPx + 1, 0 };
    ClientToScreen(m_owner, &topLeft);

    int panelW = (std::min)(Scale(312), (std::max)(Scale(236), static_cast<int>(client.right - client.left) - railWidthPx - Scale(24)));
    int panelH = (std::max)(Scale(280), static_cast<int>(client.bottom - client.top));

    SetWindowPos(m_hwnd, HWND_TOP, topLeft.x, topLeft.y, panelW, panelH, SWP_NOACTIVATE);
    ComputeLayout();
    LayoutSearchBox();
}

void PasswordPanel::ApplyFilter() {
    m_filteredCreds.clear();
    m_matchingCount = 0;

    std::wstring q = m_searchQuery;
    while (!q.empty() && iswspace(q.front())) q.erase(q.begin());
    while (!q.empty() && iswspace(q.back())) q.pop_back();

    for (const auto& c : m_allSortedCreds) {
        bool matchQuery = q.empty() ||
            ContainsIgnoreCase(c.siteName, q) ||
            ContainsIgnoreCase(c.url, q) ||
            ContainsIgnoreCase(c.username, q);
        if (!matchQuery) continue;

        bool siteMatch = !m_currentHost.empty() &&
            (ContainsIgnoreCase(c.url, m_currentHost) || ContainsIgnoreCase(c.siteName, m_currentHost));
        if (siteMatch) ++m_matchingCount;
        m_filteredCreds.push_back(c);
    }
    m_scrollOffset = 0;
    m_hoveredRow = -1;
}

void PasswordPanel::Refresh(const std::wstring& currentHost, const std::vector<SavedCredential>& creds) {
    m_currentHost = currentHost;
    m_allSortedCreds.clear();

    std::vector<SavedCredential> others;
    for (const auto& c : creds) {
        if (!currentHost.empty() && (ContainsIgnoreCase(c.url, currentHost) || ContainsIgnoreCase(c.siteName, currentHost))) {
            m_allSortedCreds.push_back(c);
        } else {
            others.push_back(c);
        }
    }
    for (auto& o : others) m_allSortedCreds.push_back(std::move(o));
    ApplyFilter();

    if (IsVisible()) {
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }
}

void PasswordPanel::LayoutSearchBox() {
    if (!m_searchEdit) return;
    if (m_revealed && IsVisible()) {
        int padX = Scale(12);
        int editH = Scale(20);
        int editY = m_searchRect.top + ((m_searchRect.bottom - m_searchRect.top) - editH) / 2;
        MoveWindow(
            m_searchEdit,
            m_searchRect.left + padX,
            editY,
            (std::max)(Scale(60), static_cast<int>(m_searchRect.right - m_searchRect.left) - padX * 2),
            editH,
            TRUE
        );
        ShowWindow(m_searchEdit, SW_SHOW);
    } else {
        ShowWindow(m_searchEdit, SW_HIDE);
    }
}

void PasswordPanel::ComputeLayout() {
    RECT rc{};
    GetClientRect(m_hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    int pad = Scale(14);

    int closeSz = Scale(28);
    m_closeRect = { w - pad - closeSz, Scale(12), w - pad, Scale(12) + closeSz };
    m_revealRect = { pad, Scale(56), w - pad, Scale(100) };
    m_searchRect = { pad, Scale(108), w - pad, Scale(142) };
    m_importRect = { pad, h - Scale(46), w - pad, h - Scale(12) };

    m_itemRects.clear();
    int listTop = m_revealed ? Scale(152) : Scale(112);
    int listBottom = h - Scale(58);
    int rowH = Scale(52);
    int gap = Scale(6);

    int maxScroll = (std::max)(0, static_cast<int>(m_filteredCreds.size()) * (rowH + gap) - (listBottom - listTop));
    m_scrollOffset = (std::clamp)(m_scrollOffset, 0, maxScroll);

    for (size_t i = 0; i < m_filteredCreds.size(); ++i) {
        int y = listTop + static_cast<int>(i) * (rowH + gap) - m_scrollOffset;
        m_itemRects.push_back({ pad, y, w - pad, y + rowH });
    }
}

void PasswordPanel::Show(int railWidthPx, const std::wstring& currentHost, const std::vector<SavedCredential>& creds) {
    if (!m_hwnd) return;
    if (IsWindowVisible(m_hwnd)) {
        Hide();
        return;
    }
    m_searchQuery.clear();
    if (m_searchEdit) SetWindowTextW(m_searchEdit, L"");
    m_authError.clear();
    Refresh(currentHost, creds);
    m_scrollOffset = 0;
    m_hoveredRow = -1;
    m_hoveredSpecial = 0;
    m_revealed = false;
    m_authenticating = false;
    m_isHiding = false;
    Reposition(railWidthPx);

    AnimateWindow(m_hwnd, 110, AW_SLIDE | AW_HOR_POSITIVE);
    LayoutSearchBox();
    SetForegroundWindow(m_hwnd);
    SetFocus(m_hwnd);
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void PasswordPanel::Hide() {
    if (!m_hwnd || !IsWindowVisible(m_hwnd) || m_isHiding || m_authenticating) return;
    m_isHiding = true;
    if (m_searchEdit) ShowWindow(m_searchEdit, SW_HIDE);
    m_lastHideTick = GetTickCount64();
    AnimateWindow(m_hwnd, 95, AW_HIDE | AW_SLIDE | AW_HOR_NEGATIVE);
    if (IsWindowVisible(m_hwnd)) ShowWindow(m_hwnd, SW_HIDE);
    m_revealed = false;
    m_lastHideTick = GetTickCount64();
    if (m_onDismiss) m_onDismiss();
    m_isHiding = false;
}

bool PasswordPanel::IsVisible() const {
    return m_hwnd && IsWindowVisible(m_hwnd);
}

void PasswordPanel::BeginWindowsHelloUnlock() {
    if (m_authenticating) return;
    m_authenticating = true;
    m_authError.clear();
    InvalidateRect(m_hwnd, nullptr, FALSE);

    HWND panelHwnd = m_hwnd;
    HWND ownerHwnd = m_owner;
    std::thread([panelHwnd, ownerHwnd]() {
        int ok = PromptWindowsHelloSync(ownerHwnd);
        if (IsWindow(panelHwnd)) {
            PostMessageW(panelHwnd, WM_APP_HELLO_DONE, static_cast<WPARAM>(ok), 0);
        }
    }).detach();
}

void PasswordPanel::Paint(HDC screenDc) {
    RECT rc{};
    GetClientRect(m_hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;

    HDC hdc = m_buf.Begin(screenDc, w, h);
    ComputeLayout();
    FillRect(hdc, &rc, m_bgBrush);

    RECT rightBorder{ w - 1, 0, w, h };
    FillRect(hdc, &rightBorder, m_divBrush);

    SetBkMode(hdc, TRANSPARENT);
    HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(NULL_PEN));
    HGDIOBJ oldFont = SelectObject(hdc, m_headerFont);

    SetTextColor(hdc, kTextPrimary);
    RECT titleRc{ Scale(16), Scale(12), w - Scale(52), Scale(42) };
    DrawTextW(hdc, L"Passwords", -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    if (m_hoveredSpecial == 1) {
        FillSmoothRoundRect(hdc, m_closeRect, static_cast<float>(Scale(8)), kRowHover);
    }
    SelectObject(hdc, m_smallIconFont);
    SetTextColor(hdc, m_hoveredSpecial == 1 ? kTextPrimary : kTextMuted);
    DrawTextW(hdc, L"\uE711", 1, &m_closeRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // One UI Show/Hide logins toggle pill (requires Windows Hello to reveal)
    COLORREF revCol = m_revealed
        ? kAccentPill
        : (m_hoveredSpecial == 3 ? kRowHover : kRowBg);
    FillSmoothRoundRect(hdc, m_revealRect, static_cast<float>(Scale(16)), revCol);

    SelectObject(hdc, m_titleFont);
    SetTextColor(hdc, m_revealed ? kAccentFg : kTextPrimary);
    RECT revLbl{ m_revealRect.left + Scale(14), m_revealRect.top, m_revealRect.right - Scale(60), m_revealRect.bottom };
    const wchar_t* toggleText = m_authenticating
        ? L"Verifying Windows Hello..."
        : (m_revealed ? L"Showing saved logins" : L"Hidden (Windows Hello)");
    DrawTextW(hdc, toggleText, -1, &revLbl, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    int swW = Scale(38);
    int swH = Scale(22);
    int swX = m_revealRect.right - Scale(12) - swW;
    int swY = m_revealRect.top + ((m_revealRect.bottom - m_revealRect.top) - swH) / 2;
    DrawOneUiToggle(hdc, { swX, swY, swX + swW, swY + swH }, m_revealed, kAccentFg, kSwitchOff, kThumbWhite, Scale(3));

    // Rounded search box frame when revealed
    if (m_revealed) {
        FillSmoothRoundRect(hdc, m_searchRect, static_cast<float>(Scale(12)), kRowBg);
        if (m_searchQuery.empty()) {
            SelectObject(hdc, m_subFont);
            SetTextColor(hdc, kTextMuted);
            RECT phRc{ m_searchRect.left + Scale(14), m_searchRect.top, m_searchRect.right - Scale(12), m_searchRect.bottom };
            DrawTextW(hdc, L"Search sites or usernames...", -1, &phRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
    }

    int listTop = m_revealed ? Scale(150) : Scale(110);
    int listBottom = h - Scale(58);
    int saved = SaveDC(hdc);
    IntersectClipRect(hdc, 0, listTop, w - 1, listBottom);

    if (m_allSortedCreds.empty()) {
        SelectObject(hdc, m_subFont);
        SetTextColor(hdc, kTextMuted);
        RECT emptyRc{ Scale(18), listTop + Scale(24), w - Scale(18), listTop + Scale(120) };
        DrawTextW(
            hdc,
            L"No saved passwords yet.\n\nImport logins from a CSV file below to fill them automatically.",
            -1, &emptyRc, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX
        );
    } else if (!m_revealed) {
        SelectObject(hdc, m_subFont);
        SetTextColor(hdc, kTextMuted);
        RECT hidRc{ Scale(18), listTop + Scale(24), w - Scale(18), listTop + Scale(125) };
        std::wstring msg = std::to_wstring(m_allSortedCreds.size()) + L" saved login(s) locked.\n\nToggle the switch above to verify with Windows Hello.";
        if (!m_authError.empty()) {
            msg += L"\n\n" + m_authError;
        }
        DrawTextW(hdc, msg.c_str(), -1, &hidRc, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
    } else if (m_filteredCreds.empty()) {
        SelectObject(hdc, m_subFont);
        SetTextColor(hdc, kTextMuted);
        RECT noneRc{ Scale(18), listTop + Scale(24), w - Scale(18), listTop + Scale(80) };
        DrawTextW(hdc, L"No matching logins.", -1, &noneRc, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
    } else {
        for (size_t i = 0; i < m_filteredCreds.size() && i < m_itemRects.size(); ++i) {
            const RECT& r = m_itemRects[i];
            if (r.bottom < listTop || r.top > listBottom) continue;

            bool isMatch = i < m_matchingCount;
            bool hov = (static_cast<int>(i) == m_hoveredRow);
            FillSmoothRoundRect(hdc, r, static_cast<float>(Scale(12)), hov ? kRowHover : (isMatch ? kAccentPill : kRowBg));

            const auto& c = m_filteredCreds[i];
            RECT r1{ r.left + Scale(12), r.top + Scale(6), r.right - Scale(54), r.top + Scale(26) };
            SelectObject(hdc, m_titleFont);
            SetTextColor(hdc, kTextPrimary);
            DrawTextW(hdc, c.siteName.c_str(), -1, &r1, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

            RECT rTag{ r.right - Scale(52), r.top + Scale(6), r.right - Scale(10), r.top + Scale(26) };
            SelectObject(hdc, m_subFont);
            SetTextColor(hdc, isMatch ? kAccentFg : kTextMuted);
            DrawTextW(hdc, isMatch ? L"Fill" : L"Copy", -1, &rTag, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

            RECT r2{ r.left + Scale(12), r.top + Scale(27), r.right - Scale(12), r.bottom - Scale(5) };
            SetTextColor(hdc, kTextMuted);
            std::wstring sub = c.username.empty() ? c.url : c.username;
            DrawTextW(hdc, sub.c_str(), -1, &r2, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        }
    }

    RestoreDC(hdc, saved);

    FillSmoothRoundRect(hdc, m_importRect, static_cast<float>(Scale(14)), m_hoveredSpecial == 2 ? kRowHover : kAccentPill);

    SelectObject(hdc, m_titleFont);
    SetTextColor(hdc, kAccentFg);
    RECT impCopy = m_importRect;
    DrawTextW(hdc, L"Import CSV", -1, &impCopy, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(hdc, oldFont);
    SelectObject(hdc, oldPen);
    m_buf.End(screenDc, w, h);
}

LRESULT CALLBACK PasswordPanel::SearchEditProc(
    HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR dwRefData
) {
    auto* self = reinterpret_cast<PasswordPanel*>(dwRefData);
    if (msg == WM_KEYDOWN && wParam == VK_ESCAPE && self) {
        self->Hide();
        return 0;
    }
    if (msg == WM_MOUSEWHEEL && self) {
        SendMessageW(self->m_hwnd, WM_MOUSEWHEEL, wParam, lParam);
        return 0;
    }
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK PasswordPanel::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    PasswordPanel* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<PasswordPanel*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<PasswordPanel*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) return self->HandleMessage(hwnd, msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT PasswordPanel::HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_ACTIVATE:
            if (LOWORD(wParam) == WA_INACTIVE && !m_authenticating) {
                HWND next = reinterpret_cast<HWND>(lParam);
                if (next != m_searchEdit && next != m_hwnd) {
                    Hide();
                }
            }
            return 0;

        case WM_KILLFOCUS: {
            HWND next = reinterpret_cast<HWND>(wParam);
            if (!m_authenticating && next != m_searchEdit && next != m_hwnd) {
                Hide();
            }
            return 0;
        }

        case WM_APP_HELLO_DONE: {
            m_authenticating = false;
            if (wParam != 0) {
                m_revealed = true;
                m_authError.clear();
                ComputeLayout();
                LayoutSearchBox();
                SetForegroundWindow(m_hwnd);
                if (m_searchEdit) SetFocus(m_searchEdit);
            } else {
                m_revealed = false;
                m_authError = L"Verification canceled.";
                SetForegroundWindow(m_hwnd);
                SetFocus(m_hwnd);
            }
            InvalidateRect(m_hwnd, nullptr, FALSE);
            return 0;
        }

        case WM_COMMAND: {
            if (LOWORD(wParam) == kSearchEditId && HIWORD(wParam) == EN_CHANGE && m_searchEdit) {
                int len = GetWindowTextLengthW(m_searchEdit);
                std::wstring buf(static_cast<size_t>(len), L'\0');
                if (len > 0) GetWindowTextW(m_searchEdit, buf.data(), len + 1);
                m_searchQuery = std::move(buf);
                ApplyFilter();
                InvalidateRect(m_hwnd, nullptr, FALSE);
                return 0;
            }
            break;
        }

        case WM_CTLCOLOREDIT: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            SetTextColor(hdc, kTextPrimary);
            SetBkColor(hdc, kRowBg);
            return reinterpret_cast<LRESULT>(m_rowBrush);
        }

        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                Hide();
                return 0;
            }
            break;

        case WM_MOUSEWHEEL: {
            int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            m_scrollOffset -= (delta / WHEEL_DELTA) * Scale(44);
            if (m_scrollOffset < 0) m_scrollOffset = 0;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        case WM_MOUSEMOVE: {
            int x = static_cast<short>(LOWORD(lParam));
            int y = static_cast<short>(HIWORD(lParam));
            auto inRect = [&](const RECT& r) { return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom; };
            int newSpec = 0;
            int newRow = -1;
            if (inRect(m_closeRect)) newSpec = 1;
            else if (inRect(m_importRect)) newSpec = 2;
            else if (inRect(m_revealRect)) newSpec = 3;
            else if (m_revealed) {
                RECT rc{};
                GetClientRect(hwnd, &rc);
                int listTop = Scale(150);
                int listBottom = (rc.bottom - rc.top) - Scale(58);
                if (y >= listTop && y <= listBottom) {
                    for (size_t i = 0; i < m_itemRects.size(); ++i) {
                        if (inRect(m_itemRects[i])) {
                            newRow = static_cast<int>(i);
                            break;
                        }
                    }
                }
            }
            if (newSpec != m_hoveredSpecial || newRow != m_hoveredRow) {
                m_hoveredSpecial = newSpec;
                m_hoveredRow = newRow;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            if (!m_trackingMouse) {
                TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd, 0 };
                TrackMouseEvent(&tme);
                m_trackingMouse = true;
            }
            return 0;
        }

        case WM_MOUSELEAVE:
            m_trackingMouse = false;
            m_hoveredSpecial = 0;
            m_hoveredRow = -1;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;

        case WM_LBUTTONUP: {
            int x = static_cast<short>(LOWORD(lParam));
            int y = static_cast<short>(HIWORD(lParam));
            auto inRect = [&](const RECT& r) { return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom; };
            if (inRect(m_closeRect)) {
                Hide();
            } else if (inRect(m_revealRect)) {
                if (m_revealed) {
                    m_revealed = false;
                    m_searchQuery.clear();
                    if (m_searchEdit) SetWindowTextW(m_searchEdit, L"");
                    LayoutSearchBox();
                    m_hoveredRow = -1;
                    InvalidateRect(hwnd, nullptr, FALSE);
                } else {
                    BeginWindowsHelloUnlock();
                }
            } else if (m_revealed && inRect(m_searchRect)) {
                if (m_searchEdit) SetFocus(m_searchEdit);
            } else if (inRect(m_importRect)) {
                Hide();
                if (m_onImportCsv) m_onImportCsv();
            } else if (m_revealed) {
                RECT rc{};
                GetClientRect(hwnd, &rc);
                int listTop = Scale(150);
                int listBottom = (rc.bottom - rc.top) - Scale(58);
                if (y >= listTop && y <= listBottom) {
                    for (size_t i = 0; i < m_itemRects.size() && i < m_filteredCreds.size(); ++i) {
                        if (inRect(m_itemRects[i])) {
                            bool copyOnly = (i >= m_matchingCount) || ((GetKeyState(VK_SHIFT) & 0x8000) != 0);
                            auto cred = m_filteredCreds[i];
                            Hide();
                            if (m_onFill) m_onFill(cred, copyOnly);
                            break;
                        }
                    }
                }
            }
            return 0;
        }

        case WM_ERASEBKGND:
            return 1;

        case WM_PRINTCLIENT:
            Paint(reinterpret_cast<HDC>(wParam));
            return 0;

        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC hdc = BeginPaint(hwnd, &ps);
            Paint(hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
