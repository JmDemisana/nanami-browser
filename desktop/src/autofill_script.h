#pragma once

#include <string>

// Lightweight, zero-dependency, Shadow-DOM-isolated Smart Autofill + Login Capture engine
// for Nanami Browser. Plaintext passwords are NEVER pushed to the page until the user
// explicitly clicks an account in the inline picker or clicks Fill in Password Manager.
inline std::wstring BuildNanamiAutofillInitScript(bool useOsAutofill) {
    std::wstring js = LR"NANAMI_AF(
(() => {
  if (window.__nanamiAutofill) return;

  let enabled = )NANAMI_AF";
    js += useOsAutofill ? L"false;" : L"true;";
    js += LR"NANAMI_AF(
  let conditionalBlocked = false;
  let accounts = [];
  let lastFocused = null;
  let popupHost = null;
  let activeIdx = 0;
  let captured = { user: '', pass: '' };
  let lastSentSig = '';

  const origIsCond = (window.PublicKeyCredential && typeof window.PublicKeyCredential.isConditionalMediationAvailable === 'function')
    ? window.PublicKeyCredential.isConditionalMediationAvailable.bind(window.PublicKeyCredential)
    : null;
  if (origIsCond) {
    try {
      Object.defineProperty(window.PublicKeyCredential, 'isConditionalMediationAvailable', {
        configurable: true,
        writable: true,
        value: () => {
          if (enabled) {
            conditionalBlocked = true;
            return Promise.resolve(false);
          }
          return origIsCond();
        }
      });
    } catch {
      try {
        window.PublicKeyCredential.isConditionalMediationAvailable = () => {
          if (enabled) { conditionalBlocked = true; return Promise.resolve(false); }
          return origIsCond();
        };
      } catch {}
    }
  }
  const origProtoGet = (window.CredentialsContainer && window.CredentialsContainer.prototype && typeof window.CredentialsContainer.prototype.get === 'function')
    ? window.CredentialsContainer.prototype.get
    : null;
  if (origProtoGet) {
    try {
      Object.defineProperty(window.CredentialsContainer.prototype, 'get', {
        configurable: true,
        writable: true,
        value: function(options) {
          if (enabled && options && options.mediation === 'conditional') {
            conditionalBlocked = true;
            return Promise.reject(new DOMException('Conditional mediation disabled while In-app Password Autofill is active', 'NotAllowedError'));
          }
          return origProtoGet.apply(this, arguments);
        }
      });
    } catch {}
  } else if (navigator.credentials && typeof navigator.credentials.get === 'function') {
    const origCredGet = navigator.credentials.get.bind(navigator.credentials);
    try {
      navigator.credentials.get = function(options) {
        if (enabled && options && options.mediation === 'conditional') {
          conditionalBlocked = true;
          return Promise.reject(new DOMException('Conditional mediation disabled while In-app Password Autofill is active', 'NotAllowedError'));
        }
        return origCredGet.apply(this, arguments);
      };
    } catch {}
  }

  const syncInputWebauthnAttr = (el) => {
    if (!el || el.tagName !== 'INPUT') return;
    try {
      const ac = el.getAttribute('autocomplete');
      if (enabled) {
        if (ac && /\bwebauthn\b/i.test(ac)) {
          if (el.dataset && el.dataset.nbOrigAc === undefined) el.dataset.nbOrigAc = ac;
          const next = ac.replace(/\bwebauthn\b/ig, '').replace(/\s+/g, ' ').trim();
          if (next) el.setAttribute('autocomplete', next);
          else el.removeAttribute('autocomplete');
        }
      } else if (el.dataset && el.dataset.nbOrigAc !== undefined) {
        if (el.dataset.nbOrigAc) el.setAttribute('autocomplete', el.dataset.nbOrigAc);
        else el.removeAttribute('autocomplete');
        delete el.dataset.nbOrigAc;
      }
    } catch {}
  };
  const syncAllWebauthnAttrs = () => {
    try { document.querySelectorAll('input').forEach(syncInputWebauthnAttr); } catch {}
  };

  const isVisible = (el) => {
    if (!el || el.disabled || el.readOnly) return false;
    const t = (el.type || '').toLowerCase();
    if (t === 'hidden' || t === 'submit' || t === 'button' || t === 'checkbox' || t === 'radio' || t === 'file') return false;
    try {
      const cs = getComputedStyle(el);
      if (cs.display === 'none' || cs.visibility === 'hidden' || parseFloat(cs.opacity || '1') === 0) return false;
      const r = el.getBoundingClientRect();
      return r.width >= 24 && r.height >= 12;
    } catch {
      return false;
    }
  };

  const fieldMeta = (el) => (
    (el.name || '') + ' ' + (el.id || '') + ' ' + (el.placeholder || '') + ' ' +
    (el.getAttribute('aria-label') || '') + ' ' + (el.getAttribute('autocomplete') || '')
  ).toLowerCase();

  const isSearchInput = (el) => {
    const t = (el.type || '').toLowerCase();
    if (t === 'search') return true;
    const role = (el.getAttribute('role') || '').toLowerCase();
    if (role === 'searchbox') return true;
    const n = (el.name || '').toLowerCase();
    if (n === 'q' || n === 's' || n === 'query' || n === 'search') return true;
    const m = fieldMeta(el);
    if (/\b(search|query|filter|find)\b/.test(m) && !/\b(user|email|login|account|pass)\b/.test(m)) return true;
    if (el.closest && el.closest('[role="search"], form[action*="search" i]')) return true;
    return false;
  };

  const isPasswordInput = (el) => {
    if (!el || el.tagName !== 'INPUT') return false;
    const t = (el.type || '').toLowerCase();
    const ac = (el.getAttribute('autocomplete') || '').toLowerCase();
    return t === 'password' || ac.includes('current-password') || ac.includes('new-password');
  };

  const scoreUsernameInput = (el, nearForm) => {
    if (!el || el.tagName !== 'INPUT' || !isVisible(el) || isPasswordInput(el) || isSearchInput(el)) return -1;
    const t = (el.type || 'text').toLowerCase();
    if (t !== 'email' && t !== 'text' && t !== 'tel' && t !== '') return -1;
    const ac = (el.getAttribute('autocomplete') || '').toLowerCase();
    const m = fieldMeta(el);
    let score = 0;
    if (ac === 'username' || ac === 'email') score += 60;
    if (t === 'email') score += 45;
    if (/\b(user|username|email|e-mail|login|account|acct|identifier|handle|member|phone|userid|loginid)\b/.test(m)) score += 35;
    if (nearForm && el.form === nearForm) score += 25;
    if (t === 'text' && score === 0 && nearForm && el.form === nearForm) score += 10;
    return score;
  };

  const collectInputs = (root, out = []) => {
    if (!root) return out;
    try {
      const nodes = root.querySelectorAll('input, iframe');
      for (const n of nodes) {
        if (n.tagName === 'INPUT') {
          out.push(n);
        } else if (n.tagName === 'IFRAME') {
          try {
            if (n.contentDocument) collectInputs(n.contentDocument, out);
          } catch {}
        }
      }
    } catch {}
    return out;
  };

  const isEligibleTrigger = (el) => {
    if (!el || el.tagName !== 'INPUT' || !isVisible(el) || isSearchInput(el)) return false;
    if (isPasswordInput(el)) return true;
    if (scoreUsernameInput(el, el.form) >= 25) return true;
    const all = collectInputs(document);
    const hasVisPw = all.some((i) => isPasswordInput(i) && isVisible(i) && (!el.form || !i.form || i.form === el.form));
    if (hasVisPw && scoreUsernameInput(el, el.form) >= 0) return true;
    return false;
  };

  const setNativeValue = (el, val) => {
    if (!el || val == null) return;
    try {
      el.focus({ preventScroll: true });
    } catch {}
    const prev = el.value;
    try {
      const win = (el.ownerDocument && el.ownerDocument.defaultView) || window;
      const proto = Object.getOwnPropertyDescriptor(win.HTMLInputElement.prototype, 'value');
      if (proto && proto.set) proto.set.call(el, val);
      else el.value = val;
    } catch {
      el.value = val;
    }
    try {
      const tracker = el._valueTracker;
      if (tracker) tracker.setValue(prev === val ? '' : prev);
    } catch {}
    try {
      el.dispatchEvent(new InputEvent('input', { bubbles: true, composed: true, data: val, inputType: 'insertText' }));
    } catch {
      el.dispatchEvent(new Event('input', { bubbles: true, composed: true }));
    }
    el.dispatchEvent(new Event('change', { bubbles: true, composed: true }));
  };

  const hidePopup = () => {
    if (popupHost) {
      popupHost.remove();
      popupHost = null;
    }
  };

  const postToNative = (msg) => {
    try {
      if (window.chrome && window.chrome.webview && window.chrome.webview.postMessage) {
        window.chrome.webview.postMessage(msg);
      }
    } catch {}
  };

  const renderPopup = (target) => {
    hidePopup();
    if (!target || !accounts.length || !isVisible(target)) return;
    const rect = target.getBoundingClientRect();
    const width = Math.max(230, Math.min(340, rect.width));
    const left = Math.max(8, Math.min(window.innerWidth - width - 8, rect.left));
    const estH = Math.min(220, accounts.length * 52 + 12);
    const spaceBelow = window.innerHeight - rect.bottom;
    const top = spaceBelow >= estH + 8 ? rect.bottom + 6 : Math.max(8, rect.top - estH - 6);

    popupHost = document.createElement('div');
    popupHost.setAttribute('data-nanami-autofill', '1');
    popupHost.style.cssText = `all:initial;position:fixed;left:${Math.round(left)}px;top:${Math.round(top)}px;width:${Math.round(width)}px;z-index:2147483647;pointer-events:auto;`;
    const shadow = popupHost.attachShadow({ mode: 'closed' });

    const style = document.createElement('style');
    style.textContent = `
      .card{background:#191B22;border:1px solid #2D3240;border-radius:14px;padding:6px;box-shadow:0 12px 30px rgba(0,0,0,.55);font-family:"Segoe UI",system-ui,-apple-system,sans-serif;max-height:220px;overflow-y:auto;}
      .row{display:flex;align-items:center;gap:10px;padding:8px 10px;border-radius:10px;cursor:pointer;transition:background .1s ease;}
      .row:hover,.row.act{background:#232836;}
      .ico{width:28px;height:28px;border-radius:8px;background:#182742;color:#3E91FF;display:flex;align-items:center;justify-content:center;font-size:13px;flex:0 0 auto;}
      .meta{min-width:0;flex:1;}
      .u{color:#F5F6FA;font-size:13px;font-weight:600;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;}
      .s{color:#9097AA;font-size:11px;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;margin-top:1px;}
    `;
    shadow.appendChild(style);

    const card = document.createElement('div');
    card.className = 'card';
    activeIdx = Math.max(0, Math.min(activeIdx, accounts.length - 1));

    accounts.forEach((acc, i) => {
      const row = document.createElement('div');
      row.className = 'row' + (i === activeIdx ? ' act' : '');

      const ico = document.createElement('div');
      ico.className = 'ico';
      ico.textContent = '\u26BF';

      const meta = document.createElement('div');
      meta.className = 'meta';
      const u = document.createElement('div');
      u.className = 'u';
      u.textContent = acc.user || acc.site || 'Saved login';
      const s = document.createElement('div');
      s.className = 's';
      s.textContent = acc.site || location.hostname;
      meta.appendChild(u);
      meta.appendChild(s);

      row.appendChild(ico);
      row.appendChild(meta);

      row.addEventListener('mousedown', (e) => {
        e.preventDefault();
        e.stopPropagation();
        hidePopup();
        postToNative('AF_FILL:' + String(acc.id));
      });
      card.appendChild(row);
    });

    shadow.appendChild(card);
    (document.documentElement || document.body).appendChild(popupHost);
  };
)NANAMI_AF";
    js += LR"NANAMI_AF(

  const trackTypedCredentials = (el) => {
    if (!el || el.tagName !== 'INPUT') return;
    if (isPasswordInput(el)) {
      if (el.value && el.value.length >= 2) {
        captured.pass = el.value;
        // Also try grabbing sibling username in the same form/page if not yet captured
        const all = collectInputs(document);
        let bestU = null;
        let bestScore = -1;
        for (const inp of all) {
          if (!inp.value || !inp.value.trim()) continue;
          const sc = scoreUsernameInput(inp, el.form);
          if (sc > bestScore) { bestScore = sc; bestU = inp; }
        }
        if (bestU) captured.user = bestU.value.trim();
      }
    } else if (scoreUsernameInput(el, el.form) >= 10) {
      if (el.value && el.value.trim()) {
        captured.user = el.value.trim();
      }
    }
  };

  const maybeSendCaptured = () => {
    if (!enabled) return;
    const all = collectInputs(document);
    for (const inp of all) {
      if (isPasswordInput(inp) && inp.value && inp.value.length >= 2) {
        captured.pass = inp.value;
      }
    }
    if (!captured.pass || captured.pass.length < 2) return;
    if (!captured.user) {
      let bestU = null;
      let bestScore = -1;
      for (const inp of all) {
        if (!inp.value || !inp.value.trim()) continue;
        const sc = scoreUsernameInput(inp, null);
        if (sc > bestScore) { bestScore = sc; bestU = inp; }
      }
      if (bestU) captured.user = bestU.value.trim();
    }
    const clean = (v) => String(v || '').replace(/[\t\r\n]/g, ' ').trim();
    const cleanPass = (v) => String(v || '').replace(/[\t\r\n]/g, '');
    const sig = location.hostname + '|' + clean(captured.user) + '|' + cleanPass(captured.pass);
    if (sig === lastSentSig) return;
    lastSentSig = sig;
    postToNative('AF_SAVE:' + clean(location.href) + '\t' + clean(document.title || location.hostname) + '\t' + clean(captured.user) + '\t' + cleanPass(captured.pass));
  };

  const stripWebauthnBeforeFocus = (e) => {
    const el = (e.composedPath && e.composedPath()[0]) || e.target;
    if (el && el.tagName === 'INPUT') syncInputWebauthnAttr(el);
  };
  document.addEventListener('pointerdown', stripWebauthnBeforeFocus, true);
  document.addEventListener('mousedown', stripWebauthnBeforeFocus, true);

  document.addEventListener('focusin', (e) => {
    const el = (e.composedPath && e.composedPath()[0]) || e.target;
    if (el && el.tagName === 'INPUT') {
      syncInputWebauthnAttr(el);
      if (isEligibleTrigger(el)) {
        lastFocused = el;
        activeIdx = 0;
        if (enabled && accounts.length > 0) renderPopup(el);
      } else {
        hidePopup();
      }
    }
  }, true);

  document.addEventListener('click', (e) => {
    const el = (e.composedPath && e.composedPath()[0]) || e.target;
    if (el && el.tagName === 'INPUT') {
      syncInputWebauthnAttr(el);
      if (isEligibleTrigger(el)) {
        lastFocused = el;
        if (enabled && accounts.length > 0) renderPopup(el);
        return;
      }
    }
    if (popupHost && el && !popupHost.contains(el)) {
      hidePopup();
    }
    const btn = el && el.closest ? el.closest('button, input[type="submit"], [role="button"]') : null;
    if (btn && captured.pass.length >= 2) {
      const txt = ((btn.innerText || btn.value || btn.getAttribute('aria-label') || '') + '').toLowerCase();
      if (btn.type === 'submit' || /\b(sign in|log in|login|continue|next|submit|enter)\b/.test(txt)) {
        maybeSendCaptured();
      }
    }
  }, true);

  document.addEventListener('input', (e) => {
    const el = (e.composedPath && e.composedPath()[0]) || e.target;
    trackTypedCredentials(el);
  }, true);

  document.addEventListener('change', (e) => {
    const el = (e.composedPath && e.composedPath()[0]) || e.target;
    trackTypedCredentials(el);
  }, true);

  document.addEventListener('submit', () => {
    maybeSendCaptured();
  }, true);

  document.addEventListener('keydown', (e) => {
    const el = (e.composedPath && e.composedPath()[0]) || e.target;
    if (e.key === 'Enter' && el && isPasswordInput(el) && el.value && el.value.length >= 2) {
      trackTypedCredentials(el);
      maybeSendCaptured();
    }
    if (!popupHost || !accounts.length) return;
    if (e.key === 'Escape') {
      hidePopup();
    } else if (e.key === 'ArrowDown') {
      e.preventDefault();
      activeIdx = (activeIdx + 1) % accounts.length;
      if (lastFocused) renderPopup(lastFocused);
    } else if (e.key === 'ArrowUp') {
      e.preventDefault();
      activeIdx = (activeIdx - 1 + accounts.length) % accounts.length;
      if (lastFocused) renderPopup(lastFocused);
    } else if (e.key === 'Enter' && lastFocused && !lastFocused.value) {
      e.preventDefault();
      const acc = accounts[activeIdx];
      hidePopup();
      if (acc) postToNative('AF_FILL:' + String(acc.id));
    }
  }, true);

  window.addEventListener('scroll', (e) => {
    if (popupHost && (e.target === popupHost || (e.composedPath && e.composedPath().includes(popupHost)))) return;
    hidePopup();
  }, true);
  window.addEventListener('resize', hidePopup, true);

  let waTimer = 0;
  const startWebauthnObserver = () => {
    syncAllWebauthnAttrs();
    if (!document.documentElement || window.__nbWaObsStarted) return;
    window.__nbWaObsStarted = true;
    try {
      new MutationObserver(() => {
        if (!enabled) return;
        if (waTimer) return;
        waTimer = setTimeout(() => { waTimer = 0; if (enabled) syncAllWebauthnAttrs(); }, 80);
      }).observe(document.documentElement, { childList: true, subtree: true, attributes: true, attributeFilter: ['autocomplete'] });
    } catch {}
  };
  if (document.readyState === 'loading') {
    document.addEventListener('DOMContentLoaded', startWebauthnObserver, { once: true });
  } else {
    startWebauthnObserver();
  }

  window.__nanamiAutofill = {
    setEnabled(flag) {
      enabled = !!flag;
      syncAllWebauthnAttrs();
      if (!enabled) hidePopup();
    },
    wasConditionalBlocked() {
      return conditionalBlocked;
    },
    setAccounts(list) {
      accounts = Array.isArray(list) ? list : [];
      if (enabled && accounts.length > 0 && document.activeElement && isEligibleTrigger(document.activeElement)) {
        lastFocused = document.activeElement;
        renderPopup(lastFocused);
      } else if (!enabled || !accounts.length) {
        hidePopup();
      }
    },
    fill(u, p) {
      hidePopup();
      const all = collectInputs(document);
      const focusEl = (lastFocused && isVisible(lastFocused)) ? lastFocused
        : (document.activeElement && document.activeElement.tagName === 'INPUT' && isVisible(document.activeElement) ? document.activeElement : null);

      let pw = (focusEl && isPasswordInput(focusEl)) ? focusEl : null;
      if (!pw && focusEl && focusEl.form) {
        pw = all.find((i) => isPasswordInput(i) && isVisible(i) && i.form === focusEl.form) || null;
      }
      if (!pw) {
        pw = all.find((i) => isPasswordInput(i) && isVisible(i)) || null;
      }

      const targetForm = (pw && pw.form) || (focusEl && focusEl.form) || null;
      let user = (focusEl && !isPasswordInput(focusEl) && !isSearchInput(focusEl)) ? focusEl : null;
      if (!user) {
        let best = null;
        let bestScore = -1;
        for (const inp of all) {
          const sc = scoreUsernameInput(inp, targetForm);
          if (sc > bestScore) {
            bestScore = sc;
            best = inp;
          }
        }
        if (bestScore >= 10) user = best;
      }

      if (user && u) setNativeValue(user, u);
      if (pw && p) setNativeValue(pw, p);
      // Fallback: if neither standard field matched yet, fill active input on single-step/custom forms
      if (!user && !pw && focusEl) {
        setNativeValue(focusEl, u || p);
      }
      captured.user = u || captured.user;
      captured.pass = p || captured.pass;
      lastSentSig = location.hostname + '|' + (u || '') + '|' + (p || '');
    }
  };
})();
)NANAMI_AF";
    return js;
}
