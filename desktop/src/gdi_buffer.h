#pragma once

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <d2d1.h>
#include <dwrite_3.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cwchar>
#include <string>
#include <unordered_map>

struct NanamiCachedFormat {
    IDWriteTextFormat* fmt = nullptr;
    IDWriteInlineObject* ellipsis = nullptr;
};

struct NanamiDirectWriteState {
    ID2D1Factory* d2dFactory = nullptr;
    ID2D1DCRenderTarget* dcRt = nullptr;
    ID2D1SolidColorBrush* brush = nullptr;
    IDWriteFactory5* dwFactory = nullptr;
    IDWriteInMemoryFontFileLoader* memLoader = nullptr;
    IDWriteFontCollection1* fontCollection = nullptr;
    std::unordered_map<uint64_t, NanamiCachedFormat> formatCache;
    HDC activeDc = nullptr;
    RECT activeBindRc{};
};

inline NanamiDirectWriteState& GetNanamiDWrite() {
    static NanamiDirectWriteState s_dw;
    return s_dw;
}

inline void FlushNanamiDWrite() {
    auto& dw = GetNanamiDWrite();
    if (dw.activeDc && dw.dcRt) {
        dw.dcRt->EndDraw();
        dw.activeDc = nullptr;
        dw.activeBindRc = {};
    }
}

// Detects whether a font family is genuinely installed on the OS.
// GDI's CreateFontW never returns nullptr for missing fonts (like Segoe Fluent Icons on Windows 10);
// it silently substitutes a plain text font, causing icon glyphs to render as missing boxes.
inline int CALLBACK NanamiFontEnumCallback(const LOGFONTW*, const TEXTMETRICW*, DWORD, LPARAM lParam) {
    if (lParam) *reinterpret_cast<bool*>(lParam) = true;
    return 0;
}

inline bool IsNanamiFontInstalled(const wchar_t* faceName) {
    if (!faceName || !*faceName) return false;
    HDC hdc = GetDC(nullptr);
    if (!hdc) return false;
    LOGFONTW lf{};
    lf.lfCharSet = DEFAULT_CHARSET;
    wcsncpy_s(lf.lfFaceName, faceName, _TRUNCATE);
    bool found = false;
    EnumFontFamiliesExW(hdc, &lf, NanamiFontEnumCallback, reinterpret_cast<LPARAM>(&found), 0);
    ReleaseDC(nullptr, hdc);
    return found;
}

inline const wchar_t* GetNanamiIconFontFace() {
    static const wchar_t* s_face = []() -> const wchar_t* {
        if (IsNanamiFontInstalled(L"Segoe Fluent Icons")) {
            return L"Segoe Fluent Icons";
        }
        if (IsNanamiFontInstalled(L"Segoe MDL2 Assets")) {
            return L"Segoe MDL2 Assets";
        }
        return L"Segoe UI Symbol";
    }();
    return s_face;
}

inline HFONT NanamiCreateIconFont(int pixelHeight) {
    return CreateFontW(
        -pixelHeight, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, GetNanamiIconFontFace()
    );
}

