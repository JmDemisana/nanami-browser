#pragma once

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

// Lightweight cached GDI offscreen double-buffer + antialiased vector shape helpers.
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

inline void DrawOneUiToggle(HDC hdc, RECT trackRc, bool isOn, COLORREF onTrack, COLORREF offTrack, COLORREF thumbColor, int insetPx) {
    float h = static_cast<float>(trackRc.bottom - trackRc.top);
    FillSmoothRoundRect(hdc, trackRc, h * 0.5f, isOn ? onTrack : offTrack);
    int thumbSz = (trackRc.bottom - trackRc.top) - insetPx * 2;
    int tx = isOn ? (trackRc.right - insetPx - thumbSz) : (trackRc.left + insetPx);
    int ty = trackRc.top + insetPx;
    FillSmoothEllipse(hdc, tx, ty, tx + thumbSz, ty + thumbSz, thumbColor);
}
