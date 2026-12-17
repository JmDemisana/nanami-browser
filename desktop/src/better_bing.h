#pragma once

#include <string>

namespace nanami {

// BetterBing: BetterFacebook-style full UI & responsive layout overhaul for bing.com/search.
// Preserves 100% real Bing navigation, #sb_form submission, and Microsoft Rewards tracking
// while replacing Bing's rigid legacy header and fixed-width layout with a modern responsive One UI design.
inline std::wstring GetBetterBingCss() {
    std::wstring css = LR"CSS(
:root {
  --nb-bg: #f4f6fa;
  --nb-bar: rgba(244, 246, 250, 0.92);
  --nb-surface: #ffffff;
  --nb-surface-2: #eef1f7;
  --nb-surface-hover: #f8faff;
  --nb-border: rgba(15, 23, 42, 0.09);
  --nb-border-hover: rgba(37, 99, 235, 0.38);
  --nb-text: #111827;
  --nb-muted: #5b6475;
  --nb-accent: #2563eb;
  --nb-accent-soft: rgba(37, 99, 235, 0.11);
  --nb-gold: #d97706;
  --nb-gold-bg: rgba(217, 119, 6, 0.12);
  --nb-shadow: 0 10px 30px rgba(15, 23, 42, 0.10);
}
html.nanami-bing-dark {
  --nb-bg: #0d0e12;
  --nb-bar: rgba(13, 14, 18, 0.92);
  --nb-surface: #15171f;
  --nb-surface-2: #1c1f2a;
  --nb-surface-hover: #1a1d28;
  --nb-border: rgba(255, 255, 255, 0.075);
  --nb-border-hover: rgba(77, 155, 255, 0.42);
  --nb-text: #f3f5fa;
  --nb-muted: #98a0b3;
  --nb-accent: #4d9bff;
  --nb-accent-soft: rgba(77, 155, 255, 0.15);
  --nb-gold: #fbbf24;
  --nb-gold-bg: rgba(251, 191, 36, 0.13);
  --nb-shadow: 0 14px 36px rgba(0, 0, 0, 0.48);
}

html, body {
  max-width: 100vw !important;
  min-width: 0 !important;
  overflow-x: clip !important;
  background: var(--nb-bg) !important;
}
:root {
  --bminwidth: 0px !important;
  --rgutter: 0px !important;
  --wideansw: 100% !important;
  --b_left_margin: 0px !important;
}

/* Park Bing's legacy header off-flow so #sb_form and #id_rc stay live for Rewards */
#b_header {
  position: fixed !important;
  top: -9999px !important;
  left: -9999px !important;
  width: 1px !important;
  height: 1px !important;
  overflow: hidden !important;
  opacity: 0 !important;
  pointer-events: none !important;
  margin: 0 !important;
  padding: 0 !important;
  border: 0 !important;
}

/* BetterBing Sticky One UI Header */
#nanami-bing-bar {
  position: sticky !important;
  top: 0 !important;
  z-index: 99990 !important;
  width: 100% !important;
  box-sizing: border-box !important;
  background: var(--nb-bar) !important;
  backdrop-filter: blur(18px) saturate(140%) !important;
  -webkit-backdrop-filter: blur(18px) saturate(140%) !important;
  border-bottom: 1px solid var(--nb-border) !important;
  font-family: "Segoe UI", system-ui, -apple-system, sans-serif !important;
  color: var(--nb-text) !important;
}
#nanami-bing-bar * {
  box-sizing: border-box !important;
}
.nb-inner {
  max-width: 1340px !important;
  width: 100% !important;
  margin: 0 auto !important;
  padding: 12px 24px 0 !important;
}
.nb-top-row {
  display: flex !important;
  align-items: center !important;
  gap: 12px !important;
  width: 100% !important;
  min-width: 0 !important;
}
.nb-brand {
  display: inline-flex !important;
  align-items: center !important;
  justify-content: center !important;
  width: 38px !important;
  height: 38px !important;
  border-radius: 11px !important;
  background: var(--nb-surface) !important;
  border: 1px solid var(--nb-border) !important;
  flex: 0 0 auto !important;
  text-decoration: none !important;
  transition: border-color 0.16s ease, transform 0.16s ease !important;
}
.nb-brand:hover {
  border-color: var(--nb-border-hover) !important;
  transform: translateY(-1px) !important;
}
.nb-search-wrap {
  position: relative !important;
  flex: 1 1 0% !important;
  min-width: 0 !important;
  max-width: 740px !important;
}
.nb-search-box {
  display: flex !important;
  align-items: center !important;
  gap: 8px !important;
  width: 100% !important;
  height: 44px !important;
  padding: 0 6px 0 14px !important;
  border-radius: 999px !important;
  background: var(--nb-surface) !important;
  border: 1px solid var(--nb-border) !important;
  transition: border-color 0.16s ease, box-shadow 0.16s ease !important;
}
.nb-search-box:focus-within {
  border-color: var(--nb-accent) !important;
  box-shadow: 0 0 0 3px var(--nb-accent-soft) !important;
}
.nb-search-ico {
  width: 17px !important;
  height: 17px !important;
  color: var(--nb-muted) !important;
  flex: 0 0 auto !important;
}
#nanami-bing-input {
  flex: 1 1 0% !important;
  min-width: 0 !important;
  width: 100% !important;
  height: 100% !important;
  border: 0 !important;
  outline: 0 !important;
  background: transparent !important;
  color: var(--nb-text) !important;
  font-size: 14.5px !important;
  font-family: inherit !important;
  padding: 0 !important;
  margin: 0 !important;
}
#nanami-bing-input::placeholder {
  color: var(--nb-muted) !important;
}
.nb-clear-btn {
  display: none !important;
  align-items: center !important;
  justify-content: center !important;
  width: 28px !important;
  height: 28px !important;
  border-radius: 50% !important;
  border: 0 !important;
  background: transparent !important;
  color: var(--nb-muted) !important;
  cursor: pointer !important;
  font-size: 17px !important;
  line-height: 1 !important;
  flex: 0 0 auto !important;
  padding: 0 !important;
}
.nb-clear-btn.show {
  display: inline-flex !important;
}
.nb-clear-btn:hover {
  background: var(--nb-surface-2) !important;
  color: var(--nb-text) !important;
}
.nb-go-btn {
  display: inline-flex !important;
  align-items: center !important;
  justify-content: center !important;
  gap: 6px !important;
  height: 32px !important;
  padding: 0 14px !important;
  border-radius: 999px !important;
  border: 0 !important;
  background: var(--nb-accent) !important;
  color: #ffffff !important;
  font-size: 13px !important;
  font-weight: 600 !important;
  font-family: inherit !important;
  cursor: pointer !important;
  flex: 0 0 auto !important;
  transition: filter 0.14s ease !important;
}
.nb-go-btn:hover {
  filter: brightness(1.1) !important;
}
.nb-actions {
  display: flex !important;
  align-items: center !important;
  gap: 8px !important;
  margin-left: auto !important;
  flex: 0 0 auto !important;
}
#nanami-bing-rewards {
  display: none !important;
  align-items: center !important;
  gap: 7px !important;
  height: 36px !important;
  padding: 0 12px !important;
  border-radius: 999px !important;
  background: var(--nb-gold-bg) !important;
  border: 1px solid rgba(251, 191, 36, 0.25) !important;
  color: var(--nb-gold) !important;
  text-decoration: none !important;
  font-size: 13px !important;
  font-weight: 700 !important;
  white-space: nowrap !important;
  transition: filter 0.14s ease, transform 0.14s ease !important;
}
#nanami-bing-rewards.show {
  display: inline-flex !important;
}
#nanami-bing-rewards:hover {
  filter: brightness(1.08) !important;
  transform: translateY(-1px) !important;
}
.nb-coin {
  width: 16px !important;
  height: 16px !important;
  border-radius: 50% !important;
  background: linear-gradient(135deg, #fcd34d, #d97706) !important;
  display: inline-flex !important;
  align-items: center !important;
  justify-content: center !important;
  color: #1c1204 !important;
  font-size: 10px !important;
  font-weight: 900 !important;
  flex: 0 0 auto !important;
}

/* Autocomplete Dropdown */
#nanami-bing-ac {
  display: none !important;
  position: absolute !important;
  top: calc(100% + 6px) !important;
  left: 0 !important;
  right: 0 !important;
  background: var(--nb-surface) !important;
  border: 1px solid var(--nb-border) !important;
  border-radius: 16px !important;
  box-shadow: var(--nb-shadow) !important;
  padding: 6px !important;
  z-index: 99999 !important;
  overflow: hidden !important;
}
#nanami-bing-ac.open {
  display: block !important;
}
.nb-ac-item {
  display: flex !important;
  align-items: center !important;
  gap: 10px !important;
  width: 100% !important;
  padding: 9px 12px !important;
  border-radius: 10px !important;
  border: 0 !important;
  background: transparent !important;
  color: var(--nb-text) !important;
  font-size: 13.5px !important;
  font-family: inherit !important;
  text-align: left !important;
  cursor: pointer !important;
  overflow: hidden !important;
  text-overflow: ellipsis !important;
  white-space: nowrap !important;
}
.nb-ac-item:hover, .nb-ac-item.active {
  background: var(--nb-accent-soft) !important;
  color: var(--nb-accent) !important;
}

