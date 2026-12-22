#pragma once

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cwchar>
#include <unordered_map>

inline Gdiplus::PrivateFontCollection*& GetNanamiFontCollection() {
    static Gdiplus::PrivateFontCollection* s_col = nullptr;
    return s_col;
}

// Loads embedded Plus Jakarta Sans static TTFs into both GDI (EDIT controls) and GDI+ (smooth AA text).
inline void LoadNanamiEmbeddedFonts(HINSTANCE hInst) {
    static bool s_loaded = false;
    if (s_loaded) return;
    s_loaded = true;
    auto*& col = GetNanamiFontCollection();
    if (!col) col = new Gdiplus::PrivateFontCollection();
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
            col->AddMemoryFont(data, static_cast<INT>(size));
        }
    }
}

// Lightweight cached GDI offscreen double-buffer + antialiased vector shape & animation helpers.
// Zero per-frame bitmap allocations; eliminates both flicker and GDI stair-stepped curves.
class GdiDoubleBuffer {
public:
    ~GdiDoubleBuffer() { Reset(); }

    void Reset() {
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
            m_bmp = CreateCompatibleBitmap(screenDc, w, h);
            SelectObject(m_dc, m_bmp);
            m_w = w;
            m_h = h;
        }
        return m_dc;
    }

    void End(HDC screenDc, int w, int h) const {
        if (m_dc && w > 0 && h > 0) {
            BitBlt(screenDc, 0, 0, w, h, m_dc, 0, 0, SRCCOPY);
        }
    }

private:
    HDC m_dc = nullptr;
    HBITMAP m_bmp = nullptr;
    int m_w = 0;
    int m_h = 0;
};

inline void FillSmoothRoundRect(HDC hdc, RECT r, float radius, COLORREF color) {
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
    if (it == map.end() || (now - it->second.lastDrawTick) > 350ULL) {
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

// Smooth GDI+ grayscale-antialiased text replacement for Win32 GDI DrawTextW.
// Win32 GDI rasterizes unhinted Google Fonts (like Plus Jakarta Sans) with jagged pixel snapping;
// GDI+ TextRenderingHintAntiAlias produces smooth 256-level grayscale curves matching WebView2/DirectWrite.
inline int NanamiDrawTextW(HDC hdc, LPCWSTR lpchText, int cchText, LPRECT lprc, UINT format) {
    if (!hdc || !lpchText || !lprc) {
        return ::DrawTextW(hdc, lpchText, cchText, lprc, format);
    }
    int len = (cchText < 0) ? static_cast<int>(wcslen(lpchText)) : cchText;
    if (len <= 0) return 0;

    HFONT hf = static_cast<HFONT>(GetCurrentObject(hdc, OBJ_FONT));
    LOGFONTW lf{};
    if (!hf || GetObjectW(hf, sizeof(lf), &lf) == 0) {
        return ::DrawTextW(hdc, lpchText, cchText, lprc, format);
    }

    // Only intercept Plus Jakarta Sans; let Segoe Fluent Icons / MDL2 Assets use native GDI glyph centering.
    if (_wcsicmp(lf.lfFaceName, L"Plus Jakarta Sans") != 0) {
        return ::DrawTextW(hdc, lpchText, cchText, lprc, format);
    }

    Gdiplus::PrivateFontCollection* col = GetNanamiFontCollection();
    if (!col) {
        return ::DrawTextW(hdc, lpchText, cchText, lprc, format);
    }

    const wchar_t* famName = L"Plus Jakarta Sans";
    INT style = Gdiplus::FontStyleRegular;
    if (lf.lfWeight >= 650) {
        famName = L"Plus Jakarta Sans";
        style = Gdiplus::FontStyleBold;
    } else if (lf.lfWeight >= 550) {
        famName = L"Plus Jakarta Sans SemiBold";
        style = Gdiplus::FontStyleRegular;
    } else if (lf.lfWeight >= 450) {
        famName = L"Plus Jakarta Sans Medium";
        style = Gdiplus::FontStyleRegular;
    }
    if (lf.lfItalic) style |= Gdiplus::FontStyleItalic;

    Gdiplus::FontFamily family(famName, col);
    if (family.GetLastStatus() != Gdiplus::Ok) {
        return ::DrawTextW(hdc, lpchText, cchText, lprc, format);
    }

    float emPx = static_cast<float>(lf.lfHeight < 0 ? -lf.lfHeight : (lf.lfHeight > 0 ? lf.lfHeight : 14));
    Gdiplus::Font font(&family, emPx, style, Gdiplus::UnitPixel);
    if (font.GetLastStatus() != Gdiplus::Ok) {
        return ::DrawTextW(hdc, lpchText, cchText, lprc, format);
    }

    Gdiplus::StringFormat sf(Gdiplus::StringFormat::GenericTypographic());
    INT flags = sf.GetFormatFlags() | Gdiplus::StringFormatFlagsMeasureTrailingSpaces;
    if (format & DT_SINGLELINE) {
        flags |= Gdiplus::StringFormatFlagsNoWrap;
    }
    sf.SetFormatFlags(flags);

    if (format & DT_CENTER) sf.SetAlignment(Gdiplus::StringAlignmentCenter);
    else if (format & DT_RIGHT) sf.SetAlignment(Gdiplus::StringAlignmentFar);
    else sf.SetAlignment(Gdiplus::StringAlignmentNear);

    if (format & DT_VCENTER) sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    else if (format & DT_BOTTOM) sf.SetLineAlignment(Gdiplus::StringAlignmentFar);
    else sf.SetLineAlignment(Gdiplus::StringAlignmentNear);

    if (format & DT_END_ELLIPSIS) sf.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    else if (format & DT_PATH_ELLIPSIS) sf.SetTrimming(Gdiplus::StringTrimmingEllipsisPath);
    else sf.SetTrimming(Gdiplus::StringTrimmingNone);

    Gdiplus::Graphics g(hdc);
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);

    if (format & DT_CALCRECT) {
        float maxW = (lprc->right > lprc->left) ? static_cast<float>(lprc->right - lprc->left) : 100000.0f;
        Gdiplus::RectF layout(0.0f, 0.0f, maxW, 100000.0f);
        Gdiplus::RectF bounds{};
        g.MeasureString(lpchText, len, &font, layout, &sf, &bounds);
        int measuredH = static_cast<int>(std::ceil(bounds.Height)) + 1;
        lprc->bottom = lprc->top + measuredH;
        if ((format & DT_SINGLELINE) || lprc->right <= lprc->left) {
            lprc->right = lprc->left + static_cast<LONG>(std::ceil(bounds.Width)) + 1;
        }
        return measuredH;
    }

    COLORREF colRef = GetTextColor(hdc);
    Gdiplus::SolidBrush br(Gdiplus::Color(255, GetRValue(colRef), GetGValue(colRef), GetBValue(colRef)));
    Gdiplus::RectF rectF(
        static_cast<float>(lprc->left),
        static_cast<float>(lprc->top),
        static_cast<float>((std::max)(1L, lprc->right - lprc->left)),
        static_cast<float>((std::max)(1L, lprc->bottom - lprc->top))
    );
    g.DrawString(lpchText, len, &font, rectF, &sf, &br);
    return lprc->bottom - lprc->top;
}

#ifndef DrawTextW
#define DrawTextW NanamiDrawTextW
#endif
