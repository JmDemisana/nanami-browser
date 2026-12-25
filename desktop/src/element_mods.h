#pragma once

#include <string>

namespace nanami {

inline std::wstring BuildElementModsScript() {
    std::wstring s;
    s.reserve(28000);

    // Chunk 1: Core replay engine, selector builder, snapshot/restore map, MutationObserver
    s += LR"JS((() => {
  if (window.__nanamiElementMods) return;

  const STYLE_ID = 'nanami-element-mods-css';
  const HOST_ID = 'nanami-elmod-host';
  const SEP = '\x1F';
  const SKIP_TAGS = new Set(['HTML', 'BODY', 'HEAD', 'SCRIPT', 'STYLE', 'META', 'LINK']);
  const STATE_CLS = /^(hover|active|focus|focus-visible|focus-within|open|opened|closed|selected|is-active|is-open|is-hover|is-focused|show|showing|hidden|visible|loading|loaded|animate|animated|transition|dragging|pressed|checked|disabled|enabled|visited|current)$/i;

  let activeHost = '';
  let rules = [];
  let applying = false;
  let moTimer = null;
  let observer = null;

  // Original DOM snapshot map so repeated edits & live Restore always recover the true original element
  const origMap = new WeakMap();
  const appliedEls = new Set();

  // Draft/UI state
  let hostEl = null;
  let shadow = null;
  let highlightEl = null;
  let hoverEl = null;
  let uiOpen = false;
  let activeTab = 'edit'; // 'edit' | 'list'
  let picking = false;
  let targetEl = null;
  let editingId = '';
  let draftAction = 'modify';
  let draftMode = ''; // '' | 'text' | 'html'
  let draftContent = '';
  let draftCss = '';
  let draftSelector = '';
  let childStack = [];
  let prevDocCursor = '';

  const normHost = (raw) => {
    let h = String(raw || location.hostname || '').trim().toLowerCase();
    const schemeIdx = h.indexOf('://');
    if (schemeIdx !== -1) h = h.slice(schemeIdx + 3);
    const cut = h.search(/[/:?#]/);
    if (cut !== -1) h = h.slice(0, cut);
    if (h.startsWith('www.') && h.indexOf('.', 4) !== -1) h = h.slice(4);
    return h;
  };

  const cssEscape = (v) => {
    try {
      if (window.CSS && typeof window.CSS.escape === 'function') return window.CSS.escape(String(v));
    } catch {}
    return String(v).replace(/[^a-zA-Z0-9_-]/g, (c) => '\\' + c);
  };

  const isInsideOverlay = (el) => {
    if (!el) return false;
    if (el === hostEl || el.id === HOST_ID) return true;
    try { return !!(hostEl && hostEl.contains(el)); } catch { return false; }
  };

  const isValidTarget = (el) => {
    if (!el || el.nodeType !== 1) return false;
    if (SKIP_TAGS.has(el.tagName)) return false;
    if (isInsideOverlay(el)) return false;
    return true;
  };

  const sanitizeCssDecls = (rawCss) => {
    const raw = String(rawCss || '').trim();
    if (!raw) return '';
    const parts = raw.split(';');
    const out = [];
    for (let part of parts) {
      part = part.trim();
      if (!part) continue;
      if (/[{}]/.test(part)) continue;
      const lower = part.toLowerCase();
      if (lower.includes('@import') || lower.includes('javascript:') || lower.includes('expression(') || lower.includes('url(data:text/html')) continue;
      const colon = part.indexOf(':');
      if (colon <= 0) continue;
      const prop = part.slice(0, colon).trim().toLowerCase();
      let val = part.slice(colon + 1).trim();
      if (!/^[a-z-]+$/.test(prop) || !val) continue;
      if (!/!important$/i.test(val)) val = val + ' !important';
      out.push(prop + ': ' + val);
    }
    return out.join('; ');
  };

  const querySafe = (sel) => {
    if (!sel || !sel.trim()) return null;
    try {
      return document.querySelectorAll(sel);
    } catch {
      return null;
    }
  };

  const isUnique = (sel) => {
    const list = querySafe(sel);
    return !!(list && list.length === 1);
  };

  const isGoodId = (id) => {
    if (!id || id.length > 48) return false;
    if (/^\d+$/.test(id)) return false;
    if (/[0-9a-f]{12,}/i.test(id)) return false;
    return true;
  };

  const buildSelector = (el) => {
    if (!isValidTarget(el)) return '';
    if (el.id && isGoodId(el.id)) {
      const idSel = '#' + cssEscape(el.id);
      if (isUnique(idSel)) return idSel;
    }
    const attrs = ['data-testid', 'data-test', 'aria-label', 'name'];
    const tag = el.tagName.toLowerCase();
    for (const a of attrs) {
      const v = el.getAttribute(a);
      if (v && v.length <= 64 && !/[\r\n"\\]/.test(v)) {
        const aSel = tag + '[' + a + '="' + v.replace(/"/g, '\\"') + '"]';
        if (isUnique(aSel)) return aSel;
      }
    }
    const parts = [];
    let cur = el;
    let depth = 0;
    while (cur && cur.nodeType === 1 && !SKIP_TAGS.has(cur.tagName) && depth < 5) {
      const cTag = cur.tagName.toLowerCase();
      if (cur.id && isGoodId(cur.id)) {
        const idSel = '#' + cssEscape(cur.id);
        parts.unshift(idSel);
        const joined = parts.join(' > ');
        if (isUnique(joined)) return joined;
        parts.shift();
      }
      let seg = cTag;
      const clsList = Array.from(cur.classList || []).filter((c) => {
        if (!c || c.length > 36) return false;
        if (STATE_CLS.test(c)) return false;
        if (/^css-[a-z0-9]{5,}$/i.test(c)) return false;
        return /^[a-zA-Z_-][a-zA-Z0-9_-]*$/.test(c);
      }).slice(0, 2);
      if (clsList.length) {
        seg += clsList.map((c) => '.' + cssEscape(c)).join('');
      }
      const parent = cur.parentElement;
      if (parent) {
        const sameTag = Array.from(parent.children).filter((ch) => ch.tagName === cur.tagName);
        if (sameTag.length > 1) {
          const idx = sameTag.indexOf(cur) + 1;
          seg += ':nth-of-type(' + idx + ')';
        }
      }
      parts.unshift(seg);
      const cand = parts.join(' > ');
      if (isUnique(cand)) return cand;
      cur = parent;
      depth++;
    }
    return parts.join(' > ');
  };

  const labelForEl = (el, sel) => {
    if (el) {
      const tag = el.tagName.toLowerCase();
      const raw = (el.getAttribute('aria-label') || el.textContent || el.getAttribute('alt') || '').replace(/\s+/g, ' ').trim();
      if (raw) return '<' + tag + '> ' + raw.slice(0, 44);
      if (el.id) return '<' + tag + '#' + el.id.slice(0, 32) + '>';
      return '<' + tag + '>';
    }
    return (sel || 'element').slice(0, 48);
  };

  const snapshotOriginal = (el) => {
    if (!origMap.has(el)) {
      origMap.set(el, {
        hadStyle: el.hasAttribute('style'),
        styleAttr: el.getAttribute('style') || '',
        html: el.innerHTML,
        text: el.textContent || ''
      });
    }
  };

  const restoreElement = (el) => {
    if (!el || !origMap.has(el)) return;
    const orig = origMap.get(el);
    if (el.dataset.nanamiElmod === '1') {
      if (el.innerHTML !== orig.html) el.innerHTML = orig.html;
      delete el.dataset.nanamiElmod;
    }
    if (el.dataset.nanamiDeleted === '1') {
      delete el.dataset.nanamiDeleted;
    }
    if (el.dataset.nanamiPreviewStyle === '1') {
      if (orig.hadStyle) el.setAttribute('style', orig.styleAttr);
      else el.removeAttribute('style');
      delete el.dataset.nanamiPreviewStyle;
    }
  };

  const applyAll = () => {
    if (applying) return;
    applying = true;
    try {
      const effectiveRules = rules.slice();
      const previewActive = uiOpen && activeTab === 'edit' && targetEl && draftSelector && !picking;

      // Track elements still touched by content-modifying rules or active preview
      const keepContent = new Set();
      const keepDeleted = new Set();
      const cssLines = [];

      for (const r of effectiveRules) {
        if (!r || !r.selector) continue;
        // If user is currently editing this exact rule, let draft override it visually
        if (previewActive && editingId && r.id === editingId) continue;
        const nodes = querySafe(r.selector);
        if (!nodes) continue;
        if (r.action === 'delete') {
          cssLines.push(r.selector + ' { display: none !important; visibility: hidden !important; }');
          for (const el of nodes) {
            if (!isValidTarget(el)) continue;
            snapshotOriginal(el);
            el.dataset.nanamiDeleted = '1';
            appliedEls.add(el);
            keepDeleted.add(el);
          }
        } else {
          const safeCss = sanitizeCssDecls(r.css);
          if (safeCss) {
            cssLines.push(r.selector + ' { ' + safeCss + '; }');
          }
          for (const el of nodes) {
            if (!isValidTarget(el)) continue;
            snapshotOriginal(el);
            if (r.mode === 'text') {
              if (el.textContent !== r.content) el.textContent = r.content;
              el.dataset.nanamiElmod = '1';
              appliedEls.add(el);
              keepContent.add(el);
            } else if (r.mode === 'html') {
              if (el.innerHTML !== r.content) el.innerHTML = r.content;
              el.dataset.nanamiElmod = '1';
              appliedEls.add(el);
              keepContent.add(el);
            } else if (safeCss) {
              appliedEls.add(el);
            }
          }
        }
      }

      // Live draft preview while editing
      if (previewActive) {
        const nodes = querySafe(draftSelector);
        if (nodes) {
          if (draftAction === 'delete') {
            cssLines.push(draftSelector + ' { opacity: 0.16 !important; outline: 2px dashed #FF6B7A !important; outline-offset: -2px !important; }');
          } else {
            const safeCss = sanitizeCssDecls(draftCss);
            if (safeCss) {
              cssLines.push(draftSelector + ' { ' + safeCss + '; }');
            }
            for (const el of nodes) {
              if (!isValidTarget(el)) continue;
              snapshotOriginal(el);
              if (draftMode === 'text') {
                if (el.textContent !== draftContent) el.textContent = draftContent;
                el.dataset.nanamiElmod = '1';
                appliedEls.add(el);
                keepContent.add(el);
              } else if (draftMode === 'html') {
                if (el.dataset.nanamiAppliedHtml !== draftContent) {
                  el.innerHTML = draftContent;
                  el.dataset.nanamiAppliedHtml = draftContent;
                }
                el.dataset.nanamiElmod = '1';
                appliedEls.add(el);
                keepContent.add(el);
              }
            }
          }
        }
      }

      // Restore any elements no longer targeted by active rules/preview
      for (const el of Array.from(appliedEls)) {
        if (!el || !el.isConnected) {
          appliedEls.delete(el);
          continue;
        }
        if (!keepContent.has(el) && el.dataset.nanamiElmod === '1') {
          const orig = origMap.get(el);
          if (orig && el.innerHTML !== orig.html) el.innerHTML = orig.html;
          delete el.dataset.nanamiElmod;
        }
        if (!keepDeleted.has(el) && el.dataset.nanamiDeleted === '1') {
          delete el.dataset.nanamiDeleted;
        }
        if (!keepContent.has(el) && !keepDeleted.has(el)) {
          appliedEls.delete(el);
        }
      }

      const styleText = cssLines.join('\n');
      let st = document.getElementById(STYLE_ID);
      if (styleText) {
        if (!st) {
          st = document.createElement('style');
          st.id = STYLE_ID;
          (document.head || document.documentElement).appendChild(st);
        }
        if (st.textContent !== styleText) st.textContent = styleText;
      } else if (st) {
        st.remove();
      }
    } finally {
      if (observer) observer.takeRecords();
      applying = false;
    }
    if (uiOpen) updateHighlight();
  };
)JS";

    // Chunk 2: MutationObserver + postMessage helpers + Closed Shadow DOM overlay CSS & HTML
    s += LR"JS(
  const scheduleApply = () => {
    if (applying || !rules.length) return;
    if (moTimer) return;
    moTimer = setTimeout(() => {
      moTimer = null;
      applyAll();
    }, 160);
  };

  const ensureObserver = () => {
    if (observer || !document.documentElement) return;
    observer = new MutationObserver((muts) => {
      if (applying) return;
      for (const m of muts) {
        if (isInsideOverlay(m.target)) continue;
        scheduleApply();
        break;
      }
    });
    observer.observe(document.documentElement, { childList: true, subtree: true });
  };

  const post = (msg) => {
    try {
      if (window.chrome && window.chrome.webview && typeof window.chrome.webview.postMessage === 'function') {
        window.chrome.webview.postMessage(msg);
      }
    } catch {}
  };

  const postSave = (actionOverride) => {
    const sel = (draftSelector || '').trim();
    if (!sel) return;
    const h = activeHost || normHost(location.hostname);
    if (!h) return;
    const act = actionOverride || draftAction || 'modify';
    const mode = (act === 'delete') ? '' : (draftMode || '');
    const content = (act === 'delete' || !mode) ? '' : String(draftContent || '');
    const css = (act === 'delete') ? '' : String(draftCss || '').trim();
    if (act === 'modify' && !mode && !css) return;
    const lbl = labelForEl(targetEl, sel);
    const payload = [editingId || '', h, sel, act, mode, content, css, lbl].join(SEP);
    post('ELMOD_SAVE:' + payload);

    // Optimistically update local rules immediately for instant feedback
    const next = { id: editingId || ('tmp_' + Date.now()), host: h, selector: sel, action: act, mode, content, css, label: lbl };
    const idx = rules.findIndex((r) => (editingId && r.id === editingId) || (r.host === h && r.selector === sel));
    if (idx !== -1) rules[idx] = next;
    else rules.push(next);
    editingId = '';
    draftAction = 'modify';
    if (act === 'delete') {
      targetEl = null;
      draftSelector = '';
      draftMode = '';
      draftContent = '';
      draftCss = '';
      activeTab = 'list';
    }
    applyAll();
    renderUI();
  };

  const postDeleteRule = (id) => {
    if (!id) return;
    rules = rules.filter((r) => r.id !== id);
    post('ELMOD_DELETE:' + id);
    if (editingId === id) editingId = '';
    applyAll();
    renderUI();
  };

  const postClearHost = () => {
    const h = activeHost || normHost(location.hostname);
    if (!h) return;
    rules = [];
    editingId = '';
    post('ELMOD_CLEAR:' + h);
    applyAll();
    renderUI();
  };

  const OVERLAY_CSS = `
    :host { all: initial; }
    * { box-sizing: border-box; font-family: "Plus Jakarta Sans", "Segoe UI", system-ui, -apple-system, sans-serif; }
    .panel {
      position: fixed;
      top: 0;
      right: 0;
      bottom: 0;
      width: 380px;
      max-width: 92vw;
      height: 100vh;
      background: #14151B;
      color: #F3F4F8;
      border-left: 1px solid #2D3140;
      box-shadow: -14px 0 42px rgba(0,0,0,0.58);
      display: flex;
      flex-direction: column;
      overflow: hidden;
      z-index: 2147483647;
      font-size: 12.5px;
      animation: nmSlideIn 150ms cubic-bezier(0.2, 0.9, 0.3, 1);
    }
    @keyframes nmSlideIn {
      from { opacity: 0; transform: translateX(28px); }
      to { opacity: 1; transform: translateX(0); }
    }
    .hdr {
      display: flex;
      align-items: center;
      justify-content: space-between;
      padding: 12px 14px;
      background: #191B23;
      border-bottom: 1px solid #262934;
      user-select: none;
    }
    .titleWrap { display: flex; flex-direction: column; gap: 1px; min-width: 0; }
    .title { font-size: 13px; font-weight: 600; color: #F3F4F8; letter-spacing: 0.1px; }
    .sub { font-size: 11px; color: #8B93A7; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
    .closeBtn {
      width: 26px; height: 26px; border-radius: 7px; border: none;
      background: transparent; color: #9AA2B5; font-size: 16px; line-height: 1;
      cursor: pointer; display: flex; align-items: center; justify-content: center;
    }
    .closeBtn:hover { background: #262A36; color: #F3F4F8; }
    .tabs {
      display: flex; gap: 6px; padding: 8px 12px;
      border-bottom: 1px solid #232632; background: #16171D;
    }
    .tab {
      flex: 1; padding: 6px 8px; border-radius: 8px; border: 1px solid transparent;
      background: transparent; color: #9AA2B5; font-size: 12px; font-weight: 500;
      cursor: pointer; transition: background 120ms, color 120ms;
    }
    .tab:hover { background: #20232D; color: #E2E6F0; }
    .tab.active { background: #1D2D47; color: #7DB4FF; border-color: #2C4670; }
    .body {
      flex: 1; padding: 14px; overflow-y: auto; display: flex; flex-direction: column; gap: 11px;
    }
    .row { display: flex; align-items: center; gap: 6px; }
    .rowBetween { display: flex; align-items: center; justify-content: space-between; gap: 8px; }
    .label { font-size: 11px; font-weight: 600; color: #9AA2B5; letter-spacing: 0.25px; text-transform: uppercase; }
    .badge {
      font-size: 10.5px; padding: 2px 7px; border-radius: 99px;
      background: #222530; color: #9AA2B5; border: 1px solid #2D3140;
    }
    .badge.ok { background: #182C45; color: #7DB4FF; border-color: #274873; }
    .badge.err { background: #3A1D24; color: #FF8A96; border-color: #5C2833; }
    .badge.del { background: #3A1D24; color: #FF8A96; border-color: #5C2833; }
    .badge.mod { background: #182C45; color: #7DB4FF; border-color: #274873; }
    .btn {
      padding: 6px 10px; border-radius: 8px; border: 1px solid #2D3140;
      background: #222530; color: #E8EAF2; font-size: 12px; font-weight: 500;
      cursor: pointer; transition: background 110ms, border-color 110ms;
    }
    .btn:hover:not(:disabled) { background: #2B2F3D; border-color: #3A4054; }
    .btn:disabled { opacity: 0.42; cursor: default; }
    .btn.primary { background: #2F7CF6; border-color: #4D9AFF; color: #FFFFFF; }
    .btn.primary:hover:not(:disabled) { background: #3E88FF; }
    .btn.danger { background: #331B21; border-color: #5E2934; color: #FF7B89; }
    .btn.danger:hover:not(:disabled) { background: #46212A; color: #FF949F; }
    .btn.pickOn { background: #1D2D47; border-color: #4D9AFF; color: #7DB4FF; }
    .btn.sm { padding: 4px 8px; font-size: 11.5px; border-radius: 7px; }
    input[type="text"], textarea {
      width: 100%; background: #101218; color: #F3F4F8;
      border: 1px solid #2D3140; border-radius: 8px; padding: 7px 9px;
      font-size: 12px; outline: none; transition: border-color 110ms;
    }
    input[type="text"]:focus, textarea:focus { border-color: #4D9AFF; }
    .mono { font-family: "Cascadia Code", Consolas, ui-monospace, monospace; font-size: 11.5px; }
    textarea { resize: vertical; min-height: 58px; line-height: 1.4; }
    .seg {
      display: flex; background: #101218; border: 1px solid #2D3140;
      border-radius: 8px; padding: 2px; gap: 2px;
    }
    .seg button {
      flex: 1; padding: 4px 6px; border: none; border-radius: 6px;
      background: transparent; color: #9AA2B5; font-size: 11.5px; cursor: pointer;
    }
    .seg button.active { background: #252A38; color: #F3F4F8; font-weight: 600; }
    .chips { display: flex; flex-wrap: wrap; gap: 5px; }
    .chip {
      padding: 3px 8px; border-radius: 99px; border: 1px solid #2D3140;
      background: #1D2029; color: #B8C0D4; font-size: 11px; cursor: pointer;
    }
    .chip:hover { background: #272B38; color: #F3F4F8; border-color: #3D455C; }
    .actions { display: flex; gap: 6px; padding-top: 2px; }
    .actions .grow { flex: 1; }
    .hint { font-size: 11px; color: #80889C; line-height: 1.38; }
    .empty { text-align: center; padding: 22px 12px; color: #8B93A7; font-size: 12px; line-height: 1.5; }
    .ruleCard {
      background: #1B1D25; border: 1px solid #282C3A; border-radius: 10px;
      padding: 9px 10px; display: flex; flex-direction: column; gap: 6px;
    }
    .ruleTitle { font-size: 12px; font-weight: 600; color: #F3F4F8; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
    .ruleSel { font-family: "Cascadia Code", Consolas, monospace; font-size: 10.5px; color: #7C859C; word-break: break-all; }
    .ruleDesc { font-size: 11px; color: #B2BACC; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
    .ftr {
      padding: 9px 12px; border-top: 1px solid #232632; background: #181A22;
      display: flex; align-items: center; justify-content: space-between; gap: 8px;
    }
    .pickBanner {
      position: fixed; top: 16px; left: 50%; transform: translateX(-50%);
      background: #16171D; color: #F3F4F8; border: 1px solid #4D9AFF;
      border-radius: 99px; padding: 7px 14px; font-size: 12px; font-weight: 500;
      box-shadow: 0 10px 30px rgba(0,0,0,0.5); z-index: 2147483647;
      display: flex; align-items: center; gap: 10px;
    }
    .hl {
      position: fixed; pointer-events: none; z-index: 2147483646;
      border: 2px solid #4D9AFF; background: rgba(77,154,255,0.14);
      border-radius: 5px; display: none;
    }
  `;
)JS";

    // Chunk 3: Overlay DOM creation, event wiring, Pick mode, Dragging, and Public API
    s += LR"JS(
  const ensureOverlay = () => {
    if (hostEl && hostEl.isConnected && shadow) return;
    hostEl = document.createElement('div');
    hostEl.id = HOST_ID;
    hostEl.style.cssText = 'all:initial;position:fixed;inset:0;width:0;height:0;overflow:visible;z-index:2147483647;pointer-events:auto;';
    shadow = hostEl.attachShadow({ mode: 'closed' });
    const st = document.createElement('style');
    st.textContent = OVERLAY_CSS;
    shadow.appendChild(st);
    highlightEl = document.createElement('div');
    highlightEl.className = 'hl';
    shadow.appendChild(highlightEl);
    const root = document.createElement('div');
    root.id = 'nm-root';
    shadow.appendChild(root);
    (document.documentElement || document.body).appendChild(hostEl);
  };

  const updateHighlight = () => {
    if (!highlightEl) return;
    const el = picking ? hoverEl : (uiOpen && activeTab === 'edit' ? targetEl : null);
    if (!el || !el.isConnected || !isValidTarget(el)) {
      highlightEl.style.display = 'none';
      return;
    }
    const r = el.getBoundingClientRect();
    if (r.width <= 0 && r.height <= 0) {
      highlightEl.style.display = 'none';
      return;
    }
    highlightEl.style.display = 'block';
    highlightEl.style.left = Math.max(0, r.left) + 'px';
    highlightEl.style.top = Math.max(0, r.top) + 'px';
    highlightEl.style.width = Math.max(4, r.width) + 'px';
    highlightEl.style.height = Math.max(4, r.height) + 'px';
  };

  const onPickMove = (e) => {
    if (!picking) return;
    const el = document.elementFromPoint(e.clientX, e.clientY);
    hoverEl = isValidTarget(el) ? el : null;
    updateHighlight();
  };

  const onPickBlock = (e) => {
    if (!picking) return;
    if (isInsideOverlay(e.target)) return;
    e.preventDefault();
    e.stopImmediatePropagation();
  };

  const onPickClick = (e) => {
    if (!picking) return;
    if (isInsideOverlay(e.target)) return;
    e.preventDefault();
    e.stopImmediatePropagation();
    const el = document.elementFromPoint(e.clientX, e.clientY);
    stopPicking();
    if (isValidTarget(el)) {
      selectElement(el, null);
    }
    renderUI();
  };

  const isTypingField = (e) => {
    const check = (node) => {
      if (!node || node.nodeType !== 1) return false;
      const t = node.tagName;
      if (t === 'INPUT' || t === 'TEXTAREA' || t === 'SELECT') return true;
      if (node.isContentEditable) return true;
      return false;
    };
    if (shadow && check(shadow.activeElement)) return true;
    if (check(document.activeElement)) return true;
    if (e && typeof e.composedPath === 'function') {
      for (const n of e.composedPath()) {
        if (check(n)) return true;
      }
    }
    return false;
  };

  const onKeyDown = (e) => {
    if (e.key === 'Escape') {
      if (picking) {
        e.preventDefault();
        stopPicking();
        renderUI();
      } else if (uiOpen) {
        closeOverlay();
      }
      return;
    }
    if (e.key === 'Delete' && uiOpen) {
      if (isTypingField(e)) return;
      if (picking && isValidTarget(hoverEl)) {
        e.preventDefault();
        e.stopImmediatePropagation();
        const picked = hoverEl;
        stopPicking();
        selectElement(picked, null);
        postSave('delete');
        return;
      }
      if (!picking && activeTab === 'edit' && draftSelector.trim()) {
        e.preventDefault();
        e.stopImmediatePropagation();
        postSave('delete');
      }
    }
  };

  const startPicking = () => {
    if (picking) return;
    picking = true;
    hoverEl = null;
    if (document.documentElement) {
      prevDocCursor = document.documentElement.style.cursor || '';
      document.documentElement.style.cursor = 'crosshair';
    }
    document.addEventListener('mousemove', onPickMove, true);
    document.addEventListener('mousedown', onPickBlock, true);
    document.addEventListener('mouseup', onPickBlock, true);
    document.addEventListener('click', onPickClick, true);
    document.addEventListener('keydown', onKeyDown, true);
    updateHighlight();
    renderUI();
  };

  const stopPicking = () => {
    if (!picking) return;
    picking = false;
    hoverEl = null;
    if (document.documentElement) {
      document.documentElement.style.cursor = prevDocCursor;
    }
    document.removeEventListener('mousemove', onPickMove, true);
    document.removeEventListener('mousedown', onPickBlock, true);
    document.removeEventListener('mouseup', onPickBlock, true);
    document.removeEventListener('click', onPickClick, true);
    updateHighlight();
  };

  const selectElement = (el, existingRule, keepStack) => {
    targetEl = el;
    if (!keepStack) childStack = [];
    if (existingRule) {
      editingId = existingRule.id || '';
      draftSelector = existingRule.selector || buildSelector(el);
      draftAction = existingRule.action || 'modify';
      draftMode = existingRule.mode || '';
      draftContent = existingRule.content || '';
      draftCss = existingRule.css || '';
    } else {
      const sel = buildSelector(el);
      const h = activeHost || normHost(location.hostname);
      const found = rules.find((r) => r.host === h && r.selector === sel);
      if (found) {
        editingId = found.id || '';
        draftSelector = found.selector;
        draftAction = found.action || 'modify';
        draftMode = found.mode || '';
        draftContent = found.content || '';
        draftCss = found.css || '';
      } else {
        editingId = '';
        draftSelector = sel;
        draftAction = 'modify';
        draftMode = '';
        draftContent = '';
        draftCss = '';
      }
    }
    if (el) snapshotOriginal(el);
    activeTab = 'edit';
    applyAll();
  };

  const closeOverlay = () => {
    stopPicking();
    uiOpen = false;
    document.removeEventListener('keydown', onKeyDown, true);
    window.removeEventListener('scroll', updateHighlight, true);
    window.removeEventListener('resize', updateHighlight, true);
    applyAll();
    if (highlightEl) highlightEl.style.display = 'none';
    const root = shadow ? shadow.getElementById('nm-root') : null;
    if (root) root.innerHTML = '';
  };

  const elMake = (tag, cls, text) => {
    const node = document.createElement(tag);
    if (cls) node.className = cls;
    if (text !== undefined && text !== null) node.textContent = String(text);
    return node;
  };

  const updateMatchBadge = (badgeEl) => {
    if (!badgeEl) return;
    if (!draftSelector.trim()) {
      badgeEl.className = 'badge';
      badgeEl.textContent = 'empty';
      return;
    }
    const list = querySafe(draftSelector);
    if (!list) {
      badgeEl.className = 'badge err';
      badgeEl.textContent = 'invalid selector';
      return;
    }
    badgeEl.className = list.length > 0 ? 'badge ok' : 'badge err';
    badgeEl.textContent = list.length + (list.length === 1 ? ' match' : ' matches');
  };
)JS";

    // Chunk 4: UI Renderer (Edit tab + Saved & Restore tab) & public methods
    s += LR"JS(
  const renderUI = () => {
    if (!uiOpen) return;
    ensureOverlay();
    const root = shadow.getElementById('nm-root');
    if (!root) return;
    root.innerHTML = '';

    if (picking) {
      const ban = elMake('div', 'pickBanner');
      ban.appendChild(elMake('span', '', 'Click any element to pick (Del to delete, Esc to cancel)'));
      const cBtn = elMake('button', 'btn sm', 'Cancel');
      cBtn.onclick = () => { stopPicking(); renderUI(); };
      ban.appendChild(cBtn);
      root.appendChild(ban);
      return;
    }

    const panel = elMake('div', 'panel');
    const hdr = elMake('div', 'hdr');
    const tw = elMake('div', 'titleWrap');
    tw.appendChild(elMake('div', 'title', 'Modify Elements'));
    const curHost = activeHost || normHost(location.hostname) || 'this site';
    tw.appendChild(elMake('div', 'sub', 'Saved automatically for ' + curHost));
    hdr.appendChild(tw);
    const closeBtn = elMake('button', 'closeBtn', '×');
    closeBtn.title = 'Close (Esc)';
    closeBtn.onclick = closeOverlay;
    hdr.appendChild(closeBtn);
    panel.appendChild(hdr);

    const tabs = elMake('div', 'tabs');
    const editTab = elMake('button', 'tab' + (activeTab === 'edit' ? ' active' : ''), 'Edit');
    editTab.onclick = () => { activeTab = 'edit'; applyAll(); renderUI(); };
    const listTab = elMake('button', 'tab' + (activeTab === 'list' ? ' active' : ''), 'Saved & Restore (' + rules.length + ')');
    listTab.onclick = () => { activeTab = 'list'; applyAll(); renderUI(); };
    tabs.appendChild(editTab);
    tabs.appendChild(listTab);
    panel.appendChild(tabs);

    const body = elMake('div', 'body');

    if (activeTab === 'edit') {
      const ctrlRow = elMake('div', 'row');
      const parentBtn = elMake('button', 'btn sm', '↑ Parent');
      parentBtn.disabled = !(targetEl && isValidTarget(targetEl.parentElement));
      parentBtn.onclick = () => {
        if (targetEl && isValidTarget(targetEl.parentElement)) {
          childStack.push(targetEl);
          selectElement(targetEl.parentElement, null, true);
          renderUI();
        }
      };
      const childBtn = elMake('button', 'btn sm', '↓ Child');
      childBtn.disabled = !(childStack.length || (targetEl && targetEl.firstElementChild && isValidTarget(targetEl.firstElementChild)));
      childBtn.onclick = () => {
        const nxt = childStack.length ? childStack.pop() : (targetEl ? targetEl.firstElementChild : null);
        if (isValidTarget(nxt)) {
          selectElement(nxt, null, true);
          renderUI();
        }
      };
      const pickBtn = elMake('button', 'btn sm', '⌖ Pick another');
      pickBtn.onclick = startPicking;
      ctrlRow.appendChild(parentBtn);
      ctrlRow.appendChild(childBtn);
      ctrlRow.appendChild(pickBtn);
      body.appendChild(ctrlRow);

      const selHdr = elMake('div', 'rowBetween');
      selHdr.appendChild(elMake('span', 'label', 'Selector'));
      const badge = elMake('span', 'badge', '');
      updateMatchBadge(badge);
      selHdr.appendChild(badge);
      body.appendChild(selHdr);

      const selIn = document.createElement('input');
      selIn.type = 'text';
      selIn.className = 'mono';
      selIn.value = draftSelector;
      selIn.placeholder = 'CSS selector (e.g. .banner, #popup)';
      selIn.oninput = () => {
        draftSelector = selIn.value;
        const list = querySafe(draftSelector);
        targetEl = (list && list.length) ? list[0] : null;
        updateMatchBadge(badge);
        applyAll();
      };
      body.appendChild(selIn);

      body.appendChild(elMake('span', 'label', 'Content'));
      const seg = elMake('div', 'seg');
      const modes = [['', 'Style only'], ['text', 'Edit text'], ['html', 'Edit HTML']];
      let contentBox = null;
      for (const [mVal, mLbl] of modes) {
        const b = elMake('button', draftMode === mVal ? 'active' : '', mLbl);
        b.onclick = () => {
          draftMode = mVal;
          draftAction = 'modify';
          if (targetEl) {
            const orig = origMap.get(targetEl);
            if (mVal === 'text') draftContent = orig ? orig.text : (targetEl.textContent || '');
            else if (mVal === 'html') draftContent = orig ? orig.html : (targetEl.innerHTML || '');
            else draftContent = '';
          }
          applyAll();
          renderUI();
        };
        seg.appendChild(b);
      }
      body.appendChild(seg);

      if (draftMode === 'text' || draftMode === 'html') {
        contentBox = document.createElement('textarea');
        if (draftMode === 'html') contentBox.className = 'mono';
        contentBox.value = draftContent;
        contentBox.placeholder = draftMode === 'text' ? 'Replacement text...' : 'Replacement innerHTML...';
        contentBox.oninput = () => {
          draftAction = 'modify';
          draftContent = contentBox.value;
          applyAll();
        };
        body.appendChild(contentBox);
      }

      body.appendChild(elMake('span', 'label', 'Custom CSS'));
      const cssBox = document.createElement('textarea');
      cssBox.className = 'mono';
      cssBox.value = draftCss;
      cssBox.placeholder = 'color: #fff;\nfont-size: 16px;\nbackground: #1a1d24;';
      cssBox.oninput = () => {
        draftAction = 'modify';
        draftCss = cssBox.value;
        applyAll();
      };
      body.appendChild(cssBox);

      const chips = elMake('div', 'chips');
      const presets = [
        ['Hide', 'display: none;'],
        ['Bigger text', 'font-size: 18px;'],
        ['Smaller text', 'font-size: 12px;'],
        ['Dim', 'opacity: 0.35;'],
        ['Clear CSS', '']
      ];
      for (const [cLbl, cVal] of presets) {
        const chip = elMake('button', 'chip', cLbl);
        chip.onclick = () => {
          draftAction = 'modify';
          if (!cVal) draftCss = '';
          else draftCss = draftCss.trim() ? (draftCss.trim().replace(/;?$/, '; ') + cVal) : cVal;
          cssBox.value = draftCss;
          applyAll();
        };
        chips.appendChild(chip);
      }
      body.appendChild(chips);

      const actions = elMake('div', 'actions');
      const saveBtn = elMake('button', 'btn primary grow', editingId ? 'Update rule' : 'Save for site');
      saveBtn.onclick = () => postSave('modify');
      const delBtn = elMake('button', 'btn danger', 'Delete (Del)');
      delBtn.title = 'Delete element permanently (Del)';
      delBtn.onclick = () => postSave('delete');
      const revBtn = elMake('button', 'btn', 'Revert');
      revBtn.title = 'Revert unsaved changes';
      revBtn.onclick = () => {
        draftAction = 'modify';
        draftMode = '';
        draftContent = '';
        draftCss = '';
        editingId = '';
        applyAll();
        renderUI();
      };
      actions.appendChild(saveBtn);
      actions.appendChild(delBtn);
      actions.appendChild(revBtn);
      body.appendChild(actions);

      body.appendChild(elMake('div', 'hint', 'Changes replay automatically every time you visit this site. Open "Saved & Restore" anytime to bring back modified or deleted elements.'));
    } else {
      if (!rules.length) {
        body.appendChild(elMake('div', 'empty', 'No saved changes for this site yet.\nRight-click any element and choose "Modify elements" to edit or delete it permanently.'));
      } else {
        for (const r of rules) {
          const card = elMake('div', 'ruleCard');
          const top = elMake('div', 'rowBetween');
          top.appendChild(elMake('div', 'ruleTitle', r.label || r.selector));
          top.appendChild(elMake('span', 'badge ' + (r.action === 'delete' ? 'del' : 'mod'), r.action === 'delete' ? 'Deleted' : 'Modified'));
          card.appendChild(top);
          card.appendChild(elMake('div', 'ruleSel', r.selector));
          if (r.action === 'modify') {
            const parts = [];
            if (r.mode === 'text') parts.push('Text: "' + String(r.content || '').slice(0, 42) + '"');
            if (r.mode === 'html') parts.push('HTML replaced');
            if (r.css) parts.push('CSS: ' + String(r.css).replace(/\s+/g, ' ').slice(0, 48));
            if (parts.length) card.appendChild(elMake('div', 'ruleDesc', parts.join('  |  ')));
          }
          const btnRow = elMake('div', 'row');
          const eBtn = elMake('button', 'btn sm', 'Edit');
          eBtn.onclick = () => {
            const nodes = querySafe(r.selector);
            selectElement((nodes && nodes.length) ? nodes[0] : null, r);
            renderUI();
          };
          const resBtn = elMake('button', 'btn sm primary', 'Restore');
          resBtn.onclick = () => postDeleteRule(r.id);
          btnRow.appendChild(eBtn);
          btnRow.appendChild(resBtn);
          card.appendChild(btnRow);
          body.appendChild(card);
        }
      }
    }

    panel.appendChild(body);

    const ftr = elMake('div', 'ftr');
    const savedInfo = elMake('span', 'hint', rules.length === 1 ? '1 saved rule' : rules.length + ' saved rules');
    ftr.appendChild(savedInfo);
    if (rules.length > 0) {
      const restoreAll = elMake('button', 'btn sm danger', 'Restore all (' + rules.length + ')');
      restoreAll.onclick = postClearHost;
      ftr.appendChild(restoreAll);
    } else {
      const pickBtn2 = elMake('button', 'btn sm', 'Pick element');
      pickBtn2.onclick = startPicking;
      ftr.appendChild(pickBtn2);
    }
    panel.appendChild(ftr);

    root.appendChild(panel);
    updateHighlight();
  };

  window.__nanamiElementMods = {
    setRules(host, list) {
      activeHost = normHost(host || location.hostname);
      rules = Array.isArray(list) ? list.map((r) => ({
        id: String(r.id || ''),
        host: normHost(r.host || activeHost),
        selector: String(r.selector || ''),
        action: r.action === 'delete' ? 'delete' : 'modify',
        mode: (r.mode === 'text' || r.mode === 'html') ? r.mode : '',
        content: String(r.content || ''),
        css: String(r.css || ''),
        label: String(r.label || '')
      })) : [];
      ensureObserver();
      applyAll();
      if (uiOpen) renderUI();
    },
    openAtPoint(x, y) {
      ensureObserver();
      ensureOverlay();
      uiOpen = true;
      document.addEventListener('keydown', onKeyDown, true);
      window.addEventListener('scroll', updateHighlight, true);
      window.addEventListener('resize', updateHighlight, true);
      const hit = document.elementFromPoint(Number(x) || 0, Number(y) || 0);
      if (isValidTarget(hit)) {
        selectElement(hit, null);
      } else {
        targetEl = null;
        draftSelector = '';
        activeTab = rules.length ? 'list' : 'edit';
      }
      renderUI();
    },
    openRestoreList() {
      ensureObserver();
      ensureOverlay();
      uiOpen = true;
      activeTab = 'list';
      document.addEventListener('keydown', onKeyDown, true);
      window.addEventListener('scroll', updateHighlight, true);
      window.addEventListener('resize', updateHighlight, true);
      applyAll();
      renderUI();
    },
    _debug: { buildSelector, sanitizeCssDecls, applyAll, getRules: () => rules.slice(), getOrig: (el) => origMap.get(el) }
  };

  ensureObserver();
})();)JS";

    return s;
}

} // namespace nanami