/* Scope Tabs Row */
#nanami-bing-tabs {
  display: flex !important;
  align-items: center !important;
  gap: 4px !important;
  margin-top: 8px !important;
  padding-bottom: 2px !important;
  overflow-x: auto !important;
  scrollbar-width: none !important;
  -ms-overflow-style: none !important;
  white-space: nowrap !important;
}
#nanami-bing-tabs::-webkit-scrollbar {
  display: none !important;
}
.nb-tab {
  position: relative !important;
  display: inline-flex !important;
  align-items: center !important;
  height: 34px !important;
  padding: 0 12px !important;
  border-radius: 9px !important;
  color: var(--nb-muted) !important;
  font-size: 13px !important;
  font-weight: 500 !important;
  text-decoration: none !important;
  flex: 0 0 auto !important;
  transition: color 0.14s ease, background 0.14s ease !important;
}
.nb-tab:hover {
  color: var(--nb-text) !important;
  background: var(--nb-surface-2) !important;
}
.nb-tab.active {
  color: var(--nb-accent) !important;
  font-weight: 600 !important;
  background: var(--nb-accent-soft) !important;
}

/* Strip Bing ads & nag chrome cleanly */
)CSS";
    css += LR"CSS(
/* Strip Bing ads & nag chrome cleanly */
.b_ad, .b_adTop, .b_adBottom, .b_adLastChild,
#b_fdbk, .fdbk_thmb, .b_msg, #bnp_container, .bnp_cookie_banner {
  display: none !important;
}

