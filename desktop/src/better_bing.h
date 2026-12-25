#pragma once

#include <string>

namespace nanami {

// BetterBing v3: Full BetterFacebook-style UI overhaul for Bing All, Web, Images (classic + vNext), and Videos.
// - Preserves 100% real Bing #sb_form submission and Microsoft Rewards credit.
// - Shows ONLY All, Web, Images, and Videos tabs (clean deterministic URLs).
// - Removes Related Searches completely and centers the search bar + results cleanly.
// - Eliminates all warm brown boxes, pseudo-element fade hazes, and video hover preview overflow.
// - Shows Microsoft Rewards + Account/Sign-in menu and a smooth "Working on it..." transition veil.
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
html:not(.nanami-bing-dark) {
  color-scheme: light !important;
}
html.nanami-bing-dark,
html.nanami-bing-dark body,
html.nanami-bing-dark .b_dark {
  color-scheme: dark !important;
  color: var(--nb-text) !important;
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
  --cjk: #e8ecf4 !important;
  --qhp: #9aa4b8 !important;
  --hws: #7ab3ff !important;
  --hps: #b794f4 !important;
  --tjd: #7ed0a0 !important;
  --sjd: #f3f5fa !important;
  --dbk: #f87171 !important;
  --c_t: #f3f5fa !important;
  --c_t2: #9aa4b8 !important;
  --fg_pri: #f3f5fa !important;
  --fg_sec: #9aa4b8 !important;
  --txt-primary: #f3f5fa !important;
  --txt-secondary: #9aa4b8 !important;
  --text-primary: #f3f5fa !important;
  --text-secondary: #9aa4b8 !important;
  --foreground: #f3f5fa !important;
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
  font-family: "Plus Jakarta Sans", "Segoe UI", system-ui, -apple-system, sans-serif !important;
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
@keyframes nb-spin { to { transform: rotate(360deg); } }
@keyframes nb-card-in {
  from { opacity: 0; transform: translateY(8px); }
  to { opacity: 1; transform: translateY(0); }
}

/* Park Bing's legacy & sticky headers off-flow ONLY on real result pages (never hide verification challenges!) */
html.nb-ready:not(.nb-has-challenge) #b_header:not(:has(.captcha, .cf-turnstile, .cf-turnstile-wrapper, #turnstile-widget)),
html.nb-ready:not(.nb-has-challenge) body.b_pinhead #b_header:not(:has(.captcha, .cf-turnstile, .cf-turnstile-wrapper, #turnstile-widget)),
html.nb-ready:not(.nb-has-challenge) #b_header.sbi-header-pinned:not(:has(.captcha, .cf-turnstile, .cf-turnstile-wrapper, #turnstile-widget)),
html.nb-ready:not(.nb-has-challenge) header:not(#nanami-bing-bar):not(:has(.captcha, .cf-turnstile, .cf-turnstile-wrapper, #turnstile-widget)) {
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

/* BetterBing Sticky One UI Header (aligned with centered search column) */
html.nb-img-viewer-open #nanami-bing-bar,
body:has(> #OverlayIFrame[style*="display: block"]) #nanami-bing-bar,
body:has(> #OverlayIFrame[style*="display:block"]) #nanami-bing-bar {
  display: none !important;
}
#nanami-bing-bar {
  position: sticky !important;
  top: 0 !important;
  z-index: 900 !important;
  width: 100% !important;
  box-sizing: border-box !important;
  background: var(--nb-bar) !important;
  backdrop-filter: blur(18px) saturate(140%) !important;
  -webkit-backdrop-filter: blur(18px) saturate(140%) !important;
  border-bottom: 1px solid var(--nb-border) !important;
  font-family: "Plus Jakarta Sans", "Segoe UI", system-ui, -apple-system, sans-serif !important;
  color: var(--nb-text) !important;
}
#nanami-bing-bar * { box-sizing: border-box !important; }
.nb-inner {
  max-width: 980px !important;
  width: 100% !important;
  margin: 0 auto !important;
  padding: 10px 24px 0 !important;
}
.nb-top-row {
  display: grid !important;
  grid-template-columns: 1fr minmax(260px, 640px) 1fr !important;
  align-items: center !important;
  gap: 12px !important;
  width: 100% !important;
  min-width: 0 !important;
}
.nb-brand {
  justify-self: start !important;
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
.nb-brand:hover { border-color: var(--nb-border-hover) !important; transform: translateY(-1px) !important; }
.nb-hint-pill {
  display: flex !important;
  align-items: center !important;
  justify-content: center !important;
  gap: 10px !important;
  width: 100% !important;
  min-width: 0 !important;
  height: 46px !important;
  padding: 4px 18px !important;
  margin: 0 !important;
  border-radius: 999px !important;
  background: var(--nb-surface) !important;
  border: 1px solid var(--nb-border) !important;
  color: var(--nb-text) !important;
  font-family: inherit !important;
  text-align: center !important;
  cursor: pointer !important;
  user-select: none !important;
  transition: border-color 0.16s ease, background 0.16s ease, transform 0.12s ease !important;
}
.nb-hint-pill:hover {
  border-color: var(--nb-border-hover) !important;
  background: var(--nb-surface-2) !important;
}
.nb-hint-pill:active { transform: scale(0.992) !important; }
.nb-hint-ico { width: 15px !important; height: 15px !important; color: var(--nb-accent) !important; flex: 0 0 auto !important; }
.nb-hint-textgroup {
  display: flex !important;
  flex-direction: column !important;
  align-items: center !important;
  justify-content: center !important;
  min-width: 0 !important;
  flex: 1 1 auto !important;
  overflow: hidden !important;
}
.nb-query-txt {
  max-width: 100% !important;
  font-size: 13.5px !important;
  font-weight: 600 !important;
  color: var(--nb-text) !important;
  line-height: 1.25 !important;
  overflow: hidden !important;
  text-overflow: ellipsis !important;
  white-space: nowrap !important;
}
.nb-hint-sub {
  max-width: 100% !important;
  font-size: 10.5px !important;
  font-weight: 500 !important;
  color: var(--nb-muted) !important;
  line-height: 1.2 !important;
  margin-top: 1px !important;
  overflow: hidden !important;
  text-overflow: ellipsis !important;
  white-space: nowrap !important;
}
.nb-actions {
  justify-self: end !important;
  position: relative !important;
  display: flex !important;
  align-items: center !important;
  gap: 8px !important;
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
#nanami-bing-account.has-avatar { padding: 0 5px !important; width: 36px !important; }
#nanami-bing-account:hover { border-color: var(--nb-border-hover) !important; background: var(--nb-surface-2) !important; }
.nb-avatar-img { width: 26px !important; height: 26px !important; border-radius: 50% !important; object-fit: cover !important; display: block !important; }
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
.nb-ac-item:hover, .nb-ac-item.active { background: var(--nb-accent-soft) !important; color: var(--nb-accent) !important; }

/* Scope Tabs Row (strictly All, Web, Images, Videos, centered) */
#nanami-bing-tabs {
  display: flex !important;
  align-items: center !important;
  justify-content: center !important;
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
.nb-tab.active { color: var(--nb-accent) !important; font-weight: 600 !important; background: var(--nb-accent-soft) !important; }

/* Strip Bing ads, Related Searches, People also search for, Follow-up & Refinement suggestions, Feedback buttons, nags & clutter completely */
.b_ad, .b_adTop, .b_adBottom, .b_adLastChild,
#b_fdbk, #fbpgbt, #sb_feedback, .fdbk__ft, .fdbk_thmb, .b_msg, #bnp_container, .bnp_cookie_banner,
.b_scopebar_promo, #qs_searchBoxOuter,
.b_rs, .br-card, .richrswrapper, .rsExplr, .b_pasf, .pasf_cnt, [class*="b_pasf"], .rslist_head, .rslist, [class*="rslist"], .nb-hide-rs,
.copans_sc_feedback_row, .copans_bottom_sec, .copans_sc, .copans_bot_acts, .copans_sc .sc_items, .copans_sc .b_slideexp,
#rfPane, #rfPaneIn, #rfPaneGroup, #rfCarousel, div.touchQuery[aria-label="Suggested searches"], [aria-label="Suggested searches"],
.mm_rel, .mm_rel_container, .vrp_rs_acf, .vrp_ts_acf, span.relatedGroup, div.relatedGroup, a.suggestion-item,
.carousel:has(a.suggestion-item), .carousel-controls:has(a.suggestion-item), .b_slideexp:has(a.suggestion-item),
.b_vidAns .carousel:has(.suggestion-title), .b_vidAns .touchQuery, .b_vidAns .b_pillbar, .b_vidAns [class*="rfCar"], .b_vidAns .mm_rel, .b_vidAns .mm_rel_container,
.ins_exp.rsq, #rsq, .rsqi, .irsc, [role="group"][aria-label="Related searches"], li:has(> .irsc),
#b_results > li:has(.b_rs),
#b_results > li:has(.richrswrapper),
#b_context > li:has(.b_rs),
#b_context > li:has(.richrswrapper),
#b_topw:has(*)::after {
  display: none !important;
}
.nb-hide-expand,
.b_acf_expansion_gradient_overlay {
  display: none !important;
}
div.cht_txt_obs, .cht_txt_obs {
  max-height: none !important;
  overflow: visible !important;
}

/* Never let sidebar or Related Searches stick/float during scroll */
#b_context, #b_context > li, #b_context > li.b_ans, #b_content > aside {
  position: static !important;
  top: auto !important;
}

/* Eliminate pseudo-element brown/grey fade overlays stamped by scrubHaze */
.nb-no-pseudo-bg::before,
.nb-no-pseudo-bg::after {
  background: transparent !important;
  background-image: none !important;
}

/* Kill Bing's warm brown/mud-grey inline boxes (.tptt, .b_cards, .rc_vlCard, .wr_fav, .cr) */
html.nanami-bing-dark .tptt,
html.nanami-bing-dark .b_tpcn .tptt,
html.nanami-bing-dark .b_attribution {
  background: transparent !important;
  background-color: transparent !important;
}
html.nanami-bing-dark .wr_fav {
  background: var(--nb-surface-2) !important;
  border-radius: 50% !important;
}
html.nanami-bing-dark .b_cards,
html.nanami-bing-dark .rc_vlCard,
html.nanami-bing-dark .rc_vlCardNm,
html.nanami-bing-dark .b_acf_card.b_acf_bckgnd,
html.nanami-bing-dark .b_slideexp .slide,
html.nanami-bing-dark .b_slideexp .b_cards,
html.nanami-bing-dark .b_slideexp .cr {
  background: var(--nb-surface-2) !important;
  border: 1px solid var(--nb-border) !important;
}
html.nanami-bing-dark #b_results > li,
html.nanami-bing-dark #b_context > li,
html.nanami-bing-dark #b_topw,
html.nanami-bing-dark #b_pole {
  color: #e8ecf4;
}
html.nanami-bing-dark #b_results .b_algo h2 a,
html.nanami-bing-dark #b_results li.b_ans h2 a,
html.nanami-bing-dark #b_results .b_title a {
  color: #7ab3ff !important;
}
html.nanami-bing-dark #b_results .b_algo h2 a:visited,
html.nanami-bing-dark #b_results li.b_ans h2 a:visited {
  color: #b794f4 !important;
}
html.nanami-bing-dark #b_results .b_caption,
html.nanami-bing-dark #b_results .b_caption p,
html.nanami-bing-dark #b_results .b_entityTitle,
html.nanami-bing-dark #b_context .b_entityTitle {
  color: #e8ecf4;
}
html.nanami-bing-dark #b_results .b_attribution,
html.nanami-bing-dark #b_results cite,
html.nanami-bing-dark #b_results .b_factrow,
html.nanami-bing-dark #b_results .b_secondaryText,
html.nanami-bing-dark #b_results .b_demoteText,
html.nanami-bing-dark #b_context .b_entitySubTitle {
  color: #9aa4b8;
}

