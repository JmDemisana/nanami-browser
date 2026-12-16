#pragma once

inline constexpr wchar_t kStartPageHtml[] = LR"HTML(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8" />
<meta name="viewport" content="width=device-width, initial-scale=1" />
<title>Nanami Browser</title>
<style>
  :root {
    color-scheme: dark;
    --bg: #0a0a0d;
    --surface: #121218;
    --border: #232530;
    --text: #f3f4f8;
    --muted: #8f95a6;
    --accent: #10b981;
  }
  * { box-sizing: border-box; }
  html, body {
    margin: 0;
    height: 100%;
    background: radial-gradient(circle at 50% 28%, rgba(16, 185, 129, 0.11), transparent 56%), var(--bg);
    color: var(--text);
    font-family: "Segoe UI", system-ui, -apple-system, sans-serif;
    display: flex;
    align-items: center;
    justify-content: center;
    user-select: none;
  }
  .wrap {
    width: min(560px, 88vw);
    text-align: center;
  }
  .badge {
    width: 52px;
    height: 52px;
    margin: 0 auto 18px;
    border-radius: 14px;
    background: rgba(16, 185, 129, 0.16);
    border: 1px solid rgba(16, 185, 129, 0.42);
    color: var(--accent);
    display: grid;
    place-items: center;
    font-size: 24px;
    font-weight: 800;
    letter-spacing: -0.02em;
  }
  h1 {
    margin: 0 0 8px;
    font-size: 24px;
    font-weight: 650;
    letter-spacing: -0.02em;
  }
  .sub {
    margin: 0 0 26px;
    font-size: 14px;
    color: var(--muted);
  }
  .spotlight-trigger {
    width: 100%;
    padding: 15px 18px;
    border-radius: 14px;
    background: var(--surface);
    border: 1px solid var(--border);
    color: var(--muted);
    font-size: 15px;
    display: flex;
    align-items: center;
    justify-content: space-between;
    cursor: pointer;
    transition: border-color 140ms ease, background 140ms ease, transform 140ms ease;
  }
  .spotlight-trigger:hover {
    border-color: rgba(16, 185, 129, 0.65);
    background: #161720;
    color: var(--text);
  }
  .kbd {
    font-size: 12px;
    color: var(--accent);
    background: rgba(16, 185, 129, 0.12);
    border: 1px solid rgba(16, 185, 129, 0.3);
    border-radius: 7px;
    padding: 3px 8px;
    font-weight: 600;
  }
  .hints {
    margin-top: 22px;
    display: flex;
    flex-wrap: wrap;
    gap: 8px;
    justify-content: center;
    font-size: 12px;
    color: var(--muted);
  }
  .chip {
    padding: 5px 10px;
    border-radius: 8px;
    background: rgba(255, 255, 255, 0.035);
    border: 1px solid rgba(255, 255, 255, 0.06);
  }
  .chip b { color: #d7dbe7; font-weight: 600; }
</style>
</head>
<body>
  <div class="wrap">
    <div class="badge">N</div>
    <h1>Nanami Browser</h1>
    <p class="sub">Zero clutter. One window per page.</p>
    <button class="spotlight-trigger" id="openSpotlight" type="button">
      <span>Search or enter address...</span>
      <span class="kbd">Ctrl + L</span>
    </button>
    <div class="hints">
      <span class="chip"><b>Ctrl+N</b> New Window</span>
      <span class="chip"><b>!yt</b> YouTube</span>
      <span class="chip"><b>!gh</b> GitHub</span>
      <span class="chip"><b>:default</b> Default Browser</span>
    </div>
  </div>
  <script>
    document.getElementById("openSpotlight").addEventListener("click", () => {
      if (window.chrome && window.chrome.webview) {
        window.chrome.webview.postMessage("open-spotlight");
      }
    });
  </script>
</body>
</html>)HTML";
