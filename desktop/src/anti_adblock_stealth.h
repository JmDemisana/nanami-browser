#pragma once

namespace nanami {

inline const wchar_t* kNanamiAntiAdblockStealthScript = LR"JS((() => {
  if (window.__nanamiStealthBooted) return;
  window.__nanamiStealthBooted = true;
  const host = (location.hostname || '').toLowerCase();
  if (/(^|\.)(accounts\.google\.|login\.microsoftonline\.com|login\.live\.com|account\.live\.com|account\.microsoft\.com|paypal\.com|stripe\.com|apple\.com|youtube\.com|youtu\.be)/.test(host)) return;

  const isActive = () => window.__nanamiAntiAdblockStealth !== false && window.__nanamiShieldPaused !== true;

  const installStubs = () => {
    if (!isActive()) return;
    try {
      const defineFlag = (k, v) => {
        try {
          Object.defineProperty(window, k, { configurable: true, enumerable: true, get: () => v, set: () => {} });
        } catch {
          try { window[k] = v; } catch {}
        }
      };
      defineFlag('canRunAds', true);
      defineFlag('isAdBlockActive', false);
      defineFlag('adBlockDetected', false);
      defineFlag('adblock', false);
      defineFlag('google_ad_status', 1);

      if (!window.adsbygoogle) {
        window.adsbygoogle = { loaded: true, push() { return 0; } };
      } else if (Array.isArray(window.adsbygoogle)) {
        try { window.adsbygoogle.loaded = true; } catch {}
      }

      const noopFab = {
        on(detected, fn) { if (!detected && typeof fn === 'function') { try { setTimeout(fn, 0); } catch {} } return this; },
        onDetected() { return this; },
        onNotDetected(fn) { if (typeof fn === 'function') { try { setTimeout(fn, 0); } catch {} } return this; },
        check() { return false; },
        emitEvent() { return this; },
        clearEvent() { return this; },
        setOption() { return this; }
      };
      function FakeAdBlockCtor() { return noopFab; }
      FakeAdBlockCtor.prototype = noopFab;
      for (const name of ['FuckAdBlock', 'BlockAdBlock']) {
        if (!window[name]) { try { window[name] = FakeAdBlockCtor; } catch {} }
      }
      for (const name of ['fuckAdBlock', 'blockAdBlock', 'sniffAdBlock']) {
        if (!window[name]) { try { window[name] = noopFab; } catch {} }
      }

      // On AdShrink (adshnk.com / adshrink.it), intercept ad-only window.open popups so
      // no ad windows spawn while Step 2 / 2c_freemium checks still see an open tab handle.
      if (/(^|\.)(adshnk\.com|adshrink\.it)$/.test(host) && !window.__nanamiOpenPatched) {
        window.__nanamiOpenPatched = true;
        const origOpen = window.open;
        const AD_POPUP_RE = /(?:^|\/\/)(?:[^/]+\.)?(nullrefer\.ir|t5rtfgvb\.pro|search\.bergfried\.tech|networkloop\.xyz|adtogametrk\.com|azpresearch\.club|mightreservoir\.com|rotation\.ads-not-by-this-site\.de|af\.xdock\.co|free-content\.pro|best-links\.org)(?:[/?#]|$)|(?:anchoreth\.com|adshnk\.com)\/nor-r\.html/i;
        window.open = function(url) {
          try {
            const u = typeof url === 'string' ? url : String(url || '');
            if (isActive() && AD_POPUP_RE.test(u)) {
              return { closed: false, focus() {}, blur() {}, close() { this.closed = true; } };
            }
          } catch {}
          return origOpen.apply(this, arguments);
        };
      }
    } catch {}
  };

  installStubs();

  const BAIT_SEL = '.adsbox, #adsbox, .pub_300x250, .pub_300x250m, .pub_728x90, .textAd, .text_ad, .text-ad, [data-ad-bait]';
  const NAG_RE = /(disable|turn off|pause|whitelist|allowlist).{0,40}(ad\s?block|adblocker|ads)|ad\s?blocker\s+detected|we\s+noticed\s+you.{0,12}using\s+an?\s+ad\s?block|please\s+support\s+us\s+by\s+disabling/i;

  const sweepStealth = () => {
    if (!isActive()) return;
    try {
      // 1. Keep empty bait elements at 1x1 offscreen (offsetHeight > 0, display: block) so detectors never trip
      document.querySelectorAll(BAIT_SEL).forEach((el) => {
        if (!el || el.dataset.nanamiBaitOk === '1') return;
        if (el.querySelector('img, iframe, video, a[href]')) return;
        if (el.offsetHeight === 0 || (window.getComputedStyle && window.getComputedStyle(el).display === 'none')) {
          el.dataset.nanamiBaitOk = '1';
          el.style.setProperty('display', 'block', 'important');
          el.style.setProperty('visibility', 'hidden', 'important');
          el.style.setProperty('opacity', '0', 'important');
          el.style.setProperty('pointer-events', 'none', 'important');
          el.style.setProperty('position', 'absolute', 'important');
          el.style.setProperty('left', '-9999px', 'important');
          el.style.setProperty('width', '1px', 'important');
          el.style.setProperty('height', '1px', 'important');
        }
      });

      // 2. Dismiss Funding Choices / Admiral / generic anti-adblock modal walls & unlock page scroll
      const candidates = document.querySelectorAll('.fc-ab-root, .fc-dialog-overlay, [class*="adblock" i], [id*="adblock" i], [class*="admiral" i], [role="dialog"], [role="alertdialog"]');
      let unlocked = false;
      for (const el of candidates) {
        if (!el || el.id === 'nanami-elmod-host') continue;
        if (el.classList && (el.classList.contains('fc-ab-root') || el.classList.contains('fc-dialog-overlay'))) {
          el.style.setProperty('display', 'none', 'important');
          unlocked = true;
          continue;
        }
        const st = window.getComputedStyle ? window.getComputedStyle(el) : null;
        if (!st || st.display === 'none') continue;
        const isOverlay = (st.position === 'fixed' || st.position === 'sticky' || el.getAttribute('role') === 'dialog' || el.getAttribute('role') === 'alertdialog');
        if (!isOverlay) continue;
        const txt = (el.innerText || '').trim();
        if (!txt || txt.length > 900) continue;
        if (NAG_RE.test(txt)) {
          el.style.setProperty('display', 'none', 'important');
          el.style.setProperty('visibility', 'hidden', 'important');
          el.style.setProperty('pointer-events', 'none', 'important');
          unlocked = true;
        }
      }
      if (unlocked) {
        if (document.documentElement) document.documentElement.style.setProperty('overflow', 'auto', 'important');
        if (document.body) document.body.style.setProperty('overflow', 'auto', 'important');
      }
    } catch {}
  };

  if (document.readyState === 'loading') {
    document.addEventListener('DOMContentLoaded', sweepStealth, { once: true });
  } else {
    sweepStealth();
  }
  let moT = 0;
  const mo = new MutationObserver(() => {
    if (!isActive() || moT) return;
    moT = setTimeout(() => { moT = 0; sweepStealth(); }, 180);
  });
  const startMo = () => {
    if (document.documentElement) mo.observe(document.documentElement, { childList: true, subtree: true });
  };
  startMo();
  document.addEventListener('DOMContentLoaded', startMo, { once: true });
})();)JS";