/* Fix video hover preview overlap inside All ("Videos of ...") without tinting thumbnails */
#b_results .b_vidAns .mc_vtvc_th {
  overflow: hidden !important;
  border-radius: 10px !important;
  flex-shrink: 0 !important;
  transform: none !important;
}
#b_results .b_vidAns .mc_vtvc_th:hover,
#b_results .b_vidAns .mc_vtvc:hover .mc_vtvc_th {
  transform: none !important;
}
#b_results .b_vidAns .mc_vtvc_htc,
#b_results .b_vidAns .mc_vtvc_htb {
  transform: none !important;
  max-width: 100% !important;
  left: 0 !important;
  top: 0 !important;
}

/* Centered All / Web Search Canvas */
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
html.nb-mode-web #b_content:has(#b_mcw) > main { display: block !important; width: 100% !important; min-width: 0 !important; margin: 0 !important; padding: 0 !important; }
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
html.nb-mode-web.nanami-has-kg #b_mcw #b_context { flex: 0 0 360px !important; width: 360px !important; max-width: 360px !important; }
)CSS";

    css += LR"CSS(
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
  overflow-x: clip !important;
  overflow-y: visible !important;
  transition: border-color 0.16s ease, background 0.16s ease, transform 0.18s cubic-bezier(0.22, 1, 0.36, 1) !important;
  animation: nb-card-in 0.24s cubic-bezier(0.22, 1, 0.36, 1) both !important;
}
html.nb-mode-web #b_results > li.b_algo:hover {
  border-color: var(--nb-border-hover) !important;
  background: var(--nb-surface-hover) !important;
  transform: translateY(-1.5px) !important;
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
#b_context .b_ans {
  width: 100% !important;
  min-width: 0 !important;
  max-width: 100% !important;
  box-sizing: border-box !important;
}
html.nb-mode-web #b_results > li *:not(svg):not(path):not(circle):not(rect):not(line):not(polygon):not(button):not([role="button"]),
html.nb-mode-web #b_context > li *:not(svg):not(path):not(circle):not(rect):not(line):not(polygon):not(button):not([role="button"]) {
  max-width: 100% !important;
}
html.nb-mode-web #b_results > li p, html.nb-mode-web #b_results > li span, html.nb-mode-web #b_results > li a, html.nb-mode-web #b_results > li div,
html.nb-mode-web #b_context > li p, html.nb-mode-web #b_context > li span, html.nb-mode-web #b_context > li a, html.nb-mode-web #b_context > li div {
  overflow-wrap: anywhere !important;
}
html.nb-mode-web #b_results img, html.nb-mode-web #b_context img { max-width: 100% !important; height: auto !important; }
#b_results .b_vlist2col, #b_results .b_deepdesk {
  display: grid !important;
  grid-template-columns: repeat(auto-fit, minmax(210px, 1fr)) !important;
  gap: 10px 18px !important;
}
#b_results .b_vlist2col > ul { width: 100% !important; margin: 0 !important; padding: 0 !important; }

/* Optimized Bing Images UI (both classic /images/search and vNext /images/vnext/search) */
/* Let Bing's full-width masonry measure cleanly with zero right-edge clipping */
html.nb-mode-images #b_content,
html.nb-mode-images #mmComponent_images_2,
html.nb-mode-images .dgControl,
html.nb-mode-images main {
  width: 100% !important;
  max-width: 100% !important;
  min-width: 0 !important;
  margin-left: 0 !important;
  margin-right: 0 !important;
  background: var(--nb-bg) !important;
  box-sizing: border-box !important;
}
html.nb-mode-images #b_content {
  padding: 10px 20px 36px !important;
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
  max-width: 100% !important;
  min-width: 0 !important;
  margin-left: 0 !important;
  margin-right: 0 !important;
  background: var(--nb-bg) !important;
  box-sizing: border-box !important;
}
html.nb-mode-videos #b_content {
  padding: 12px 24px 36px !important;
}
html.nb-mode-videos #vm_c { padding: 0 !important; }
html.nb-mode-videos .mc_vtvc,
html.nb-mode-videos .dg_u .mc_vtvc {
  background: var(--nb-surface) !important;
  border: 1px solid var(--nb-border) !important;
  border-radius: 14px !important;
  overflow: hidden !important;
  transition: border-color 0.15s ease !important;
}
html.nb-mode-videos .mc_vtvc_meta,
html.nb-mode-videos .mc_vtvc_meta_block {
  background: transparent !important;
}
html.nb-mode-videos .mc_vtvc:hover { border-color: var(--nb-border-hover) !important; }
html.nb-mode-videos .ftrH,
html.nb-mode-videos #mm_v_fb,
html.nb-mode-videos .vr_ftr {
  background: transparent !important;
  max-width: 100% !important;
  overflow-x: auto !important;
  scrollbar-width: none !important;
}
html.nb-mode-videos .dg_u,
html.nb-mode-videos .mmgrid { max-width: 100% !important; box-sizing: border-box !important; }

