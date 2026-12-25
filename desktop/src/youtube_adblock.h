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

  const YT_AD_CSS_ID = 'nanami-yt-adblock-css';
  const YT_AD_CSS =
    'ytd-ad-slot-renderer,ytm-ad-slot-renderer,ad-slot-renderer,' +
    'ytd-in-feed-ad-layout-renderer,ytm-in-feed-ad-layout-renderer,' +
    'ytd-search-pyv-renderer,ytd-promoted-video-renderer,ytm-promoted-video-renderer,' +
    'ytd-promoted-sparkles-text-search-renderer,ytm-promoted-sparkles-text-search-renderer,' +
    'ytd-promoted-sparkles-web-renderer,ytm-promoted-sparkles-web-renderer,' +
    'ytd-compact-promoted-video-renderer,ytm-compact-promoted-video-renderer,' +
    'ytd-display-ad-renderer,ytd-action-companion-ad-renderer,ytm-companion-ad-renderer,' +
    'ytd-banner-promo-renderer,ytd-statement-banner-renderer,' +
    'ytd-brand-video-singleton-renderer,ytd-brand-video-shelf-renderer,' +
    'ytm-brand-video-singleton-renderer,ytm-brand-video-shelf-renderer,' +
    'ytd-merch-shelf-renderer,feed-ad-metadata-view-model,ad-avatar-lockup-view-model,' +
    'yt-ad-badge-view-model,ad-badge-view-model,#masthead-ad,#player-ads,' +
    '.ytp-ad-module,.ytp-ad-overlay-container,.ytp-ad-image-overlay,' +
    'ytd-engagement-panel-section-list-renderer[target-id="engagement-panel-ads"],' +
    'ytd-rich-item-renderer:has(ytd-ad-slot-renderer,ad-slot-renderer,ytd-in-feed-ad-layout-renderer,feed-ad-metadata-view-model),' +
    'ytm-rich-item-renderer:has(ytm-ad-slot-renderer,ad-slot-renderer,feed-ad-metadata-view-model),' +
    'ytm-item-section-renderer:has(> ad-slot-renderer,> ytm-ad-slot-renderer,> ytm-promoted-sparkles-text-search-renderer,> ytm-promoted-sparkles-web-renderer,> ytm-promoted-video-renderer)' +
    '{display:none!important;}';

  const syncAdCss = () => {
    try {
      const existing = document.getElementById(YT_AD_CSS_ID);
      if (window.__nanamiYtAdblockEnabled) {
        if (!existing) {
          const st = document.createElement('style');
          st.id = YT_AD_CSS_ID;
          st.textContent = YT_AD_CSS;
          (document.head || document.documentElement)?.appendChild(st);
        }
      } else if (existing) {
        existing.remove();
      }
    } catch {}
  };

  const AD_KEYS = new Set([
    'adSlotRenderer', 'promotedSparklesTextSearchRenderer', 'promotedSparklesWebRenderer',
    'searchPyvRenderer', 'promotedVideoRenderer', 'compactPromotedVideoRenderer',
    'compactPromotedItemRenderer', 'displayAdRenderer', 'bannerPromoRenderer',
    'statementBannerRenderer', 'primetimePromoRenderer', 'brandVideoSingletonRenderer',
    'brandVideoShelfRenderer', 'inFeedAdLayoutRenderer', 'actionCompanionAdRenderer',
    'carouselAdRenderer', 'adPreviewRenderer', 'feedAdMetadataViewModel'
  ]);

  const isAdItem = (item) => {
    if (!item || typeof item !== 'object') return false;
    for (const k of AD_KEYS) {
      if (Object.prototype.hasOwnProperty.call(item, k)) return true;
    }
    const rich = item.richItemRenderer && item.richItemRenderer.content;
    if (rich && (rich.adSlotRenderer || rich.inFeedAdLayoutRenderer)) return true;
    const ep = item.engagementPanelSectionListRenderer;
    if (ep && ep.targetId === 'engagement-panel-ads') return true;
    return false;
  };

  const prune = (obj, depth = 0, seen = null) => {
    if (!window.__nanamiYtAdblockEnabled || !obj || typeof obj !== 'object' || depth > 18) return obj;
    try {
      if (!seen) seen = new WeakSet();
      if (seen.has(obj)) return obj;
      seen.add(obj);

      if (Array.isArray(obj)) {
        for (let i = obj.length - 1; i >= 0; i--) {
          const it = obj[i];
          if (isAdItem(it)) {
            obj.splice(i, 1);
          } else if (it && typeof it === 'object') {
            prune(it, depth + 1, seen);
          }
        }
        return obj;
      }

      if (Array.isArray(obj.adPlacements)) obj.adPlacements = [];
      if (Array.isArray(obj.playerAds)) obj.playerAds = [];
      if (Array.isArray(obj.adSlots)) obj.adSlots = [];
      if (obj.adBreakHeartbeatParams) delete obj.adBreakHeartbeatParams;
      for (const k of AD_KEYS) {
        if (Object.prototype.hasOwnProperty.call(obj, k)) {
          delete obj[k];
        }
      }
      const keys = Object.keys(obj);
      for (let i = 0; i < keys.length; i++) {
        const val = obj[keys[i]];
        if (val && typeof val === 'object') prune(val, depth + 1, seen);
      }
    } catch {}
    return obj;
  };

  // 1. Intercept JSON.parse for YouTube player/search/browse payloads (fast-path non-YT JSON)
  const origParse = JSON.parse;
  JSON.parse = function (...args) {
    const res = origParse.apply(this, args);
    if (!window.__nanamiYtAdblockEnabled || !res || typeof res !== 'object') return res;
    if (res.adPlacements || res.playerAds || res.adSlots || res.contents || res.onResponseReceivedCommands || res.engagementPanels) {
      return prune(res);
    }
    return res;
  };

  // 2. Intercept Response.prototype.json for fetch(/youtubei/v1/player|search|browse)
  const origJson = Response.prototype.json;
  Response.prototype.json = function (...args) {
    return origJson.apply(this, args).then((data) => (window.__nanamiYtAdblockEnabled ? prune(data) : data));
  };

  // 3. Intercept window.ytInitialPlayerResponse & window.ytInitialData
  const hookProp = (name) => {
    let val = window[name];
    if (val) prune(val);
    try {
      Object.defineProperty(window, name, {
        configurable: true,
        get() { return val; },
        set(v) { val = window.__nanamiYtAdblockEnabled ? prune(v) : v; }
      });
    } catch {}
  };
  hookProp('ytInitialPlayerResponse');
  hookProp('ytInitialData');

  // 4. Active DOM ad sweeper for search/feed sponsored cards
  const AD_CARD_SEL =
    'ytd-ad-slot-renderer,ytm-ad-slot-renderer,ad-slot-renderer,ytd-search-pyv-renderer,' +
    'ytd-promoted-video-renderer,ytm-promoted-video-renderer,' +
    'ytd-promoted-sparkles-text-search-renderer,ytm-promoted-sparkles-text-search-renderer,' +
    'ytd-promoted-sparkles-web-renderer,ytm-promoted-sparkles-web-renderer,' +
    'ytd-rich-item-renderer,ytm-rich-item-renderer,ytm-video-with-context-renderer,' +
    'ytd-video-renderer,ytd-compact-video-renderer';
  const MULTI_VIDEO_SEL = 'ytd-video-renderer,ytd-compact-video-renderer,ytm-video-with-context-renderer,ytd-rich-item-renderer,ytm-rich-item-renderer';
  const BADGE_SEL =
    'yt-ad-badge-view-model,ad-badge-view-model,feed-ad-metadata-view-model,' +
    '.badge-style-type-ad,badge-shape[aria-label="Sponsored"],ytm-badge[data-type="BADGE_STYLE_TYPE_AD"]';

  const hideAdNode = (node) => {
    if (!node || !node.style) return;
    if (node.dataset && node.dataset.nanamiAdHidden === '1') return;
    if (node.matches && node.matches('ytd-rich-item-renderer,ytm-rich-item-renderer')) {
      if (node.querySelectorAll && node.querySelectorAll(MULTI_VIDEO_SEL).length > 1) return;
    }
    if (node.dataset) node.dataset.nanamiAdHidden = '1';
    node.style.setProperty('display', 'none', 'important');
  };

  const sweepDomAds = () => {
    if (!window.__nanamiYtAdblockEnabled) return;
    try {
      const badges = document.querySelectorAll(BADGE_SEL);
      for (let i = 0; i < badges.length; i++) {
        const card = badges[i].closest ? badges[i].closest(AD_CARD_SEL) : null;
        hideAdNode(card || badges[i]);
      }
      const spans = document.querySelectorAll('ytd-badge-supported-renderer span, badge-shape span, ytm-badge span, .ytd-badge-supported-renderer');
      for (let i = 0; i < spans.length; i++) {
        const txt = (spans[i].textContent || '').trim();
        if (txt === 'Sponsored' || txt === 'Ad') {
          const card = spans[i].closest ? spans[i].closest(AD_CARD_SEL) : null;
          if (card) hideAdNode(card);
        }
      }
    } catch {}
  };

  // 5. Fallback mute-safe instant-skip player guard
  let adMutedVideo = false;
  let adSpedUp = false;
  let savedPlaybackRate = 1;
  const restoreHiddenAds = () => {
    try {
      const hidden = document.querySelectorAll('[data-nanami-ad-hidden="1"]');
      for (let i = 0; i < hidden.length; i++) {
        hidden[i].style.removeProperty('display');
        delete hidden[i].dataset.nanamiAdHidden;
      }
    } catch {}
  };
  const tick = () => {
    syncAdCss();
    if (!window.__nanamiYtAdblockEnabled) {
      restoreHiddenAds();
      return;
    }
    sweepDomAds();
    try {
      const player = document.querySelector('.html5-video-player');
      const inAd = !!(player && (player.classList.contains('ad-showing') || player.classList.contains('ad-interrupting')));
      const video = player ? player.querySelector('video') : null;
      if (inAd) {
        if (video) {
          if (!video.muted) {
            video.muted = true;
            adMutedVideo = true;
          }
          if (isFinite(video.duration) && video.duration > 0) {
            video.currentTime = video.duration;
          } else {
            if (!adSpedUp) {
              savedPlaybackRate = (video.playbackRate > 0 && video.playbackRate <= 4) ? video.playbackRate : 1;
              adSpedUp = true;
            }
            video.playbackRate = 16;
          }
        }
        const skip = document.querySelector('.ytp-skip-ad-button,.ytp-ad-skip-button-modern,.ytp-ad-skip-button,.ytp-ad-skip-button-slot button,button[id^="skip-button"],.ytp-ad-overlay-close-button');
        if (skip) skip.click();
      } else if (video) {
        if (adMutedVideo) {
          video.muted = false;
          adMutedVideo = false;
        }
        if (adSpedUp) {
          video.playbackRate = savedPlaybackRate || 1;
          adSpedUp = false;
        }
      }
    } catch {}
  };

  let moTimer = 0;
  const attachObs = () => {
    if (!document.documentElement || typeof MutationObserver !== 'function') return;
    if (window.__nanamiYtAdObs) return;
    window.__nanamiYtAdObs = new MutationObserver(() => {
      if (!window.__nanamiYtAdblockEnabled || moTimer) return;
      moTimer = setTimeout(() => { moTimer = 0; sweepDomAds(); }, 150);
    });
    window.__nanamiYtAdObs.observe(document.documentElement, { childList: true, subtree: true });
  };

  syncAdCss();
  attachObs();
  document.addEventListener('DOMContentLoaded', () => { syncAdCss(); attachObs(); sweepDomAds(); }, { once: true });
  setInterval(tick, 350);
})();
)NANAMI_YT";