// Loads embedded Plus Jakarta Sans static TTFs into both GDI (EDIT controls) and DirectWrite (crisp modern text).
inline void LoadNanamiEmbeddedFonts(HINSTANCE hInst) {
    static bool s_loaded = false;
    if (s_loaded) return;
    s_loaded = true;

    auto& dw = GetNanamiDWrite();
    D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &dw.d2dFactory);
    if (dw.d2dFactory) {
        D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_SOFTWARE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE),
            96.0f, 96.0f,
            D2D1_RENDER_TARGET_USAGE_NONE,
            D2D1_FEATURE_LEVEL_DEFAULT
        );
        if (SUCCEEDED(dw.d2dFactory->CreateDCRenderTarget(&props, &dw.dcRt)) && dw.dcRt) {
            dw.dcRt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);
            dw.dcRt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 1.0f), &dw.brush);
        }
    }

    IDWriteFontSetBuilder1* fsBuilder = nullptr;
    if (SUCCEEDED(DWriteCreateFactory(
            DWRITE_FACTORY_TYPE_SHARED,
            __uuidof(IDWriteFactory5),
            reinterpret_cast<IUnknown**>(&dw.dwFactory))) && dw.dwFactory) {
        if (SUCCEEDED(dw.dwFactory->CreateInMemoryFontFileLoader(&dw.memLoader)) && dw.memLoader) {
            dw.dwFactory->RegisterFontFileLoader(dw.memLoader);
            dw.dwFactory->CreateFontSetBuilder(&fsBuilder);
        }
    }

    constexpr int kIds[] = { 201, 202, 203, 204 };
    for (int id : kIds) {
        HRSRC hRes = FindResourceW(hInst, MAKEINTRESOURCEW(id), RT_RCDATA);
        if (!hRes) continue;
        HGLOBAL hMem = LoadResource(hInst, hRes);
        if (!hMem) continue;
        void* data = LockResource(hMem);
        DWORD size = SizeofResource(hInst, hRes);
        if (data && size > 0) {
            DWORD count = 0;
            AddFontMemResourceEx(data, size, nullptr, &count);
            if (dw.dwFactory && dw.memLoader && fsBuilder) {
                IDWriteFontFile* fontFile = nullptr;
                if (SUCCEEDED(dw.memLoader->CreateInMemoryFontFileReference(
                        dw.dwFactory, data, size, nullptr, &fontFile)) && fontFile) {
                    fsBuilder->AddFontFile(fontFile);
                    fontFile->Release();
                }
            }
        }
    }

    if (fsBuilder && dw.dwFactory) {
        IDWriteFontSet* fontSet = nullptr;
        if (SUCCEEDED(fsBuilder->CreateFontSet(&fontSet)) && fontSet) {
            dw.dwFactory->CreateFontCollectionFromFontSet(fontSet, &dw.fontCollection);
            fontSet->Release();
        }
        fsBuilder->Release();
    }
}

// Lightweight cached GDI offscreen double-buffer + antialiased vector shape & animation helpers.
// Zero per-frame bitmap allocations; eliminates both flicker and GDI stair-stepped curves.
class GdiDoubleBuffer {
public:
    ~GdiDoubleBuffer() { Reset(); }

    void Reset() {
        FlushNanamiDWrite();
        if (m_dc && m_oldBmp) {
            SelectObject(m_dc, m_oldBmp);
            m_oldBmp = nullptr;
        }
        if (m_bmp) { DeleteObject(m_bmp); m_bmp = nullptr; }
        if (m_dc) { DeleteDC(m_dc); m_dc = nullptr; }
        m_w = 0;
        m_h = 0;
    }