#b_footer, footer.b_footer {
  position: static !important;
  float: none !important;
  clear: both !important;
  width: 100% !important;
  max-width: 980px !important;
  margin: 18px auto 0 !important;
  box-sizing: border-box !important;
  background: transparent !important;
  border-top: 1px solid var(--nb-border) !important;
  padding: 16px 24px 28px !important;
  opacity: 0.72 !important;
}
#b_footerItems {
  display: flex !important;
  justify-content: center !important;
  align-items: center !important;
  height: auto !important;
  line-height: 1.4 !important;
  padding: 0 !important;
}
#b_footerItems ul {
  display: flex !important;
  flex-wrap: wrap !important;
  justify-content: center !important;
  gap: 20px !important;
  margin: 0 !important;
  padding: 0 !important;
  list-style: none !important;
}
#b_footerItems li, #b_footerItems span {
  float: none !important;
  display: inline-flex !important;
  margin: 0 !important;
}
#b_footerItems a { margin: 0 !important; }

/* Responsive Medium / Half-Screen */
@media (max-width: 1020px) {
  .nb-inner { padding: 10px 14px 0 !important; }
  .nb-top-row { grid-template-columns: auto minmax(0, 1fr) auto !important; }
  html.nb-mode-web #b_content:not(:has(#b_mcw)),
  html.nb-mode-web #b_mcw {
    flex-direction: column !important;
    flex-wrap: nowrap !important;
    gap: 14px !important;
  }
  html.nb-mode-web #b_content:not(:has(#b_mcw)),
  html.nb-mode-web #b_content:has(#b_mcw),
  html.nb-mode-images #b_content,
  html.nb-mode-images main,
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
  .nb-top-row { grid-template-columns: minmax(0, 1fr) auto !important; gap: 8px !important; }
  .nb-brand { display: none !important; }
  .nb-hint-pill { height: 42px !important; padding: 4px 12px !important; }
  .nb-query-txt { font-size: 12.5px !important; }
  .nb-hint-sub { font-size: 10px !important; }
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
  const isImages = path.startsWith('/images/search') || path.startsWith('/images/vnext/search') || (path.startsWith('/images/') && location.search.includes('q='));
  const isVideos = path.startsWith('/videos/search') || (path === '/videos' && location.search.includes('q='));
  if (!isWeb && !isImages && !isVideos) return;
  const isIframe = (() => { try { return window.self !== window.top; } catch { return true; } })();
  if (isIframe) {
    window.__nanamiBetterBing = true;
    const stripIframeSuggestions = () => {
      const rootEl = document.documentElement;
      if (!rootEl) return;
      if (!document.getElementById('nanami-bing-iframe-style')) {
        const st = document.createElement('style');
        st.id = 'nanami-bing-iframe-style';
        st.textContent = '.ins_exp.rsq,#rsq,.rsqi,.irsc,[role="group"][aria-label="Related searches"],li:has(>.irsc),.b_rs,.richrswrapper,.rsExplr,.b_pasf,.pasf_cnt,.rslist_head,.rslist,#nanami-bing-bar,#nanami-bing-veil{display:none!important;}';
        (document.head || rootEl).appendChild(st);
      }
      document.querySelectorAll('.irsc').forEach((el) => {
        const li = el.closest('li');
        if (li) li.style.setProperty('display', 'none', 'important');
      });
    };
    stripIframeSuggestions();
    document.addEventListener('DOMContentLoaded', () => {
      stripIframeSuggestions();
      if (document.body) {
        let ifTimer = 0;
        new MutationObserver(() => {
          if (ifTimer) return;
          ifTimer = setTimeout(() => { ifTimer = 0; stripIframeSuggestions(); }, 180);
        }).observe(document.body, { childList: true, subtree: true });
      }
    }, { once: true });
    return;
  }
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

  const hasSearchBody = () => !!(
    document.getElementById('b_content') ||
    document.getElementById('vm_c') ||
    document.getElementById('mmComponent_images_2') ||
    document.querySelector('#b_results, .dgControl')
  );

  const isChallengePage = () => !!(
    document.querySelector('.captcha, .cf-turnstile, .cf-turnstile-wrapper, #turnstile-widget, iframe[src*="challenges.cloudflare.com"], iframe[src*="/turing/"]') ||
    (!hasSearchBody() && /please solve the challenge|one last step|complete the verification/i.test((document.body && document.body.innerText) || ''))
  );

  const teardownForChallenge = () => {
    const root = document.documentElement;
    if (root) {
      root.classList.add('nb-has-challenge');
      root.classList.remove('nb-ready');
    }
    document.querySelectorAll('#b_header, #mHeader, header:not(#nanami-bing-bar)').forEach((hdr) => {
      try { hdr.inert = false; hdr.removeAttribute('aria-hidden'); } catch {}
    });
    document.querySelectorAll('#sb_form_q, #miniheader_searchbox, #b_header input, #b_header textarea, #mHeader input, #mHeader textarea').forEach((ni) => {
      try { ni.disabled = false; ni.readOnly = false; ni.removeAttribute('tabindex'); ni.removeAttribute('aria-hidden'); } catch {}
    });
    try { document.getElementById('nanami-bing-bar')?.remove(); } catch {}
    try { document.getElementById('nanami-better-bing-style')?.remove(); } catch {}
    try { document.getElementById('nanami-bing-veil')?.remove(); } catch {}
    window.__nanamiVeilDone = true;
  };

  const ensureStyleAndVeil = () => {
    const root = document.documentElement;
    if (!root) return false;
    if (isChallengePage()) { teardownForChallenge(); return true; }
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

  /* Remove Related Searches & People also search for blocks everywhere (sidebar, bottom, and inside algo cards) */
  const hideRelatedSearches = () => {
    document.querySelectorAll('#b_results > li, #b_context > li').forEach((li) => {
      if (li.classList.contains('nb-hide-rs')) return;
      if (li.querySelector('.b_rs, .br-card, .richrswrapper, .rsExplr, .b_pasf, .pasf_cnt')) {
        li.classList.add('nb-hide-rs');
        return;
      }
      const h = li.querySelector('h2, h3, .b_title, .br-title');
      if (h && /^(?:related searches|people also search for)\b/i.test((h.textContent || '').trim())) {
        li.classList.add('nb-hide-rs');
      }
    });
    document.querySelectorAll('#b_results > li.b_algo').forEach((li) => {
      li.querySelectorAll('h2, h3, h4, div, span').forEach((el) => {
        if (el.closest('.nb-hide-rs')) return;
        const txt = (el.textContent || '').trim();
        if (!/^(?:people also search for|related searches)$/i.test(txt)) return;
        let box = el;
        while (box.parentElement && box.parentElement !== li) {
          const p = box.parentElement;
          if (p.querySelector('.b_tpcn') || p.querySelector('h2 a[href]')) break;
          box = p;
        }
        if (box !== li && !box.querySelector('.b_tpcn') && !box.querySelector('h2 a[href]')) {
          box.classList.add('nb-hide-rs');
        } else {
          el.classList.add('nb-hide-rs');
        }
      });
    });
    // Hide Microsoft Edge & Copilot promotional cards ("Promoted by Microsoft", etc.) without touching organic .b_algo results
    document.querySelectorAll('#b_results > li, #b_context > li, #b_pole > div, #b_topw > div').forEach(el => {
      if (el.classList.contains('nb-hide-rs') || el.classList.contains('b_algo')) return;
      const t = (el.textContent || '').replace(/\s+/g, ' ').trim();
      if (!t || t.length > 900) return;
      if (/promoted\s+by\s+microsoft/i.test(t) ||
          /without\s+switching\s+browsers/i.test(t) ||
          /(?:try|switch\s+to|get|download)\s+microsoft\s+edge\b/i.test(t) ||
          /(?:try|switch\s+to|meet|chat\s+with)\s+(?:microsoft\s+)?copilot\b/i.test(t)) {
        el.classList.add('nb-hide-rs');
      }
    });
  };

  const syncKg = () => {
    const root = document.documentElement;
    if (!isWeb || !root) return;
    hideRelatedSearches();
    const side = document.getElementById('b_context');
    let hasKg = false;
    if (side) {
      const visibleItems = [...side.querySelectorAll(':scope > li')].filter(li => {
        if (li.classList.contains('nb-hide-rs')) return false;
        if (li.classList.contains('b_ad') || li.classList.contains('b_adTop')) return false;
        const txt = (li.textContent || '').trim();
        return txt.length > 45;
      });
      hasKg = visibleItems.length > 0;
    }
    root.classList.toggle('nanami-has-kg', hasKg);
  };

)JS";
    js += LR"JS(
  const getUrlQuery = () => {
    try { return (new URLSearchParams(location.search).get('q') || '').trim(); } catch { return ''; }
  };
  const getCurrentQuery = () => {
    const urlQ = getUrlQuery();
    if (urlQ) return urlQ;
    const nativeInput = document.getElementById('sb_form_q') || document.querySelector('#b_header input[name="q"], #b_header textarea[name="q"]');
    if (nativeInput && typeof nativeInput.value === 'string' && nativeInput.value.trim()) {
      return nativeInput.value.trim();
    }
    return '';
  };
  const isOverlayElVisible = (el) => {
    if (!el) return false;
    const cs = getComputedStyle(el);
    if (cs.display === 'none' || cs.visibility === 'hidden' || cs.opacity === '0') return false;
    const r = el.getBoundingClientRect();
    return r.width > 50 && r.height > 50;
  };
  const syncImageViewerState = () => {
    if (!document.documentElement) return;
    let detailView = false;
    try {
      const sp = new URLSearchParams(location.search);
      detailView = sp.get('view') === 'detailV2' || sp.get('mode') === 'overlay';
    } catch {}
    const ov = document.getElementById('OverlayIFrame') || document.querySelector('iframe.insightsOverlay, iframe[src*="view=detailV2"]');
    const mask = document.getElementById('OverlayMask');
    [ov, mask].forEach((el) => {
      if (el && !el.dataset.nbWatched) {
        el.dataset.nbWatched = '1';
        try {
          new MutationObserver(() => syncImageViewerState()).observe(el, { attributes: true, attributeFilter: ['style', 'class', 'hidden'] });
        } catch {}
      }
    });
    const dlg = document.querySelector('.overlay_container, .ins_overlay, .b_img_viewer, [aria-modal="true"]');
    const hasOverlay = detailView || isOverlayElVisible(ov) || isOverlayElVisible(mask) || isOverlayElVisible(dlg) || document.documentElement.classList.contains('img_viewer_open');
    document.documentElement.classList.toggle('nb-img-viewer-open', hasOverlay);
  };
  const unlockNativeHeaderOnChallenge = () => {
    document.querySelectorAll('#b_header, #mHeader, header:not(#nanami-bing-bar)').forEach((hdr) => {
      try { hdr.inert = false; hdr.removeAttribute('aria-hidden'); } catch {}
    });
    document.querySelectorAll('#sb_form_q, #miniheader_searchbox, #b_header input, #b_header textarea, #mHeader input, #mHeader textarea').forEach((ni) => {
      try { ni.disabled = false; ni.readOnly = false; ni.removeAttribute('tabindex'); ni.removeAttribute('aria-hidden'); } catch {}
    });
  };
  const lockNativeSearchInput = () => {
    if (isChallengePage()) { unlockNativeHeaderOnChallenge(); return; }
    document.querySelectorAll('#b_header, #mHeader, header:not(#nanami-bing-bar)').forEach((hdr) => {
      if (hdr.id === 'nanami-bing-bar') return;
      if (hdr.querySelector('.captcha, .cf-turnstile, .cf-turnstile-wrapper, #turnstile-widget')) return;
      try {
        if (!hdr.inert) hdr.inert = true;
        hdr.setAttribute('aria-hidden', 'true');
      } catch {}
    });
    const urlQ = getUrlQuery();
    document.querySelectorAll('#sb_form_q, #miniheader_searchbox, #b_header input, #b_header textarea, #mHeader input, #mHeader textarea').forEach((ni) => {
      if (ni.dataset && ni.dataset.nbAllowSubmit === '1') return;
      try {
        ni.disabled = true;
        ni.readOnly = true;
        ni.tabIndex = -1;
        ni.setAttribute('aria-hidden', 'true');
        if (urlQ && ni.value !== urlQ) ni.value = urlQ;
        if (document.activeElement === ni) ni.blur();
      } catch {}
    });
    if (!window.__nbInputLockBound) {
      window.__nbInputLockBound = true;
      document.addEventListener('focusin', (e) => {
        if (isChallengePage()) return;
        const t = e.target;
        if (!t || t.nodeType !== 1) return;
        if (t.dataset && t.dataset.nbAllowSubmit === '1') return;
        if (t.matches('#sb_form_q, #miniheader_searchbox') || t.closest('#b_header, #mHeader, header:not(#nanami-bing-bar)')) {
          try { t.blur(); } catch {}
        }
      }, true);
    }
  };
  const cleanExtraSuggestions = () => {
    document.querySelectorAll('.copans_sc_feedback_row, .copans_bottom_sec, .copans_sc, .copans_bot_acts, .copans_sc .sc_items, #rfPane, #rfPaneIn, #rfPaneGroup, #rfCarousel, .mm_rel, .mm_rel_container, .vrp_rs_acf, .vrp_ts_acf, span.relatedGroup, div.relatedGroup, a.suggestion-item, [aria-label="Suggested searches"], .rslist_head, .rslist, [class*="rslist"], .b_rs, .br-card, .richrswrapper, .rsExplr, .b_pasf, .pasf_cnt, [class*="b_pasf"], .ins_exp.rsq, #rsq, .rsqi, .irsc, .carousel:has(a.suggestion-item), .carousel-controls:has(a.suggestion-item), .b_slideexp:has(a.suggestion-item)').forEach((el) => el.classList.add('nb-hide-rs'));
    document.querySelectorAll('.irsc').forEach((el) => {
      const li = el.closest('li');
      if (li) li.classList.add('nb-hide-rs');
    });
    document.querySelectorAll('#b_results > li, #b_context > li').forEach((li) => {
      li.querySelectorAll('h2, h3, h4, div, span, p').forEach((el) => {
        if (el.closest('.nb-hide-rs')) return;
        const txt = (el.textContent || '').replace(/\s+/g, ' ').trim();
        if (!/^(?:people also search for|related searches)(?:\s*[×x])?$/i.test(txt)) return;
        let box = el;
        while (box.parentElement && box.parentElement !== li) {
          const p = box.parentElement;
          if (p.querySelector('.b_tpcn, h2 a[href], .mc_vtvc')) break;
          box = p;
        }
        if (box !== li && !box.querySelector('.b_tpcn, h2 a[href], .mc_vtvc')) box.classList.add('nb-hide-rs');
        else el.classList.add('nb-hide-rs');
      });
    });
    if (typeof autoExpandShowMore === 'function') autoExpandShowMore();
  };

  const submitRealBingSearch = (rawQuery) => {
    const q = (rawQuery || '').trim();
    if (!q) return;
    const form = document.getElementById('sb_form');
    const nativeInput = document.getElementById('sb_form_q');
    if (form && nativeInput && isWeb) {
      try {
        nativeInput.dataset.nbAllowSubmit = '1';
        nativeInput.disabled = false;
        nativeInput.readOnly = false;
        nativeInput.value = q;
        nativeInput.dispatchEvent(new Event('input', { bubbles: true }));
        form.submit();
        return;
      } catch {}
    }
    const base = isImages ? '/images/search' : (isVideos ? '/videos/search' : '/search');
    location.href = 'https://www.bing.com' + base + '?q=' + encodeURIComponent(q) + '&form=QBLH';
  };

  /* Eliminate Bing's warm brown boxes, dark-grey gradients, and pseudo-element hazes everywhere */
  const isOwnPalette = (r, g, b) =>
    (r === 13 && g === 14 && b === 18) ||
    (r === 21 && g === 23 && b === 31) ||
    (r === 28 && g === 31 && b === 42) ||
    (r === 26 && g === 29 && b === 40);

  const isWarmBingBrownOrMud = (r, g, b) => {
    if (isOwnPalette(r, g, b)) return false;
    return r >= 15 && r <= 78 && g >= 14 && g <= 76 && b >= 14 && b <= 76 &&
           Math.abs(r - g) <= 12 && Math.abs(g - b) <= 12 && (b - r) <= 6;
  };

  const parseHexOrRgb = (val) => {
    const s = (val || '').trim();
    const hm = s.match(/^#([0-9a-f]{6})$/i);
    if (hm) {
      return [parseInt(hm[1].slice(0, 2), 16), parseInt(hm[1].slice(2, 4), 16), parseInt(hm[1].slice(4, 6), 16)];
    }
    const rm = s.match(/^rgba?\(\s*(\d+),\s*(\d+),\s*(\d+)/);
    if (rm) return [+rm[1], +rm[2], +rm[3]];
    return null;
  };

  const rewriteVarsOnEl = (el) => {
    if (!el) return;
    const cs = getComputedStyle(el);
    for (let i = 0; i < cs.length; i++) {
      const name = cs[i];
      if (!name.startsWith('--') || name.startsWith('--nb-')) continue;
      const rgb = parseHexOrRgb(cs.getPropertyValue(name));
      if (!rgb) continue;
      const [r, g, b] = rgb;
      if (!isWarmBingBrownOrMud(r, g, b)) continue;
      const repl = r <= 32 ? '#0d0e12' : (r <= 46 ? '#15171f' : '#1c1f2a');
      el.style.setProperty(name, repl, 'important');
    }
  };

)JS";
    js += LR"JS(
  /* Auto-expand AI Overview & inline "Show more" / "See more" blocks and hide Show more/less controls safely */
  const autoExpandShowMore = () => {
    const moreRe = /^(?:show|see|read|view)\s+more(?:\s+(?:definitions|text|content|details))?[\s\u25B2\u25B4\u25BC\u25BE\u203A\u2026›>▾⌄↓↑▴⌃.]*$/i;
    const lessRe = /^(?:show|see|read|view)\s+less(?:\s+(?:definitions|text|content|details))?[\s\u25B2\u25B4\u25BC\u25BE\u203A\u2026›>▾⌄↓↑▴⌃.]*$/i;
    const isPureButtonWrap = (el) => {
      if (!el) return false;
      if (el.querySelector('p, article, table, ul, ol, h1, h2, h3, h4, iframe, video, .cht_txt_obs, #b_wpt_container')) return false;
      const imgs = el.querySelectorAll('img');
      for (let i = 0; i < imgs.length; i++) {
        const im = imgs[i];
        const r = im.getBoundingClientRect ? im.getBoundingClientRect() : { width: 0, height: 0 };
        if (Math.max(im.naturalWidth || 0, r.width || 0, r.height || 0) > 40) return false;
      }
      const t = (el.textContent || '').replace(/\s+/g, ' ').trim();
      return t.length <= 36;
    };
    const hideCtl = (node) => {
      if (!isPureButtonWrap(node)) return;
      const rn = node.getRootNode ? node.getRootNode() : null;
      const sh = rn && rn.host ? rn.host : null;
      const climbFrom = (sh && sh.matches && sh.matches('acf-button-standard, acf-button') && isPureButtonWrap(sh)) ? sh : node;
      let target = climbFrom;
      for (const sel of ['acf-button-standard', 'acf-button-standard.commoncontrols-compact-expansion-button', '.dict-definition-expand-footer', '.b_acf_expansion_control', '.b_acf_answer_expansion_control']) {
        const c = climbFrom.closest(sel);
        if (c && isPureButtonWrap(c)) target = c;
      }
      target.classList.add('nb-hide-expand');
      try { if (target.style && target.style.setProperty) target.style.setProperty('display', 'none', 'important'); } catch {}
      if (node !== target) {
        node.classList.add('nb-hide-expand');
        try { if (node.style && node.style.setProperty) node.style.setProperty('display', 'none', 'important'); } catch {}
      }
    };
    const isExpandedNow = (el) => {
      const t = (el.textContent || '').replace(/\s+/g, ' ').trim();
      const l = (el.getAttribute('aria-label') || el.getAttribute('title') || '').replace(/\s+/g, ' ').trim();
      if (el.getAttribute('aria-expanded') === 'true' || lessRe.test(t) || lessRe.test(l)) return true;
      if (el.closest('[data-expanded="true"], .b_expanded, .expanded')) return true;
      if (!el.closest('.b_acf_answer_expansion_control, [data-compactexpansionid]')) {
        const cht = el.closest('#ca_main, .answer_container, .cht_root, .cht_txt_cont')?.querySelector('.cht_txt_obs');
        if (cht && cht.scrollHeight <= cht.clientHeight + 4 && cht.clientHeight > 60) return true;
      }
      return false;
    };
    const firePointerClick = (target) => {
      if (!target) return;
      const r = target.getBoundingClientRect ? target.getBoundingClientRect() : { left: 0, top: 0, width: 0, height: 0 };
      const cx = Math.round((r.left || 0) + (r.width || 0) / 2);
      const cy = Math.round((r.top || 0) + (r.height || 0) / 2);
      const evOpts = { bubbles: true, cancelable: true, composed: true, clientX: cx, clientY: cy, button: 0 };
      try {
        if (typeof PointerEvent === 'function' && target.dispatchEvent) {
          target.dispatchEvent(new PointerEvent('pointerdown', Object.assign({ pointerId: 1, isPrimary: true, pointerType: 'mouse' }, evOpts)));
        }
      } catch {}
      try { if (typeof MouseEvent === 'function' && target.dispatchEvent) target.dispatchEvent(new MouseEvent('mousedown', evOpts)); } catch {}
      try {
        if (typeof PointerEvent === 'function' && target.dispatchEvent) {
          target.dispatchEvent(new PointerEvent('pointerup', Object.assign({ pointerId: 1, isPrimary: true, pointerType: 'mouse' }, evOpts)));
        }
      } catch {}
      try { if (typeof MouseEvent === 'function' && target.dispatchEvent) target.dispatchEvent(new MouseEvent('mouseup', evOpts)); } catch {}
      try { target.click(); } catch {}
    };
    const CAND_SEL = 'button, [role="button"], a, [aria-expanded], [tabindex], [class*="see_more" i], [class*="show_more" i], [class*="seemore" i], [class*="showmore" i], [class*="expand" i], acf-button-standard';
    const collectCandidates = () => {
      const out = [];
      const seen = new Set();
      const addCand = (node) => {
        if (node && node.nodeType === 1 && !seen.has(node)) {
          seen.add(node);
          out.push(node);
        }
      };
      const rawRoots = [...document.querySelectorAll('#b_content, #b_topw, #b_pole, #b_results, #b_context, main')];
      const roots = rawRoots.filter((r) => !rawRoots.some((other) => other !== r && other.contains && other.contains(r)));
      if (!roots.length && document.body) roots.push(document.body);
      if (!roots.length) {
        document.querySelectorAll(CAND_SEL).forEach(addCand);
        return out;
      }
      const scanRoot = (rootNode) => {
        if (!rootNode || !rootNode.querySelectorAll) return;
        try { rootNode.querySelectorAll(CAND_SEL).forEach(addCand); } catch {}
        if (typeof document.createTreeWalker === 'function' && typeof NodeFilter !== 'undefined') {
          try {
            const tw = document.createTreeWalker(rootNode, NodeFilter.SHOW_TEXT, null);
            let tn;
            while ((tn = tw.nextNode())) {
              const tv = (tn.nodeValue || '').replace(/\s+/g, ' ').trim();
              if (tv.length < 7 || tv.length > 36) continue;
              if (!moreRe.test(tv) && !lessRe.test(tv)) continue;
              const par = tn.parentElement;
              if (!par || par.closest('script, style, p, h1, h2, h3, h4, h5, h6, cite, code, pre, textarea, input')) continue;
              const pref = par.closest('button, a, [role="button"], [aria-expanded], acf-button-standard');
              if (pref && isPureButtonWrap(pref)) {
                addCand(pref);
              } else {
                let best = par;
                let cur = par.parentElement;
                while (cur && cur !== rootNode) {
                  const r = cur.getBoundingClientRect ? cur.getBoundingClientRect() : { height: 0 };
                  if ((r.height || 0) > 76 || (cur.children && cur.children.length > 4) || !isPureButtonWrap(cur)) break;
                  best = cur;
                  cur = cur.parentElement;
                }
                addCand(best);
              }
            }
          } catch {}
        }
        const stack = [rootNode];
        let visited = 0;
        while (stack.length && visited < 4500) {
          const cur = stack.pop();
          if (!cur) continue;
          visited++;
          if (cur.shadowRoot) scanRoot(cur.shadowRoot);
          const ch = cur.children;
          if (ch && ch.length) {
            for (let i = ch.length - 1; i >= 0; i--) stack.push(ch[i]);
          }
        }
      };
      roots.forEach(scanRoot);
      return out;
    };
    const scope = collectCandidates();
    const now = Date.now();
    scope.forEach((el) => {
      if (el.closest('#nanami-bing-bar, [aria-modal="true"], [role="dialog"], .b_pag, .b_ac_overlay, .acf-accordion-item, .nb-hide-expand, .nb-hide-rs')) return;
      if (el.tagName !== 'BUTTON' && el.closest('button')) return;
      if (el.tagName === 'A') {
        const href = (el.getAttribute('href') || '').trim();
        if (href && !href.startsWith('#') && !/^javascript:/i.test(href)) return;
      }
      const txt = (el.textContent || '').replace(/\s+/g, ' ').trim();
      const lbl = (el.getAttribute('aria-label') || el.getAttribute('title') || '').replace(/\s+/g, ' ').trim();
      const isMore = moreRe.test(txt) || moreRe.test(lbl);
      const isLess = lessRe.test(txt) || lessRe.test(lbl);
      const isDedicated = el.matches('button.dict-definition-expand-btn, button.dict-definition-see-more, .b_acf_answer_expansion_control button.acf-button-standard__btn, .b_acf_expansion_control button.acf-button-standard__btn, [data-compactexpansionid] button.acf-button-standard__btn');
      if (!isMore && !isLess && !isDedicated) return;
      const innerBtn = [...el.querySelectorAll('button, [role="button"]')].find((b) => {
        const bt = (b.textContent || '').replace(/\s+/g, ' ').trim();
        return moreRe.test(bt) || lessRe.test(bt);
      });
      if (innerBtn) return;
      const isSemantic =
        el.tagName === 'BUTTON' ||
        el.tagName === 'A' ||
        el.matches('[role="button"], [aria-expanded], [tabindex]') ||
        isDedicated;
      if (!isSemantic) {
        const hasInteractiveHint =
          typeof el.onclick === 'function' ||
          /more|less|expand|collaps|toggle|btn/i.test(String(el.className || '')) ||
          (typeof getComputedStyle === 'function' && getComputedStyle(el).cursor === 'pointer');
        if (!hasInteractiveHint) return;
      }
      if (el.dataset.nbExpDone === '1') {
        hideCtl(el);
        return;
      }
      if (isLess || isExpandedNow(el)) {
        el.dataset.nbExpDone = '1';
        hideCtl(el);
        return;
      }
      if (isMore || isDedicated) {
        if (typeof document.readyState === 'string' && document.readyState === 'loading') return;
        const lastTry = +(el.dataset.nbLastTry || 0);
        if (now - lastTry < 420) return;
        const pageReady = (typeof document.readyState === 'undefined') || document.readyState === 'complete';
        const shadowHost = (el.getRootNode && el.getRootNode().host) || null;
        const acfHost = el.closest('acf-button-standard, acf-button') ||
          (shadowHost && shadowHost.matches && shadowHost.matches('acf-button-standard, acf-button') ? shadowHost : null);
        const acfReady = !acfHost || !acfHost.hasAttribute || acfHost.hasAttribute('data-is-ready');
        const hostOrEl = shadowHost || el;
        const card = (hostOrEl.closest && hostOrEl.closest('li, .answer_container, #ca_main, .b_dictans, .b_ans, .b_top, #b_topw, #b_wpt_container')) || hostOrEl.parentElement;
        const prevH = card && card.getBoundingClientRect ? Math.round(card.getBoundingClientRect().height) : 0;
        if (!pageReady || !acfReady) {
          const preTries = +(el.dataset.nbExpPreTries || 0);
          if (preTries >= 2) return;
          el.dataset.nbExpPreTries = String(preTries + 1);
          el.dataset.nbLastTry = String(now);
          try { el.click(); } catch {}
        } else {
          const tries = +(el.dataset.nbExpTries || 0);
          if (tries >= 6) return;
          const attempt = tries + 1;
          el.dataset.nbExpTries = String(attempt);
          el.dataset.nbLastTry = String(now);
          if (attempt <= 2) {
            try { el.click(); } catch {}
          } else if (attempt <= 4) {
            firePointerClick(el);
          } else {
            firePointerClick(el);
            const wrap = (hostOrEl.closest && hostOrEl.closest('acf-button-standard, [role="button"], .b_acf_expansion_control, .b_acf_answer_expansion_control, [data-compactexpansionid]')) || shadowHost;
            if (wrap && wrap !== el && isPureButtonWrap(wrap)) firePointerClick(wrap);
          }
        }
        setTimeout(() => {
          const curH = card && card.getBoundingClientRect ? Math.round(card.getBoundingClientRect().height) : 0;
          const grew = prevH > 40 && curH > prevH + 20 && el.getAttribute('aria-expanded') !== 'false';
          if (!el.isConnected || isExpandedNow(el) || grew) {
            el.dataset.nbExpDone = '1';
            hideCtl(el);
          }
        }, 220);
      }
    });
  };
)JS";
    js += LR"JS(
  /* Rewrite ALL of Bing's dynamic warm-brown/mud-charcoal Fluent CSS variables across root & AI widgets */
  const rewriteBrownVars = () => {
    const root = document.documentElement;
    if (!root || !root.classList.contains('nanami-bing-dark')) return;
    rewriteVarsOnEl(root);
    rewriteVarsOnEl(document.body);
    document.querySelectorAll('#b_topw, #b_topw > *, #b_pole, #b_pole > *, #b_results > li, #b_results > li > div, #b_context > li').forEach(rewriteVarsOnEl);
  };

  const hasWarmGradient = (bgi) => {
    if (!bgi || !bgi.includes('gradient')) return false;
    const rgbRe = /rgba?\(\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)/gi;
    let m;
    while ((m = rgbRe.exec(bgi)) !== null) {
      const r = +m[1], g = +m[2], b = +m[3];
      if (r >= 15 && r <= 79 && Math.abs(r - g) <= 14 && Math.abs(g - b) <= 14 && r >= b) return true;
    }
    return false;
  };

  const colorLum = (c) => {
    const m = (c || '').match(/^rgba?\(\s*(\d+),\s*(\d+),\s*(\d+)(?:,\s*([0-9.]+))?\s*\)$/);
    if (!m) return null;
    const a = m[4] === undefined ? 1 : +m[4];
    if (a < 0.35) return null;
    return { lum: 0.2126 * (+m[1]) + 0.7152 * (+m[2]) + 0.0722 * (+m[3]), a };
  };

  const effectiveBgLum = (el) => {
    let cur = el;
    for (let i = 0; i < 8 && cur && cur.nodeType === 1; i++, cur = cur.parentElement) {
      const info = colorLum(getComputedStyle(cur).backgroundColor);
      if (info && info.a >= 0.45) return info.lum;
    }
    return 14;
  };

  const fixDarkTextContrast = (el, cs) => {
    if (!el || (el.dataset && el.dataset.nbTxtFixed === '1')) return;
    const tInfo = colorLum(cs.color);
    if (!tInfo) return;
    const isLink = el.tagName === 'A' || !!el.closest('a');
    const thresh = isLink ? 120 : 95;
    if (tInfo.lum >= thresh) {
      if (el.dataset) el.dataset.nbTxtFixed = '1';
      return;
    }
    const bgLum = effectiveBgLum(el);
    if (bgLum >= 120) {
      if (el.dataset) el.dataset.nbTxtFixed = '1';
      return;
    }
    const isMuted = el.matches('cite, .b_attribution, .b_factrow, .b_secondaryText, .b_demoteText');
    el.style.setProperty('color', isLink ? '#7ab3ff' : (isMuted ? '#9aa4b8' : '#e8ecf4'), 'important');
    if (el.dataset) el.dataset.nbTxtFixed = '1';
  };

  const scrubElement = (el, inShadow) => {
    if (!el || el.nodeType !== 1) return;
    if (el.id === 'nanami-bing-bar' || (!inShadow && el.closest('#nanami-bing-bar'))) return;
    if (!inShadow && el.closest('.mc_vtvc_th, .cico, .imgpt, .iuscp, .vr_th, figure')) return;
    if (el.shadowRoot) {
      if (!el.shadowRoot.getElementById('nb-sd-fix')) {
        const s = document.createElement('style');
        s.id = 'nb-sd-fix';
        s.textContent = 'button,[role="button"],a{border-color:rgba(255,255,255,0.09)!important}';
        el.shadowRoot.appendChild(s);
      }
      el.shadowRoot.querySelectorAll('*').forEach(ch => scrubElement(ch, true));
    }
    if (el.dataset && el.dataset.nbScrubbed === '1' && el.dataset.nbTxtFixed === '1') return;
    const cs = getComputedStyle(el);
    fixDarkTextContrast(el, cs);
    if (el.dataset && el.dataset.nbScrubbed === '1') return;
    const insideCard = !inShadow && !!el.closest('#b_results > li.b_algo, #b_results > li.b_ans, #b_context > li, .mc_vtvc');
    const targetHex = insideCard ? '#15171f' : '#0d0e12';
    const targetRgba0 = insideCard ? 'rgba(21, 23, 31, 0)' : 'rgba(13, 14, 18, 0)';

    const bef = getComputedStyle(el, '::before');
    const aft = getComputedStyle(el, '::after');
    if (hasWarmGradient(bef.backgroundImage) || hasWarmGradient(aft.backgroundImage)) {
      el.classList.add('nb-no-pseudo-bg');
      if (el.dataset) el.dataset.nbScrubbed = '1';
    }

    const bgi = cs.backgroundImage || '';
    if (hasWarmGradient(bgi)) {
      const isHoriz = /to\s+(left|right)|90deg|270deg/i.test(bgi);
      el.style.setProperty(
        'background-image',
        isHoriz
          ? `linear-gradient(to right, ${targetRgba0}, ${targetHex})`
          : `linear-gradient(to bottom, ${targetRgba0} 0%, ${targetHex} 88%)`,
        'important'
      );
      if (el.dataset) el.dataset.nbScrubbed = '1';
      return;
    }

    const bgc = cs.backgroundColor || '';
    const m = bgc.match(/^rgba?\(\s*(\d+),\s*(\d+),\s*(\d+)(?:,\s*([0-9.]+))?\s*\)$/);
    if (m) {
      const r = +m[1], g = +m[2], b = +m[3], a = m[4] === undefined ? 1 : +m[4];
      if (a >= 0.15 && isWarmBingBrownOrMud(r, g, b)) {
        if (el.matches('.b_algo, .b_ans, .mc_vtvc')) return;
        const isChipOrCard = el.matches('a, button, [role="button"], .b_cards, .slide, .cr, .wr_fav');
        const isTinyText = el.matches('.tptt, span, cite, p, h2, h3');
        el.style.setProperty(
          'background-color',
          isTinyText ? 'transparent' : (isChipOrCard ? '#1c1f2a' : targetHex),
          'important'
        );
        if (isChipOrCard) {
          el.style.setProperty('border-color', 'rgba(255, 255, 255, 0.08)', 'important');
        }
        if (el.dataset) el.dataset.nbScrubbed = '1';
      }
    }
  };

  const scrubHaze = () => {
    const root = document.documentElement;
    if (!root || !root.classList.contains('nanami-bing-dark')) return;
    rewriteBrownVars();
    const rawContainers = Array.from(document.querySelectorAll('#b_topw, #b_pole, #b_content, #vm_c, #mmComponent_images_2, main'));
    const containers = rawContainers.filter((c) => !rawContainers.some((other) => other !== c && other.contains(c)));
    for (const c of containers) {
      const nodes = c.querySelectorAll('div, section, span, p, h1, h2, h3, h4, cite, aside, article, ul, li, a, button, td, th, strong, em, b, small');
      for (let i = 0; i < nodes.length && i < 4500; i++) {
        scrubElement(nodes[i], false);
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
    const idS = document.getElementById('id_s');
    const idSVisible = !!(idS && (idS.textContent || '').trim() && getComputedStyle(idS).display !== 'none');
    const avatarEl = document.querySelector('#id_p, #id_h img.id_avatar, #id_a img');
    const rawAvSrc = (avatarEl && avatarEl.src) ? avatarEl.src.trim() : '';
    const avatarVisible = !!(avatarEl && getComputedStyle(avatarEl).display !== 'none');
    const avatarSrc = (rawAvSrc.startsWith('http://') || rawAvSrc.startsWith('https://')) && avatarVisible ? rawAvSrc : '';
    const signOutA = idh ? [...idh.querySelectorAll('a')].find(a => a.href && (/\/fd\/auth\/signout/i.test(a.href) || /sign\s*out/i.test(a.textContent || '')) && !a.href.startsWith('javascript:')) : null;
    const manageA = idh ? [...idh.querySelectorAll('a')].find(a => /manage\s*account/i.test(a.textContent || '')) : null;
    const emailA = idh ? [...idh.querySelectorAll('a, span, div')].find(e => /@/.test(e.textContent || '') && (e.textContent || '').trim().length < 64) : null;
    const idNEl = document.getElementById('id_n');
    const idNText = (idNEl && getComputedStyle(idNEl).display !== 'none') ? (idNEl.textContent || '').trim() : '';
    const acctName = (idNText || (emailA ? (emailA.textContent || '').trim() : '')).trim();
    const hasRwPts = !!(txtEl && (txtEl.textContent || '').trim().length > 0);
    const signedIn = !idSVisible && !!(avatarSrc || signOutA || acctName || hasRwPts);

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
      const mkItem = (label, href, danger, onClick) => {
        const a = document.createElement('a');
        a.className = 'nb-acct-item' + (danger ? ' danger' : '');
        a.href = href;
        a.textContent = label;
        if (onClick) a.addEventListener('click', onClick);
        acctMenu.appendChild(a);
      };
      mkItem('Microsoft Rewards', 'https://rewards.bing.com/', false);
      mkItem('Manage account', (manageA && manageA.href) ? manageA.href : 'https://account.microsoft.com/', false);
      mkItem('Sign out', '#signout', true, (ev) => {
        ev.preventDefault();
        acctMenu.classList.remove('open');
        const findSignOut = () => [...document.querySelectorAll('#id_h a, #id_d a, #b_header a')].find(x =>
          x.href && (/\/fd\/auth\/signout/i.test(x.href) || /sign\s*out/i.test(x.textContent || '')) && !x.href.startsWith('javascript:')
        );
        const existing = findSignOut();
        if (existing) { location.href = existing.href; return; }
        const idl = document.getElementById('id_l');
        if (idl) { try { idl.click(); } catch {} }
        let tries = 0;
        const poll = setInterval(() => {
          tries++;
          const found = findSignOut();
          if (found) { clearInterval(poll); location.href = found.href; return; }
          if (tries >= 8) {
            clearInterval(poll);
            location.href = 'https://login.microsoftonline.com/consumers/oauth2/v2.0/logout?post_logout_redirect_uri=' + encodeURIComponent(location.href);
          }
        }, 60);
      });
    } else {
      acctBtn.classList.remove('has-avatar');
      acctBtn.textContent = 'Sign in';
      acctBtn.title = 'Sign in to Microsoft';
      acctMenu.classList.remove('open');
    }
  };

  /* Strictly ONLY All, Web, Images, Videos tabs + query display */
  const syncTabs = () => {
    const qEl = document.getElementById('nanami-bing-query-txt');
    const rawQ = (getCurrentQuery() || '').trim();
    if (qEl) qEl.textContent = rawQ || 'Search the web';
    const row = document.getElementById('nanami-bing-tabs');
    if (!row) return;
    const q = encodeURIComponent(rawQ);
    const params = new URLSearchParams(location.search);
    const activeKey = isImages ? 'images' : (isVideos ? 'videos' : (params.get('webscp') === '1' ? 'web' : 'all'));
    const items = [
      { key: 'all', label: 'All', href: 'https://www.bing.com/search?q=' + q + '&FORM=HDRSC1' },
      { key: 'web', label: 'Web', href: 'https://www.bing.com/search?q=' + q + '&webscp=1&FORM=HDRWSC' },
      { key: 'images', label: 'Images', href: 'https://www.bing.com/images/search?q=' + q + '&FORM=HDRSC3' },
      { key: 'videos', label: 'Videos', href: 'https://www.bing.com/videos/search?q=' + q + '&FORM=HDRSC4' }
    ];
    const sig = activeKey + '|' + q;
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
    if (isChallengePage()) { unlockNativeHeaderOnChallenge(); teardownForChallenge(); return; }
    if (!hasSearchBody()) return;
    if (document.documentElement) document.documentElement.classList.remove('nb-has-challenge');
    syncImageViewerState();
    lockNativeSearchInput();
    cleanExtraSuggestions();
    if (!window.__nbViewerLockBound) {
      window.__nbViewerLockBound = true;
      document.addEventListener('click', () => { setTimeout(syncImageViewerState, 50); setTimeout(syncImageViewerState, 280); }, true);
      document.addEventListener('keyup', (e) => { if (e.key === 'Escape') { setTimeout(syncImageViewerState, 50); setTimeout(syncImageViewerState, 250); } }, true);
      window.addEventListener('popstate', () => { syncImageViewerState(); setTimeout(syncImageViewerState, 80); });
    }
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
          '<button type="button" id="nanami-bing-searchbar" class="nb-hint-pill" aria-label="Search or enter address">' +
            '<svg class="nb-hint-ico" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">' +
              '<circle cx="11" cy="11" r="7.5"></circle><line x1="20" y1="20" x2="16.4" y2="16.4"></line>' +
            '</svg>' +
            '<span class="nb-hint-textgroup">' +
              '<span id="nanami-bing-query-txt" class="nb-query-txt"></span>' +
              '<span class="nb-hint-sub">Search with Ctrl+Space or the address button on the sidebar</span>' +
            '</span>' +
          '</button>' +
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

    const sbBtn = document.getElementById('nanami-bing-searchbar');
    if (sbBtn) {
      sbBtn.addEventListener('click', (e) => {
        e.preventDefault();
        e.stopPropagation();
        try {
          if (window.chrome && window.chrome.webview) {
            window.chrome.webview.postMessage('OPEN_SPOTLIGHT');
          }
        } catch {}
      });
    }

    const acctBtn = document.getElementById('nanami-bing-account');
    const acctMenu = document.getElementById('nanami-bing-acct-menu');

    acctBtn.addEventListener('click', (e) => {
      e.stopPropagation();
      if ((acctBtn.dataset.sig || '').startsWith('in|')) {
        acctMenu.classList.toggle('open');
      } else {
        const nativeSi = [...document.querySelectorAll('#id_h a[href], #b_header a[href]')].find(a =>
          /\/fd\/auth\/signin/i.test(a.href || '') && !(a.href || '').startsWith('javascript:')
        );
        location.href = nativeSi ? nativeSi.href : ('https://www.bing.com/fd/auth/signin/v2?action=interactive&provider=windows_live_id&src=EXPLICIT&return_url=' + encodeURIComponent(location.href));
      }
    });
    document.addEventListener('click', (e) => {
      if (!acctMenu.contains(e.target) && e.target !== acctBtn) acctMenu.classList.remove('open');
    });

    syncRewardsAndAccount();
    syncTabs();
  };

  const applyAll = () => {
    if (isChallengePage()) { teardownForChallenge(); return; }
    ensureStyleAndVeil();
    mountHeader();
    if (!hasSearchBody()) {
      if (document.readyState === 'complete') teardownForChallenge();
      return;
    }
    syncKg();
    syncRewardsAndAccount();
    syncTabs();
    const keepSameWindow = () => {
      document.querySelectorAll('a[target="_blank"], a[target="_new"]').forEach(a => {
        if (!a.closest('#nanami-bing-bar')) a.removeAttribute('target');
      });
    };
    if (!window.__nbSameWinClick) {
      window.__nbSameWinClick = true;
      document.addEventListener('click', (e) => {
        if (e.button !== 0 || e.ctrlKey || e.metaKey || e.shiftKey || e.altKey) return;
        const a = e.target && e.target.closest ? e.target.closest('a[href]') : null;
        if (!a || a.closest('#nanami-bing-bar')) return;
        const t = (a.getAttribute('target') || '').toLowerCase();
        if (t === '_blank' || t === '_new') a.removeAttribute('target');
      }, true);
    }
    keepSameWindow();
    scrubHaze();
    if (document.getElementById('nanami-bing-bar')) {
      requestAnimationFrame(hideVeil);
    }
  };

  const onReady = () => {
    applyAll();
    setTimeout(applyAll, 300);
    setTimeout(applyAll, 1000);
    setTimeout(autoExpandShowMore, 2000);
    setTimeout(autoExpandShowMore, 3500);
    if (document.readyState !== 'complete') {
      window.addEventListener('load', () => {
        autoExpandShowMore();
        setTimeout(autoExpandShowMore, 450);
        setTimeout(autoExpandShowMore, 1400);
        setTimeout(autoExpandShowMore, 2800);
      }, { once: true });
    }
    if (document.body && !window.__nanamiBetterBingObs) {
      window.__nanamiBetterBingObs = true;
      let t = 0;
      new MutationObserver(() => {
        if (t) return;
        t = setTimeout(() => {
          t = 0;
          if (isChallengePage()) { unlockNativeHeaderOnChallenge(); teardownForChallenge(); return; }
          if (!hasSearchBody()) return;
          mountHeader();
          syncTheme();
          syncKg();
          syncRewardsAndAccount();
          syncTabs();
          document.querySelectorAll('a[target="_blank"], a[target="_new"]').forEach(a => {
            if (!a.closest('#nanami-bing-bar')) a.removeAttribute('target');
          });
          scrubHaze();
        }, 250);
      }).observe(document.body, { childList: true, subtree: true, attributes: true, attributeFilter: ['data-is-ready', 'data-init', 'aria-expanded'] });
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