/* Responsive Search Canvas (Variant B: standard #b_content > main + aside) */
#b_content:not(:has(#b_mcw)) {
  display: flex !important;
  flex-direction: row !important;
  flex-wrap: nowrap !important;
  align-items: flex-start !important;
  gap: 24px !important;
  width: 100% !important;
  min-width: 0 !important;
  max-width: 1340px !important;
  margin: 0 auto !important;
  padding: 18px 24px 40px !important;
  box-sizing: border-box !important;
  background: transparent !important;
}
html:not(.nanami-has-kg) #b_content:not(:has(#b_mcw)) {
  max-width: 980px !important;
}
#b_content:not(:has(#b_mcw)) > main {
  display: block !important;
  flex: 1 1 0% !important;
  min-width: 0 !important;
  width: 100% !important;
  max-width: 100% !important;
  margin: 0 !important;
  padding: 0 !important;
}
#b_content:not(:has(#b_mcw)) > aside {
  display: block !important;
  flex: 0 0 360px !important;
  width: 360px !important;
  min-width: 0 !important;
  max-width: 360px !important;
  margin: 0 !important;
  padding: 0 !important;
}
html:not(.nanami-has-kg) #b_content:not(:has(#b_mcw)) > aside {
  display: none !important;
}

/* Variant A: Copilot / Wide Bing (#b_mcw wrapper) */
#b_content:has(#b_mcw) {
  display: block !important;
  width: 100% !important;
  min-width: 0 !important;
  max-width: 1340px !important;
  margin: 0 auto !important;
  padding: 18px 24px 40px !important;
  box-sizing: border-box !important;
  background: transparent !important;
}
html:not(.nanami-has-kg) #b_content:has(#b_mcw) {
  max-width: 980px !important;
}
#b_content:has(#b_mcw) > main {
  display: block !important;
  width: 100% !important;
  min-width: 0 !important;
  margin: 0 !important;
  padding: 0 !important;
}
#b_mcw {
  display: flex !important;
  flex-direction: row !important;
  flex-wrap: wrap !important;
  align-items: flex-start !important;
  gap: 24px !important;
  width: 100% !important;
  min-width: 0 !important;
  max-width: 100% !important;
  margin: 0 !important;
  padding: 0 !important;
  box-sizing: border-box !important;
}
#b_topw, #b_pole {
  flex: 1 0 100% !important;
  width: 100% !important;
  min-width: 0 !important;
  max-width: 100% !important;
  margin: 0 0 6px 0 !important;
  padding: 0 !important;
  box-sizing: border-box !important;
}
#b_mcw > aside { display: contents !important; }
#b_mcw > #b_results { flex: 1 1 520px !important; min-width: 0 !important; }
html.nanami-has-kg #b_mcw #b_context {
  flex: 0 0 360px !important;
  width: 360px !important;
  max-width: 360px !important;
}