inline const wchar_t* kNanamiAlwaysFocusScript = LR"JS((() => {
  if (window.__nanamiAlwaysFocusBooted) return;
  window.__nanamiAlwaysFocusBooted = true;

  const isOn = () => window.__nanamiAlwaysInFocus === true;

  const origHiddenDesc = Object.getOwnPropertyDescriptor(Document.prototype, 'hidden') || Object.getOwnPropertyDescriptor(document, 'hidden');
  const origVisDesc = Object.getOwnPropertyDescriptor(Document.prototype, 'visibilityState') || Object.getOwnPropertyDescriptor(document, 'visibilityState');
  const origWebkitHiddenDesc = Object.getOwnPropertyDescriptor(Document.prototype, 'webkitHidden');
  const origWebkitVisDesc = Object.getOwnPropertyDescriptor(Document.prototype, 'webkitVisibilityState');
  const origHasFocus = Document.prototype.hasFocus;

  try {
    Object.defineProperty(Document.prototype, 'hidden', {
      configurable: true,
      get() {
        if (isOn()) return false;
        return origHiddenDesc && origHiddenDesc.get ? origHiddenDesc.get.call(this) : false;
      }
    });
  } catch {}
  try {
    Object.defineProperty(Document.prototype, 'visibilityState', {
      configurable: true,
      get() {
        if (isOn()) return 'visible';
        return origVisDesc && origVisDesc.get ? origVisDesc.get.call(this) : 'visible';
      }
    });
  } catch {}
  try {
    Object.defineProperty(Document.prototype, 'webkitHidden', {
      configurable: true,
      get() {
        if (isOn()) return false;
        return origWebkitHiddenDesc && origWebkitHiddenDesc.get ? origWebkitHiddenDesc.get.call(this) : false;
      }
    });
  } catch {}
  try {
    Object.defineProperty(Document.prototype, 'webkitVisibilityState', {
      configurable: true,
      get() {
        if (isOn()) return 'visible';
        return origWebkitVisDesc && origWebkitVisDesc.get ? origWebkitVisDesc.get.call(this) : 'visible';
      }
    });
  } catch {}
  try {
    if (typeof origHasFocus === 'function') {
      Document.prototype.hasFocus = function() {
        if (isOn()) return true;
        return origHasFocus.apply(this, arguments);
      };
    }
  } catch {}

  const blockIfOn = (e) => {
    if (!isOn()) return;
    // Allow internal input/textarea blur inside the page itself; block window/document focus-loss & visibility broadcasts
    if (e.type === 'blur' && e.target && e.target !== window && e.target !== document) return;
    e.stopImmediatePropagation();
  };
  for (const ev of ['visibilitychange', 'webkitvisibilitychange', 'blur', 'pagehide', 'freeze']) {
    window.addEventListener(ev, blockIfOn, true);
    document.addEventListener(ev, blockIfOn, true);
  }
})();)JS";

