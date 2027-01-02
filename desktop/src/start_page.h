#pragma once

#include <string>

inline std::wstring BuildStartPageHtml(bool showWhatsNew, const std::wstring& buildLabel) {
    std::wstring html = LR"HTML(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8" />
<meta name="viewport" content="width=device-width, initial-scale=1" />
<title>Nanami Browser</title>
<style>
  html, body {
    margin: 0;
    min-height: 100%;
    background: #000000;
    color: #ffffff;
    font-family: "Plus Jakarta Sans", "Segoe UI", system-ui, -apple-system, sans-serif;
    display: flex;
    flex-direction: column;
    align-items: center;
    justify-content: center;
    gap: 22px;
    padding: 20px;
    box-sizing: border-box;
    user-select: none;
  }
  .hint {
    margin: 0;
    font-size: 15px;
    font-weight: 400;
    letter-spacing: 0.01em;
    color: #ffffff;
    opacity: 0.92;
    text-align: center;
  }
  .wn-card {
    width: 100%;
    max-width: 440px;
    background: #14161D;
    border: 1px solid #262934;
    border-radius: 18px;
    padding: 18px 20px 16px;
    box-sizing: border-box;
    box-shadow: 0 12px 32px rgba(0, 0, 0, 0.55);
    transition: opacity 0.18s ease, transform 0.18s ease;
  }
  .wn-card.hiding {
    opacity: 0;
    transform: translateY(6px) scale(0.98);
    pointer-events: none;
  }
  .wn-head {
    display: flex;
    align-items: center;
    gap: 10px;
    margin-bottom: 12px;
  }
  .wn-badge {
    background: #182B49;
    color: #3E91FF;
    font-size: 11px;
    font-weight: 700;
    letter-spacing: 0.04em;
    padding: 4px 9px;
    border-radius: 8px;
    text-transform: uppercase;
  }
  .wn-ver {
    font-size: 14px;
    font-weight: 600;
    color: #F5F6FA;
  }
  .wn-list {
    margin: 0 0 14px 0;
    padding: 0 0 0 18px;
    color: #C7CDDC;
    font-size: 13px;
    line-height: 1.55;
  }
  .wn-list li {
    margin-bottom: 5px;
  }
  .wn-actions {
    display: flex;
    justify-content: flex-end;
  }
  .wn-btn {
    border: 1px solid #2D3242;
    background: #1D202A;
    color: #E2E7F3;
    font-family: inherit;
    font-size: 12px;
    font-weight: 600;
    padding: 7px 13px;
    border-radius: 10px;
    cursor: pointer;
    transition: background 0.15s ease, color 0.15s ease;
  }
  .wn-btn:hover {
    background: #272B38;
    color: #FFFFFF;
  }
</style>
</head>
<body>
  <p class="hint">Open a site by clicking on the address button</p>)HTML";

    if (showWhatsNew) {
        std::wstring safeLabel;
        for (wchar_t ch : buildLabel) {
            if (ch == L'<') safeLabel += L"&lt;";
            else if (ch == L'>') safeLabel += L"&gt;";
            else if (ch == L'&') safeLabel += L"&amp;";
            else safeLabel.push_back(ch);
        }
        html += L"\n  <div class=\"wn-card\" id=\"wn-card\">"
            L"<div class=\"wn-head\"><span class=\"wn-badge\">What's New</span><span class=\"wn-ver\">" + safeLabel + L"</span></div>"
            L"<ul class=\"wn-list\">"
            L"<li>Cleaner Downloads, Passwords, Shield, and Extensions panels with Options sub-pages &amp; compact icon actions</li>"
            L"<li>Always ask where to save, Open folder &amp; Change downloads location in Download Options</li>"
            L"<li>YouTube 403 fix with auto-updating yt-dlp &amp; EJS JS solver, plus local HTML &amp; PDF file opening</li>"
            L"<li>WebView missing/inaccessible check, standalone Engine editions, separate per-edition updates &amp; stability fixes</li>"
            L"</ul>"
            L"<div class=\"wn-actions\"><button type=\"button\" class=\"wn-btn\" id=\"wn-dismiss\">Don't show until next update</button></div>"
            L"</div>\n";
    }

    html += LR"HTML(  <script>
    const btn = document.getElementById('wn-dismiss');
    if (btn) {
      btn.addEventListener('click', () => {
        const card = document.getElementById('wn-card');
        if (card) {
          card.classList.add('hiding');
          setTimeout(() => card.remove(), 190);
        }
        if (window.chrome && window.chrome.webview) {
          window.chrome.webview.postMessage('WHATS_NEW_DISMISS:');
        }
      });
    }
    document.addEventListener('keydown', (e) => {
      if (!window.chrome || !window.chrome.webview) return;
      if (e.isComposing) return;
      if (e.ctrlKey || e.altKey || e.metaKey) {
        if ((e.ctrlKey || e.metaKey) && !e.altKey && (e.key === 'v' || e.key === 'V')) {
          e.preventDefault();
          window.chrome.webview.postMessage('START_PASTE:');
        }
        return;
      }
      if (e.key === ' ' && document.activeElement && document.activeElement.tagName === 'BUTTON') {
        return;
      }
      if (e.key && e.key.length === 1) {
        e.preventDefault();
        window.chrome.webview.postMessage('START_TYPE:' + e.key);
      }
    });
  </script>
</body>
</html>)HTML";
    return html;
}
