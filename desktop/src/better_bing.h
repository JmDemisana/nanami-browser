#pragma once

#include <string>

namespace nanami {

// BetterBing v2: Full BetterFacebook-style UI overhaul for Bing All, Web, Images, and Videos.
// - Preserves 100% real Bing #sb_form submission and Microsoft Rewards credit.
// - Shows ONLY All, Web, Images, and Videos tabs; hides everything else.
// - Shows Microsoft Rewards pill + Account/Sign-in menu right in the header.
// - Eliminates Bing's dark-grey fade haze everywhere (AI Overview, Dictionary, Wiki, carousels).
// - Displays a smooth "Working on it..." veil until the overhauled UI is ready.
inline std::wstring GetBetterBingCss() {
    std::wstring css = LR"CSS(
:root {
  --nb-bg: #f4f6fa;
  --nb-bar: rgba(244, 246, 250, 0.94);
  --nb-surface: #ffffff;
  --nb-surface-2: #eef1f7;
  --nb-surface-hover: #f8faff;
  --nb-border: rgba(15, 23, 42, 0.09);
  --nb-border-hover: rgba(37, 99, 235, 0.38);
  --nb-text: #111827;
  --nb-muted: #5b6475;
  --nb-accent: #2563eb;
  --nb-accent-soft: rgba(37, 99, 235, 0.11);
  --nb-gold: #b45309;
  --nb-gold-bg: rgba(217, 119, 6, 0.12);
  --nb-shadow: 0 12px 32px rgba(15, 23, 42, 0.12);
  --bminwidth: 0px !important;
  --rgutter: 0px !important;
  --wideansw: 100% !important;
  --b_left_margin: 0px !important;
}
html.nanami-bing-dark,
html.nanami-bing-dark body,
html.nanami-bing-dark .b_dark {
  --nb-bg: #0d0e12;
  --nb-bar: rgba(13, 14, 18, 0.94);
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
  --nb-shadow: 0 14px 36px rgba(0, 0, 0, 0.55);
  /* Align Bing's internal dark theme variables so zero warm-grey haze appears */
  --b_bg: #0d0e12 !important;
  --bg_pri: #0d0e12 !important;
  --bg-primary: #0d0e12 !important;
  --c_bg: #0d0e12 !important;
  --color-bg: #0d0e12 !important;
  --gs-bg: #0d0e12 !important;
  --gs_bg: #0d0e12 !important;
  --b_background: #0d0e12 !important;
  --neutral-layer-1: #0d0e12 !important;
  --neutral-layer-2: #15171f !important;
  --neutral-fill-layer-rest: #15171f !important;
  --surface: #15171f !important;
  --card-bg: #15171f !important;
}

html, body {
  max-width: 100vw !important;
  min-width: 0 !important;
  overflow-x: clip !important;
  background: var(--nb-bg) !important;
}

/* "Working on it..." smooth transition veil */
#nanami-bing-veil {
  position: fixed !important;
  inset: 0 !important;
  z-index: 2147483640 !important;
  display: flex !important;
  flex-direction: column !important;
  align-items: center !important;
  justify-content: center !important;
  gap: 14px !important;
  background: var(--nb-bg) !important;
  color: var(--nb-text) !important;
  font-family: "Segoe UI", system-ui, -apple-system, sans-serif !important;
  transition: opacity 0.18s ease !important;
}
#nanami-bing-veil.nb-veil-out {
  opacity: 0 !important;
  pointer-events: none !important;
}
.nb-veil-spinner {
  width: 28px !important;
  height: 28px !important;
  border-radius: 50% !important;
  border: 3px solid var(--nb-border) !important;
  border-top-color: var(--nb-accent) !important;
  animation: nb-spin 0.72s linear infinite !important;
}
.nb-veil-label {
  font-size: 14px !important;
  font-weight: 600 !important;
  letter-spacing: 0.01em !important;
  color: var(--nb-muted) !important;
}
@keyframes nb-spin {
  to { transform: rotate(360deg); }
}

