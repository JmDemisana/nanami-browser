package io.maru.nanamibrowser.ui

import android.net.Uri

internal fun isBetterBingUrl(url: String?): Boolean {
    if (url.isNullOrBlank()) return false
    val uri = runCatching { Uri.parse(url) }.getOrNull() ?: return false
    val host = uri.host?.lowercase().orEmpty()
    val path = uri.path?.lowercase().orEmpty()
    if (host != "bing.com" && !host.endsWith(".bing.com")) return false
    return path == "/search" ||
        path.startsWith("/search/") ||
        path.startsWith("/images/search") ||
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
  const host = (location.hostname || '').toLowerCase();
  const path = (location.pathname || '').toLowerCase();
  if (!/(^|\.)bing\.com$/.test(host)) return;
  if (!(path === '/search' || path.startsWith('/search/') || path.startsWith('/images/search') || path.startsWith('/videos/search') || (path === '/videos' && location.search.includes('q=')))) return;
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
  if (window.__nanamiBetterBingMobile) return;
  const host = (location.hostname || '').toLowerCase();
  const path = (location.pathname || '').toLowerCase();
  if (!/(^|\.)bing\.com$/.test(host)) return;
  const isWeb = path === '/search' || path.startsWith('/search/');
  const isImages = path.startsWith('/images/search');
  const isVideos = path.startsWith('/videos/search') || (path === '/videos' && location.search.includes('q='));
  if (!isWeb && !isImages && !isVideos) return;
  const root = document.documentElement;
  if (!root || !document.body) return;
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
html.nanami-bing-dark, html.nanami-bing-dark body, html.nanami-bing-dark .b_dark {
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
}
html, body {
  max-width: 100vw !important;
  min-width: 0 !important;
  overflow-x: clip !important;
  background: var(--nb-bg) !important;
}
#b_header, #mHeader, .b_header, #b_hbg, header[role="banner"]:not(#nanami-bing-bar) {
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
  position: sticky !important;
  top: 0 !important;
  z-index: 99990 !important;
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
}
.nb-m-wrap {
  position: relative !important;
  flex: 1 1 0% !important;
  min-width: 0 !important;
}
.nb-m-box {
  display: flex !important;
  align-items: center !important;
  gap: 6px !important;
  height: 42px !important;
  padding: 0 6px 0 12px !important;
  border-radius: 999px !important;
  background: var(--nb-surface) !important;
  border: 1px solid var(--nb-border) !important;
}
.nb-m-box:focus-within { border-color: var(--nb-accent) !important; }
#nanami-bing-input {
  flex: 1 1 0% !important;
  min-width: 0 !important;
  width: 100% !important;
  height: 100% !important;
  border: 0 !important;
  outline: 0 !important;
  background: transparent !important;
  color: var(--nb-text) !important;
  font-size: 15px !important;
  padding: 0 !important;
}
.nb-m-clear {
  display: none !important;
  align-items: center !important;
  justify-content: center !important;
  width: 28px !important;
  height: 28px !important;
  border-radius: 50% !important;
  border: 0 !important;
  background: transparent !important;
  color: var(--nb-muted) !important;
  font-size: 18px !important;
}
.nb-m-clear.show { display: inline-flex !important; }
.nb-m-go {
  display: inline-flex !important;
  align-items: center !important;
  justify-content: center !important;
  width: 32px !important;
  height: 32px !important;
  border-radius: 50% !important;
  border: 0 !important;
  background: var(--nb-accent) !important;
  color: #fff !important;
  flex: 0 0 auto !important;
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
.b_ad, .b_adTop, .b_adBottom, .b_adLastChild, #b_fdbk, .fdbk_thmb, #bnp_container { display: none !important; }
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
  overflow: hidden !important;
}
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
`;

  const syncTheme = () => {
    const b = document.body;
    const bodyDark = (b && b.classList.contains('b_dark')) || root.classList.contains('b_dark');
    const bodyLight = b && (b.classList.contains('b_light') || b.classList.contains('b_white'));
    const isDark = bodyDark || (!bodyLight && (!window.matchMedia || window.matchMedia('(prefers-color-scheme: dark)').matches));
    root.classList.toggle('nanami-bing-dark', !!isDark);
  };

  const getQuery = () => {
    const ni = document.getElementById('sb_form_q');
    if (ni && ni.value && ni.value.trim()) return ni.value;
    try { return new URLSearchParams(location.search).get('q') || ''; } catch { return ''; }
  };

  const submitBing = (raw) => {
    const q = (raw || '').trim();
    if (!q) return;
    const f = document.getElementById('sb_form');
    const ni = document.getElementById('sb_form_q');
    if (f && ni) {
      try { ni.value = q; ni.dispatchEvent(new Event('input', { bubbles: true })); f.submit(); return; } catch {}
    }
    const base = isImages ? '/images/search' : (isVideos ? '/videos/search' : '/search');
    location.href = 'https://www.bing.com' + base + '?q=' + encodeURIComponent(q) + '&form=QBLH';
  };

  const isMud = (r, g, b) => r >= 16 && r <= 48 && Math.abs(r - g) <= 6 && Math.abs(g - b) <= 6;
  const scrubHaze = () => {
    if (!root.classList.contains('nanami-bing-dark')) return;
    document.querySelectorAll('#b_topw div, #b_topw span, #b_content div, #b_content section').forEach((el) => {
      if (el.dataset.nbScrubbed === '1' || el.closest('#nanami-bing-bar')) return;
      const cs = getComputedStyle(el);
      const inCard = !!el.closest('#b_results > li.b_algo, #b_results > li.b_ans, #b_context > li');
      const hex = inCard ? '#15171f' : '#0d0e12';
      const rgba0 = inCard ? 'rgba(21,23,31,0)' : 'rgba(13,14,18,0)';
      const bgi = cs.backgroundImage || '';
      if (bgi.includes('gradient') && /rgb\(\s*(1[6-9]|[234]\d)\s*,|rgba\(\s*(1[6-9]|[234]\d)\s*,|#1[6-9a-f]|#2[0-9a-f]/i.test(bgi)) {
        el.style.setProperty('background-image', 'linear-gradient(to bottom, ' + rgba0 + ' 0%, ' + hex + ' 88%)', 'important');
        el.dataset.nbScrubbed = '1';
      } else {
        const m = (cs.backgroundColor || '').match(/^rgba?\(\s*(\d+),\s*(\d+),\s*(\d+)(?:,\s*([0-9.]+))?\s*\)$/);
        if (m && (m[4] === undefined ? 1 : +m[4]) >= 0.45 && isMud(+m[1], +m[2], +m[3]) && !el.matches('button,input,a,.b_algo,.b_ans')) {
          if (el.closest('#b_topw') || (m[4] !== undefined && +m[4] < 0.99)) {
            el.style.setProperty('background-color', hex, 'important');
            el.dataset.nbScrubbed = '1';
          }
        }
      }
    });
  };

  const syncMeta = () => {
    const rwPill = document.getElementById('nanami-bing-rewards');
    const rwTxt = document.getElementById('nanami-bing-rewards-txt');
    if (rwPill && rwTxt) {
      const rc = document.getElementById('id_rc') || document.getElementById('rh_rwm') || document.querySelector('.points-container') || document.getElementById('id_rh_w');
      const m = ((rc ? rc.textContent : '') || '').match(/\d[\d,]*/);
      if (m && m[0]) { rwTxt.textContent = m[0]; rwPill.classList.add('show'); }
    }
    const acctBtn = document.getElementById('nanami-bing-account');
    const acctMenu = document.getElementById('nanami-bing-acct-menu');
    if (acctBtn && acctMenu) {
      const av = document.querySelector('#id_p, .id_avatar, #id_a img');
      const avSrc = (av && av.src && !av.src.startsWith('data:image/gif')) ? av.src : '';
      const signOutA = [...document.querySelectorAll('a')].find(a => /sign\s*out/i.test(a.textContent || '') || (a.href || '').includes('/signout'));
      const signedIn = !!(avSrc || signOutA);
      const sig = signedIn ? ('in|' + avSrc) : 'out';
      if (acctBtn.dataset.sig !== sig) {
        acctBtn.dataset.sig = sig;
        if (signedIn) {
          if (avSrc) { acctBtn.classList.add('has-avatar'); acctBtn.innerHTML = '<img alt="Account"/>'; acctBtn.querySelector('img').src = avSrc; }
          else { acctBtn.classList.remove('has-avatar'); acctBtn.textContent = 'Account'; }
          acctMenu.innerHTML =
            '<a class="nb-acct-item" href="https://rewards.bing.com/">Microsoft Rewards</a>' +
            '<a class="nb-acct-item" href="https://account.microsoft.com/">Manage account</a>' +
            '<a class="nb-acct-item danger" href="' + ((signOutA && signOutA.href) ? signOutA.href : 'https://www.bing.com/fd/auth/signout/v2?provider=windows_live_id') + '">Sign out</a>';
        } else {
          acctBtn.classList.remove('has-avatar');
          acctBtn.textContent = 'Sign in';
        }
      }
    }
    const row = document.getElementById('nanami-bing-tabs');
    if (row) {
      const q = encodeURIComponent(getQuery());
      const params = new URLSearchParams(location.search);
      const activeKey = isImages ? 'images' : (isVideos ? 'videos' : (params.get('webscp') === '1' ? 'web' : 'all'));
      const items = [
        { k: 'all', l: 'All', h: 'https://www.bing.com/search?q=' + q + '&FORM=HDRSC1' },
        { k: 'web', l: 'Web', h: 'https://www.bing.com/search?q=' + q + '&webscp=1&FORM=HDRWSC' },
        { k: 'images', l: 'Images', h: 'https://www.bing.com/images/search?q=' + q + '&FORM=HDRSC3' },
        { k: 'videos', l: 'Videos', h: 'https://www.bing.com/videos/search?q=' + q + '&FORM=HDRSC4' }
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
    bar.innerHTML =
      '<div class="nb-m-top">' +
        '<div class="nb-m-wrap">' +
          '<form class="nb-m-box" id="nanami-bing-form" autocomplete="off">' +
            '<input id="nanami-bing-input" type="search" placeholder="Search Bing..." autocomplete="off" />' +
            '<button type="button" class="nb-m-clear" id="nanami-bing-clear">&#215;</button>' +
            '<button type="submit" class="nb-m-go" aria-label="Search">&#128269;</button>' +
          '</form>' +
          '<div id="nanami-bing-ac"></div>' +
        '</div>' +
        '<div class="nb-m-actions">' +
          '<a id="nanami-bing-rewards" href="https://rewards.bing.com/">&#9733; <span id="nanami-bing-rewards-txt"></span></a>' +
          '<button type="button" id="nanami-bing-account">Sign in</button>' +
          '<div id="nanami-bing-acct-menu"></div>' +
        '</div>' +
      '</div>' +
      '<nav id="nanami-bing-tabs"></nav>';
    document.body.insertBefore(bar, document.body.firstChild);

    const form = document.getElementById('nanami-bing-form');
    const input = document.getElementById('nanami-bing-input');
    const clearBtn = document.getElementById('nanami-bing-clear');
    const acBox = document.getElementById('nanami-bing-ac');
    const acctBtn = document.getElementById('nanami-bing-account');
    const acctMenu = document.getElementById('nanami-bing-acct-menu');
    input.value = getQuery();
    const updClr = () => clearBtn.classList.toggle('show', input.value.length > 0);
    updClr();

    let acTimer = 0;
    input.addEventListener('input', () => {
      updClr();
      clearTimeout(acTimer);
      const q = input.value.trim();
      if (!q) { acBox.classList.remove('open'); return; }
      acTimer = setTimeout(() => {
        fetch('/osjson.aspx?query=' + encodeURIComponent(q)).then(r => r.json()).then(d => {
          const list = Array.isArray(d) && Array.isArray(d[1]) ? d[1].slice(0, 6) : [];
          acBox.textContent = '';
          if (!list.length) { acBox.classList.remove('open'); return; }
          list.forEach(s => {
            const b = document.createElement('button');
            b.type = 'button'; b.className = 'nb-ac-item'; b.textContent = s;
            b.addEventListener('mousedown', e => { e.preventDefault(); acBox.classList.remove('open'); submitBing(s); });
            acBox.appendChild(b);
          });
          acBox.classList.add('open');
        }).catch(() => {});
      }, 120);
    });
    input.addEventListener('blur', () => setTimeout(() => acBox.classList.remove('open'), 150));
    clearBtn.addEventListener('click', () => { input.value = ''; updClr(); acBox.classList.remove('open'); input.focus(); });
    form.addEventListener('submit', e => { e.preventDefault(); acBox.classList.remove('open'); submitBing(input.value); });
    acctBtn.addEventListener('click', e => {
      e.stopPropagation();
      if ((acctBtn.dataset.sig || '').startsWith('in|')) acctMenu.classList.toggle('open');
      else location.href = 'https://www.bing.com/fd/auth/signin?action=interactive&provider=windows_live_id&return_url=' + encodeURIComponent(location.href);
    });
    document.addEventListener('click', e => { if (!acctMenu.contains(e.target) && e.target !== acctBtn) acctMenu.classList.remove('open'); });
  }
  syncMeta();
  scrubHaze();
  const veil = document.getElementById('nanami-bing-veil');
  if (veil) { veil.style.opacity = '0'; setTimeout(() => { try { veil.remove(); } catch {} }, 180); }
  setTimeout(() => { syncTheme(); syncMeta(); scrubHaze(); }, 350);
  setTimeout(() => { syncTheme(); syncMeta(); scrubHaze(); }, 1100);
})();
"""
