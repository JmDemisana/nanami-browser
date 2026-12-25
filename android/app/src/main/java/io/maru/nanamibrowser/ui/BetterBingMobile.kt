package io.maru.nanamibrowser.ui

import android.net.Uri

internal fun isBetterBingUrl(url: String?): Boolean {
    if (url.isNullOrBlank()) return false
    val uri = runCatching { Uri.parse(url) }.getOrNull() ?: return false
    val host = uri.host?.lowercase().orEmpty()
    val path = uri.path?.lowercase().orEmpty()
    if (host != "bing.com" && !host.endsWith(".bing.com")) return false
    if (uri.getQueryParameter("view") == "detailV2" || uri.getQueryParameter("mode") == "overlay") return false
    return path == "/search" ||
        path.startsWith("/search/") ||
        path.startsWith("/images/search") ||
        path.startsWith("/images/vnext/search") ||
        (path.startsWith("/images/") && !uri.getQueryParameter("q").isNullOrBlank()) ||
        path.startsWith("/videos/search") ||
        (path == "/videos" && !uri.getQueryParameter("q").isNullOrBlank())
}

/**
 * Mobile-tuned BetterBing UI overhaul for All, Web, Images, and Videos tabs.
 * Preserves 100% real Bing #sb_form submission and Microsoft Rewards credit,
 * shows ONLY All, Web, Images, and Videos tabs, includes Rewards + Account/Sign-in,
 * eliminates Bing dark-grey gradient haze, and fades out the "Working on it..." veil cleanly.
 */
internal const val ANDROID_BETTER_BING_VEIL_JS = """
(() => {
  const isIframe = (() => { try { return window.self !== window.top; } catch { return true; } })();
  if (isIframe) return;
  const host = (location.hostname || '').toLowerCase();
  const path = (location.pathname || '').toLowerCase();
  if (!/(^|\.)bing\.com$/.test(host)) return;
  try { if (new URLSearchParams(location.search).get('view') === 'detailV2') return; } catch {}
  if (!(path === '/search' || path.startsWith('/search/') || path.startsWith('/images/search') || path.startsWith('/images/vnext/search') || (path.startsWith('/images/') && location.search.includes('q=')) || path.startsWith('/videos/search') || (path === '/videos' && location.search.includes('q=')))) return;
  if (document.getElementById('nanami-bing-bar') || document.getElementById('nanami-bing-veil')) return;
  const hostNode = document.body || document.documentElement;
  if (!hostNode) return;
  const dark = !window.matchMedia || window.matchMedia('(prefers-color-scheme: dark)').matches;
  const v = document.createElement('div');
  v.id = 'nanami-bing-veil';
  v.style.cssText = 'position:fixed;inset:0;z-index:2147483640;display:flex;flex-direction:column;align-items:center;justify-content:center;gap:14px;background:' + (dark ? '#0d0e12' : '#f4f6fa') + ';color:' + (dark ? '#98a0b3' : '#5b6475') + ';font:600 14px/1.2 system-ui,-apple-system,sans-serif;transition:opacity 0.18s ease;';
  v.innerHTML = '<div style="width:28px;height:28px;border-radius:50%;border:3px solid rgba(128,140,168,0.22);border-top-color:#4d9bff;animation:nbSpin 0.72s linear infinite;"></div><div>Working on it...</div><style>@keyframes nbSpin{to{transform:rotate(360deg)}}</style>';
  hostNode.appendChild(v);
  setTimeout(() => { try { document.getElementById('nanami-bing-veil')?.remove(); } catch {} }, 1800);
})();
"""

