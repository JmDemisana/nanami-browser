#pragma once

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <cstdint>
#include <unordered_map>

// Loads embedded Plus Jakarta Sans static TTFs into this process (zero external files).
inline void LoadNanamiEmbeddedFonts(HINSTANCE hInst) {
    static bool s_loaded = false;
    if (s_loaded) return;
    s_loaded = true;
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
