#pragma once

inline constexpr wchar_t kStartPageHtml[] = LR"HTML(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8" />
<meta name="viewport" content="width=device-width, initial-scale=1" />
<title>Nanami Browser</title>
<style>
  html, body {
    margin: 0;
    height: 100%;
    background: #000000;
    color: #ffffff;
    font-family: "Segoe UI", system-ui, -apple-system, sans-serif;
    display: flex;
    align-items: center;
    justify-content: center;
    user-select: none;
  }
  p {
    margin: 0;
    font-size: 15px;
    font-weight: 400;
    letter-spacing: 0.01em;
    color: #ffffff;
    opacity: 0.92;
  }
</style>
</head>
<body>
  <p>Open a site by clicking on the address button</p>
  <script>
    document.addEventListener('keydown', (e) => {
      if (!window.chrome || !window.chrome.webview) return;
      if (e.ctrlKey || e.altKey || e.metaKey) {
        if ((e.ctrlKey || e.metaKey) && !e.altKey && (e.key === 'v' || e.key === 'V')) {
          e.preventDefault();
          window.chrome.webview.postMessage('START_PASTE:');
        }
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