/* Park Bing's legacy header off-flow once BetterBing bar is mounted */
html.nb-ready #b_header {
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
#nanami-bing-bar * { box-sizing: border-box !important; }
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
  max-width: 720px !important;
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
#nanami-bing-input::placeholder { color: var(--nb-muted) !important; }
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
.nb-clear-btn.show { display: inline-flex !important; }
.nb-clear-btn:hover { background: var(--nb-surface-2) !important; color: var(--nb-text) !important; }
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
.nb-go-btn:hover { filter: brightness(1.1) !important; }
.nb-actions {
  position: relative !important;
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
  border: 1px solid rgba(251, 191, 36, 0.28) !important;
  color: var(--nb-gold) !important;
  text-decoration: none !important;
  font-size: 13px !important;
  font-weight: 700 !important;
  white-space: nowrap !important;
  transition: filter 0.14s ease, transform 0.14s ease !important;
}
#nanami-bing-rewards.show { display: inline-flex !important; }
#nanami-bing-rewards:hover { filter: brightness(1.08) !important; transform: translateY(-1px) !important; }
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
)CSS";

    css += LR"CSS(
/* Account / Sign-in Button + Popover */
#nanami-bing-account {
  display: inline-flex !important;
  align-items: center !important;
  justify-content: center !important;
  gap: 7px !important;
  height: 36px !important;
  padding: 0 12px !important;
  border-radius: 999px !important;
  background: var(--nb-surface) !important;
  border: 1px solid var(--nb-border) !important;
  color: var(--nb-text) !important;
  font-size: 13px !important;
  font-weight: 600 !important;
  font-family: inherit !important;
  cursor: pointer !important;
  white-space: nowrap !important;
  transition: border-color 0.14s ease, background 0.14s ease !important;
}
#nanami-bing-account.has-avatar {
  padding: 0 5px !important;
  width: 36px !important;
}
#nanami-bing-account:hover {
  border-color: var(--nb-border-hover) !important;
  background: var(--nb-surface-2) !important;
}
.nb-avatar-img {
  width: 26px !important;
  height: 26px !important;
  border-radius: 50% !important;
  object-fit: cover !important;
  display: block !important;
}
#nanami-bing-acct-menu {
  display: none !important;
  position: absolute !important;
  top: calc(100% + 8px) !important;
  right: 0 !important;
  min-width: 220px !important;
  background: var(--nb-surface) !important;
  border: 1px solid var(--nb-border) !important;
  border-radius: 16px !important;
  box-shadow: var(--nb-shadow) !important;
  padding: 8px !important;
  z-index: 99999 !important;
}
#nanami-bing-acct-menu.open { display: block !important; }
.nb-acct-email {
  padding: 8px 10px 10px !important;
  font-size: 12px !important;
  color: var(--nb-muted) !important;
  border-bottom: 1px solid var(--nb-border) !important;
  margin-bottom: 6px !important;
  overflow: hidden !important;
  text-overflow: ellipsis !important;
  white-space: nowrap !important;
}
.nb-acct-item {
  display: flex !important;
  align-items: center !important;
  width: 100% !important;
  padding: 9px 10px !important;
  border-radius: 10px !important;
  color: var(--nb-text) !important;
  text-decoration: none !important;
  font-size: 13px !important;
  font-weight: 500 !important;
  transition: background 0.12s ease !important;
}
.nb-acct-item:hover { background: var(--nb-surface-2) !important; }
.nb-acct-item.danger { color: #f87171 !important; }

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
#nanami-bing-ac.open { display: block !important; }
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

/* Scope Tabs Row (strictly All, Web, Images, Videos) */
#nanami-bing-tabs {
  display: flex !important;
  align-items: center !important;
  gap: 6px !important;
  margin-top: 8px !important;
  padding-bottom: 6px !important;
  overflow-x: auto !important;
  scrollbar-width: none !important;
  -ms-overflow-style: none !important;
  white-space: nowrap !important;
}
#nanami-bing-tabs::-webkit-scrollbar { display: none !important; }
.nb-tab {
  position: relative !important;
  display: inline-flex !important;
  align-items: center !important;
  height: 32px !important;
  padding: 0 14px !important;
  border-radius: 999px !important;
  color: var(--nb-muted) !important;
  font-size: 13px !important;
  font-weight: 500 !important;
  text-decoration: none !important;
  flex: 0 0 auto !important;
  transition: color 0.14s ease, background 0.14s ease !important;
}
.nb-tab:hover { color: var(--nb-text) !important; background: var(--nb-surface-2) !important; }
.nb-tab.active {
  color: var(--nb-accent) !important;
  font-weight: 600 !important;
  background: var(--nb-accent-soft) !important;
}

/* Strip Bing ads, nags & clutter cleanly */
.b_ad, .b_adTop, .b_adBottom, .b_adLastChild,
#b_fdbk, .fdbk_thmb, .b_msg, #bnp_container, .bnp_cookie_banner,
.b_scopebar_promo, #qs_searchBoxOuter {
  display: none !important;
}