internal const val ANDROID_BETTER_BING_JS = """
(() => {
  if (window.__nanamiBetterBingMobile) {
    try { if (typeof window.__nbOnPageFinished === 'function') window.__nbOnPageFinished(); } catch {}
    return;
  }
  const host = (location.hostname || '').toLowerCase();
  const path = (location.pathname || '').toLowerCase();
  if (!/(^|\.)bing\.com$/.test(host)) return;
  const isWeb = path === '/search' || path.startsWith('/search/');
  const isImages = path.startsWith('/images/search') || path.startsWith('/images/vnext/search') || (path.startsWith('/images/') && location.search.includes('q='));
  const isVideos = path.startsWith('/videos/search') || (path === '/videos' && location.search.includes('q='));
  if (!isWeb && !isImages && !isVideos) return;
  const isIframe = (() => { try { return window.self !== window.top; } catch { return true; } })();
  if (isIframe) {
    window.__nanamiBetterBingMobile = true;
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
    if (document.body) {
      let ifTimer = 0;
      new MutationObserver(() => {
        if (ifTimer) return;
        ifTimer = setTimeout(() => { ifTimer = 0; stripIframeSuggestions(); }, 180);
      }).observe(document.body, { childList: true, subtree: true });
    }
    return;
  }
  const root = document.documentElement;
  if (!root || !document.body) return;
  const hasSearchBody = () => !!(document.getElementById('b_content') || document.getElementById('vm_c') || document.getElementById('mmComponent_images_2') || document.querySelector('#b_results, .dgControl'));
  const isChallengePage = () => !!(
    document.querySelector('.captcha, .cf-turnstile, .cf-turnstile-wrapper, #turnstile-widget, iframe[src*="challenges.cloudflare.com"], iframe[src*="/turing/"]') ||
    (!hasSearchBody() && /please solve the challenge|one last step|complete the verification/i.test((document.body && document.body.innerText) || ''))
  );
  const unlockNativeHeaderOnChallenge = () => {
    document.querySelectorAll('#b_header, #mHeader, #mob_phead, #ScopeRow, #tallhead, .b_header, #b_hbg, header[role="banner"]:not(#nanami-bing-bar)').forEach((hdr) => {
      try { hdr.inert = false; hdr.removeAttribute('aria-hidden'); } catch {}
    });
    document.querySelectorAll('#sb_form_q, #miniheader_searchbox, #b_header input, #b_header textarea, #mHeader input, #mHeader textarea').forEach((ni) => {
      try { ni.disabled = false; ni.readOnly = false; ni.removeAttribute('tabindex'); ni.removeAttribute('aria-hidden'); } catch {}
    });
  };
  const teardownForChallenge = () => {
    root.classList.add('nb-has-challenge');
    root.classList.remove('nb-ready');
    root.style.removeProperty('--nb-bar-h');
    unlockNativeHeaderOnChallenge();
    try { document.getElementById('nanami-bing-bar')?.remove(); } catch {}
    try { document.getElementById('nanami-better-bing-style')?.remove(); } catch {}
    try { document.getElementById('nanami-bing-veil')?.remove(); } catch {}
  };
  if (isChallengePage()) {
    teardownForChallenge();
    return;
  }
  if (!hasSearchBody()) {
    if (document.readyState === 'complete') teardownForChallenge();
    return;
  }
  root.classList.remove('nb-has-challenge');
  window.__nanamiBetterBingMobile = true;
  root.classList.add(isImages ? 'nb-mode-images' : (isVideos ? 'nb-mode-videos' : 'nb-mode-web'));

  const CSS_TEXT = `
:root {
  --nb-bg: #f4f6fa;
  --nb-bar: rgba(244, 246, 250, 0.95);
  --nb-surface: #ffffff;
  --nb-surface-2: #eef1f7;
  --nb-border: rgba(15, 23, 42, 0.09);
  --nb-text: #111827;
  --nb-muted: #5b6475;
  --nb-accent: #2563eb;
  --nb-accent-soft: rgba(37, 99, 235, 0.12);
  --nb-gold: #b45309;
  --nb-gold-bg: rgba(217, 119, 6, 0.12);
}
html:not(.nanami-bing-dark) { color-scheme: light !important; }
html.nanami-bing-dark, html.nanami-bing-dark body, html.nanami-bing-dark .b_dark {
  color-scheme: dark !important;
  color: var(--nb-text) !important;
  --nb-bg: #0d0e12;
  --nb-bar: rgba(13, 14, 18, 0.95);
  --nb-surface: #15171f;
  --nb-surface-2: #1c1f2a;
  --nb-border: rgba(255, 255, 255, 0.08);
  --nb-text: #f3f5fa;
  --nb-muted: #98a0b3;
  --nb-accent: #4d9bff;
  --nb-accent-soft: rgba(77, 155, 255, 0.16);
  --nb-gold: #fbbf24;
  --nb-gold-bg: rgba(251, 191, 36, 0.14);
  --b_bg: #0d0e12 !important;
  --bg_pri: #0d0e12 !important;
  --bg-primary: #0d0e12 !important;
  --c_bg: #0d0e12 !important;
  --gs-bg: #0d0e12 !important;
  --gs_bg: #0d0e12 !important;
  --b_background: #0d0e12 !important;
  --neutral-layer-1: #0d0e12 !important;
  --neutral-layer-2: #15171f !important;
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
html.nb-ready:not(.nb-has-challenge) {
  scroll-padding-top: var(--nb-bar-h, 102px) !important;
}
html.nb-ready:not(.nb-has-challenge):not(.nb-img-viewer-open) body {
  padding-top: var(--nb-bar-h, 102px) !important;
  transform: none !important;
  filter: none !important;
  perspective: none !important;
}
html.nb-ready.nb-img-viewer-open body {
  padding-top: 0 !important;
}
html.nb-ready:not(.nb-has-challenge) #b_header:not(:has(.captcha, .cf-turnstile, .cf-turnstile-wrapper, #turnstile-widget)),
html.nb-ready:not(.nb-has-challenge) #mHeader:not(:has(.captcha, .cf-turnstile, .cf-turnstile-wrapper, #turnstile-widget)),
html.nb-ready:not(.nb-has-challenge) #mob_phead:not(:has(.captcha, .cf-turnstile, .cf-turnstile-wrapper, #turnstile-widget)),
html.nb-ready:not(.nb-has-challenge) #ScopeRow:not(:has(.captcha, .cf-turnstile, .cf-turnstile-wrapper, #turnstile-widget)),
html.nb-ready:not(.nb-has-challenge) #tallhead:not(:has(.captcha, .cf-turnstile, .cf-turnstile-wrapper, #turnstile-widget)),
html.nb-ready:not(.nb-has-challenge) .b_header:not(:has(.captcha, .cf-turnstile, .cf-turnstile-wrapper, #turnstile-widget)),
html.nb-ready:not(.nb-has-challenge) #b_hbg:not(:has(.captcha, .cf-turnstile, .cf-turnstile-wrapper, #turnstile-widget)),
html.nb-ready:not(.nb-has-challenge) header[role="banner"]:not(#nanami-bing-bar):not(:has(.captcha, .cf-turnstile, .cf-turnstile-wrapper, #turnstile-widget)) {
  position: fixed !important;
  top: -9999px !important;
  left: -9999px !important;
  width: 1px !important;
  height: 1px !important;
  overflow: hidden !important;
  opacity: 0 !important;
  pointer-events: none !important;
}
#nanami-bing-bar {
  position: fixed !important;
  top: 0 !important;
  left: 0 !important;
  right: 0 !important;
  z-index: 900 !important;
  width: 100% !important;
  box-sizing: border-box !important;
  background: var(--nb-bar) !important;
  backdrop-filter: blur(16px) !important;
  -webkit-backdrop-filter: blur(16px) !important;
  border-bottom: 1px solid var(--nb-border) !important;
  padding: 10px 12px 6px !important;
  font-family: system-ui, -apple-system, "Segoe UI", sans-serif !important;
  color: var(--nb-text) !important;
}
#nanami-bing-bar * { box-sizing: border-box !important; }
.nb-m-top {
  display: flex !important;
  align-items: center !important;
  gap: 8px !important;
  width: 100% !important;
  max-width: 980px !important;
  margin: 0 auto !important;
}
.nb-m-hint {
  flex: 1 1 0% !important;
  min-width: 0 !important;
  display: flex !important;
  flex-direction: column !important;
  align-items: center !important;
  justify-content: center !important;
  height: 44px !important;
  padding: 4px 14px !important;
  margin: 0 !important;
  border-radius: 999px !important;
  background: var(--nb-surface) !important;
  border: 1px solid var(--nb-border) !important;
  color: var(--nb-text) !important;
  font-family: inherit !important;
  text-align: center !important;
  cursor: pointer !important;
  user-select: none !important;
  overflow: hidden !important;
}
.nb-m-hint:active { transform: scale(0.99) !important; }
.nb-m-query {
  max-width: 100% !important;
  font-size: 13px !important;
  font-weight: 600 !important;
  color: var(--nb-text) !important;
  line-height: 1.25 !important;
  overflow: hidden !important;
  text-overflow: ellipsis !important;
  white-space: nowrap !important;
}
.nb-m-sub {
  max-width: 100% !important;
  font-size: 10px !important;
  font-weight: 500 !important;
  color: var(--nb-muted) !important;
  line-height: 1.2 !important;
  margin-top: 1px !important;
  overflow: hidden !important;
  text-overflow: ellipsis !important;
  white-space: nowrap !important;
}
@media (min-width: 600px) {
  .nb-m-top {
    display: grid !important;
    grid-template-columns: 1fr minmax(260px, 600px) 1fr !important;
    gap: 10px !important;
  }
  .nb-m-hint { grid-column: 2 !important; width: 100% !important; }
  .nb-m-actions { grid-column: 3 !important; justify-self: end !important; }
}
.nb-m-actions {
  position: relative !important;
  display: flex !important;
  align-items: center !important;
  gap: 6px !important;
  flex: 0 0 auto !important;
}
#nanami-bing-rewards {
  display: none !important;
  align-items: center !important;
  gap: 5px !important;
  height: 36px !important;
  padding: 0 10px !important;
  border-radius: 999px !important;
  background: var(--nb-gold-bg) !important;
  border: 1px solid rgba(251, 191, 36, 0.28) !important;
  color: var(--nb-gold) !important;
  text-decoration: none !important;
  font-size: 12px !important;
  font-weight: 700 !important;
  white-space: nowrap !important;
}
#nanami-bing-rewards.show { display: inline-flex !important; }
#nanami-bing-account {
  display: inline-flex !important;
  align-items: center !important;
  justify-content: center !important;
  height: 36px !important;
  padding: 0 10px !important;
  border-radius: 999px !important;
  background: var(--nb-surface) !important;
  border: 1px solid var(--nb-border) !important;
  color: var(--nb-text) !important;
  font-size: 12px !important;
  font-weight: 600 !important;
  white-space: nowrap !important;
}
#nanami-bing-account.has-avatar { width: 36px !important; padding: 0 !important; }
#nanami-bing-account img { width: 26px !important; height: 26px !important; border-radius: 50% !important; object-fit: cover !important; }
#nanami-bing-acct-menu {
  display: none !important;
  position: absolute !important;
  top: calc(100% + 6px) !important;
  right: 0 !important;
  min-width: 200px !important;
  background: var(--nb-surface) !important;
  border: 1px solid var(--nb-border) !important;
  border-radius: 14px !important;
  box-shadow: 0 12px 30px rgba(0,0,0,0.45) !important;
  padding: 6px !important;
  z-index: 99999 !important;
}
#nanami-bing-acct-menu.open { display: block !important; }
.nb-acct-item {
  display: block !important;
  padding: 10px 12px !important;
  border-radius: 10px !important;
  color: var(--nb-text) !important;
  text-decoration: none !important;
  font-size: 13px !important;
  font-weight: 500 !important;
}
.nb-acct-item.danger { color: #f87171 !important; }
#nanami-bing-ac {
  display: none !important;
  position: absolute !important;
  top: calc(100% + 6px) !important;
  left: 0 !important;
  right: 0 !important;
  background: var(--nb-surface) !important;
  border: 1px solid var(--nb-border) !important;
  border-radius: 14px !important;
  padding: 4px !important;
  box-shadow: 0 12px 30px rgba(0,0,0,0.45) !important;
  z-index: 99999 !important;
}
#nanami-bing-ac.open { display: block !important; }
.nb-ac-item {
  display: block !important;
  width: 100% !important;
  padding: 10px 12px !important;
  border: 0 !important;
  background: transparent !important;
  color: var(--nb-text) !important;
  font-size: 14px !important;
  text-align: left !important;
  border-radius: 9px !important;
}
#nanami-bing-tabs {
  display: flex !important;
  align-items: center !important;
  justify-content: center !important;
  gap: 6px !important;
  margin-top: 8px !important;
  overflow-x: auto !important;
  scrollbar-width: none !important;
  white-space: nowrap !important;
}
#nanami-bing-tabs::-webkit-scrollbar { display: none !important; }
.nb-tab {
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
}
.nb-tab.active {
  color: var(--nb-accent) !important;
  font-weight: 600 !important;
  background: var(--nb-accent-soft) !important;
}
.b_ad, .b_adTop, .b_adBottom, .b_adLastChild, #b_fdbk, #fbpgbt, #sb_feedback, .fdbk__ft, .fdbk_thmb, #bnp_container, .b_rs, .br-card, .richrswrapper, .rsExplr, .b_pasf, .pasf_cnt, [class*="b_pasf"], .rslist_head, .rslist, [class*="rslist"], .nb-hide-rs, .copans_sc_feedback_row, .copans_bottom_sec, .copans_sc, .copans_bot_acts, .copans_sc .sc_items, .copans_sc .b_slideexp, #rfPane, #rfPaneIn, #rfPaneGroup, #rfCarousel, div.touchQuery[aria-label="Suggested searches"], [aria-label="Suggested searches"], .mm_rel, .mm_rel_container, .vrp_rs_acf, .vrp_ts_acf, span.relatedGroup, div.relatedGroup, a.suggestion-item, .carousel:has(a.suggestion-item), .carousel-controls:has(a.suggestion-item), .b_slideexp:has(a.suggestion-item), .b_vidAns .carousel:has(.suggestion-title), .b_vidAns .touchQuery, .b_vidAns .b_pillbar, .b_vidAns [class*="rfCar"], .b_vidAns .mm_rel, .b_vidAns .mm_rel_container, .ins_exp.rsq, #rsq, .rsqi, .irsc, [role="group"][aria-label="Related searches"], li:has(> .irsc), #b_results > li:has(.b_rs), #b_results > li:has(.richrswrapper), #b_context > li:has(.b_rs), #b_context > li:has(.richrswrapper), #b_topw:has(*)::after { display: none !important; }
.nb-hide-expand, .b_acf_expansion_gradient_overlay { display: none !important; }
div.cht_txt_obs, .cht_txt_obs { max-height: none !important; overflow: visible !important; }
html.nb-img-viewer-open #nanami-bing-bar, body:has(> #OverlayIFrame[style*="display: block"]) #nanami-bing-bar, body:has(> #OverlayIFrame[style*="display:block"]) #nanami-bing-bar { display: none !important; }
#b_context, #b_context > li, #b_context > li.b_ans { position: static !important; top: auto !important; }
.nb-no-pseudo-bg::before, .nb-no-pseudo-bg::after { background: transparent !important; background-image: none !important; }
html.nanami-bing-dark .tptt, html.nanami-bing-dark .b_attribution { background: transparent !important; }
html.nanami-bing-dark .b_cards, html.nanami-bing-dark .rc_vlCard, html.nanami-bing-dark .wr_fav { background: var(--nb-surface-2) !important; }
html.nanami-bing-dark #b_results > li, html.nanami-bing-dark #b_context > li, html.nanami-bing-dark #b_topw, html.nanami-bing-dark #b_pole { color: #e8ecf4; }
html.nanami-bing-dark #b_results .b_algo h2 a, html.nanami-bing-dark #b_results li.b_ans h2 a, html.nanami-bing-dark #b_results .b_title a { color: #7ab3ff !important; }
html.nanami-bing-dark #b_results .b_algo h2 a:visited, html.nanami-bing-dark #b_results li.b_ans h2 a:visited { color: #b794f4 !important; }
html.nanami-bing-dark #b_results .b_caption, html.nanami-bing-dark #b_results .b_caption p, html.nanami-bing-dark #b_results .b_entityTitle, html.nanami-bing-dark #b_context .b_entityTitle { color: #e8ecf4; }
html.nanami-bing-dark #b_results .b_attribution, html.nanami-bing-dark #b_results cite, html.nanami-bing-dark #b_results .b_factrow, html.nanami-bing-dark #b_results .b_secondaryText, html.nanami-bing-dark #b_results .b_demoteText, html.nanami-bing-dark #b_context .b_entitySubTitle { color: #9aa4b8; }
#b_results .b_vidAns .mc_vtvc_th { overflow: hidden !important; border-radius: 10px !important; }
html.nb-mode-web #b_content {
  width: 100% !important;
  max-width: 100vw !important;
  margin: 0 auto !important;
  padding: 10px 10px 28px !important;
  box-sizing: border-box !important;
  background: transparent !important;
}
html.nb-mode-web #b_results, html.nb-mode-web #b_context {
  width: 100% !important;
  max-width: 100% !important;
  margin: 0 !important;
  padding: 0 !important;
}
html.nb-mode-web #b_results > li.b_algo,
html.nb-mode-web #b_results > li.b_ans,
html.nb-mode-web #b_context > li {
  background: var(--nb-surface) !important;
  border: 1px solid var(--nb-border) !important;
  border-radius: 14px !important;
  padding: 13px 14px !important;
  margin: 0 0 10px 0 !important;
  max-width: 100% !important;
  box-sizing: border-box !important;
  overflow-x: clip !important;
  overflow-y: visible !important;
}
#b_footer, footer.b_footer {
  position: static !important;
  float: none !important;
  clear: both !important;
  width: 100% !important;
  max-width: 980px !important;
  margin: 14px auto 0 !important;
  box-sizing: border-box !important;
  background: transparent !important;
  border-top: 1px solid var(--nb-border) !important;
  padding: 14px 16px 24px !important;
  opacity: 0.72 !important;
}
#b_footerItems { display: flex !important; justify-content: center !important; height: auto !important; padding: 0 !important; }
#b_footerItems ul { display: flex !important; flex-wrap: wrap !important; justify-content: center !important; gap: 16px !important; margin: 0 !important; padding: 0 !important; list-style: none !important; }
#b_footerItems li, #b_footerItems span { float: none !important; display: inline-flex !important; margin: 0 !important; }
#b_footerItems a { margin: 0 !important; }
html.nb-mode-images #b_content, html.nb-mode-videos #b_content, html.nb-mode-videos #vm_c {
  width: 100% !important;
  max-width: 100vw !important;
  padding: 8px 8px 28px !important;
  box-sizing: border-box !important;
  background: var(--nb-bg) !important;
}
html.nb-mode-images .iuscp, html.nb-mode-videos .mc_vtvc {
  background: var(--nb-surface) !important;
  border: 1px solid var(--nb-border) !important;
  border-radius: 12px !important;
  overflow: hidden !important;
}
html.nb-mode-videos .dg_u,
html.nb-mode-videos .mmgrid > div,
html.nb-mode-videos .vr_c,
html.nb-mode-videos li {
  padding: 6px !important;
  box-sizing: border-box !important;
  border: 0 !important;
  border-top: 0 !important;
  border-bottom: 0 !important;
  box-shadow: none !important;
  background: transparent !important;
}
html.nb-mode-videos hr,
html.nb-mode-videos .b_divider,
html.nb-mode-videos .dg_u::before,
html.nb-mode-videos .dg_u::after,
html.nb-mode-videos .vr_c::before,
html.nb-mode-videos .vr_c::after {
  display: none !important;
  border: 0 !important;
}
html.nb-mode-videos .mc_vtvc {
  margin-bottom: 12px !important;
}
html.nb-mode-videos .mc_vtvc_meta {
  padding: 10px 12px !important;
  background: transparent !important;
}
`;

  const syncTheme = () => {
    const b = document.body;
    const bodyDark = (b && b.classList.contains('b_dark')) || root.classList.contains('b_dark');
    const bodyLight = b && (b.classList.contains('b_light') || b.classList.contains('b_white'));
    const isDark = bodyDark || (!bodyLight && (!window.matchMedia || window.matchMedia('(prefers-color-scheme: dark)').matches));
    root.classList.toggle('nanami-bing-dark', !!isDark);
  };

  const getUrlQuery = () => {
    try { return (new URLSearchParams(location.search).get('q') || '').trim(); } catch { return ''; }
  };
  const getQuery = () => {
    const urlQ = getUrlQuery();
    if (urlQ) return urlQ;
    const ni = document.getElementById('sb_form_q') || document.querySelector('#b_header input[name="q"], #mHeader input[name="q"]');
    if (ni && ni.value && ni.value.trim()) return ni.value.trim();
    return '';
  };

  const lockNativeSearchInput = () => {
    if (isChallengePage()) { unlockNativeHeaderOnChallenge(); return; }
    document.querySelectorAll('#b_header, #mHeader, .b_header, #b_hbg, header[role="banner"]:not(#nanami-bing-bar)').forEach((hdr) => {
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
        if (t.matches('#sb_form_q, #miniheader_searchbox') || t.closest('#b_header, #mHeader, .b_header, #b_hbg, header[role="banner"]:not(#nanami-bing-bar)')) {
          try { t.blur(); } catch {}
        }
      }, true);
    }
  };

  const submitBing = (raw) => {
    const q = (raw || '').trim();
    if (!q) return;
    const f = document.getElementById('sb_form');
    const ni = document.getElementById('sb_form_q');
    if (f && ni) {
      try {
        ni.dataset.nbAllowSubmit = '1';
        ni.disabled = false;
        ni.readOnly = false;
        ni.value = q;
        ni.dispatchEvent(new Event('input', { bubbles: true }));
        f.submit();
        return;
      } catch {}
    }
    const base = isImages ? '/images/search' : (isVideos ? '/videos/search' : '/search');
    location.href = location.origin + base + '?q=' + encodeURIComponent(q) + '&form=QBLH';
  };

  const isOwn = (r, g, b) => (r===13&&g===14&&b===18) || (r===21&&g===23&&b===31) || (r===28&&g===31&&b===42);
  const isMud = (r, g, b) => !isOwn(r,g,b) && r >= 15 && r <= 78 && g >= 14 && g <= 76 && b >= 14 && b <= 76 && Math.abs(r - g) <= 12 && Math.abs(g - b) <= 12 && (b - r) <= 6;
  const parseHexOrRgb = (val) => {
    const s = (val || '').trim();
    const hm = s.match(/^#([0-9a-f]{6})$/i);
    if (hm) return [parseInt(hm[1].slice(0,2),16), parseInt(hm[1].slice(2,4),16), parseInt(hm[1].slice(4,6),16)];
    const rm = s.match(/^rgba?\(\s*(\d+),\s*(\d+),\s*(\d+)/);
    return rm ? [+rm[1], +rm[2], +rm[3]] : null;
  };
  const rewriteVarsOnEl = (el) => {
    if (!el) return;
    const cs = getComputedStyle(el);
    for (let i = 0; i < cs.length; i++) {
      const name = cs[i];
      if (!name.startsWith('--') || name.startsWith('--nb-')) continue;
      const rgb = parseHexOrRgb(cs.getPropertyValue(name));
      if (!rgb || !isMud(rgb[0], rgb[1], rgb[2])) continue;
      el.style.setProperty(name, rgb[0] <= 32 ? '#0d0e12' : (rgb[0] <= 46 ? '#15171f' : '#1c1f2a'), 'important');
    }
  };
  const rewriteBrownVars = () => {
    if (!root.classList.contains('nanami-bing-dark')) return;
    [root, document.body, ...document.querySelectorAll('#b_topw, #b_topw > *, #b_pole, #b_pole > *, #b_results > li, #b_results > li > div, #b_context > li')].forEach(rewriteVarsOnEl);
  };
  const isOverlayElVisible = (el) => {
    if (!el) return false;
    const cs = getComputedStyle(el);
    if (cs.display === 'none' || cs.visibility === 'hidden' || cs.opacity === '0') return false;
    const r = el.getBoundingClientRect();
    return r.width > 50 && r.height > 50;
  };
  const syncImageViewerState = () => {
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
    const hasOverlay = detailView || isOverlayElVisible(ov) || isOverlayElVisible(mask) || isOverlayElVisible(dlg) || root.classList.contains('img_viewer_open');
    root.classList.toggle('nb-img-viewer-open', hasOverlay);
  };
  const hasWarmGrad = (s) => {
    if (!s || !s.includes('gradient')) return false;
    const rgbRe = /rgba?\(\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)/g;
    let m;
    while ((m = rgbRe.exec(s)) !== null) {
      if (isMud(+m[1], +m[2], +m[3])) return true;
    }
    const hexRe = /#([0-9a-f]{6})\b/gi;
    while ((m = hexRe.exec(s)) !== null) {
      const r = parseInt(m[1].slice(0, 2), 16), g = parseInt(m[1].slice(2, 4), 16), b = parseInt(m[1].slice(4, 6), 16);
      if (isMud(r, g, b)) return true;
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
    if (tInfo.lum >= (isLink ? 120 : 95) || effectiveBgLum(el) >= 120) {
      if (el.dataset) el.dataset.nbTxtFixed = '1';
      return;
    }
    const isMuted = el.matches('cite, .b_attribution, .b_factrow, .b_secondaryText, .b_demoteText');
    el.style.setProperty('color', isLink ? '#7ab3ff' : (isMuted ? '#9aa4b8' : '#e8ecf4'), 'important');
    if (el.dataset) el.dataset.nbTxtFixed = '1';
  };
  const scrubEl = (el, inShadow) => {
    if (!el || el.nodeType !== 1) return;
    if (!inShadow && (el.closest('#nanami-bing-bar') || el.closest('.mc_vtvc_th, .cico, .imgpt, .iuscp, .vr_th, figure'))) return;
    if (el.shadowRoot) el.shadowRoot.querySelectorAll('*').forEach(ch => scrubEl(ch, true));
    const cs = getComputedStyle(el);
    fixDarkTextContrast(el, cs);
    if (!inShadow && el.closest('.b_vidAns')) return;
    if (el.dataset && el.dataset.nbScrubbed === '1') return;
    const inCard = !inShadow && !!el.closest('#b_results > li.b_algo, #b_results > li.b_ans, #b_context > li');
    const hex = inCard ? '#15171f' : '#0d0e12';
    const rgba0 = inCard ? 'rgba(21,23,31,0)' : 'rgba(13,14,18,0)';
    if (hasWarmGrad(getComputedStyle(el, '::before').backgroundImage) || hasWarmGrad(getComputedStyle(el, '::after').backgroundImage)) {
      el.classList.add('nb-no-pseudo-bg');
      if (el.dataset) el.dataset.nbScrubbed = '1';
    }
    const bgi = cs.backgroundImage || '';
    if (hasWarmGrad(bgi)) {
      el.style.setProperty('background-image', 'linear-gradient(to bottom, ' + rgba0 + ' 0%, ' + hex + ' 88%)', 'important');
      if (el.dataset) el.dataset.nbScrubbed = '1';
    } else {
      const m = (cs.backgroundColor || '').match(/^rgba?\(\s*(\d+),\s*(\d+),\s*(\d+)(?:,\s*([0-9.]+))?\s*\)$/);
      if (m && (m[4] === undefined ? 1 : +m[4]) >= 0.15 && isMud(+m[1], +m[2], +m[3]) && !el.matches('.b_algo,.b_ans')) {
        const isChip = el.matches('a, button, [role="button"], .b_cards, .slide, .wr_fav');
        const isTiny = el.matches('.tptt, span, cite');
        el.style.setProperty('background-color', isTiny ? 'transparent' : (isChip ? '#1c1f2a' : hex), 'important');
        if (isChip) el.style.setProperty('border-color', 'rgba(255,255,255,0.08)', 'important');
        if (el.dataset) el.dataset.nbScrubbed = '1';
      }
    }
  };
  const syncBarHeight = () => {
    const b = document.getElementById('nanami-bing-bar');
    if (!b || !root) return;
    const h = Math.round((b.getBoundingClientRect().height || b.offsetHeight || 0));
    if (h >= 50 && h <= 220) root.style.setProperty('--nb-bar-h', h + 'px');
  };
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
          target.dispatchEvent(new PointerEvent('pointerdown', Object.assign({ pointerId: 1, isPrimary: true, pointerType: 'touch' }, evOpts)));
        }
      } catch {}
      try { if (typeof MouseEvent === 'function' && target.dispatchEvent) target.dispatchEvent(new MouseEvent('mousedown', evOpts)); } catch {}
      try {
        if (typeof PointerEvent === 'function' && target.dispatchEvent) {
          target.dispatchEvent(new PointerEvent('pointerup', Object.assign({ pointerId: 1, isPrimary: true, pointerType: 'touch' }, evOpts)));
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
  const scrubHaze = () => {
    syncBarHeight();
    syncImageViewerState();
    lockNativeSearchInput();
    document.querySelectorAll('.copans_sc_feedback_row, .copans_bottom_sec, .copans_sc, .copans_bot_acts, .copans_sc .sc_items, #rfPane, #rfPaneIn, #rfPaneGroup, #rfCarousel, .mm_rel, .mm_rel_container, .vrp_rs_acf, .vrp_ts_acf, span.relatedGroup, div.relatedGroup, a.suggestion-item, [aria-label="Suggested searches"], .rslist_head, .rslist, [class*="rslist"], .ins_exp.rsq, #rsq, .rsqi, .irsc, .carousel:has(a.suggestion-item), .carousel-controls:has(a.suggestion-item), .b_slideexp:has(a.suggestion-item)').forEach((el) => el.classList.add('nb-hide-rs'));
    document.querySelectorAll('.irsc').forEach((el) => {
      const li = el.closest('li');
      if (li) li.classList.add('nb-hide-rs');
    });
    document.querySelectorAll('#b_results > li, #b_context > li').forEach((li) => {
      if (li.querySelector('.b_rs, .br-card, .richrswrapper, .rsExplr, .b_pasf, .pasf_cnt')) li.classList.add('nb-hide-rs');
      const h = li.querySelector('h2, h3, .b_title, .br-title');
      if (h && /^(?:related searches|people also search for)\b/i.test((h.textContent || '').trim())) li.classList.add('nb-hide-rs');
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
    document.querySelectorAll('#b_results > li, #b_context > li, #b_pole > div, #b_topw > div').forEach((el) => {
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
    autoExpandShowMore();
    if (!root.classList.contains('nanami-bing-dark')) return;
    rewriteBrownVars();
    const list = document.querySelectorAll('#b_topw div, #b_topw span, #b_topw p, #b_topw a, #b_topw button, #b_pole div, #b_pole p, #b_pole a, #b_pole button, #b_content div, #b_content section, #b_content p, #b_content span, #b_content h2, #b_content h3, #b_content cite, #b_content a, #b_content button');
    for (let i = 0; i < list.length && i < 4500; i++) scrubEl(list[i], false);
  };

  const hbMeta = { fetched: false, loaded: false, signedIn: false, avatar: '', name: '', rwPoints: '', signInHref: '', signOutHref: '' };
  const isHiddenAttr = (el) => {
    let cur = el;
    while (cur && cur.nodeType === 1) {
      if (cur.classList && cur.classList.contains('b_hide')) return true;
      const st = (cur.getAttribute && cur.getAttribute('style')) || '';
      if (/display\s*:\s*none/i.test(st)) return true;
      cur = cur.parentElement;
    }
    return false;
  };
  const resolveBingUrl = (raw) => {
    const s = (raw || '').trim();
    if (!s || s.startsWith('javascript:') || s.startsWith('data:')) return '';
    try { return new URL(s, location.origin).href; } catch { return ''; }
  };
  const fetchMobileHamburgerMeta = () => {
    if (hbMeta.fetched) return;
    const fly = document.getElementById('HBFlyoutTop');
    const mh = document.getElementById('mHamburger');
    if (!fly && !mh) return;
    hbMeta.fetched = true;
    const iid = (fly && fly.getAttribute('_iid')) || 'SERP.6000';
    const ig = (window._G && window._G.IG) ? ('&IG=' + encodeURIComponent(window._G.IG)) : '';
    const imgFlag = isImages ? '&src=img' : '';
    const ep = '/Identity/Hamburger?n=1&IID=' + encodeURIComponent(iid) + ig + imgFlag + '&ru=' + encodeURIComponent(location.href);
    fetch(ep, { credentials: 'include' })
      .then(r => r.ok ? r.text() : '')
      .then(html => {
        if (!html || html.length < 40) return;
        const doc = new DOMParser().parseFromString(html, 'text/html');
        const hbS = doc.getElementById('hb_s');
        const hbSVis = !!(hbS && (hbS.textContent || '').trim() && !isHiddenAttr(hbS));
        const hbN = doc.getElementById('hb_n');
        const hbName = (hbN && !isHiddenAttr(hbN)) ? (hbN.textContent || '').trim() : '';
        const hbImg = doc.querySelector('#hb_p img, img.hb_pimg');
        const hbRaw = (hbImg && !isHiddenAttr(hbImg)) ? ((hbImg.getAttribute('src') || '').trim()) : '';
        const hbAv = (hbRaw && !hbRaw.startsWith('data:') && !/anon_200px/i.test(hbRaw)) ? resolveBingUrl(hbRaw) : '';
        const flyRc = doc.getElementById('fly_id_rc') || doc.getElementById('id_rc') || doc.querySelector('.points-container');
        const rwM = ((flyRc ? flyRc.textContent : '') || '').match(/\d[\d,]*/);
        const siA = doc.querySelector('#HBSignIn a[href*="/fd/auth/signin"], a[href*="/fd/auth/signin"]');
        const soA = [...doc.querySelectorAll('a[href]')].find(a =>
          (/\/fd\/auth\/signout/i.test(a.getAttribute('href') || '') || /sign\s*out/i.test(a.textContent || '')) &&
          !(a.getAttribute('href') || '').trim().startsWith('javascript:')
        );
        hbMeta.rwPoints = (rwM && rwM[0]) ? rwM[0] : '';
        hbMeta.avatar = hbAv;
        hbMeta.name = hbName;
        hbMeta.signInHref = siA ? resolveBingUrl(siA.getAttribute('href')) : '';
        hbMeta.signOutHref = soA ? resolveBingUrl(soA.getAttribute('href')) : '';
        hbMeta.signedIn = !hbSVis && !!(hbName || hbAv || hbMeta.signOutHref || hbMeta.rwPoints);
        hbMeta.loaded = true;
        syncMeta();
      })
      .catch(() => {});
  };

  const syncMeta = () => {
    fetchMobileHamburgerMeta();
    const rwPill = document.getElementById('nanami-bing-rewards');
    const rwTxt = document.getElementById('nanami-bing-rewards-txt');
    if (rwPill && rwTxt) {
      const rc = document.getElementById('id_rc') || document.getElementById('rh_rwm') || document.getElementById('fly_id_rc') || document.querySelector('.points-container') || document.getElementById('id_rh_w');
      const m = ((rc ? rc.textContent : '') || '').match(/\d[\d,]*/);
      const pts = (m && m[0]) ? m[0] : hbMeta.rwPoints;
      if (pts) { rwTxt.textContent = pts; rwPill.classList.add('show'); }
      else { rwTxt.textContent = ''; rwPill.classList.remove('show'); }
    }
    const acctBtn = document.getElementById('nanami-bing-account');
    const acctMenu = document.getElementById('nanami-bing-acct-menu');
    if (acctBtn && acctMenu) {
      const idS = document.getElementById('id_s');
      const idSVis = !!(idS && (idS.textContent || '').trim() && getComputedStyle(idS).display !== 'none');
      const av = document.querySelector('#id_p, #id_h img.id_avatar, #id_a img, #mHeader img.id_avatar, #hb_p img.hb_pimg');
      const rawAv = (av && av.src) ? av.src.trim() : '';
      const avVis = !!(av && getComputedStyle(av).display !== 'none');
      const domAvSrc = (rawAv.startsWith('http://') || rawAv.startsWith('https://')) && avVis && !/anon_200px/i.test(rawAv) ? rawAv : '';
      const avSrc = domAvSrc || hbMeta.avatar;
      const hdrScope = document.querySelectorAll('#id_h a, #id_d a, #b_header a, #mHeader a, #HBContent a');
      const signOutA = [...hdrScope].find(a => a.href && (/\/fd\/auth\/signout/i.test(a.href) || /sign\s*out/i.test(a.textContent || '')) && !a.href.startsWith('javascript:'));
      const hasRwPoints = !!((document.getElementById('nanami-bing-rewards-txt')?.textContent || '').trim());
      const signedIn = !idSVis && !!(avSrc || signOutA || hasRwPoints || (hbMeta.loaded && hbMeta.signedIn));
      const acctName = hbMeta.name || '';
      const sig = signedIn ? ('in|' + avSrc + '|' + acctName) : 'out';
      if (acctBtn.dataset.sig !== sig) {
        acctBtn.dataset.sig = sig;
        if (signedIn) {
          if (avSrc) { acctBtn.classList.add('has-avatar'); acctBtn.innerHTML = '<img alt="Account"/>'; acctBtn.querySelector('img').src = avSrc; }
          else { acctBtn.classList.remove('has-avatar'); acctBtn.textContent = acctName ? acctName.slice(0, 12) : 'Account'; }
          acctMenu.innerHTML =
            '<a class="nb-acct-item" href="https://rewards.bing.com/">Microsoft Rewards</a>' +
            '<a class="nb-acct-item" href="https://account.microsoft.com/">Manage account</a>' +
            '<a class="nb-acct-item danger" id="nanami-bing-signout" href="#signout">Sign out</a>';
          const soBtn = document.getElementById('nanami-bing-signout');
          if (soBtn) {
            soBtn.addEventListener('click', (ev) => {
              ev.preventDefault();
              acctMenu.classList.remove('open');
              if (hbMeta.signOutHref) { location.href = hbMeta.signOutHref; return; }
              const findSo = () => [...document.querySelectorAll('#id_h a, #id_d a, #b_header a, #mHeader a, #HBContent a')].find(x =>
                x.href && (/\/fd\/auth\/signout/i.test(x.href) || /sign\s*out/i.test(x.textContent || '')) && !x.href.startsWith('javascript:')
              );
              const ex = findSo();
              if (ex) { location.href = ex.href; return; }
              const idl = document.getElementById('id_l') || document.getElementById('mHamburger');
              if (idl) { try { idl.click(); } catch {} }
              let tries = 0;
              const poll = setInterval(() => {
                tries++;
                const f = findSo();
                if (f) { clearInterval(poll); location.href = f.href; return; }
                if (tries >= 8) {
                  clearInterval(poll);
                  location.href = 'https://login.microsoftonline.com/consumers/oauth2/v2.0/logout?post_logout_redirect_uri=' + encodeURIComponent(location.href);
                }
              }, 60);
            });
          }
        } else {
          acctBtn.classList.remove('has-avatar');
          acctBtn.textContent = 'Sign in';
          acctMenu.classList.remove('open');
        }
      }
    }
    const qEl = document.getElementById('nanami-bing-query-txt');
    const rawQ = (getQuery() || '').trim();
    if (qEl) qEl.textContent = rawQ || 'Search the web';
    const row = document.getElementById('nanami-bing-tabs');
    if (row) {
      const q = encodeURIComponent(rawQ);
      const params = new URLSearchParams(location.search);
      const activeKey = isImages ? 'images' : (isVideos ? 'videos' : (params.get('webscp') === '1' ? 'web' : 'all'));
      const items = [
        { k: 'all', l: 'All', h: location.origin + '/search?q=' + q + '&FORM=HDRSC1' },
        { k: 'web', l: 'Web', h: location.origin + '/search?q=' + q + '&webscp=1&FORM=HDRWSC' },
        { k: 'images', l: 'Images', h: location.origin + '/images/search?q=' + q + '&FORM=HDRSC3' },
        { k: 'videos', l: 'Videos', h: location.origin + '/videos/search?q=' + q + '&FORM=HDRSC4' }
      ];
      if (row.dataset.sig !== activeKey + '|' + q) {
        row.dataset.sig = activeKey + '|' + q;
        row.textContent = '';
        for (const it of items) {
          const a = document.createElement('a');
          a.className = 'nb-tab' + (it.k === activeKey ? ' active' : '');
          a.href = it.h;
          a.textContent = it.l;
          row.appendChild(a);
        }
      }
    }
  };

  syncTheme();
  if (!document.getElementById('nanami-better-bing-style')) {
    const st = document.createElement('style');
    st.id = 'nanami-better-bing-style';
    st.textContent = CSS_TEXT;
    (document.head || root).appendChild(st);
  }
  if (document.body && !document.getElementById('nanami-bing-bar')) {
    const bar = document.createElement('header');
    bar.id = 'nanami-bing-bar';
    const hintText = window.innerWidth >= 600
      ? 'Tap here or use the address button on the sidebar'
      : 'Search with a two-finger tap to open the menu';
    bar.innerHTML =
      '<div class="nb-m-top">' +
        '<button type="button" id="nanami-bing-searchbar" class="nb-m-hint" aria-label="Search or enter address">' +
          '<span id="nanami-bing-query-txt" class="nb-m-query"></span>' +
          '<span class="nb-m-sub">' + hintText + '</span>' +
        '</button>' +
        '<div class="nb-m-actions">' +
          '<a id="nanami-bing-rewards" href="https://rewards.bing.com/">&#9733; <span id="nanami-bing-rewards-txt"></span></a>' +
          '<button type="button" id="nanami-bing-account">Sign in</button>' +
          '<div id="nanami-bing-acct-menu"></div>' +
        '</div>' +
      '</div>' +
      '<nav id="nanami-bing-tabs"></nav>';
    document.body.insertBefore(bar, document.body.firstChild);
    root.classList.remove('nb-has-challenge');
    root.classList.add('nb-ready');
    syncBarHeight();
    if (!window.__nbBarResizeBound) {
      window.__nbBarResizeBound = true;
      window.addEventListener('resize', syncBarHeight);
      if (window.ResizeObserver) {
        try { new ResizeObserver(syncBarHeight).observe(bar); } catch {}
      }
    }

    const sbBtn = document.getElementById('nanami-bing-searchbar');
    if (sbBtn) {
      sbBtn.addEventListener('click', e => {
        e.preventDefault();
        e.stopPropagation();
        try {
          if (window.NanamiUi && typeof window.NanamiUi.openSpotlight === 'function') {
            window.NanamiUi.openSpotlight();
          }
        } catch {}
      });
    }

    const acctBtn = document.getElementById('nanami-bing-account');
    const acctMenu = document.getElementById('nanami-bing-acct-menu');
    acctBtn.addEventListener('click', e => {
      e.stopPropagation();
      if ((acctBtn.dataset.sig || '').startsWith('in|')) acctMenu.classList.toggle('open');
      else location.href = hbMeta.signInHref || (location.origin + '/fd/auth/signin/v2?action=interactive&provider=windows_live_id&src=EXPLICIT&device=mobile&return_url=' + encodeURIComponent(location.href));
    });
    document.addEventListener('click', e => { if (!acctMenu.contains(e.target) && e.target !== acctBtn) acctMenu.classList.remove('open'); });
  }
  const keepSameWindow = () => {
    document.querySelectorAll('a[target="_blank"], a[target="_new"]').forEach(a => {
      if (!a.closest('#nanami-bing-bar')) a.removeAttribute('target');
    });
  };
  if (!window.__nbSameWinClick) {
    window.__nbSameWinClick = true;
    document.addEventListener('click', (e) => {
      const a = e.target && e.target.closest ? e.target.closest('a[href]') : null;
      if (!a || a.closest('#nanami-bing-bar')) return;
      const t = (a.getAttribute('target') || '').toLowerCase();
      if (t === '_blank' || t === '_new') a.removeAttribute('target');
    }, true);
  }
  syncMeta();
  keepSameWindow();
  scrubHaze();
  let userTouched = false;
  window.addEventListener('touchstart', () => { userTouched = true; }, { passive: true, once: true });
  const resetTop = () => { if (!userTouched && window.scrollY > 0 && window.scrollY < 320) window.scrollTo(0, 0); };
  window.scrollTo(0, 0);
  const veil = document.getElementById('nanami-bing-veil');
  if (veil) { veil.style.opacity = '0'; setTimeout(() => { try { veil.remove(); } catch {} }, 180); }
  window.__nbOnPageFinished = () => {
    if (isChallengePage()) { teardownForChallenge(); return; }
    syncTheme();
    syncMeta();
    keepSameWindow();
    scrubHaze();
    setTimeout(autoExpandShowMore, 350);
    setTimeout(autoExpandShowMore, 1000);
    setTimeout(autoExpandShowMore, 2200);
    setTimeout(autoExpandShowMore, 3800);
  };
  setTimeout(() => { syncTheme(); syncMeta(); keepSameWindow(); scrubHaze(); resetTop(); }, 180);
  setTimeout(() => { syncTheme(); syncMeta(); keepSameWindow(); scrubHaze(); resetTop(); }, 500);
  setTimeout(() => { syncTheme(); syncMeta(); keepSameWindow(); scrubHaze(); }, 1100);
  setTimeout(autoExpandShowMore, 2000);
  setTimeout(autoExpandShowMore, 3500);
  if (document.readyState !== 'complete') {
    window.addEventListener('load', () => { window.__nbOnPageFinished(); }, { once: true });
  }
  if (document.body) {
    if (!window.__nbViewerLockBound) {
      window.__nbViewerLockBound = true;
      window.addEventListener('popstate', () => { syncImageViewerState(); setTimeout(syncImageViewerState, 80); });
      document.addEventListener('click', () => { setTimeout(syncImageViewerState, 60); setTimeout(syncImageViewerState, 280); }, true);
    }
    let moTimer = 0;
    new MutationObserver(() => {
      if (moTimer) return;
      moTimer = setTimeout(() => { moTimer = 0; if (isChallengePage()) { teardownForChallenge(); return; } syncImageViewerState(); keepSameWindow(); scrubHaze(); syncMeta(); }, 220);
    }).observe(document.body, { childList: true, subtree: true, attributes: true, attributeFilter: ['data-is-ready', 'data-init', 'aria-expanded'] });
  }
})();
"""
