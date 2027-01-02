const { app, BrowserWindow, WebContentsView, ipcMain, dialog, shell, session, Menu } = require('electron');
const path = require('path');
const fs = require('fs');
const { pathToFileURL } = require('url');

const REPO = 'JmDemisana/nanami-browser';
const TITLEBAR_H = 36;
const RAIL_W = 50;
const FIND_H = 48;

const AD_HOST_PATTERNS = [
  'doubleclick.net', 'googlesyndication.com', 'googleadservices.com', 'adservice.google.com',
  'pagead2.googlesyndication.com', 'ads.youtube.com', 'adclick.g.doubleclick.net',
  'amazon-adsystem.com', 'adnxs.com', 'taboola.com', 'outbrain.com', 'criteo.com',
  'criteo.net', 'pubmatic.com', 'rubiconproject.com', 'openx.net', 'casalemedia.com',
  'moatads.com', 'scorecardresearch.com', 'quantserve.com', 'hotjar.com', 'clarity.ms',
  'bat.bing.com', 'ads.tiktok.com', 'analytics.tiktok.com', 'ads.twitter.com',
  'pixel.facebook.com', 'an.facebook.com', 'connect.facebook.net/signals',
  'popads.net', 'popcash.net', 'propellerads.com', 'exoclick.com', 'trafficjunky.net',
  'mgid.com', 'revcontent.com', 'zedo.com', 'bidswitch.net', 'adsrvr.org',
  'serving-sys.com', 'mathtag.com', 'turn.com', 'bluekai.com', 'krxd.net'
];

const AD_COSMETIC_CSS = `
  ins.adsbygoogle, [id^="google_ads_iframe"], .ad-container, .ad-banner,
  ytd-ad-slot-renderer, ytd-banner-promo-renderer, ytd-promoted-sparkles-web-renderer,
  ytd-display-ad-renderer, .ytp-ad-overlay-container, .ytp-ad-text-overlay,
  #b_results li.b_ad, .b_adTop, .b_adBottom { display: none !important; }
`;

const SEARCH_ENGINES = {
  bing: { name: 'Bing', url: 'https://www.bing.com/search?q=' },
  google: { name: 'Google', url: 'https://www.google.com/search?q=' },
  duckduckgo: { name: 'DuckDuckGo', url: 'https://duckduckgo.com/?q=' },
  brave: { name: 'Brave', url: 'https://search.brave.com/search?q=' },
  startpage: { name: 'Startpage', url: 'https://www.startpage.com/do/search?q=' }
};

function loadBuildInfo() {
  try {
    const raw = fs.readFileSync(path.join(__dirname, 'build-info.json'), 'utf8');
    return JSON.parse(raw);
  } catch {
    return {
      edition: process.platform === 'darwin' ? 'macos-engine' : (process.platform === 'linux' ? 'linux-appimage-engine' : 'win-engine'),
      editionTitle: 'Desktop (with Engine)',
      channel: 'rotator',
      release: 25,
      sequence: 1,
      buildCode: 25000,
      buildLabel: 'Rotator 25-01',
      versionName: '25.0-rotator.01'
    };
  }
}

const BUILD_INFO = loadBuildInfo();

function getStorePath(name) {
  return path.join(app.getPath('userData'), name);
}

function readJsonSafe(filePath, fallback) {
  try {
    if (!fs.existsSync(filePath)) return fallback;
    return JSON.parse(fs.readFileSync(filePath, 'utf8'));
  } catch {
    return fallback;
  }
}

function writeJsonSafe(filePath, data) {
  try {
    fs.mkdirSync(path.dirname(filePath), { recursive: true });
    fs.writeFileSync(filePath, JSON.stringify(data, null, 2), 'utf8');
  } catch (err) {
    console.error('Save failed:', filePath, err);
  }
}

let settings = Object.assign({
  searchEngine: 'bing',
  sidebarSide: 'left',
  adblockEnabled: true,
  shieldAllowlist: [],
  askDownloadLocation: false,
  downloadDir: '',
  unpackedExtensions: []
}, readJsonSafe(getStorePath('settings.json'), {}));

let historyEntries = readJsonSafe(getStorePath('history.json'), []);
if (!Array.isArray(historyEntries)) historyEntries = [];