/* All / Web Search Canvas */
html.nb-mode-web #b_content:not(:has(#b_mcw)) {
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
html.nb-mode-web:not(.nanami-has-kg) #b_content:not(:has(#b_mcw)) { max-width: 980px !important; }
html.nb-mode-web #b_content:not(:has(#b_mcw)) > main {
  display: block !important;
  flex: 1 1 0% !important;
  min-width: 0 !important;
  width: 100% !important;
  max-width: 100% !important;
  margin: 0 !important;
  padding: 0 !important;
}
html.nb-mode-web #b_content:not(:has(#b_mcw)) > aside {
  display: block !important;
  flex: 0 0 360px !important;
  width: 360px !important;
  min-width: 0 !important;
  max-width: 360px !important;
  margin: 0 !important;
  padding: 0 !important;
}
html.nb-mode-web:not(.nanami-has-kg) #b_content:not(:has(#b_mcw)) > aside { display: none !important; }

html.nb-mode-web #b_content:has(#b_mcw) {
  display: block !important;
  width: 100% !important;
  min-width: 0 !important;
  max-width: 1340px !important;
  margin: 0 auto !important;
  padding: 18px 24px 40px !important;
  box-sizing: border-box !important;
  background: transparent !important;
}
html.nb-mode-web:not(.nanami-has-kg) #b_content:has(#b_mcw) { max-width: 980px !important; }
html.nb-mode-web #b_content:has(#b_mcw) > main {
  display: block !important;
  width: 100% !important;
  min-width: 0 !important;
  margin: 0 !important;
  padding: 0 !important;
}
html.nb-mode-web #b_mcw {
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
  margin: 0 0 8px 0 !important;
  padding: 0 !important;
  box-sizing: border-box !important;
  background: transparent !important;
}
html.nb-mode-web #b_mcw > aside { display: contents !important; }
html.nb-mode-web #b_mcw > #b_results { flex: 1 1 520px !important; min-width: 0 !important; }
html.nb-mode-web.nanami-has-kg #b_mcw #b_context {
  flex: 0 0 360px !important;
  width: 360px !important;
  max-width: 360px !important;
}

#b_tween {
  position: static !important;
  width: 100% !important;
  margin: 0 0 12px 2px !important;
  padding: 0 !important;
  color: var(--nb-muted) !important;
  font-size: 12.5px !important;
  height: auto !important;
}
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
html:not(.nanami-has-kg) #b_context { display: none !important; }
)CSS";

    css += LR"CSS(
/* One UI Cards for All / Web */
html.nb-mode-web #b_results > li.b_algo,
html.nb-mode-web #b_results > li.b_ans,
html.nb-mode-web #b_context > li {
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
html.nb-mode-web #b_results > li.b_algo:hover {
  border-color: var(--nb-border-hover) !important;
  background: var(--nb-surface-hover) !important;
}
html.nb-mode-web #b_results > li.b_pag {
  width: 100% !important;
  background: transparent !important;
  border: 0 !important;
  padding: 12px 0 !important;
  margin: 8px 0 0 0 !important;
}

/* Crush hardcoded 648px internal widths on dictionary/wiki/sitelinks */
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
html.nb-mode-web #b_results > li *:not(svg):not(path):not(circle):not(rect):not(line):not(polygon),
html.nb-mode-web #b_context > li *:not(svg):not(path):not(circle):not(rect):not(line):not(polygon) {
  max-width: 100% !important;
  box-sizing: border-box !important;
}
html.nb-mode-web #b_results > li p, html.nb-mode-web #b_results > li span, html.nb-mode-web #b_results > li a, html.nb-mode-web #b_results > li div,
html.nb-mode-web #b_context > li p, html.nb-mode-web #b_context > li span, html.nb-mode-web #b_context > li a, html.nb-mode-web #b_context > li div {
  overflow-wrap: anywhere !important;
}
html.nb-mode-web #b_results img, html.nb-mode-web #b_context img {
  max-width: 100% !important;
  height: auto !important;
}
#b_results .b_vlist2col, #b_results .b_deepdesk {
  display: grid !important;
  grid-template-columns: repeat(auto-fit, minmax(210px, 1fr)) !important;
  gap: 10px 18px !important;
}
#b_results .b_vlist2col > ul { width: 100% !important; margin: 0 !important; padding: 0 !important; }