/* Result count bar */
#b_tween {
  position: static !important;
  width: 100% !important;
  margin: 0 0 12px 2px !important;
  padding: 0 !important;
  color: var(--nb-muted) !important;
  font-size: 12.5px !important;
  height: auto !important;
}

/* Results & Sidebar lists */
#b_results, #b_context {
  display: block !important;
  width: 100% !important;
  min-width: 0 !important;
  max-width: 100% !important;
  margin: 0 !important;
  padding: 0 !important;
  float: none !important;
  list-style: none !important;
}
html:not(.nanami-has-kg) #b_context {
  display: none !important;
}

/* One UI Card Styling for Results & Answer Widgets */
#b_results > li.b_algo,
#b_results > li.b_ans,
#b_context > li {
  width: 100% !important;
  min-width: 0 !important;
  max-width: 100% !important;
  box-sizing: border-box !important;
  background: var(--nb-surface) !important;
  border: 1px solid var(--nb-border) !important;
  border-radius: 16px !important;
  padding: 16px 20px !important;
  margin: 0 0 12px 0 !important;
  overflow: hidden !important;
  transition: border-color 0.15s ease, background 0.15s ease !important;
}
#b_results > li.b_algo:hover {
  border-color: var(--nb-border-hover) !important;
  background: var(--nb-surface-hover) !important;
}
#b_results > li.b_pag {
  width: 100% !important;
  background: transparent !important;
  border: 0 !important;
  padding: 12px 0 !important;
  margin: 8px 0 0 0 !important;
}

