#pragma once

#include <windows.h>

// Lightweight cached GDI offscreen double-buffer to eliminate all hover/scroll flicker.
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