/* Optimized Bing Images UI (/images/search) */
html.nb-mode-images #b_content,
html.nb-mode-images #mmComponent_images_2,
html.nb-mode-images .dgControl {
  width: 100% !important;
  max-width: 100vw !important;
  min-width: 0 !important;
  margin-left: 0 !important;
  margin-right: 0 !important;
  padding-top: 8px !important;
  background: var(--nb-bg) !important;
  box-sizing: border-box !important;
}
html.nb-mode-images #b_content {
  max-width: 1440px !important;
  margin: 0 auto !important;
  padding: 12px 18px 36px !important;
}
html.nb-mode-images .imgpt,
html.nb-mode-images .iuscp,
html.nb-mode-images .mimg {
  border-radius: 12px !important;
}
html.nb-mode-images .iuscp {
  background: var(--nb-surface) !important;
  border: 1px solid var(--nb-border) !important;
  overflow: hidden !important;
}
html.nb-mode-images .ftrH,
html.nb-mode-images .fbans,
html.nb-mode-images #rfPane {
  background: transparent !important;
  max-width: 100% !important;
  overflow-x: auto !important;
  scrollbar-width: none !important;
}

/* Optimized Bing Videos UI (/videos/search) */
html.nb-mode-videos #b_content,
html.nb-mode-videos #vm_c {
  width: 100% !important;
  max-width: 1440px !important;
  min-width: 0 !important;
  margin: 0 auto !important;
  padding: 12px 18px 36px !important;
  background: var(--nb-bg) !important;
  box-sizing: border-box !important;
}
html.nb-mode-videos #vm_c { padding: 0 !important; }
html.nb-mode-videos .mc_vtvc,
html.nb-mode-videos .dg_u .mc_vtvc {
  background: var(--nb-surface) !important;
  border: 1px solid var(--nb-border) !important;
  border-radius: 14px !important;
  overflow: hidden !important;
  transition: border-color 0.15s ease, transform 0.15s ease !important;
}
html.nb-mode-videos .mc_vtvc:hover {
  border-color: var(--nb-border-hover) !important;
}
html.nb-mode-videos .ftrH,
html.nb-mode-videos #mm_v_fb,
html.nb-mode-videos .vr_ftr {
  background: transparent !important;
  max-width: 100% !important;
  overflow-x: auto !important;
  scrollbar-width: none !important;
}
html.nb-mode-videos .dg_u,
html.nb-mode-videos .mmgrid {
  max-width: 100% !important;
  box-sizing: border-box !important;
}

#b_footer {
  max-width: 1340px !important;
  margin: 0 auto !important;
  background: transparent !important;
  border-top: 1px solid var(--nb-border) !important;
  padding: 16px 24px !important;
  opacity: 0.72 !important;
}

/* Responsive Medium / Half-Screen */
@media (max-width: 1020px) {
  .nb-inner { padding: 10px 14px 0 !important; }
  html.nb-mode-web #b_content:not(:has(#b_mcw)),
  html.nb-mode-web #b_mcw {
    flex-direction: column !important;
    flex-wrap: nowrap !important;
    gap: 14px !important;
  }
  html.nb-mode-web #b_content:not(:has(#b_mcw)),
  html.nb-mode-web #b_content:has(#b_mcw),
  html.nb-mode-images #b_content,
  html.nb-mode-videos #b_content {
    max-width: 100% !important;
    padding: 12px 12px 32px !important;
  }
  html.nb-mode-web #b_content:not(:has(#b_mcw)) > main,
  html.nb-mode-web #b_content:not(:has(#b_mcw)) > aside,
  html.nb-mode-web #b_mcw > #b_results,
  html.nb-mode-web.nanami-has-kg #b_mcw #b_context {
    flex: 1 1 auto !important;
    width: 100% !important;
    max-width: 100% !important;
  }
  html.nb-mode-web #b_results > li.b_algo,
  html.nb-mode-web #b_results > li.b_ans,
  html.nb-mode-web #b_context > li {
    padding: 14px 15px !important;
    border-radius: 14px !important;
  }
}

