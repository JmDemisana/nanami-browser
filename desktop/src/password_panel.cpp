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
constexpr int kCodeEditId = 4102;
constexpr int kAddrEditId = 4103;
constexpr UINT WM_APP_HELLO_DONE = WM_APP + 51;
constexpr UINT WM_APP_PULL_DONE = WM_APP + 52;
constexpr UINT WM_APP_PUSH_DONE = WM_APP + 53;
constexpr UINT_PTR kSyncPeerTimerId = 812;

constexpr COLORREF kPanelBg = RGB(0x0D, 0x0E, 0x12);
constexpr COLORREF kRowBg = RGB(0x19, 0x1B, 0x22);
constexpr COLORREF kRowHover = RGB(0x22, 0x25, 0x2F);
constexpr COLORREF kBorderCol = RGB(0x26, 0x29, 0x34);
constexpr COLORREF kAccentPill = RGB(0x18, 0x27, 0x42);
constexpr COLORREF kAccentFg = RGB(0x3E, 0x91, 0xFF);
constexpr COLORREF kGreenFg = RGB(0x3E, 0xCF, 0x8E);
constexpr COLORREF kRedFg = RGB(0xFF, 0x6B, 0x6B);
constexpr COLORREF kSwitchOff = RGB(0x4A, 0x4E, 0x5C);
constexpr COLORREF kThumbWhite = RGB(0xFA, 0xFB, 0xFF);
constexpr COLORREF kTextPrimary = RGB(0xF5, 0xF6, 0xFA);
constexpr COLORREF kTextMuted = RGB(0x90, 0x97, 0xAA);

struct VaultPullResult {
    int status = -3; // 0=ok, -2=wrong code, -3=network
    std::wstring tsv;
};

HFONT CreatePwFluentFont(int px) {
    return NanamiCreateIconFont(px);
}

bool ContainsIgnoreCase(const std::wstring& hay, const std::wstring& needle) {
    if (needle.empty()) return false;
    std::wstring h = hay;
    std::wstring n = needle;
    for (auto& c : h) c = static_cast<wchar_t>(towlower(c));
    for (auto& c : n) c = static_cast<wchar_t>(towlower(c));
    return h.find(n) != std::wstring::npos;
}

