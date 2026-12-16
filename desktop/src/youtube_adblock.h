#pragma once

// YouTube Video Ad Pruner + Instant Skip Scriptlet (guarded by window.__nanamiYtAdblockEnabled)
// Separate from general Ad Blocking so users can toggle it off in 1 click if YouTube triggers anti-adblock.
inline constexpr wchar_t kNanamiYouTubeAdblockScript[] = LR"NANAMI_YT(
(() => {
  if (window.__nanamiYtAdblockInit) return;
  const host = (location.hostname || '').toLowerCase();
  if (!/(^|\.)youtube\.com$/.test(host)) return;
  window.__nanamiYtAdblockInit = true;
  if (typeof window.__nanamiYtAdblockEnabled === 'undefined') {
    window.__nanamiYtAdblockEnabled = true;
  }

  const prune = (obj) => {
    if (!window.__nanamiYtAdblockEnabled || !obj || typeof obj !== 'object') return obj;
    try {
      if (Array.isArray(obj.adPlacements)) obj.adPlacements = [];
      if (Array.isArray(obj.playerAds)) obj.playerAds = [];
      if (Array.isArray(obj.adSlots)) obj.adSlots = [];
      if (obj.adBreakHeartbeatParams) delete obj.adBreakHeartbeatParams;
      if (obj.playerResponse && typeof obj.playerResponse === 'object') {
        prune(obj.playerResponse);
      }
      if (Array.isArray(obj)) {
        for (let i = 0; i < obj.length; i++) {
          if (obj[i] && typeof obj[i] === 'object' && obj[i].playerResponse) {
            prune(obj[i].playerResponse);
          }
        }
      }
    } catch {}
    return obj;
  };

  // 1. Intercept JSON.parse for YouTube player/browse payloads
  const origParse = JSON.parse;
  JSON.parse = function (...args) {
    const res = origParse.apply(this, args);
    return window.__nanamiYtAdblockEnabled ? prune(res) : res;
  };

  // 2. Intercept Response.prototype.json for fetch(/youtubei/v1/player)
  const origJson = Response.prototype.json;
  Response.prototype.json = function (...args) {
    return origJson.apply(this, args).then((data) => (window.__nanamiYtAdblockEnabled ? prune(data) : data));
  };

  // 3. Intercept window.ytInitialPlayerResponse assignment
  let _initResp = window.ytInitialPlayerResponse;
  if (_initResp) prune(_initResp);
  try {
    Object.defineProperty(window, 'ytInitialPlayerResponse', {
      configurable: true,
      get() { return _initResp; },
      set(val) { _initResp = window.__nanamiYtAdblockEnabled ? prune(val) : val; }
    });
  } catch {}

  // 4. Fallback instant-skip + DOM ad cleanup
  const tick = () => {
    if (!window.__nanamiYtAdblockEnabled) return;
    try {
      const player = document.querySelector('.html5-video-player');
      if (player && (player.classList.contains('ad-showing') || player.classList.contains('ad-interrupting'))) {
        const video = player.querySelector('video');
        if (video) {
          video.muted = true;
          if (isFinite(video.duration) && video.duration > 0) {
            video.currentTime = video.duration;
          } else {
            video.playbackRate = 16;
          }
        }
        const skip = document.querySelector('.ytp-skip-ad-button, .ytp-ad-skip-button-modern, .ytp-ad-skip-button, .ytp-ad-overlay-close-button');
        if (skip) skip.click();
      }
    } catch {}
  };

  setInterval(tick, 350);
})();
)NANAMI_YT";