/* Compact Sliver Viewports */
@media (max-width: 560px) {
  .nb-inner { padding: 8px 10px 0 !important; }
  .nb-top-row { gap: 8px !important; }
  .nb-brand { display: none !important; }
  .nb-search-box { height: 40px !important; padding: 0 5px 0 12px !important; }
  .nb-go-btn { padding: 0 10px !important; }
  .nb-go-label { display: none !important; }
  #nanami-bing-rewards { padding: 0 9px !important; height: 34px !important; font-size: 12px !important; }
  #nanami-bing-account { height: 34px !important; font-size: 12px !important; }
  #b_results .b_vlist2col, #b_results .b_deepdesk { grid-template-columns: 1fr !important; }
}
)CSS";
    return css;
}

inline std::wstring GetBetterBingJs() {
    std::wstring js = LR"JS(
(() => {
  if (window.__nanamiBetterBing) return;
  const host = (location.hostname || '').toLowerCase();
  const path = (location.pathname || '').toLowerCase();
  if (!/(^|\.)bing\.com$/.test(host)) return;
  const isWeb = path === '/search' || path.startsWith('/search/');
  const isImages = path.startsWith('/images/search');
  const isVideos = path.startsWith('/videos/search') || (path === '/videos' && location.search.includes('q='));
  if (!isWeb && !isImages && !isVideos) return;
  window.__nanamiBetterBing = true;

  const CSS_TEXT = __NANAMI_BB_CSS__;
  const modeClass = isImages ? 'nb-mode-images' : (isVideos ? 'nb-mode-videos' : 'nb-mode-web');

  const syncTheme = () => {
    const root = document.documentElement;
    if (!root) return;
    root.classList.add(modeClass);
    const b = document.body;
    const bodyDark = (b && b.classList.contains('b_dark')) || root.classList.contains('b_dark');
    const bodyLight = b && (b.classList.contains('b_light') || b.classList.contains('b_white'));
    const isDark = bodyDark || (!bodyLight && window.matchMedia && window.matchMedia('(prefers-color-scheme: dark)').matches);
    root.classList.toggle('nanami-bing-dark', !!isDark);
  };

  const ensureStyleAndVeil = () => {
    const root = document.documentElement;
    if (!root) return false;
    syncTheme();
    if (!document.getElementById('nanami-better-bing-style')) {
      const st = document.createElement('style');
      st.id = 'nanami-better-bing-style';
      st.textContent = CSS_TEXT;
      (document.head || root).appendChild(st);
    }
    if (!window.__nanamiVeilDone && !document.getElementById('nanami-bing-veil')) {
      const veil = document.createElement('div');
      veil.id = 'nanami-bing-veil';
      veil.innerHTML = '<div class="nb-veil-spinner"></div><div class="nb-veil-label">Working on it...</div>';
      (document.body || root).appendChild(veil);
    }
    return true;
  };

  const hideVeil = () => {
    if (window.__nanamiVeilDone) return;
    window.__nanamiVeilDone = true;
    const veil = document.getElementById('nanami-bing-veil');
    if (!veil) return;
    veil.classList.add('nb-veil-out');
    setTimeout(() => { try { veil.remove(); } catch {} }, 220);
  };

  if (!ensureStyleAndVeil()) {
    const bootObs = new MutationObserver(() => {
      if (ensureStyleAndVeil()) bootObs.disconnect();
    });
    bootObs.observe(document, { childList: true });
  }
  setTimeout(hideVeil, 1600);

  const syncKg = () => {
    const root = document.documentElement;
    if (!isWeb || !root) return;
    const side = document.getElementById('b_context');
    let hasKg = false;
    if (side) {
      const txt = (side.textContent || '').trim();
      const meaningful = side.querySelectorAll('li, .b_entityTP, .b_ans, .b_rs').length;
      hasKg = txt.length > 35 && meaningful > 0;
    }
    root.classList.toggle('nanami-has-kg', hasKg);
  };

  const getCurrentQuery = () => {
    const nativeInput = document.getElementById('sb_form_q');
    if (nativeInput && typeof nativeInput.value === 'string' && nativeInput.value.trim()) {
      return nativeInput.value;
    }
    try { return new URLSearchParams(location.search).get('q') || ''; } catch { return ''; }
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
    const base = isImages ? '/images/search' : (isVideos ? '/videos/search' : '/search');
    location.href = 'https://www.bing.com' + base + '?q=' + encodeURIComponent(q) + '&form=QBLH';
  };

  /* Eliminate Bing's warm-grey gradient haze & mismatched dark grey wrappers everywhere */
  const isBingMudGrey = (r, g, b) => r >= 16 && r <= 48 && Math.abs(r - g) <= 6 && Math.abs(g - b) <= 6;
  const scrubHaze = () => {
    const root = document.documentElement;
    if (!root || !root.classList.contains('nanami-bing-dark')) return;
    const containers = document.querySelectorAll('#b_topw, #b_content, #vm_c, #mmComponent_images_2');
    for (const c of containers) {
      const nodes = c.querySelectorAll('div, section, span, aside, article, ul, li');
      for (let i = 0; i < nodes.length && i < 650; i++) {
        const el = nodes[i];
        if (el.id === 'nanami-bing-bar' || el.closest('#nanami-bing-bar')) continue;
        if (el.dataset.nbScrubbed === '1') continue;
        const cs = getComputedStyle(el);
        const insideCard = !!el.closest('#b_results > li.b_algo, #b_results > li.b_ans, #b_context > li, .mc_vtvc');
        const targetHex = insideCard ? '#15171f' : '#0d0e12';
        const targetRgba0 = insideCard ? 'rgba(21, 23, 31, 0)' : 'rgba(13, 14, 18, 0)';

        const bgi = cs.backgroundImage || '';
        if (bgi.includes('gradient') && /rgb\(\s*(1[6-9]|[234]\d)\s*,|rgba\(\s*(1[6-9]|[234]\d)\s*,|#1[6-9a-f]|#2[0-9a-f]/i.test(bgi)) {
          const isHoriz = /to\s+(left|right)|90deg|270deg/i.test(bgi);
          el.style.setProperty(
            'background-image',
            isHoriz
              ? `linear-gradient(to right, ${targetRgba0}, ${targetHex})`
              : `linear-gradient(to bottom, ${targetRgba0} 0%, ${targetHex} 88%)`,
            'important'
          );
          el.dataset.nbScrubbed = '1';
          continue;
        }
        const bgc = cs.backgroundColor || '';
        const m = bgc.match(/^rgba?\(\s*(\d+),\s*(\d+),\s*(\d+)(?:,\s*([0-9.]+))?\s*\)$/);
        if (m) {
          const r = +m[1], g = +m[2], b = +m[3], a = m[4] === undefined ? 1 : +m[4];
          if (a >= 0.45 && isBingMudGrey(r, g, b) && !el.matches('button, input, a, .b_algo, .b_ans, .mc_vtvc, [role="button"]')) {
            if (a < 0.99 || (el.closest('#b_topw') && !el.closest('a, button'))) {
              el.style.setProperty('background-color', targetHex, 'important');
              el.dataset.nbScrubbed = '1';
            }
          }
        }
      }
    }
  };
)JS";

    js += LR"JS(
  const syncRewardsAndAccount = () => {
    const pill = document.getElementById('nanami-bing-rewards');
    const txtEl = document.getElementById('nanami-bing-rewards-txt');
    if (pill && txtEl) {
      const rc = document.getElementById('id_rc') || document.getElementById('rh_rwm') ||
                 document.querySelector('.points-container') || document.getElementById('id_rh_w');
      const raw = (rc ? rc.textContent : '') || '';
      const m = raw.match(/\d[\d,]*/);
      if (m && m[0]) {
        txtEl.textContent = m[0];
        pill.classList.add('show');
      }
    }

    const acctBtn = document.getElementById('nanami-bing-account');
    const acctMenu = document.getElementById('nanami-bing-acct-menu');
    if (!acctBtn || !acctMenu) return;

    const idh = document.getElementById('id_h');
    const avatarEl = document.querySelector('#id_p, #id_h img.id_avatar, #id_a img');
    const avatarSrc = (avatarEl && avatarEl.src && !avatarEl.src.startsWith('data:image/gif')) ? avatarEl.src : '';
    const signOutA = idh ? [...idh.querySelectorAll('a')].find(a => /sign\s*out/i.test(a.textContent || '') || (a.href || '').includes('/signout')) : null;
    const manageA = idh ? [...idh.querySelectorAll('a')].find(a => /manage\s*account/i.test(a.textContent || '')) : null;
    const emailA = idh ? [...idh.querySelectorAll('a, span, div')].find(e => /@/.test(e.textContent || '') && (e.textContent || '').trim().length < 64) : null;
    const acctName = ((document.getElementById('id_n')?.textContent || (emailA ? emailA.textContent : '')) || '').trim();
    const signedIn = !!(avatarSrc || signOutA || acctName);

    const sig = signedIn ? ('in|' + avatarSrc + '|' + acctName) : 'out';
    if (acctBtn.dataset.sig === sig) return;
    acctBtn.dataset.sig = sig;

    if (signedIn) {
      if (avatarSrc) {
        acctBtn.classList.add('has-avatar');
        acctBtn.innerHTML = '<img class="nb-avatar-img" alt="Account" />';
        acctBtn.querySelector('img').src = avatarSrc;
      } else {
        acctBtn.classList.remove('has-avatar');
        acctBtn.textContent = acctName ? acctName.slice(0, 14) : 'Account';
      }
      acctBtn.title = acctName || 'Microsoft Account';
      acctMenu.textContent = '';
      if (acctName) {
        const em = document.createElement('div');
        em.className = 'nb-acct-email';
        em.textContent = acctName;
        acctMenu.appendChild(em);
      }
      const mkItem = (label, href, danger) => {
        const a = document.createElement('a');
        a.className = 'nb-acct-item' + (danger ? ' danger' : '');
        a.href = href;
        a.textContent = label;
        acctMenu.appendChild(a);
      };
      mkItem('Microsoft Rewards', 'https://rewards.bing.com/', false);
      mkItem('Manage account', (manageA && manageA.href) ? manageA.href : 'https://account.microsoft.com/', false);
      mkItem('Sign out', (signOutA && signOutA.href) ? signOutA.href : 'https://www.bing.com/fd/auth/signout/v2?provider=windows_live_id', true);
    } else {
      acctBtn.classList.remove('has-avatar');
      acctBtn.textContent = 'Sign in';
      acctBtn.title = 'Sign in to Microsoft';
      acctMenu.classList.remove('open');
    }
  };

  /* Strictly ONLY All, Web, Images, Videos tabs */
  const syncTabs = () => {
    const row = document.getElementById('nanami-bing-tabs');
    if (!row) return;
    const q = encodeURIComponent(getCurrentQuery());
    const scraped = {};
    document.querySelectorAll('#b_header .b_scopebar li a').forEach((a) => {
      const lbl = (a.textContent || '').replace(/\s+/g, ' ').trim().toLowerCase();
      const href = a.href || '';
      if (!href || href.startsWith('javascript:')) return;
      if (lbl === 'all' || lbl === 'web' || lbl === 'images' || lbl === 'videos') {
        scraped[lbl] = href;
      }
    });
    const params = new URLSearchParams(location.search);
    const activeKey = isImages ? 'images' : (isVideos ? 'videos' : (params.get('webscp') === '1' ? 'web' : 'all'));
    const items = [
      { key: 'all', label: 'All', href: scraped.all || ('https://www.bing.com/search?q=' + q + '&FORM=HDRSC1') },
      { key: 'web', label: 'Web', href: scraped.web || ('https://www.bing.com/search?q=' + q + '&webscp=1&FORM=HDRWSC') },
      { key: 'images', label: 'Images', href: scraped.images || ('https://www.bing.com/images/search?q=' + q + '&FORM=HDRSC3') },
      { key: 'videos', label: 'Videos', href: scraped.videos || ('https://www.bing.com/videos/search?q=' + q + '&FORM=HDRSC4') }
    ];
    const sig = activeKey + '|' + items.map(i => i.href).join('|');
    if (row.dataset.sig === sig) return;
    row.dataset.sig = sig;
    row.textContent = '';
    for (const it of items) {
      const a = document.createElement('a');
      a.className = 'nb-tab' + (it.key === activeKey ? ' active' : '');
      a.href = it.href;
      a.textContent = it.label;
      row.appendChild(a);
    }
  };

  const mountHeader = () => {
    if (!document.body) return;
    if (document.getElementById('nanami-bing-bar')) {
      syncRewardsAndAccount();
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
            '<button type="button" id="nanami-bing-account" title="Account">Sign in</button>' +
            '<div id="nanami-bing-acct-menu" role="menu"></div>' +
          '</div>' +
        '</div>' +
        '<nav id="nanami-bing-tabs" aria-label="Search filters"></nav>' +
      '</div>';

    document.body.insertBefore(bar, document.body.firstChild);
    if (document.documentElement) document.documentElement.classList.add('nb-ready');

    const form = document.getElementById('nanami-bing-form');
    const input = document.getElementById('nanami-bing-input');
    const clearBtn = document.getElementById('nanami-bing-clear');
    const acBox = document.getElementById('nanami-bing-ac');
    const acctBtn = document.getElementById('nanami-bing-account');
    const acctMenu = document.getElementById('nanami-bing-acct-menu');

    const updateClear = () => clearBtn.classList.toggle('show', input.value.length > 0);
    input.value = getCurrentQuery();
    updateClear();

    let acItems = [], acIdx = -1, acTimer = 0, acReqId = 0;
    const closeAc = () => { acItems = []; acIdx = -1; acBox.classList.remove('open'); acBox.textContent = ''; };
    const renderAc = () => {
      acBox.textContent = '';
      if (!acItems.length) { acBox.classList.remove('open'); return; }
      acItems.forEach((s, idx) => {
        const btn = document.createElement('button');
        btn.type = 'button';
        btn.className = 'nb-ac-item' + (idx === acIdx ? ' active' : '');
        btn.textContent = s;
        btn.addEventListener('mousedown', (e) => { e.preventDefault(); input.value = s; closeAc(); submitRealBingSearch(s); });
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
          acItems = (Array.isArray(data) && Array.isArray(data[1])) ? data[1].slice(0, 7) : [];
          acIdx = -1;
          renderAc();
        }).catch(() => {});
    };

    input.addEventListener('input', () => {
      updateClear();
      clearTimeout(acTimer);
      acTimer = setTimeout(() => fetchAc(input.value), 100);
    });
    input.addEventListener('keydown', (e) => {
      if (e.key === 'ArrowDown' && acItems.length) {
        e.preventDefault(); acIdx = (acIdx + 1) % acItems.length; input.value = acItems[acIdx]; updateClear(); renderAc();
      } else if (e.key === 'ArrowUp' && acItems.length) {
        e.preventDefault(); acIdx = (acIdx - 1 + acItems.length) % acItems.length; input.value = acItems[acIdx]; updateClear(); renderAc();
      } else if (e.key === 'Escape') { closeAc(); input.blur(); }
    });
    input.addEventListener('blur', () => setTimeout(closeAc, 140));
    clearBtn.addEventListener('click', () => { input.value = ''; updateClear(); closeAc(); input.focus(); });
    form.addEventListener('submit', (e) => { e.preventDefault(); closeAc(); submitRealBingSearch(input.value); });

    acctBtn.addEventListener('click', (e) => {
      e.stopPropagation();
      if ((acctBtn.dataset.sig || '').startsWith('in|')) {
        acctMenu.classList.toggle('open');
      } else {
        const nativeSignIn = document.getElementById('id_l');
        if (nativeSignIn && nativeSignIn.href && !nativeSignIn.href.startsWith('javascript:')) {
          location.href = nativeSignIn.href;
        } else {
          location.href = 'https://www.bing.com/fd/auth/signin?action=interactive&provider=windows_live_id&return_url=' + encodeURIComponent(location.href);
        }
      }
    });
    document.addEventListener('click', (e) => {
      if (!acctMenu.contains(e.target) && e.target !== acctBtn) acctMenu.classList.remove('open');
    });
    document.addEventListener('keydown', (e) => {
      if (e.key !== '/' || e.ctrlKey || e.metaKey || e.altKey) return;
      const t = e.target;
      if (t && (t.tagName === 'INPUT' || t.tagName === 'TEXTAREA' || t.isContentEditable)) return;
      e.preventDefault(); input.focus(); input.select();
    });

    syncRewardsAndAccount();
    syncTabs();
  };

  const applyAll = () => {
    ensureStyleAndVeil();
    mountHeader();
    syncKg();
    syncRewardsAndAccount();
    syncTabs();
    scrubHaze();
    if (document.getElementById('nanami-bing-bar') && (document.getElementById('b_content') || document.getElementById('vm_c'))) {
      requestAnimationFrame(hideVeil);
    }
  };

  const onReady = () => {
    applyAll();
    setTimeout(applyAll, 300);
    setTimeout(applyAll, 1000);
    if (document.body && !window.__nanamiBetterBingObs) {
      window.__nanamiBetterBingObs = true;
      let t = 0;
      new MutationObserver(() => {
        if (t) return;
        t = setTimeout(() => { t = 0; syncTheme(); syncKg(); syncRewardsAndAccount(); syncTabs(); scrubHaze(); }, 250);
      }).observe(document.body, { childList: true, subtree: true });
    }
  };
  if (document.readyState === 'loading') {
    document.addEventListener('DOMContentLoaded', onReady, { once: true });
  } else {
    onReady();
  }
})();
)JS";
    return js;
}

inline std::wstring BuildBetterBingScript() {
    std::wstring css = GetBetterBingCss();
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