const downloads = new Map();
const downloadItems = new Map();
let nextDownloadId = 1;
const windows = new Map(); // winId -> { win, view, state }

function saveSettings() {
  writeJsonSafe(getStorePath('settings.json'), settings);
}

function saveHistory() {
  if (historyEntries.length > 500) historyEntries = historyEntries.slice(0, 500);
  writeJsonSafe(getStorePath('history.json'), historyEntries);
}

function getEffectiveDownloadDir() {
  if (settings.downloadDir && fs.existsSync(settings.downloadDir)) {
    return settings.downloadDir;
  }
  return app.getPath('downloads');
}

function resolveUserInputToUrl(rawInput) {
  const trimmed = String(rawInput || '').trim();
  if (!trimmed) return '';

  // Direct schemes
  if (/^(https?|file|about|chrome-extension|data|blob|mailto):/i.test(trimmed)) {
    return trimmed;
  }

  // Local filesystem path (Windows drive, UNC, or POSIX absolute path)
  const unquoted = trimmed.replace(/^["']|["']$/g, '');
  const looksWinPath = /^[a-zA-Z]:[\\/]/.test(unquoted) || /^\\\\[^\\]+\\[^\\]+/.test(unquoted);
  const looksPosixPath = unquoted.startsWith('/') && !unquoted.startsWith('//');
  if (looksWinPath || looksPosixPath) {
    try {
      return pathToFileURL(unquoted).href;
    } catch {
      // fall through
    }
  }
  if (fs.existsSync(unquoted)) {
    try {
      return pathToFileURL(path.resolve(unquoted)).href;
    } catch {
      // fall through
    }
  }

  // Hostname / IP / localhost with no spaces
  if (!/\s/.test(trimmed)) {
    if (/^localhost(:\d+)?(\/.*)?$/i.test(trimmed) || /^\d{1,3}(\.\d{1,3}){3}(:\d+)?(\/.*)?$/.test(trimmed)) {
      return `http://${trimmed}`;
    }
    if (/^[a-z0-9-]+(\.[a-z0-9-]+)+(:\d+)?(\/.*)?$/i.test(trimmed)) {
      return `https://${trimmed}`;
    }
  }

  const eng = SEARCH_ENGINES[settings.searchEngine] || SEARCH_ENGINES.bing;
  return eng.url + encodeURIComponent(trimmed);
}

function extractHost(urlStr) {
  try {
    const u = new URL(urlStr);
    if (u.protocol === 'http:' || u.protocol === 'https:') {
      return u.hostname.toLowerCase();
    }
    return '';
  } catch {
    return '';
  }
}

function isHostAllowedByShield(host) {
  if (!host) return true;
  return Array.isArray(settings.shieldAllowlist) && settings.shieldAllowlist.includes(host);
}

function shouldBlockAdUrl(urlStr, pageHost) {
  if (!settings.adblockEnabled) return false;
  if (pageHost && isHostAllowedByShield(pageHost)) return false;
  let u;
  try {
    u = new URL(urlStr);
  } catch {
    return false;
  }
  if (u.protocol !== 'http:' && u.protocol !== 'https:') return false;
  const host = u.hostname.toLowerCase();
  const full = `${host}${u.pathname}`.toLowerCase();
  for (const pat of AD_HOST_PATTERNS) {
    if (pat.includes('/')) {
      if (full.includes(pat)) return true;
    } else if (host === pat || host.endsWith('.' + pat)) {
      return true;
    }
  }
  if ((host.endsWith('youtube.com') || host.endsWith('googlevideo.com')) &&
      (u.pathname.startsWith('/api/stats/ads') || u.pathname.startsWith('/pagead/') || u.pathname.includes('/ptracking'))) {
    return true;
  }
  return false;
}

function getSerializedDownloads() {
  return Array.from(downloads.values()).sort((a, b) => b.id - a.id);
}

function getLoadedExtensionsList() {
  try {
    const exts = session.defaultSession.extensions
      ? session.defaultSession.extensions.getAllExtensions()
      : session.defaultSession.getAllExtensions();
    return exts.map((e) => ({ id: e.id, name: e.name, version: e.version, path: e.path }));
  } catch {
    return [];
  }
}

function broadcastStateToAll() {
  for (const entry of windows.values()) {
    pushWindowState(entry);
  }
}

function pushWindowState(entry) {
  if (!entry || entry.win.isDestroyed()) return;
  const wc = entry.view.webContents;
  const url = entry.hasNavigated ? wc.getURL() : '';
  const host = extractHost(url);
  const payload = {
    buildInfo: BUILD_INFO,
    platform: process.platform,
    isMaximized: entry.win.isMaximized(),
    hasNavigated: entry.hasNavigated,
    url,
    host,
    title: entry.hasNavigated ? (wc.getTitle() || url || 'Nanami Browser') : 'Nanami Browser',
    isLoading: entry.isLoading,
    canGoBack: wc.navigationHistory ? wc.navigationHistory.canGoBack() : wc.canGoBack(),
    canGoForward: wc.navigationHistory ? wc.navigationHistory.canGoForward() : wc.canGoForward(),
    blockedCount: entry.blockedCount,
    siteShieldAllowed: host ? isHostAllowedByShield(host) : false,
    settings,
    downloads: getSerializedDownloads(),
    history: historyEntries.slice(0, 120),
    extensions: getLoadedExtensionsList()
  };
  entry.win.webContents.send('nanami:state', payload);
}

function updateViewBounds(entry) {
  if (!entry || entry.win.isDestroyed()) return;
  const [w, h] = entry.win.getContentSize();
  const layout = entry.layout;

  if (!entry.hasNavigated || layout.spotlightOpen) {
    entry.view.setVisible(false);
    return;
  }

  entry.view.setVisible(true);
  const top = TITLEBAR_H + (layout.findOpen ? FIND_H : 0);
  const panelW = layout.panelOpen ? Math.min(layout.panelWidth || 340, Math.max(240, w - RAIL_W - 120)) : 0;
  const sideOffset = RAIL_W + panelW;
  const x = settings.sidebarSide === 'right' ? 0 : sideOffset;
  const viewW = Math.max(0, w - sideOffset);
  const viewH = Math.max(0, h - top);
  entry.view.setBounds({ x, y: top, width: viewW, height: viewH });
}

function attachShortcuts(entry, webContents) {
  webContents.on('before-input-event', (event, input) => {
    if (input.type !== 'keyDown') return;
    const mod = process.platform === 'darwin' ? input.meta : input.control;
    const key = String(input.key || '').toLowerCase();

    if ((mod && key === ' ') || (mod && key === 'l')) {
      event.preventDefault();
      entry.win.webContents.send('nanami:shortcut', 'spotlight');
    } else if (mod && key === 'f') {
      event.preventDefault();
      entry.win.webContents.send('nanami:shortcut', 'find');
    } else if (mod && key === 'n') {
      event.preventDefault();
      createBrowserWindow('');
    } else if (mod && key === 'r') {
      event.preventDefault();
      if (entry.hasNavigated) entry.view.webContents.reload();
    } else if (key === 'f5') {
      event.preventDefault();
      if (entry.hasNavigated) entry.view.webContents.reload();
    } else if (input.alt && key === 'arrowleft') {
      event.preventDefault();
      if (entry.view.webContents.navigationHistory?.canGoBack()) {
        entry.view.webContents.navigationHistory.goBack();
      }
    } else if (input.alt && key === 'arrowright') {
      event.preventDefault();
      if (entry.view.webContents.navigationHistory?.canGoForward()) {
        entry.view.webContents.navigationHistory.goForward();
      }
    } else if (key === 'escape') {
      entry.win.webContents.send('nanami:shortcut', 'escape');
    }
  });
}

function createBrowserWindow(initialUrl) {
  const isMac = process.platform === 'darwin';
  const win = new BrowserWindow({
    width: 1280,
    height: 820,
    minWidth: 720,
    minHeight: 500,
    backgroundColor: '#0B0D12',
    frame: false,
    titleBarStyle: isMac ? 'hiddenInset' : 'hidden',
    icon: path.join(__dirname, 'assets', process.platform === 'win32' ? 'app.ico' : 'icon.png'),
    webPreferences: {
      preload: path.join(__dirname, 'preload.js'),
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: true
    }
  });

  const view = new WebContentsView({
    webPreferences: {
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: true,
      plugins: true
    }
  });
  win.contentView.addChildView(view);
  view.setVisible(false);

  const entry = {
    id: win.id,
    win,
    view,
    hasNavigated: false,
    isLoading: false,
    blockedCount: 0,
    layout: { panelOpen: false, panelWidth: 340, spotlightOpen: false, findOpen: false }
  };
  windows.set(win.id, entry);

  win.loadFile(path.join(__dirname, 'renderer', 'index.html'));

  attachShortcuts(entry, win.webContents);
  attachShortcuts(entry, view.webContents);

  const wc = view.webContents;

  wc.setWindowOpenHandler(({ url }) => {
    const curUrl = wc.getURL() || '';
    const isBingSearch = /^https?:\/\/(www\.)?bing\.com\/search/i.test(curUrl);
    if (isBingSearch && /^https?:/i.test(url)) {
      wc.loadURL(url);
      return { action: 'deny' };
    }
    if (/^(https?|file):/i.test(url)) {
      createBrowserWindow(url);
      return { action: 'deny' };
    }
    return { action: 'deny' };
  });

  wc.on('did-start-loading', () => {
    entry.isLoading = true;
    pushWindowState(entry);
  });

  wc.on('did-stop-loading', () => {
    entry.isLoading = false;
    pushWindowState(entry);
  });

  wc.on('did-navigate', (_ev, url) => {
    entry.hasNavigated = true;
    entry.blockedCount = 0;
    updateViewBounds(entry);
    recordHistory(url, wc.getTitle());
    pushWindowState(entry);
  });

  wc.on('did-navigate-in-page', (_ev, url) => {
    entry.hasNavigated = true;
    recordHistory(url, wc.getTitle());
    pushWindowState(entry);
  });

  wc.on('page-title-updated', (_ev, title) => {
    win.setTitle(title ? `${title} - Nanami Browser` : 'Nanami Browser');
    if (entry.hasNavigated) {
      recordHistory(wc.getURL(), title);
    }
    pushWindowState(entry);
  });

  wc.on('dom-ready', () => {
    const curUrl = wc.getURL() || '';
    if (settings.adblockEnabled && /^https?:/i.test(curUrl)) {
      const host = extractHost(curUrl);
      if (!isHostAllowedByShield(host)) {
        wc.insertCSS(AD_COSMETIC_CSS).catch(() => {});
      }
    }
  });

  wc.on('found-in-page', (_ev, res) => {
    if (!win.isDestroyed()) {
      win.webContents.send('nanami:find-result', {
        activeMatchOrdinal: res.activeMatchOrdinal || 0,
        matches: res.matches || 0
      });
    }
  });

  win.on('resize', () => updateViewBounds(entry));
  win.on('maximize', () => { updateViewBounds(entry); pushWindowState(entry); });
  win.on('unmaximize', () => { updateViewBounds(entry); pushWindowState(entry); });
  win.on('closed', () => {
    windows.delete(entry.id);
  });

  win.webContents.once('did-finish-load', () => {
    if (initialUrl) {
      const resolved = resolveUserInputToUrl(initialUrl);
      if (resolved) {
        entry.hasNavigated = true;
        updateViewBounds(entry);
        wc.loadURL(resolved).catch(() => {});
      }
    }
    pushWindowState(entry);
  });

  return entry;
}

function recordHistory(url, title) {
  if (!url || !/^https?:/i.test(url)) return;
  const cleanTitle = (title || url).trim();
  const idx = historyEntries.findIndex((h) => h.url === url);
  if (idx >= 0) historyEntries.splice(idx, 1);
  historyEntries.unshift({ url, title: cleanTitle, visitedAt: Date.now() });
  saveHistory();
}

function setupSessionHooks() {
  const ses = session.defaultSession;

  // Ad & tracker shield
  ses.webRequest.onBeforeRequest((details, callback) => {
    let pageHost = '';
    if (details.webContentsId) {
      for (const entry of windows.values()) {
        if (entry.view.webContents.id === details.webContentsId) {
          pageHost = extractHost(entry.view.webContents.getURL());
          if (shouldBlockAdUrl(details.url, pageHost)) {
            entry.blockedCount += 1;
            pushWindowState(entry);
            return callback({ cancel: true });
          }
          break;
        }
      }
    }
    callback({ cancel: false });
  });

  // Downloads handler
  ses.on('will-download', async (_event, item, webContents) => {
    const id = nextDownloadId++;
    const fileName = item.getFilename() || `download-${id}`;
    const targetDir = getEffectiveDownloadDir();
    let savePath = path.join(targetDir, fileName);

    if (settings.askDownloadLocation) {
      const ownerWin = BrowserWindow.fromWebContents(webContents) || BrowserWindow.getFocusedWindow();
      const res = await dialog.showSaveDialog(ownerWin || undefined, {
        defaultPath: savePath,
        title: 'Save Download'
      });
      if (res.canceled || !res.filePath) {
        item.cancel();
        return;
      }
      savePath = res.filePath;
    } else {
      // Avoid clobbering existing files
      let suffix = 1;
      const ext = path.extname(fileName);
      const base = path.basename(fileName, ext);
      while (fs.existsSync(savePath)) {
        savePath = path.join(targetDir, `${base} (${suffix++})${ext}`);
      }
    }

    item.setSavePath(savePath);
    const rec = {
      id,
      fileName: path.basename(savePath),
      url: item.getURL(),
      savePath,
      receivedBytes: 0,
      totalBytes: item.getTotalBytes(),
      state: 'progressing',
      isPaused: false,
      startedAt: Date.now()
    };
    downloads.set(id, rec);
    downloadItems.set(id, item);
    broadcastStateToAll();

    item.on('updated', (_ev, state) => {
      rec.receivedBytes = item.getReceivedBytes();
      rec.totalBytes = item.getTotalBytes();
      rec.isPaused = item.isPaused();
      rec.state = state === 'interrupted' ? 'interrupted' : (rec.isPaused ? 'paused' : 'progressing');
      broadcastStateToAll();
    });

    item.once('done', (_ev, state) => {
      rec.receivedBytes = item.getReceivedBytes();
      rec.totalBytes = item.getTotalBytes();
      rec.isPaused = false;
      rec.state = state;
      downloadItems.delete(id);
      broadcastStateToAll();
    });
  });
}

async function restoreSavedExtensions() {
  if (!Array.isArray(settings.unpackedExtensions)) return;
  const loader = session.defaultSession.extensions?.loadExtension
    ? (p) => session.defaultSession.extensions.loadExtension(p, { allowFileAccess: true })
    : (p) => session.defaultSession.loadExtension(p, { allowFileAccess: true });
  for (const dir of settings.unpackedExtensions) {
    if (dir && fs.existsSync(dir)) {
      try {
        await loader(dir);
      } catch (err) {
        console.warn('Could not load saved extension:', dir, err.message);
      }
    }
  }
}

async function fetchEditionUpdate(targetChannel) {
  const channel = targetChannel === 'stable' ? 'stable' : 'rotator';
  const tag = `${BUILD_INFO.edition}-${channel}`;
  const url = `https://github.com/${REPO}/releases/download/${tag}/update.json?t=${Date.now()}`;
  try {
    const res = await fetch(url, { redirect: 'follow' });
    if (!res.ok) {
      return { ok: false, error: `No ${channel} build published yet for ${BUILD_INFO.edition} (HTTP ${res.status}).`, tag };
    }
    const data = await res.json();
    const curCode = Number(BUILD_INFO.buildCode || 0);
    const curSeq = Number(BUILD_INFO.sequence || 0);
    const curIsRotator = String(BUILD_INFO.channel) === 'rotator';
    const remCode = Number(data.buildCode || 0);
    const remSeq = Number(data.sequence || 0);

    let hasUpdate = false;
    if (channel === 'stable') {
      hasUpdate = remCode > curCode || (curIsRotator && remCode === curCode);
    } else {
      hasUpdate = remCode > curCode || (!curIsRotator && remCode === curCode) || (remCode === curCode && remSeq > curSeq);
    }

    return {
      ok: true,
      tag,
      channel,
      hasUpdate,
      remoteLabel: data.buildLabel || data.versionName || tag,
      downloadUrl: data.downloadUrl || `https://github.com/${REPO}/releases/tag/${tag}`,
      releasePage: `https://github.com/${REPO}/releases/tag/${tag}`
    };
  } catch (err) {
    return { ok: false, error: `Could not check ${tag}: ${err.message}`, tag };
  }
}

function getEntryFromEvent(event) {
  const win = BrowserWindow.fromWebContents(event.sender);
  return win ? windows.get(win.id) : null;
}

function registerIpc() {
  ipcMain.handle('nanami:get-init-state', (ev) => {
    const entry = getEntryFromEvent(ev);
    if (entry) pushWindowState(entry);
    return { ok: true };
  });

  ipcMain.handle('nanami:navigate', (ev, { input, newWindow }) => {
    const entry = getEntryFromEvent(ev);
    const resolved = resolveUserInputToUrl(input);
    if (!resolved) return { ok: false };
    if (newWindow) {
      createBrowserWindow(resolved);
      return { ok: true };
    }
    if (!entry) return { ok: false };
    entry.hasNavigated = true;
    entry.layout.spotlightOpen = false;
    updateViewBounds(entry);
    entry.view.webContents.loadURL(resolved).catch(() => {});
    pushWindowState(entry);
    return { ok: true };
  });

  ipcMain.handle('nanami:nav-action', (ev, action) => {
    const entry = getEntryFromEvent(ev);
    if (!entry) return;
    const wc = entry.view.webContents;
    if (action === 'back' && wc.navigationHistory?.canGoBack()) wc.navigationHistory.goBack();
    else if (action === 'forward' && wc.navigationHistory?.canGoForward()) wc.navigationHistory.goForward();
    else if (action === 'reload') {
      if (entry.isLoading) wc.stop();
      else if (entry.hasNavigated) wc.reload();
    }
    pushWindowState(entry);
  });

  ipcMain.handle('nanami:new-window', (_ev, url) => {
    createBrowserWindow(url || '');
  });

  ipcMain.handle('nanami:window-control', (ev, cmd) => {
    const entry = getEntryFromEvent(ev);
    if (!entry) return;
    if (cmd === 'minimize') entry.win.minimize();
    else if (cmd === 'maximize') {
      if (entry.win.isMaximized()) entry.win.unmaximize();
      else entry.win.maximize();
    } else if (cmd === 'close') entry.win.close();
  });

  ipcMain.handle('nanami:layout', (ev, layout) => {
    const entry = getEntryFromEvent(ev);
    if (!entry) return;
    entry.layout = Object.assign(entry.layout, layout || {});
    updateViewBounds(entry);
  });

  ipcMain.handle('nanami:find', (ev, { query, forward, findNext }) => {
    const entry = getEntryFromEvent(ev);
    if (!entry || !entry.hasNavigated) return;
    if (!query) {
      entry.view.webContents.stopFindInPage('clearSelection');
      return;
    }
    entry.view.webContents.findInPage(query, { forward, findNext });
  });

  ipcMain.handle('nanami:stop-find', (ev) => {
    const entry = getEntryFromEvent(ev);
    if (!entry) return;
    entry.view.webContents.stopFindInPage('clearSelection');
  });

  ipcMain.handle('nanami:update-settings', (_ev, patch) => {
    settings = Object.assign({}, settings, patch || {});
    saveSettings();
    for (const entry of windows.values()) {
      updateViewBounds(entry);
      pushWindowState(entry);
    }
    return settings;
  });

  ipcMain.handle('nanami:pick-download-folder', async (ev) => {
    const entry = getEntryFromEvent(ev);
    const res = await dialog.showOpenDialog(entry?.win, {
      title: 'Choose Downloads Folder',
      properties: ['openDirectory', 'createDirectory']
    });
    if (res.canceled || !res.filePaths?.[0]) return null;
    settings.downloadDir = res.filePaths[0];
    saveSettings();
    broadcastStateToAll();
    return settings.downloadDir;
  });

  ipcMain.handle('nanami:reset-download-folder', () => {
    settings.downloadDir = '';
    saveSettings();
    broadcastStateToAll();
    return getEffectiveDownloadDir();
  });

  ipcMain.handle('nanami:download-action', (_ev, { id, action }) => {
    const rec = downloads.get(id);
    const item = downloadItems.get(id);
    if (!rec) return;
    if (action === 'pause' && item && !item.isPaused()) item.pause();
    else if (action === 'resume' && item && item.canResume()) item.resume();
    else if (action === 'cancel' && item) item.cancel();
    else if (action === 'open' && rec.savePath && fs.existsSync(rec.savePath)) shell.openPath(rec.savePath);
    else if (action === 'reveal' && rec.savePath && fs.existsSync(rec.savePath)) shell.showItemInFolder(rec.savePath);
    else if (action === 'remove') {
      if (item) item.cancel();
      downloads.delete(id);
      downloadItems.delete(id);
    }
    broadcastStateToAll();
  });

  ipcMain.handle('nanami:clear-downloads', () => {
    for (const [id, rec] of downloads.entries()) {
      if (rec.state !== 'progressing' && rec.state !== 'paused') {
        downloads.delete(id);
      }
    }
    broadcastStateToAll();
  });

  ipcMain.handle('nanami:toggle-site-shield', (_ev, host) => {
    if (!host) return;
    const list = new Set(Array.isArray(settings.shieldAllowlist) ? settings.shieldAllowlist : []);
    if (list.has(host)) list.delete(host);
    else list.add(host);
    settings.shieldAllowlist = Array.from(list);
    saveSettings();
    broadcastStateToAll();
  });

  ipcMain.handle('nanami:clear-history', () => {
    historyEntries = [];
    saveHistory();
    broadcastStateToAll();
  });

  ipcMain.handle('nanami:load-unpacked-extension', async (ev) => {
    const entry = getEntryFromEvent(ev);
    const res = await dialog.showOpenDialog(entry?.win, {
      title: 'Load Unpacked Chromium Extension Folder',
      properties: ['openDirectory']
    });
    if (res.canceled || !res.filePaths?.[0]) return { ok: false };
    const dir = res.filePaths[0];
    try {
      const loader = session.defaultSession.extensions?.loadExtension
        ? (p) => session.defaultSession.extensions.loadExtension(p, { allowFileAccess: true })
        : (p) => session.defaultSession.loadExtension(p, { allowFileAccess: true });
      const ext = await loader(dir);
      const saved = new Set(settings.unpackedExtensions || []);
      saved.add(dir);
      settings.unpackedExtensions = Array.from(saved);
      saveSettings();
      broadcastStateToAll();
      return { ok: true, name: ext.name };
    } catch (err) {
      return { ok: false, error: err.message };
    }
  });

  ipcMain.handle('nanami:remove-extension', (_ev, id) => {
    try {
      const list = getLoadedExtensionsList();
      const target = list.find((e) => e.id === id);
      if (session.defaultSession.extensions?.removeExtension) {
        session.defaultSession.extensions.removeExtension(id);
      } else if (session.defaultSession.removeExtension) {
        session.defaultSession.removeExtension(id);
      }
      if (target?.path) {
        settings.unpackedExtensions = (settings.unpackedExtensions || []).filter((p) => p !== target.path);
        saveSettings();
      }
      broadcastStateToAll();
      return { ok: true };
    } catch (err) {
      return { ok: false, error: err.message };
    }
  });

  ipcMain.handle('nanami:check-update', (_ev, channel) => fetchEditionUpdate(channel));

  ipcMain.handle('nanami:open-external', (_ev, url) => {
    if (/^https?:/i.test(url)) shell.openExternal(url);
  });
}

function extractStartupTarget(argv) {
  const args = (argv || []).slice(app.isPackaged ? 1 : 2);
  for (const a of args) {
    if (!a || a.startsWith('--') || a.startsWith('-')) continue;
    return a;
  }
  return '';
}

const gotLock = app.requestSingleInstanceLock();
if (!gotLock) {
  app.quit();
} else {
  app.on('second-instance', (_ev, argv) => {
    const target = extractStartupTarget(argv);
    createBrowserWindow(target);
  });

  app.on('open-file', (ev, filePath) => {
    ev.preventDefault();
    if (app.isReady()) createBrowserWindow(filePath);
  });

  app.whenReady().then(async () => {
    Menu.setApplicationMenu(null);
    setupSessionHooks();
    registerIpc();
    await restoreSavedExtensions();
    const startTarget = extractStartupTarget(process.argv);
    createBrowserWindow(startTarget);

    app.on('activate', () => {
      if (windows.size === 0) createBrowserWindow('');
    });
  });

  app.on('window-all-closed', () => {
    if (process.platform !== 'darwin') app.quit();
  });
}