/* Crush Bing's hardcoded 648px internal widths (dictionary, wiki, deep links, captions) */
#b_results .dict-definition-card,
#b_results .dict-definition-expand,
#b_results .dict-definition-expand-content,
#b_results .dict-definition-card-header,
#b_results .dict-definition-card-definitions,
#b_results .dc_pd,
#b_results .b_hPanel,
#b_results .dc_lblbox,
#b_results .dc_gr,
#b_results .dc_bld,
#b_results .b_dList,
#b_results .dc_nml,
#b_results .dc_pm,
#b_results .dc_mn,
#b_results .b_caption,
#b_results .b_caption p,
#b_results .b_deep,
#b_results .b_deepdesk,
#b_results .b_rich,
#b_results .b_algoBigWiki,
#b_results .b_vidAns,
#b_results .b_entityTP,
#b_context .b_entityTP,
#b_context .b_ans,
#b_context .b_rs {
  width: 100% !important;
  min-width: 0 !important;
  max-width: 100% !important;
  box-sizing: border-box !important;
}
#b_results > li *:not(svg):not(path):not(circle):not(rect):not(line):not(polygon),
#b_context > li *:not(svg):not(path):not(circle):not(rect):not(line):not(polygon) {
  max-width: 100% !important;
  box-sizing: border-box !important;
}
#b_results > li p, #b_results > li span, #b_results > li a, #b_results > li div,
#b_context > li p, #b_context > li span, #b_context > li a, #b_context > li div {
  overflow-wrap: anywhere !important;
}
#b_results img, #b_context img {
  max-width: 100% !important;
  height: auto !important;
}
#b_results .b_vlist2col, #b_results .b_deepdesk {
  display: grid !important;
  grid-template-columns: repeat(auto-fit, minmax(210px, 1fr)) !important;
  gap: 10px 18px !important;
}
#b_results .b_vlist2col > ul {
  width: 100% !important;
  margin: 0 !important;
  padding: 0 !important;
}
#b_footer {
  max-width: 1340px !important;
  margin: 0 auto !important;
  background: transparent !important;
  border-top: 1px solid var(--nb-border) !important;
  padding: 16px 24px !important;
  opacity: 0.7 !important;
}

/* Medium & Narrow Viewports (Half-screen, Split-screen, Small Windows) */
@media (max-width: 1020px) {
  .nb-inner { padding: 10px 14px 0 !important; }
  #b_content:not(:has(#b_mcw)),
  #b_mcw {
    flex-direction: column !important;
    flex-wrap: nowrap !important;
    gap: 14px !important;
  }
  #b_content:not(:has(#b_mcw)),
  #b_content:has(#b_mcw) {
    max-width: 100% !important;
    padding: 14px 14px 32px !important;
  }
  #b_content:not(:has(#b_mcw)) > main,
  #b_content:not(:has(#b_mcw)) > aside,
  #b_mcw > #b_results,
  html.nanami-has-kg #b_mcw #b_context {
    flex: 1 1 auto !important;
    width: 100% !important;
    max-width: 100% !important;
  }
  #b_results > li.b_algo,
  #b_results > li.b_ans,
  #b_context > li {
    padding: 14px 15px !important;
    border-radius: 14px !important;
  }
}

/* Compact Sliver Viewports (<= 560px) */
@media (max-width: 560px) {
  .nb-inner { padding: 8px 10px 0 !important; }
  .nb-top-row { gap: 8px !important; }
  .nb-brand { display: none !important; }
  .nb-search-box { height: 40px !important; padding: 0 5px 0 12px !important; }
  .nb-go-btn { padding: 0 10px !important; }
  .nb-go-label { display: none !important; }
  #nanami-bing-rewards { padding: 0 9px !important; height: 34px !important; font-size: 12px !important; }
  #b_content:not(:has(#b_mcw)),
  #b_content:has(#b_mcw) {
    padding: 10px 10px 28px !important;
  }
  #b_results .b_vlist2col, #b_results .b_deepdesk {
    grid-template-columns: 1fr !important;
  }
}
)CSS";
    return css;
}

