const { contextBridge, ipcRenderer } = require('electron');

contextBridge.exposeInMainWorld('nanami', {
  getInitState: () => ipcRenderer.invoke('nanami:get-init-state'),
  navigate: (input, newWindow) => ipcRenderer.invoke('nanami:navigate', { input, newWindow: !!newWindow }),
  navAction: (action) => ipcRenderer.invoke('nanami:nav-action', action),
  newWindow: (url) => ipcRenderer.invoke('nanami:new-window', url || ''),
  windowControl: (cmd) => ipcRenderer.invoke('nanami:window-control', cmd),
  setOverlayBounds: (panelOpen, panelWidth, spotlightOpen, findOpen) =>
    ipcRenderer.invoke('nanami:layout', { panelOpen, panelWidth, spotlightOpen, findOpen }),
  findInPage: (query, forward, findNext) =>
    ipcRenderer.invoke('nanami:find', { query, forward: forward !== false, findNext: !!findNext }),
  stopFind: () => ipcRenderer.invoke('nanami:stop-find'),
  updateSettings: (patch) => ipcRenderer.invoke('nanami:update-settings', patch),
  pickDownloadFolder: () => ipcRenderer.invoke('nanami:pick-download-folder'),
  resetDownloadFolder: () => ipcRenderer.invoke('nanami:reset-download-folder'),
  downloadAction: (id, action) => ipcRenderer.invoke('nanami:download-action', { id, action }),
  clearDownloads: () => ipcRenderer.invoke('nanami:clear-downloads'),
  toggleSiteShield: (host) => ipcRenderer.invoke('nanami:toggle-site-shield', host),
  clearHistory: () => ipcRenderer.invoke('nanami:clear-history'),
  loadUnpackedExtension: () => ipcRenderer.invoke('nanami:load-unpacked-extension'),
  removeExtension: (id) => ipcRenderer.invoke('nanami:remove-extension', id),
  checkUpdate: (channel) => ipcRenderer.invoke('nanami:check-update', channel),
  openExternal: (url) => ipcRenderer.invoke('nanami:open-external', url),
  onState: (cb) => {
    const fn = (_ev, data) => cb(data);
    ipcRenderer.on('nanami:state', fn);
    return () => ipcRenderer.removeListener('nanami:state', fn);
  },
  onShortcut: (cb) => {
    const fn = (_ev, name) => cb(name);
    ipcRenderer.on('nanami:shortcut', fn);
    return () => ipcRenderer.removeListener('nanami:shortcut', fn);
  },
  onFindResult: (cb) => {
    const fn = (_ev, res) => cb(res);
    ipcRenderer.on('nanami:find-result', fn);
    return () => ipcRenderer.removeListener('nanami:find-result', fn);
  },
  onToast: (cb) => {
    const fn = (_ev, msg) => cb(msg);
    ipcRenderer.on('nanami:toast', fn);
    return () => ipcRenderer.removeListener('nanami:toast', fn);
  }
});
