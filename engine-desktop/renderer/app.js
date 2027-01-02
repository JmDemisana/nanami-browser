(() => {
  let state = null;
  let activeDrawer = null; // 'downloads' | 'shield' | 'history' | 'settings' | null
  let spotlightOpen = false;
  let findOpen = false;
  let stableStatus = 'Check stable release for this edition';
  let rotatorStatus = 'Check latest testing rotator for this edition';
  let pendingStableUrl = '';
  let pendingRotatorUrl = '';

  const $ = (id) => document.getElementById(id);

  function showToast(msg) {
    const el = $('toast');
    el.textContent = msg;
    el.classList.remove('hidden');
    clearTimeout(showToast._t);
    showToast._t = setTimeout(() => el.classList.add('hidden'), 2600);
  }

  function syncLayout() {
    window.nanami.setOverlayBounds(!!activeDrawer, 340, spotlightOpen, findOpen);
  }

  function openSpotlight() {
    spotlightOpen = true;
    $('spotlight-backdrop').classList.remove('hidden');
    const inp = $('spotlight-input');
    inp.value = state?.url || '';
    renderSpotlightHistory('');
    syncLayout();
    setTimeout(() => { inp.focus(); inp.select(); }, 20);
  }

  function closeSpotlight() {
    if (!spotlightOpen) return;
    spotlightOpen = false;
    $('spotlight-backdrop').classList.add('hidden');
    syncLayout();
  }

  function openFind() {
    if (!state?.hasNavigated) return;
    findOpen = true;
    $('find-bar').classList.remove('hidden');
    syncLayout();
    setTimeout(() => { $('find-input').focus(); $('find-input').select(); }, 20);
  }

  function closeFind() {
    if (!findOpen) return;
    findOpen = false;
    $('find-bar').classList.add('hidden');
    $('find-count').textContent = '0/0';
    window.nanami.stopFind();
    syncLayout();
  }

  function toggleDrawer(name) {
    activeDrawer = activeDrawer === name ? null : name;
    $('drawer').classList.toggle('hidden', !activeDrawer);
    ['downloads', 'shield', 'history', 'settings'].forEach((k) => {
      $('rail-' + k).classList.toggle('active', activeDrawer === k);
    });
    if (activeDrawer) renderDrawer();
    syncLayout();
  }

  function fmtBytes(n) {
    if (!n || n <= 0) return '0 B';
    const units = ['B', 'KB', 'MB', 'GB'];
    let i = 0; let v = n;
    while (v >= 1024 && i < units.length - 1) { v /= 1024; i++; }
    return `${v.toFixed(i === 0 ? 0 : 1)} ${units[i]}`;
  }

  function escapeHtml(s) {
    return String(s || '').replace(/[&<>"']/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));
  }

  function renderSpotlightHistory(filterText) {
    const box = $('spotlight-history');
    const q = (filterText || '').trim().toLowerCase();
    const list = (state?.history || []).filter((h) => !q || h.title.toLowerCase().includes(q) || h.url.toLowerCase().includes(q)).slice(0, 8);
    if (list.length === 0) {
      box.innerHTML = '';
      return;
    }
    box.innerHTML = list.map((h) => `
      <button class="spot-item" data-url="${escapeHtml(h.url)}">
        <span class="spot-item-title">${escapeHtml(h.title || h.url)}</span>
        <span class="spot-item-url">${escapeHtml(h.url)}</span>
      </button>
    `).join('');
    box.querySelectorAll('.spot-item').forEach((btn) => {
      btn.addEventListener('click', () => {
        closeSpotlight();
        window.nanami.navigate(btn.dataset.url, false);
      });
    });
  }

  function renderDrawer() {
    if (!state || !activeDrawer) return;
    const titleEl = $('drawer-title');
    const body = $('drawer-body');

    if (activeDrawer === 'downloads') {
      titleEl.textContent = 'Downloads';
      const items = state.downloads || [];
      let html = `
        <div class="card">
          <div class="card-row">
            <div>
              <div class="card-title">Always ask where to save</div>
              <div class="card-sub">${escapeHtml(state.settings.downloadDir || 'System Downloads folder')}</div>
            </div>
            <label class="switch">
              <input id="dl-ask-toggle" type="checkbox" ${state.settings.askDownloadLocation ? 'checked' : ''} />
              <span class="slider"></span>
            </label>
          </div>
          <div class="btn-row">
            <button id="dl-pick-folder" class="btn">Change Folder</button>
            <button id="dl-reset-folder" class="btn">Default</button>
            <button id="dl-clear" class="btn">Clear Finished</button>
          </div>
        </div>
      `;
      if (items.length === 0) {
        html += `<div class="card"><div class="card-sub">No downloads yet.</div></div>`;
      } else {
        for (const d of items) {
          const pct = d.totalBytes > 0 ? Math.min(100, Math.round((d.receivedBytes / d.totalBytes) * 100)) : 0;
          const active = d.state === 'progressing' || d.state === 'paused';
          html += `
            <div class="card">
              <div class="card-title">${escapeHtml(d.fileName)}</div>
              <div class="card-sub">${fmtBytes(d.receivedBytes)}${d.totalBytes ? ' / ' + fmtBytes(d.totalBytes) : ''} • ${escapeHtml(d.state)}</div>
              ${active ? `<div class="progress-track"><div class="progress-fill" style="width:${pct}%"></div></div>` : ''}
              <div class="btn-row">
                ${d.state === 'progressing' ? `<button class="btn" data-dl="${d.id}" data-act="pause">Pause</button>` : ''}
                ${d.state === 'paused' ? `<button class="btn btn-primary" data-dl="${d.id}" data-act="resume">Resume</button>` : ''}
                ${active ? `<button class="btn btn-danger" data-dl="${d.id}" data-act="cancel">Cancel</button>` : ''}
                ${d.state === 'completed' ? `<button class="btn btn-primary" data-dl="${d.id}" data-act="open">Open</button><button class="btn" data-dl="${d.id}" data-act="reveal">Folder</button>` : ''}
                <button class="btn" data-dl="${d.id}" data-act="remove">Remove</button>
              </div>
            </div>
          `;
        }
      }
      body.innerHTML = html;
      $('dl-ask-toggle')?.addEventListener('change', (e) => window.nanami.updateSettings({ askDownloadLocation: e.target.checked }));
      $('dl-pick-folder')?.addEventListener('click', () => window.nanami.pickDownloadFolder());
      $('dl-reset-folder')?.addEventListener('click', () => window.nanami.resetDownloadFolder());
      $('dl-clear')?.addEventListener('click', () => window.nanami.clearDownloads());
      body.querySelectorAll('[data-dl]').forEach((btn) => {
        btn.addEventListener('click', () => window.nanami.downloadAction(Number(btn.dataset.dl), btn.dataset.act));
      });
      return;
    }

    if (activeDrawer === 'shield') {
      titleEl.textContent = 'Shield';
      const host = state.host || '';
      const siteEnabled = state.settings.adblockEnabled && !state.siteShieldAllowed;
      body.innerHTML = `
        <div class="card">
          <div class="card-row">
            <div>
              <div class="card-title">Ad & Tracker Shield</div>
              <div class="card-sub">Blocks ads, trackers, and Bing/YouTube ad slots</div>
            </div>
            <label class="switch">
              <input id="shield-global-toggle" type="checkbox" ${state.settings.adblockEnabled ? 'checked' : ''} />
              <span class="slider"></span>
            </label>
          </div>
        </div>
        <div class="card">
          <div class="card-title">Blocked on this page: ${state.blockedCount || 0}</div>
          <div class="card-sub">${host ? 'Current site: ' + escapeHtml(host) : 'Open a website to manage per-site Shield.'}</div>
          ${host ? `<button id="shield-site-btn" class="btn ${siteEnabled ? '' : 'btn-primary'}">${siteEnabled ? 'Pause Shield on ' + escapeHtml(host) : 'Resume Shield on ' + escapeHtml(host)}</button>` : ''}
        </div>
      `;
      $('shield-global-toggle')?.addEventListener('change', (e) => window.nanami.updateSettings({ adblockEnabled: e.target.checked }));
      $('shield-site-btn')?.addEventListener('click', () => {
        window.nanami.toggleSiteShield(host);
        window.nanami.navAction('reload');
      });
      return;
    }

    if (activeDrawer === 'history') {
      titleEl.textContent = 'History';
      const list = state.history || [];
      let html = `<div class="btn-row"><button id="hist-clear" class="btn btn-danger">Clear History</button></div>`;
      if (list.length === 0) {
        html += `<div class="card"><div class="card-sub">No visited pages yet.</div></div>`;
      } else {
        for (const h of list) {
          html += `
            <div class="card" style="cursor:pointer" data-open-url="${escapeHtml(h.url)}">
              <div class="card-title">${escapeHtml(h.title || h.url)}</div>
              <div class="card-sub">${escapeHtml(h.url)}</div>
            </div>
          `;
        }
      }
      body.innerHTML = html;
      $('hist-clear')?.addEventListener('click', () => window.nanami.clearHistory());
      body.querySelectorAll('[data-open-url]').forEach((el) => {
        el.addEventListener('click', () => {
          toggleDrawer(null);
          window.nanami.navigate(el.dataset.openUrl, false);
        });
      });
      return;
    }

    if (activeDrawer === 'settings') {
      titleEl.textContent = 'Settings';
      const b = state.buildInfo || {};
      const exts = state.extensions || [];
      const extHtml = exts.length === 0
        ? `<div class="card-sub">No unpacked extensions loaded.</div>`
        : exts.map((e) => `
            <div class="card-row">
              <div>
                <div class="card-title">${escapeHtml(e.name)}</div>
                <div class="card-sub">v${escapeHtml(e.version)}</div>
              </div>
              <button class="btn btn-danger" data-rem-ext="${escapeHtml(e.id)}">Remove</button>
            </div>
          `).join('');

      body.innerHTML = `
        <div class="section-label">General</div>
        <div class="card">
          <div class="card-row">
            <div class="card-title">Search engine</div>
            <select id="set-search" class="select">
              <option value="bing" ${state.settings.searchEngine === 'bing' ? 'selected' : ''}>Bing</option>
              <option value="google" ${state.settings.searchEngine === 'google' ? 'selected' : ''}>Google</option>
              <option value="duckduckgo" ${state.settings.searchEngine === 'duckduckgo' ? 'selected' : ''}>DuckDuckGo</option>
              <option value="brave" ${state.settings.searchEngine === 'brave' ? 'selected' : ''}>Brave</option>
              <option value="startpage" ${state.settings.searchEngine === 'startpage' ? 'selected' : ''}>Startpage</option>
            </select>
          </div>
          <div class="card-row">
            <div class="card-title">Sidebar position</div>
            <select id="set-side" class="select">
              <option value="left" ${state.settings.sidebarSide === 'left' ? 'selected' : ''}>Left side</option>
              <option value="right" ${state.settings.sidebarSide === 'right' ? 'selected' : ''}>Right side</option>
            </select>
          </div>
        </div>

        <div class="section-label">Extensions</div>
        <div class="card">
          ${extHtml}
          <button id="ext-load-btn" class="btn">Load Unpacked Extension</button>
        </div>

        <div class="section-label">Edition & Separate Updates</div>
        <div class="card">
          <div class="card-title">${escapeHtml(b.editionTitle || b.edition || 'Desktop Engine')}</div>
          <div class="card-sub">${escapeHtml(b.buildLabel || '')} • Track: <code>${escapeHtml(b.edition || '')}</code></div>
          <div class="card-sub">Unless you specifically need the bundled engine, the system WebView edition is recommended on Windows and Android to keep the browser lighter and use fewer resources.</div>
          <button id="upd-stable-btn" class="btn btn-primary">${escapeHtml(stableStatus)}</button>
          <button id="upd-rotator-btn" class="btn">${escapeHtml(rotatorStatus)}</button>
        </div>
      `;

      $('set-search')?.addEventListener('change', (e) => window.nanami.updateSettings({ searchEngine: e.target.value }));
      $('set-side')?.addEventListener('change', (e) => window.nanami.updateSettings({ sidebarSide: e.target.value }));
      $('ext-load-btn')?.addEventListener('click', async () => {
        const res = await window.nanami.loadUnpackedExtension();
        if (res?.ok) showToast(`Loaded extension: ${res.name}`);
        else if (res?.error) showToast(`Extension error: ${res.error}`);
      });
      body.querySelectorAll('[data-rem-ext]').forEach((btn) => {
        btn.addEventListener('click', () => window.nanami.removeExtension(btn.dataset.remExt));
      });
      $('upd-stable-btn')?.addEventListener('click', async () => {
        if (pendingStableUrl) {
          window.nanami.openExternal(pendingStableUrl);
          return;
        }
        stableStatus = 'Checking stable...';
        renderDrawer();
        const r = await window.nanami.checkUpdate('stable');
        if (!r.ok) {
          stableStatus = r.error;
        } else if (r.hasUpdate) {
          pendingStableUrl = r.downloadUrl;
          stableStatus = `Download ${r.remoteLabel}`;
        } else {
          stableStatus = `Up to date (${r.remoteLabel})`;
        }
        renderDrawer();
      });
      $('upd-rotator-btn')?.addEventListener('click', async () => {
        if (pendingRotatorUrl) {
          window.nanami.openExternal(pendingRotatorUrl);
          return;
        }
        rotatorStatus = 'Checking rotator...';
        renderDrawer();
        const r = await window.nanami.checkUpdate('rotator');
        if (!r.ok) {
          rotatorStatus = r.error;
        } else if (r.hasUpdate) {
          pendingRotatorUrl = r.downloadUrl;
          rotatorStatus = `Download ${r.remoteLabel}`;
        } else {
          rotatorStatus = `Up to date (${r.remoteLabel})`;
        }
        renderDrawer();
      });
    }
  }

  function applyState(next) {
    state = next;
    $('app').classList.toggle('is-mac', state.platform === 'darwin');
    $('workspace').classList.toggle('rail-right', state.settings?.sidebarSide === 'right');
    $('page-title').textContent = state.title || 'Nanami Browser';
    $('edition-pill').textContent = state.buildInfo?.editionTitle || 'Engine';
    $('rail-back').disabled = !state.canGoBack;
    $('rail-forward').disabled = !state.canGoForward;
    $('empty-state').classList.toggle('hidden', !!state.hasNavigated);

    const b = state.buildInfo || {};
    $('hero-meta').textContent = `${b.editionTitle || 'Engine'} • ${b.buildLabel || ''} • Independent update track: ${b.edition || ''}.`;

    const activeDl = (state.downloads || []).filter((d) => d.state === 'progressing' || d.state === 'paused').length;
    const dlBadge = $('badge-downloads');
    dlBadge.textContent = String(activeDl);
    dlBadge.classList.toggle('hidden', activeDl === 0);

    const shBadge = $('badge-shield');
    shBadge.textContent = String(state.blockedCount || 0);
    shBadge.classList.toggle('hidden', !(state.blockedCount > 0));

    if (activeDrawer) renderDrawer();
  }

  // Wire controls
  $('btn-min').addEventListener('click', () => window.nanami.windowControl('minimize'));
  $('btn-max').addEventListener('click', () => window.nanami.windowControl('maximize'));
  $('btn-close').addEventListener('click', () => window.nanami.windowControl('close'));

  $('rail-new-win').addEventListener('click', () => window.nanami.newWindow(''));
  $('rail-address').addEventListener('click', openSpotlight);
  $('hero-open-spotlight').addEventListener('click', openSpotlight);
  $('rail-back').addEventListener('click', () => window.nanami.navAction('back'));
  $('rail-forward').addEventListener('click', () => window.nanami.navAction('forward'));
  $('rail-reload').addEventListener('click', () => window.nanami.navAction('reload'));
  $('rail-find').addEventListener('click', () => (findOpen ? closeFind() : openFind()));

  $('rail-downloads').addEventListener('click', () => toggleDrawer('downloads'));
  $('rail-shield').addEventListener('click', () => toggleDrawer('shield'));
  $('rail-history').addEventListener('click', () => toggleDrawer('history'));
  $('rail-settings').addEventListener('click', () => toggleDrawer('settings'));
  $('drawer-close').addEventListener('click', () => toggleDrawer(null));

  $('spotlight-backdrop').addEventListener('click', (e) => {
    if (e.target === $('spotlight-backdrop')) closeSpotlight();
  });
  $('spotlight-input').addEventListener('input', (e) => renderSpotlightHistory(e.target.value));
  $('spotlight-input').addEventListener('keydown', (e) => {
    if (e.key === 'Escape') {
      closeSpotlight();
    } else if (e.key === 'Enter') {
      const val = e.target.value.trim();
      if (!val) return;
      closeSpotlight();
      window.nanami.navigate(val, e.shiftKey);
    }
  });

  $('find-input').addEventListener('input', (e) => window.nanami.findInPage(e.target.value, true, false));
  $('find-input').addEventListener('keydown', (e) => {
    if (e.key === 'Escape') closeFind();
    else if (e.key === 'Enter') window.nanami.findInPage(e.target.value, !e.shiftKey, true);
  });
  $('find-next').addEventListener('click', () => window.nanami.findInPage($('find-input').value, true, true));
  $('find-prev').addEventListener('click', () => window.nanami.findInPage($('find-input').value, false, true));
  $('find-close').addEventListener('click', closeFind);

  window.nanami.onState(applyState);
  window.nanami.onShortcut((name) => {
    if (name === 'spotlight') spotlightOpen ? closeSpotlight() : openSpotlight();
    else if (name === 'find') openFind();
    else if (name === 'escape') {
      if (spotlightOpen) closeSpotlight();
      else if (findOpen) closeFind();
      else if (activeDrawer) toggleDrawer(null);
    }
  });
  window.nanami.onFindResult((res) => {
    $('find-count').textContent = `${res.activeMatchOrdinal || 0}/${res.matches || 0}`;
  });
  window.nanami.onToast(showToast);

  window.nanami.getInitState();
})();