inline const wchar_t* GetBetterBingJs() {
    return LR"JS(
(() => {
  if (window.__nanamiBetterBing) return;
  const host = (location.hostname || '').toLowerCase();
  const path = (location.pathname || '').toLowerCase();
  if (!/(^|\.)bing\.com$/.test(host) || !path.startsWith('/search')) return;
  window.__nanamiBetterBing = true;

  const CSS_TEXT = __NANAMI_BB_CSS__;

  const syncTheme = () => {
    const bodyDark = document.body && (document.body.classList.contains('b_dark') || document.documentElement.classList.contains('b_dark'));
    const bodyLight = document.body && (document.body.classList.contains('b_light') || document.body.classList.contains('b_white'));
    const isDark = bodyDark || (!bodyLight && window.matchMedia && window.matchMedia('(prefers-color-scheme: dark)').matches);
    document.documentElement.classList.toggle('nanami-bing-dark', !!isDark);
  };

  const syncKg = () => {
    const side = document.getElementById('b_context');
    let hasKg = false;
    if (side) {
      const txt = (side.innerText || '').trim();
      const meaningful = side.querySelectorAll('li, .b_entityTP, .b_ans, .b_rs').length;
      hasKg = txt.length > 35 && meaningful > 0;
    }
    document.documentElement.classList.toggle('nanami-has-kg', hasKg);
  };

  const getCurrentQuery = () => {
    const nativeInput = document.getElementById('sb_form_q');
    if (nativeInput && typeof nativeInput.value === 'string' && nativeInput.value.trim()) {
      return nativeInput.value;
    }
    try {
      return new URLSearchParams(location.search).get('q') || '';
    } catch {
      return '';
    }
  };

  const submitRealBingSearch = (rawQuery) => {
    const q = (rawQuery || '').trim();
    if (!q) return;
    const form = document.getElementById('sb_form');
    const nativeInput = document.getElementById('sb_form_q');
    if (form && nativeInput) {
      try {
        nativeInput.value = q;
        nativeInput.dispatchEvent(new Event('input', { bubbles: true }));
        form.submit();
        return;
      } catch {}
    }
    location.href = 'https://www.bing.com/search?q=' + encodeURIComponent(q) + '&form=QBLH';
  };

  const syncRewards = () => {
    const pill = document.getElementById('nanami-bing-rewards');
    const txtEl = document.getElementById('nanami-bing-rewards-txt');
    if (!pill || !txtEl) return;
    const rc = document.getElementById('id_rc') || document.querySelector('.points-container, #rh_rwm');
    const val = (rc ? rc.innerText : '').replace(/[^\d,]/g, '').trim();
    if (val) {
      txtEl.textContent = val;
      pill.classList.add('show');
    } else {
      pill.classList.remove('show');
    }
  };

  const syncTabs = () => {
    const row = document.getElementById('nanami-bing-tabs');
    if (!row) return;
    const items = [];
    const seen = new Set();
    document.querySelectorAll('#b_header .b_scopebar li').forEach((li) => {
      const a = li.querySelector('a');
      if (!a) return;
      const label = (a.innerText || a.textContent || '').replace(/\s+/g, ' ').trim();
      const href = a.getAttribute('href') || '';
      if (!label || label.length > 26) return;
      if (/^more$/i.test(label) || /^javascript:/i.test(href) || href === '#') return;
      const key = label.toLowerCase();
      if (seen.has(key)) return;
      seen.add(key);
      const active = li.classList.contains('b_active') || a.getAttribute('aria-current') === 'page';
      items.push({ label, href: a.href || href, active });
    });
    if (!items.length) return;
    const sig = items.map(i => i.label + (i.active ? '*' : '')).join('|');
    if (row.dataset.sig === sig) return;
    row.dataset.sig = sig;
    row.textContent = '';
    for (const it of items) {
      const a = document.createElement('a');
      a.className = 'nb-tab' + (it.active ? ' active' : '');
      a.href = it.href;
      a.textContent = it.label;
      row.appendChild(a);
    }
  };

  const mountHeader = () => {
    if (!document.body || !document.getElementById('b_header') || !document.getElementById('b_content')) return;
    if (document.getElementById('nanami-bing-bar')) {
      syncRewards();
      syncTabs();
      return;
    }

    const bar = document.createElement('header');
    bar.id = 'nanami-bing-bar';
    bar.setAttribute('role', 'banner');
    bar.innerHTML =
      '<div class="nb-inner">' +
        '<div class="nb-top-row">' +
          '<a class="nb-brand" href="https://www.bing.com/" title="Bing Home" aria-label="Bing Home">' +
            '<svg width="18" height="18" viewBox="0 0 20 20" fill="none" aria-hidden="true">' +
              '<rect x="1" y="1" width="8" height="8" rx="1.5" fill="#F25022"/>' +
              '<rect x="11" y="1" width="8" height="8" rx="1.5" fill="#7FBA00"/>' +
              '<rect x="1" y="11" width="8" height="8" rx="1.5" fill="#00A4EF"/>' +
              '<rect x="11" y="11" width="8" height="8" rx="1.5" fill="#FFB900"/>' +
            '</svg>' +
          '</a>' +
          '<div class="nb-search-wrap">' +
            '<form class="nb-search-box" id="nanami-bing-form" autocomplete="off">' +
              '<svg class="nb-search-ico" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">' +
                '<circle cx="11" cy="11" r="7.5"></circle><line x1="20" y1="20" x2="16.4" y2="16.4"></line>' +
              '</svg>' +
              '<input id="nanami-bing-input" type="text" placeholder="Search Bing..." autocomplete="off" spellcheck="false" />' +
              '<button type="button" class="nb-clear-btn" id="nanami-bing-clear" title="Clear" aria-label="Clear">&#215;</button>' +
              '<button type="submit" class="nb-go-btn" title="Search">' +
                '<svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.5" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">' +
                  '<circle cx="11" cy="11" r="7"></circle><line x1="20" y1="20" x2="16.5" y2="16.5"></line>' +
                '</svg>' +
                '<span class="nb-go-label">Search</span>' +
              '</button>' +
            '</form>' +
            '<div id="nanami-bing-ac" role="listbox"></div>' +
          '</div>' +
          '<div class="nb-actions">' +
            '<a id="nanami-bing-rewards" href="https://rewards.bing.com/" title="Microsoft Rewards">' +
              '<span class="nb-coin">&#9733;</span>' +
              '<span id="nanami-bing-rewards-txt"></span>' +
            '</a>' +
          '</div>' +
        '</div>' +
        '<nav id="nanami-bing-tabs" aria-label="Search filters"></nav>' +
      '</div>';

    document.body.insertBefore(bar, document.body.firstChild);

    const form = document.getElementById('nanami-bing-form');
    const input = document.getElementById('nanami-bing-input');
    const clearBtn = document.getElementById('nanami-bing-clear');
    const acBox = document.getElementById('nanami-bing-ac');

    const updateClear = () => clearBtn.classList.toggle('show', input.value.length > 0);
    input.value = getCurrentQuery();
    updateClear();

    let acItems = [];
    let acIdx = -1;
    let acTimer = 0;
    let acReqId = 0;

    const closeAc = () => {
      acItems = [];
      acIdx = -1;
      acBox.classList.remove('open');
      acBox.textContent = '';
    };

    const renderAc = () => {
      acBox.textContent = '';
      if (!acItems.length) {
        acBox.classList.remove('open');
        return;
      }
      acItems.forEach((s, idx) => {
        const btn = document.createElement('button');
        btn.type = 'button';
        btn.className = 'nb-ac-item' + (idx === acIdx ? ' active' : '');
        btn.textContent = s;
        btn.addEventListener('mousedown', (e) => {
          e.preventDefault();
          input.value = s;
          closeAc();
          submitRealBingSearch(s);
        });
        acBox.appendChild(btn);
      });
      acBox.classList.add('open');
    };

    const fetchAc = (q) => {
      const trimmed = q.trim();
      if (!trimmed) { closeAc(); return; }
      const rid = ++acReqId;
      fetch('/osjson.aspx?query=' + encodeURIComponent(trimmed))
        .then(r => r.ok ? r.json() : null)
        .then(data => {
          if (rid !== acReqId || document.activeElement !== input) return;
          const list = Array.isArray(data) && Array.isArray(data[1]) ? data[1].slice(0, 7) : [];
          acItems = list;
          acIdx = -1;
          renderAc();
        })
        .catch(() => {});
    };

    input.addEventListener('input', () => {
      updateClear();
      clearTimeout(acTimer);
      acTimer = setTimeout(() => fetchAc(input.value), 100);
    });

    input.addEventListener('keydown', (e) => {
      if (e.key === 'ArrowDown' && acItems.length) {
        e.preventDefault();
        acIdx = (acIdx + 1) % acItems.length;
        input.value = acItems[acIdx];
        updateClear();
        renderAc();
      } else if (e.key === 'ArrowUp' && acItems.length) {
        e.preventDefault();
        acIdx = (acIdx - 1 + acItems.length) % acItems.length;
        input.value = acItems[acIdx];
        updateClear();
        renderAc();
      } else if (e.key === 'Escape') {
        closeAc();
        input.blur();
      }
    });

    input.addEventListener('blur', () => setTimeout(closeAc, 140));
    clearBtn.addEventListener('click', () => {
      input.value = '';
      updateClear();
      closeAc();
      input.focus();
    });
    form.addEventListener('submit', (e) => {
      e.preventDefault();
      closeAc();
      submitRealBingSearch(input.value);
    });

    document.addEventListener('keydown', (e) => {
      if (e.key !== '/' || e.ctrlKey || e.metaKey || e.altKey) return;
      const t = e.target;
      if (t && (t.tagName === 'INPUT' || t.tagName === 'TEXTAREA' || t.isContentEditable)) return;
      e.preventDefault();
      input.focus();
      input.select();
    });

    syncRewards();
    syncTabs();
  };

  const applyAll = () => {
    syncTheme();
    if (!document.getElementById('nanami-better-bing-style')) {
      const st = document.createElement('style');
      st.id = 'nanami-better-bing-style';
      st.textContent = CSS_TEXT;
      (document.head || document.documentElement).appendChild(st);
    }
    mountHeader();
    syncKg();
    syncRewards();
    syncTabs();
  };

  if (document.head || document.documentElement) applyAll();
  document.addEventListener('DOMContentLoaded', () => {
    applyAll();
    setTimeout(applyAll, 350);
    setTimeout(applyAll, 1200);
    if (document.body) {
      let t = 0;
      new MutationObserver(() => {
        if (t) return;
        t = setTimeout(() => { t = 0; syncTheme(); syncKg(); syncRewards(); syncTabs(); }, 250);
      }).observe(document.body, { childList: true, subtree: true });
    }
  }, { once: true });
})();
)JS";
}

inline std::wstring BuildBetterBingScript() {
    std::wstring css = GetBetterBingCss();
    // Escape backticks & backslashes inside template literal
    std::wstring esc;
    esc.reserve(css.size() + 64);
    esc.push_back(L'`');
    for (wchar_t ch : css) {
        if (ch == L'\\' || ch == L'`') {
            esc.push_back(L'\\');
            esc.push_back(ch);
        } else if (ch == L'$') {
            esc.append(L"\\$");
        } else {
            esc.push_back(ch);
        }
    }
    esc.push_back(L'`');

    std::wstring js = GetBetterBingJs();
    const std::wstring token = L"__NANAMI_BB_CSS__";
    size_t pos = js.find(token);
    if (pos != std::wstring::npos) {
        js.replace(pos, token.size(), esc);
    }
    return js;
}

} // namespace nanami