std::wstring FormatSixDigitCode(const std::wstring& code) {
    if (code.size() == 6) {
        return code.substr(0, 3) + L" " + code.substr(3, 3);
    }
    return code;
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
int PromptWindowsHelloSync(HWND ownerHwnd, const wchar_t* promptMsg) {
    HRESULT initHr = RoInitialize(RO_INIT_MULTITHREADED);
    bool uninit = SUCCEEDED(initHr);

    int verified = 0;
    HSTRING classId = nullptr;
    const wchar_t* className = RuntimeClass_Windows_Security_Credentials_UI_UserConsentVerifier;
    if (SUCCEEDED(WindowsCreateString(className, static_cast<UINT32>(wcslen(className)), &classId))) {
        IUserConsentVerifierInterop* interop = nullptr;
        if (SUCCEEDED(RoGetActivationFactory(classId, IID_PPV_ARGS(&interop))) && interop) {
            HSTRING msgStr = nullptr;
            if (SUCCEEDED(WindowsCreateString(promptMsg, static_cast<UINT32>(wcslen(promptMsg)), &msgStr))) {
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

PasswordPanel::PasswordPanel(
    const CoreBridge& core,
    FillCallback onFill,
    ImportCsvCallback onImportCsv,
    ExportCsvCallback onExportCsv,
    VaultChangedCallback onVaultChanged,
    AutofillModeCallback onAutofillModeChanged,
    DismissCallback onDismiss
)
    : m_core(core),
      m_onFill(std::move(onFill)),
      m_onImportCsv(std::move(onImportCsv)),
      m_onExportCsv(std::move(onExportCsv)),
      m_onVaultChanged(std::move(onVaultChanged)),
      m_onAutofillModeChanged(std::move(onAutofillModeChanged)),
      m_onDismiss(std::move(onDismiss)) {}

PasswordPanel::~PasswordPanel() {
    if (m_hwnd) {
        ResetOneUiTogglesForWindow(m_hwnd);
        DestroyWindow(m_hwnd);
        m_hwnd = nullptr;
    }
    if (m_headerFont) DeleteObject(m_headerFont);
    if (m_codeFont) DeleteObject(m_codeFont);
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
}

int PasswordPanel::Scale(int px) const {
    return MulDiv(px, static_cast<int>(m_dpi), 96);
}

void PasswordPanel::RebuildResources() {
    if (m_resDpi == m_dpi && m_headerFont) return;
    m_resDpi = m_dpi;

    if (m_headerFont) DeleteObject(m_headerFont);
    if (m_codeFont) DeleteObject(m_codeFont);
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

    m_headerFont = CreateFontW(-Scale(17), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_codeFont = CreateFontW(-Scale(24), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_MODERN, L"Consolas");
    m_titleFont = CreateFontW(-Scale(12), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_subFont = CreateFontW(-Scale(11), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
    m_searchFont = CreateFontW(-Scale(13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Plus Jakarta Sans");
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
    if (m_codeEdit) {
        SendMessageW(m_codeEdit, WM_SETFONT, reinterpret_cast<WPARAM>(m_searchFont), TRUE);
    }
    if (m_addrEdit) {
        SendMessageW(m_addrEdit, WM_SETFONT, reinterpret_cast<WPARAM>(m_searchFont), TRUE);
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
        0, 0, Scale(312), Scale(520),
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
        SetWindowSubclass(m_searchEdit, PasswordPanel::ChildEditProc, 1, reinterpret_cast<DWORD_PTR>(this));
    }

    m_codeEdit = CreateWindowExW(
        0, L"EDIT", L"",
        WS_CHILD | ES_AUTOHSCROLL | ES_CENTER | ES_NUMBER,
        0, 0, 100, 22,
        m_hwnd,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(kCodeEditId)),
        hInstance, nullptr
    );
    if (m_codeEdit) {
        SendMessageW(m_codeEdit, EM_SETLIMITTEXT, 6, 0);
        SetWindowSubclass(m_codeEdit, PasswordPanel::ChildEditProc, 2, reinterpret_cast<DWORD_PTR>(this));
    }

    m_addrEdit = CreateWindowExW(
        0, L"EDIT", L"",
        WS_CHILD | ES_AUTOHSCROLL | ES_LEFT,
        0, 0, 140, 22,
        m_hwnd,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(kAddrEditId)),
        hInstance, nullptr
    );
    if (m_addrEdit) {
        SetWindowSubclass(m_addrEdit, PasswordPanel::ChildEditProc, 3, reinterpret_cast<DWORD_PTR>(this));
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
    int panelW = (std::min)(Scale(316), (std::max)(Scale(240), static_cast<int>(client.right - client.left) - railWidthPx - Scale(24)));
    int panelH = (std::max)(Scale(280), static_cast<int>(client.bottom - client.top));
    POINT topLeft{ m_rightSide ? ((client.right - client.left) - railWidthPx - 1 - panelW) : (railWidthPx + 1), 0 };
    ClientToScreen(m_owner, &topLeft);

    SetWindowPos(m_hwnd, HWND_TOP, topLeft.x, topLeft.y, panelW, panelH, SWP_NOACTIVATE);
    ComputeLayout();
    LayoutChildEdits();
}

void PasswordPanel::Refresh(const std::wstring& currentHost, const std::vector<SavedCredential>& creds) {
    m_currentHost = currentHost;
    m_allSortedCreds.clear();
    std::vector<SavedCredential> matching;
    std::vector<SavedCredential> others;

    for (const auto& c : creds) {
        bool match = !currentHost.empty() &&
            (CredentialMatchesPageUrl(c, currentHost) ||
             ContainsIgnoreCase(c.url, currentHost) ||
             ContainsIgnoreCase(c.siteName, currentHost));
        if (match) matching.push_back(c);
        else others.push_back(c);
    }

    m_allSortedCreds.reserve(matching.size() + others.size());
    for (auto& m : matching) m_allSortedCreds.push_back(std::move(m));
    for (auto& o : others) m_allSortedCreds.push_back(std::move(o));

    ApplyFilter();
    if (IsVisible()) {
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }
}

void PasswordPanel::ApplyFilter() {
    m_filteredCreds.clear();
    m_matchingCount = 0;

    std::wstring q = m_searchQuery;
    while (!q.empty() && iswspace(q.front())) q.erase(q.begin());
    while (!q.empty() && iswspace(q.back())) q.pop_back();

    for (const auto& c : m_allSortedCreds) {
        if (!q.empty()) {
            bool hit = ContainsIgnoreCase(c.siteName, q) ||
                       ContainsIgnoreCase(c.url, q) ||
                       ContainsIgnoreCase(c.username, q);
            if (!hit) continue;
        }
        bool isHostMatch = !m_currentHost.empty() &&
            (CredentialMatchesPageUrl(c, m_currentHost) ||
             ContainsIgnoreCase(c.url, m_currentHost) ||
             ContainsIgnoreCase(c.siteName, m_currentHost));
        if (isHostMatch) ++m_matchingCount;
        m_filteredCreds.push_back(c);
    }
    m_scrollOffset = 0;
    m_hoveredRow = -1;
}

void PasswordPanel::LayoutChildEdits() {
    if (m_searchEdit) {
        if (!m_syncMode && !m_optionsMode && m_revealed && IsWindowVisible(m_hwnd)) {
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

    if (m_addrEdit) {
        bool showAddr = m_syncMode && IsWindowVisible(m_hwnd) && (m_syncTab == 0 || m_vaultPeers.empty());
        if (showAddr) {
            int padX = Scale(10);
            int editH = Scale(20);
            int editY = m_addrBoxRect.top + ((m_addrBoxRect.bottom - m_addrBoxRect.top) - editH) / 2;
            MoveWindow(
                m_addrEdit,
                m_addrBoxRect.left + padX,
                editY,
                (std::max)(Scale(60), static_cast<int>(m_addrBoxRect.right - m_addrBoxRect.left) - padX * 2),
                editH,
                TRUE
            );
            ShowWindow(m_addrEdit, SW_SHOW);
        } else {
            ShowWindow(m_addrEdit, SW_HIDE);
        }
    }

    if (m_codeEdit) {
        bool showCode = m_syncMode && IsWindowVisible(m_hwnd) &&
            (m_syncTab == 0 || m_vaultPeers.empty() ||
             (m_selectedPeerIdx >= 0 && static_cast<size_t>(m_selectedPeerIdx) < m_vaultPeers.size()));
        if (showCode) {
            int padX = Scale(10);
            int editH = Scale(20);
            int editY = m_codeBoxRect.top + ((m_codeBoxRect.bottom - m_codeBoxRect.top) - editH) / 2;
            MoveWindow(
                m_codeEdit,
                m_codeBoxRect.left + padX,
                editY,
                (std::max)(Scale(50), static_cast<int>(m_codeBoxRect.right - m_codeBoxRect.left) - padX * 2),
                editH,
                TRUE
            );
            ShowWindow(m_codeEdit, SW_SHOW);
        } else {
            ShowWindow(m_codeEdit, SW_HIDE);
        }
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
    m_backRect = { pad, Scale(12), pad + closeSz, Scale(12) + closeSz };

    // Main Vault view layout (clean & uncrowded: Reveal switch + Search + big list + Password Options row)
    m_revealRect = { pad, Scale(56), w - pad, Scale(98) };
    m_searchRect = { pad, Scale(106), w - pad, Scale(140) };

    int optEntryH = Scale(46);
    m_optionsEntryRect = { pad, h - Scale(12) - optEntryH, w - pad, h - Scale(12) };

    // Password Options sub-page layout
    m_afInAppRect = { pad, Scale(78), w - pad, Scale(114) };
    m_afOsRect = { pad, Scale(120), w - pad, Scale(162) };
    int btnH = Scale(34);
    int btnGap = Scale(8);
    int sec2Top = Scale(194);
    m_syncBtnRect = { pad, sec2Top, w - pad, sec2Top + btnH };
    m_importRect = { pad, m_syncBtnRect.bottom + btnGap, w - pad, m_syncBtnRect.bottom + btnGap + btnH };
    m_exportRect = { pad, m_importRect.bottom + btnGap, w - pad, m_importRect.bottom + btnGap + btnH };

    m_itemRects.clear();
    int listTop = m_revealed ? Scale(148) : Scale(108);
    int listBottom = m_optionsEntryRect.top - Scale(10);
    int rowH = Scale(52);
    int gap = Scale(6);

    int maxScroll = (std::max)(0, static_cast<int>(m_filteredCreds.size()) * (rowH + gap) - (listBottom - listTop));
    m_scrollOffset = (std::clamp)(m_scrollOffset, 0, maxScroll);

    for (size_t i = 0; i < m_filteredCreds.size(); ++i) {
        int y = listTop + static_cast<int>(i) * (rowH + gap) - m_scrollOffset;
        m_itemRects.push_back({ pad, y, w - pad, y + rowH });
    }

    // Sync view layout: 2 tabs [Send to phone] [Pull from phone]
    int tabW = (w - pad * 2 - Scale(6)) / 2;
    m_syncTab0Rect = { pad, Scale(54), pad + tabW, Scale(84) };
    m_syncTab1Rect = { pad + tabW + Scale(6), Scale(54), w - pad, Scale(84) };

    if (m_syncTab == 0) {
        // Tab 0: Send to phone (Public Wi-Fi safe outbound TCP only; Windows Firewall friendly)
        m_addrBoxRect = { pad, Scale(154), w - pad, Scale(188) };
        int codeW = Scale(116);
        m_codeBoxRect = { pad, Scale(216), pad + codeW, Scale(250) };
        m_pullBtnRect = { pad + codeW + Scale(8), Scale(216), w - pad, Scale(250) };
        m_shareCardRect = { 0, 0, 0, 0 };
        m_shareActionRect = { 0, 0, 0, 0 };
        m_peerRects.clear();
    } else {
        // Tab 1: Pull missing from nearby device (auto-discovered or manual IP:port)
        m_shareCardRect = { 0, 0, 0, 0 };
        m_shareActionRect = { 0, 0, 0, 0 };
        m_peerRects.clear();
        int peersTop = Scale(116);
        int peerH = Scale(50);
        for (size_t i = 0; i < m_vaultPeers.size(); ++i) {
            int y = peersTop + static_cast<int>(i) * (peerH + Scale(6));
            if (y + peerH > h - Scale(146)) break;
            m_peerRects.push_back({ pad, y, w - pad, y + peerH });
        }

        int addrTop = h - Scale(130);
        m_addrBoxRect = { pad, addrTop, w - pad, addrTop + Scale(34) };
        int pullBarTop = h - Scale(88);
        int codeW = Scale(116);
        m_codeBoxRect = { pad, pullBarTop, pad + codeW, pullBarTop + Scale(34) };
        m_pullBtnRect = { pad + codeW + Scale(8), pullBarTop, w - pad, pullBarTop + Scale(34) };
    }
}

void PasswordPanel::UpdateSyncTimer() {
    if (!m_hwnd) return;
    if (m_syncMode && IsVisible()) {
        SetTimer(m_hwnd, kSyncPeerTimerId, 1200, nullptr);
    } else {
        KillTimer(m_hwnd, kSyncPeerTimerId);
    }
}

void PasswordPanel::Show(int railWidthPx, const std::wstring& currentHost, const std::vector<SavedCredential>& creds, bool useOsAutofill) {
    if (!m_hwnd) return;
    if (IsWindowVisible(m_hwnd)) {
        Hide();
        return;
    }
    m_useOsAutofill = useOsAutofill;
    m_searchQuery.clear();
    if (m_searchEdit) SetWindowTextW(m_searchEdit, L"");
    m_codeInput.clear();
    if (m_codeEdit) SetWindowTextW(m_codeEdit, L"");
    m_authError.clear();
    m_optionsMode = false;
    m_syncMode = false;
    m_syncStatus.clear();
    m_syncStatusError = false;
    m_syncStatusOk = false;
    m_selectedPeerIdx = -1;
    Refresh(currentHost, creds);
    m_scrollOffset = 0;
    m_hoveredRow = -1;
    m_hoveredSpecial = 0;
    m_revealed = false;
    m_authenticating = false;
    m_isHiding = false;
    Reposition(railWidthPx);

    ResetOneUiTogglesForWindow(m_hwnd);
    AnimateWindow(m_hwnd, 110, AW_SLIDE | (m_rightSide ? AW_HOR_NEGATIVE : AW_HOR_POSITIVE));
    if (!IsWindowVisible(m_hwnd)) ShowWindow(m_hwnd, SW_SHOW);
    LayoutChildEdits();
    UpdateSyncTimer();
    SetForegroundWindow(m_hwnd);
    SetFocus(m_hwnd);
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void PasswordPanel::Hide() {
    if (!m_hwnd || !IsWindowVisible(m_hwnd) || m_isHiding || m_authenticating) return;
    m_isHiding = true;
    KillTimer(m_hwnd, kSyncPeerTimerId);
    if (m_searchEdit) ShowWindow(m_searchEdit, SW_HIDE);
    if (m_addrEdit) ShowWindow(m_addrEdit, SW_HIDE);
    if (m_codeEdit) ShowWindow(m_codeEdit, SW_HIDE);
    m_lastHideTick = GetTickCount64();
    AnimateWindow(m_hwnd, 95, AW_HIDE | AW_SLIDE | (m_rightSide ? AW_HOR_POSITIVE : AW_HOR_NEGATIVE));
    if (IsWindowVisible(m_hwnd)) ShowWindow(m_hwnd, SW_HIDE);
    m_revealed = false;
    m_optionsMode = false;
    m_syncMode = false;
    m_lastHideTick = GetTickCount64();
    if (m_onDismiss) m_onDismiss();
    m_isHiding = false;
}

bool PasswordPanel::IsVisible() const {
    return m_hwnd && IsWindowVisible(m_hwnd);
}

void PasswordPanel::BeginWindowsHelloUnlock(int pendingAction) {
    if (m_authenticating) return;
    m_authenticating = true;
    m_pendingHelloAction = pendingAction;
    m_authError.clear();
    InvalidateRect(m_hwnd, nullptr, FALSE);

    HWND panelHwnd = m_hwnd;
    HWND ownerHwnd = m_owner;
    const wchar_t* msg = (pendingAction == 2 || pendingAction == 3)
        ? L"Verify your identity to send saved passwords to another device on Wi-Fi"
        : L"Verify your identity to view saved passwords in Nanami Browser";
    std::wstring promptStr(msg);
    std::thread([panelHwnd, ownerHwnd, promptStr = std::move(promptStr)]() {
        int ok = PromptWindowsHelloSync(ownerHwnd, promptStr.c_str());
        if (IsWindow(panelHwnd)) {
            PostMessageW(panelHwnd, WM_APP_HELLO_DONE, static_cast<WPARAM>(ok), 0);
        }
    }).detach();
}

void PasswordPanel::StartSharingNow() {
    auto creds = LoadSavedCredentials();
    if (creds.empty()) {
        m_syncStatus = L"No passwords saved on this PC to share.";
        m_syncStatusError = true;
        m_syncStatusOk = false;
        InvalidateRect(m_hwnd, nullptr, FALSE);
        return;
    }
    std::wstring tsv = SerializeCredentialsToTsv(creds);
    std::wstring code;
    int port = m_core.VaultShareStart(tsv, static_cast<int>(creds.size()), code);
    if (port > 0 && !code.empty()) {
        m_shareCode = code;
        m_shareCount = static_cast<int>(creds.size());
        m_syncStatus = L"Sharing ready! Open Sync on your other device.";
        m_syncStatusError = false;
        m_syncStatusOk = true;
    } else {
        m_syncStatus = L"Could not start local Wi-Fi share.";
        m_syncStatusError = true;
        m_syncStatusOk = false;
    }
    ComputeLayout();
    LayoutChildEdits();
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void PasswordPanel::StopSharingNow() {
    m_core.VaultShareStop();
    m_shareCode.clear();
    m_shareCount = 0;
    m_syncStatus = L"Sharing stopped.";
    m_syncStatusError = false;
    m_syncStatusOk = false;
    ComputeLayout();
    LayoutChildEdits();
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void PasswordPanel::StartPushToPhone() {
    if (m_pushing) return;
    std::wstring addr = m_addrInput;
    while (!addr.empty() && iswspace(addr.front())) addr.erase(addr.begin());
    while (!addr.empty() && iswspace(addr.back())) addr.pop_back();
    size_t colon = addr.rfind(L':');
    if (colon == std::wstring::npos || colon == 0 || colon + 1 >= addr.size()) {
        m_syncStatus = L"Enter your phone's address (e.g. 192.168.8.199:51234).";
        m_syncStatusError = true;
        m_syncStatusOk = false;
        InvalidateRect(m_hwnd, nullptr, FALSE);
        return;
    }
    std::wstring ip = addr.substr(0, colon);
    int port = _wtoi(addr.substr(colon + 1).c_str());
    if (port <= 0 || port > 65535) {
        m_syncStatus = L"Invalid port number in address.";
        m_syncStatusError = true;
        m_syncStatusOk = false;
        InvalidateRect(m_hwnd, nullptr, FALSE);
        return;
    }
    if (m_codeInput.size() < 6) {
        m_syncStatus = L"Enter the 6-digit code shown on your phone.";
        m_syncStatusError = true;
        m_syncStatusOk = false;
        InvalidateRect(m_hwnd, nullptr, FALSE);
        return;
    }
    auto creds = LoadSavedCredentials();
    if (creds.empty()) {
        m_syncStatus = L"No saved passwords on this PC to send.";
        m_syncStatusError = true;
        m_syncStatusOk = false;
        InvalidateRect(m_hwnd, nullptr, FALSE);
        return;
    }

    std::wstring tsv = SerializeCredentialsToTsv(creds);
    std::wstring code = m_codeInput;
    m_pushing = true;
    m_syncStatus = L"Sending " + std::to_wstring(creds.size()) + L" login(s) to " + ip + L"...";
    m_syncStatusError = false;
    m_syncStatusOk = false;
    InvalidateRect(m_hwnd, nullptr, FALSE);

    HWND panelHwnd = m_hwnd;
    const CoreBridge* corePtr = &m_core;
    int sentCount = static_cast<int>(creds.size());
    std::thread([panelHwnd, corePtr, ip, port, code, tsv = std::move(tsv), sentCount]() {
        int res = corePtr->VaultPush(ip, port, code, tsv);
        if (IsWindow(panelHwnd)) {
            PostMessageW(panelHwnd, WM_APP_PUSH_DONE, static_cast<WPARAM>(res), static_cast<LPARAM>(sentCount));
        }
    }).detach();
}

void PasswordPanel::StartPullFromSelectedPeer() {
    if (m_pulling) return;
    std::wstring targetIp;
    int targetPort = 0;
    std::wstring targetName;

    if (m_selectedPeerIdx >= 0 && static_cast<size_t>(m_selectedPeerIdx) < m_vaultPeers.size()) {
        const auto& p = m_vaultPeers[static_cast<size_t>(m_selectedPeerIdx)];
        targetIp = p.ip;
        targetPort = p.port;
        targetName = p.deviceName;
    } else {
        std::wstring addr = m_addrInput;
        while (!addr.empty() && iswspace(addr.front())) addr.erase(addr.begin());
        while (!addr.empty() && iswspace(addr.back())) addr.pop_back();
        size_t colon = addr.rfind(L':');
        if (colon != std::wstring::npos && colon > 0 && colon + 1 < addr.size()) {
            targetIp = addr.substr(0, colon);
            targetPort = _wtoi(addr.substr(colon + 1).c_str());
            targetName = targetIp;
        }
    }

    if (targetIp.empty() || targetPort <= 0 || targetPort > 65535) {
        m_syncStatus = L"Select a device or enter its IP:port address.";
        m_syncStatusError = true;
        m_syncStatusOk = false;
        InvalidateRect(m_hwnd, nullptr, FALSE);
        return;
    }
    if (m_codeInput.size() < 6) {
        m_syncStatus = L"Enter the 6-digit code shown on your other device.";
        m_syncStatusError = true;
        m_syncStatusOk = false;
        InvalidateRect(m_hwnd, nullptr, FALSE);
        return;
    }

    std::wstring code = m_codeInput;
    m_pulling = true;
    m_syncStatus = L"Connecting to " + targetName + L"...";
    m_syncStatusError = false;
    m_syncStatusOk = false;
    InvalidateRect(m_hwnd, nullptr, FALSE);

    HWND panelHwnd = m_hwnd;
    const CoreBridge* corePtr = &m_core;
    std::thread([panelHwnd, corePtr, targetIp, targetPort, code]() {
        auto* res = new VaultPullResult();
        res->status = corePtr->VaultPull(targetIp, targetPort, code, res->tsv);
        if (IsWindow(panelHwnd)) {
            PostMessageW(panelHwnd, WM_APP_PULL_DONE, 0, reinterpret_cast<LPARAM>(res));
        } else {
            delete res;
        }
    }).detach();
}

void PasswordPanel::PaintSyncView(HDC hdc, int w, int h) {
    // Back arrow + title
    if (m_hoveredSpecial == 5) {
        FillSmoothRoundRect(hdc, m_backRect, static_cast<float>(Scale(8)), kRowHover);
    }
    SelectObject(hdc, m_smallIconFont);
    SetTextColor(hdc, m_hoveredSpecial == 5 ? kTextPrimary : kTextMuted);
    DrawTextW(hdc, L"\uE72B", 1, &m_backRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, m_headerFont);
    SetTextColor(hdc, kTextPrimary);
    RECT titleRc{ m_backRect.right + Scale(8), Scale(12), w - Scale(52), Scale(42) };
    DrawTextW(hdc, L"Sync Devices", -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    if (m_hoveredSpecial == 1) {
        FillSmoothRoundRect(hdc, m_closeRect, static_cast<float>(Scale(8)), kRowHover);
    }
    SelectObject(hdc, m_smallIconFont);
    SetTextColor(hdc, m_hoveredSpecial == 1 ? kTextPrimary : kTextMuted);
    DrawTextW(hdc, L"\uE711", 1, &m_closeRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // Tabs: [Send to phone] | [Pull from phone]
    FillSmoothRoundRect(hdc, m_syncTab0Rect, static_cast<float>(Scale(10)), m_syncTab == 0 ? kAccentPill : kRowBg);
    SelectObject(hdc, m_titleFont);
    SetTextColor(hdc, m_syncTab == 0 ? kAccentFg : kTextMuted);
    RECT t0 = m_syncTab0Rect;
    DrawTextW(hdc, L"Send to phone", -1, &t0, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    FillSmoothRoundRect(hdc, m_syncTab1Rect, static_cast<float>(Scale(10)), m_syncTab == 1 ? kAccentPill : kRowBg);
    SetTextColor(hdc, m_syncTab == 1 ? kAccentFg : kTextMuted);
    RECT t1 = m_syncTab1Rect;
    DrawTextW(hdc, L"Pull from device", -1, &t1, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    if (m_syncTab == 0) {
        // Public Wi-Fi safe outbound push to phone (works through Windows Firewall)
        SelectObject(hdc, m_subFont);
        SetTextColor(hdc, kTextMuted);
        RECT hintRc{ Scale(16), Scale(92), w - Scale(16), Scale(132) };
        DrawTextW(
            hdc,
            L"On your phone: open Passwords > Sync > Receive from PC, then enter the phone address & 6-digit code below:",
            -1, &hintRc, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX
        );

        RECT addrLbl{ Scale(16), Scale(136), w - Scale(16), Scale(152) };
        SelectObject(hdc, m_subFont);
        SetTextColor(hdc, kTextPrimary);
        DrawTextW(hdc, L"Phone address (IP:port)", -1, &addrLbl, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        FillSmoothRoundRect(hdc, m_addrBoxRect, static_cast<float>(Scale(10)), kRowBg);

        RECT codeLbl{ Scale(16), Scale(198), w - Scale(16), Scale(214) };
        SelectObject(hdc, m_subFont);
        SetTextColor(hdc, kTextPrimary);
        DrawTextW(hdc, L"6-digit code from phone", -1, &codeLbl, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        FillSmoothRoundRect(hdc, m_codeBoxRect, static_cast<float>(Scale(10)), kRowBg);

        FillSmoothRoundRect(hdc, m_pullBtnRect, static_cast<float>(Scale(10)), m_hoveredSpecial == 7 ? kRowHover : kAccentPill);
        SelectObject(hdc, m_titleFont);
        SetTextColor(hdc, kAccentFg);
        RECT pushTxt = m_pullBtnRect;
        DrawTextW(hdc, m_pushing ? L"Sending..." : L"Send missing", -1, &pushTxt, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    } else {
        // Tab 1: Pull missing from another sharing device
        SelectObject(hdc, m_subFont);
        SetTextColor(hdc, kTextMuted);
        RECT secRc{ Scale(16), Scale(94), w - Scale(16), Scale(112) };
        DrawTextW(hdc, L"Nearby sharing devices", -1, &secRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        if (m_vaultPeers.empty()) {
            RECT emptyRc{ Scale(18), Scale(122), w - Scale(18), Scale(210) };
            DrawTextW(
                hdc,
                L"Tap Share on your phone, then enter its address & 6-digit code below.",
                -1, &emptyRc, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX
            );
            FillSmoothRoundRect(hdc, m_addrBoxRect, static_cast<float>(Scale(10)), kRowBg);
            if (m_addrInput.empty()) {
                RECT ph{ m_addrBoxRect.left + Scale(12), m_addrBoxRect.top, m_addrBoxRect.right - Scale(10), m_addrBoxRect.bottom };
                DrawTextW(hdc, L"Device address (e.g. 192.168.8.199:51234)", -1, &ph, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            }
        } else {
            for (size_t i = 0; i < m_peerRects.size() && i < m_vaultPeers.size(); ++i) {
                const RECT& r = m_peerRects[i];
                const auto& p = m_vaultPeers[i];
                bool selected = (static_cast<int>(i) == m_selectedPeerIdx);
                bool hov = (static_cast<int>(i) == m_hoveredRow);
                FillSmoothRoundRect(hdc, r, static_cast<float>(Scale(12)), selected ? kAccentPill : (hov ? kRowHover : kRowBg));

                RECT r1{ r.left + Scale(12), r.top + Scale(6), r.right - Scale(12), r.top + Scale(26) };
                SelectObject(hdc, m_titleFont);
                SetTextColor(hdc, selected ? kAccentFg : kTextPrimary);
                DrawTextW(hdc, p.deviceName.c_str(), -1, &r1, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

                RECT r2{ r.left + Scale(12), r.top + Scale(26), r.right - Scale(12), r.bottom - Scale(5) };
                SelectObject(hdc, m_subFont);
                SetTextColor(hdc, kTextMuted);
                std::wstring sub = p.platform + L"  •  " + std::to_wstring(p.count) + L" logins";
                DrawTextW(hdc, sub.c_str(), -1, &r2, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            }
        }

        FillSmoothRoundRect(hdc, m_codeBoxRect, static_cast<float>(Scale(10)), kRowBg);
        if (m_codeInput.empty()) {
            SelectObject(hdc, m_subFont);
            SetTextColor(hdc, kTextMuted);
            RECT ph = m_codeBoxRect;
            DrawTextW(hdc, L"6-digit code", -1, &ph, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }

        FillSmoothRoundRect(hdc, m_pullBtnRect, static_cast<float>(Scale(10)), m_hoveredSpecial == 7 ? kRowHover : kAccentPill);
        SelectObject(hdc, m_titleFont);
        SetTextColor(hdc, kAccentFg);
        RECT pullTxt = m_pullBtnRect;
        DrawTextW(hdc, m_pulling ? L"Syncing..." : L"Add missing", -1, &pullTxt, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }

    if (!m_syncStatus.empty()) {
        RECT stRc{ Scale(14), h - Scale(46), w - Scale(14), h - Scale(10) };
        SelectObject(hdc, m_subFont);
        SetTextColor(hdc, m_syncStatusError ? kRedFg : (m_syncStatusOk ? kGreenFg : kTextMuted));
        DrawTextW(hdc, m_syncStatus.c_str(), -1, &stRc, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
    }
}

void PasswordPanel::PaintOptionsView(HDC hdc, int w, int) {
    if (m_hoveredSpecial == 5) {
        FillSmoothRoundRect(hdc, m_backRect, static_cast<float>(Scale(8)), kRowHover);
    }
    SelectObject(hdc, m_smallIconFont);
    SetTextColor(hdc, m_hoveredSpecial == 5 ? kTextPrimary : kTextMuted);
    DrawTextW(hdc, L"\uE72B", 1, &m_backRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, m_headerFont);
    SetTextColor(hdc, kTextPrimary);
    RECT titleRc{ m_backRect.right + Scale(8), Scale(12), w - Scale(52), Scale(42) };
    DrawTextW(hdc, L"Password Options", -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    if (m_hoveredSpecial == 1) {
        FillSmoothRoundRect(hdc, m_closeRect, static_cast<float>(Scale(8)), kRowHover);
    }
    SelectObject(hdc, m_smallIconFont);
    SetTextColor(hdc, m_hoveredSpecial == 1 ? kTextPrimary : kTextMuted);
    DrawTextW(hdc, L"\uE711", 1, &m_closeRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, m_subFont);
    SetTextColor(hdc, kTextMuted);
    RECT sec1{ Scale(16), Scale(56), w - Scale(16), Scale(74) };
    DrawTextW(hdc, L"Autofill provider", -1, &sec1, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    auto drawRadioRow = [&](const RECT& rcRow, bool active, bool hovered, const wchar_t* label, const wchar_t* subLbl) {
        COLORREF bg = active ? kAccentPill : (hovered ? kRowHover : kRowBg);
        FillSmoothRoundRect(hdc, rcRow, static_cast<float>(Scale(12)), bg);

        int rSz = Scale(14);
        int rx = rcRow.left + Scale(12);
        int ry = rcRow.top + ((rcRow.bottom - rcRow.top) - rSz) / 2;
        RECT outerRc{ rx, ry, rx + rSz, ry + rSz };
        FillSmoothRoundRect(hdc, outerRc, static_cast<float>(rSz) * 0.5f, active ? kAccentFg : RGB(0x32, 0x36, 0x44));
        int inSz = Scale(6);
        int inPad = (rSz - inSz) / 2;
        RECT innerRc{ rx + inPad, ry + inPad, rx + inPad + inSz, ry + inPad + inSz };
        FillSmoothRoundRect(hdc, innerRc, static_cast<float>(inSz) * 0.5f, active ? kThumbWhite : kRowBg);

        int txLeft = rx + rSz + Scale(10);
        if (subLbl && subLbl[0]) {
            RECT r1{ txLeft, rcRow.top + Scale(5), rcRow.right - Scale(10), rcRow.top + Scale(21) };
            SelectObject(hdc, m_titleFont);
            SetTextColor(hdc, active ? kAccentFg : kTextPrimary);
            DrawTextW(hdc, label, -1, &r1, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            RECT r2{ txLeft, rcRow.top + Scale(21), rcRow.right - Scale(10), rcRow.bottom - Scale(4) };
            SelectObject(hdc, m_subFont);
            SetTextColor(hdc, kTextMuted);
            DrawTextW(hdc, subLbl, -1, &r2, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        } else {
            RECT r1{ txLeft, rcRow.top, rcRow.right - Scale(10), rcRow.bottom };
            SelectObject(hdc, m_titleFont);
            SetTextColor(hdc, active ? kAccentFg : kTextPrimary);
            DrawTextW(hdc, label, -1, &r1, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        }
    };
    drawRadioRow(m_afInAppRect, !m_useOsAutofill, m_hoveredSpecial == 9, L"In-app Password Autofill", nullptr);
    drawRadioRow(m_afOsRect, m_useOsAutofill, m_hoveredSpecial == 10, L"OS & External Autofill", L"For accounts with passkeys");

    SelectObject(hdc, m_subFont);
    SetTextColor(hdc, kTextMuted);
    RECT sec2{ Scale(16), Scale(172), w - Scale(16), Scale(190) };
    DrawTextW(hdc, L"Sync & Backup", -1, &sec2, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    FillSmoothRoundRect(hdc, m_syncBtnRect, static_cast<float>(Scale(12)), m_hoveredSpecial == 4 ? kRowHover : kAccentPill);
    SelectObject(hdc, m_titleFont);
    SetTextColor(hdc, kAccentFg);
    RECT syncCopy = m_syncBtnRect;
    DrawTextW(hdc, L"Sync devices on Wi-Fi", -1, &syncCopy, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    FillSmoothRoundRect(hdc, m_importRect, static_cast<float>(Scale(12)), m_hoveredSpecial == 2 ? kRowHover : kRowBg);
    SetTextColor(hdc, kTextPrimary);
    RECT impCopy = m_importRect;
    DrawTextW(hdc, L"Import from other browsers", -1, &impCopy, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    COLORREF expBg = !m_revealed ? RGB(0x13, 0x15, 0x1B) : (m_hoveredSpecial == 8 ? kRowHover : kRowBg);
    FillSmoothRoundRect(hdc, m_exportRect, static_cast<float>(Scale(12)), expBg);
    SetTextColor(hdc, m_revealed ? kTextPrimary : RGB(0x5A, 0x60, 0x70));
    RECT expCopy = m_exportRect;
    DrawTextW(hdc, m_revealed ? L"Export to other browsers" : L"Export to other browsers (unlock first)", -1, &expCopy, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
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

    RECT edgeBorder = m_rightSide ? RECT{ 0, 0, 1, h } : RECT{ w - 1, 0, w, h };
    FillRect(hdc, &edgeBorder, m_divBrush);

    SetBkMode(hdc, TRANSPARENT);
    HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(NULL_PEN));
    HGDIOBJ oldFont = SelectObject(hdc, m_headerFont);

    if (m_syncMode) {
        PaintSyncView(hdc, w, h);
        SelectObject(hdc, oldFont);
        SelectObject(hdc, oldPen);
        m_buf.End(screenDc, w, h);
        return;
    }

    if (m_optionsMode) {
        PaintOptionsView(hdc, w, h);
        SelectObject(hdc, oldFont);
        SelectObject(hdc, oldPen);
        m_buf.End(screenDc, w, h);
        return;
    }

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
    DrawOneUiToggleAnimated(m_hwnd, hdc, 1, { swX, swY, swX + swW, swY + swH }, m_revealed, kAccentFg, kSwitchOff, kThumbWhite, Scale(3));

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

    int listTop = m_revealed ? Scale(148) : Scale(108);
    int listBottom = m_optionsEntryRect.top - Scale(10);
    int saved = SaveDC(hdc);
    IntersectClipRect(hdc, 0, listTop, w - 1, listBottom);

    if (m_allSortedCreds.empty()) {
        SelectObject(hdc, m_subFont);
        SetTextColor(hdc, kTextMuted);
        RECT emptyRc{ Scale(18), listTop + Scale(24), w - Scale(18), listTop + Scale(130) };
        DrawTextW(
            hdc,
            L"No saved passwords yet.\n\nOpen Password Options below to sync from another device or import a CSV.",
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

    // Compact footer -> Password Options sub-page
    FillSmoothRoundRect(hdc, m_optionsEntryRect, static_cast<float>(Scale(14)), m_hoveredSpecial == 11 ? kRowHover : kRowBg);
    SelectObject(hdc, m_titleFont);
    SetTextColor(hdc, kTextPrimary);
    RECT oTitle{ m_optionsEntryRect.left + Scale(12), m_optionsEntryRect.top + Scale(5), m_optionsEntryRect.right - Scale(28), m_optionsEntryRect.top + Scale(23) };
    DrawTextW(hdc, L"Password Options", -1, &oTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(hdc, m_subFont);
    SetTextColor(hdc, kTextMuted);
    std::wstring oSubTxt = std::wstring(m_useOsAutofill ? L"OS Autofill" : L"In-app Autofill") + L" \u2022 Sync, import & export";
    RECT oSub{ m_optionsEntryRect.left + Scale(12), m_optionsEntryRect.top + Scale(23), m_optionsEntryRect.right - Scale(28), m_optionsEntryRect.bottom - Scale(4) };
    DrawTextW(hdc, oSubTxt.c_str(), -1, &oSub, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    SelectObject(hdc, m_smallIconFont);
    SetTextColor(hdc, kTextMuted);
    RECT oChev{ m_optionsEntryRect.right - Scale(26), m_optionsEntryRect.top, m_optionsEntryRect.right - Scale(8), m_optionsEntryRect.bottom };
    DrawTextW(hdc, L"\uE76C", 1, &oChev, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, oldFont);
    SelectObject(hdc, oldPen);
    m_buf.End(screenDc, w, h);
}

LRESULT CALLBACK PasswordPanel::ChildEditProc(
    HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData
) {
    auto* self = reinterpret_cast<PasswordPanel*>(dwRefData);
    if (msg == WM_KEYDOWN && wParam == VK_ESCAPE && self) {
        if (self->m_syncMode) {
            self->m_syncMode = false;
            self->UpdateSyncTimer();
            self->ComputeLayout();
            self->LayoutChildEdits();
            SetFocus(self->m_hwnd);
            InvalidateRect(self->m_hwnd, nullptr, FALSE);
        } else {
            self->Hide();
        }
        return 0;
    }
    if (msg == WM_KEYDOWN && wParam == VK_RETURN && uIdSubclass == 2 && self) {
        if (self->m_syncTab == 0) {
            if (self->m_revealed) self->StartPushToPhone();
            else self->BeginWindowsHelloUnlock(3);
        } else {
            self->StartPullFromSelectedPeer();
        }
        return 0;
    }
    if (msg == WM_CHAR && (wParam == VK_RETURN || wParam == VK_ESCAPE)) {
        return 0;
    }
    if (msg == WM_NCDESTROY) {
        RemoveWindowSubclass(hwnd, PasswordPanel::ChildEditProc, uIdSubclass);
    }
    if (msg == WM_MOUSEWHEEL && self) {
        SendMessageW(self->m_hwnd, WM_MOUSEWHEEL, wParam, lParam);
        return 0;
    }
    if (msg == WM_PAINT && self) {
        LRESULT res = DefSubclassProc(hwnd, msg, wParam, lParam);
        if (GetWindowTextLengthW(hwnd) == 0) {
            const wchar_t* ph = nullptr;
            UINT align = DT_LEFT;
            if (uIdSubclass == 1) {
                ph = L"Search saved logins...";
            } else if (uIdSubclass == 2) {
                ph = L"6-digit code";
                align = DT_CENTER;
            } else if (uIdSubclass == 3) {
                ph = L"e.g. 192.168.1.5:48210";
            }
            if (ph) {
                HideCaret(hwnd);
                HDC hdc = GetDC(hwnd);
                if (hdc) {
                    RECT rc{};
                    GetClientRect(hwnd, &rc);
                    if (align == DT_LEFT) rc.left += self->Scale(2);
                    SetBkMode(hdc, TRANSPARENT);
                    SetTextColor(hdc, RGB(0x78, 0x80, 0x94));
                    HGDIOBJ oldF = SelectObject(hdc, self->m_subFont ? self->m_subFont : self->m_searchFont);
                    DrawTextW(hdc, ph, -1, &rc, align | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
                    SelectObject(hdc, oldF);
                    ReleaseDC(hwnd, hdc);
                }
                ShowCaret(hwnd);
            }
        }
        return res;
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
                if (next != m_searchEdit && next != m_addrEdit && next != m_codeEdit && next != m_hwnd) {
                    Hide();
                }
            }
            return 0;

        case WM_KILLFOCUS: {
            HWND next = reinterpret_cast<HWND>(wParam);
            if (!m_authenticating && next != m_searchEdit && next != m_addrEdit && next != m_codeEdit && next != m_hwnd) {
                Hide();
            }
            return 0;
        }

        case WM_TIMER:
            if (wParam == kSyncPeerTimerId && m_syncMode) {
                std::wstring prevIp;
                int prevPort = 0;
                if (m_selectedPeerIdx >= 0 && static_cast<size_t>(m_selectedPeerIdx) < m_vaultPeers.size()) {
                    prevIp = m_vaultPeers[static_cast<size_t>(m_selectedPeerIdx)].ip;
                    prevPort = m_vaultPeers[static_cast<size_t>(m_selectedPeerIdx)].port;
                }
                m_vaultPeers = m_core.VaultGetPeers();
                m_selectedPeerIdx = -1;
                for (size_t i = 0; i < m_vaultPeers.size(); ++i) {
                    if (m_vaultPeers[i].ip == prevIp && m_vaultPeers[i].port == prevPort) {
                        m_selectedPeerIdx = static_cast<int>(i);
                        break;
                    }
                }
                if (m_selectedPeerIdx < 0 && m_vaultPeers.size() == 1) {
                    m_selectedPeerIdx = 0;
                }
                if (!m_core.VaultShareIsActive() && !m_shareCode.empty()) {
                    m_shareCode.clear();
                }
                ComputeLayout();
                LayoutChildEdits();
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            break;

        case WM_APP_HELLO_DONE: {
            m_authenticating = false;
            if (wParam != 0) {
                m_authError.clear();
                if (m_pendingHelloAction == 2) {
                    m_revealed = true;
                    StartSharingNow();
                    SetForegroundWindow(m_hwnd);
                    SetFocus(m_hwnd);
                } else if (m_pendingHelloAction == 3) {
                    m_revealed = true;
                    StartPushToPhone();
                    SetForegroundWindow(m_hwnd);
                    SetFocus(m_hwnd);
                } else {
                    m_revealed = true;
                    ComputeLayout();
                    LayoutChildEdits();
                    SetForegroundWindow(m_hwnd);
                    if (m_searchEdit) SetFocus(m_searchEdit);
                }
            } else {
                if (m_pendingHelloAction == 2 || m_pendingHelloAction == 3) {
                    m_syncStatus = L"Windows Hello verification canceled.";
                    m_syncStatusError = true;
                    m_syncStatusOk = false;
                } else {
                    m_revealed = false;
                    m_authError = L"Verification canceled.";
                }
                SetForegroundWindow(m_hwnd);
                SetFocus(m_hwnd);
            }
            InvalidateRect(m_hwnd, nullptr, FALSE);
            return 0;
        }

        case WM_APP_PULL_DONE: {
            m_pulling = false;
            auto* res = reinterpret_cast<VaultPullResult*>(lParam);
            if (res) {
                if (res->status == 0) {
                    int skipped = 0;
                    int added = MergeMissingCredentialsFromTsv(res->tsv, &skipped);
                    Refresh(m_currentHost, LoadSavedCredentials());
                    if (added > 0) {
                        m_syncStatus = L"Added " + std::to_wstring(added) + L" missing login(s)" +
                            (skipped > 0 ? (L" (" + std::to_wstring(skipped) + L" already saved)") : L"");
                        if (m_onVaultChanged) m_onVaultChanged();
                    } else {
                        m_syncStatus = L"All " + std::to_wstring(skipped) + L" login(s) are already saved here.";
                    }
                    m_syncStatusError = false;
                    m_syncStatusOk = true;
                    m_codeInput.clear();
                    if (m_codeEdit) SetWindowTextW(m_codeEdit, L"");
                } else if (res->status == -2) {
                    m_syncStatus = L"Wrong or expired 6-digit code.";
                    m_syncStatusError = true;
                    m_syncStatusOk = false;
                } else {
                    m_syncStatus = L"Could not reach device. Ensure both are on the same Wi-Fi.";
                    m_syncStatusError = true;
                    m_syncStatusOk = false;
                }
                delete res;
            }
            InvalidateRect(m_hwnd, nullptr, FALSE);
            return 0;
        }

        case WM_APP_PUSH_DONE: {
            m_pushing = false;
            int res = static_cast<int>(wParam);
            int sentCount = static_cast<int>(lParam);
            if (res == 0) {
                m_syncStatus = L"Sent " + std::to_wstring(sentCount) + L" login(s) to phone! Missing logins merged.";
                m_syncStatusError = false;
                m_syncStatusOk = true;
                m_codeInput.clear();
                if (m_codeEdit) SetWindowTextW(m_codeEdit, L"");
            } else if (res == -2) {
                m_syncStatus = L"Wrong or expired 6-digit code.";
                m_syncStatusError = true;
                m_syncStatusOk = false;
            } else {
                m_syncStatus = L"Could not connect to phone. Verify address & Wi-Fi.";
                m_syncStatusError = true;
                m_syncStatusOk = false;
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
                ComputeLayout();
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (LOWORD(wParam) == kCodeEditId && HIWORD(wParam) == EN_CHANGE && m_codeEdit) {
                int len = GetWindowTextLengthW(m_codeEdit);
                std::wstring buf(static_cast<size_t>(len), L'\0');
                if (len > 0) GetWindowTextW(m_codeEdit, buf.data(), len + 1);
                m_codeInput = std::move(buf);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (LOWORD(wParam) == kAddrEditId && HIWORD(wParam) == EN_CHANGE && m_addrEdit) {
                int len = GetWindowTextLengthW(m_addrEdit);
                std::wstring buf(static_cast<size_t>(len), L'\0');
                if (len > 0) GetWindowTextW(m_addrEdit, buf.data(), len + 1);
                m_addrInput = std::move(buf);
                InvalidateRect(hwnd, nullptr, FALSE);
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
                if (m_syncMode) {
                    m_syncMode = false;
                    UpdateSyncTimer();
                    ComputeLayout();
                    LayoutChildEdits();
                    InvalidateRect(hwnd, nullptr, FALSE);
                } else if (m_optionsMode) {
                    m_optionsMode = false;
                    m_hoveredSpecial = 0;
                    ComputeLayout();
                    LayoutChildEdits();
                    InvalidateRect(hwnd, nullptr, FALSE);
                } else {
                    Hide();
                }
                return 0;
            }
            break;

        case WM_MOUSEWHEEL: {
            if (!m_syncMode && !m_optionsMode) {
                int delta = GET_WHEEL_DELTA_WPARAM(wParam);
                int step = MulDiv(delta, Scale(44), WHEEL_DELTA);
                if (step == 0 && delta != 0) step = (delta > 0 ? Scale(12) : -Scale(12));
                m_scrollOffset -= step;
                if (m_scrollOffset < 0) m_scrollOffset = 0;
                ComputeLayout();
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }

        case WM_MOUSEMOVE: {
            int x = static_cast<short>(LOWORD(lParam));
            int y = static_cast<short>(HIWORD(lParam));
            auto inRect = [&](const RECT& r) { return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom; };
            int newSpec = 0;
            int newRow = -1;
            if (inRect(m_closeRect)) {
                newSpec = 1;
            } else if (m_syncMode) {
                if (inRect(m_backRect)) newSpec = 5;
                else if (m_syncTab == 0 && !IsRectEmpty(&m_shareActionRect) && inRect(m_shareActionRect)) newSpec = 6;
                else if (inRect(m_pullBtnRect)) newSpec = 7;
                else if (m_syncTab == 1) {
                    for (size_t i = 0; i < m_peerRects.size(); ++i) {
                        if (inRect(m_peerRects[i])) {
                            newRow = static_cast<int>(i);
                            break;
                        }
                    }
                }
            } else if (m_optionsMode) {
                if (inRect(m_backRect)) newSpec = 5;
                else if (inRect(m_afInAppRect)) newSpec = 9;
                else if (inRect(m_afOsRect)) newSpec = 10;
                else if (inRect(m_syncBtnRect)) newSpec = 4;
                else if (inRect(m_importRect)) newSpec = 2;
                else if (inRect(m_exportRect) && m_revealed) newSpec = 8;
            } else {
                if (inRect(m_optionsEntryRect)) newSpec = 11;
                else if (inRect(m_revealRect)) newSpec = 3;
                else if (m_revealed) {
                    int listTop = Scale(148);
                    int listBottom = m_optionsEntryRect.top - Scale(10);
                    if (y >= listTop && y <= listBottom) {
                        for (size_t i = 0; i < m_itemRects.size(); ++i) {
                            if (inRect(m_itemRects[i])) {
                                newRow = static_cast<int>(i);
                                break;
                            }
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
                return 0;
            }

            if (m_syncMode) {
                if (inRect(m_backRect)) {
                    m_syncMode = false;
                    UpdateSyncTimer();
                    ComputeLayout();
                    LayoutChildEdits();
                    SetFocus(m_hwnd);
                    InvalidateRect(hwnd, nullptr, FALSE);
                } else if (inRect(m_syncTab0Rect)) {
                    m_syncTab = 0;
                    ComputeLayout();
                    LayoutChildEdits();
                    InvalidateRect(hwnd, nullptr, FALSE);
                } else if (inRect(m_syncTab1Rect)) {
                    m_syncTab = 1;
                    if (m_selectedPeerIdx < 0 && !m_vaultPeers.empty()) m_selectedPeerIdx = 0;
                    ComputeLayout();
                    LayoutChildEdits();
                    InvalidateRect(hwnd, nullptr, FALSE);
                } else if (m_syncTab == 0 && !IsRectEmpty(&m_shareActionRect) && inRect(m_shareActionRect)) {
                    if (m_core.VaultShareIsActive() && !m_shareCode.empty()) {
                        StopSharingNow();
                    } else if (m_revealed) {
                        StartSharingNow();
                    } else {
                        BeginWindowsHelloUnlock(2);
                    }
                } else if (inRect(m_addrBoxRect) && (m_syncTab == 0 || m_vaultPeers.empty())) {
                    if (m_addrEdit) SetFocus(m_addrEdit);
                } else if (inRect(m_codeBoxRect)) {
                    if (m_codeEdit && IsWindowVisible(m_codeEdit)) SetFocus(m_codeEdit);
                } else if (inRect(m_pullBtnRect)) {
                    if (m_syncTab == 0) {
                        if (m_revealed) StartPushToPhone();
                        else BeginWindowsHelloUnlock(3);
                    } else {
                        StartPullFromSelectedPeer();
                    }
                } else if (m_syncTab == 1) {
                    for (size_t i = 0; i < m_peerRects.size() && i < m_vaultPeers.size(); ++i) {
                        if (inRect(m_peerRects[i])) {
                            m_selectedPeerIdx = static_cast<int>(i);
                            ComputeLayout();
                            LayoutChildEdits();
                            if (m_codeEdit) SetFocus(m_codeEdit);
                            InvalidateRect(hwnd, nullptr, FALSE);
                            break;
                        }
                    }
                }
                return 0;
            }

            if (m_optionsMode) {
                if (inRect(m_backRect)) {
                    m_optionsMode = false;
                    m_hoveredSpecial = 0;
                    ComputeLayout();
                    LayoutChildEdits();
                    InvalidateRect(hwnd, nullptr, FALSE);
                } else if (inRect(m_afInAppRect)) {
                    if (m_useOsAutofill) {
                        m_useOsAutofill = false;
                        if (m_onAutofillModeChanged) m_onAutofillModeChanged(false);
                        InvalidateRect(hwnd, nullptr, FALSE);
                    }
                } else if (inRect(m_afOsRect)) {
                    if (!m_useOsAutofill) {
                        m_useOsAutofill = true;
                        if (m_onAutofillModeChanged) m_onAutofillModeChanged(true);
                        InvalidateRect(hwnd, nullptr, FALSE);
                    }
                } else if (inRect(m_syncBtnRect)) {
                    m_syncMode = true;
                    m_hoveredSpecial = 0;
                    m_hoveredRow = -1;
                    m_vaultPeers = m_core.VaultGetPeers();
                    m_selectedPeerIdx = m_vaultPeers.empty() ? -1 : 0;
                    ComputeLayout();
                    LayoutChildEdits();
                    UpdateSyncTimer();
                    InvalidateRect(hwnd, nullptr, FALSE);
                } else if (inRect(m_importRect)) {
                    Hide();
                    if (m_onImportCsv) m_onImportCsv();
                } else if (inRect(m_exportRect) && m_revealed) {
                    Hide();
                    if (m_onExportCsv) m_onExportCsv();
                }
                return 0;
            }

            if (inRect(m_optionsEntryRect)) {
                m_optionsMode = true;
                m_hoveredSpecial = 0;
                m_hoveredRow = -1;
                ComputeLayout();
                LayoutChildEdits();
                SetFocus(m_hwnd);
                InvalidateRect(hwnd, nullptr, FALSE);
            } else if (inRect(m_revealRect)) {
                if (m_revealed) {
                    m_revealed = false;
                    m_searchQuery.clear();
                    if (m_searchEdit) SetWindowTextW(m_searchEdit, L"");
                    LayoutChildEdits();
                    SetFocus(m_hwnd);
                    m_hoveredRow = -1;
                    InvalidateRect(hwnd, nullptr, FALSE);
                } else {
                    BeginWindowsHelloUnlock(1);
                }
            } else if (m_revealed && inRect(m_searchRect)) {
                if (m_searchEdit) SetFocus(m_searchEdit);
            } else if (m_revealed) {
                int listTop = Scale(148);
                int listBottom = m_optionsEntryRect.top - Scale(10);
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