inline const wchar_t* kNanamiSkipTimersScript = LR"JS((() => {
  if (window.__nanamiSkipTimersBooted) return;
  window.__nanamiSkipTimersBooted = true;
  const host = (location.hostname || '').toLowerCase();
  if (!host || /^(localhost|127\.0\.0\.1|\[::1\])$/.test(host)) return;
  if (/(^|\.)(google\.|youtube\.com|youtu\.be|gmail\.com|microsoft\.com|microsoftonline\.com|live\.com|outlook\.com|office\.com|bing\.com|github\.com|gitlab\.com|discord\.com|facebook\.com|messenger\.com|instagram\.com|twitter\.com|x\.com|reddit\.com|twitch\.tv|netflix\.com|spotify\.com|apple\.com|icloud\.com|paypal\.com|stripe\.com|amazon\.|cloudflare\.com|hcaptcha\.com|recaptcha\.net|steampowered\.com|epicgames\.com|ubisoft\.com)$/.test(host)) return;

  const isActive = () => window.__nanamiSkipTimers === true && window.__nanamiShieldPaused !== true;

  const CHALLENGE_TITLE_RE = /just a moment|attention required|verify you are human|checking your browser/i;
  const CHALLENGE_SEL = 'iframe[src*="challenges.cloudflare.com"],iframe[src*="recaptcha/api2/bframe"],iframe[src*="recaptcha/enterprise/bframe"],iframe[src*="hcaptcha.com"],.cf-turnstile,#turnstile-wrapper,.h-captcha,altcha-widget';
  const isActuallyVisible = (el) => {
    try {
      if (!el || !el.getBoundingClientRect) return false;
      const r = el.getBoundingClientRect();
      if (r.width < 10 || r.height < 10) return false;
      const vw = window.innerWidth || (document.documentElement ? document.documentElement.clientWidth : 0) || 0;
      const vh = window.innerHeight || (document.documentElement ? document.documentElement.clientHeight : 0) || 0;
      if (vw > 0 && vh > 0 && (r.right <= 0 || r.bottom <= 0 || r.left >= vw || r.top >= vh)) return false;
      let cur = el;
      for (let d = 0; cur && cur !== document.documentElement && d < 8; d++) {
        const cs = window.getComputedStyle ? window.getComputedStyle(cur) : null;
        if (cs) {
          if (cs.display === 'none' || cs.visibility === 'hidden' || cs.visibility === 'collapse') return false;
          const op = parseFloat(cs.opacity);
          if (!Number.isNaN(op) && op <= 0.05) return false;
          if (cs.pointerEvents === 'none') return false;
        }
        cur = cur.parentElement;
      }
      return true;
    } catch { return false; }
  };
  const hasVisibleChallenge = () => {
    try {
      if (CHALLENGE_TITLE_RE.test(document.title || '')) return true;
      const els = document.querySelectorAll(CHALLENGE_SEL);
      for (let i = 0; i < els.length; i++) {
        if (isActuallyVisible(els[i])) return true;
      }
    } catch {}
    return false;
  };

  const TIMER_CLUE_RE = /countdown|count_down|timeleft|time_left|seconds?|remaining|wait|unlock|get\s*link|please\s*wait|disabled|removeAttribute|clearInterval|proceed|continue|counter|redirect|download|btn|button|innerText|textContent|innerHTML|--|-=\s*1|\bsec\b|\bcd\b/i;
  const SAFE_EXCLUDE_RE = /captcha|turnstile|recaptcha|hcaptcha|altcha|heartbeat|keepalive|reconnect|websocket|session|logout|autosave|telemetry|analytics|gtag|clarity|sentry|trackjs|snackbar|tooltip/i;
  const WAIT_UI_RE = /please\s+wait|wait\s+\d+|\d+\s*(sec|second|seconds|s\b)|countdown|generating\s+link|preparing\s+(your\s+)?(link|download)|unlock(ing)?\s+in/i;

  const pageHasWaitUi = () => {
    try {
      const disabledBtns = document.querySelectorAll('button[disabled], input[disabled], a.disabled, [aria-disabled="true"]');
      for (let i = 0; i < disabledBtns.length && i < 12; i++) {
        const t = (disabledBtns[i].innerText || disabledBtns[i].value || '').trim();
        if (t && t.length <= 80 && WAIT_UI_RE.test(t)) return true;
      }
      const txt = (document.body && document.body.innerText ? document.body.innerText : '').slice(0, 2500);
      return WAIT_UI_RE.test(txt);
    } catch { return false; }
  };

  const origSetTimeout = window.setTimeout;
  const origSetInterval = window.setInterval;
  const origClearInterval = window.clearInterval;

  const intervalRemap = new Map();
  const timeoutBudget = new Map();

  const fnSource = (fn) => {
    if (typeof fn === 'string') return fn;
    if (typeof fn === 'function') {
      try { return Function.prototype.toString.call(fn); } catch { return ''; }
    }
    return '';
  };

  const shouldAccelerate = (src, delay, isInterval) => {
    if (!Number.isFinite(delay)) return false;
    if (SAFE_EXCLUDE_RE.test(src)) return false;
    if (isInterval) {
      if (delay < 400 || delay > 2500) return false;
      if (TIMER_CLUE_RE.test(src)) return true;
      return delay >= 800 && delay <= 1200 && pageHasWaitUi();
    }
    if (delay < 500 || delay > 120000) return false;
    if (TIMER_CLUE_RE.test(src)) return true;
    return delay >= 2000 && delay <= 60000 && pageHasWaitUi();
  };

  try {
    window.setInterval = function(fn, delay) {
      const args = Array.prototype.slice.call(arguments, 2);
      const ms = Number(delay) || 0;
      if (!isActive() || hasVisibleChallenge()) {
        return origSetInterval.apply(this, arguments);
      }
      const src = fnSource(fn);
      if (!shouldAccelerate(src, ms, true)) {
        return origSetInterval.apply(this, arguments);
      }
      let ticks = 0;
      let publicId = 0;
      const invoke = () => {
        if (typeof fn === 'function') fn.apply(window, args);
        else if (typeof fn === 'string') { try { (0, eval)(fn); } catch {} }
      };
      const wrapped = () => {
        ticks++;
        invoke();
        if (ticks >= 360 || !isActive() || hasVisibleChallenge()) {
          const curReal = intervalRemap.get(publicId);
          if (curReal !== undefined) {
            origClearInterval.call(window, curReal);
            const slowId = origSetInterval.call(window, invoke, ms);
            intervalRemap.set(publicId, slowId);
          }
        }
      };
      publicId = origSetInterval.call(this, wrapped, 15);
      intervalRemap.set(publicId, publicId);
      return publicId;
    };

    window.clearInterval = function(id) {
      const realId = intervalRemap.get(id);
      if (realId !== undefined) {
        intervalRemap.delete(id);
        return origClearInterval.call(this, realId);
      }
      return origClearInterval.apply(this, arguments);
    };

    window.setTimeout = function(fn, delay) {
      const ms = Number(delay) || 0;
      if (!isActive() || hasVisibleChallenge()) {
        return origSetTimeout.apply(this, arguments);
      }
      const src = fnSource(fn);
      if (!shouldAccelerate(src, ms, false)) {
        return origSetTimeout.apply(this, arguments);
      }
      const sig = src.slice(0, 120) + '|' + ms;
      const now = Date.now();
      let entry = timeoutBudget.get(sig);
      if (!entry || (now - entry.last) > 15000) {
        entry = { count: 0, last: now };
        if (timeoutBudget.size > 120) timeoutBudget.clear();
        timeoutBudget.set(sig, entry);
      }
      if (entry.count >= 90) {
        return origSetTimeout.apply(this, arguments);
      }
      entry.count++;
      entry.last = now;
      const nextArgs = Array.prototype.slice.call(arguments);
      nextArgs[1] = (ms <= 1500) ? 25 : 50;
      return origSetTimeout.apply(this, nextArgs);
    };
  } catch {}
})();)JS";

} // namespace nanami