    HDC Begin(HDC screenDc, int w, int h) {
        if (w <= 0 || h <= 0) return screenDc;
        if (!m_dc || m_w != w || m_h != h) {
            Reset();
            m_dc = CreateCompatibleDC(screenDc);
            if (!m_dc) return screenDc;
            BITMAPINFO bmi{};
            bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            bmi.bmiHeader.biWidth = w;
            bmi.bmiHeader.biHeight = -h;
            bmi.bmiHeader.biPlanes = 1;
            bmi.bmiHeader.biBitCount = 32;
            bmi.bmiHeader.biCompression = BI_RGB;
            void* bits = nullptr;
            m_bmp = CreateDIBSection(screenDc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
            if (!m_bmp) {
                m_bmp = CreateCompatibleBitmap(screenDc, w, h);
            }
            if (!m_bmp) {
                Reset();
                return screenDc;
            }
            m_oldBmp = SelectObject(m_dc, m_bmp);
            m_w = w;
            m_h = h;
        }
        return m_dc;
    }

    void End(HDC screenDc, int w, int h) const {
        FlushNanamiDWrite();
        if (m_dc && w > 0 && h > 0) {
            BitBlt(screenDc, 0, 0, w, h, m_dc, 0, 0, SRCCOPY);
        }
    }

private:
    HDC m_dc = nullptr;
    HBITMAP m_bmp = nullptr;
    HGDIOBJ m_oldBmp = nullptr;
    int m_w = 0;
    int m_h = 0;
};

inline void FillSmoothRoundRect(HDC hdc, RECT r, float radius, COLORREF color) {
    FlushNanamiDWrite();
    float w = static_cast<float>(r.right - r.left);
    float h = static_cast<float>(r.bottom - r.top);
    if (w <= 0.0f || h <= 0.0f) return;
    if (radius * 2.0f > w) radius = w * 0.5f;
    if (radius * 2.0f > h) radius = h * 0.5f;
    float d = radius * 2.0f;

    Gdiplus::Graphics g(hdc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

    Gdiplus::GraphicsPath path;
    float x = static_cast<float>(r.left);
    float y = static_cast<float>(r.top);
    path.AddArc(x, y, d, d, 180.0f, 90.0f);
    path.AddArc(x + w - d, y, d, d, 270.0f, 90.0f);
    path.AddArc(x + w - d, y + h - d, d, d, 0.0f, 90.0f);
    path.AddArc(x, y + h - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();

    Gdiplus::SolidBrush br(Gdiplus::Color(255, GetRValue(color), GetGValue(color), GetBValue(color)));
    g.FillPath(&br, &path);
}

inline void FillSmoothEllipse(HDC hdc, int left, int top, int right, int bottom, COLORREF color) {
    FlushNanamiDWrite();
    float w = static_cast<float>(right - left);
    float h = static_cast<float>(bottom - top);
    if (w <= 0.0f || h <= 0.0f) return;

    Gdiplus::Graphics g(hdc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

    Gdiplus::SolidBrush br(Gdiplus::Color(255, GetRValue(color), GetGValue(color), GetBValue(color)));
    g.FillEllipse(&br, static_cast<float>(left), static_cast<float>(top), w, h);
}

inline COLORREF LerpColorRef(COLORREF a, COLORREF b, float t) {
    t = (std::clamp)(t, 0.0f, 1.0f);
    int r = static_cast<int>(GetRValue(a) + (GetRValue(b) - GetRValue(a)) * t + 0.5f);
    int g = static_cast<int>(GetGValue(a) + (GetGValue(b) - GetGValue(a)) * t + 0.5f);
    int bl = static_cast<int>(GetBValue(a) + (GetBValue(b) - GetBValue(a)) * t + 0.5f);
    return RGB((std::clamp)(r, 0, 255), (std::clamp)(g, 0, 255), (std::clamp)(bl, 0, 255));
}

inline void DrawOneUiToggleProgress(HDC hdc, RECT trackRc, float progress, COLORREF onTrack, COLORREF offTrack, COLORREF thumbColor, int insetPx) {
    progress = (std::clamp)(progress, 0.0f, 1.0f);
    float h = static_cast<float>(trackRc.bottom - trackRc.top);
    COLORREF trackCol = LerpColorRef(offTrack, onTrack, progress);
    FillSmoothRoundRect(hdc, trackRc, h * 0.5f, trackCol);

    int thumbSz = (trackRc.bottom - trackRc.top) - insetPx * 2;
    // Subtle Samsung One UI mid-slide pill stretch (peaks at progress = 0.5)
    float mid = 1.0f - (progress > 0.5f ? (progress - 0.5f) : (0.5f - progress)) * 2.0f;
    int extraW = static_cast<int>(mid * 3.5f + 0.5f);
    int thumbW = thumbSz + extraW;
    int minX = trackRc.left + insetPx;
    int maxX = trackRc.right - insetPx - thumbW;
    int tx = minX + static_cast<int>((maxX - minX) * progress + 0.5f);
    int ty = trackRc.top + insetPx;
    if (extraW > 0) {
        FillSmoothRoundRect(hdc, { tx, ty, tx + thumbW, ty + thumbSz }, thumbSz * 0.5f, thumbColor);
    } else {
        FillSmoothEllipse(hdc, tx, ty, tx + thumbSz, ty + thumbSz, thumbColor);
    }
}

inline void DrawOneUiToggle(HDC hdc, RECT trackRc, bool isOn, COLORREF onTrack, COLORREF offTrack, COLORREF thumbColor, int insetPx) {
    DrawOneUiToggleProgress(hdc, trackRc, isOn ? 1.0f : 0.0f, onTrack, offTrack, thumbColor, insetPx);
}

namespace nanami_toggle_anim {

constexpr UINT_PTR kTimerId = 0x7A11;
constexpr ULONGLONG kDurationMs = 175;

struct Entry {
    HWND hwnd = nullptr;
    float startVal = 0.0f;
    float curVal = 0.0f;
    float targetVal = 0.0f;
    ULONGLONG startTick = 0;
    ULONGLONG lastDrawTick = 0;
};

inline std::unordered_map<uint64_t, Entry>& Store() {
    static std::unordered_map<uint64_t, Entry> s_map;
    return s_map;
}

inline void CALLBACK TimerProc(HWND hwnd, UINT, UINT_PTR idEvent, DWORD) {
    ULONGLONG now = GetTickCount64();
    bool anyActive = false;
    for (auto& kv : Store()) {
        Entry& e = kv.second;
        if (e.hwnd != hwnd) continue;
        if (e.curVal != e.targetVal) {
            if (now - e.startTick < kDurationMs + 32) {
                anyActive = true;
            } else {
                e.curVal = e.targetVal;
            }
        }
    }
    if (IsWindow(hwnd) && IsWindowVisible(hwnd)) {
        InvalidateRect(hwnd, nullptr, FALSE);
    } else {
        anyActive = false;
    }
    if (!anyActive && IsWindow(hwnd)) {
        KillTimer(hwnd, idEvent);
    }
}

} // namespace nanami_toggle_anim

inline void ResetOneUiTogglesForWindow(HWND hwnd) {
    if (!hwnd) return;
    auto& map = nanami_toggle_anim::Store();
    for (auto it = map.begin(); it != map.end(); ) {
        if (it->second.hwnd == hwnd) {
            it = map.erase(it);
        } else {
            ++it;
        }
    }
    if (IsWindow(hwnd)) {
        KillTimer(hwnd, nanami_toggle_anim::kTimerId);
    }
}

inline void DrawOneUiToggleAnimated(
    HWND hwnd, HDC hdc, uint64_t key, RECT trackRc, bool isOn,
    COLORREF onTrack, COLORREF offTrack, COLORREF thumbColor, int insetPx
) {
    if (!hwnd) {
        DrawOneUiToggle(hdc, trackRc, isOn, onTrack, offTrack, thumbColor, insetPx);
        return;
    }
    uint64_t fullKey = (reinterpret_cast<uint64_t>(hwnd) * 1315423911ULL) ^ (key + 0x9e3779b97f4a7c15ULL);
    auto& map = nanami_toggle_anim::Store();
    ULONGLONG now = GetTickCount64();
    float target = isOn ? 1.0f : 0.0f;

    auto it = map.find(fullKey);
    if (it == map.end()) {
        nanami_toggle_anim::Entry e;
        e.hwnd = hwnd;
        e.startVal = target;
        e.curVal = target;
        e.targetVal = target;
        e.startTick = now;
        e.lastDrawTick = now;
        map[fullKey] = e;
        DrawOneUiToggleProgress(hdc, trackRc, target, onTrack, offTrack, thumbColor, insetPx);
        return;
    }

    auto& e = it->second;
    e.lastDrawTick = now;
    if (e.targetVal != target) {
        e.startVal = e.curVal;
        e.targetVal = target;
        e.startTick = now;
        SetTimer(hwnd, nanami_toggle_anim::kTimerId, 16, nanami_toggle_anim::TimerProc);
    }

    if (e.curVal != e.targetVal) {
        float rawT = static_cast<float>(now - e.startTick) / static_cast<float>(nanami_toggle_anim::kDurationMs);
        if (rawT >= 1.0f) {
            e.curVal = e.targetVal;
        } else {
            float inv = 1.0f - (std::clamp)(rawT, 0.0f, 1.0f);
            float eased = 1.0f - inv * inv * inv; // crisp cubic ease-out
            e.curVal = e.startVal + (e.targetVal - e.startVal) * eased;
            SetTimer(hwnd, nanami_toggle_anim::kTimerId, 16, nanami_toggle_anim::TimerProc);
        }
    }

    DrawOneUiToggleProgress(hdc, trackRc, e.curVal, onTrack, offTrack, thumbColor, insetPx);
}

// Direct2D + DirectWrite text renderer for Win32 panels (identical crispness to Windows 11 / WebView2,
// with cached IDWriteTextFormat and batched BindDC/BeginDraw so panel animations stay 60fps smooth).
inline int NanamiDrawTextW(HDC hdc, LPCWSTR lpchText, int cchText, LPRECT lprc, UINT format) {
    if (!hdc || !lpchText || !lprc) {
        FlushNanamiDWrite();
        return ::DrawTextW(hdc, lpchText, cchText, lprc, format);
    }
    int len = (cchText < 0) ? static_cast<int>(wcslen(lpchText)) : cchText;
    if (len <= 0) return 0;

    HFONT hf = static_cast<HFONT>(GetCurrentObject(hdc, OBJ_FONT));
    LOGFONTW lf{};
    if (!hf || GetObjectW(hf, sizeof(lf), &lf) == 0) {
        FlushNanamiDWrite();
        return ::DrawTextW(hdc, lpchText, cchText, lprc, format);
    }

    // Keep Segoe Fluent Icons / MDL2 Assets on native GDI for exact icon glyph centering.
    if (_wcsicmp(lf.lfFaceName, L"Plus Jakarta Sans") != 0) {
        FlushNanamiDWrite();
        return ::DrawTextW(hdc, lpchText, cchText, lprc, format);
    }

    auto& dw = GetNanamiDWrite();
    if (!dw.dwFactory || !dw.fontCollection || !dw.dcRt || !dw.brush) {
        FlushNanamiDWrite();
        return ::DrawTextW(hdc, lpchText, cchText, lprc, format);
    }

    int weightBucket = 0;
    DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_REGULAR;
    if (lf.lfWeight >= 650) { weight = DWRITE_FONT_WEIGHT_BOLD; weightBucket = 3; }
    else if (lf.lfWeight >= 550) { weight = DWRITE_FONT_WEIGHT_SEMI_BOLD; weightBucket = 2; }
    else if (lf.lfWeight >= 450) { weight = DWRITE_FONT_WEIGHT_MEDIUM; weightBucket = 1; }
    int italicBit = lf.lfItalic ? 1 : 0;
    int emPxInt = (lf.lfHeight < 0 ? -lf.lfHeight : (lf.lfHeight > 0 ? lf.lfHeight : 14));
    int hAlign = (format & DT_CENTER) ? 1 : ((format & DT_RIGHT) ? 2 : 0);
    int vAlign = (format & DT_VCENTER) ? 1 : ((format & DT_BOTTOM) ? 2 : 0);
    int singleLine = (format & DT_SINGLELINE) ? 1 : 0;

    uint64_t fmtKey = (static_cast<uint64_t>(emPxInt) << 16)
        | (static_cast<uint64_t>(weightBucket) << 8)
        | (static_cast<uint64_t>(italicBit) << 6)
        | (static_cast<uint64_t>(hAlign) << 4)
        | (static_cast<uint64_t>(vAlign) << 2)
        | static_cast<uint64_t>(singleLine);

    NanamiCachedFormat cached{};
    auto it = dw.formatCache.find(fmtKey);
    if (it != dw.formatCache.end()) {
        cached = it->second;
    } else {
        IDWriteTextFormat* fmt = nullptr;
        if (SUCCEEDED(dw.dwFactory->CreateTextFormat(
                L"Plus Jakarta Sans", dw.fontCollection, weight,
                italicBit ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL,
                DWRITE_FONT_STRETCH_NORMAL, static_cast<float>(emPxInt), L"en-us", &fmt)) && fmt) {
            if (hAlign == 1) fmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            else if (hAlign == 2) fmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
            else fmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);

            if (vAlign == 1) fmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            else if (vAlign == 2) fmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_FAR);
            else fmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);

            fmt->SetWordWrapping(singleLine ? DWRITE_WORD_WRAPPING_NO_WRAP : DWRITE_WORD_WRAPPING_WRAP);
            IDWriteInlineObject* ell = nullptr;
            dw.dwFactory->CreateEllipsisTrimmingSign(fmt, &ell);
            cached = { fmt, ell };
            dw.formatCache[fmtKey] = cached;
        }
    }

    if (!cached.fmt) {
        FlushNanamiDWrite();
        return ::DrawTextW(hdc, lpchText, cchText, lprc, format);
    }

    bool calcOnly = (format & DT_CALCRECT) != 0;
    float maxW = (lprc->right > lprc->left) ? static_cast<float>(lprc->right - lprc->left) : 100000.0f;
    float maxH = calcOnly ? 100000.0f : static_cast<float>((std::max)(1L, lprc->bottom - lprc->top));

    std::wstring sanitized;
    LPCWSTR drawPtr = lpchText;
    if (singleLine) {
        bool hasBreak = false;
        for (int i = 0; i < len; ++i) {
            if (lpchText[i] == L'\r' || lpchText[i] == L'\n') {
                hasBreak = true;
                break;
            }
        }
        if (hasBreak) {
            sanitized.assign(lpchText, static_cast<size_t>(len));
            for (wchar_t& ch : sanitized) {
                if (ch == L'\r' || ch == L'\n') ch = L' ';
            }
            drawPtr = sanitized.c_str();
        }
    }

    IDWriteTextLayout* layout = nullptr;
    if (FAILED(dw.dwFactory->CreateTextLayout(drawPtr, static_cast<UINT32>(len), cached.fmt, maxW, maxH, &layout)) || !layout) {
        FlushNanamiDWrite();
        return ::DrawTextW(hdc, lpchText, cchText, lprc, format);
    }

    if ((format & (DT_END_ELLIPSIS | DT_PATH_ELLIPSIS)) && cached.ellipsis) {
        DWRITE_TRIMMING trim{ DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0 };
        layout->SetTrimming(&trim, cached.ellipsis);
    }

    if (calcOnly) {
        DWRITE_TEXT_METRICS m{};
        int measuredH = 0;
        if (SUCCEEDED(layout->GetMetrics(&m))) {
            measuredH = static_cast<int>(std::ceil(m.height)) + 1;
            lprc->bottom = lprc->top + measuredH;
            if ((format & DT_SINGLELINE) || lprc->right <= lprc->left) {
                lprc->right = lprc->left + static_cast<LONG>(std::ceil(m.widthIncludingTrailingWhitespace)) + 1;
            }
        }
        layout->Release();
        return measuredH;
    }

    RECT clipRc{};
    int clipType = GetClipBox(hdc, &clipRc);
    if (clipType == NULLREGION) {
        layout->Release();
        return 0;
    }
    if (clipType == ERROR || clipRc.right <= clipRc.left || clipRc.bottom <= clipRc.top) {
        clipRc = *lprc;
    }

    if (dw.activeDc != hdc || !EqualRect(&dw.activeBindRc, &clipRc)) {
        FlushNanamiDWrite();
        if (SUCCEEDED(dw.dcRt->BindDC(hdc, &clipRc))) {
            dw.dcRt->BeginDraw();
            dw.dcRt->SetTransform(D2D1::Matrix3x2F::Identity());
            dw.activeDc = hdc;
            dw.activeBindRc = clipRc;
        }
    }

    if (dw.activeDc == hdc) {
        COLORREF colRef = GetTextColor(hdc);
        dw.brush->SetColor(D2D1::ColorF(
            GetRValue(colRef) / 255.0f,
            GetGValue(colRef) / 255.0f,
            GetBValue(colRef) / 255.0f,
            1.0f
        ));
        D2D1_POINT_2F origin = D2D1::Point2F(
            static_cast<float>(lprc->left - dw.activeBindRc.left),
            static_cast<float>(lprc->top - dw.activeBindRc.top)
        );
        dw.dcRt->DrawTextLayout(origin, layout, dw.brush, D2D1_DRAW_TEXT_OPTIONS_CLIP);
        if (GetObjectType(hdc) != OBJ_MEMDC) {
            FlushNanamiDWrite();
        }
    } else {
        ::DrawTextW(hdc, lpchText, cchText, lprc, format);
    }

    layout->Release();
    return lprc->bottom - lprc->top;
}

inline int NanamiFillRect(HDC hdc, const RECT* lprc, HBRUSH hbr) {
    FlushNanamiDWrite();
    return ::FillRect(hdc, lprc, hbr);
}

inline BOOL NanamiRoundRect(HDC hdc, int l, int t, int r, int b, int w, int h) {
    FlushNanamiDWrite();
    return ::RoundRect(hdc, l, t, r, b, w, h);
}

inline BOOL NanamiRectangle(HDC hdc, int l, int t, int r, int b) {
    FlushNanamiDWrite();
    return ::Rectangle(hdc, l, t, r, b);
}

inline BOOL NanamiLineTo(HDC hdc, int x, int y) {
    FlushNanamiDWrite();
    return ::LineTo(hdc, x, y);
}

inline BOOL NanamiDrawIconEx(HDC hdc, int x, int y, HICON hIcon, int cx, int cy, UINT step, HBRUSH hbr, UINT flags) {
    FlushNanamiDWrite();
    return ::DrawIconEx(hdc, x, y, hIcon, cx, cy, step, hbr, flags);
}

inline int NanamiIntersectClipRect(HDC hdc, int left, int top, int right, int bottom) {
    FlushNanamiDWrite();
    return ::IntersectClipRect(hdc, left, top, right, bottom);
}

inline int NanamiSelectClipRgn(HDC hdc, HRGN hrgn) {
    FlushNanamiDWrite();
    return ::SelectClipRgn(hdc, hrgn);
}

inline BOOL NanamiRestoreDC(HDC hdc, int nSavedDC) {
    FlushNanamiDWrite();
    return ::RestoreDC(hdc, nSavedDC);
}

#ifndef DrawTextW
#define DrawTextW NanamiDrawTextW
#endif
#ifndef FillRect
#define FillRect NanamiFillRect
#endif
#ifndef RoundRect
#define RoundRect NanamiRoundRect
#endif
#ifndef Rectangle
#define Rectangle NanamiRectangle
#endif
#ifndef LineTo
#define LineTo NanamiLineTo
#endif
#ifndef DrawIconEx
#define DrawIconEx NanamiDrawIconEx
#endif
#ifndef IntersectClipRect
#define IntersectClipRect NanamiIntersectClipRect
#endif
#ifndef SelectClipRgn
#define SelectClipRgn NanamiSelectClipRgn
#endif
#ifndef RestoreDC
#define RestoreDC NanamiRestoreDC
#endif
