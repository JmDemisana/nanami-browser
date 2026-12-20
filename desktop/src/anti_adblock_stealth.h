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

} // namespace nanami
