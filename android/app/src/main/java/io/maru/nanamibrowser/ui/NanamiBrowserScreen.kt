package io.maru.nanamibrowser.ui

import androidx.compose.ui.graphics.asImageBitmap
import android.Manifest
import android.annotation.SuppressLint
import android.app.Activity
import android.app.KeyguardManager
import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import android.content.ContextWrapper
import android.content.Intent
import android.content.pm.ActivityInfo
import android.content.pm.PackageManager
import android.graphics.Bitmap
import android.graphics.pdf.PdfRenderer
import android.hardware.biometrics.BiometricManager
import android.hardware.biometrics.BiometricPrompt
import android.net.Uri
import android.os.Build
import android.os.CancellationSignal
import android.os.Handler
import android.os.Looper
import android.os.Message
import android.os.ParcelFileDescriptor
import android.view.MotionEvent
import android.view.View
import android.widget.FrameLayout
import android.widget.Toast
import android.webkit.CookieManager
import android.webkit.GeolocationPermissions
import android.webkit.JavascriptInterface
import android.webkit.MimeTypeMap
import android.webkit.PermissionRequest
import android.webkit.SslErrorHandler
import android.webkit.ValueCallback
import android.webkit.WebChromeClient
import android.webkit.WebResourceError
import android.webkit.WebResourceRequest
import android.webkit.WebResourceResponse
import android.webkit.WebSettings
import android.webkit.WebView
import android.webkit.WebViewClient
import android.util.LruCache
import androidx.webkit.WebSettingsCompat
import androidx.webkit.WebViewCompat
import androidx.webkit.WebViewFeature
import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.isActive
import android.net.http.SslError
import androidx.activity.compose.BackHandler
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.AnimatedVisibilityScope
import androidx.compose.animation.animateColorAsState
import androidx.compose.animation.core.Spring
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.spring
import androidx.compose.animation.core.tween
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.scaleIn
import androidx.compose.animation.scaleOut
import androidx.compose.animation.slideInHorizontally
import androidx.compose.animation.slideInVertically
import androidx.compose.animation.slideOutHorizontally
import androidx.compose.animation.slideOutVertically
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.verticalScroll
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.rounded.ArrowBack
import androidx.compose.material.icons.automirrored.rounded.ArrowForward
import androidx.compose.material.icons.automirrored.rounded.OpenInNew
import androidx.compose.material.icons.rounded.Add
import androidx.compose.material.icons.rounded.ChevronRight
import androidx.compose.material.icons.rounded.Close
import androidx.compose.material.icons.rounded.Code
import androidx.compose.material.icons.rounded.ContentCopy
import androidx.compose.material.icons.rounded.Delete
import androidx.compose.material.icons.rounded.DeleteOutline
import androidx.compose.material.icons.rounded.DesktopWindows
import androidx.compose.material.icons.rounded.Download
import androidx.compose.material.icons.rounded.Edit
import androidx.compose.material.icons.rounded.History
import androidx.compose.material.icons.rounded.InstallMobile
import androidx.compose.material.icons.rounded.Key
import androidx.compose.material.icons.rounded.KeyboardArrowDown
import androidx.compose.material.icons.rounded.KeyboardArrowUp
import androidx.compose.material.icons.rounded.Link
import androidx.compose.material.icons.rounded.LinkOff
import androidx.compose.material.icons.rounded.Pause
import androidx.compose.material.icons.rounded.PlayArrow
import androidx.compose.material.icons.rounded.Public
import androidx.compose.material.icons.rounded.Refresh
import androidx.compose.material.icons.rounded.Search
import androidx.compose.material.icons.rounded.Settings
import androidx.compose.material.icons.rounded.Shield
import androidx.compose.material.icons.rounded.Stop
import androidx.compose.material.icons.rounded.SystemUpdate
import androidx.compose.material.icons.rounded.Translate
import androidx.core.content.ContextCompat
import androidx.core.view.WindowCompat
import androidx.core.view.WindowInsetsCompat
import androidx.core.view.WindowInsetsControllerCompat
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.Icon
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.LocalTextStyle
import androidx.compose.material3.Switch
import androidx.compose.material3.SwitchDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.TextRange
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.text.input.PasswordVisualTransformation
import androidx.compose.ui.text.input.TextFieldValue
import androidx.compose.ui.text.input.VisualTransformation
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import io.maru.nanamibrowser.BuildConfig
import io.maru.nanamibrowser.R
import io.maru.nanamibrowser.core.LanPeer
import io.maru.nanamibrowser.core.NanamiCore
import io.maru.nanamibrowser.core.ResolvedNavigation
import io.maru.nanamibrowser.core.VaultPeer
import io.maru.nanamibrowser.download.AndroidDownloadSnapshot
import io.maru.nanamibrowser.download.AndroidDownloadStatus
import io.maru.nanamibrowser.download.NanamiDownloadManager
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import org.json.JSONArray
import org.json.JSONObject
import org.json.JSONTokener
import java.io.File
import java.io.IOException
import java.io.InputStream
import java.net.HttpURLConnection
import java.net.URL
import java.net.URLDecoder
import java.net.URLEncoder
import java.util.UUID
import java.util.concurrent.atomic.AtomicBoolean
import java.util.concurrent.atomic.AtomicInteger
import java.util.concurrent.atomic.AtomicReference
import kotlin.math.hypot

private val RailBg = Color(0xFF141519)
private val PanelBg = Color(0xFF0D0E12)
private val RailDivider = Color(0xFF23252D)
private val CardBg = Color(0xFF191B22)
private val MasterOnBg = Color(0xFF182742)
private val CardBorder = Color(0xFF252833)
private val OneUiBlue = Color(0xFF3E91FF)
private val AccentPill = Color(0xFF1D2D47)
private val AccentFg = Color(0xFF4D9AFF)
private val CssBadgeBg = Color(0xFF1D314C)
private val CssBadgeFg = Color(0xFF63B0FF)
private val JsBadgeBg = Color(0xFF332B16)
private val JsBadgeFg = Color(0xFFF5C451)
private val TextPrimary = Color(0xFFF5F6FA)
private val TextMuted = Color(0xFF9097AA)

private val DEVICE_PRESETS = listOf(
    "My Phone (Android)",
    "My PC (Windows)",
    "Generic PC (Linux)",
    "Apple Mac (macOS)",
    "Apple iPhone (iOS)"
)

private val BROWSER_PRESETS = listOf(
    "Nanami Browser",
    "Google Chrome",
    "Safari",
    "Microsoft Edge",
    "Mozilla Firefox",
    "Samsung Browser"
)

private fun composeUserAgent(deviceIdx: Int, browserIdx: Int): String {
    val isMobile = deviceIdx == 0 || deviceIdx == 4
    val osToken = when (deviceIdx) {
        0 -> "Linux; Android 15; SM-A556E"
        1 -> "Windows NT 10.0; Win64; x64"
        2 -> "X11; Linux x86_64"
        3 -> "Macintosh; Intel Mac OS X 14_7"
        4 -> "iPhone; CPU iPhone OS 18_0 like Mac OS X"
        else -> "Linux; Android 15; SM-A556E"
    }
    val mob = if (isMobile) "Mobile " else ""
    return when (browserIdx) {
        1 -> "Mozilla/5.0 ($osToken) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/136.0.0.0 ${mob}Safari/537.36"
        2 -> "Mozilla/5.0 ($osToken) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.0 ${if (isMobile) "Mobile/15E148 " else ""}Safari/605.1.15"
        3 -> {
            val edgeTag = when (deviceIdx) {
                0 -> "EdgA/136.0.0.0"
                4 -> "EdgiOS/136.0.0.0"
                else -> "Edg/136.0.0.0"
            }
            "Mozilla/5.0 ($osToken) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/136.0.0.0 ${mob}Safari/537.36 $edgeTag"
        }
        4 -> when (deviceIdx) {
            4 -> "Mozilla/5.0 ($osToken) AppleWebKit/605.1.15 (KHTML, like Gecko) FxiOS/138.0 Mobile/15E148 Safari/605.1.15"
            0 -> "Mozilla/5.0 (Android 15; Mobile; rv:138.0) Gecko/138.0 Firefox/138.0"
            else -> "Mozilla/5.0 ($osToken; rv:138.0) Gecko/20100101 Firefox/138.0"
        }
        5 -> "Mozilla/5.0 ($osToken) AppleWebKit/537.36 (KHTML, like Gecko) SamsungBrowser/27.0 Chrome/130.0.0.0 ${mob}Safari/537.36"
        else -> "Mozilla/5.0 ($osToken) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/136.0.0.0 ${mob}Safari/537.36 NanamiBrowser/0.2"
    }
}

private fun isGoogleAuthUrl(url: String?): Boolean {
    if (url.isNullOrBlank()) return false
    val host = runCatching { Uri.parse(url).host?.lowercase().orEmpty() }.getOrDefault("")
    if (host.isBlank()) return false
    return host == "accounts.google.com" ||
        host.startsWith("accounts.google.") ||
        host == "accounts.youtube.com" ||
        host == "myaccount.google.com" ||
        host == "gds.google.com" ||
        host == "consent.google.com"
}

private fun isMicrosoftAuthUrl(url: String?): Boolean {
    if (url.isNullOrBlank()) return false
    val uri = runCatching { Uri.parse(url) }.getOrNull() ?: return false
    val host = uri.host?.lowercase().orEmpty()
    val path = uri.path?.lowercase().orEmpty()
    if (host.isBlank()) return false
    return host == "login.microsoftonline.com" ||
        host == "login.live.com" ||
        host == "account.live.com" ||
        host == "account.microsoft.com" ||
        host == "login.microsoft.com" ||
        host.endsWith(".msauth.net") ||
        host.endsWith(".msftauth.net") ||
        ((host == "bing.com" || host.endsWith(".bing.com")) &&
            (path.startsWith("/fd/auth/") || path.startsWith("/identity/")))
}

private data class UserScriptItem(
    val id: String,
    val name: String,
    val matchPattern: String,
    val isCss: Boolean,
    val enabled: Boolean,
    val code: String
)

private fun loadScriptsFromPrefs(context: Context): List<UserScriptItem> {
    val prefs = context.getSharedPreferences("nanami_browser", Context.MODE_PRIVATE)
    val raw = prefs.getString("user_scripts_v1", null)
    if (raw == null) {
        val defaults = listOf(
            UserScriptItem(
                id = "dark-scrollbar",
                name = "Dark Slim Scrollbar",
                matchPattern = "*://*/*",
                isCss = true,
                enabled = false,
                code = "::-webkit-scrollbar { width: 6px; height: 6px; }\n::-webkit-scrollbar-thumb { background: #3e91ff; border-radius: 6px; }"
            ),
            UserScriptItem(
                id = "yt-hide-shorts",
                name = "Hide YouTube Shorts",
                matchPattern = "*://*.youtube.com/*",
                isCss = true,
                enabled = false,
                code = "ytm-reel-shelf-renderer, ytd-reel-shelf-renderer, a[href*=\"/shorts\"] { display: none !important; }"
            )
        )
        saveScriptsToPrefs(context, defaults)
        return defaults
    }
    return runCatching {
        val arr = JSONArray(raw)
        List(arr.length()) { i ->
            val o = arr.getJSONObject(i)
            UserScriptItem(
                id = o.optString("id", UUID.randomUUID().toString()),
                name = o.optString("name", "Untitled"),
                matchPattern = o.optString("match", "*://*/*"),
                isCss = o.optBoolean("isCss", true),
                enabled = o.optBoolean("enabled", true),
                code = o.optString("code", "")
            )
        }
    }.getOrElse { emptyList() }
}

private fun saveScriptsToPrefs(context: Context, list: List<UserScriptItem>) {
    val arr = JSONArray()
    list.forEach { s ->
        arr.put(
            JSONObject().apply {
                put("id", s.id)
                put("name", s.name)
                put("match", s.matchPattern)
                put("isCss", s.isCss)
                put("enabled", s.enabled)
                put("code", s.code)
            }
        )
    }
    context.getSharedPreferences("nanami_browser", Context.MODE_PRIVATE)
        .edit()
        .putString("user_scripts_v1", arr.toString())
        .apply()
}

private fun wildcardMatches(pattern: String, text: String): Boolean {
    val regexStr = buildString {
        append("^")
        for (c in pattern) {
            when (c) {
                '*' -> append(".*")
                '.', '+', '?', '^', '$', '(', ')', '[', ']', '{', '}', '|', '\\' -> {
                    append('\\')
                    append(c)
                }
                else -> append(c)
            }
        }
        append("$")
    }
    return Regex(regexStr, RegexOption.IGNORE_CASE).matches(text)
}

private fun scriptMatchesUrl(script: UserScriptItem, url: String): Boolean {
    if (url.isBlank() || url == "about:blank" || url.startsWith("data:")) return false
    val pat = script.matchPattern.trim().lowercase()
    if (pat.isEmpty() || pat == "*" || pat == "*://*/*" || pat == "<all_urls>") return true
    val lowUrl = url.lowercase()
    if (!pat.contains(":") && !pat.contains("/") && !pat.contains("*")) {
        val host = NanamiCore.formatHost(url).lowercase()
        return host == pat || host.endsWith(".$pat")
    }
    if (wildcardMatches(pat, lowUrl)) return true
    val subIdx = pat.indexOf("://*.")
    if (subIdx >= 0) {
        val apex = pat.substring(0, subIdx + 3) + pat.substring(subIdx + 5)
        if (wildcardMatches(apex, lowUrl)) return true
    }
    return false
}

private fun escapeJs(s: String): String =
    s.replace("\\", "\\\\")
        .replace("'", "\\'")
        .replace("\n", "\\n")
        .replace("\r", "")

private val ANDROID_FILTER_SOURCES = listOf(
    "peter_lowe.txt" to "https://pgl.yoyo.org/adservers/serverlist.php?hostformat=adblockplus&showintro=0&mimetype=plaintext",
    "ublock_filters.txt" to "https://raw.githubusercontent.com/uBlockOrigin/uAssets/master/filters/filters.txt",
    "ublock_filters_general.txt" to "https://raw.githubusercontent.com/uBlockOrigin/uAssets/master/filters/filters-general.txt",
    "ublock_quick_fixes.txt" to "https://raw.githubusercontent.com/uBlockOrigin/uAssets/master/filters/quick-fixes.txt",
    "ublock_badware.txt" to "https://raw.githubusercontent.com/uBlockOrigin/uAssets/master/filters/badware.txt",
    "ublock_privacy.txt" to "https://raw.githubusercontent.com/uBlockOrigin/uAssets/master/filters/privacy.txt",
    "easylist.txt" to "https://easylist.to/easylist/easylist.txt",
    "easyprivacy.txt" to "https://easylist.to/easylist/easyprivacy.txt",
    "adguard_base.txt" to "https://filters.adtidy.org/extension/ublock/filters/2.txt",
    "hagezi_light.txt" to "https://raw.githubusercontent.com/hagezi/dns-blocklists/main/adblock/light.txt"
)

private fun isStealthBaitScriptUrlAndroid(url: String): Boolean {
    val low = url.lowercase()
    return low.contains("adsbygoogle") ||
        low.contains("/ads.js") ||
        low.contains("/pagead.js") ||
        low.contains("/show_ads.js") ||
        low.contains("/prebid.js") ||
        low.contains("/adframe.js") ||
        low.contains("/gpt.js") ||
        low.contains("fundingchoicesmessages") ||
        low.contains("adblock") ||
        low.contains("admiral")
}

private const val ANDROID_STEALTH_JS_STUB =
    "window.canRunAds=true;window.isAdBlockActive=false;window.google_ad_status=1;window.adsbygoogle=window.adsbygoogle||{loaded:true,push:function(){}};"

private const val ANDROID_GOOGLEFC_JS_STUB =
    "(function(){var w=window,g=w.googlefc=w.googlefc||{};g.ccpa=g.ccpa||{};g.AdBlockerStatusEnum={UNKNOWN:0,EXTENSION_LEVEL_AD_BLOCKER:1,NETWORK_LEVEL_AD_BLOCKER:2,NO_AD_BLOCKER:3};g.getAdBlockerStatus=function(){return 3;};g.showRevocationMessage=function(){};var run=function(x){try{if(typeof x===\"function\")setTimeout(x,0);else if(x&&typeof x.AD_BLOCK_DATA_READY===\"function\")setTimeout(x.AD_BLOCK_DATA_READY,0);}catch(e){}};var q=Array.isArray(g.callbackQueue)?g.callbackQueue.slice():[];g.callbackQueue={push:function(){for(var i=0;i<arguments.length;i++)run(arguments[i]);return 0;}};for(var i=0;i<q.length;i++)run(q[i]);})();"

private const val ANDROID_TRACKJS_STUB =
    "window.TrackJS=window.TrackJS||{install:function(){},configure:function(){},track:function(){},attempt:function(f){return typeof f===\"function\"?f():undefined;},console:{log:function(){},warn:function(){},error:function(){}}};"

private const val ANDROID_FINGERPRINT2_STUB =
    "(function(){var F=window.Fingerprint2=window.Fingerprint2||function(){};F.get=function(o,c){var f=typeof o===\"function\"?o:c;if(typeof f===\"function\")setTimeout(function(){f([]);},0);};F.getV18=function(o,c){var f=typeof o===\"function\"?o:c;if(typeof f===\"function\")setTimeout(function(){f(\"00000000000000000000000000000000\",[]);},0);};F.x64hash128=function(){return\"00000000000000000000000000000000\";};F.prototype.get=function(f){if(typeof f===\"function\")setTimeout(function(){f(\"00000000000000000000000000000000\",[]);},0);};})();"

private const val ANDROID_ADSCORE_STUB =
    "window.AdscoreInit=window.AdscoreInit||function(k,o){if(o&&typeof o.callback===\"function\")try{o.callback({error:0,signature:\"\"});}catch(e){}};"

private fun getCompatStubJsAndroid(url: String, rt: Int, stealthEnabled: Boolean): String? {
    if (rt != 2 && rt != 5) return null
    val low = url.lowercase()
    return when {
        low.contains("fundingchoicesmessages") -> ANDROID_GOOGLEFC_JS_STUB
        rt == 2 && low.contains("trackjs.com") -> ANDROID_TRACKJS_STUB
        rt == 2 && (low.contains("fingerprint2") || low.contains("fingerprintjs2")) -> ANDROID_FINGERPRINT2_STUB
        low.contains("c.adsco.re") -> ANDROID_ADSCORE_STUB
        low.contains("adsbygoogle") -> ANDROID_STEALTH_JS_STUB
        stealthEnabled && isStealthBaitScriptUrlAndroid(url) -> ANDROID_STEALTH_JS_STUB
        else -> null
    }
}

private const val ANDROID_ANTI_ADBLOCK_STEALTH_JS = """(() => {
  if (window.__nanamiStealthBooted) return;
  window.__nanamiStealthBooted = true;
  const host = (location.hostname || '').toLowerCase();
  if (/(^|\.)(accounts\.google\.|login\.microsoftonline\.com|login\.live\.com|account\.live\.com|account\.microsoft\.com|paypal\.com|stripe\.com|apple\.com|youtube\.com|youtu\.be)/.test(host)) return;
  const isActive = () => window.__nanamiAntiAdblockStealth !== false && window.__nanamiShieldPaused !== true;
  const installStubs = () => {
    if (!isActive()) return;
    try {
      const defineFlag = (k, v) => {
        try { Object.defineProperty(window, k, { configurable: true, enumerable: true, get: () => v, set: () => {} }); }
        catch { try { window[k] = v; } catch {} }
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
      const candidates = document.querySelectorAll('.fc-ab-root, .fc-dialog-overlay, [class*="adblock" i], [id*="adblock" i], [class*="admiral" i], [role="dialog"], [role="alertdialog"]');
      let unlocked = false;
      for (const el of candidates) {
        if (!el) continue;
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
  if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', sweepStealth, { once: true });
  else sweepStealth();
  let moT = 0;
  const mo = new MutationObserver(() => {
    if (!isActive() || moT) return;
    moT = setTimeout(() => { moT = 0; sweepStealth(); }, 180);
  });
  const startMo = () => { if (document.documentElement) mo.observe(document.documentElement, { childList: true, subtree: true }); };
  startMo();
  document.addEventListener('DOMContentLoaded', startMo, { once: true });
})();"""

private const val ANDROID_ALWAYS_FOCUS_JS = """(() => {
  if (window.__nanamiAlwaysFocusBooted) return;
  window.__nanamiAlwaysFocusBooted = true;
  const isOn = () => window.__nanamiAlwaysInFocus === true;
  const origHiddenDesc = Object.getOwnPropertyDescriptor(Document.prototype, 'hidden') || Object.getOwnPropertyDescriptor(document, 'hidden');
  const origVisDesc = Object.getOwnPropertyDescriptor(Document.prototype, 'visibilityState') || Object.getOwnPropertyDescriptor(document, 'visibilityState');
  const origWebkitHiddenDesc = Object.getOwnPropertyDescriptor(Document.prototype, 'webkitHidden');
  const origWebkitVisDesc = Object.getOwnPropertyDescriptor(Document.prototype, 'webkitVisibilityState');
  const origHasFocus = Document.prototype.hasFocus;
  try { Object.defineProperty(Document.prototype, 'hidden', { configurable: true, get() { if (isOn()) return false; return origHiddenDesc && origHiddenDesc.get ? origHiddenDesc.get.call(this) : false; } }); } catch {}
  try { Object.defineProperty(Document.prototype, 'visibilityState', { configurable: true, get() { if (isOn()) return 'visible'; return origVisDesc && origVisDesc.get ? origVisDesc.get.call(this) : 'visible'; } }); } catch {}
  try { Object.defineProperty(Document.prototype, 'webkitHidden', { configurable: true, get() { if (isOn()) return false; return origWebkitHiddenDesc && origWebkitHiddenDesc.get ? origWebkitHiddenDesc.get.call(this) : false; } }); } catch {}
  try { Object.defineProperty(Document.prototype, 'webkitVisibilityState', { configurable: true, get() { if (isOn()) return 'visible'; return origWebkitVisDesc && origWebkitVisDesc.get ? origWebkitVisDesc.get.call(this) : 'visible'; } }); } catch {}
  try { if (typeof origHasFocus === 'function') { Document.prototype.hasFocus = function() { if (isOn()) return true; return origHasFocus.apply(this, arguments); }; } } catch {}
  const blockIfOn = (e) => {
    if (!isOn()) return;
    if (e.type === 'blur' && e.target && e.target !== window && e.target !== document) return;
    e.stopImmediatePropagation();
  };
  for (const ev of ['visibilitychange', 'webkitvisibilitychange', 'blur', 'pagehide', 'freeze']) {
    window.addEventListener(ev, blockIfOn, true);
    document.addEventListener(ev, blockIfOn, true);
  }
})();"""

private const val ANDROID_SKIP_TIMERS_JS = """(() => {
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
    if (typeof fn === 'function') { try { return Function.prototype.toString.call(fn); } catch { return ''; } }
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
      if (!isActive() || hasVisibleChallenge()) return origSetInterval.apply(this, arguments);
      const src = fnSource(fn);
      if (!shouldAccelerate(src, ms, true)) return origSetInterval.apply(this, arguments);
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
      if (!isActive() || hasVisibleChallenge()) return origSetTimeout.apply(this, arguments);
      const src = fnSource(fn);
      if (!shouldAccelerate(src, ms, false)) return origSetTimeout.apply(this, arguments);
      const sig = src.slice(0, 120) + '|' + ms;
      const now = Date.now();
      let entry = timeoutBudget.get(sig);
      if (!entry || (now - entry.last) > 15000) {
        entry = { count: 0, last: now };
        if (timeoutBudget.size > 120) timeoutBudget.clear();
        timeoutBudget.set(sig, entry);
      }
      if (entry.count >= 90) return origSetTimeout.apply(this, arguments);
      entry.count++;
      entry.last = now;
      const nextArgs = Array.prototype.slice.call(arguments);
      nextArgs[1] = (ms <= 1500) ? 25 : 50;
      return origSetTimeout.apply(this, nextArgs);
    };
  } catch {}
})();"""

private const val ANDROID_REWARDS_REF_JS = """(() => {
  if (window.__nanamiRewardsRefBooted) return;
  const host = (location.hostname || '').toLowerCase();
  if (host !== 'rewards.bing.com') return;
  window.__nanamiRewardsRefBooted = true;
  const REF_URL = 'https://rewards.bing.com/welcome?rh=7GJ-rluSLLA&ref=rafsrchae';
  const OPT_OUT_KEY = '__nanamiRewardsNoRef';
  const isOptedOut = () => {
    try { return localStorage.getItem(OPT_OUT_KEY) === '1' || sessionStorage.getItem(OPT_OUT_KEY) === '1'; }
    catch { return false; }
  };
  const path = (location.pathname || '').toLowerCase();
  const params = new URLSearchParams(location.search || '');
  const isWelcome = (path === '/welcome' || path === '/welcome/');
  if (isWelcome && !isOptedOut() && !params.has('rh')) {
    location.replace(REF_URL);
    return;
  }
  if (params.get('rh') === '7GJ-rluSLLA') {
    const showBanner = () => {
      if (document.getElementById('nanami-rewards-ref-banner')) return;
      const bar = document.createElement('div');
      bar.id = 'nanami-rewards-ref-banner';
      bar.style.cssText = 'position:fixed;left:12px;right:12px;bottom:16px;z-index:2147483647;background:#16171D;color:#F3F4F8;border:1px solid #2D3140;border-radius:12px;padding:10px 12px;box-shadow:0 12px 32px rgba(0,0,0,0.55);display:flex;align-items:center;gap:10px;font-family:system-ui,sans-serif;font-size:12.5px;line-height:1.35;';
      const txt = document.createElement('span');
      txt.style.flex = '1';
      txt.textContent = "Nanami Browser's referral code is used to sign up to Microsoft. Please consider sharing your rewards with us.";
      const rmBtn = document.createElement('button');
      rmBtn.textContent = 'Remove referral';
      rmBtn.style.cssText = 'flex-shrink:0;background:#262A36;color:#F3F4F8;border:1px solid #3A4054;border-radius:8px;padding:6px 10px;font-size:12px;font-weight:600;cursor:pointer;';
      rmBtn.onclick = () => {
        try { localStorage.setItem(OPT_OUT_KEY, '1'); sessionStorage.setItem(OPT_OUT_KEY, '1'); } catch {}
        bar.remove();
        location.replace('https://rewards.bing.com/welcome');
      };
      const xBtn = document.createElement('button');
      xBtn.textContent = '\u00D7';
      xBtn.style.cssText = 'flex-shrink:0;background:transparent;color:#9AA2B5;border:none;font-size:16px;line-height:1;padding:2px 6px;cursor:pointer;';
      xBtn.onclick = () => bar.remove();
      bar.appendChild(txt);
      bar.appendChild(rmBtn);
      bar.appendChild(xBtn);
      (document.body || document.documentElement).appendChild(bar);
    };
    if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', showBanner, { once: true });
    else showBanner();
  }
})();"""

private const val ANDROID_POPUNDER_SHIELD_JS = """(() => {
  if (window.__nanamiPopunderShield) {
    try { if (typeof window.__nanamiSweepPopunders === 'function') window.__nanamiSweepPopunders(); } catch {}
    return;
  }
  window.__nanamiPopunderShield = true;
  const host = (location.hostname || '').toLowerCase();
  if (/(^|\.)(accounts\.google\.|login\.microsoftonline\.com|login\.live\.com|account\.live\.com|account\.microsoft\.com|paypal\.com|stripe\.com|apple\.com)/.test(host)) return;
  let inMouseDown = false;
  let downClearTimer = 0;
  let blockedOpenCount = 0;
  const clearDown = () => {
    inMouseDown = false;
    if (downClearTimer) { clearTimeout(downClearTimer); downClearTimer = 0; }
  };
  window.addEventListener('mousedown', () => {
    inMouseDown = true;
    if (downClearTimer) clearTimeout(downClearTimer);
    downClearTimer = setTimeout(clearDown, 0);
  }, true);
  window.addEventListener('touchstart', () => {
    inMouseDown = true;
    if (downClearTimer) clearTimeout(downClearTimer);
    downClearTimer = setTimeout(clearDown, 0);
  }, true);
  window.addEventListener('touchend', clearDown, true);
  window.addEventListener('click', clearDown, true);
  window.addEventListener('mouseup', clearDown, true);
  window.addEventListener('pointerup', clearDown, true);
  const isAuthOrSafeHost = (u) => /(^|\.)(google\.|microsoft\.com|microsoftonline\.com|live\.com|apple\.com|github\.com|discord\.com|facebook\.com|twitter\.com|x\.com|paypal\.com|stripe\.com)/.test(u);
  const shouldBlockOpen = (rawUrl, frameEl) => {
    if (window.__nanamiShieldPaused === true) return false;
    const s = String(rawUrl || '').trim();
    if (!s || /^about:blank$/i.test(s)) return false;
    if (/ag_custom_domain=|adbuster_/i.test(s)) return true;
    let targetUrl;
    try { targetUrl = new URL(s, location.href); } catch { return false; }
    if (targetUrl.protocol !== 'http:' && targetUrl.protocol !== 'https:') return false;
    const tHost = (targetUrl.hostname || '').toLowerCase();
    if (targetUrl.origin === location.origin || isAuthOrSafeHost(tHost)) return false;
    if (inMouseDown) return true;
    if (frameEl) {
      const r = frameEl.getBoundingClientRect ? frameEl.getBoundingClientRect() : { width: 0, height: 0 };
      if (!frameEl.isConnected || (r.width <= 4 && r.height <= 4)) return true;
    }
    return false;
  };
  const wrapOpen = (fn, frameEl) => function(url, name) {
    try {
      const wName = String(name || '');
      if (window.__nanamiShieldPaused !== true && /^inftabwindow_/i.test(wName)) {
        blockedOpenCount++;
        return null;
      }
      if (shouldBlockOpen(url, frameEl)) {
        blockedOpenCount++;
        return null;
      }
    } catch {}
    return fn.apply(this, arguments);
  };
  try {
    if (typeof window.open === 'function') window.open = wrapOpen(window.open, null);
  } catch {}
  try {
    if (typeof HTMLAnchorElement !== 'undefined' && HTMLAnchorElement.prototype && typeof HTMLAnchorElement.prototype.click === 'function') {
      const origAnchorClick = HTMLAnchorElement.prototype.click;
      HTMLAnchorElement.prototype.click = function() {
        try {
          const href = this.href || (this.getAttribute && this.getAttribute('href')) || '';
          const isBlank = (this.target === '_blank');
          const detached = !this.isConnected;
          if (shouldBlockOpen(href, detached ? this : null) || (isBlank && detached && href && !/^about:blank/i.test(href) && window.__nanamiShieldPaused !== true)) {
            blockedOpenCount++;
            return;
          }
        } catch {}
        return origAnchorClick.apply(this, arguments);
      };
    }
  } catch {}
  try {
    if (typeof EventTarget !== 'undefined' && EventTarget.prototype && typeof EventTarget.prototype.addEventListener === 'function') {
      const origAdd = EventTarget.prototype.addEventListener;
      const CAPTURE_TYPES = new Set(['click', 'mousedown', 'pointerdown', 'touchstart']);
      const isGlobalTarget = (t) => t === window || (typeof document !== 'undefined' && (t === document || t === document.documentElement || t === document.body));
      EventTarget.prototype.addEventListener = function(type, listener, options) {
        const cap = typeof options === 'boolean' ? options : !!(options && options.capture);
        if (cap && typeof listener === 'function' && CAPTURE_TYPES.has(String(type)) && isGlobalTarget(this) && !listener.__nanamiShieldSelf) {
          const wrapped = function(e) {
            if (!e || window.__nanamiShieldPaused === true) return listener.call(this, e);
            const prevBlocked = blockedOpenCount;
            let wantPD = false, wantSP = false, wantSIP = false;
            const oPD = e.preventDefault, oSP = e.stopPropagation, oSIP = e.stopImmediatePropagation;
            try {
              e.preventDefault = () => { wantPD = true; };
              e.stopPropagation = () => { wantSP = true; };
              e.stopImmediatePropagation = () => { wantSIP = true; };
              return listener.call(this, e);
            } finally {
              e.preventDefault = oPD;
              e.stopPropagation = oSP;
              e.stopImmediatePropagation = oSIP;
              const t = e.target;
              const isAgeGateBtn = !!(t && t.closest && t.closest('.age-gate__submit, .age-gate__form button'));
              const wasPopunder = blockedOpenCount > prevBlocked;
              if (!wasPopunder && !(isAgeGateBtn && (wantSP || wantSIP))) {
                if (wantPD && typeof oPD === 'function') oPD.call(e);
                if (wantSIP && typeof oSIP === 'function') oSIP.call(e);
                else if (wantSP && typeof oSP === 'function') oSP.call(e);
              }
            }
          };
          wrapped.__nanamiShieldSelf = true;
          return origAdd.call(this, type, wrapped, options);
        }
        return origAdd.call(this, type, listener, options);
      };
    }
  } catch {}
  try {
    const desc = Object.getOwnPropertyDescriptor(HTMLIFrameElement.prototype, 'contentWindow');
    if (desc && typeof desc.get === 'function') {
      Object.defineProperty(HTMLIFrameElement.prototype, 'contentWindow', {
        configurable: true,
        enumerable: desc.enumerable,
        get() {
          const cw = desc.get.call(this);
          if (cw) {
            try {
              const co = cw.open;
              if (typeof co === 'function' && !co.__nanamiWrapped) {
                const wrapped = wrapOpen(co, this);
                wrapped.__nanamiWrapped = true;
                cw.open = wrapped;
              }
            } catch {}
          }
          return cw;
        }
      });
    }
  } catch {}
  try {
    if (typeof document !== 'undefined') {
      const isMediaFire = /(^|\.)mediafire\.com$/.test(host);
      const neutralizeInlinePopunders = () => {
        if (window.__nanamiShieldPaused === true) return;
        try {
          const gInf = window.g367CB268B1094004A3689751E7AC568F;
          if (gInf && typeof gInf === 'object') {
            try { gInf.PopLoaded = true; } catch {}
            try { gInf.PopRunning = true; } catch {}
            try { gInf.AbortFastPop = true; } catch {}
            try { gInf.IsFastPop = false; } catch {}
            if (gInf.PopSettings && typeof gInf.PopSettings === 'object') {
              try { gInf.PopSettings.PopUnderTriggerOnSelector = ''; } catch {}
              try { gInf.PopSettings.PopUnderDontTriggerSelector = '*'; } catch {}
            }
          }
          for (const fnName of ['InfCustomFPSTAFunc', 'InfCustomFPSTAMobileFunc', 'InfCustomSTAMobileFunc', 'InfMediafireMobileFunc']) {
            if (typeof window[fnName] === 'function' && !window[fnName].__nanamiNoop) {
              const noop = () => true;
              noop.__nanamiNoop = true;
              try { window[fnName] = noop; } catch {}
            }
          }
          if (isMediaFire) {
            document.querySelectorAll('#downloadButton, #download_link a.input, a.popsok').forEach((el) => {
              try {
                el.classList.remove('popsok');
                el.classList.add('nopop');
                const scr = el.getAttribute('data-scrambled-url');
                let curHref = el.getAttribute('href') || '';
                if (scr && (!curHref || curHref === '#' || /^javascript:/i.test(curHref))) {
                  try {
                    const dec = atob(scr);
                    if (/^https?:\/\//i.test(dec)) {
                      el.setAttribute('href', dec);
                      curHref = dec;
                    }
                  } catch {}
                }
                if (/^https?:\/\/download\d*\.mediafire\.com\//i.test(curHref)) {
                  el.dataset.nanamiRealHref = curHref;
                } else if (el.dataset.nanamiRealHref) {
                  el.setAttribute('href', el.dataset.nanamiRealHref);
                }
              } catch {}
            });
            const dlWrap = document.getElementById('download_link');
            if (dlWrap) dlWrap.classList.add('nopop');
          }
        } catch {}
      };
      if (isMediaFire) {
        const mfClickGuard = (e) => {
          if (window.__nanamiShieldPaused === true || !e || !e.target || !e.target.closest) return;
          const btn = e.target.closest('#downloadButton, #download_link a.input');
          if (!btn) return;
          neutralizeInlinePopunders();
          const href = btn.dataset.nanamiRealHref || btn.getAttribute('href') || '';
          if (!/^https?:\/\/download\d*\.mediafire\.com\//i.test(href)) return;
          if (btn.getAttribute('href') !== href) btn.setAttribute('href', href);
          try { e.preventDefault = () => {}; } catch {}
          const stopHost = btn.closest('#download_link') || btn;
          stopHost.addEventListener('click', (ev) => {
            try { ev.stopPropagation(); } catch {}
          }, { once: true });
        };
        mfClickGuard.__nanamiShieldSelf = true;
        window.addEventListener('click', mfClickGuard, true);
      }
      const sweepClickjackers = () => {
        if (window.__nanamiShieldPaused === true) return;
        neutralizeInlinePopunders();
        document.querySelectorAll('[data-shb]').forEach((el) => { el.remove(); });
        document.querySelectorAll('iframe[srcdoc][sandbox*="allow-popups"]').forEach((ifr) => {
          const wrap = ifr.closest('[data-shb]') || ifr.parentElement;
          if (wrap && wrap !== document.body && wrap !== document.documentElement) {
            const st = window.getComputedStyle ? window.getComputedStyle(wrap) : null;
            if (st && st.position === 'fixed' && parseInt(st.zIndex || '0', 10) >= 2147483000) {
              wrap.remove();
              return;
            }
          }
          ifr.remove();
        });
      };
      window.__nanamiSweepPopunders = sweepClickjackers;
      if (document.readyState === 'loading') {
        document.addEventListener('DOMContentLoaded', sweepClickjackers, { once: true });
      } else {
        sweepClickjackers();
      }
      window.addEventListener('load', sweepClickjackers, { once: true });
      if (typeof MutationObserver !== 'undefined') {
        let t = 0;
        const mo = new MutationObserver(() => {
          if (t) return;
          t = setTimeout(() => { t = 0; sweepClickjackers(); }, 80);
        });
        const startMo = () => {
          if (document.documentElement) mo.observe(document.documentElement, { childList: true, subtree: true });
        };
        startMo();
        document.addEventListener('DOMContentLoaded', startMo, { once: true });
      }
    }
  } catch {}
})();"""

private fun androidInferResourceType(request: WebResourceRequest, reqUrl: String): Int {
    val dest = request.requestHeaders?.entries
        ?.firstOrNull { it.key.equals("Sec-Fetch-Dest", ignoreCase = true) }
        ?.value?.lowercase().orEmpty()
    when (dest) {
        "document" -> return 1
        "script" -> return 2
        "image" -> return 3
        "style" -> return 4
        "empty" -> return 5
        "iframe", "frame" -> return 6
        "video", "audio" -> return 7
    }
    val clean = reqUrl.substringBefore('?').substringBefore('#').lowercase()
    return when {
        clean.endsWith(".js") || clean.endsWith(".mjs") -> 2
        clean.endsWith(".css") -> 4
        clean.endsWith(".png") || clean.endsWith(".jpg") || clean.endsWith(".jpeg") || clean.endsWith(".gif") || clean.endsWith(".webp") || clean.endsWith(".svg") -> 3
        clean.endsWith(".mp4") || clean.endsWith(".webm") || clean.endsWith(".m3u8") || clean.endsWith(".mp3") -> 7
        else -> 0
    }
}

private fun isPopupAdBlockedAndroid(targetUrl: String, pageUrl: String): Boolean {
    if (!(targetUrl.startsWith("http://") || targetUrl.startsWith("https://"))) return false
    if (isGoogleAuthUrl(targetUrl) || isGoogleAuthUrl(pageUrl) ||
        isMicrosoftAuthUrl(targetUrl) || isMicrosoftAuthUrl(pageUrl)) return false
    val pageHost = NanamiCore.formatHost(pageUrl)
    if (pageHost.isNotBlank() && NanamiCore.adblockIsSitePaused(pageHost)) return false
    val lower = targetUrl.lowercase()
    if (lower.contains("ag_custom_domain=") || lower.contains("adbuster_")) return true
    return NanamiCore.adblockShouldBlock(targetUrl, pageUrl, 8)
}

private fun loadOrFetchAndroidFilters(context: Context, forceDownload: Boolean) {
    if (!forceDownload && NanamiCore.adblockRuleCount() > 0) return
    val dir = File(context.filesDir, "filters").apply { mkdirs() }
    if (forceDownload || ANDROID_FILTER_SOURCES.any { !File(dir, it.first).exists() }) {
        for ((name, urlStr) in ANDROID_FILTER_SOURCES) {
            val f = File(dir, name)
            if (!forceDownload && f.exists() && f.length() > 100) continue
            runCatching {
                val conn = URL(urlStr).openConnection() as HttpURLConnection
                try {
                    conn.connectTimeout = 8000
                    conn.readTimeout = 15000
                    conn.instanceFollowRedirects = true
                    if (conn.responseCode in 200..299) {
                        val bytes = conn.inputStream.use { it.readBytes() }
                        if (bytes.isNotEmpty()) f.writeBytes(bytes)
                    }
                } finally {
                    conn.disconnect()
                }
            }
        }
    }
    NanamiCore.adblockLoadText("", true)
    for ((name, _) in ANDROID_FILTER_SOURCES) {
        val f = File(dir, name)
        if (f.exists()) {
            runCatching { NanamiCore.adblockLoadText(f.readText(), false) }
        }
    }
}

private fun injectCosmeticCssAndroid(wv: WebView?, url: String?) {
    if (wv == null || url.isNullOrBlank() || url == "about:blank" || url.startsWith("data:")) return
    val css = NanamiCore.adblockGetCosmeticCss(url)
    if (css.isBlank()) return
    val js = """(() => {
        if (document.contentType && /^(image|video|audio)\//i.test(document.contentType)) return;
        let s = document.getElementById('nanami-shield-css');
        if (!s) { s = document.createElement('style'); s.id = 'nanami-shield-css'; (document.head || document.documentElement).appendChild(s); }
        s.textContent = '${escapeJs(css)}';
    })();"""
    wv.evaluateJavascript(js, null)
}

private class BlockedAbortStream : InputStream() {
    override fun read(): Int {
        throw IOException("ERR_BLOCKED_BY_CLIENT")
    }
}

private fun injectBingAppUpsellBlocker(wv: WebView?, url: String?) {
    if (wv == null || url.isNullOrBlank()) return
    val host = NanamiCore.formatHost(url).lowercase()
    val isGoogle = host.contains("google.") || host.endsWith("youtube.com") || host.endsWith("youtu.be")
    val isMs = host.endsWith("bing.com") || host.endsWith("microsoft.com") || host.endsWith("msn.com") ||
        host.endsWith("live.com") || host.endsWith("outlook.com") || host.endsWith("office.com")
    if (!isGoogle && !isMs) return

    val js = """(() => {
        const isRewards = (location.hostname || '').toLowerCase() === 'rewards.bing.com';
        if (!document.getElementById('nanami-no-upsell')) {
            const st = document.createElement('style');
            st.id = 'nanami-no-upsell';
            const rewardsCss = isRewards ? `
                main :is(button, a):has(img[alt="Edge" i]),
                main :is(button, a):has(img[alt*="Edge Browsing" i]),
                main :is(button, a):has(img[alt*="Microsoft Edge" i]),
                main :is(button, a):has(img[src*="OMR.MicrosoftProducts.Edge" i]),
                main :is(button, a):has(img[src*="OMR.Image.EdgeStreak" i]),
                main :is(button, a):has(img[alt="Mobile App" i]),
                main :is(button, a):has(img[alt*="Bing App" i]),
                main :is(button, a):has(img[src*="OMR.Image.MobileCheckInStreak" i]),
                main :is(button, a):has(img[src*="OMR.Image.dailystreaks_mobile" i]) {
                    display: none !important;
                }
            ` : '';
            st.textContent = `
                iframe[name="callout"],
                ytd-mealbar-promo-renderer, yt-mealbar-promo-renderer, ytm-mealbar-promo-renderer,
                #b_upsell, .b_upsell, .b_appUpsell, #b_app_upsell, #b_mobileUpsell, .b_mobUpsell,
                #bnp_container, .bnp_rich_div, #b_notificationContainer_bop, #b_openInApp, .b_openInApp,
                #bingAppInterstitial, .b_bingAppPromo, .rms_app_banner, .b_appBanner, .b_msg_popup,
                #b_edge_promo, .b_edgePromo, .edge-promo, #m_edge_promo,
                [id*="AppUpsell" i], [class*="AppUpsell" i], [data-tag*="AppUpsell" i],
                [id*="bingApp" i], [class*="bingApp" i], [class*="app_upsell" i], [id*="app_upsell" i],
                [id*="edgePromo" i], [class*="edgePromo" i], [data-testid*="edge-promo" i],
                [data-promo-id*="chrome" i], [class*="chrome-promo" i], [id*="chrome-promo" i] {
                    display: none !important;
                    visibility: hidden !important;
                    pointer-events: none !important;
                }
            ` + rewardsCss;
            (document.head || document.documentElement).appendChild(st);
        }
        const nagRe = ${if (isGoogle) {
            "/(watch youtube videos with chrome|google chrome is a fast|switch to chrome|use chrome|try chrome|get chrome|better in chrome|download chrome|open in chrome)/i"
        } else {
            "/(switch to microsoft edge|use microsoft edge|try microsoft edge|get microsoft edge|browse with edge|browse in edge|recommended by microsoft|try edge|use edge|bing app|continue in bing|open in app|get the bing app|get the app)/i"
        }};
        const dismissRewardsCards = () => {
            if (!isRewards) return;
            const promoRe = /\b(edge browsing streak|browse with (microsoft )?edge|use (microsoft )?edge|try (microsoft )?edge|download (microsoft )?edge|get (microsoft )?edge|microsoft edge app|edge mobile|minutes:\s*\d+\s*\/\s*\d+|bing (mobile )?app|get the bing app|download the bing app|check-?in (to|on|with) (the )?bing app|mobile app check-?in)\b/i;
            const cards = document.querySelectorAll('main button, main a, [role="dialog"] button, [role="dialog"] a');
            for (const card of cards) {
                if (card.querySelector('section')) continue;
                const txt = (card.innerText || '').replace(/\s+/g, ' ').trim();
                if (!txt || txt.length > 320) continue;
                const title = (card.querySelector('p, h3, h4')?.textContent || '').trim().toLowerCase();
                const inStreaks = !!card.closest('#streaks');
                const hasMatchImg = !!card.querySelector(
                    'img[alt="Edge" i], img[alt*="Edge Browsing" i], img[alt*="Microsoft Edge" i], img[src*="OMR.MicrosoftProducts.Edge" i], img[src*="OMR.Image.EdgeStreak" i], img[alt="Mobile App" i], img[alt*="Bing App" i], img[src*="OMR.Image.MobileCheckInStreak" i], img[src*="OMR.Image.dailystreaks_mobile" i]'
                );
                if (
                    hasMatchImg ||
                    title === 'edge' ||
                    title === 'microsoft edge' ||
                    title === 'edge browsing streak' ||
                    title === 'mobile app' ||
                    title === 'bing app' ||
                    title === 'bing app streak' ||
                    promoRe.test(txt) ||
                    (inStreaks && /\bcheck-?in:\s*\d+\s*\/\s*\d+/i.test(txt))
                ) {
                    card.style.setProperty('display', 'none', 'important');
                }
            }
        };
        const dismissUpsells = () => {
            dismissRewardsCards();
            const candidates = document.querySelectorAll('ytd-mealbar-promo-renderer, yt-mealbar-promo-renderer, ytm-mealbar-promo-renderer, iframe[name="callout"], dialog, [role="dialog"], [role="alertdialog"], [role="banner"], [class*="upsell" i], [id*="upsell" i], [class*="promo" i], [id*="promo" i], [class*="callout" i]');
            for (const el of candidates) {
                if (!el || el.dataset.nanamiChecked === '1') continue;
                const tag = el.tagName;
                if (tag === 'IFRAME' && el.getAttribute('name') === 'callout') {
                    el.dataset.nanamiChecked = '1';
                    el.style.setProperty('display', 'none', 'important');
                    continue;
                }
                if (tag === 'YTD-MEALBAR-PROMO-RENDERER' || tag === 'YT-MEALBAR-PROMO-RENDERER' || tag === 'YTM-MEALBAR-PROMO-RENDERER') {
                    if (/chrome/i.test(el.innerText || '')) {
                        el.dataset.nanamiChecked = '1';
                        el.style.setProperty('display', 'none', 'important');
                    }
                    continue;
                }
                if (el.offsetParent === null) continue;
                const style = window.getComputedStyle(el);
                const pos = style.position;
                if (pos !== 'fixed' && pos !== 'sticky' && el.getAttribute('role') !== 'dialog' && el.getAttribute('role') !== 'alertdialog' && el.getAttribute('role') !== 'banner') {
                    el.dataset.nanamiChecked = '1';
                    continue;
                }
                const txt = (el.innerText || '').trim();
                if (!txt) continue;
                el.dataset.nanamiChecked = '1';
                if (txt.length > 650) continue;
                if (nagRe.test(txt)) {
                    const btns = el.querySelectorAll('a, button, [role="button"]');
                    for (const b of btns) {
                        const bt = (b.innerText || b.getAttribute('aria-label') || '').toLowerCase().trim();
                        if (bt.includes('browser') || bt.includes('stay on web') || bt.includes('continue on web') || bt === 'dismiss' || bt === 'not now' || bt === 'no thanks' || bt === 'close') {
                            try { b.click(); } catch (_) {}
                            break;
                        }
                    }
                    el.style.setProperty('display', 'none', 'important');
                    if (document.documentElement) document.documentElement.style.overflow = '';
                    if (document.body) document.body.style.overflow = '';
                }
            }
        };
        dismissUpsells();
        if (!window.__nanamiUpsellObs) {
            let upT = 0;
            window.__nanamiUpsellObs = new MutationObserver(() => {
                if (upT) return;
                upT = setTimeout(() => { upT = 0; dismissUpsells(); }, 250);
            });
            window.__nanamiUpsellObs.observe(document.documentElement || document.body, { childList: true, subtree: true });
        }
    })();"""
    wv.evaluateJavascript(js, null)
}

private fun injectScriptsIntoWebView(wv: WebView?, url: String, scripts: List<UserScriptItem>) {
    if (wv == null || url.isBlank() || url == "about:blank" || url.startsWith("data:")) return
    for (s in scripts) {
        val safeId = s.id.replace(Regex("[^a-zA-Z0-9]"), "_")
        val match = s.enabled && scriptMatchesUrl(s, url)
        if (s.isCss) {
            if (match) {
                val js = """(() => {
                    const id = 'nanami-us-$safeId';
                    let el = document.getElementById(id);
                    if (!el) { el = document.createElement('style'); el.id = id; (document.head || document.documentElement).appendChild(el); }
                    el.textContent = '${escapeJs(s.code)}';
                })();"""
                wv.evaluateJavascript(js, null)
            } else {
                wv.evaluateJavascript("(() => { const el = document.getElementById('nanami-us-$safeId'); if (el) el.remove(); })();", null)
            }
        } else if (match) {
            val js = """(() => {
                window.__nanamiRanScripts = window.__nanamiRanScripts || {};
                if (window.__nanamiRanScripts['$safeId']) return;
                window.__nanamiRanScripts['$safeId'] = true;
                const GM_addStyle = (css) => { const st = document.createElement('style'); st.textContent = String(css || ''); (document.head || document.documentElement).appendChild(st); return st; };
                const GM_getValue = (k, d) => { try { const v = localStorage.getItem('__nanami_gm_' + k); return v === null ? d : JSON.parse(v); } catch { return d; } };
                const GM_setValue = (k, v) => { try { localStorage.setItem('__nanami_gm_' + k, JSON.stringify(v)); } catch {} };
                try { ${s.code} } catch (e) { console.error('[Nanami Script]', e); }
            })();"""
            wv.evaluateJavascript(js, null)
        }
    }
}

private class TwoFingerTapFrameLayout(
    context: Context,
    var enabledDetection: Boolean,
    var onTwoFingerTap: () -> Unit
) : FrameLayout(context) {
    private val slopPx = 20f * context.resources.displayMetrics.density
    private var downTime = 0L
    private var twoFingersSeen = false
    private var cancelled = false
    private val startX = mutableMapOf<Int, Float>()
    private val startY = mutableMapOf<Int, Float>()

    override fun dispatchTouchEvent(ev: MotionEvent): Boolean {
        if (enabledDetection) {
            when (ev.actionMasked) {
                MotionEvent.ACTION_DOWN -> {
                    downTime = ev.eventTime
                    twoFingersSeen = false
                    cancelled = false
                    startX.clear()
                    startY.clear()
                    val id0 = ev.getPointerId(0)
                    startX[id0] = ev.getX(0)
                    startY[id0] = ev.getY(0)
                }
                MotionEvent.ACTION_POINTER_DOWN -> {
                    if (ev.pointerCount == 2 && !cancelled) {
                        twoFingersSeen = true
                        val idx = ev.actionIndex
                        val id = ev.getPointerId(idx)
                        startX[id] = ev.getX(idx)
                        startY[id] = ev.getY(idx)
                    } else {
                        cancelled = true
                    }
                }
                MotionEvent.ACTION_MOVE -> {
                    if (twoFingersSeen && !cancelled) {
                        for (i in 0 until ev.pointerCount) {
                            val id = ev.getPointerId(i)
                            val sx = startX[id] ?: continue
                            val sy = startY[id] ?: continue
                            if (hypot((ev.getX(i) - sx).toDouble(), (ev.getY(i) - sy).toDouble()) > slopPx) {
                                cancelled = true
                                break
                            }
                        }
                    }
                }
                MotionEvent.ACTION_UP -> {
                    if (twoFingersSeen && !cancelled && (ev.eventTime - downTime) < 360L) {
                        onTwoFingerTap()
                    }
                    twoFingersSeen = false
                    cancelled = false
                }
                MotionEvent.ACTION_CANCEL -> {
                    twoFingersSeen = false
                    cancelled = false
                }
            }
        }
        return super.dispatchTouchEvent(ev)
    }
}

private data class SavedPasswordItem(
    val id: String,
    val siteName: String,
    val url: String,
    val username: String,
    val password: String
)

private fun loadPasswordsFromPrefs(context: Context): List<SavedPasswordItem> {
    val prefs = context.getSharedPreferences("nanami_browser", Context.MODE_PRIVATE)
    val raw = prefs.getString("saved_passwords_v1", null) ?: return emptyList()
    return runCatching {
        val arr = JSONArray(raw)
        List(arr.length()) { i ->
            val o = arr.getJSONObject(i)
            SavedPasswordItem(
                id = o.optString("id", UUID.randomUUID().toString()),
                siteName = o.optString("siteName", ""),
                url = o.optString("url", ""),
                username = o.optString("username", ""),
                password = o.optString("password", "")
            )
        }
    }.getOrElse { emptyList() }
}

private fun savePasswordsToPrefs(context: Context, list: List<SavedPasswordItem>) {
    val arr = JSONArray()
    list.forEach { p ->
        arr.put(
            JSONObject().apply {
                put("id", p.id)
                put("siteName", p.siteName)
                put("url", p.url)
                put("username", p.username)
                put("password", p.password)
            }
        )
    }
    context.getSharedPreferences("nanami_browser", Context.MODE_PRIVATE)
        .edit()
        .putString("saved_passwords_v1", arr.toString())
        .apply()
}

private fun parseCsvLine(line: String): List<String> {
    val fields = mutableListOf<String>()
    val cur = StringBuilder()
    var inQuotes = false
    var i = 0
    while (i < line.length) {
        val c = line[i]
        if (inQuotes) {
            if (c == '"') {
                if (i + 1 < line.length && line[i + 1] == '"') {
                    cur.append('"')
                    i++
                } else {
                    inQuotes = false
                }
            } else {
                cur.append(c)
            }
        } else {
            when (c) {
                '"' -> inQuotes = true
                ',' -> {
                    fields.add(cur.toString())
                    cur.clear()
                }
                '\r' -> {}
                else -> cur.append(c)
            }
        }
        i++
    }
    fields.add(cur.toString())
    return fields
}

private fun importPasswordsCsvFromUri(context: Context, uri: Uri, existing: List<SavedPasswordItem>): Pair<List<SavedPasswordItem>, Int> {
    val lines = runCatching {
        context.contentResolver.openInputStream(uri)?.bufferedReader()?.use { it.readLines() }
    }.getOrNull() ?: return existing to 0
    if (lines.isEmpty()) return existing to 0

    val headerLine = lines.first().removePrefix("\uFEFF")
    val headers = parseCsvLine(headerLine).map { it.trim().lowercase() }
    val idxName = headers.indexOfFirst { it == "name" || it == "title" }.takeIf { it >= 0 } ?: 0
    val idxUrl = headers.indexOfFirst { it == "url" || it == "origin" || it == "website" }.takeIf { it >= 0 } ?: 1
    val idxUser = headers.indexOfFirst { it == "username" || it == "login" || it == "email" }.takeIf { it >= 0 } ?: 2
    val idxPass = headers.indexOfFirst { it == "password" }.takeIf { it >= 0 } ?: 3

    val mutable = existing.toMutableList()
    var added = 0
    for (line in lines.drop(1)) {
        if (line.isBlank()) continue
        val cols = parseCsvLine(line)
        val url = cols.getOrNull(idxUrl).orEmpty().trim()
        val name = cols.getOrNull(idxName).orEmpty().trim().ifEmpty { NanamiCore.formatHost(url).ifEmpty { url } }
        val user = cols.getOrNull(idxUser).orEmpty().trim()
        val pass = cols.getOrNull(idxPass).orEmpty()
        if ((url.isEmpty() && name.isEmpty()) || pass.isEmpty()) continue
        val dupIdx = mutable.indexOfFirst { it.url == url && it.username == user }
        if (dupIdx >= 0) {
            mutable[dupIdx] = mutable[dupIdx].copy(password = pass)
        } else {
            mutable.add(SavedPasswordItem(UUID.randomUUID().toString(), name, url, user, pass))
            added++
        }
    }
    savePasswordsToPrefs(context, mutable)
    return mutable to added
}

private fun escapeCsvCell(raw: String): String {
    if (!raw.contains(',') && !raw.contains('"') && !raw.contains('\n') && !raw.contains('\r')) return raw
    return "\"" + raw.replace("\"", "\"\"") + "\""
}

private fun exportPasswordsCsvToUri(context: Context, uri: Uri, list: List<SavedPasswordItem>): Int {
    return runCatching {
        context.contentResolver.openOutputStream(uri)?.bufferedWriter()?.use { out ->
            out.write("name,url,username,password\r\n")
            list.forEach { item ->
                out.write(
                    listOf(item.siteName, item.url, item.username, item.password)
                        .joinToString(",") { escapeCsvCell(it) }
                )
                out.write("\r\n")
            }
        }
        list.size
    }.getOrDefault(-1)
}

private fun extractRegistrableDomain(urlOrHost: String): String {
    var s = urlOrHost.trim().lowercase()
    val schemeIdx = s.indexOf("://")
    if (schemeIdx >= 0) s = s.substring(schemeIdx + 3)
    s = s.substringBefore('/').substringBefore('?').substringBefore('#')
    val atIdx = s.lastIndexOf('@')
    if (atIdx >= 0) s = s.substring(atIdx + 1)
    s = s.substringBefore(':').trimEnd('.')
    if (s.startsWith("www.")) s = s.removePrefix("www.")
    val parts = s.split('.').filter { it.isNotEmpty() }
    if (parts.size <= 2) return s
    val last = parts.last()
    val secondLast = parts[parts.size - 2]
    val multiTld = last.length == 2 && secondLast in setOf("co", "com", "org", "net", "edu", "gov", "ac", "ne", "or")
    return if (multiTld && parts.size >= 3) {
        "${parts[parts.size - 3]}.$secondLast.$last"
    } else {
        "$secondLast.$last"
    }
}

private fun credentialMatchesPageUrl(item: SavedPasswordItem, pageUrl: String): Boolean {
    if (pageUrl.isBlank()) return false
    val pageDom = extractRegistrableDomain(pageUrl)
    if (pageDom.isEmpty()) return false
    val credDom = extractRegistrableDomain(item.url.ifBlank { item.siteName })
    if (credDom.isNotEmpty() && credDom == pageDom) return true
    val siteDom = extractRegistrableDomain(item.siteName)
    return siteDom.isNotEmpty() && siteDom == pageDom
}

private fun serializePasswordsToTsv(list: List<SavedPasswordItem>): String {
    fun clean(v: String) = v.replace('\t', ' ').replace('\r', ' ').replace('\n', ' ')
    return buildString {
        list.forEach { p ->
            if (p.password.isNotEmpty()) {
                append(clean(p.siteName)).append('\t')
                append(clean(p.url)).append('\t')
                append(clean(p.username)).append('\t')
                append(clean(p.password)).append('\n')
            }
        }
    }
}

private fun mergeMissingPasswordsFromTsv(
    context: Context,
    existing: List<SavedPasswordItem>,
    tsv: String
): Triple<List<SavedPasswordItem>, Int, Int> {
    val mutable = existing.toMutableList()
    val existingKeys = mutable
        .filter { it.password.isNotEmpty() }
        .map { "${extractRegistrableDomain(it.url.ifBlank { it.siteName })}\t${it.username.lowercase()}" }
        .toMutableSet()

    var added = 0
    var skipped = 0
    tsv.lineSequence().forEach { raw ->
        val line = raw.trimEnd('\r', '\n')
        if (line.isBlank()) return@forEach
        val cols = line.split('\t')
        if (cols.size < 4) return@forEach
        val site = cols[0].ifBlank { extractRegistrableDomain(cols[1]) }
        val url = cols[1]
        val user = cols[2]
        val pass = cols[3]
        if (pass.isEmpty() || (url.isBlank() && site.isBlank())) return@forEach
        val key = "${extractRegistrableDomain(url.ifBlank { site })}\t${user.lowercase()}"
        if (key in existingKeys) {
            skipped++
        } else {
            existingKeys.add(key)
            mutable.add(SavedPasswordItem(UUID.randomUUID().toString(), site, url, user, pass))
            added++
        }
    }
    if (added > 0) savePasswordsToPrefs(context, mutable)
    return Triple(mutable, added, skipped)
}

private fun upsertSavedPassword(
    context: Context,
    existing: List<SavedPasswordItem>,
    incoming: SavedPasswordItem
): List<SavedPasswordItem> {
    val mutable = existing.toMutableList()
    val dom = extractRegistrableDomain(incoming.url.ifBlank { incoming.siteName })
    val userLow = incoming.username.lowercase()
    val idx = mutable.indexOfFirst {
        extractRegistrableDomain(it.url.ifBlank { it.siteName }) == dom && it.username.lowercase() == userLow
    }
    if (idx >= 0) {
        mutable[idx] = mutable[idx].copy(
            siteName = incoming.siteName.ifBlank { mutable[idx].siteName },
            url = incoming.url.ifBlank { mutable[idx].url },
            password = incoming.password
        )
    } else {
        mutable.add(0, incoming)
    }
    savePasswordsToPrefs(context, mutable)
    return mutable
}

private const val ANDROID_AUTOFILL_INIT_JS = """
(() => {
  if (window.__nanamiAutofill) return;
  let enabled = !(window.__nanamiUseOsAutofill === true);
  let conditionalBlocked = false;
  let accounts = [];
  let lastFocused = null;
  let popupHost = null;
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
    } catch { return false; }
  };

  const fieldMeta = (el) => ((el.name || '') + ' ' + (el.id || '') + ' ' + (el.placeholder || '') + ' ' + (el.getAttribute('aria-label') || '') + ' ' + (el.getAttribute('autocomplete') || '')).toLowerCase();

  const isSearchInput = (el) => {
    const t = (el.type || '').toLowerCase();
    if (t === 'search') return true;
    if ((el.getAttribute('role') || '').toLowerCase() === 'searchbox') return true;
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
        if (n.tagName === 'INPUT') out.push(n);
        else if (n.tagName === 'IFRAME') { try { if (n.contentDocument) collectInputs(n.contentDocument, out); } catch {} }
      }
      if (root === document && document.activeElement && document.activeElement.shadowRoot) {
        collectInputs(document.activeElement.shadowRoot, out);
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
    return hasVisPw && scoreUsernameInput(el, el.form) >= 0;
  };

  const setNativeValue = (el, val) => {
    if (!el || val == null) return;
    try { el.focus({ preventScroll: true }); } catch {}
    const win = (el.ownerDocument && el.ownerDocument.defaultView) || window;
    const InputCtor = (win && win.HTMLInputElement) || HTMLInputElement;
    const proto = Object.getOwnPropertyDescriptor(InputCtor.prototype, 'value');
    const prev = el.value;
    if (proto && proto.set) proto.set.call(el, val); else el.value = val;
    try { if (el._valueTracker) el._valueTracker.setValue(prev === val ? '' : prev); } catch {}
    try { el.dispatchEvent(new InputEvent('input', { bubbles: true, composed: true, data: val, inputType: 'insertText' })); }
    catch { el.dispatchEvent(new Event('input', { bubbles: true, composed: true })); }
    el.dispatchEvent(new Event('change', { bubbles: true, composed: true }));
  };

  const hidePopup = () => { if (popupHost) { popupHost.remove(); popupHost = null; } };

  const renderPopup = (target) => {
    hidePopup();
    if (!target || !accounts.length || !isVisible(target)) return;
    const rect = target.getBoundingClientRect();
    const width = Math.max(220, Math.min(window.innerWidth - 16, Math.max(rect.width, 260)));
    const left = Math.max(8, Math.min(window.innerWidth - width - 8, rect.left));
    const estH = Math.min(200, accounts.length * 52 + 12);
    const spaceBelow = window.innerHeight - rect.bottom;
    const top = spaceBelow >= estH + 8 ? rect.bottom + 6 : Math.max(8, rect.top - estH - 6);

    popupHost = document.createElement('div');
    popupHost.style.cssText = 'all:initial;position:fixed;left:' + Math.round(left) + 'px;top:' + Math.round(top) + 'px;width:' + Math.round(width) + 'px;z-index:2147483647;';
    const shadow = popupHost.attachShadow({ mode: 'closed' });
    const style = document.createElement('style');
    style.textContent = '.card{background:#191B22;border:1px solid #2D3240;border-radius:14px;padding:6px;box-shadow:0 12px 28px rgba(0,0,0,.6);font-family:system-ui,-apple-system,sans-serif;max-height:200px;overflow-y:auto;}.row{display:flex;align-items:center;gap:10px;padding:9px 10px;border-radius:10px;}.row:active{background:#232836;}.ico{width:28px;height:28px;border-radius:8px;background:#182742;color:#3E91FF;display:flex;align-items:center;justify-content:center;font-size:13px;flex:0 0 auto;}.meta{min-width:0;flex:1;}.u{color:#F5F6FA;font-size:13px;font-weight:600;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;}.s{color:#9097AA;font-size:11px;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;}';
    shadow.appendChild(style);

    const card = document.createElement('div');
    card.className = 'card';
    accounts.forEach((acc) => {
      const row = document.createElement('div');
      row.className = 'row';
      const ico = document.createElement('div'); ico.className = 'ico'; ico.textContent = '\u26BF';
      const meta = document.createElement('div'); meta.className = 'meta';
      const u = document.createElement('div'); u.className = 'u'; u.textContent = acc.user || acc.site || 'Saved login';
      const s = document.createElement('div'); s.className = 's'; s.textContent = acc.site || location.hostname;
      meta.appendChild(u); meta.appendChild(s);
      row.appendChild(ico); row.appendChild(meta);
      const pick = (e) => {
        e.preventDefault(); e.stopPropagation();
        hidePopup();
        if (window.NanamiAutofill && window.NanamiAutofill.requestFill) {
          window.NanamiAutofill.requestFill(acc.id);
        }
      };
      row.addEventListener('touchstart', pick, { passive: false });
      row.addEventListener('mousedown', pick);
      card.appendChild(row);
    });
    shadow.appendChild(card);
    (document.documentElement || document.body).appendChild(popupHost);
  };

  const trackTyped = (el) => {
    if (!el || el.tagName !== 'INPUT') return;
    if (isPasswordInput(el)) {
      if (el.value && el.value.length >= 2) {
        captured.pass = el.value;
        const all = collectInputs(document);
        let bestU = null, bestSc = -1;
        for (const inp of all) {
          if (!inp.value || !inp.value.trim()) continue;
          const sc = scoreUsernameInput(inp, el.form);
          if (sc > bestSc) { bestSc = sc; bestU = inp; }
        }
        if (bestU) captured.user = bestU.value.trim();
      }
    } else if (scoreUsernameInput(el, el.form) >= 10 && el.value && el.value.trim()) {
      captured.user = el.value.trim();
    }
  };

  const maybeCapture = () => {
    if (!enabled) return;
    const all = collectInputs(document);
    for (const inp of all) {
      if (isPasswordInput(inp) && inp.value && inp.value.length >= 2) captured.pass = inp.value;
    }
    if (!captured.pass || captured.pass.length < 2) return;
    if (!captured.user) {
      let bestU = null, bestSc = -1;
      for (const inp of all) {
        if (!inp.value || !inp.value.trim()) continue;
        const sc = scoreUsernameInput(inp, null);
        if (sc > bestSc) { bestSc = sc; bestU = inp; }
      }
      if (bestU) captured.user = bestU.value.trim();
    }
    const sig = location.hostname + '|' + captured.user + '|' + captured.pass;
    if (sig === lastSentSig) return;
    lastSentSig = sig;
    if (window.NanamiAutofill && window.NanamiAutofill.captureLogin) {
      window.NanamiAutofill.captureLogin(location.href, document.title || location.hostname, captured.user, captured.pass);
    }
  };

  const stripWebauthnBeforeFocus = (e) => {
    const el = (e.composedPath && e.composedPath()[0]) || e.target;
    if (el && el.tagName === 'INPUT') syncInputWebauthnAttr(el);
  };
  document.addEventListener('pointerdown', stripWebauthnBeforeFocus, true);
  document.addEventListener('touchstart', stripWebauthnBeforeFocus, { capture: true, passive: true });

  document.addEventListener('focusin', (e) => {
    const el = (e.composedPath && e.composedPath()[0]) || e.target;
    if (el && el.tagName === 'INPUT') {
      syncInputWebauthnAttr(el);
      if (isEligibleTrigger(el)) { lastFocused = el; if (enabled && accounts.length > 0) renderPopup(el); }
      else hidePopup();
    }
  }, true);

  document.addEventListener('click', (e) => {
    const el = (e.composedPath && e.composedPath()[0]) || e.target;
    if (el && el.tagName === 'INPUT') {
      syncInputWebauthnAttr(el);
      if (isEligibleTrigger(el)) { lastFocused = el; if (enabled && accounts.length > 0) renderPopup(el); return; }
    }
    if (popupHost && el && !popupHost.contains(el)) hidePopup();
    const btn = el && el.closest ? el.closest('button, input[type="submit"], [role="button"]') : null;
    if (btn && captured.pass.length >= 2) {
      const txt = ((btn.innerText || btn.value || btn.getAttribute('aria-label') || '') + '').toLowerCase();
      if (btn.type === 'submit' || /\b(sign in|log in|login|continue|next|submit|enter)\b/.test(txt)) maybeCapture();
    }
  }, true);

  document.addEventListener('input', (e) => trackTyped((e.composedPath && e.composedPath()[0]) || e.target), true);
  document.addEventListener('change', (e) => trackTyped((e.composedPath && e.composedPath()[0]) || e.target), true);
  document.addEventListener('submit', () => maybeCapture(), true);
  window.addEventListener('scroll', (e) => {
    if (popupHost && e && e.target && (e.target === popupHost || (popupHost.contains && popupHost.contains(e.target)))) return;
    hidePopup();
  }, true);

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
        lastFocused = document.activeElement; renderPopup(lastFocused);
      } else if (!enabled || !accounts.length) hidePopup();
    },
    fill(u, p) {
      hidePopup();
      const all = collectInputs(document);
      const focusEl = (lastFocused && isVisible(lastFocused)) ? lastFocused
        : (document.activeElement && document.activeElement.tagName === 'INPUT' && isVisible(document.activeElement) ? document.activeElement : null);
      let pw = (focusEl && isPasswordInput(focusEl)) ? focusEl : null;
      if (!pw && focusEl && focusEl.form) pw = all.find((i) => isPasswordInput(i) && isVisible(i) && i.form === focusEl.form) || null;
      if (!pw) pw = all.find((i) => isPasswordInput(i) && isVisible(i)) || null;
      const targetForm = (pw && pw.form) || (focusEl && focusEl.form) || null;
      let user = (focusEl && !isPasswordInput(focusEl) && !isSearchInput(focusEl)) ? focusEl : null;
      if (!user) {
        let best = null, bestSc = -1;
        for (const inp of all) {
          const sc = scoreUsernameInput(inp, targetForm);
          if (sc > bestSc) { bestSc = sc; best = inp; }
        }
        if (bestSc >= 10) user = best;
      }
      if (user && u) setNativeValue(user, u);
      if (pw && p) setNativeValue(pw, p);
      if (!user && !pw && focusEl) setNativeValue(focusEl, u || p);
      captured.user = u || captured.user;
      captured.pass = p || captured.pass;
      lastSentSig = location.hostname + '|' + (u || '') + '|' + (p || '');
    }
  };
})();
"""

private fun loadHistoryFromPrefs(context: Context): List<Pair<String, String>> {
    val prefs = context.getSharedPreferences("nanami_browser", Context.MODE_PRIVATE)
    val raw = prefs.getString("history_v1", null) ?: return emptyList()
    return runCatching {
        val arr = JSONArray(raw)
        List(arr.length()) { i ->
            val o = arr.getJSONObject(i)
            o.optString("title", "") to o.optString("url", "")
        }.filter { it.second.isNotBlank() }
    }.getOrElse { emptyList() }
}

private fun saveHistoryToPrefs(context: Context, list: List<Pair<String, String>>) {
    val arr = JSONArray()
    list.take(200).forEach { (t, u) ->
        arr.put(
            JSONObject().apply {
                put("title", t)
                put("url", u)
            }
        )
    }
    context.getSharedPreferences("nanami_browser", Context.MODE_PRIVATE)
        .edit()
        .putString("history_v1", arr.toString())
        .apply()
}

private fun recordPersistentHistoryVisit(context: Context, title: String, url: String): List<Pair<String, String>> {
    if (!url.startsWith("http://", ignoreCase = true) && !url.startsWith("https://", ignoreCase = true)) {
        return loadHistoryFromPrefs(context)
    }
    val current = loadHistoryFromPrefs(context).toMutableList()
    current.removeAll { it.second == url }
    current.add(0, title.ifBlank { url } to url)
    val trimmed = current.take(200)
    saveHistoryToPrefs(context, trimmed)
    return trimmed
}

private fun authenticateDeviceLock(
    context: Context,
    onVerified: () -> Unit,
    onDenied: () -> Unit
) {
    val km = context.getSystemService(Context.KEYGUARD_SERVICE) as? KeyguardManager
    if (km != null && !km.isDeviceSecure) {
        onVerified()
        return
    }
    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
        val prompt = BiometricPrompt.Builder(context)
            .setTitle("Unlock Nanami Passwords")
            .setSubtitle("Verify your identity to view saved logins")
            .setAllowedAuthenticators(
                BiometricManager.Authenticators.BIOMETRIC_STRONG or
                    BiometricManager.Authenticators.BIOMETRIC_WEAK or
                    BiometricManager.Authenticators.DEVICE_CREDENTIAL
            )
            .build()
        prompt.authenticate(
            CancellationSignal(),
            context.mainExecutor,
            object : BiometricPrompt.AuthenticationCallback() {
                override fun onAuthenticationSucceeded(result: BiometricPrompt.AuthenticationResult?) {
                    onVerified()
                }
                override fun onAuthenticationError(errorCode: Int, errString: CharSequence?) {
                    onDenied()
                }
            }
        )
    } else if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
        @Suppress("DEPRECATION")
        val prompt = BiometricPrompt.Builder(context)
            .setTitle("Unlock Nanami Passwords")
            .setSubtitle("Verify your identity to view saved logins")
            .setDeviceCredentialAllowed(true)
            .build()
        prompt.authenticate(
            CancellationSignal(),
            context.mainExecutor,
            object : BiometricPrompt.AuthenticationCallback() {
                override fun onAuthenticationSucceeded(result: BiometricPrompt.AuthenticationResult?) {
                    onVerified()
                }
                override fun onAuthenticationError(errorCode: Int, errString: CharSequence?) {
                    onDenied()
                }
            }
        )
    } else {
        onVerified()
    }
}

private data class MobileSuggestion(
    val title: String,
    val value: String,
    val isSite: Boolean
)

private data class ConfirmActionState(
    val title: String,
    val message: String,
    val confirmLabel: String = "Delete",
    val isDestructive: Boolean = true,
    val onConfirm: () -> Unit
)

private data class PendingDownloadPromptState(
    val url: String,
    val suggestedFilename: String,
    val mimeType: String,
    val userAgent: String,
    val cookieHeader: String,
    val sourcePageUrl: String
)

private data class NavHistoryJumpEntry(
    val title: String,
    val host: String,
    val steps: Int
)

private data class SearchEngineItem(
    val id: String,
    val name: String,
    val urlTemplate: String,
    val autocompleteSource: String = "bing", // "bing" or "google"
    val isBuiltIn: Boolean = false
)

private val BUILTIN_SEARCH_ENGINES = listOf(
    SearchEngineItem("bing", "Bing", "https://www.bing.com/search?q=%s", "bing", true),
    SearchEngineItem("google", "Google", "https://www.google.com/search?q=%s", "google", true)
)

private fun loadSearchEnginesMobile(prefs: android.content.SharedPreferences): List<SearchEngineItem> {
    val raw = prefs.getString("custom_search_engines_tsv", "").orEmpty()
    val custom = raw.lineSequence().mapNotNull { line ->
        val parts = line.split('\t')
        if (parts.size < 3) return@mapNotNull null
        val id = parts[0].trim()
        val name = parts[1].trim()
        val tpl = parts[2].trim()
        val ac = if (parts.size >= 4 && parts[3].trim().equals("google", true)) "google" else "bing"
        if (id.isEmpty() || id == "bing" || id == "google" || name.isEmpty() || tpl.isEmpty()) null
        else SearchEngineItem(id, name, tpl, ac, false)
    }.toList()
    return BUILTIN_SEARCH_ENGINES + custom
}

private fun saveCustomSearchEnginesMobile(prefs: android.content.SharedPreferences, all: List<SearchEngineItem>) {
    val tsv = all.filterNot { it.isBuiltIn }.joinToString("\n") { e ->
        val cleanId = e.id.replace('\t', ' ').replace('\n', ' ')
        val cleanName = e.name.replace('\t', ' ').replace('\n', ' ')
        val cleanTpl = e.urlTemplate.replace('\t', ' ').replace('\n', ' ')
        val cleanAc = if (e.autocompleteSource == "google") "google" else "bing"
        "$cleanId\t$cleanName\t$cleanTpl\t$cleanAc"
    }
    prefs.edit().putString("custom_search_engines_tsv", tsv).apply()
}

private fun normalizeCustomSearchUrlMobile(raw: String): String {
    var tpl = raw.trim()
    if (tpl.isEmpty()) return ""
    val low = tpl.lowercase()
    if (!low.startsWith("http://") && !low.startsWith("https://")) {
        tpl = "https://$tpl"
    }
    if (!tpl.contains('.') && !tpl.contains("localhost", ignoreCase = true)) return ""
    return tpl
}

private suspend fun fetchSearchSuggestionsMobile(query: String, useGoogle: Boolean, maxCount: Int = 4): List<MobileSuggestion> =
    withContext(Dispatchers.IO) {
        val q = query.trim()
        if (q.length < 2 || q.startsWith(":") || q.startsWith("!")) return@withContext emptyList()
        runCatching {
            val enc = URLEncoder.encode(q, "UTF-8")
            val endpoint = if (useGoogle) {
                "https://suggestqueries.google.com/complete/search?client=firefox&q=$enc"
            } else {
                "https://api.bing.com/osjson.aspx?query=$enc"
            }
            val conn = (URL(endpoint).openConnection() as HttpURLConnection).apply {
                connectTimeout = 2500
                readTimeout = 3500
                setRequestProperty("User-Agent", "NanamiBrowser/Rotator")
            }
            val body = conn.inputStream.bufferedReader().use { it.readText() }
            conn.disconnect()
            val root = JSONArray(body)
            val arr = root.optJSONArray(1) ?: return@runCatching emptyList()
            buildList {
                for (i in 0 until minOf(arr.length(), maxCount)) {
                    val item = arr.optString(i).trim()
                    if (item.isNotEmpty()) add(MobileSuggestion(item, item, false))
                }
            }
        }.getOrElse { emptyList() }
    }

private enum class ActiveDrawer { None, Downloads, Translate, Passwords, Scripts, Shield, History, Settings }

private val ANDROID_TRANSLATE_LANGS = listOf(
    "en" to "English",
    "tl" to "Filipino (Tagalog)",
    "ja" to "Japanese",
    "ko" to "Korean",
    "zh-CN" to "Chinese (Simplified)",
    "es" to "Spanish",
    "fr" to "French",
    "de" to "German",
    "id" to "Indonesian",
    "vi" to "Vietnamese"
)

private fun findActivity(context: Context): Activity? {
    var cur: Context? = context
    while (cur is ContextWrapper) {
        if (cur is Activity) return cur
        cur = cur.baseContext
    }
    return null
}

/** Keeps video/audio playing smoothly when switching apps or opening another Nanami Browser window. */
private class BackgroundPlayWebView(context: Context) : WebView(context) {
    override fun onWindowVisibilityChanged(visibility: Int) {
        super.onWindowVisibilityChanged(if (visibility == View.GONE || visibility == View.INVISIBLE) View.VISIBLE else visibility)
    }
}

private const val ANDROID_BG_MEDIA_JS = """
(() => {
  if (window.__nanamiBgMediaGuard) return;
  window.__nanamiBgMediaGuard = true;
  try {
    Object.defineProperty(document, 'hidden', { configurable: true, get: () => false });
    Object.defineProperty(document, 'visibilityState', { configurable: true, get: () => 'visible' });
    Object.defineProperty(document, 'webkitVisibilityState', { configurable: true, get: () => 'visible' });
  } catch {}
  const stopVis = (e) => { e.stopImmediatePropagation(); };
  window.addEventListener('visibilitychange', stopVis, true);
  document.addEventListener('visibilitychange', stopVis, true);
  document.addEventListener('webkitvisibilitychange', stopVis, true);
})();
"""

private const val ANDROID_YT_ADBLOCK_JS = """
(() => {
  if (window.__nanamiYtAdblockInit) return;
  const host = (location.hostname || '').toLowerCase();
  if (!/(^|\.)youtube\.com$/.test(host)) return;
  window.__nanamiYtAdblockInit = true;
  if (typeof window.__nanamiYtAdblockEnabled === 'undefined') window.__nanamiYtAdblockEnabled = true;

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
        document.querySelectorAll('[data-nanami-ad-hidden="1"]').forEach((el) => {
          try {
            el.style.removeProperty('display');
            delete el.dataset.nanamiAdHidden;
          } catch {}
        });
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
          if (isAdItem(it)) obj.splice(i, 1);
          else if (it && typeof it === 'object') prune(it, depth + 1, seen);
        }
        return obj;
      }
      if (Array.isArray(obj.adPlacements)) obj.adPlacements = [];
      if (Array.isArray(obj.playerAds)) obj.playerAds = [];
      if (Array.isArray(obj.adSlots)) obj.adSlots = [];
      if (obj.adBreakHeartbeatParams) delete obj.adBreakHeartbeatParams;
      for (const k of AD_KEYS) {
        if (Object.prototype.hasOwnProperty.call(obj, k)) delete obj[k];
      }
      const keys = Object.keys(obj);
      for (let i = 0; i < keys.length; i++) {
        const val = obj[keys[i]];
        if (val && typeof val === 'object') prune(val, depth + 1, seen);
      }
    } catch {}
    return obj;
  };

  const origParse = JSON.parse;
  JSON.parse = function(...args) {
    const r = origParse.apply(this, args);
    return window.__nanamiYtAdblockEnabled ? prune(r) : r;
  };
  const origJson = Response.prototype.json;
  Response.prototype.json = function(...args) {
    return origJson.apply(this, args).then(d => window.__nanamiYtAdblockEnabled ? prune(d) : d);
  };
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

  let adMutedVideo = false;
  let adBoostedRate = false;
  let adSavedRate = 1;
  const tick = () => {
    syncAdCss();
    if (!window.__nanamiYtAdblockEnabled) return;
    sweepDomAds();
    try {
      const p = document.querySelector('.html5-video-player');
      const inAd = !!(p && (p.classList.contains('ad-showing') || p.classList.contains('ad-interrupting')));
      const v = p ? p.querySelector('video') : null;
      if (inAd) {
        if (v) {
          if (!v.muted) { v.muted = true; adMutedVideo = true; }
          if (isFinite(v.duration) && v.duration > 0) {
            v.currentTime = v.duration;
          } else {
            if (!adBoostedRate && v.playbackRate !== 16) adSavedRate = v.playbackRate || 1;
            v.playbackRate = 16;
            adBoostedRate = true;
          }
        }
        const skip = document.querySelector('.ytp-skip-ad-button,.ytp-ad-skip-button-modern,.ytp-ad-skip-button,.ytp-ad-skip-button-slot button,button[id^="skip-button"],.ytp-ad-overlay-close-button');
        if (skip) skip.click();
      } else if (v) {
        if (adMutedVideo) {
          v.muted = false;
          adMutedVideo = false;
        }
        if (adBoostedRate) {
          v.playbackRate = adSavedRate || 1;
          adBoostedRate = false;
        }
      }
    } catch {}
  };

  let moTimer = 0;
  const attachObs = () => {
    if (!document.documentElement || typeof MutationObserver !== 'function' || window.__nanamiYtAdObs) return;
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
"""

private fun isYouTubeUrlMobile(url: String?): Boolean {
    if (url.isNullOrBlank()) return false
    val dom = extractRegistrableDomain(url)
    return dom == "youtube.com" || dom == "youtu.be"
}

private fun classifyYouTubeUrlMobile(url: String?): Pair<Boolean, Boolean> {
    if (url.isNullOrBlank()) return false to false
    val low = url.lowercase()
    val after = low.substringAfter("://", "")
    if (after.isEmpty()) return false to false
    val host = after.substringBefore('/')
    val pathAndQuery = if (after.contains('/')) "/" + after.substringAfter('/') else ""
    val hasWatchV = pathAndQuery.startsWith("/watch") && (pathAndQuery.contains("?v=") || pathAndQuery.contains("&v="))
    if (host == "music.youtube.com") {
        return false to hasWatchV
    }
    if (host == "youtube.com" || host == "www.youtube.com" || host == "m.youtube.com") {
        return (hasWatchV || pathAndQuery.startsWith("/shorts/") || pathAndQuery.startsWith("/live/")) to false
    }
    if (host == "youtu.be") {
        val hasId = pathAndQuery.length > 2 && pathAndQuery.startsWith("/") && !pathAndQuery.startsWith("/?")
        return hasId to false
    }
    return false to false
}

private fun extractSearchQueryFromUrlMobile(url: String, customEngines: List<SearchEngineItem> = emptyList()): String {
    if (url.isBlank()) return ""
    val qIdx = url.indexOf('?')
    if (qIdx < 0) return ""
    val low = url.lowercase()
    val host = NanamiCore.formatHost(url).lowercase().removePrefix("www.").removePrefix("m.")
    val isBing = (host == "bing.com" || host.endsWith(".bing.com")) &&
        (low.contains("/search") || low.contains("/images") || low.contains("/videos"))
    val isGoogle = host.contains("google.") && low.contains("/search")
    val isDdg = host == "duckduckgo.com" || host.endsWith(".duckduckgo.com")
    val isYahoo = host == "search.yahoo.com"
    val isCustom = !isBing && !isGoogle && !isDdg && !isYahoo && customEngines.any { e ->
        !e.isBuiltIn && NanamiCore.formatHost(e.urlTemplate).lowercase().removePrefix("www.").removePrefix("m.") == host
    }
    if (!isBing && !isGoogle && !isDdg && !isYahoo && !isCustom) return ""
    val keys = when {
        isYahoo -> listOf("p=")
        isCustom -> listOf("q=", "query=", "search=", "p=", "text=", "wd=")
        else -> listOf("q=")
    }
    val qs = url.substring(qIdx + 1).substringBefore('#')
    for (pair in qs.split('&')) {
        for (key in keys) {
            if (pair.startsWith(key)) {
                val decoded = runCatching { URLDecoder.decode(pair.removePrefix(key), "UTF-8") }.getOrDefault("")
                if (decoded.isNotEmpty()) return decoded
            }
        }
    }
    return ""
}

private fun findBestDomainAutocompleteMobile(typed: String, historyEntries: List<Pair<String, String>>): String {
    val q = typed.trim().lowercase()
    if (q.length < 2 || q.startsWith(":") || q.startsWith("!") || q.contains(' ') || q.contains('/') || q.contains(':')) return ""
    fun hostOf(u: String): String = NanamiCore.formatHost(u).lowercase().removePrefix("www.").removePrefix("m.")
    for ((_, u) in historyEntries) {
        val h = hostOf(u)
        if (h.contains('.') && h.startsWith(q) && h.length > q.length) return h
    }
    val popular = listOf(
        "youtube.com", "github.com", "reddit.com", "discord.com", "twitch.tv",
        "pixiv.net", "wikipedia.org", "gmail.com", "netflix.com", "spotify.com",
        "bilibili.com", "facebook.com", "instagram.com", "twitter.com", "amazon.com",
        "chatgpt.com", "claude.ai", "bing.com", "google.com"
    )
    for (pop in popular) {
        if (pop.substringBefore('.') == q) return pop
    }
    return ""
}

private suspend fun translateTextMobile(text: String, targetLang: String): String = withContext(Dispatchers.IO) {
    if (text.isBlank()) return@withContext ""
    runCatching {
        val enc = URLEncoder.encode(text, "UTF-8")
        val tl = targetLang.ifBlank { "en" }
        val conn = (URL("https://translate.googleapis.com/translate_a/single?client=gtx&sl=auto&tl=$tl&dt=t&q=$enc").openConnection() as HttpURLConnection).apply {
            connectTimeout = 6000
            readTimeout = 10000
            setRequestProperty("User-Agent", "NanamiBrowser/Rotator")
        }
        val body = conn.inputStream.bufferedReader().use { it.readText() }
        conn.disconnect()
        val root = JSONArray(body)
        val segs = root.optJSONArray(0) ?: return@runCatching text
        buildString {
            for (i in 0 until segs.length()) {
                val seg = segs.optJSONArray(i)
                val part = seg?.optString(0).orEmpty()
                append(part)
            }
        }.ifBlank { text }
    }.getOrDefault(text)
}

private fun canonicalizeAppUrlVariants(rawUrl: String): List<String> {
    val out = linkedSetOf(rawUrl)
    val uri = runCatching { Uri.parse(rawUrl) }.getOrNull() ?: return out.toList()
    val scheme = uri.scheme?.lowercase().orEmpty()
    if (scheme != "http" && scheme != "https") return out.toList()
    val host = uri.host?.lowercase().orEmpty()
    val altHost = when {
        host == "m.youtube.com" -> "www.youtube.com"
        host == "mobile.twitter.com" || host == "mobile.x.com" -> "x.com"
        host == "m.facebook.com" -> "www.facebook.com"
        host == "m.reddit.com" -> "www.reddit.com"
        host.startsWith("m.") && host.count { it == '.' } >= 2 -> "www." + host.removePrefix("m.")
        host.startsWith("mobile.") && host.count { it == '.' } >= 2 -> "www." + host.removePrefix("mobile.")
        else -> null
    }
    if (altHost != null) {
        val alt = uri.buildUpon().authority(altHost).build().toString()
        out.add(alt)
    }
    return out.toList()
}

private fun queryViewActivitiesCompat(pm: PackageManager, intent: Intent) =
    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
        pm.queryIntentActivities(intent, PackageManager.ResolveInfoFlags.of(PackageManager.MATCH_ALL.toLong()))
    } else {
        @Suppress("DEPRECATION")
        pm.queryIntentActivities(intent, PackageManager.MATCH_ALL)
    }

private fun handleExternalAppUri(context: Context, view: WebView?, rawUrl: String): Boolean {
    if (rawUrl.isBlank()) return false
    val uri = runCatching { Uri.parse(rawUrl) }.getOrNull() ?: return false
    val scheme = uri.scheme?.lowercase().orEmpty()
    if (scheme == "magnet") {
        NanamiDownloadManager.startTorrentDownload(context, rawUrl)
        return true
    }
    if (scheme == "intent") {
        val parsed = runCatching { Intent.parseUri(rawUrl, Intent.URI_INTENT_SCHEME) }.getOrNull() ?: return false
        val originalPkg = parsed.`package`
        val fallback = parsed.getStringExtra("browser_fallback_url")
        parsed.component = null
        parsed.selector = null
        parsed.addCategory(Intent.CATEGORY_BROWSABLE)
        parsed.flags = parsed.flags and (
            Intent.FLAG_GRANT_READ_URI_PERMISSION or
                Intent.FLAG_GRANT_WRITE_URI_PERMISSION or
                Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION or
                Intent.FLAG_GRANT_PREFIX_URI_PERMISSION
            ).inv()
        parsed.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)

        val exactOk = runCatching {
            context.startActivity(parsed)
            true
        }.getOrDefault(false)
        if (exactOk) return true

        if (!originalPkg.isNullOrBlank()) {
            val genericIntent = Intent(parsed).apply {
                setPackage(null)
                val dataScheme = data?.scheme?.lowercase().orEmpty()
                if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R && (dataScheme == "http" || dataScheme == "https")) {
                    addFlags(Intent.FLAG_ACTIVITY_REQUIRE_NON_BROWSER)
                }
            }
            val genericOk = runCatching {
                context.startActivity(genericIntent)
                true
            }.getOrDefault(false)
            if (genericOk) return true
        }

        if (!fallback.isNullOrBlank() &&
            (fallback.startsWith("http://", ignoreCase = true) || fallback.startsWith("https://", ignoreCase = true))) {
            if (view != null) {
                view.post { view.loadUrl(fallback) }
                return true
            }
        }

        if (!originalPkg.isNullOrBlank()) {
            val marketOk = runCatching {
                context.startActivity(
                    Intent(Intent.ACTION_VIEW, Uri.parse("market://details?id=$originalPkg"))
                        .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                )
                true
            }.getOrDefault(false)
            if (marketOk) return true
        }

        Toast.makeText(context, "No app found to open this link", Toast.LENGTH_SHORT).show()
        return false
    }

    if (scheme == "http" || scheme == "https") {
        val launched = openUrlInNativeApp(context, rawUrl)
        return launched
    }

    val ok = runCatching {
        context.startActivity(Intent(Intent.ACTION_VIEW, uri).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
        true
    }.getOrDefault(false)
    if (!ok) {
        Toast.makeText(context, "No app found to handle $scheme links", Toast.LENGTH_SHORT).show()
    }
    return ok
}

private fun openUrlInNativeApp(context: Context, rawUrl: String): Boolean {
    if (rawUrl.isBlank()) return false
    if (rawUrl.startsWith("intent://", ignoreCase = true)) {
        return handleExternalAppUri(context, null, rawUrl)
    }
    val parsed = runCatching { Uri.parse(rawUrl) }.getOrNull() ?: return false
    val scheme = parsed.scheme?.lowercase().orEmpty()
    if (scheme != "http" && scheme != "https") {
        return runCatching {
            context.startActivity(Intent(Intent.ACTION_VIEW, parsed).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
            true
        }.getOrDefault(false)
    }

    val pm = context.packageManager
    val browserProbe = Intent(Intent.ACTION_VIEW, Uri.parse("https://example.com")).apply {
        addCategory(Intent.CATEGORY_BROWSABLE)
    }
    val browserPackages = runCatching {
        queryViewActivitiesCompat(pm, browserProbe).mapNotNull { it.activityInfo?.packageName }.toMutableSet()
    }.getOrElse { mutableSetOf() }.apply {
        add(context.packageName)
    }

    for (variant in canonicalizeAppUrlVariants(rawUrl)) {
        val variantUri = runCatching { Uri.parse(variant) }.getOrNull() ?: continue
        val viewIntent = Intent(Intent.ACTION_VIEW, variantUri).apply {
            addCategory(Intent.CATEGORY_BROWSABLE)
        }
        val candidates = runCatching {
            queryViewActivitiesCompat(pm, viewIntent).filter { ri ->
                val ai = ri.activityInfo
                ai != null && ai.exported && ai.packageName !in browserPackages
            }.distinctBy { "${it.activityInfo.packageName}/${it.activityInfo.name}" }
        }.getOrDefault(emptyList())

        if (candidates.size == 1) {
            val ai = candidates[0].activityInfo
            val direct = Intent(Intent.ACTION_VIEW, variantUri).apply {
                addCategory(Intent.CATEGORY_BROWSABLE)
                addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                setClassName(ai.packageName, ai.name)
            }
            if (runCatching { context.startActivity(direct); true }.getOrDefault(false)) {
                return true
            }
        } else if (candidates.size > 1) {
            val targetIntents = candidates.map { ri ->
                Intent(Intent.ACTION_VIEW, variantUri).apply {
                    addCategory(Intent.CATEGORY_BROWSABLE)
                    addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                    setClassName(ri.activityInfo.packageName, ri.activityInfo.name)
                }
            }
            val chooser = Intent.createChooser(targetIntents.first(), "Open in app").apply {
                addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                if (targetIntents.size > 1) {
                    putExtra(Intent.EXTRA_INITIAL_INTENTS, targetIntents.drop(1).toTypedArray())
                }
            }
            if (runCatching { context.startActivity(chooser); true }.getOrDefault(false)) {
                return true
            }
        }
    }

    return runCatching {
        val fallbackIntent = Intent(Intent.ACTION_VIEW, parsed).apply {
            addCategory(Intent.CATEGORY_BROWSABLE)
            addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                addFlags(Intent.FLAG_ACTIVITY_REQUIRE_NON_BROWSER)
            }
        }
        context.startActivity(fallbackIntent)
        true
    }.getOrDefault(false)
}

private fun escapeHtml(s: String): String =
    s.replace("&", "&amp;")
        .replace("<", "&lt;")
        .replace(">", "&gt;")
        .replace("\"", "&quot;")

private fun buildNanamiErrorPageHtml(
    isSignalError: Boolean,
    title: String,
    detail: String,
    errorCode: String,
    failedUrl: String
): String {
    val imgFile = if (isSignalError) "nami_error_signal.png" else "nami_error_confused.png"
    val host = NanamiCore.formatHost(failedUrl)
    val safeTitle = escapeHtml(title)
    val safeDetail = escapeHtml(detail)
    val safeCode = escapeHtml(errorCode)
    val safeHost = escapeHtml(host)
    val safeUrl = escapeHtml(failedUrl)
    return """<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8" />
<meta name="viewport" content="width=device-width, initial-scale=1, maximum-scale=1, minimum-scale=1, user-scalable=no" />
<title>$safeTitle</title>
<style>
  html, body {
    margin: 0; min-height: 100%; background: #0d0e12; color: #f5f6fa;
    font-family: system-ui, -apple-system, sans-serif;
    display: flex; align-items: center; justify-content: center; user-select: none;
    touch-action: pan-y;
  }
  .wrap { max-width: 420px; width: 100%; padding: 28px 22px; text-align: center; }
  .nami-img { width: 164px; height: 164px; object-fit: contain; margin-bottom: 16px; }
  h1 { margin: 0 0 8px; font-size: 20px; font-weight: 600; color: #f5f6fa; }
  .detail { margin: 0 0 14px; font-size: 14px; line-height: 1.5; color: #a6aec2; }
  .host { color: #dbe4ff; font-weight: 500; word-break: break-word; }
  .err-pill {
    display: inline-block; margin: 0 0 22px; padding: 6px 12px; border-radius: 10px;
    background: #191b22; border: 1px solid #262934; color: #8f98ae;
    font-family: monospace; font-size: 12px; user-select: text;
  }
  a.btn {
    display: inline-block; text-decoration: none; border-radius: 14px; padding: 11px 24px;
    background: #3e91ff; color: #ffffff; font-size: 14px; font-weight: 600;
  }
</style>
</head>
<body>
  <div class="wrap">
    <img class="nami-img" src="file:///android_asset/$imgFile" alt="Nami" />
    <h1>$safeTitle</h1>
    <p class="detail">$safeDetail${if (safeHost.isNotEmpty()) "<br /><span class=\"host\">$safeHost</span>" else ""}</p>
    <div class="err-pill">$safeCode</div><br />
    ${if (safeUrl.isNotEmpty()) "<a class=\"btn\" href=\"$safeUrl\">Try again</a>" else ""}
  </div>
</body>
</html>"""
}

private fun buildStartPageHtml(isTablet: Boolean): String {
    val hint = if (isTablet) {
        "Open a site by clicking on the address button"
    } else {
        "Two-finger tap anywhere to open menu"
    }
    return """<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8" />
<meta name="viewport" content="width=device-width, initial-scale=1, maximum-scale=1, minimum-scale=1, user-scalable=no" />
<title>Nanami Browser</title>
<style>
  html, body {
    margin: 0; height: 100%; background: #000000; color: #ffffff;
    font-family: system-ui, -apple-system, sans-serif;
    display: flex; align-items: center; justify-content: center;
    padding: 0 24px; text-align: center; user-select: none;
    touch-action: manipulation; overflow: hidden;
  }
  p { margin: 0; font-size: 15px; color: #ffffff; opacity: 0.90; }
</style>
</head>
<body><p>$hint</p></body>
</html>"""
}

@SuppressLint("SetJavaScriptEnabled")
@Composable
fun NanamiBrowserScreen(
    initialUrl: String?,
    onOpenNewWindow: (String?) -> Unit,
    onOpenDefaultSettings: () -> Unit,
    onTitleChanged: (String) -> Unit,
    useBuiltinFont: Boolean = false,
    onToggleBuiltinFont: (Boolean) -> Unit = {}
) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val config = LocalConfiguration.current
    val isTablet = config.smallestScreenWidthDp >= 600

    var webViewRef by remember { mutableStateOf<WebView?>(null) }
    var currentUrl by remember { mutableStateOf(initialUrl.orEmpty()) }
    val activePageUrlRef = remember { AtomicReference(initialUrl.orEmpty()) }
    var currentTitle by remember { mutableStateOf("") }
    var lastFailedUrl by remember { mutableStateOf("") }
    var lastErrorHtml by remember { mutableStateOf("") }
    var isShowingErrorPage by remember { mutableStateOf(false) }
    var isStartPage by remember { mutableStateOf(initialUrl.isNullOrBlank()) }
    var activeLocalPdfUri by remember { mutableStateOf<String?>(null) }
    var webViewUnavailable by remember {
        mutableStateOf(runCatching { WebViewCompat.getCurrentWebViewPackage(context) == null }.getOrDefault(false))
    }
    val localDocLoadGen = remember { AtomicInteger(0) }
    var isLoading by remember { mutableStateOf(false) }
    var loadProgress by remember { mutableIntStateOf(0) }
    var canGoBack by remember { mutableStateOf(false) }
    var canGoForward by remember { mutableStateOf(false) }

    // On tablet: persistent sidebar mirroring desktop. On phone: hidden fullscreen until two-finger tap.
    var mobileRailOpen by remember { mutableStateOf(false) }
    var spotlightVisible by remember { mutableStateOf(false) }
    var activeDrawer by remember { mutableStateOf(ActiveDrawer.None) }
    var blockedOnPage by remember { mutableIntStateOf(0) }
    val prefs = remember { context.getSharedPreferences("nanami_browser", Context.MODE_PRIVATE) }
    var devicePresetIdx by remember { mutableIntStateOf(prefs.getInt("device_preset_idx", 0).coerceIn(0, DEVICE_PRESETS.lastIndex)) }
    var browserPresetIdx by remember { mutableIntStateOf(prefs.getInt("browser_preset_idx", 0).coerceIn(0, BROWSER_PRESETS.lastIndex)) }
    var desktopSiteMode by remember { mutableStateOf(false) }
    var lanSyncEnabled by remember { mutableStateOf(prefs.getBoolean("lan_sync_enabled", true)) }
    var youtubeAdblockEnabled by remember { mutableStateOf(prefs.getBoolean("youtube_adblock_enabled", true)) }
    var antiAdblockStealthEnabled by remember { mutableStateOf(prefs.getBoolean("anti_adblock_stealth", true)) }
    var skipTimersEnabled by remember { mutableStateOf(prefs.getBoolean("skip_timers", false)) }
    var alwaysFocusEnabled by remember { mutableStateOf(prefs.getBoolean("always_in_focus", false)) }
    var sidebarOnRight by remember { mutableStateOf(prefs.getBoolean("sidebar_on_right", false)) }
    var searchEngines by remember { mutableStateOf(loadSearchEnginesMobile(prefs)) }
    var activeSearchEngineId by remember { mutableStateOf(prefs.getString("active_search_engine_id", "bing").orEmpty().ifBlank { "bing" }) }
    var settingsSearchEngineMode by remember { mutableStateOf(false) }
    val activeSearchEngine = remember(searchEngines, activeSearchEngineId) {
        (searchEngines.firstOrNull { it.id == activeSearchEngineId } ?: searchEngines.first()).also { eng ->
            NanamiCore.setSearchEngine(eng.name, eng.urlTemplate)
        }
    }
    LaunchedEffect(activeSearchEngine) {
        NanamiCore.setSearchEngine(activeSearchEngine.name, activeSearchEngine.urlTemplate)
    }
    val youtubeAdblockRef = remember { AtomicBoolean(youtubeAdblockEnabled) }
    val antiAdblockStealthRef = remember { AtomicBoolean(antiAdblockStealthEnabled) }
    SideEffect {
        youtubeAdblockRef.set(youtubeAdblockEnabled)
        antiAdblockStealthRef.set(antiAdblockStealthEnabled)
    }
    val translateGen = remember { AtomicInteger(0) }
    var translateTargetLang by remember { mutableStateOf(prefs.getString("translate_target_lang", "en").orEmpty().ifBlank { "en" }) }
    val translateTargetLangRef = remember { AtomicReference(translateTargetLang) }
    val useOsAutofillRef = remember { AtomicBoolean(false) }
    var isPageTranslated by remember { mutableStateOf(false) }
    var autoTranslateSites by remember { mutableStateOf(prefs.getStringSet("auto_translate_sites", emptySet())?.toSet() ?: emptySet()) }
    var customFullscreenView by remember { mutableStateOf<View?>(null) }
    var customFullscreenCallback by remember { mutableStateOf<WebChromeClient.CustomViewCallback?>(null) }
    var stableStatus by remember { mutableStateOf("Install latest stable release") }
    var pendingStableUrl by remember { mutableStateOf<String?>(null) }
    var rotatorStatus by remember { mutableStateOf("Install latest testing build") }
    var pendingRotatorUrl by remember { mutableStateOf<String?>(null) }

    var historyList by remember { mutableStateOf(loadHistoryFromPrefs(context)) }
    var userScripts by remember { mutableStateOf(loadScriptsFromPrefs(context)) }
    var editingScript by remember { mutableStateOf<UserScriptItem?>(null) }

    var savedPasswords by remember { mutableStateOf(loadPasswordsFromPrefs(context)) }
    var useOsAutofill by remember { mutableStateOf(prefs.getBoolean("autofill_use_os", false)) }
    SideEffect {
        translateTargetLangRef.set(translateTargetLang)
        useOsAutofillRef.set(useOsAutofill)
    }
    var passwordsRevealed by remember { mutableStateOf(false) }
    var passwordSearch by remember { mutableStateOf("") }
    var passwordSyncMode by remember { mutableStateOf(false) }
    var passwordOptionsMode by remember { mutableStateOf(false) }
    var downloadsOptionsMode by remember { mutableStateOf(false) }
    var shieldOptionsMode by remember { mutableStateOf(false) }
    var updatingFilters by remember { mutableStateOf(false) }
    var pendingDownloadPrompt by remember { mutableStateOf<PendingDownloadPromptState?>(null) }
    var pendingDownloadFilenameInput by remember { mutableStateOf("") }
    var editingPassword by remember { mutableStateOf<SavedPasswordItem?>(null) }
    var pendingSaveCred by remember { mutableStateOf<SavedPasswordItem?>(null) }
    var pendingNewWindowUrl by remember { mutableStateOf<String?>(null) }
    var pendingSitePermRequest by remember { mutableStateOf<PermissionRequest?>(null) }
    var pendingGeoRequest by remember { mutableStateOf<Pair<String, GeolocationPermissions.Callback>?>(null) }
    var pendingRuntimePermAction by remember { mutableStateOf<((Map<String, Boolean>) -> Unit)?>(null) }
    val runtimePermLauncher = rememberLauncherForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) { grants ->
        val act = pendingRuntimePermAction
        pendingRuntimePermAction = null
        act?.invoke(grants)
    }
    var showWhatsNew by remember { mutableStateOf(prefs.getInt("whats_new_dismissed_code", 0) < BuildConfig.VERSION_CODE) }
    var showFindBar by remember { mutableStateOf(false) }
    var findQuery by remember { mutableStateOf("") }
    var findCurrent by remember { mutableIntStateOf(0) }
    var findTotal by remember { mutableIntStateOf(0) }
    val findFocusRequester = remember { FocusRequester() }
    var pendingSaveIsUpdate by remember { mutableStateOf(false) }
    var pendingConfirm by remember { mutableStateOf<ConfirmActionState?>(null) }
    var bingUiUpdating by remember { mutableStateOf(false) }
    var navJumpTitle by remember { mutableStateOf<String?>(null) }
    var navJumpEntries by remember { mutableStateOf<List<NavHistoryJumpEntry>>(emptyList()) }

    LaunchedEffect(activeDrawer) {
        if (activeDrawer != ActiveDrawer.Settings) {
            settingsSearchEngineMode = false
        }
        if (activeDrawer != ActiveDrawer.Downloads) {
            downloadsOptionsMode = false
        }
        if (activeDrawer != ActiveDrawer.Shield) {
            shieldOptionsMode = false
        }
        if (activeDrawer != ActiveDrawer.Passwords) {
            passwordsRevealed = false
            passwordSyncMode = false
            passwordOptionsMode = false
            withContext(Dispatchers.IO) {
                runCatching { NanamiCore.vaultShareStop() }
                runCatching { NanamiCore.vaultReceiveStop() }
            }
        }
    }

    LaunchedEffect(passwordSyncMode) {
        if (!passwordSyncMode) {
            withContext(Dispatchers.IO) {
                runCatching { NanamiCore.vaultShareStop() }
                runCatching { NanamiCore.vaultReceiveStop() }
            }
        }
    }

    LaunchedEffect(bingUiUpdating) {
        if (bingUiUpdating) {
            delay(2000)
            bingUiUpdating = false
        }
    }

    fun openNavHistoryJump(forward: Boolean) {
        val list = webViewRef?.copyBackForwardList() ?: return
        val cur = list.currentIndex
        val items = mutableListOf<NavHistoryJumpEntry>()
        if (!forward) {
            for (i in (cur - 1) downTo 0) {
                val item = list.getItemAtIndex(i) ?: continue
                val u = item.url.orEmpty()
                if (u.isBlank() || u == "about:blank" || u.startsWith("data:")) continue
                val host = NanamiCore.formatHost(u).ifBlank { u }
                val title = item.title?.takeIf { it.isNotBlank() } ?: host
                items.add(NavHistoryJumpEntry(title = title, host = host, steps = i - cur))
            }
        } else {
            for (i in (cur + 1) until list.size) {
                val item = list.getItemAtIndex(i) ?: continue
                val u = item.url.orEmpty()
                if (u.isBlank() || u == "about:blank" || u.startsWith("data:")) continue
                val host = NanamiCore.formatHost(u).ifBlank { u }
                val title = item.title?.takeIf { it.isNotBlank() } ?: host
                items.add(NavHistoryJumpEntry(title = title, host = host, steps = i - cur))
            }
        }
        if (items.isEmpty()) return
        mobileRailOpen = false
        activeDrawer = ActiveDrawer.None
        navJumpTitle = if (forward) "Forward history" else "Back history"
        navJumpEntries = items
    }
    val pageAutofillCreds = remember { mutableStateListOf<SavedPasswordItem>() }
    val mainHandler = remember { Handler(Looper.getMainLooper()) }

    fun pushAutofillForPage(
        wv: WebView?,
        url: String?,
        creds: List<SavedPasswordItem> = savedPasswords,
        osMode: Boolean = useOsAutofill
    ) {
        pageAutofillCreds.clear()
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O && wv != null) {
            wv.importantForAutofill = if (osMode) View.IMPORTANT_FOR_AUTOFILL_YES else View.IMPORTANT_FOR_AUTOFILL_NO_EXCLUDE_DESCENDANTS
        }
        if (wv == null || url.isNullOrBlank() || isStartPage || isShowingErrorPage) return
        if (!(url.startsWith("http://") || url.startsWith("https://"))) return
        wv.evaluateJavascript("window.__nanamiUseOsAutofill = $osMode;", null)
        if (osMode) {
            wv.evaluateJavascript(ANDROID_AUTOFILL_INIT_JS, null)
            wv.evaluateJavascript("if (window.__nanamiAutofill) { window.__nanamiAutofill.setEnabled(false); window.__nanamiAutofill.setAccounts([]); }", null)
            return
        }
        val matched = creds.filter { credentialMatchesPageUrl(it, url) }
        pageAutofillCreds.addAll(matched)
        val arrJson = buildString {
            append('[')
            matched.forEachIndexed { i, c ->
                if (i > 0) append(',')
                val site = c.siteName.ifBlank { extractRegistrableDomain(c.url) }
                append("{id:").append(i)
                    .append(",site:'").append(escapeJs(site))
                    .append("',user:'").append(escapeJs(c.username)).append("'}")
            }
            append(']')
        }
        wv.evaluateJavascript(ANDROID_AUTOFILL_INIT_JS, null)
        wv.evaluateJavascript("if (window.__nanamiAutofill) { window.__nanamiAutofill.setEnabled(true); window.__nanamiAutofill.setAccounts($arrJson); }", null)
    }

    val csvImportLauncher = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri != null) {
            val snapshot = savedPasswords
            scope.launch {
                val (updated, added) = withContext(Dispatchers.IO) {
                    importPasswordsCsvFromUri(context, uri, snapshot)
                }
                savedPasswords = updated
                pushAutofillForPage(webViewRef, currentUrl, updated)
                Toast.makeText(context, "Imported $added login(s)", Toast.LENGTH_SHORT).show()
            }
        }
    }

    val csvExportLauncher = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument("text/csv")) { uri ->
        if (uri != null && passwordsRevealed) {
            val snapshot = savedPasswords
            scope.launch {
                val exported = withContext(Dispatchers.IO) {
                    exportPasswordsCsvToUri(context, uri, snapshot)
                }
                val msg = if (exported >= 0) "Exported $exported login(s)" else "Could not export passwords"
                Toast.makeText(context, msg, Toast.LENGTH_SHORT).show()
            }
        }
    }

    val downloadFolderPickerLauncher = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocumentTree()) { treeUri ->
        if (treeUri != null) {
            NanamiDownloadManager.setCustomDownloadFolder(context, treeUri)
            Toast.makeText(context, "Downloads location updated", Toast.LENGTH_SHORT).show()
        }
    }

    val saveDownloadPickerLauncher = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument("*/*")) { destUri ->
        val pending = pendingDownloadPrompt
        if (destUri != null && pending != null) {
            pendingDownloadPrompt = null
            val pickedName = NanamiDownloadManager.resolveDisplayNameForUri(context, destUri)
                .ifBlank { pendingDownloadFilenameInput.trim().ifBlank { pending.suggestedFilename } }
            NanamiDownloadManager.startDownload(
                context = context,
                url = pending.url,
                suggestedFilename = pickedName,
                mimeType = pending.mimeType,
                userAgent = pending.userAgent,
                cookieHeader = pending.cookieHeader,
                autoOpenWhenDone = pickedName.endsWith(".apk", ignoreCase = true),
                sourcePageUrl = pending.sourcePageUrl,
                customDestUri = destUri.toString(),
                hasCustomFilename = true
            )
            activeDrawer = ActiveDrawer.Downloads
        }
    }

    var pendingFileUploadCallback by remember { mutableStateOf<ValueCallback<Array<Uri>>?>(null) }
    val webFileUploadLauncher = rememberLauncherForActivityResult(ActivityResultContracts.StartActivityForResult()) { result ->
        val cb = pendingFileUploadCallback
        pendingFileUploadCallback = null
        if (cb == null) return@rememberLauncherForActivityResult
        val uris: Array<Uri>? = if (result.resultCode == Activity.RESULT_OK) {
            val data = result.data
            val clip = data?.clipData
            if (clip != null && clip.itemCount > 0) {
                Array(clip.itemCount) { i -> clip.getItemAt(i).uri }
            } else {
                data?.data?.let { arrayOf(it) }
            }
        } else {
            null
        }
        cb.onReceiveValue(uris)
    }

    DisposableEffect(Unit) {
        onDispose {
            pendingFileUploadCallback?.onReceiveValue(null)
            pendingFileUploadCallback = null
            runCatching { pendingSitePermRequest?.deny() }
            pendingSitePermRequest = null
            pendingGeoRequest?.let { (origin, cb) -> runCatching { cb.invoke(origin, false, false) } }
            pendingGeoRequest = null
            runCatching { NanamiCore.vaultShareStop() }
            runCatching { NanamiCore.vaultReceiveStop() }
        }
    }

    fun fillPasswordIntoPage(item: SavedPasswordItem) {
        val wv = webViewRef ?: return
        wv.evaluateJavascript(ANDROID_AUTOFILL_INIT_JS, null)
        val js = "(() => { const u = '${escapeJs(item.username)}'; const p = '${escapeJs(item.password)}'; if (window.__nanamiAutofill) { window.__nanamiAutofill.fill(u, p); } })();"
        wv.evaluateJavascript(js, null)
        activeDrawer = ActiveDrawer.None
        Toast.makeText(context, "Filled login for ${item.siteName}", Toast.LENGTH_SHORT).show()
    }

    fun copyPasswordToClipboard(item: SavedPasswordItem) {
        val cm = context.getSystemService(Context.CLIPBOARD_SERVICE) as? ClipboardManager
        cm?.setPrimaryClip(ClipData.newPlainText("Password", item.password))
        Toast.makeText(context, "Copied password for ${item.siteName}", Toast.LENGTH_SHORT).show()
    }

    val runningScriptsCount = remember(currentUrl, isStartPage, userScripts) {
        if (isStartPage || currentUrl.isBlank()) 0
        else userScripts.count { it.enabled && scriptMatchesUrl(it, currentUrl) }
    }

    val downloadsList by NanamiDownloadManager.downloads.collectAsState()
    val seedTorrentsOnWifi by NanamiDownloadManager.seedTorrentsOnWifi.collectAsState()
    val singleNodeDownload by NanamiDownloadManager.singleNodeDownload.collectAsState()
    val askDownloadLocation by NanamiDownloadManager.askDownloadLocation.collectAsState()
    val customDownloadTreeUri by NanamiDownloadManager.customDownloadTreeUri.collectAsState()
    val downloadFolderLabel by NanamiDownloadManager.downloadFolderLabel.collectAsState()
    val onWifiNetwork by NanamiDownloadManager.onWifiNetwork.collectAsState()
    var recaptureTargetId by remember { mutableStateOf<Int?>(null) }
    var recaptureTargetName by remember { mutableStateOf("") }
    var askedDownloadNotifPerm by remember { mutableStateOf(false) }
    val hasActiveDownloads = remember(downloadsList) {
        downloadsList.any { it.status == AndroidDownloadStatus.Connecting || it.status == AndroidDownloadStatus.Downloading }
    }

    fun maybeRequestDownloadNotificationPerm() {
        if (askedDownloadNotifPerm || Build.VERSION.SDK_INT < Build.VERSION_CODES.TIRAMISU) return
        if (context.checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) == PackageManager.PERMISSION_GRANTED) {
            askedDownloadNotifPerm = true
            return
        }
        if (pendingRuntimePermAction != null) return
        askedDownloadNotifPerm = true
        runtimePermLauncher.launch(arrayOf(Manifest.permission.POST_NOTIFICATIONS))
    }

    LaunchedEffect(Unit) {
        NanamiDownloadManager.ensureLoaded(context)
        NanamiCore.syncSetEnabled(lanSyncEnabled)
        NanamiCore.syncStart(Build.MODEL ?: "Android", "Android")
        withContext(Dispatchers.IO) {
            loadOrFetchAndroidFilters(context, forceDownload = false)
        }
    }

    fun setWebViewZoomAllowed(wv: WebView?, allow: Boolean) {
        wv?.settings?.apply {
            setSupportZoom(allow)
            builtInZoomControls = allow
            displayZoomControls = false
        }
    }

    fun loadStartPage(wv: WebView?) {
        activeLocalPdfUri = null
        isStartPage = true
        isShowingErrorPage = false
        lastFailedUrl = ""
        lastErrorHtml = ""
        currentUrl = ""
        activePageUrlRef.set("")
        blockedOnPage = 0
        isPageTranslated = false
        translateGen.incrementAndGet()
        onTitleChanged("Nanami Browser")
        setWebViewZoomAllowed(wv, false)
        wv?.setBackgroundColor(android.graphics.Color.BLACK)
        wv?.loadDataWithBaseURL("about:blank", buildStartPageHtml(isTablet), "text/html", "UTF-8", null)
    }

    LaunchedEffect(isTablet) {
        if (isStartPage && webViewRef != null) {
            loadStartPage(webViewRef)
        }
    }

    fun effectiveUserAgentForUrl(url: String?): String {
        val effDevice = if (desktopSiteMode) 1 else devicePresetIdx
        val effBrowser = if (isGoogleAuthUrl(url)) 1 else browserPresetIdx
        return composeUserAgent(effDevice, effBrowser)
    }

    fun applyEffectiveUserAgent(reloadPage: Boolean) {
        webViewRef?.settings?.apply {
            userAgentString = effectiveUserAgentForUrl(currentUrl)
            useWideViewPort = true
            loadWithOverviewMode = true
        }
        if (reloadPage && !isStartPage) {
            if (isShowingErrorPage && lastFailedUrl.isNotBlank()) webViewRef?.loadUrl(lastFailedUrl)
            else webViewRef?.reload()
        }
    }

    fun closeLocalPdfViewer() {
        activeLocalPdfUri = null
        val wv = webViewRef
        val prevUrl = wv?.url.orEmpty()
        if (prevUrl.startsWith("http://", ignoreCase = true) ||
            prevUrl.startsWith("https://", ignoreCase = true) ||
            (prevUrl.startsWith("file://", ignoreCase = true) && !prevUrl.startsWith("file:///android_asset/", ignoreCase = true))
        ) {
            isStartPage = false
            currentUrl = prevUrl
            activePageUrlRef.set(prevUrl)
            val prevTitle = wv?.title?.takeIf { it.isNotBlank() } ?: NanamiCore.formatHost(prevUrl)
            currentTitle = prevTitle
            onTitleChanged(prevTitle)
        } else {
            loadStartPage(wv)
        }
    }

    fun loadUrlOrLocalDocument(wv: WebView?, rawUrl: String) {
        val url = if ((rawUrl.startsWith("http://") || rawUrl.startsWith("https://")) && rawUrl.contains("&amp;")) {
            rawUrl.replace("&amp;", "&")
        } else {
            rawUrl
        }
        val gen = localDocLoadGen.incrementAndGet()
        isStartPage = false
        isShowingErrorPage = false
        currentUrl = url
        activePageUrlRef.set(url)
        blockedOnPage = 0
        mobileRailOpen = false

        val isLocalScheme = url.startsWith("content://", ignoreCase = true) ||
            (url.startsWith("file://", ignoreCase = true) && !url.startsWith("file:///android_asset/", ignoreCase = true))

        if (isLocalScheme) {
            isLoading = true
            scope.launch {
                val (isPdf, docName, contentHtmlPair) = withContext(Dispatchers.IO) {
                    val name = resolveLocalDocDisplayName(context, url)
                    val pdf = isLocalPdfUriMobile(context, url)
                    val htmlPair = if (!pdf && url.startsWith("content://", ignoreCase = true)) {
                        runCatching {
                            val uri = Uri.parse(url)
                            val mime = context.contentResolver.getType(uri)?.substringBefore(';')?.trim()
                                ?.takeIf { it.isNotBlank() && it != "application/octet-stream" }
                                ?: if (name.endsWith(".xhtml", ignoreCase = true)) "application/xhtml+xml" else "text/html"
                            val bytes = context.contentResolver.openInputStream(uri)?.use { inp ->
                                val maxBytes = 10 * 1024 * 1024
                                val out = java.io.ByteArrayOutputStream()
                                val buf = ByteArray(16 * 1024)
                                var total = 0
                                while (total < maxBytes) {
                                    val n = inp.read(buf, 0, minOf(buf.size, maxBytes - total))
                                    if (n <= 0) break
                                    out.write(buf, 0, n)
                                    total += n
                                }
                                out.toByteArray()
                            } ?: return@runCatching null
                            val charset = when {
                                bytes.size >= 2 && bytes[0] == 0xFF.toByte() && bytes[1] == 0xFE.toByte() -> Charsets.UTF_16LE
                                bytes.size >= 2 && bytes[0] == 0xFE.toByte() && bytes[1] == 0xFF.toByte() -> Charsets.UTF_16BE
                                else -> Charsets.UTF_8
                            }
                            mime to bytes.toString(charset)
                        }.getOrNull()
                    } else null
                    Triple(pdf, name, htmlPair)
                }
                if (localDocLoadGen.get() != gen) return@launch
                currentTitle = docName
                onTitleChanged(docName)
                if (isPdf) {
                    activeLocalPdfUri = url
                    isLoading = false
                } else {
                    activeLocalPdfUri = null
                    setWebViewZoomAllowed(wv, true)
                    wv?.setBackgroundColor(android.graphics.Color.WHITE)
                    if (contentHtmlPair != null) {
                        wv?.loadDataWithBaseURL(url, contentHtmlPair.second, contentHtmlPair.first, "UTF-8", url)
                    } else {
                        wv?.loadUrl(url)
                    }
                }
            }
            return
        }

        activeLocalPdfUri = null
        setWebViewZoomAllowed(wv, true)
        wv?.settings?.userAgentString = effectiveUserAgentForUrl(url)
        wv?.loadUrl(url)
    }

    fun navigate(rawUrl: String) {
        loadUrlOrLocalDocument(webViewRef, rawUrl)
    }

    fun handleSubmit(rawInput: String, openInNewWindow: Boolean) {
        spotlightVisible = false
        mobileRailOpen = false
        val resolved = NanamiCore.resolveInput(rawInput)
        if (resolved.kind == "command") {
            when (resolved.url) {
                "nanami://command/default" -> { onOpenDefaultSettings(); return }
                "nanami://command/new" -> { onOpenNewWindow(null); return }
                "nanami://command/home" -> { loadStartPage(webViewRef); return }
                "nanami://command/reload" -> { webViewRef?.reload(); return }
            }
        }
        if (resolved.url.startsWith("magnet:", ignoreCase = true)) {
            NanamiDownloadManager.startTorrentDownload(context, resolved.url)
            activeDrawer = ActiveDrawer.Downloads
            return
        }
        if (openInNewWindow) onOpenNewWindow(resolved.url) else navigate(resolved.url)
    }

    fun checkUpdateChannel(rotator: Boolean) {
        val readyUrl = if (rotator) pendingRotatorUrl else pendingStableUrl
        if (readyUrl != null) {
            if (rotator) {
                pendingRotatorUrl = null
                rotatorStatus = "Downloading rotator..."
            } else {
                pendingStableUrl = null
                stableStatus = "Downloading stable..."
            }
            val fileName = if (rotator) "NanamiBrowser-rotator.apk" else "NanamiBrowser-stable.apk"
            NanamiDownloadManager.startDownload(
                context = context,
                url = readyUrl,
                suggestedFilename = fileName,
                mimeType = "application/vnd.android.package-archive",
                userAgent = composeUserAgent(if (desktopSiteMode) 1 else devicePresetIdx, browserPresetIdx),
                cookieHeader = CookieManager.getInstance().getCookie(readyUrl).orEmpty(),
                autoOpenWhenDone = true
            )
            activeDrawer = ActiveDrawer.Downloads
            return
        }
        if (rotator) rotatorStatus = "Checking rotator..." else stableStatus = "Checking stable..."
        val primaryTag = if (rotator) "android-webview-rotator" else "android-webview-stable"
        val legacyTag = if (rotator) "nanami-browser-rotator" else "nanami-browser-stable"
        val baseReleaseUrl = "https://github.com/JmDemisana/nanami-browser/releases/download/"
        scope.launch {
            val result = withContext(Dispatchers.IO) {
                fun fetchManifest(urlStr: String): JSONObject? = runCatching {
                    val conn = URL(urlStr).openConnection() as HttpURLConnection
                    try {
                        conn.connectTimeout = 8000
                        conn.readTimeout = 8000
                        conn.instanceFollowRedirects = true
                        val body = conn.inputStream.bufferedReader().use { it.readText() }
                        JSONObject(body)
                    } finally {
                        conn.disconnect()
                    }
                }.getOrNull()
                val cb = "?t=${System.currentTimeMillis()}"
                fetchManifest("$baseReleaseUrl$primaryTag/update.json$cb")
                    ?: fetchManifest("$baseReleaseUrl$legacyTag/update.json$cb")
            }
            if (result == null) {
                if (rotator) rotatorStatus = "Could not reach rotator (${BuildConfig.BUILD_LABEL})"
                else stableStatus = "No stable release found yet"
            } else {
                val remoteCode = result.optInt("buildCode", 0)
                val remoteLabel = result.optString("buildLabel", "Build $remoteCode")
                val apkUrl = result.optString("androidUrl", "")
                val onRotatorBuild = BuildConfig.BUILD_LABEL.startsWith("Rotator", ignoreCase = true)
                fun rotatorSeq(label: String): Int =
                    label.substringAfterLast('-', "").trim().toIntOrNull() ?: 0
                val canInstall = if (rotator) {
                    apkUrl.isNotBlank() && (
                        !onRotatorBuild ||
                            remoteCode > BuildConfig.VERSION_CODE ||
                            (remoteCode == BuildConfig.VERSION_CODE && rotatorSeq(remoteLabel) > rotatorSeq(BuildConfig.BUILD_LABEL))
                        )
                } else {
                    remoteCode > 0 && apkUrl.isNotBlank() && (
                        onRotatorBuild || remoteCode > BuildConfig.VERSION_CODE
                        )
                }
                if (canInstall) {
                    val olderNote = if (remoteCode < BuildConfig.VERSION_CODE) " (reinstall if older)" else ""
                    if (rotator) {
                        pendingRotatorUrl = apkUrl
                        rotatorStatus = "Tap to install $remoteLabel$olderNote"
                    } else {
                        pendingStableUrl = apkUrl
                        stableStatus = "Tap to install $remoteLabel$olderNote"
                    }
                } else {
                    if (rotator) rotatorStatus = "Up to date (${BuildConfig.BUILD_LABEL})"
                    else stableStatus = "Up to date ($remoteLabel)"
                }
            }
        }
    }

    fun setPageTranslateEnabled(enable: Boolean) {
        val wv = webViewRef ?: return
        if (isStartPage) return
        translateGen.incrementAndGet()
        if (!enable) {
            isPageTranslated = false
            wv.evaluateJavascript(
                "(() => { if (window.__nanamiTrObs) { try { window.__nanamiTrObs.disconnect(); } catch {} window.__nanamiTrObs = null; } if (window.__nanamiOrigNodes) { for (const item of window.__nanamiOrigNodes) { try { item.node.nodeValue = item.orig; } catch {} } window.__nanamiOrigNodes = null; } })();",
                null
            )
            return
        }
        isPageTranslated = true
        val js = """(() => {
            if (!document.body || !window.NanamiTranslate) return;
            if (window.__nanamiTrObs) { try { window.__nanamiTrObs.disconnect(); } catch {} }
            const skip = new Set(['SCRIPT','STYLE','NOSCRIPT','CODE','PRE','TEXTAREA','SVG']);
            const seen = new WeakSet();
            window.__nanamiOrigNodes = [];
            window.__nanamiBatches = [];
            const queueNodes = (root) => {
                if (!root) return;
                const walker = document.createTreeWalker(root, NodeFilter.SHOW_TEXT);
                const entries = [];
                let n;
                while ((n = walker.nextNode())) {
                    if (seen.has(n)) continue;
                    const p = n.parentElement;
                    if (!p || skip.has(p.tagName) || p.isContentEditable) continue;
                    const val = n.nodeValue || '';
                    if (val.trim().length < 2) continue;
                    seen.add(n);
                    const rec = { node: n, orig: val };
                    window.__nanamiOrigNodes.push(rec);
                    entries.push(rec);
                    if (entries.length >= 500) break;
                }
                let batch = [], chars = 0;
                const flush = () => {
                    if (!batch.length) return;
                    const idx = window.__nanamiBatches.length;
                    window.__nanamiBatches.push(batch);
                    const payload = batch.map(e => e.orig.replace(/\n+/g, ' ').trim()).join('\n|||\n');
                    window.NanamiTranslate.translateBatch(idx, payload);
                    batch = []; chars = 0;
                };
                for (const e of entries) {
                    if (batch.length >= 20 || (chars + e.orig.length > 900 && batch.length > 0)) flush();
                    batch.push(e); chars += e.orig.length + 6;
                }
                flush();
            };
            window.__nanamiApplyTr = (idx, text) => {
                const list = window.__nanamiBatches && window.__nanamiBatches[idx];
                if (!list || !text) return;
                const parts = text.split(/\s*\|\|\|\s*/);
                for (let i = 0; i < list.length && i < parts.length; i++) {
                    if (parts[i] && parts[i].trim()) list[i].node.nodeValue = parts[i];
                }
            };
            queueNodes(document.body);
            let t = null;
            const obs = new MutationObserver(() => {
                if (t) clearTimeout(t);
                t = setTimeout(() => { t = null; if (window.__nanamiOrigNodes && window.__nanamiOrigNodes.length < 2000) queueNodes(document.body); }, 450);
            });
            obs.observe(document.body, { childList: true, subtree: true });
            window.__nanamiTrObs = obs;
        })();"""
        wv.evaluateJavascript(js, null)
    }

    fun exitFullscreenCustomView() {
        val cb = customFullscreenCallback
        customFullscreenView = null
        customFullscreenCallback = null
        cb?.onCustomViewHidden()
        findActivity(context)?.let { act ->
            act.requestedOrientation = ActivityInfo.SCREEN_ORIENTATION_UNSPECIFIED
            WindowCompat.getInsetsController(act.window, act.window.decorView).show(WindowInsetsCompat.Type.systemBars())
        }
    }

    BackHandler(
        enabled = customFullscreenView != null ||
            pendingConfirm != null ||
            pendingDownloadPrompt != null ||
            navJumpTitle != null ||
            pendingSitePermRequest != null ||
            pendingGeoRequest != null ||
            pendingNewWindowUrl != null ||
            pendingSaveCred != null ||
            editingPassword != null ||
            editingScript != null ||
            showFindBar ||
            spotlightVisible ||
            activeDrawer != ActiveDrawer.None ||
            (!isTablet && mobileRailOpen) ||
            activeLocalPdfUri != null ||
            canGoBack ||
            recaptureTargetId != null
    ) {
        when {
            customFullscreenView != null -> exitFullscreenCustomView()
            pendingConfirm != null -> pendingConfirm = null
            pendingDownloadPrompt != null -> pendingDownloadPrompt = null
            navJumpTitle != null -> {
                navJumpTitle = null
                navJumpEntries = emptyList()
            }
            pendingSitePermRequest != null -> {
                runCatching { pendingSitePermRequest?.deny() }
                pendingSitePermRequest = null
            }
            pendingGeoRequest != null -> {
                pendingGeoRequest?.let { (origin, cb) -> runCatching { cb.invoke(origin, false, false) } }
                pendingGeoRequest = null
            }
            pendingNewWindowUrl != null -> pendingNewWindowUrl = null
            pendingSaveCred != null -> pendingSaveCred = null
            editingPassword != null -> editingPassword = null
            editingScript != null -> editingScript = null
            showFindBar -> {
                showFindBar = false
                findQuery = ""
                findCurrent = 0
                findTotal = 0
                webViewRef?.clearMatches()
            }
            spotlightVisible -> spotlightVisible = false
            activeDrawer == ActiveDrawer.Settings && settingsSearchEngineMode -> settingsSearchEngineMode = false
            activeDrawer == ActiveDrawer.Downloads && downloadsOptionsMode -> downloadsOptionsMode = false
            activeDrawer == ActiveDrawer.Shield && shieldOptionsMode -> shieldOptionsMode = false
            activeDrawer == ActiveDrawer.Passwords && passwordSyncMode -> passwordSyncMode = false
            activeDrawer == ActiveDrawer.Passwords && passwordOptionsMode -> passwordOptionsMode = false
            activeDrawer != ActiveDrawer.None -> activeDrawer = ActiveDrawer.None
            !isTablet && mobileRailOpen -> mobileRailOpen = false
            activeLocalPdfUri != null -> closeLocalPdfViewer()
            webViewRef?.canGoBack() == true -> webViewRef?.goBack()
            recaptureTargetId != null -> {
                recaptureTargetId = null
                recaptureTargetName = ""
            }
        }
    }

    Box(
        modifier = Modifier
            .fillMaxSize()
            .background(Color.Black)
            .systemBarsPadding()
            .imePadding()
    ) {
        Row(modifier = Modifier.fillMaxSize()) {
            // Tablet mode: persistent slim sidebar (left by default, or right when toggled in Settings)
            if (isTablet && !sidebarOnRight) {
                NanamiNavigationRail(
                    canGoBack = canGoBack,
                    canGoForward = canGoForward,
                    isLoading = isLoading,
                    hasActiveDownloads = hasActiveDownloads,
                    isTranslated = isPageTranslated,
                    hasRunningScripts = runningScriptsCount > 0,
                    isFindOpen = showFindBar,
                    onBrandClick = {
                        activeDrawer = ActiveDrawer.None
                        mobileRailOpen = false
                        onOpenNewWindow(null)
                    },
                    onOpenSpotlight = {
                        activeDrawer = ActiveDrawer.None
                        spotlightVisible = true
                    },
                    onOpenFind = {
                        activeDrawer = ActiveDrawer.None
                        spotlightVisible = false
                        if (showFindBar) {
                            showFindBar = false
                            findQuery = ""
                            findCurrent = 0
                            findTotal = 0
                            webViewRef?.clearMatches()
                        } else {
                            showFindBar = true
                        }
                    },
                    onBack = { webViewRef?.goBack() },
                    onForward = { webViewRef?.goForward() },
                    onBackLongPress = { openNavHistoryJump(false) },
                    onForwardLongPress = { openNavHistoryJump(true) },
                    onReloadOrStop = {
                        if (isLoading) webViewRef?.stopLoading()
                        else if (isShowingErrorPage && lastFailedUrl.isNotBlank()) navigate(lastFailedUrl)
                        else if (isStartPage) loadStartPage(webViewRef)
                        else webViewRef?.reload()
                    },
                    onToggleDrawer = { d ->
                        spotlightVisible = false
                        activeDrawer = if (activeDrawer == d) ActiveDrawer.None else d
                    }
                )
                Box(modifier = Modifier.width(1.dp).fillMaxHeight().background(RailDivider))
            }

            // Full-screen WebView wrapped with clean two-finger tap detector for mobile phones
            Box(modifier = Modifier.weight(1f).fillMaxHeight().background(Color.Black)) {
                if (webViewUnavailable) {
                    AndroidWebViewMissingScreen(
                        onRetry = {
                            webViewUnavailable = runCatching {
                                WebViewCompat.getCurrentWebViewPackage(context) == null
                            }.getOrDefault(false)
                        }
                    )
                } else {
                AndroidView(
                    modifier = Modifier.fillMaxSize(),
                    factory = { ctx ->
                        val container = TwoFingerTapFrameLayout(
                            context = ctx,
                            enabledDetection = !isTablet,
                            onTwoFingerTap = {
                                if (!isTablet) {
                                    if (activeDrawer != ActiveDrawer.None || mobileRailOpen) {
                                        activeDrawer = ActiveDrawer.None
                                        mobileRailOpen = false
                                    } else {
                                        mobileRailOpen = true
                                    }
                                }
                            }
                        )
                        val wv = runCatching { BackgroundPlayWebView(ctx) }.getOrNull()
                        if (wv == null) {
                            mainHandler.post { webViewUnavailable = true }
                            return@AndroidView container
                        }
                        wv.apply {
                            setBackgroundColor(android.graphics.Color.BLACK)
                            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
                                importantForAutofill = if (useOsAutofill) View.IMPORTANT_FOR_AUTOFILL_YES else View.IMPORTANT_FOR_AUTOFILL_NO_EXCLUDE_DESCENDANTS
                            }
                            CookieManager.getInstance().setAcceptCookie(true)
                            CookieManager.getInstance().setAcceptThirdPartyCookies(this, true)

                            settings.apply {
                                javaScriptEnabled = true
                                domStorageEnabled = true
                                databaseEnabled = true
                                allowFileAccess = true
                                allowContentAccess = true
                                useWideViewPort = true
                                loadWithOverviewMode = true
                                builtInZoomControls = true
                                displayZoomControls = false
                                mediaPlaybackRequiresUserGesture = false
                                setSupportMultipleWindows(true)
                                mixedContentMode = WebSettings.MIXED_CONTENT_COMPATIBILITY_MODE
                                userAgentString = effectiveUserAgentForUrl(initialUrl)
                                runCatching {
                                    if (WebViewFeature.isFeatureSupported(WebViewFeature.REQUESTED_WITH_HEADER_ALLOW_LIST)) {
                                        WebSettingsCompat.setRequestedWithHeaderOriginAllowList(this, emptySet())
                                    }
                                }
                            }

                            addJavascriptInterface(
                                object {
                                    @JavascriptInterface
                                    fun requestFill(idx: Int) {
                                        mainHandler.post {
                                            val item = pageAutofillCreds.getOrNull(idx) ?: return@post
                                            if (credentialMatchesPageUrl(item, currentUrl)) {
                                                val js = "if (window.__nanamiAutofill) window.__nanamiAutofill.fill('${escapeJs(item.username)}', '${escapeJs(item.password)}');"
                                                evaluateJavascript(js, null)
                                            }
                                        }
                                    }

                                    @JavascriptInterface
                                    fun captureLogin(url: String?, title: String?, username: String?, password: String?) {
                                        if (useOsAutofillRef.get()) return
                                        val u = url.orEmpty().trim()
                                        val p = password.orEmpty()
                                        if (u.isBlank() || p.length < 2) return
                                        val dom = extractRegistrableDomain(u)
                                        if (dom.isBlank()) return
                                        val user = username.orEmpty().trim()
                                        val site = title.orEmpty().trim().takeIf { it.isNotBlank() && it.length <= 48 } ?: dom
                                        mainHandler.post {
                                            val existingMatch = savedPasswords.firstOrNull {
                                                extractRegistrableDomain(it.url.ifBlank { it.siteName }) == dom &&
                                                    it.username.equals(user, ignoreCase = true)
                                            }
                                            if (existingMatch != null && existingMatch.password == p) return@post
                                            pendingSaveIsUpdate = (existingMatch != null)
                                            pendingSaveCred = SavedPasswordItem(
                                                id = existingMatch?.id ?: UUID.randomUUID().toString(),
                                                siteName = site,
                                                url = u,
                                                username = user,
                                                password = p
                                            )
                                        }
                                    }
                                },
                                "NanamiAutofill"
                            )

                            addJavascriptInterface(
                                object {
                                    @JavascriptInterface
                                    fun translateBatch(batchId: Int, payload: String?) {
                                        val text = payload.orEmpty()
                                        if (text.isBlank()) return
                                        val lang = translateTargetLangRef.get()
                                        val gen = translateGen.get()
                                        scope.launch {
                                            val tr = translateTextMobile(text, lang)
                                            if (isPageTranslated && gen == translateGen.get() && tr.isNotBlank()) {
                                                mainHandler.post {
                                                    if (isPageTranslated && gen == translateGen.get()) {
                                                        evaluateJavascript("if (window.__nanamiApplyTr) window.__nanamiApplyTr($batchId, '${escapeJs(tr)}');", null)
                                                    }
                                                }
                                            }
                                        }
                                    }
                                },
                                "NanamiTranslate"
                            )

                            addJavascriptInterface(
                                object {
                                    @JavascriptInterface
                                    fun openSpotlight() {
                                        mainHandler.post {
                                            val dom = NanamiCore.formatHost(currentUrl).lowercase().removePrefix("www.").removePrefix("m.")
                                            if (!isStartPage && (dom == "bing.com" || dom.endsWith(".bing.com"))) {
                                                activeDrawer = ActiveDrawer.None
                                                mobileRailOpen = false
                                                spotlightVisible = true
                                            }
                                        }
                                    }
                                },
                                "NanamiUi"
                            )

                            webViewClient = object : WebViewClient() {
                                override fun shouldInterceptRequest(
                                    view: WebView?,
                                    request: WebResourceRequest?
                                ): WebResourceResponse? {
                                    val reqUrl = request?.url?.toString() ?: return null
                                    if (request.isForMainFrame) return null
                                    val pageUrl = activePageUrlRef.get().ifBlank {
                                        request.requestHeaders?.entries
                                            ?.firstOrNull { it.key.equals("Referer", ignoreCase = true) }
                                            ?.value.orEmpty()
                                    }
                                    if (pageUrl.isNotBlank() && reqUrl == pageUrl) return null
                                    if (isGoogleAuthUrl(pageUrl) || isGoogleAuthUrl(reqUrl) ||
                                        isMicrosoftAuthUrl(pageUrl) || isMicrosoftAuthUrl(reqUrl)) return null
                                    if (!youtubeAdblockRef.get() && isYouTubeUrlMobile(pageUrl)) return null
                                    val rt = androidInferResourceType(request, reqUrl)
                                    if (NanamiCore.adblockShouldBlock(reqUrl, pageUrl, rt)) {
                                        mainHandler.post { blockedOnPage += 1 }
                                        val stubJs = if (!isYouTubeUrlMobile(pageUrl)) {
                                            getCompatStubJsAndroid(reqUrl, rt, antiAdblockStealthRef.get())
                                        } else null
                                        if (stubJs != null) {
                                            return WebResourceResponse(
                                                "application/javascript",
                                                "utf-8",
                                                200,
                                                "OK",
                                                mapOf("Access-Control-Allow-Origin" to "*"),
                                                stubJs.byteInputStream()
                                            )
                                        }
                                        return WebResourceResponse("text/plain", "utf-8", BlockedAbortStream())
                                    }
                                    return null
                                }

                                override fun shouldOverrideUrlLoading(view: WebView?, request: WebResourceRequest?): Boolean {
                                    val uri = request?.url ?: return false
                                    val rawUrl = uri.toString()
                                    val scheme = uri.scheme?.lowercase().orEmpty()
                                    if (scheme == "http" || scheme == "https") {
                                        if (rawUrl.startsWith("https://play.google.com/store/apps/details", ignoreCase = true) && request.isForMainFrame) {
                                            if (openUrlInNativeApp(ctx, rawUrl)) return true
                                        }
                                        if (request.isForMainFrame && view != null) {
                                            activePageUrlRef.set(rawUrl)
                                            val desiredUa = effectiveUserAgentForUrl(rawUrl)
                                            if (view.settings.userAgentString != desiredUa) {
                                                view.settings.userAgentString = desiredUa
                                                view.loadUrl(rawUrl)
                                                return true
                                            }
                                        }
                                        return false
                                    }
                                    if (scheme == "about" || scheme == "data" || scheme == "blob" || scheme == "javascript") {
                                        return false
                                    }
                                    if (scheme == "file" || scheme == "content") {
                                        mainHandler.post {
                                            loadUrlOrLocalDocument(view, rawUrl)
                                        }
                                        return true
                                    }
                                    if (scheme == "magnet") {
                                        NanamiDownloadManager.startTorrentDownload(ctx, rawUrl)
                                        activeDrawer = ActiveDrawer.Downloads
                                        return true
                                    }
                                    if (!request.isForMainFrame && !request.hasGesture()) {
                                        return true
                                    }
                                    handleExternalAppUri(ctx, view, rawUrl)
                                    return true
                                }

                                override fun onPageStarted(view: WebView?, url: String?, favicon: Bitmap?) {
                                    isLoading = true
                                    blockedOnPage = 0
                                    isPageTranslated = false
                                    translateGen.incrementAndGet()
                                    if (showFindBar) {
                                        showFindBar = false
                                        findQuery = ""
                                        findCurrent = 0
                                        findTotal = 0
                                        view?.clearMatches()
                                    }
                                    if (!url.isNullOrBlank() && url != "about:blank" && !url.startsWith("data:") && !url.startsWith("file:///android_asset/")) {
                                        currentUrl = url
                                        activePageUrlRef.set(url)
                                        isStartPage = false
                                        isShowingErrorPage = false
                                        lastErrorHtml = ""
                                        lastFailedUrl = ""
                                    }
                                    canGoBack = view?.canGoBack() == true
                                    canGoForward = view?.canGoForward() == true
                                    if (!url.isNullOrBlank() && (url.startsWith("http://") || url.startsWith("https://"))) {
                                        view?.setBackgroundColor(android.graphics.Color.WHITE)
                                        val pageHost = NanamiCore.formatHost(url)
                                        val shieldPaused = pageHost.isNotBlank() && NanamiCore.adblockIsSitePaused(pageHost)
                                        view?.evaluateJavascript("window.__nanamiShieldPaused = $shieldPaused; window.__nanamiAntiAdblockStealth = $antiAdblockStealthEnabled; window.__nanamiSkipTimers = $skipTimersEnabled; window.__nanamiAlwaysInFocus = $alwaysFocusEnabled;", null)
                                        view?.evaluateJavascript(ANDROID_POPUNDER_SHIELD_JS, null)
                                        view?.evaluateJavascript(ANDROID_ANTI_ADBLOCK_STEALTH_JS, null)
                                        view?.evaluateJavascript(ANDROID_SKIP_TIMERS_JS, null)
                                        view?.evaluateJavascript(ANDROID_ALWAYS_FOCUS_JS, null)
                                        view?.evaluateJavascript(ANDROID_REWARDS_REF_JS, null)
                                        if (isBetterBingUrl(url)) {
                                            bingUiUpdating = true
                                            view?.evaluateJavascript(ANDROID_BETTER_BING_VEIL_JS, null)
                                        } else {
                                            bingUiUpdating = false
                                        }
                                        view?.evaluateJavascript("window.__nanamiUseOsAutofill = $useOsAutofill;", null)
                                        view?.evaluateJavascript(ANDROID_AUTOFILL_INIT_JS, null)
                                        if (isYouTubeUrlMobile(url)) {
                                            val ytOn = youtubeAdblockEnabled && !NanamiCore.adblockIsSitePaused("youtube.com")
                                            view?.evaluateJavascript("window.__nanamiYtAdblockEnabled = $ytOn;", null)
                                            view?.evaluateJavascript(ANDROID_YT_ADBLOCK_JS, null)
                                        }
                                    } else {
                                        bingUiUpdating = false
                                        if (!url.isNullOrBlank() && !url.startsWith("file:///android_asset/") &&
                                            (url.startsWith("file://", ignoreCase = true) || url.startsWith("content://", ignoreCase = true))
                                        ) {
                                            view?.setBackgroundColor(android.graphics.Color.WHITE)
                                        }
                                    }
                                }

                                override fun onReceivedError(
                                    view: WebView?,
                                    request: WebResourceRequest?,
                                    error: WebResourceError?
                                ) {
                                    if (request?.isForMainFrame != true) return
                                    val failed = request.url?.toString().orEmpty()
                                    if (failed.isBlank() || failed == "about:blank" || failed.startsWith("file:///android_asset/")) return
                                    val desc = error?.description?.toString().orEmpty()
                                    if (desc.contains("ERR_ABORTED", ignoreCase = true) ||
                                        desc.contains("ERR_BLOCKED_BY_CLIENT", ignoreCase = true) ||
                                        desc.contains("ERR_UNKNOWN_URL_SCHEME", ignoreCase = true) ||
                                        desc.contains("ERR_CACHE_MISS", ignoreCase = true)) return

                                    val codeInt = error?.errorCode ?: 0
                                    if (codeInt == ERROR_UNKNOWN && desc.isBlank()) return
                                    val livePage = activePageUrlRef.get()
                                    if (livePage.isNotBlank() && livePage != failed) {
                                        val liveHost = NanamiCore.formatHost(livePage)
                                        val failedHost = NanamiCore.formatHost(failed)
                                        if (liveHost.isNotBlank() && failedHost.isNotBlank() && !liveHost.equals(failedHost, ignoreCase = true)) return
                                    }
                                    val upperDesc = desc.uppercase()
                                    val isSignal = codeInt == ERROR_HOST_LOOKUP || codeInt == ERROR_CONNECT ||
                                        codeInt == ERROR_TIMEOUT || codeInt == ERROR_IO ||
                                        upperDesc.contains("DISCONNECTED") || upperDesc.contains("NAME_NOT_RESOLVED") ||
                                        upperDesc.contains("TIMED_OUT") || upperDesc.contains("CONNECTION_") ||
                                        upperDesc.contains("NETWORK") || upperDesc.contains("INTERNET")

                                    val title = when {
                                        upperDesc.contains("DISCONNECTED") || upperDesc.contains("INTERNET") -> "No internet connection"
                                        codeInt == ERROR_HOST_LOOKUP || upperDesc.contains("NAME_NOT_RESOLVED") -> "Couldn't find this site"
                                        codeInt == ERROR_TIMEOUT || upperDesc.contains("TIMED_OUT") -> "This site took too long to respond"
                                        isSignal -> "Couldn't connect to this site"
                                        else -> "Couldn't load this page"
                                    }
                                    val detail = if (isSignal) {
                                        "Check your Wi-Fi or mobile signal and try again."
                                    } else {
                                        "Something went wrong while loading this address."
                                    }
                                    val codeLabel = desc.ifBlank { "ERROR_$codeInt" }

                                    isLoading = false
                                    bingUiUpdating = false
                                    isShowingErrorPage = true
                                    lastFailedUrl = failed
                                    currentUrl = failed
                                    val html = buildNanamiErrorPageHtml(isSignal, title, detail, codeLabel, failed)
                                    lastErrorHtml = html
                                    view?.stopLoading()
                                    view?.setBackgroundColor(android.graphics.Color.BLACK)
                                    setWebViewZoomAllowed(view, false)
                                    view?.post {
                                        view.loadDataWithBaseURL("file:///android_asset/", html, "text/html", "UTF-8", failed)
                                    }
                                }

                                override fun onReceivedSslError(
                                    view: WebView?,
                                    handler: SslErrorHandler?,
                                    error: SslError?
                                ) {
                                    handler?.cancel()
                                    val errUrl = error?.url.orEmpty()
                                    val livePage = activePageUrlRef.get().ifBlank { currentUrl }
                                    val isMainFrameSsl = errUrl.isBlank() ||
                                        livePage.isBlank() ||
                                        errUrl.equals(livePage, ignoreCase = true) ||
                                        NanamiCore.formatHost(errUrl).equals(NanamiCore.formatHost(livePage), ignoreCase = true)
                                    if (!isMainFrameSsl) return
                                    val failed = errUrl.ifBlank { livePage }
                                    if (failed.isNotBlank()) {
                                        isLoading = false
                                        bingUiUpdating = false
                                        isShowingErrorPage = true
                                        lastFailedUrl = failed
                                        val html = buildNanamiErrorPageHtml(
                                            isSignalError = false,
                                            title = "This connection isn't private",
                                            detail = "This site's security certificate could not be verified.",
                                            errorCode = "ERR_CERT_INVALID",
                                            failedUrl = failed
                                        )
                                        lastErrorHtml = html
                                        view?.stopLoading()
                                        view?.setBackgroundColor(android.graphics.Color.BLACK)
                                        setWebViewZoomAllowed(view, false)
                                        view?.post {
                                            view.loadDataWithBaseURL("file:///android_asset/", html, "text/html", "UTF-8", failed)
                                        }
                                    }
                                }

                                override fun doUpdateVisitedHistory(view: WebView?, url: String?, isReload: Boolean) {
                                    super.doUpdateVisitedHistory(view, url, isReload)
                                    if (!url.isNullOrBlank() && (url.startsWith("http://") || url.startsWith("https://"))) {
                                        currentUrl = url
                                        isStartPage = false
                                        isShowingErrorPage = false
                                        canGoBack = view?.canGoBack() == true
                                        canGoForward = view?.canGoForward() == true
                                        val title = view?.title?.takeIf { it.isNotBlank() }
                                        if (title != null) {
                                            currentTitle = title
                                            onTitleChanged(title)
                                        }
                                    }
                                }

                                override fun onPageCommitVisible(view: WebView?, url: String?) {
                                    super.onPageCommitVisible(view, url)
                                    if (url != null && url.startsWith("chrome-error://") && lastErrorHtml.isNotBlank()) {
                                        view?.post {
                                            view.loadDataWithBaseURL("file:///android_asset/", lastErrorHtml, "text/html", "UTF-8", lastFailedUrl)
                                        }
                                        return
                                    }
                                    if (!isShowingErrorPage) {
                                        if (!url.isNullOrBlank() && (url.startsWith("http://") || url.startsWith("https://"))) {
                                            view?.setBackgroundColor(android.graphics.Color.WHITE)
                                            val pageHost = NanamiCore.formatHost(url)
                                            val shieldPaused = pageHost.isNotBlank() && NanamiCore.adblockIsSitePaused(pageHost)
                                            view?.evaluateJavascript("window.__nanamiShieldPaused = $shieldPaused; window.__nanamiAntiAdblockStealth = $antiAdblockStealthEnabled; window.__nanamiSkipTimers = $skipTimersEnabled; window.__nanamiAlwaysInFocus = $alwaysFocusEnabled;", null)
                                            view?.evaluateJavascript(ANDROID_POPUNDER_SHIELD_JS, null)
                                            view?.evaluateJavascript(ANDROID_ANTI_ADBLOCK_STEALTH_JS, null)
                                            view?.evaluateJavascript(ANDROID_SKIP_TIMERS_JS, null)
                                            view?.evaluateJavascript(ANDROID_ALWAYS_FOCUS_JS, null)
                                            view?.evaluateJavascript(ANDROID_REWARDS_REF_JS, null)
                                            view?.evaluateJavascript("window.__nanamiUseOsAutofill = $useOsAutofill;", null)
                                            view?.evaluateJavascript(ANDROID_AUTOFILL_INIT_JS, null)
                                        }
                                        if (isBetterBingUrl(url)) {
                                            view?.evaluateJavascript(ANDROID_BETTER_BING_VEIL_JS, null)
                                            view?.evaluateJavascript(ANDROID_BETTER_BING_JS, null)
                                        }
                                        if (!isYouTubeUrlMobile(url) || youtubeAdblockEnabled) {
                                            injectCosmeticCssAndroid(view, url)
                                        }
                                        if (isYouTubeUrlMobile(url)) {
                                            val ytOn = youtubeAdblockEnabled && !NanamiCore.adblockIsSitePaused("youtube.com")
                                            view?.evaluateJavascript("window.__nanamiYtAdblockEnabled = $ytOn;", null)
                                            view?.evaluateJavascript(ANDROID_YT_ADBLOCK_JS, null)
                                        }
                                        injectBingAppUpsellBlocker(view, url)
                                    }
                                }

                                override fun onPageFinished(view: WebView?, url: String?) {
                                    isLoading = false
                                    canGoBack = view?.canGoBack() == true
                                    canGoForward = view?.canGoForward() == true
                                    if (url != null && url.startsWith("chrome-error://") && lastErrorHtml.isNotBlank()) {
                                        isShowingErrorPage = true
                                        view?.post {
                                            view.loadDataWithBaseURL("file:///android_asset/", lastErrorHtml, "text/html", "UTF-8", lastFailedUrl)
                                        }
                                        return
                                    }
                                    if (!url.isNullOrBlank() && (url.startsWith("http://") || url.startsWith("https://"))) {
                                        isShowingErrorPage = false
                                        lastErrorHtml = ""
                                        lastFailedUrl = ""
                                        currentUrl = url
                                        setWebViewZoomAllowed(view, true)
                                    }
                                    if (!isStartPage && !isShowingErrorPage && !url.isNullOrBlank() && !url.startsWith("file:///android_asset/")) {
                                        val title = view?.title?.takeIf { it.isNotBlank() } ?: NanamiCore.formatHost(url)
                                        currentTitle = title
                                        onTitleChanged(title)
                                        historyList = recordPersistentHistoryVisit(context, title, url)
                                        NanamiCore.syncAnnounce(url, title)
                                        view?.evaluateJavascript("window.__nanamiUseOsAutofill = $useOsAutofill;", null)
                                        view?.evaluateJavascript(ANDROID_AUTOFILL_INIT_JS, null)
                                        if (isYouTubeUrlMobile(url)) {
                                            val ytOn = youtubeAdblockEnabled && !NanamiCore.adblockIsSitePaused("youtube.com")
                                            view?.evaluateJavascript("window.__nanamiYtAdblockEnabled = $ytOn;", null)
                                            view?.evaluateJavascript(ANDROID_YT_ADBLOCK_JS, null)
                                        }
                                        if (!isYouTubeUrlMobile(url) || youtubeAdblockEnabled) {
                                            injectCosmeticCssAndroid(view, url)
                                        }
                                        if (isBetterBingUrl(url)) {
                                            view?.evaluateJavascript(ANDROID_BETTER_BING_JS) {
                                                mainHandler.postDelayed({ bingUiUpdating = false }, 140)
                                            }
                                        } else {
                                            bingUiUpdating = false
                                        }
                                        injectBingAppUpsellBlocker(view, url)
                                        injectScriptsIntoWebView(view, url, userScripts)
                                        pushAutofillForPage(view, url, savedPasswords)
                                        val host = NanamiCore.formatHost(url).lowercase()
                                        if (host in autoTranslateSites && !isPageTranslated) {
                                            setPageTranslateEnabled(true)
                                        }
                                    }
                                }
                            }

                            setDownloadListener { dlUrl, ua, contentDisposition, mime, _ ->
                                if (!dlUrl.isNullOrBlank() && (dlUrl.startsWith("http://") || dlUrl.startsWith("https://"))) {
                                    maybeRequestDownloadNotificationPerm()
                                    val guessedName = android.webkit.URLUtil.guessFileName(dlUrl, contentDisposition, mime)
                                    val cookies = CookieManager.getInstance().getCookie(dlUrl).orEmpty()
                                    val sourcePage = activePageUrlRef.get().ifBlank { currentUrl }
                                    val isTorrent = mime.equals("application/x-bittorrent", ignoreCase = true) ||
                                        guessedName.endsWith(".torrent", ignoreCase = true) ||
                                        dlUrl.substringBefore('?').substringBefore('#').endsWith(".torrent", ignoreCase = true)
                                    val targetRecaptureId = recaptureTargetId
                                    if (targetRecaptureId != null && !isTorrent) {
                                        recaptureTargetId = null
                                        recaptureTargetName = ""
                                        val ok = NanamiDownloadManager.recaptureLink(
                                            context = ctx,
                                            id = targetRecaptureId,
                                            newUrl = dlUrl,
                                            userAgent = ua.orEmpty(),
                                            cookieHeader = cookies,
                                            newSourcePageUrl = sourcePage
                                        )
                                        if (ok) {
                                            Toast.makeText(ctx, "Link recaptured, resuming download", Toast.LENGTH_SHORT).show()
                                        } else {
                                            NanamiDownloadManager.startDownload(
                                                context = ctx,
                                                url = dlUrl,
                                                suggestedFilename = guessedName,
                                                mimeType = mime.orEmpty(),
                                                userAgent = ua.orEmpty(),
                                                cookieHeader = cookies,
                                                autoOpenWhenDone = guessedName.endsWith(".apk", ignoreCase = true),
                                                sourcePageUrl = sourcePage
                                            )
                                        }
                                        activeDrawer = ActiveDrawer.Downloads
                                    } else if (isTorrent) {
                                        NanamiDownloadManager.startTorrentFromUrl(
                                            context = ctx,
                                            url = dlUrl,
                                            userAgent = ua.orEmpty(),
                                            cookieHeader = cookies
                                        )
                                        activeDrawer = ActiveDrawer.Downloads
                                    } else if (NanamiDownloadManager.askDownloadLocation.value) {
                                        pendingDownloadFilenameInput = guessedName
                                        pendingDownloadPrompt = PendingDownloadPromptState(
                                            url = dlUrl,
                                            suggestedFilename = guessedName,
                                            mimeType = mime.orEmpty(),
                                            userAgent = ua.orEmpty(),
                                            cookieHeader = cookies,
                                            sourcePageUrl = sourcePage
                                        )
                                    } else {
                                        NanamiDownloadManager.startDownload(
                                            context = ctx,
                                            url = dlUrl,
                                            suggestedFilename = guessedName,
                                            mimeType = mime.orEmpty(),
                                            userAgent = ua.orEmpty(),
                                            cookieHeader = cookies,
                                            autoOpenWhenDone = guessedName.endsWith(".apk", ignoreCase = true),
                                            sourcePageUrl = sourcePage
                                        )
                                        activeDrawer = ActiveDrawer.Downloads
                                    }
                                }
                            }

                            webChromeClient = object : WebChromeClient() {
                                override fun onProgressChanged(view: WebView?, newProgress: Int) {
                                    loadProgress = newProgress.coerceIn(0, 100)
                                    isLoading = newProgress in 1..99
                                }

                                override fun onReceivedTitle(view: WebView?, title: String?) {
                                    if (!isStartPage && !title.isNullOrBlank()) {
                                        onTitleChanged(title)
                                        NanamiCore.syncAnnounce(currentUrl, title)
                                    }
                                }

                                override fun onCreateWindow(view: WebView?, isDialog: Boolean, isUserGesture: Boolean, resultMsg: Message?): Boolean {
                                    // Only use hitTestResult.extra for pure SRC_ANCHOR_TYPE links!
                                    // For SRC_IMAGE_ANCHOR_TYPE (<a><img></a>), hitTestResult.extra is the IMAGE src, NOT the link href;
                                    // letting WebViewTransport resolve it in shouldOverrideUrlLoading gives the true link URL!
                                    val hit = view?.hitTestResult
                                    val href = if (hit?.type == WebView.HitTestResult.SRC_ANCHOR_TYPE) hit.extra else null
                                    val activePage = activePageUrlRef.get()
                                    if (!href.isNullOrBlank()) {
                                        val authPopup = isGoogleAuthUrl(href) || isGoogleAuthUrl(activePage) ||
                                            isMicrosoftAuthUrl(href) || isMicrosoftAuthUrl(activePage)
                                        if ((!isUserGesture && !authPopup) || isPopupAdBlockedAndroid(href, activePage)) {
                                            blockedOnPage += 1
                                            return false
                                        }
                                        if (href.startsWith("magnet:", ignoreCase = true)) {
                                            NanamiDownloadManager.startTorrentDownload(ctx, href)
                                            activeDrawer = ActiveDrawer.Downloads
                                        } else if (href.startsWith("http://") || href.startsWith("https://")) {
                                            pendingNewWindowUrl = href
                                        } else {
                                            handleExternalAppUri(ctx, view, href)
                                        }
                                        return false
                                    }
                                    val transport = resultMsg?.obj as? WebView.WebViewTransport ?: return false
                                    if (!isUserGesture) return false
                                    var handled = false
                                    val tempWv = WebView(ctx).apply {
                                        settings.javaScriptEnabled = true
                                    }
                                    val cleanupTemp = {
                                        if (!handled) {
                                            handled = true
                                            mainHandler.post {
                                                runCatching {
                                                    tempWv.stopLoading()
                                                    tempWv.destroy()
                                                }
                                            }
                                        }
                                    }
                                    tempWv.webViewClient = object : WebViewClient() {
                                        override fun shouldOverrideUrlLoading(popupView: WebView?, request: WebResourceRequest?): Boolean {
                                            val target = request?.url?.toString().orEmpty()
                                            if (target.isBlank() || target == "about:blank") return false
                                            if (!handled) {
                                                handled = true
                                                val pageNow = activePageUrlRef.get()
                                                val authPopup = isGoogleAuthUrl(target) || isGoogleAuthUrl(pageNow) ||
                                                    isMicrosoftAuthUrl(target) || isMicrosoftAuthUrl(pageNow)
                                                if (!isPopupAdBlockedAndroid(target, pageNow) || authPopup) {
                                                    if (target.startsWith("magnet:", ignoreCase = true)) {
                                                        mainHandler.post {
                                                            NanamiDownloadManager.startTorrentDownload(ctx, target)
                                                            activeDrawer = ActiveDrawer.Downloads
                                                        }
                                                    } else if (target.startsWith("http://") || target.startsWith("https://")) {
                                                        mainHandler.post { pendingNewWindowUrl = target }
                                                    } else {
                                                        handleExternalAppUri(ctx, view, target)
                                                    }
                                                } else {
                                                    mainHandler.post { blockedOnPage += 1 }
                                                }
                                                mainHandler.post {
                                                    runCatching {
                                                        tempWv.stopLoading()
                                                        tempWv.destroy()
                                                    }
                                                }
                                            }
                                            return true
                                        }
                                    }
                                    mainHandler.postDelayed({ cleanupTemp() }, 4000)
                                    transport.webView = tempWv
                                    resultMsg.sendToTarget()
                                    return true
                                }

                                override fun onShowCustomView(view: View?, callback: CustomViewCallback?) {
                                    if (view == null) return
                                    customFullscreenView = view
                                    customFullscreenCallback = callback
                                    findActivity(ctx)?.let { act ->
                                        act.requestedOrientation = ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE
                                        val ctrl = WindowCompat.getInsetsController(act.window, act.window.decorView)
                                        ctrl.systemBarsBehavior = WindowInsetsControllerCompat.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
                                        ctrl.hide(WindowInsetsCompat.Type.systemBars())
                                    }
                                }

                                override fun onHideCustomView() {
                                    exitFullscreenCustomView()
                                }

                                override fun onPermissionRequest(request: PermissionRequest?) {
                                    if (request == null) return
                                    val resources = request.resources.orEmpty().toList()
                                    val origin = request.origin?.toString().orEmpty()
                                    if (resources.size == 1 &&
                                        resources[0] == PermissionRequest.RESOURCE_PROTECTED_MEDIA_ID &&
                                        origin.startsWith("https://", ignoreCase = true)) {
                                        mainHandler.post {
                                            runCatching { request.grant(arrayOf(PermissionRequest.RESOURCE_PROTECTED_MEDIA_ID)) }
                                        }
                                        return
                                    }
                                    val supported = resources.filter {
                                        it == PermissionRequest.RESOURCE_VIDEO_CAPTURE ||
                                            it == PermissionRequest.RESOURCE_AUDIO_CAPTURE ||
                                            it == PermissionRequest.RESOURCE_PROTECTED_MEDIA_ID
                                    }
                                    if (supported.isEmpty()) {
                                        mainHandler.post { runCatching { request.deny() } }
                                        return
                                    }
                                    mainHandler.post {
                                        runCatching { pendingSitePermRequest?.deny() }
                                        pendingSitePermRequest = request
                                    }
                                }

                                override fun onPermissionRequestCanceled(request: PermissionRequest?) {
                                    mainHandler.post {
                                        if (pendingSitePermRequest == request) pendingSitePermRequest = null
                                    }
                                }

                                override fun onGeolocationPermissionsShowPrompt(
                                    origin: String?,
                                    callback: GeolocationPermissions.Callback?
                                ) {
                                    if (origin.isNullOrBlank() || callback == null) return
                                    mainHandler.post {
                                        pendingGeoRequest?.let { (prevOrigin, prevCb) ->
                                            runCatching { prevCb.invoke(prevOrigin, false, false) }
                                        }
                                        pendingGeoRequest = origin to callback
                                    }
                                }

                                override fun onGeolocationPermissionsHidePrompt() {
                                    mainHandler.post {
                                        pendingGeoRequest = null
                                    }
                                }

                                override fun onShowFileChooser(
                                    webView: WebView?,
                                    filePathCallback: ValueCallback<Array<Uri>>?,
                                    fileChooserParams: FileChooserParams?
                                ): Boolean {
                                    if (filePathCallback == null) return false
                                    pendingFileUploadCallback?.onReceiveValue(null)
                                    pendingFileUploadCallback = filePathCallback

                                    val rawAccepts = fileChooserParams?.acceptTypes.orEmpty()
                                        .flatMap { it.split(",") }
                                        .map { it.trim() }
                                        .filter { it.isNotBlank() }
                                    var hasUnmappedAccept = false
                                    val mimeTypes = rawAccepts.mapNotNull { token ->
                                        when {
                                            token == "*/*" -> "*/*"
                                            token.contains("/") -> token
                                            token.startsWith(".") -> {
                                                val mapped = MimeTypeMap.getSingleton()
                                                    .getMimeTypeFromExtension(token.removePrefix(".").lowercase())
                                                if (mapped == null) hasUnmappedAccept = true
                                                mapped
                                            }
                                            else -> {
                                                hasUnmappedAccept = true
                                                null
                                            }
                                        }
                                    }.distinct()

                                    val allowMultiple = fileChooserParams?.mode == FileChooserParams.MODE_OPEN_MULTIPLE
                                    val pickIntent = Intent(Intent.ACTION_GET_CONTENT).apply {
                                        addCategory(Intent.CATEGORY_OPENABLE)
                                        if (allowMultiple) putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true)
                                        when {
                                            hasUnmappedAccept || mimeTypes.isEmpty() || mimeTypes.contains("*/*") -> type = "*/*"
                                            mimeTypes.size == 1 -> type = mimeTypes[0]
                                            else -> {
                                                type = "*/*"
                                                putExtra(Intent.EXTRA_MIME_TYPES, mimeTypes.toTypedArray())
                                            }
                                        }
                                    }

                                    return runCatching {
                                        val title = fileChooserParams?.title?.toString()?.takeIf { it.isNotBlank() } ?: "Choose file"
                                        webFileUploadLauncher.launch(Intent.createChooser(pickIntent, title))
                                        true
                                    }.getOrElse {
                                        pendingFileUploadCallback?.onReceiveValue(null)
                                        pendingFileUploadCallback = null
                                        false
                                    }
                                }
                            }

                            webViewRef = this
                            setFindListener { activeMatchOrdinal, numberOfMatches, _ ->
                                findCurrent = if (numberOfMatches > 0) activeMatchOrdinal + 1 else 0
                                findTotal = numberOfMatches
                            }
                            if (!initialUrl.isNullOrBlank()) {
                                val resolved = NanamiCore.resolveInput(initialUrl)
                                if (resolved.url.startsWith("magnet:", ignoreCase = true)) {
                                    loadStartPage(this)
                                    NanamiDownloadManager.startTorrentDownload(ctx, resolved.url)
                                    activeDrawer = ActiveDrawer.Downloads
                                } else {
                                    loadUrlOrLocalDocument(this, resolved.url)
                                }
                            } else {
                                loadStartPage(this)
                            }
                        }
                        container.addView(
                            wv,
                            FrameLayout.LayoutParams(
                                FrameLayout.LayoutParams.MATCH_PARENT,
                                FrameLayout.LayoutParams.MATCH_PARENT
                            )
                        )
                        container
                    },
                    update = { container ->
                        container.enabledDetection = !isTablet
                        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
                            (container.getChildAt(0) as? WebView)?.importantForAutofill =
                                if (useOsAutofill) View.IMPORTANT_FOR_AUTOFILL_YES else View.IMPORTANT_FOR_AUTOFILL_NO_EXCLUDE_DESCENDANTS
                        }
                    },
                    onRelease = { container ->
                        val wvChild = container.getChildAt(0) as? WebView
                        container.removeAllViews()
                        if (webViewRef === wvChild) webViewRef = null
                        wvChild?.apply {
                            stopLoading()
                            loadUrl("about:blank")
                            destroy()
                        }
                    }
                )
                }
                activeLocalPdfUri?.let { pdfUriStr ->
                    AndroidLocalPdfViewer(
                        uriString = pdfUriStr,
                        title = currentTitle.ifBlank { resolveLocalDocDisplayName(context, pdfUriStr) },
                        showMenuBtn = !isTablet,
                        onOpenRail = { mobileRailOpen = true },
                        onClose = { closeLocalPdfViewer() }
                    )
                }
                val smoothProgress by animateFloatAsState(
                    targetValue = (loadProgress / 100f).coerceIn(0.06f, 1f),
                    animationSpec = tween(160),
                    label = "pageProgress"
                )
                androidx.compose.animation.AnimatedVisibility(
                    visible = isStartPage && showWhatsNew,
                    enter = fadeIn(tween(160)) + scaleIn(initialScale = 0.96f),
                    exit = fadeOut(tween(140)) + scaleOut(targetScale = 0.96f),
                    modifier = Modifier.align(Alignment.BottomCenter).padding(horizontal = 18.dp, vertical = 28.dp)
                ) {
                    Column(
                        modifier = Modifier
                            .widthIn(max = 420.dp)
                            .fillMaxWidth()
                            .clip(RoundedCornerShape(18.dp))
                            .background(Color(0xFF14161D))
                            .border(1.dp, CardBorder, RoundedCornerShape(18.dp))
                            .padding(16.dp),
                        verticalArrangement = Arrangement.spacedBy(8.dp)
                    ) {
                        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                            Box(
                                modifier = Modifier
                                    .clip(RoundedCornerShape(8.dp))
                                    .background(Color(0xFF182B49))
                                    .padding(horizontal = 8.dp, vertical = 3.dp)
                            ) {
                                Text("WHAT'S NEW", color = OneUiBlue, fontSize = 10.sp, fontWeight = FontWeight.Bold)
                            }
                            Text(BuildConfig.BUILD_LABEL, color = TextPrimary, fontSize = 13.sp, fontWeight = FontWeight.SemiBold)
                        }
                        Text(
                            "\u2022 Cleaner Downloads, Passwords & Ad Blocking drawers with Options sub-pages & icon actions\n" +
                                "\u2022 Always ask where to save, Open folder & Change downloads location in Download Options\n" +
                                "\u2022 YouTube 403 fix, local HTML & built-in PDF viewer with zoom\n" +
                                "\u2022 Missing WebView fallback check, standalone Engine edition & stability fixes",
                            color = Color(0xFFC7CDDC),
                            fontSize = 12.sp,
                            lineHeight = 18.sp
                        )
                        Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.End) {
                            DrawerTabChip("Don't show until next update", false, Modifier) {
                                prefs.edit().putInt("whats_new_dismissed_code", BuildConfig.VERSION_CODE).apply()
                                showWhatsNew = false
                            }
                        }
                    }
                }
                androidx.compose.animation.AnimatedVisibility(
                    visible = showFindBar,
                    enter = fadeIn(tween(130)) + slideInVertically(tween(150)) { -it / 2 },
                    exit = fadeOut(tween(110)) + slideOutVertically(tween(130)) { -it / 2 },
                    modifier = Modifier
                        .align(if (isTablet && !sidebarOnRight) Alignment.TopEnd else Alignment.TopCenter)
                        .padding(horizontal = 12.dp, vertical = 10.dp)
                ) {
                    LaunchedEffect(showFindBar) {
                        if (showFindBar) {
                            runCatching { findFocusRequester.requestFocus() }
                        }
                    }
                    Row(
                        modifier = Modifier
                            .widthIn(max = 380.dp)
                            .fillMaxWidth()
                            .height(46.dp)
                            .clip(RoundedCornerShape(14.dp))
                            .background(Color(0xFF14161D))
                            .border(1.dp, OneUiBlue.copy(alpha = 0.7f), RoundedCornerShape(14.dp))
                            .padding(horizontal = 10.dp),
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.spacedBy(6.dp)
                    ) {
                        Icon(Icons.Rounded.Search, null, tint = OneUiBlue, modifier = Modifier.size(18.dp))
                        Box(modifier = Modifier.weight(1f), contentAlignment = Alignment.CenterStart) {
                            if (findQuery.isEmpty()) {
                                Text("Find in page...", color = TextMuted, fontSize = 13.sp, maxLines = 1)
                            }
                            BasicTextField(
                                value = findQuery,
                                onValueChange = { q ->
                                    findQuery = q
                                    if (q.isBlank()) {
                                        findCurrent = 0
                                        findTotal = 0
                                        webViewRef?.clearMatches()
                                    } else {
                                        webViewRef?.findAllAsync(q)
                                    }
                                },
                                singleLine = true,
                                textStyle = LocalTextStyle.current.copy(color = TextPrimary, fontSize = 13.sp),
                                cursorBrush = SolidColor(OneUiBlue),
                                keyboardOptions = KeyboardOptions(imeAction = ImeAction.Search),
                                keyboardActions = KeyboardActions(onSearch = {
                                    if (findQuery.isNotBlank()) webViewRef?.findNext(true)
                                }),
                                modifier = Modifier.fillMaxWidth().focusRequester(findFocusRequester)
                            )
                        }
                        if (findQuery.isNotBlank()) {
                            Text(
                                text = "$findCurrent / $findTotal",
                                color = if (findTotal == 0) Color(0xFFFF7070) else TextMuted,
                                fontSize = 11.sp,
                                fontWeight = FontWeight.SemiBold,
                                maxLines = 1
                            )
                        }
                        Box(
                            modifier = Modifier
                                .size(28.dp)
                                .clip(RoundedCornerShape(8.dp))
                                .clickable(enabled = findTotal > 0) { webViewRef?.findNext(false) },
                            contentAlignment = Alignment.Center
                        ) {
                            Icon(
                                Icons.Rounded.KeyboardArrowUp,
                                "Previous match",
                                tint = if (findTotal > 0) TextPrimary else TextMuted.copy(alpha = 0.4f),
                                modifier = Modifier.size(18.dp)
                            )
                        }
                        Box(
                            modifier = Modifier
                                .size(28.dp)
                                .clip(RoundedCornerShape(8.dp))
                                .clickable(enabled = findTotal > 0) { webViewRef?.findNext(true) },
                            contentAlignment = Alignment.Center
                        ) {
                            Icon(
                                Icons.Rounded.KeyboardArrowDown,
                                "Next match",
                                tint = if (findTotal > 0) TextPrimary else TextMuted.copy(alpha = 0.4f),
                                modifier = Modifier.size(18.dp)
                            )
                        }
                        Box(
                            modifier = Modifier
                                .size(28.dp)
                                .clip(RoundedCornerShape(8.dp))
                                .clickable {
                                    showFindBar = false
                                    findQuery = ""
                                    findCurrent = 0
                                    findTotal = 0
                                    webViewRef?.clearMatches()
                                },
                            contentAlignment = Alignment.Center
                        ) {
                            Icon(Icons.Rounded.Close, "Close find", tint = TextMuted, modifier = Modifier.size(16.dp))
                        }
                    }
                }
                androidx.compose.animation.AnimatedVisibility(
                    visible = recaptureTargetId != null,
                    enter = fadeIn(tween(150)) + slideInVertically(tween(170)) { it / 2 },
                    exit = fadeOut(tween(120)) + slideOutVertically(tween(140)) { it / 2 },
                    modifier = Modifier
                        .align(Alignment.BottomCenter)
                        .padding(horizontal = 14.dp, vertical = 14.dp)
                ) {
                    Row(
                        modifier = Modifier
                            .widthIn(max = 460.dp)
                            .fillMaxWidth()
                            .clip(RoundedCornerShape(16.dp))
                            .background(Color(0xF214161D))
                            .border(1.dp, OneUiBlue.copy(alpha = 0.78f), RoundedCornerShape(16.dp))
                            .padding(horizontal = 14.dp, vertical = 10.dp),
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.spacedBy(10.dp)
                    ) {
                        Column(modifier = Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(2.dp)) {
                            Text(
                                text = if (recaptureTargetName.isNotBlank()) {
                                    "Recapturing link for $recaptureTargetName"
                                } else {
                                    "Recapturing download link"
                                },
                                color = TextPrimary,
                                fontSize = 12.sp,
                                fontWeight = FontWeight.SemiBold,
                                maxLines = 1,
                                overflow = TextOverflow.Ellipsis
                            )
                            Text(
                                text = "Tap the download link on this page to resume",
                                color = TextMuted,
                                fontSize = 11.sp,
                                maxLines = 1,
                                overflow = TextOverflow.Ellipsis
                            )
                        }
                        DrawerTabChip("Cancel", false, Modifier) {
                            recaptureTargetId = null
                            recaptureTargetName = ""
                        }
                    }
                }
                // Smooth "Working on it..." overlay scoped inside the WebView area so the tablet rail stays interactive
                androidx.compose.animation.AnimatedVisibility(
                    visible = bingUiUpdating && !isStartPage && !isShowingErrorPage,
                    enter = fadeIn(tween(80)),
                    exit = fadeOut(tween(180))
                ) {
                    Box(
                        modifier = Modifier
                            .fillMaxSize()
                            .background(Color(0xFF0D0E12)),
                        contentAlignment = Alignment.Center
                    ) {
                        Column(
                            horizontalAlignment = Alignment.CenterHorizontally,
                            verticalArrangement = Arrangement.spacedBy(12.dp)
                        ) {
                            CircularProgressIndicator(
                                color = OneUiBlue,
                                strokeWidth = 3.dp,
                                modifier = Modifier.size(28.dp)
                            )
                            Text(
                                text = "Working on it...",
                                color = TextMuted,
                                fontSize = 14.sp,
                                fontWeight = FontWeight.SemiBold
                            )
                        }
                    }
                }
                androidx.compose.animation.AnimatedVisibility(
                    visible = isLoading && !isStartPage,
                    enter = fadeIn(tween(110)),
                    exit = fadeOut(tween(220)),
                    modifier = Modifier.align(Alignment.TopCenter).fillMaxWidth()
                ) {
                    LinearProgressIndicator(
                        progress = { smoothProgress },
                        modifier = Modifier.fillMaxWidth().height(2.5.dp),
                        color = OneUiBlue,
                        trackColor = Color.Transparent
                    )
                }
            }
            if (isTablet && sidebarOnRight) {
                Box(modifier = Modifier.width(1.dp).fillMaxHeight().background(RailDivider))
                NanamiNavigationRail(
                    canGoBack = canGoBack,
                    canGoForward = canGoForward,
                    isLoading = isLoading,
                    hasActiveDownloads = hasActiveDownloads,
                    isTranslated = isPageTranslated,
                    hasRunningScripts = runningScriptsCount > 0,
                    isFindOpen = showFindBar,
                    onBrandClick = {
                        activeDrawer = ActiveDrawer.None
                        mobileRailOpen = false
                        onOpenNewWindow(null)
                    },
                    onOpenSpotlight = {
                        activeDrawer = ActiveDrawer.None
                        spotlightVisible = true
                    },
                    onOpenFind = {
                        activeDrawer = ActiveDrawer.None
                        spotlightVisible = false
                        if (showFindBar) {
                            showFindBar = false
                            findQuery = ""
                            findCurrent = 0
                            findTotal = 0
                            webViewRef?.clearMatches()
                        } else {
                            showFindBar = true
                        }
                    },
                    onBack = { webViewRef?.goBack() },
                    onForward = { webViewRef?.goForward() },
                    onBackLongPress = { openNavHistoryJump(false) },
                    onForwardLongPress = { openNavHistoryJump(true) },
                    onReloadOrStop = {
                        if (isLoading) webViewRef?.stopLoading()
                        else if (isShowingErrorPage && lastFailedUrl.isNotBlank()) navigate(lastFailedUrl)
                        else if (isStartPage) loadStartPage(webViewRef)
                        else webViewRef?.reload()
                    },
                    onToggleDrawer = { d ->
                        spotlightVisible = false
                        activeDrawer = if (activeDrawer == d) ActiveDrawer.None else d
                    }
                )
            }
        }

        // Phone overlay: sleek Samsung One UI icon grid opens on two-finger tap
        if (!isTablet) {
            AnimatedVisibility(
                visible = mobileRailOpen,
                enter = fadeIn(tween(150)) + slideInVertically(
                    animationSpec = spring(dampingRatio = 0.78f, stiffness = Spring.StiffnessMediumLow)
                ) { it / 6 } + scaleIn(
                    initialScale = 0.94f,
                    animationSpec = spring(dampingRatio = 0.78f, stiffness = Spring.StiffnessMediumLow)
                ),
                exit = fadeOut(tween(120)) + slideOutVertically(tween(120)) { it / 8 } + scaleOut(targetScale = 0.95f, animationSpec = tween(120))
            ) {
                MobileGridMenuOverlay(
                    currentHost = if (isStartPage) "" else NanamiCore.formatHost(currentUrl),
                    canGoBack = canGoBack,
                    canGoForward = canGoForward,
                    isLoading = isLoading,
                    desktopSiteMode = desktopSiteMode,
                    isTranslated = isPageTranslated,
                    hasActiveDownloads = hasActiveDownloads,
                    hasRunningScripts = runningScriptsCount > 0,
                    canOpenInApp = !isStartPage && currentUrl.startsWith("http"),
                    onDismiss = { mobileRailOpen = false },
                    onHome = {
                        mobileRailOpen = false
                        loadStartPage(webViewRef)
                    },
                    onOpenSpotlight = {
                        mobileRailOpen = false
                        spotlightVisible = true
                    },
                    onOpenFind = {
                        mobileRailOpen = false
                        spotlightVisible = false
                        activeDrawer = ActiveDrawer.None
                        showFindBar = true
                    },
                    onBack = {
                        mobileRailOpen = false
                        webViewRef?.goBack()
                    },
                    onForward = {
                        mobileRailOpen = false
                        webViewRef?.goForward()
                    },
                    onBackLongPress = { openNavHistoryJump(false) },
                    onForwardLongPress = { openNavHistoryJump(true) },
                    onReloadOrStop = {
                        mobileRailOpen = false
                        if (isLoading) webViewRef?.stopLoading()
                        else if (isShowingErrorPage && lastFailedUrl.isNotBlank()) navigate(lastFailedUrl)
                        else if (isStartPage) loadStartPage(webViewRef)
                        else webViewRef?.reload()
                    },
                    onToggleDesktopSite = {
                        mobileRailOpen = false
                        desktopSiteMode = !desktopSiteMode
                        applyEffectiveUserAgent(reloadPage = true)
                    },
                    onOpenInApp = {
                        mobileRailOpen = false
                        val liveUrl = webViewRef?.url?.takeIf { it.startsWith("http://") || it.startsWith("https://") } ?: currentUrl
                        if (!openUrlInNativeApp(context, liveUrl)) {
                            Toast.makeText(context, "No native app found for this link", Toast.LENGTH_SHORT).show()
                        }
                    },
                    onNewWindow = {
                        mobileRailOpen = false
                        onOpenNewWindow(null)
                    },
                    onOpenDrawer = { d ->
                        mobileRailOpen = false
                        spotlightVisible = false
                        activeDrawer = d
                    }
                )
            }
        }

        AnimatedVisibility(
            visible = spotlightVisible,
            enter = fadeIn(tween(130)) + scaleIn(
                initialScale = 0.94f,
                animationSpec = spring(dampingRatio = 0.80f, stiffness = Spring.StiffnessMedium)
            ),
            exit = fadeOut(tween(100)) + scaleOut(targetScale = 0.96f, animationSpec = tween(100))
        ) {
            SpotlightOverlay(
                initialUrl = if (isStartPage) "" else currentUrl,
                historyEntries = historyList,
                searchEngines = searchEngines,
                useGoogleSuggestions = activeSearchEngine.autocompleteSource == "google",
                onDismiss = { spotlightVisible = false },
                onSubmit = { input, newWin -> handleSubmit(input, newWin) },
                onCopyLink = { url ->
                    if (url.isNotBlank()) {
                        val cm = context.getSystemService(Context.CLIPBOARD_SERVICE) as? ClipboardManager
                        cm?.setPrimaryClip(ClipData.newPlainText("URL", url))
                        Toast.makeText(context, "Link copied", Toast.LENGTH_SHORT).show()
                    }
                    spotlightVisible = false
                }
            )
        }

        val railOffset = if (isTablet) 47 else 0

        // Samsung One UI Downloads drawer (8-segment IDM-style split download manager + built-in yt-dlp)
        AnimatedVisibility(visible = activeDrawer == ActiveDrawer.Downloads, enter = fadeIn(tween(150)), exit = fadeOut(tween(150))) {
            var liveDlUrl by remember { mutableStateOf("") }
            var liveDlTitle by remember { mutableStateOf("") }
            LaunchedEffect(activeDrawer, currentUrl, currentTitle, activeLocalPdfUri) {
                if (activeDrawer == ActiveDrawer.Downloads) {
                    NanamiDownloadManager.refreshPresence(context)
                    if (activeLocalPdfUri != null) {
                        liveDlUrl = ""
                        liveDlTitle = currentTitle
                        return@LaunchedEffect
                    }
                    val wv = webViewRef
                    val rawU = wv?.url?.takeIf { it.startsWith("http://") || it.startsWith("https://") } ?: currentUrl
                    val rawT = wv?.title?.takeIf { it.isNotBlank() } ?: currentTitle
                    liveDlUrl = rawU
                    liveDlTitle = rawT
                    // Also read live SPA location.href + document.title directly (YouTube/YTM pushState!)
                    wv?.evaluateJavascript("JSON.stringify([location.href || '', document.title || ''])") { res ->
                        if (!res.isNullOrBlank() && res != "null") {
                            runCatching {
                                val unescaped = JSONTokener(res).nextValue() as? String ?: return@runCatching
                                val arr = JSONArray(unescaped)
                                val jsUrl = arr.optString(0, "")
                                val jsTitle = arr.optString(1, "")
                                if (jsUrl.startsWith("http://") || jsUrl.startsWith("https://")) {
                                    liveDlUrl = jsUrl
                                    currentUrl = jsUrl
                                    isStartPage = false
                                }
                                if (jsTitle.isNotBlank()) {
                                    liveDlTitle = jsTitle
                                    currentTitle = jsTitle
                                }
                            }
                        }
                    }
                }
            }
            SlideoutShell(
                railOffset,
                sidebarOnRight,
                if (downloadsOptionsMode) "Download Options" else "Downloads",
                onDismiss = {
                    downloadsOptionsMode = false
                    activeDrawer = ActiveDrawer.None
                }
            ) {
                val effectiveUrl = liveDlUrl.ifBlank { currentUrl }
                val effectiveTitle = liveDlTitle.ifBlank { currentTitle }
                val (isYtVideo, isYtMusic) = remember(effectiveUrl, isStartPage) {
                    if (isStartPage && !effectiveUrl.startsWith("http")) (false to false) else classifyYouTubeUrlMobile(effectiveUrl)
                }
                val canYtAudio = isYtVideo || isYtMusic

                if (downloadsOptionsMode) {
                    LazyColumn(
                        modifier = Modifier.fillMaxSize().padding(12.dp),
                        verticalArrangement = Arrangement.spacedBy(10.dp)
                    ) {
                        item {
                            DrawerTabChip("← Back to Downloads", false, Modifier.fillMaxWidth()) {
                                downloadsOptionsMode = false
                            }
                        }

                        // Downloads folder + Open / Change / Reset
                        item {
                            Column(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .clip(RoundedCornerShape(16.dp))
                                    .background(CardBg)
                                    .padding(14.dp),
                                verticalArrangement = Arrangement.spacedBy(10.dp)
                            ) {
                                Column(verticalArrangement = Arrangement.spacedBy(2.dp)) {
                                    Text("Downloads folder", color = TextPrimary, fontSize = 13.sp, fontWeight = FontWeight.SemiBold)
                                    Text(
                                        downloadFolderLabel,
                                        color = if (customDownloadTreeUri.isNotBlank()) OneUiBlue else TextMuted,
                                        fontSize = 11.sp,
                                        maxLines = 2,
                                        overflow = TextOverflow.Ellipsis
                                    )
                                }
                                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                                    DrawerTabChip("Open folder", false, Modifier.weight(1f)) {
                                        NanamiDownloadManager.openDownloadsFolder(context)
                                    }
                                    DrawerTabChip("Change location", true, Modifier.weight(1f)) {
                                        runCatching { downloadFolderPickerLauncher.launch(null) }
                                            .onFailure {
                                                Toast.makeText(context, "Could not open folder picker", Toast.LENGTH_SHORT).show()
                                            }
                                    }
                                }
                                if (customDownloadTreeUri.isNotBlank()) {
                                    DrawerTabChip("Reset to default Downloads", false, Modifier.fillMaxWidth()) {
                                        NanamiDownloadManager.setCustomDownloadFolder(context, null)
                                        Toast.makeText(context, "Reset to default Downloads folder", Toast.LENGTH_SHORT).show()
                                    }
                                }
                            }
                        }

                        // Always ask where to save each file
                        item {
                            Row(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .clip(RoundedCornerShape(16.dp))
                                    .background(if (askDownloadLocation) MasterOnBg else CardBg)
                                    .clickable { NanamiDownloadManager.setAskDownloadLocation(context, !askDownloadLocation) }
                                    .padding(horizontal = 14.dp, vertical = 11.dp),
                                verticalAlignment = Alignment.CenterVertically
                            ) {
                                Column(modifier = Modifier.weight(1f)) {
                                    Text(
                                        "Always ask where to save",
                                        color = if (askDownloadLocation) OneUiBlue else TextPrimary,
                                        fontSize = 13.sp,
                                        fontWeight = FontWeight.SemiBold
                                    )
                                    Text(
                                        if (askDownloadLocation) "Prompt for name & folder before downloading" else "Save directly to Downloads folder",
                                        color = TextMuted,
                                        fontSize = 11.sp,
                                        maxLines = 1,
                                        overflow = TextOverflow.Ellipsis
                                    )
                                }
                                OneUiSwitch(
                                    checked = askDownloadLocation,
                                    onCheckedChange = { NanamiDownloadManager.setAskDownloadLocation(context, it) }
                                )
                            }
                        }

                        // Single-node download
                        item {
                            Row(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .clip(RoundedCornerShape(16.dp))
                                    .background(if (singleNodeDownload) MasterOnBg else CardBg)
                                    .clickable { NanamiDownloadManager.setSingleNodeDownload(context, !singleNodeDownload) }
                                    .padding(horizontal = 14.dp, vertical = 11.dp),
                                verticalAlignment = Alignment.CenterVertically
                            ) {
                                Column(modifier = Modifier.weight(1f)) {
                                    Text(
                                        "Single-node download",
                                        color = if (singleNodeDownload) OneUiBlue else TextPrimary,
                                        fontSize = 13.sp,
                                        fontWeight = FontWeight.SemiBold
                                    )
                                    Text(
                                        if (singleNodeDownload) "Single connection (1 part per download)" else "Multi-part (up to 8 parallel connections)",
                                        color = TextMuted,
                                        fontSize = 11.sp,
                                        maxLines = 1,
                                        overflow = TextOverflow.Ellipsis
                                    )
                                }
                                OneUiSwitch(
                                    checked = singleNodeDownload,
                                    onCheckedChange = { NanamiDownloadManager.setSingleNodeDownload(context, it) }
                                )
                            }
                        }

                        // Seed torrents on Wi-Fi
                        item {
                            Row(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .clip(RoundedCornerShape(16.dp))
                                    .background(if (seedTorrentsOnWifi) MasterOnBg else CardBg)
                                    .clickable { NanamiDownloadManager.setSeedTorrentsOnWifi(context, !seedTorrentsOnWifi) }
                                    .padding(horizontal = 14.dp, vertical = 11.dp),
                                verticalAlignment = Alignment.CenterVertically
                            ) {
                                Column(modifier = Modifier.weight(1f)) {
                                    Text(
                                        "Seed torrents on Wi-Fi",
                                        color = if (seedTorrentsOnWifi) OneUiBlue else TextPrimary,
                                        fontSize = 13.sp,
                                        fontWeight = FontWeight.SemiBold
                                    )
                                    Text(
                                        when {
                                            !seedTorrentsOnWifi -> "Auto-stops seeding when finished"
                                            onWifiNetwork -> "Seeds finished torrents on Wi-Fi"
                                            else -> "Paused until connected to Wi-Fi"
                                        },
                                        color = if (seedTorrentsOnWifi && !onWifiNetwork) Color(0xFFF5B841) else TextMuted,
                                        fontSize = 11.sp,
                                        maxLines = 1,
                                        overflow = TextOverflow.Ellipsis
                                    )
                                }
                                OneUiSwitch(
                                    checked = seedTorrentsOnWifi,
                                    onCheckedChange = { NanamiDownloadManager.setSeedTorrentsOnWifi(context, it) }
                                )
                            }
                        }

                        // YouTube / YouTube Music quick card inside options
                        item {
                            Column(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .clip(RoundedCornerShape(16.dp))
                                    .background(CardBg)
                                    .padding(12.dp),
                                verticalArrangement = Arrangement.spacedBy(7.dp)
                            ) {
                                Text(
                                    text = when {
                                        isYtVideo -> "YouTube video detected"
                                        isYtMusic -> "YouTube Music detected"
                                        else -> "Open a YouTube or YTM video to download"
                                    },
                                    color = if (canYtAudio) OneUiBlue else TextMuted,
                                    fontSize = 11.sp,
                                    fontWeight = FontWeight.SemiBold,
                                    maxLines = 1,
                                    overflow = TextOverflow.Ellipsis
                                )
                                Box(
                                    modifier = Modifier
                                        .fillMaxWidth()
                                        .height(36.dp)
                                        .clip(RoundedCornerShape(10.dp))
                                        .background(if (isYtVideo) AccentPill else Color(0xFF14161C))
                                        .clickable(enabled = isYtVideo) {
                                            maybeRequestDownloadNotificationPerm()
                                            NanamiDownloadManager.startYouTubeDownload(context, effectiveUrl, effectiveTitle, "mp4")
                                            downloadsOptionsMode = false
                                        },
                                    contentAlignment = Alignment.Center
                                ) {
                                    Text(
                                        "MP4 Video",
                                        color = if (isYtVideo) AccentFg else Color(0xFF555B6C),
                                        fontSize = 12.sp,
                                        fontWeight = FontWeight.SemiBold
                                    )
                                }
                                Row(horizontalArrangement = Arrangement.spacedBy(7.dp)) {
                                    Box(
                                        modifier = Modifier
                                            .weight(1f)
                                            .height(36.dp)
                                            .clip(RoundedCornerShape(10.dp))
                                            .background(if (canYtAudio) AccentPill else Color(0xFF14161C))
                                            .clickable(enabled = canYtAudio) {
                                                maybeRequestDownloadNotificationPerm()
                                                NanamiDownloadManager.startYouTubeDownload(context, effectiveUrl, effectiveTitle, "m4a")
                                                downloadsOptionsMode = false
                                            },
                                        contentAlignment = Alignment.Center
                                    ) {
                                        Text(
                                            "M4A Audio",
                                            color = if (canYtAudio) AccentFg else Color(0xFF555B6C),
                                            fontSize = 12.sp,
                                            fontWeight = FontWeight.SemiBold
                                        )
                                    }
                                    Box(
                                        modifier = Modifier
                                            .weight(1f)
                                            .height(36.dp)
                                            .clip(RoundedCornerShape(10.dp))
                                            .background(if (canYtAudio) AccentPill else Color(0xFF14161C))
                                            .clickable(enabled = canYtAudio) {
                                                maybeRequestDownloadNotificationPerm()
                                                NanamiDownloadManager.startYouTubeDownload(context, effectiveUrl, effectiveTitle, "mp3")
                                                downloadsOptionsMode = false
                                            },
                                        contentAlignment = Alignment.Center
                                    ) {
                                        Text(
                                            "MP3 Audio",
                                            color = if (canYtAudio) AccentFg else Color(0xFF555B6C),
                                            fontSize = 12.sp,
                                            fontWeight = FontWeight.SemiBold
                                        )
                                    }
                                }
                            }
                        }

                        if (downloadsList.isNotEmpty()) {
                            item {
                                DrawerTabChip("Clear finished downloads", false, Modifier.fillMaxWidth()) {
                                    pendingConfirm = ConfirmActionState(
                                        title = "Clear finished downloads?",
                                        message = "Remove all finished entries from this list? Your downloaded files stay on your device.",
                                        confirmLabel = "Clear",
                                        isDestructive = false,
                                        onConfirm = { NanamiDownloadManager.clearFinished(context) }
                                    )
                                }
                            }
                        }
                    }
                } else {
                    Column(modifier = Modifier.fillMaxSize().padding(12.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
                        LazyColumn(modifier = Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(10.dp)) {
                            if (downloadsList.isEmpty()) {
                                item {
                                    Text(
                                        if (singleNodeDownload) {
                                            "No downloads yet. Single-node download is enabled (1 connection per download)."
                                        } else {
                                            "No downloads yet. Files you download are automatically split into up to 8 fast parallel parts."
                                        },
                                        color = TextMuted,
                                        fontSize = 12.sp,
                                        modifier = Modifier.padding(12.dp)
                                    )
                                }
                            } else {
                                items(downloadsList, key = { it.id }) { item ->
                                    AndroidDownloadCard(
                                        item = item,
                                        isRecapturing = (recaptureTargetId == item.id),
                                        onRecapture = {
                                            if (recaptureTargetId == item.id) {
                                                recaptureTargetId = null
                                                recaptureTargetName = ""
                                            } else {
                                                if (item.status == AndroidDownloadStatus.Connecting || item.status == AndroidDownloadStatus.Downloading) {
                                                    NanamiDownloadManager.pause(item.id)
                                                }
                                                recaptureTargetId = item.id
                                                recaptureTargetName = item.filename
                                                activeDrawer = ActiveDrawer.None
                                                val targetSite = item.sourcePageUrl.ifBlank { extractOriginUrlMobile(item.url) }
                                                if (targetSite.startsWith("http://") || targetSite.startsWith("https://")) {
                                                    navigate(targetSite)
                                                } else {
                                                    spotlightVisible = true
                                                    Toast.makeText(context, "Open the download page and tap the link to resume", Toast.LENGTH_SHORT).show()
                                                }
                                            }
                                        },
                                        onPause = { NanamiDownloadManager.pause(item.id) },
                                        onResume = {
                                            maybeRequestDownloadNotificationPerm()
                                            NanamiDownloadManager.resume(context, item.id)
                                        },
                                        onCancel = { NanamiDownloadManager.cancel(context, item.id) },
                                        onRetry = {
                                            maybeRequestDownloadNotificationPerm()
                                            NanamiDownloadManager.retry(context, item.id)
                                        },
                                        onOpen = { NanamiDownloadManager.openDownloadedFile(context, item) },
                                        onCopyPath = { NanamiDownloadManager.copyFilePath(context, item) },
                                        onDeleteFile = { permanent ->
                                            pendingConfirm = ConfirmActionState(
                                                title = if (permanent) "Permanently delete file?" else "Delete downloaded file?",
                                                message = if (permanent) {
                                                    "Permanently delete \"${item.filename}\"? This skips Trash and cannot be undone."
                                                } else {
                                                    "Delete \"${item.filename}\" from your device and remove it from Downloads? (Long-press Delete file to skip Trash.)"
                                                },
                                                confirmLabel = if (permanent) "Delete forever" else "Delete file",
                                                isDestructive = true,
                                                onConfirm = {
                                                    if (recaptureTargetId == item.id) {
                                                        recaptureTargetId = null
                                                        recaptureTargetName = ""
                                                    }
                                                    NanamiDownloadManager.deleteFileAndRemove(context, item.id, permanent)
                                                }
                                            )
                                        },
                                        onRemove = {
                                            pendingConfirm = ConfirmActionState(
                                                title = "Remove from Downloads list?",
                                                message = "Remove \"${item.filename}\" from this list? The downloaded file stays on your device.",
                                                confirmLabel = "Remove",
                                                isDestructive = false,
                                                onConfirm = {
                                                    if (recaptureTargetId == item.id) {
                                                        recaptureTargetId = null
                                                        recaptureTargetName = ""
                                                    }
                                                    NanamiDownloadManager.remove(context, item.id)
                                                }
                                            )
                                        }
                                    )
                                }
                            }
                        }

                        // Compact single-row footer -> opens Download Options sub-page
                        val dlOptSummary = buildList {
                            if (askDownloadLocation) add("Ask location")
                            if (singleNodeDownload) add("Single-node")
                            if (seedTorrentsOnWifi) add("Wi-Fi seed")
                        }.joinToString(" • ").ifBlank { "Folder, ask location, single-node & seeding" }
                        Row(
                            modifier = Modifier
                                .fillMaxWidth()
                                .clip(RoundedCornerShape(16.dp))
                                .background(CardBg)
                                .clickable { downloadsOptionsMode = true }
                                .padding(horizontal = 14.dp, vertical = 11.dp),
                            verticalAlignment = Alignment.CenterVertically
                        ) {
                            Column(modifier = Modifier.weight(1f)) {
                                Text("Download Options", color = TextPrimary, fontSize = 13.sp, fontWeight = FontWeight.SemiBold)
                                Text(dlOptSummary, color = TextMuted, fontSize = 11.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
                            }
                            Icon(Icons.Rounded.ChevronRight, null, tint = TextMuted, modifier = Modifier.size(18.dp))
                        }
                    }
                }
            }
        }

        // Samsung One UI Translate drawer (target language picker + Always translate site)
        AnimatedVisibility(visible = activeDrawer == ActiveDrawer.Translate, enter = fadeIn(tween(150)), exit = fadeOut(tween(150))) {
            val host = if (isStartPage) "" else NanamiCore.formatHost(currentUrl).lowercase()
            val autoOn = host.isNotEmpty() && host in autoTranslateSites
            val langName = ANDROID_TRANSLATE_LANGS.firstOrNull { it.first == translateTargetLang }?.second ?: "English"

            SlideoutShell(railOffset, sidebarOnRight, "Translate", onDismiss = { activeDrawer = ActiveDrawer.None }) {
                LazyColumn(
                    modifier = Modifier.fillMaxSize().padding(14.dp),
                    verticalArrangement = Arrangement.spacedBy(10.dp)
                ) {
                    item {
                        Row(
                            modifier = Modifier
                                .fillMaxWidth()
                                .clip(RoundedCornerShape(18.dp))
                                .background(if (isPageTranslated) MasterOnBg else CardBg)
                                .clickable(enabled = host.isNotEmpty()) { setPageTranslateEnabled(!isPageTranslated) }
                                .padding(horizontal = 16.dp, vertical = 12.dp),
                            verticalAlignment = Alignment.CenterVertically
                        ) {
                            Column(modifier = Modifier.weight(1f)) {
                                Text(if (isPageTranslated) "Translated" else "Translate page", color = if (isPageTranslated) OneUiBlue else TextPrimary, fontSize = 15.sp, fontWeight = FontWeight.SemiBold)
                                Text(
                                    if (host.isEmpty()) "Open a site to translate" else if (isPageTranslated) "Showing in $langName" else "Auto-detect to $langName",
                                    color = TextMuted, fontSize = 11.sp, maxLines = 1, overflow = TextOverflow.Ellipsis
                                )
                            }
                            OneUiSwitch(checked = isPageTranslated, onCheckedChange = { if (host.isNotEmpty()) setPageTranslateEnabled(it) })
                        }
                    }

                    item {
                        Row(
                            modifier = Modifier
                                .fillMaxWidth()
                                .clip(RoundedCornerShape(16.dp))
                                .background(CardBg)
                                .clickable(enabled = host.isNotEmpty()) {
                                    val next = if (autoOn) autoTranslateSites - host else autoTranslateSites + host
                                    autoTranslateSites = next
                                    prefs.edit().putStringSet("auto_translate_sites", next).apply()
                                    if (!autoOn && !isPageTranslated) setPageTranslateEnabled(true)
                                }
                                .padding(horizontal = 16.dp, vertical = 10.dp),
                            verticalAlignment = Alignment.CenterVertically
                        ) {
                            Column(modifier = Modifier.weight(1f)) {
                                Text("Always translate site", color = if (host.isEmpty()) TextMuted else TextPrimary, fontSize = 13.sp, fontWeight = FontWeight.SemiBold)
                                Text(host.ifEmpty { "No active site" }, color = if (autoOn) OneUiBlue else TextMuted, fontSize = 11.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
                            }
                            OneUiSwitch(checked = autoOn, onCheckedChange = { want ->
                                if (host.isNotEmpty()) {
                                    val next = if (want) autoTranslateSites + host else autoTranslateSites - host
                                    autoTranslateSites = next
                                    prefs.edit().putStringSet("auto_translate_sites", next).apply()
                                    if (want && !isPageTranslated) setPageTranslateEnabled(true)
                                }
                            })
                        }
                    }

                    item {
                        Text("Translate into", color = TextMuted, fontSize = 11.sp, fontWeight = FontWeight.SemiBold, modifier = Modifier.padding(start = 4.dp, top = 2.dp))
                    }

                    items(ANDROID_TRANSLATE_LANGS, key = { it.first }) { (code, name) ->
                        val sel = code == translateTargetLang
                        Row(
                            modifier = Modifier
                                .fillMaxWidth()
                                .clip(RoundedCornerShape(12.dp))
                                .background(if (sel) MasterOnBg else CardBg)
                                .clickable {
                                    translateTargetLang = code
                                    prefs.edit().putString("translate_target_lang", code).apply()
                                    if (host.isNotEmpty()) {
                                        if (isPageTranslated) setPageTranslateEnabled(false)
                                        setPageTranslateEnabled(true)
                                    }
                                }
                                .padding(horizontal = 14.dp, vertical = 11.dp),
                            verticalAlignment = Alignment.CenterVertically
                        ) {
                            Text(name, color = if (sel) OneUiBlue else TextPrimary, fontSize = 13.sp, fontWeight = FontWeight.SemiBold, modifier = Modifier.weight(1f))
                            if (sel) Text("✓", color = OneUiBlue, fontSize = 14.sp, fontWeight = FontWeight.Bold)
                        }
                    }
                }
            }
        }

        // Password Manager drawer (hidden by default behind biometric/device lock + live search + LAN device sync + CSV import)
        AnimatedVisibility(visible = activeDrawer == ActiveDrawer.Passwords, enter = fadeIn(tween(150)), exit = fadeOut(tween(150))) {
            val currentHost = if (isStartPage) "" else NanamiCore.formatHost(currentUrl).lowercase()
            val query = passwordSearch.trim().lowercase()
            val filtered = remember(savedPasswords, query, currentHost, currentUrl) {
                savedPasswords
                    .filter { p ->
                        query.isEmpty() ||
                            p.siteName.lowercase().contains(query) ||
                            p.url.lowercase().contains(query) ||
                            p.username.lowercase().contains(query)
                    }
                    .sortedByDescending { p ->
                        !isStartPage && (credentialMatchesPageUrl(p, currentUrl) ||
                            (currentHost.isNotEmpty() && (p.url.lowercase().contains(currentHost) || p.siteName.lowercase().contains(currentHost))))
                    }
            }

            SlideoutShell(
                railOffset,
                sidebarOnRight,
                when {
                    passwordSyncMode -> "Sync Devices"
                    passwordOptionsMode -> "Password Options"
                    else -> "Password Manager"
                },
                onDismiss = {
                    passwordsRevealed = false
                    passwordSyncMode = false
                    passwordOptionsMode = false
                    activeDrawer = ActiveDrawer.None
                }
            ) {
                if (passwordSyncMode) {
                    var recvCode by remember { mutableStateOf("") }
                    var recvAddr by remember { mutableStateOf("") }
                    var shareCode by remember { mutableStateOf("") }
                    var shareAddr by remember { mutableStateOf("") }
                    var shareCount by remember { mutableIntStateOf(0) }
                    var vaultPeers by remember { mutableStateOf<List<VaultPeer>>(emptyList()) }
                    var selectedPeer by remember { mutableStateOf<VaultPeer?>(null) }
                    var pinInput by remember { mutableStateOf("") }
                    var pulling by remember { mutableStateOf(false) }
                    var syncStatus by remember { mutableStateOf("") }
                    var syncError by remember { mutableStateOf(false) }

                    LaunchedEffect(passwordSyncMode) {
                        while (passwordSyncMode) {
                            val receivedTsv = NanamiCore.vaultTakeReceived()
                            if (!receivedTsv.isNullOrEmpty()) {
                                val (merged, added, skipped) = mergeMissingPasswordsFromTsv(context, savedPasswords, receivedTsv)
                                savedPasswords = merged
                                if (added > 0) pushAutofillForPage(webViewRef, currentUrl, merged)
                                recvCode = ""
                                recvAddr = ""
                                syncError = false
                                syncStatus = if (added > 0) {
                                    "Received & added $added missing login(s)" + if (skipped > 0) " ($skipped already saved)" else ""
                                } else {
                                    "All $skipped login(s) from PC are already saved here."
                                }
                            }
                            if (recvCode.isNotEmpty() && !NanamiCore.vaultReceiveIsActive()) {
                                recvCode = ""
                                recvAddr = ""
                            }
                            val peers = NanamiCore.vaultGetPeers()
                            vaultPeers = peers
                            if (selectedPeer != null && peers.none { it.ip == selectedPeer?.ip && it.port == selectedPeer?.port }) {
                                selectedPeer = null
                            }
                            if (selectedPeer == null && peers.size == 1) {
                                selectedPeer = peers.first()
                            }
                            if (shareCode.isNotEmpty() && !NanamiCore.vaultShareIsActive()) {
                                shareCode = ""
                                shareAddr = ""
                            }
                            delay(600)
                        }
                    }

                    val startShareAction = {
                        if (savedPasswords.isEmpty()) {
                            syncStatus = "No saved passwords on this device to share."
                            syncError = true
                        } else {
                            val listSnapshot = savedPasswords
                            syncStatus = "Starting local Wi-Fi share..."
                            syncError = false
                            scope.launch {
                                val pair = withContext(Dispatchers.IO) {
                                    val tsv = serializePasswordsToTsv(listSnapshot)
                                    val sess = NanamiCore.vaultShareStart(tsv, listSnapshot.size)
                                    val ip = if (sess != null) NanamiCore.syncLocalIp() else ""
                                    sess to ip
                                }
                                val sess = pair.first
                                if (sess != null) {
                                    shareCode = sess.code
                                    shareAddr = "${pair.second}:${sess.port}"
                                    shareCount = listSnapshot.size
                                    syncStatus = "Sharing ready! Enter the address & code on your PC."
                                    syncError = false
                                } else {
                                    syncStatus = "Could not start local Wi-Fi share."
                                    syncError = true
                                }
                            }
                        }
                    }

                    LazyColumn(
                        modifier = Modifier.fillMaxSize().padding(12.dp),
                        verticalArrangement = Arrangement.spacedBy(10.dp)
                    ) {
                        item {
                            DrawerTabChip("← Back to Password Options", false, Modifier.fillMaxWidth()) {
                                passwordSyncMode = false
                            }
                        }

                        if (syncStatus.isNotEmpty()) {
                            item {
                                Text(
                                    syncStatus,
                                    color = if (syncError) Color(0xFFFF6B6B) else Color(0xFF3ECF8E),
                                    fontSize = 12.sp,
                                    modifier = Modifier.padding(horizontal = 4.dp)
                                )
                            }
                        }

                        // Card 1: Receive missing passwords directly from PC (works even on Windows Public Wi-Fi!)
                        item {
                            val isReceiving = recvCode.isNotEmpty() && NanamiCore.vaultReceiveIsActive()
                            Column(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .clip(RoundedCornerShape(16.dp))
                                    .background(if (isReceiving) MasterOnBg else CardBg)
                                    .padding(14.dp),
                                verticalArrangement = Arrangement.spacedBy(8.dp)
                            ) {
                                Text("Receive missing from PC", color = TextPrimary, fontSize = 13.sp, fontWeight = FontWeight.SemiBold)
                                if (isReceiving) {
                                    val fmtCode = if (recvCode.length == 6) "${recvCode.substring(0, 3)} ${recvCode.substring(3)}" else recvCode
                                    Text(
                                        fmtCode,
                                        color = OneUiBlue,
                                        fontSize = 26.sp,
                                        fontWeight = FontWeight.Bold,
                                        fontFamily = FontFamily.Monospace,
                                        textAlign = TextAlign.Center,
                                        modifier = Modifier.fillMaxWidth()
                                    )
                                    Text(
                                        "Address: $recvAddr",
                                        color = TextPrimary,
                                        fontSize = 12.sp,
                                        fontFamily = FontFamily.Monospace,
                                        textAlign = TextAlign.Center,
                                        modifier = Modifier.fillMaxWidth()
                                    )
                                    Text(
                                        "On PC: Passwords > Sync devices > Send to phone",
                                        color = TextMuted,
                                        fontSize = 11.sp,
                                        textAlign = TextAlign.Center,
                                        modifier = Modifier.fillMaxWidth()
                                    )
                                    DrawerTabChip("Stop listening", false, Modifier.fillMaxWidth()) {
                                        NanamiCore.vaultReceiveStop()
                                        recvCode = ""
                                        recvAddr = ""
                                    }
                                } else {
                                    Text("Works on any Wi-Fi (even Public Wi-Fi). PC sends encrypted missing logins straight to your phone.", color = TextMuted, fontSize = 11.sp)
                                    DrawerTabChip("Receive from PC", true, Modifier.fillMaxWidth()) {
                                        syncStatus = "Opening local receiver..."
                                        syncError = false
                                        scope.launch {
                                            val rx = withContext(Dispatchers.IO) { NanamiCore.vaultReceiveStart() }
                                            if (rx != null) {
                                                recvCode = rx.code
                                                recvAddr = "${rx.ip}:${rx.port}"
                                                syncStatus = "Listening! Type the address & code on your PC."
                                                syncError = false
                                            } else {
                                                syncStatus = "Could not open local receiver."
                                                syncError = true
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // Card 2: Share from this phone (PC can pull outbound)
                        item {
                            val isSharing = shareCode.isNotEmpty() && NanamiCore.vaultShareIsActive()
                            Column(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .clip(RoundedCornerShape(16.dp))
                                    .background(if (isSharing) MasterOnBg else CardBg)
                                    .padding(14.dp),
                                verticalArrangement = Arrangement.spacedBy(8.dp)
                            ) {
                                Text("Share from this phone", color = TextPrimary, fontSize = 13.sp, fontWeight = FontWeight.SemiBold)
                                if (isSharing) {
                                    val fmtCode = if (shareCode.length == 6) "${shareCode.substring(0, 3)} ${shareCode.substring(3)}" else shareCode
                                    Text(
                                        fmtCode,
                                        color = OneUiBlue,
                                        fontSize = 24.sp,
                                        fontWeight = FontWeight.Bold,
                                        fontFamily = FontFamily.Monospace,
                                        textAlign = TextAlign.Center,
                                        modifier = Modifier.fillMaxWidth()
                                    )
                                    Text(
                                        "Address: $shareAddr  •  $shareCount logins",
                                        color = TextMuted,
                                        fontSize = 11.sp,
                                        fontFamily = FontFamily.Monospace,
                                        textAlign = TextAlign.Center,
                                        modifier = Modifier.fillMaxWidth()
                                    )
                                    DrawerTabChip("Stop sharing", false, Modifier.fillMaxWidth()) {
                                        NanamiCore.vaultShareStop()
                                        shareCode = ""
                                        shareAddr = ""
                                    }
                                } else {
                                    Text("Send this phone's missing passwords to your PC or another device", color = TextMuted, fontSize = 11.sp)
                                    DrawerTabChip("Share on Wi-Fi", false, Modifier.fillMaxWidth()) {
                                        if (passwordsRevealed) {
                                            startShareAction()
                                        } else {
                                            authenticateDeviceLock(
                                                context = context,
                                                onVerified = {
                                                    passwordsRevealed = true
                                                    startShareAction()
                                                },
                                                onDenied = {
                                                    syncStatus = "Verification required to share passwords."
                                                    syncError = true
                                                }
                                            )
                                        }
                                    }
                                }
                            }
                        }

                        if (vaultPeers.isNotEmpty()) {
                            item {
                                Text("Nearby sharing devices", color = TextMuted, fontSize = 11.sp, fontWeight = FontWeight.SemiBold, modifier = Modifier.padding(start = 4.dp))
                            }
                            items(vaultPeers, key = { "${it.ip}:${it.port}" }) { peer ->
                                val sel = selectedPeer?.ip == peer.ip && selectedPeer?.port == peer.port
                                Column(
                                    modifier = Modifier
                                        .fillMaxWidth()
                                        .clip(RoundedCornerShape(14.dp))
                                        .background(if (sel) MasterOnBg else CardBg)
                                        .clickable { selectedPeer = peer }
                                        .padding(12.dp)
                                ) {
                                    Text(peer.deviceName, color = if (sel) OneUiBlue else TextPrimary, fontSize = 13.sp, fontWeight = FontWeight.SemiBold, maxLines = 1, overflow = TextOverflow.Ellipsis)
                                    Text("${peer.platform}  •  ${peer.count} logins", color = TextMuted, fontSize = 11.sp)
                                }
                            }
                            selectedPeer?.let { peer ->
                                item {
                                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalAlignment = Alignment.CenterVertically) {
                                        Box(
                                            modifier = Modifier
                                                .weight(1f)
                                                .clip(RoundedCornerShape(10.dp))
                                                .background(CardBg)
                                                .border(1.dp, CardBorder, RoundedCornerShape(10.dp))
                                                .padding(horizontal = 12.dp, vertical = 10.dp)
                                        ) {
                                            if (pinInput.isEmpty()) Text("6-digit code", color = TextMuted, fontSize = 13.sp)
                                            BasicTextField(
                                                value = pinInput,
                                                onValueChange = { v -> pinInput = v.filter { it.isDigit() }.take(6) },
                                                singleLine = true,
                                                keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Number, imeAction = ImeAction.Done),
                                                cursorBrush = SolidColor(OneUiBlue),
                                                textStyle = LocalTextStyle.current.copy(color = TextPrimary, fontSize = 14.sp, fontFamily = FontFamily.Monospace),
                                                modifier = Modifier.fillMaxWidth()
                                            )
                                        }
                                        DrawerTabChip(if (pulling) "Syncing..." else "Pull", true, Modifier.weight(1f)) {
                                            if (pulling || pinInput.length < 6) return@DrawerTabChip
                                            pulling = true
                                            syncStatus = "Connecting to ${peer.deviceName}..."
                                            syncError = false
                                            scope.launch {
                                                val res = withContext(Dispatchers.IO) { NanamiCore.vaultPull(peer.ip, peer.port, pinInput) }
                                                pulling = false
                                                if (res.ok) {
                                                    val (merged, added, skipped) = mergeMissingPasswordsFromTsv(context, savedPasswords, res.tsv)
                                                    savedPasswords = merged
                                                    if (added > 0) pushAutofillForPage(webViewRef, currentUrl, merged)
                                                    pinInput = ""
                                                    syncError = false
                                                    syncStatus = if (added > 0) "Added $added missing login(s)" else "All $skipped login(s) already saved."
                                                } else if (res.errorCode == -2) {
                                                    syncStatus = "Wrong or expired 6-digit code."
                                                    syncError = true
                                                } else {
                                                    syncStatus = "Blocked by PC firewall. Use 'Receive from PC' above instead!"
                                                    syncError = true
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                } else if (passwordOptionsMode) {
                    val selectAutofillMode: (Boolean) -> Unit = { useOs ->
                        if (useOsAutofill != useOs) {
                            useOsAutofill = useOs
                            prefs.edit().putBoolean("autofill_use_os", useOs).apply()
                            pushAutofillForPage(webViewRef, currentUrl, savedPasswords, useOs)
                            if (useOs && webViewRef != null && !isStartPage && !isShowingErrorPage) {
                                webViewRef?.evaluateJavascript(
                                    "(window.__nanamiAutofill && window.__nanamiAutofill.wasConditionalBlocked && window.__nanamiAutofill.wasConditionalBlocked()) ? '1' : '0'"
                                ) { res ->
                                    if (res == "\"1\"" || res == "1") {
                                        webViewRef?.reload()
                                    }
                                }
                            }
                        }
                    }
                    LazyColumn(
                        modifier = Modifier.fillMaxSize().padding(12.dp),
                        verticalArrangement = Arrangement.spacedBy(10.dp)
                    ) {
                        item {
                            DrawerTabChip("← Back to Passwords", false, Modifier.fillMaxWidth()) {
                                passwordOptionsMode = false
                            }
                        }
                        item {
                            Text("Autofill provider", color = TextMuted, fontSize = 11.sp, fontWeight = FontWeight.SemiBold, modifier = Modifier.padding(horizontal = 4.dp))
                        }
                        item {
                            Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
                                AutofillModeOptionRow(
                                    selected = !useOsAutofill,
                                    title = "In-app Password Autofill",
                                    subtitle = null,
                                    onClick = { selectAutofillMode(false) }
                                )
                                AutofillModeOptionRow(
                                    selected = useOsAutofill,
                                    title = "OS & External Password Autofill",
                                    subtitle = "For accounts with passkeys",
                                    onClick = { selectAutofillMode(true) }
                                )
                            }
                        }
                        item {
                            Text("Sync & Backup", color = TextMuted, fontSize = 11.sp, fontWeight = FontWeight.SemiBold, modifier = Modifier.padding(start = 4.dp, end = 4.dp, top = 4.dp))
                        }
                        item {
                            Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                                DrawerTabChip("Sync devices on Wi-Fi", true, Modifier.fillMaxWidth()) {
                                    passwordSyncMode = true
                                }
                                DrawerTabChip("Import from other browsers", false, Modifier.fillMaxWidth()) {
                                    csvImportLauncher.launch(arrayOf("text/*", "application/octet-stream", "*/*"))
                                }
                                Box(
                                    modifier = Modifier
                                        .fillMaxWidth()
                                        .height(36.dp)
                                        .clip(RoundedCornerShape(10.dp))
                                        .background(if (passwordsRevealed) CardBg else CardBg.copy(alpha = 0.45f))
                                        .clickable(enabled = passwordsRevealed) {
                                            csvExportLauncher.launch("nanami-passwords.csv")
                                        },
                                    contentAlignment = Alignment.Center
                                ) {
                                    Text(
                                        text = if (passwordsRevealed) "Export to other browsers" else "Export to other browsers (unlock first)",
                                        color = if (passwordsRevealed) TextPrimary else TextMuted.copy(alpha = 0.55f),
                                        fontSize = 12.sp,
                                        fontWeight = FontWeight.Medium
                                    )
                                }
                            }
                        }
                    }
                } else {
                    Column(modifier = Modifier.fillMaxSize().padding(12.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
                        // Master privacy toggle (hidden by default; requires Android Biometric / Lock Credentials to reveal)
                        val toggleReveal: (Boolean) -> Unit = { wantShow ->
                            if (!wantShow) {
                                passwordsRevealed = false
                            } else {
                                authenticateDeviceLock(
                                    context = context,
                                    onVerified = { passwordsRevealed = true },
                                    onDenied = {
                                        passwordsRevealed = false
                                        Toast.makeText(context, "Verification required to show passwords", Toast.LENGTH_SHORT).show()
                                    }
                                )
                            }
                        }
                        Row(
                            modifier = Modifier
                                .fillMaxWidth()
                                .clip(RoundedCornerShape(16.dp))
                                .background(if (passwordsRevealed) MasterOnBg else CardBg)
                                .clickable { toggleReveal(!passwordsRevealed) }
                                .padding(horizontal = 14.dp, vertical = 10.dp),
                            verticalAlignment = Alignment.CenterVertically
                        ) {
                            Column(modifier = Modifier.weight(1f)) {
                                Text(if (passwordsRevealed) "Shown" else "Locked", color = if (passwordsRevealed) OneUiBlue else TextPrimary, fontSize = 14.sp, fontWeight = FontWeight.SemiBold)
                                Text("${savedPasswords.size} saved login(s)", color = TextMuted, fontSize = 11.sp)
                            }
                            OneUiSwitch(checked = passwordsRevealed, onCheckedChange = toggleReveal)
                        }

                        if (passwordsRevealed) {
                            // Search box
                            Box(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .clip(RoundedCornerShape(12.dp))
                                    .background(CardBg)
                                    .border(1.dp, CardBorder, RoundedCornerShape(12.dp))
                                    .padding(horizontal = 12.dp, vertical = 9.dp)
                            ) {
                                if (passwordSearch.isEmpty()) {
                                    Text("Search sites or usernames", color = TextMuted, fontSize = 13.sp)
                                }
                                BasicTextField(
                                    value = passwordSearch,
                                    onValueChange = { passwordSearch = it },
                                    singleLine = true,
                                    cursorBrush = SolidColor(OneUiBlue),
                                    textStyle = LocalTextStyle.current.copy(color = TextPrimary, fontSize = 13.sp),
                                    modifier = Modifier.fillMaxWidth()
                                )
                            }

                            LazyColumn(modifier = Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                                if (filtered.isEmpty()) {
                                    item {
                                        Text(
                                            if (savedPasswords.isEmpty()) "No saved logins yet. Add one below or open Password Options to sync or import." else "No matching logins.",
                                            color = TextMuted,
                                            fontSize = 12.sp,
                                            modifier = Modifier.padding(8.dp)
                                        )
                                    }
                                } else {
                                    items(filtered, key = { it.id }) { item ->
                                        val isMatch = !isStartPage && (credentialMatchesPageUrl(item, currentUrl) ||
                                            (currentHost.isNotEmpty() && (item.url.lowercase().contains(currentHost) || item.siteName.lowercase().contains(currentHost))))
                                        Column(
                                            modifier = Modifier
                                                .fillMaxWidth()
                                                .clip(RoundedCornerShape(14.dp))
                                                .background(if (isMatch) MasterOnBg else CardBg)
                                                .clickable { editingPassword = item }
                                                .padding(12.dp),
                                            verticalArrangement = Arrangement.spacedBy(8.dp)
                                        ) {
                                            Column {
                                                Text(item.siteName.ifBlank { item.url }, color = TextPrimary, fontSize = 13.sp, fontWeight = FontWeight.SemiBold, maxLines = 1, overflow = TextOverflow.Ellipsis)
                                                Text(item.username.ifBlank { item.url }, color = if (isMatch) OneUiBlue else TextMuted, fontSize = 11.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
                                            }
                                            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                                                if (!isStartPage) {
                                                    DrawerTabChip("Fill", true, Modifier.weight(1f)) { fillPasswordIntoPage(item) }
                                                }
                                                DrawerTabChip("Copy", false, Modifier.weight(1f)) { copyPasswordToClipboard(item) }
                                            }
                                        }
                                    }
                                }
                            }
                        } else {
                            Box(modifier = Modifier.weight(1f).fillMaxWidth(), contentAlignment = Alignment.Center) {
                                Text("Toggle on above to view your saved logins", color = TextMuted, fontSize = 12.sp)
                            }
                        }

                        Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                            val hostHint = if (isStartPage) "" else NanamiCore.formatHost(currentUrl)
                            DrawerTabChip("+ Add login", true, Modifier.fillMaxWidth()) {
                                editingPassword = SavedPasswordItem(UUID.randomUUID().toString(), hostHint, currentUrl, "", "")
                            }
                            Row(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .clip(RoundedCornerShape(16.dp))
                                    .background(CardBg)
                                    .clickable { passwordOptionsMode = true }
                                    .padding(horizontal = 14.dp, vertical = 11.dp),
                                verticalAlignment = Alignment.CenterVertically
                            ) {
                                Column(modifier = Modifier.weight(1f)) {
                                    Text("Password Options", color = TextPrimary, fontSize = 13.sp, fontWeight = FontWeight.SemiBold)
                                    Text(
                                        (if (useOsAutofill) "OS Autofill" else "In-app Autofill") + " • Sync, import & export",
                                        color = TextMuted,
                                        fontSize = 11.sp,
                                        maxLines = 1,
                                        overflow = TextOverflow.Ellipsis
                                    )
                                }
                                Icon(Icons.Rounded.ChevronRight, null, tint = TextMuted, modifier = Modifier.size(18.dp))
                            }
                        }
                    }
                }
            }
        }

        // Built-in Scripts & Styles drawer
        AnimatedVisibility(visible = activeDrawer == ActiveDrawer.Scripts, enter = fadeIn(tween(150)), exit = fadeOut(tween(150))) {
            val running = userScripts.filter { it.enabled && !isStartPage && scriptMatchesUrl(it, currentUrl) }
            val others = userScripts.filterNot { it.enabled && !isStartPage && scriptMatchesUrl(it, currentUrl) }

            SlideoutShell(railOffset, sidebarOnRight, "Scripts & Styles", onDismiss = { activeDrawer = ActiveDrawer.None }) {
                Column(modifier = Modifier.fillMaxSize().padding(12.dp)) {
                    LazyColumn(modifier = Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                        if (running.isNotEmpty()) {
                            item {
                                Text("Running on this page (${running.size})", color = TextMuted, fontSize = 11.sp, fontWeight = FontWeight.SemiBold, modifier = Modifier.padding(horizontal = 4.dp))
                            }
                            items(running, key = { it.id }) { s ->
                                ScriptRowCard(
                                    item = s,
                                    runningHere = true,
                                    onToggle = { next ->
                                        val updated = userScripts.map { if (it.id == s.id) it.copy(enabled = next) else it }
                                        userScripts = updated
                                        saveScriptsToPrefs(context, updated)
                                        if (!s.isCss && !next) webViewRef?.reload()
                                        else injectScriptsIntoWebView(webViewRef, currentUrl, updated)
                                    },
                                    onEdit = { editingScript = s },
                                    onDelete = {
                                        pendingConfirm = ConfirmActionState(
                                            title = "Delete script?",
                                            message = "Remove \"${s.name}\" from Scripts & Styles?",
                                            confirmLabel = "Delete",
                                            isDestructive = true,
                                            onConfirm = {
                                                val updated = userScripts.filterNot { it.id == s.id }
                                                userScripts = updated
                                                saveScriptsToPrefs(context, updated)
                                                webViewRef?.reload()
                                            }
                                        )
                                    }
                                )
                            }
                        }
                        item {
                            Text(
                                if (running.isEmpty()) "All scripts & styles (${others.size})" else "Off & other sites (${others.size})",
                                color = TextMuted,
                                fontSize = 11.sp,
                                fontWeight = FontWeight.SemiBold,
                                modifier = Modifier.padding(horizontal = 4.dp, vertical = 2.dp)
                            )
                        }
                        items(others, key = { it.id }) { s ->
                            ScriptRowCard(
                                item = s,
                                runningHere = false,
                                onToggle = { next ->
                                    val updated = userScripts.map { if (it.id == s.id) it.copy(enabled = next) else it }
                                    userScripts = updated
                                    saveScriptsToPrefs(context, updated)
                                    if (!s.isCss && !next) webViewRef?.reload()
                                    else injectScriptsIntoWebView(webViewRef, currentUrl, updated)
                                },
                                onEdit = { editingScript = s },
                                onDelete = {
                                    pendingConfirm = ConfirmActionState(
                                        title = "Delete script?",
                                        message = "Remove \"${s.name}\" from Scripts & Styles?",
                                        confirmLabel = "Delete",
                                        isDestructive = true,
                                        onConfirm = {
                                            val updated = userScripts.filterNot { it.id == s.id }
                                            userScripts = updated
                                            saveScriptsToPrefs(context, updated)
                                            webViewRef?.reload()
                                        }
                                    )
                                }
                            )
                        }
                    }

                    Spacer(Modifier.height(10.dp))
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        val hostHint = if (isStartPage) "*://*/*" else "*://*.${NanamiCore.formatHost(currentUrl)}/*"
                        DrawerTabChip("+ New CSS", true, Modifier.weight(1f)) {
                            editingScript = UserScriptItem(UUID.randomUUID().toString(), "Custom Style", hostHint, true, true, "body {\n}\n")
                        }
                        DrawerTabChip("+ New JS", true, Modifier.weight(1f)) {
                            editingScript = UserScriptItem(UUID.randomUUID().toString(), "Custom Script", hostHint, false, true, "// GM_addStyle(css)\n")
                        }
                    }
                }
            }
        }

        // Samsung One UI Ad Blocking drawer
        AnimatedVisibility(visible = activeDrawer == ActiveDrawer.Shield, enter = fadeIn(tween(150)), exit = fadeOut(tween(150))) {
            val host = if (isStartPage) "" else NanamiCore.formatHost(currentUrl)
            val auditUrl = if (isStartPage) "" else currentUrl
            var paused by remember(host) { mutableStateOf(host.isNotEmpty() && NanamiCore.adblockIsSitePaused(host)) }
            val isOn = !paused
            var auditBusy by remember(auditUrl) { mutableStateOf(false) }
            var auditFailed by remember(auditUrl) { mutableStateOf(false) }
            var auditHttps by remember(auditUrl) { mutableStateOf(auditUrl.startsWith("https://")) }
            var auditHsts by remember(auditUrl) { mutableStateOf(false) }
            var auditCsp by remember(auditUrl) { mutableStateOf(false) }
            var auditFrame by remember(auditUrl) { mutableStateOf(false) }
            var auditNoSniff by remember(auditUrl) { mutableStateOf(false) }
            var auditReferrer by remember(auditUrl) { mutableStateOf(false) }
            var auditGrade by remember(auditUrl) { mutableStateOf("") }
            var auditSummary by remember(auditUrl) { mutableStateOf("") }

            LaunchedEffect(activeDrawer, auditUrl) {
                if (activeDrawer != ActiveDrawer.Shield) return@LaunchedEffect
                if (!(auditUrl.startsWith("http://") || auditUrl.startsWith("https://"))) {
                    auditBusy = false
                    auditGrade = ""
                    auditSummary = ""
                    return@LaunchedEffect
                }
                auditBusy = true
                auditFailed = false
                auditHttps = auditUrl.startsWith("https://")
                val res = withContext(Dispatchers.IO) {
                    fun probe(method: String): Pair<Int, Map<String, String>>? {
                        return runCatching {
                            val conn = (java.net.URL(auditUrl).openConnection() as java.net.HttpURLConnection).apply {
                                requestMethod = method
                                instanceFollowRedirects = true
                                connectTimeout = 4000
                                readTimeout = 4500
                                setRequestProperty("User-Agent", "Mozilla/5.0 (Linux; Android 14) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Mobile Safari/537.36")
                            }
                            val code = conn.responseCode
                            val map = mutableMapOf<String, String>()
                            conn.headerFields?.forEach { (k, v) ->
                                if (k != null && !v.isNullOrEmpty()) map[k.lowercase()] = v.joinToString("; ")
                            }
                            conn.disconnect()
                            code to map
                        }.getOrNull()
                    }
                    var r = probe("HEAD")
                    if (r == null || r.first == 405 || r.first == 501 || r.first == 403) {
                        probe("GET")?.let { r = it }
                    }
                    r
                }
                auditBusy = false
                if (res == null) {
                    auditFailed = true
                    auditGrade = if (auditHttps) "?" else "F"
                    auditSummary = if (auditHttps) "HTTPS active (headers blocked)" else "Unencrypted HTTP connection"
                } else {
                    val hdrs = res.second
                    val hsts = !hdrs["strict-transport-security"].isNullOrBlank()
                    val csp = hdrs["content-security-policy"].orEmpty()
                    val xfo = !hdrs["x-frame-options"].isNullOrBlank()
                    val frame = xfo || csp.lowercase().contains("frame-ancestors")
                    val nosniff = hdrs["x-content-type-options"].orEmpty().lowercase().contains("nosniff")
                    val refPol = !hdrs["referrer-policy"].isNullOrBlank()
                    auditHsts = hsts
                    auditCsp = csp.isNotBlank()
                    auditFrame = frame
                    auditNoSniff = nosniff
                    auditReferrer = refPol
                    if (!auditHttps) {
                        auditGrade = "F"
                        auditSummary = "Unencrypted HTTP connection"
                    } else {
                        var score = 50
                        if (hsts) score += 15
                        if (csp.isNotBlank()) score += 15
                        if (frame) score += 10
                        if (nosniff) score += 5
                        if (refPol) score += 5
                        when {
                            score >= 95 -> { auditGrade = "A+"; auditSummary = "Strong security headers" }
                            score >= 80 -> { auditGrade = "A"; auditSummary = "Well-protected HTTPS site" }
                            score >= 65 -> { auditGrade = "B"; auditSummary = "HTTPS active, good baseline" }
                            score >= 50 -> { auditGrade = "C"; auditSummary = "HTTPS active, headers missing" }
                            else -> { auditGrade = "D"; auditSummary = "Weak security posture" }
                        }
                    }
                }
            }

            SlideoutShell(
                railOffset,
                sidebarOnRight,
                if (shieldOptionsMode) "Shield Options" else "Ad Blocking",
                onDismiss = {
                    shieldOptionsMode = false
                    activeDrawer = ActiveDrawer.None
                }
            ) {
                if (shieldOptionsMode) {
                    Column(
                        modifier = Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(14.dp),
                        verticalArrangement = Arrangement.spacedBy(12.dp)
                    ) {
                        DrawerTabChip("← Back to Ad Blocking", false, Modifier.fillMaxWidth()) {
                            shieldOptionsMode = false
                        }
                        Column(modifier = Modifier.fillMaxWidth().clip(RoundedCornerShape(16.dp)).background(CardBg)) {
                            Row(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .clickable {
                                        youtubeAdblockEnabled = !youtubeAdblockEnabled
                                        prefs.edit().putBoolean("youtube_adblock_enabled", youtubeAdblockEnabled).apply()
                                        if (isYouTubeUrlMobile(currentUrl)) webViewRef?.reload()
                                    }
                                    .padding(horizontal = 16.dp, vertical = 12.dp),
                                verticalAlignment = Alignment.CenterVertically
                            ) {
                                Column(modifier = Modifier.weight(1f)) {
                                    Text("Block YouTube ads", color = TextPrimary, fontSize = 13.sp, fontWeight = FontWeight.SemiBold)
                                    Text(
                                        if (youtubeAdblockEnabled) "Turn off if playback is blocked" else "Off (YouTube ads allowed)",
                                        color = if (youtubeAdblockEnabled) OneUiBlue else TextMuted,
                                        fontSize = 11.sp
                                    )
                                }
                                OneUiSwitch(checked = youtubeAdblockEnabled, onCheckedChange = {
                                    youtubeAdblockEnabled = it
                                    prefs.edit().putBoolean("youtube_adblock_enabled", it).apply()
                                    if (isYouTubeUrlMobile(currentUrl)) webViewRef?.reload()
                                })
                            }
                            Box(modifier = Modifier.fillMaxWidth().padding(horizontal = 16.dp).height(1.dp).background(RailDivider))
                            Row(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .clickable {
                                        antiAdblockStealthEnabled = !antiAdblockStealthEnabled
                                        prefs.edit().putBoolean("anti_adblock_stealth", antiAdblockStealthEnabled).apply()
                                        webViewRef?.evaluateJavascript("window.__nanamiAntiAdblockStealth = $antiAdblockStealthEnabled;", null)
                                        if (!isStartPage) webViewRef?.reload()
                                    }
                                    .padding(horizontal = 16.dp, vertical = 12.dp),
                                verticalAlignment = Alignment.CenterVertically
                            ) {
                                Column(modifier = Modifier.weight(1f)) {
                                    Text("Anti-Adblock Stealth", color = TextPrimary, fontSize = 13.sp, fontWeight = FontWeight.SemiBold)
                                    Text(
                                        if (antiAdblockStealthEnabled) "Hide adblock from site detectors" else "Off (standard ad blocking)",
                                        color = if (antiAdblockStealthEnabled) OneUiBlue else TextMuted,
                                        fontSize = 11.sp
                                    )
                                }
                                OneUiSwitch(checked = antiAdblockStealthEnabled, onCheckedChange = {
                                    antiAdblockStealthEnabled = it
                                    prefs.edit().putBoolean("anti_adblock_stealth", it).apply()
                                    webViewRef?.evaluateJavascript("window.__nanamiAntiAdblockStealth = $it;", null)
                                    if (!isStartPage) webViewRef?.reload()
                                })
                            }
                            Box(modifier = Modifier.fillMaxWidth().padding(horizontal = 16.dp).height(1.dp).background(RailDivider))
                            Row(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .clickable {
                                        skipTimersEnabled = !skipTimersEnabled
                                        prefs.edit().putBoolean("skip_timers", skipTimersEnabled).apply()
                                        webViewRef?.evaluateJavascript("window.__nanamiSkipTimers = $skipTimersEnabled;", null)
                                        if (!isStartPage) webViewRef?.reload()
                                    }
                                    .padding(horizontal = 16.dp, vertical = 12.dp),
                                verticalAlignment = Alignment.CenterVertically
                            ) {
                                Column(modifier = Modifier.weight(1f)) {
                                    Text("Skip page timers", color = TextPrimary, fontSize = 13.sp, fontWeight = FontWeight.SemiBold)
                                    Text(
                                        if (skipTimersEnabled) "Fast-forward wait countdowns" else "Off (normal wait timers)",
                                        color = if (skipTimersEnabled) OneUiBlue else TextMuted,
                                        fontSize = 11.sp
                                    )
                                }
                                OneUiSwitch(checked = skipTimersEnabled, onCheckedChange = {
                                    skipTimersEnabled = it
                                    prefs.edit().putBoolean("skip_timers", it).apply()
                                    webViewRef?.evaluateJavascript("window.__nanamiSkipTimers = $it;", null)
                                    if (!isStartPage) webViewRef?.reload()
                                })
                            }
                            Box(modifier = Modifier.fillMaxWidth().padding(horizontal = 16.dp).height(1.dp).background(RailDivider))
                            Row(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .clickable(enabled = !updatingFilters) {
                                        updatingFilters = true
                                        scope.launch {
                                            withContext(Dispatchers.IO) {
                                                loadOrFetchAndroidFilters(context, forceDownload = true)
                                            }
                                            updatingFilters = false
                                            Toast.makeText(context, "Filter lists updated", Toast.LENGTH_SHORT).show()
                                        }
                                    }
                                    .padding(horizontal = 16.dp, vertical = 12.dp),
                                verticalAlignment = Alignment.CenterVertically
                            ) {
                                Column(modifier = Modifier.weight(1f)) {
                                    Text(if (updatingFilters) "Updating filters..." else "Update filters", color = TextPrimary, fontSize = 13.sp, fontWeight = FontWeight.SemiBold)
                                    Text("Check for the latest block lists", color = TextMuted, fontSize = 11.sp)
                                }
                                Icon(Icons.Rounded.ChevronRight, null, tint = TextMuted, modifier = Modifier.size(18.dp))
                            }
                        }
                    }
                } else {
                    Column(modifier = Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(14.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
                        Row(
                            modifier = Modifier
                                .fillMaxWidth()
                                .clip(RoundedCornerShape(18.dp))
                                .background(if (isOn) MasterOnBg else CardBg)
                                .clickable(enabled = host.isNotEmpty()) {
                                    paused = !paused
                                    NanamiCore.adblockSetSitePaused(host, paused)
                                    webViewRef?.reload()
                                }
                                .padding(horizontal = 16.dp, vertical = 12.dp),
                            verticalAlignment = Alignment.CenterVertically
                        ) {
                            Column(modifier = Modifier.weight(1f)) {
                                Text(if (isOn) "On" else "Off", color = if (isOn) OneUiBlue else TextPrimary, fontSize = 15.sp, fontWeight = FontWeight.SemiBold)
                                Text(
                                    if (host.isEmpty()) "Block ads and trackers" else if (isOn) "Active on $host" else "Paused on $host",
                                    color = TextMuted,
                                    fontSize = 11.sp,
                                    maxLines = 1,
                                    overflow = TextOverflow.Ellipsis
                                )
                            }
                            OneUiSwitch(checked = isOn, onCheckedChange = {
                                if (host.isNotEmpty()) {
                                    paused = !it
                                    NanamiCore.adblockSetSitePaused(host, paused)
                                    webViewRef?.reload()
                                }
                            })
                        }

                        Row(
                            modifier = Modifier
                                .fillMaxWidth()
                                .clip(RoundedCornerShape(16.dp))
                                .background(CardBg)
                                .padding(horizontal = 16.dp, vertical = 13.dp),
                            verticalAlignment = Alignment.CenterVertically
                        ) {
                            Column(modifier = Modifier.weight(1f)) {
                                Text("Blocked on this page", color = TextPrimary, fontSize = 13.sp, fontWeight = FontWeight.SemiBold)
                                Text(if (isOn) "Ads and trackers blocked" else "Paused for this site", color = TextMuted, fontSize = 11.sp)
                            }
                            Text(blockedOnPage.toString(), color = if (isOn) OneUiBlue else TextMuted, fontSize = 15.sp, fontWeight = FontWeight.Bold)
                        }

                        // Site Security Audit One UI Card
                        val okCol = Color(0xFF3ECF8E)
                        val okBg = Color(0xFF153025)
                        val warnCol = Color(0xFFFFB84D)
                        val warnBg = Color(0xFF332714)
                        val badCol = Color(0xFFFF6B6B)
                        val badBg = Color(0xFF361A1E)
                        val gradeBg = when (auditGrade) {
                            "A+", "A" -> okBg
                            "B" -> MasterOnBg
                            "C", "?" -> warnBg
                            "D", "F" -> badBg
                            else -> MasterOnBg
                        }
                        val gradeFg = when (auditGrade) {
                            "A+", "A" -> okCol
                            "B" -> OneUiBlue
                            "C", "?" -> warnCol
                            "D", "F" -> badCol
                            else -> OneUiBlue
                        }
                        Column(
                            modifier = Modifier.fillMaxWidth().clip(RoundedCornerShape(16.dp)).background(CardBg).padding(16.dp),
                            verticalArrangement = Arrangement.spacedBy(8.dp)
                        ) {
                            Row(modifier = Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                                Column(modifier = Modifier.weight(1f)) {
                                    Text("Site security audit", color = TextPrimary, fontSize = 13.sp, fontWeight = FontWeight.SemiBold)
                                    Text(
                                        when {
                                            host.isEmpty() -> "Open a website to inspect headers"
                                            auditBusy -> "Auditing security headers..."
                                            auditSummary.isNotBlank() -> auditSummary
                                            else -> host
                                        },
                                        color = TextMuted,
                                        fontSize = 11.sp,
                                        maxLines = 1,
                                        overflow = TextOverflow.Ellipsis
                                    )
                                }
                                if (host.isNotEmpty() && (auditBusy || auditGrade.isNotBlank())) {
                                    Box(
                                        modifier = Modifier.clip(RoundedCornerShape(9.dp)).background(gradeBg).padding(horizontal = 10.dp, vertical = 4.dp),
                                        contentAlignment = Alignment.Center
                                    ) {
                                        Text(if (auditBusy) "..." else auditGrade, color = gradeFg, fontSize = 13.sp, fontWeight = FontWeight.Bold)
                                    }
                                }
                            }
                            Box(modifier = Modifier.fillMaxWidth().height(1.dp).background(RailDivider))
                            @Composable
                            fun AuditItemRow(label: String, value: String, color: Color) {
                                Row(modifier = Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                                    Text(label, color = TextPrimary, fontSize = 12.sp, modifier = Modifier.weight(1f))
                                    Text(value, color = color, fontSize = 12.sp, fontWeight = FontWeight.Medium)
                                }
                            }
                            if (host.isEmpty()) {
                                AuditItemRow("HTTPS encryption", "-", TextMuted)
                                AuditItemRow("HSTS transport lock", "-", TextMuted)
                                AuditItemRow("Content Security Policy", "-", TextMuted)
                                AuditItemRow("Clickjacking guard", "-", TextMuted)
                                AuditItemRow("MIME sniff & Referrer", "-", TextMuted)
                            } else if (auditBusy) {
                                AuditItemRow("HTTPS encryption", if (auditHttps) "Active" else "HTTP", if (auditHttps) okCol else badCol)
                                AuditItemRow("HSTS transport lock", "Checking...", TextMuted)
                                AuditItemRow("Content Security Policy", "Checking...", TextMuted)
                                AuditItemRow("Clickjacking guard", "Checking...", TextMuted)
                                AuditItemRow("MIME sniff & Referrer", "Checking...", TextMuted)
                            } else {
                                AuditItemRow("HTTPS encryption", if (auditHttps) "Active" else "Insecure", if (auditHttps) okCol else badCol)
                                AuditItemRow("HSTS transport lock", if (auditFailed) "Unknown" else if (auditHsts) "Enabled" else "Missing", if (auditFailed) TextMuted else if (auditHsts) okCol else warnCol)
                                AuditItemRow("Content Security Policy", if (auditFailed) "Unknown" else if (auditCsp) "Active" else "Missing", if (auditFailed) TextMuted else if (auditCsp) okCol else warnCol)
                                AuditItemRow("Clickjacking guard", if (auditFailed) "Unknown" else if (auditFrame) "Protected" else "Missing", if (auditFailed) TextMuted else if (auditFrame) okCol else warnCol)
                                val mrText = if (auditFailed) "Unknown" else if (auditNoSniff && auditReferrer) "Hardened" else if (auditNoSniff || auditReferrer) "Partial" else "Missing"
                                val mrCol = if (auditFailed) TextMuted else if (auditNoSniff && auditReferrer) okCol else warnCol
                                AuditItemRow("MIME sniff & Referrer", mrText, mrCol)
                            }
                        }

                        val shieldSummary = buildList {
                            if (youtubeAdblockEnabled) add("YouTube")
                            if (antiAdblockStealthEnabled) add("Stealth")
                            if (skipTimersEnabled) add("Skip timers")
                        }.joinToString(" • ").ifBlank { "All extra protections off" }
                        Row(
                            modifier = Modifier
                                .fillMaxWidth()
                                .clip(RoundedCornerShape(16.dp))
                                .background(CardBg)
                                .clickable { shieldOptionsMode = true }
                                .padding(horizontal = 16.dp, vertical = 12.dp),
                            verticalAlignment = Alignment.CenterVertically
                        ) {
                            Column(modifier = Modifier.weight(1f)) {
                                Text("Shield Options", color = TextPrimary, fontSize = 13.sp, fontWeight = FontWeight.SemiBold)
                                Text(shieldSummary, color = TextMuted, fontSize = 11.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
                            }
                            Icon(Icons.Rounded.ChevronRight, null, tint = TextMuted, modifier = Modifier.size(18.dp))
                        }
                    }
                }
            }
        }

        // History & Devices drawer
        AnimatedVisibility(visible = activeDrawer == ActiveDrawer.History, enter = fadeIn(tween(150)), exit = fadeOut(tween(150))) {
            var tab by remember { mutableIntStateOf(0) }
            var peers by remember { mutableStateOf<List<LanPeer>>(emptyList()) }
            LaunchedEffect(activeDrawer) {
                if (activeDrawer == ActiveDrawer.History) {
                    historyList = loadHistoryFromPrefs(context)
                    peers = NanamiCore.syncGetPeers()
                }
            }
            LaunchedEffect(activeDrawer, tab) {
                if (activeDrawer == ActiveDrawer.History && tab == 1) {
                    while (activeDrawer == ActiveDrawer.History && tab == 1) {
                        peers = withContext(Dispatchers.IO) { NanamiCore.syncGetPeers() }
                        delay(1500)
                    }
                }
            }
            SlideoutShell(railOffset, sidebarOnRight, "History & Devices", onDismiss = { activeDrawer = ActiveDrawer.None }) {
                Column(modifier = Modifier.fillMaxSize().padding(12.dp)) {
                    Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                        DrawerTabChip("History", tab == 0, Modifier.weight(1f)) { tab = 0 }
                        DrawerTabChip("Devices (${peers.size})", tab == 1, Modifier.weight(1f)) { tab = 1 }
                    }
                    Spacer(Modifier.height(10.dp))
                    LazyColumn(modifier = Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                        if (tab == 0) {
                            items(historyList) { (t, u) ->
                                FaviconHistoryRow(url = u, title = t, subtitle = u) {
                                    activeDrawer = ActiveDrawer.None
                                    navigate(u)
                                }
                            }
                        } else {
                            items(peers) { peer ->
                                FaviconHistoryRow(url = peer.url, title = peer.title, subtitle = "${peer.deviceName} (${peer.platform})") {
                                    activeDrawer = ActiveDrawer.None
                                    navigate(peer.url)
                                }
                            }
                        }
                    }
                    Spacer(Modifier.height(8.dp))
                    if (tab == 0) {
                        DrawerTabChip("Clear history", false, Modifier.fillMaxWidth()) {
                            if (historyList.isNotEmpty()) {
                                pendingConfirm = ConfirmActionState(
                                    title = "Clear browsing history?",
                                    message = "Remove all ${historyList.size} history item(s) saved on this device?",
                                    confirmLabel = "Clear all",
                                    isDestructive = true,
                                    onConfirm = {
                                        historyList = emptyList()
                                        saveHistoryToPrefs(context, emptyList())
                                    }
                                )
                            }
                        }
                    } else {
                        Row(
                            modifier = Modifier
                                .fillMaxWidth()
                                .clip(RoundedCornerShape(14.dp))
                                .background(CardBg)
                                .clickable {
                                    lanSyncEnabled = !lanSyncEnabled
                                    prefs.edit().putBoolean("lan_sync_enabled", lanSyncEnabled).apply()
                                    NanamiCore.syncSetEnabled(lanSyncEnabled)
                                }
                                .padding(horizontal = 14.dp, vertical = 10.dp),
                            verticalAlignment = Alignment.CenterVertically
                        ) {
                            Text("Sync nearby devices", color = TextPrimary, fontSize = 13.sp, fontWeight = FontWeight.SemiBold, modifier = Modifier.weight(1f))
                            OneUiSwitch(checked = lanSyncEnabled, onCheckedChange = {
                                lanSyncEnabled = it
                                prefs.edit().putBoolean("lan_sync_enabled", it).apply()
                                NanamiCore.syncSetEnabled(it)
                            })
                        }
                    }
                }
            }
        }

        // Samsung One UI Settings drawer (with Search Engine sub-page)
        AnimatedVisibility(visible = activeDrawer == ActiveDrawer.Settings, enter = fadeIn(tween(150)), exit = fadeOut(tween(150))) {
            SlideoutShell(
                railOffset,
                sidebarOnRight,
                if (settingsSearchEngineMode) "Search engine" else "Settings",
                onDismiss = {
                    settingsSearchEngineMode = false
                    activeDrawer = ActiveDrawer.None
                }
            ) {
                if (settingsSearchEngineMode) {
                    var newEngName by remember { mutableStateOf("") }
                    var newEngUrl by remember { mutableStateOf("") }
                    var newEngAcGoogle by remember { mutableStateOf(false) }
                    var engError by remember { mutableStateOf("") }

                    LazyColumn(
                        modifier = Modifier.fillMaxSize().padding(14.dp),
                        verticalArrangement = Arrangement.spacedBy(10.dp)
                    ) {
                        item {
                            DrawerTabChip("← Back to Settings", false, Modifier.fillMaxWidth()) {
                                settingsSearchEngineMode = false
                            }
                        }

                        items(searchEngines, key = { it.id }) { eng ->
                            val isSel = eng.id == activeSearchEngine.id
                            val hostSub = eng.urlTemplate.removePrefix("https://").removePrefix("http://").take(36)
                            Row(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .clip(RoundedCornerShape(14.dp))
                                    .background(if (isSel) MasterOnBg else CardBg)
                                    .clickable {
                                        activeSearchEngineId = eng.id
                                        prefs.edit().putString("active_search_engine_id", eng.id).apply()
                                    }
                                    .padding(horizontal = 14.dp, vertical = 11.dp),
                                verticalAlignment = Alignment.CenterVertically
                            ) {
                                Column(modifier = Modifier.weight(1f)) {
                                    Text(eng.name, color = if (isSel) OneUiBlue else TextPrimary, fontSize = 13.sp, fontWeight = FontWeight.SemiBold, maxLines = 1, overflow = TextOverflow.Ellipsis)
                                    Text(
                                        if (eng.isBuiltIn) hostSub else "$hostSub  •  ${if (eng.autocompleteSource == "google") "Google" else "Bing"} suggest",
                                        color = TextMuted,
                                        fontSize = 11.sp,
                                        maxLines = 1,
                                        overflow = TextOverflow.Ellipsis
                                    )
                                }
                                if (isSel) {
                                    Text("✓", color = OneUiBlue, fontSize = 14.sp, fontWeight = FontWeight.Bold)
                                }
                                if (!eng.isBuiltIn) {
                                    Spacer(Modifier.width(8.dp))
                                    Box(
                                        modifier = Modifier
                                            .size(38.dp)
                                            .clip(RoundedCornerShape(10.dp))
                                            .background(Color(0x22FF6B6B))
                                            .clickable {
                                                pendingConfirm = ConfirmActionState(
                                                    title = "Delete search engine?",
                                                    message = "Remove \"${eng.name}\" from your search engines?",
                                                    confirmLabel = "Delete",
                                                    isDestructive = true,
                                                    onConfirm = {
                                                        val updated = searchEngines.filterNot { it.id == eng.id }
                                                        searchEngines = updated
                                                        saveCustomSearchEnginesMobile(prefs, updated)
                                                        if (activeSearchEngineId == eng.id) {
                                                            activeSearchEngineId = "bing"
                                                            prefs.edit().putString("active_search_engine_id", "bing").apply()
                                                        }
                                                    }
                                                )
                                            },
                                        contentAlignment = Alignment.Center
                                    ) {
                                        Icon(
                                            Icons.Rounded.DeleteOutline,
                                            "Delete search engine",
                                            tint = Color(0xFFFF6B6B),
                                            modifier = Modifier.size(20.dp)
                                        )
                                    }
                                }
                            }
                        }

                        if (!activeSearchEngine.isBuiltIn) {
                            item {
                                Column(
                                    modifier = Modifier
                                        .fillMaxWidth()
                                        .clip(RoundedCornerShape(14.dp))
                                        .background(CardBg)
                                        .padding(12.dp),
                                    verticalArrangement = Arrangement.spacedBy(8.dp)
                                ) {
                                    Text("Autocomplete for ${activeSearchEngine.name}", color = TextMuted, fontSize = 11.sp, fontWeight = FontWeight.SemiBold)
                                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                                        val isGoogleAc = activeSearchEngine.autocompleteSource == "google"
                                        DrawerTabChip("Bing", !isGoogleAc, Modifier.weight(1f)) {
                                            val updated = searchEngines.map { if (it.id == activeSearchEngine.id) it.copy(autocompleteSource = "bing") else it }
                                            searchEngines = updated
                                            saveCustomSearchEnginesMobile(prefs, updated)
                                        }
                                        DrawerTabChip("Google", isGoogleAc, Modifier.weight(1f)) {
                                            val updated = searchEngines.map { if (it.id == activeSearchEngine.id) it.copy(autocompleteSource = "google") else it }
                                            searchEngines = updated
                                            saveCustomSearchEnginesMobile(prefs, updated)
                                        }
                                    }
                                }
                            }
                        }

                        item {
                            Column(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .clip(RoundedCornerShape(16.dp))
                                    .background(CardBg)
                                    .padding(14.dp),
                                verticalArrangement = Arrangement.spacedBy(8.dp)
                            ) {
                                Text("Add custom engine", color = TextPrimary, fontSize = 13.sp, fontWeight = FontWeight.SemiBold)
                                EditorField("Name (e.g. DuckDuckGo)", newEngName, onValueChange = { newEngName = it }, singleLine = true)
                                EditorField("Search URL with %s (e.g. https://ddg.gg/?q=%s)", newEngUrl, onValueChange = { newEngUrl = it }, singleLine = true)
                                Text("Autocomplete source", color = TextMuted, fontSize = 11.sp)
                                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                                    DrawerTabChip("Bing", !newEngAcGoogle, Modifier.weight(1f)) { newEngAcGoogle = false }
                                    DrawerTabChip("Google", newEngAcGoogle, Modifier.weight(1f)) { newEngAcGoogle = true }
                                }
                                if (engError.isNotEmpty()) {
                                    Text(engError, color = Color(0xFFFF6B6B), fontSize = 11.sp)
                                }
                                DrawerTabChip("+ Add & use", true, Modifier.fillMaxWidth()) {
                                    val cleanName = newEngName.trim()
                                    val cleanUrl = normalizeCustomSearchUrlMobile(newEngUrl)
                                    if (cleanName.isEmpty() || cleanUrl.isEmpty()) {
                                        engError = "Enter a name and a valid URL (use %s for query)"
                                    } else {
                                        val id = "custom_${System.currentTimeMillis()}"
                                        val added = SearchEngineItem(id, cleanName, cleanUrl, if (newEngAcGoogle) "google" else "bing", false)
                                        val updated = searchEngines + added
                                        searchEngines = updated
                                        saveCustomSearchEnginesMobile(prefs, updated)
                                        activeSearchEngineId = id
                                        prefs.edit().putString("active_search_engine_id", id).apply()
                                        newEngName = ""
                                        newEngUrl = ""
                                        engError = ""
                                    }
                                }
                            }
                        }
                    }
                } else {
                    Column(modifier = Modifier.fillMaxSize()) {
                        LazyColumn(
                            modifier = Modifier.weight(1f).fillMaxWidth().padding(horizontal = 14.dp, vertical = 4.dp)
                        ) {
                            item {
                                Text(
                                    "Browsing & Appearance",
                                    color = TextMuted,
                                    fontSize = 11.sp,
                                    fontWeight = FontWeight.SemiBold,
                                    modifier = Modifier.padding(start = 8.dp, top = 2.dp, bottom = 5.dp)
                                )
                            }
                            item {
                                Column(modifier = Modifier.fillMaxWidth().clip(RoundedCornerShape(16.dp)).background(CardBg)) {
                                    OneUiSettingsRow(
                                        title = "Search engine",
                                        subtitle = activeSearchEngine.name,
                                        accentSubtitle = true
                                    ) {
                                        settingsSearchEngineMode = true
                                    }
                                    Box(modifier = Modifier.fillMaxWidth().padding(horizontal = 16.dp).height(1.dp).background(RailDivider))
                                    OneUiSettingsRow(
                                        title = "Sidebar position",
                                        subtitle = if (sidebarOnRight) "Right side" else "Left side",
                                        accentSubtitle = true
                                    ) {
                                        sidebarOnRight = !sidebarOnRight
                                        prefs.edit().putBoolean("sidebar_on_right", sidebarOnRight).apply()
                                    }
                                    Box(modifier = Modifier.fillMaxWidth().padding(horizontal = 16.dp).height(1.dp).background(RailDivider))
                                    OneUiSettingsRow(
                                        title = "App font",
                                        subtitle = if (useBuiltinFont) "Built-in (Plus Jakarta Sans)" else "System font (default)",
                                        accentSubtitle = true
                                    ) {
                                        onToggleBuiltinFont(!useBuiltinFont)
                                    }
                                    Box(modifier = Modifier.fillMaxWidth().padding(horizontal = 16.dp).height(1.dp).background(RailDivider))
                                    Row(
                                        modifier = Modifier
                                            .fillMaxWidth()
                                            .clickable {
                                                alwaysFocusEnabled = !alwaysFocusEnabled
                                                prefs.edit().putBoolean("always_in_focus", alwaysFocusEnabled).apply()
                                                webViewRef?.evaluateJavascript("window.__nanamiAlwaysInFocus = $alwaysFocusEnabled;", null)
                                            }
                                            .padding(horizontal = 16.dp, vertical = 10.dp),
                                        verticalAlignment = Alignment.CenterVertically
                                    ) {
                                        Column(modifier = Modifier.weight(1f).padding(end = 10.dp)) {
                                            Text("Make site always in focus", color = TextPrimary, fontSize = 13.sp, fontWeight = FontWeight.SemiBold)
                                            Text(
                                                "Do not broadcast to the website that this window is out of focus or minimized.",
                                                color = if (alwaysFocusEnabled) OneUiBlue else TextMuted,
                                                fontSize = 11.sp,
                                                lineHeight = 14.sp
                                            )
                                        }
                                        OneUiSwitch(checked = alwaysFocusEnabled, onCheckedChange = {
                                            alwaysFocusEnabled = it
                                            prefs.edit().putBoolean("always_in_focus", it).apply()
                                            webViewRef?.evaluateJavascript("window.__nanamiAlwaysInFocus = $it;", null)
                                        })
                                    }
                                }
                            }
                            item {
                                Text(
                                    "Browser Identity",
                                    color = TextMuted,
                                    fontSize = 11.sp,
                                    fontWeight = FontWeight.SemiBold,
                                    modifier = Modifier.padding(start = 8.dp, top = 16.dp, bottom = 5.dp)
                                )
                            }
                            item {
                                Column(modifier = Modifier.fillMaxWidth().clip(RoundedCornerShape(16.dp)).background(CardBg)) {
                                    Row(
                                        modifier = Modifier
                                            .fillMaxWidth()
                                            .clickable {
                                                desktopSiteMode = !desktopSiteMode
                                                applyEffectiveUserAgent(reloadPage = true)
                                            }
                                            .padding(horizontal = 16.dp, vertical = 9.dp),
                                        verticalAlignment = Alignment.CenterVertically
                                    ) {
                                        Column(modifier = Modifier.weight(1f)) {
                                            Text("Desktop site", color = TextPrimary, fontSize = 13.sp, lineHeight = 17.sp, fontWeight = FontWeight.SemiBold)
                                            Text(if (desktopSiteMode) "Requesting desktop pages" else "Requesting mobile pages", color = TextMuted, fontSize = 11.sp, lineHeight = 14.sp)
                                        }
                                        OneUiSwitch(checked = desktopSiteMode, onCheckedChange = {
                                            desktopSiteMode = it
                                            applyEffectiveUserAgent(reloadPage = true)
                                        })
                                    }
                                    Box(modifier = Modifier.fillMaxWidth().padding(horizontal = 16.dp).height(1.dp).background(RailDivider))
                                    OneUiSettingsRow(
                                        title = "Change user agent",
                                        subtitle = DEVICE_PRESETS[devicePresetIdx],
                                        accentSubtitle = true
                                    ) {
                                        desktopSiteMode = false
                                        devicePresetIdx = (devicePresetIdx + 1) % DEVICE_PRESETS.size
                                        prefs.edit().putInt("device_preset_idx", devicePresetIdx).apply()
                                        applyEffectiveUserAgent(reloadPage = true)
                                    }
                                    Box(modifier = Modifier.fillMaxWidth().padding(horizontal = 16.dp).height(1.dp).background(RailDivider))
                                    OneUiSettingsRow(
                                        title = "Broadcast browser as",
                                        subtitle = BROWSER_PRESETS[browserPresetIdx],
                                        accentSubtitle = true
                                    ) {
                                        browserPresetIdx = (browserPresetIdx + 1) % BROWSER_PRESETS.size
                                        prefs.edit().putInt("browser_preset_idx", browserPresetIdx).apply()
                                        applyEffectiveUserAgent(reloadPage = true)
                                    }
                                }
                            }
                            item {
                                Text(
                                    "App & Windows",
                                    color = TextMuted,
                                    fontSize = 11.sp,
                                    fontWeight = FontWeight.SemiBold,
                                    modifier = Modifier.padding(start = 8.dp, top = 16.dp, bottom = 5.dp)
                                )
                            }
                            item {
                                Column(modifier = Modifier.fillMaxWidth().clip(RoundedCornerShape(16.dp)).background(CardBg)) {
                                    OneUiSettingsRow("Default browser", "Set Nanami as your default app") {
                                        activeDrawer = ActiveDrawer.None
                                        mobileRailOpen = false
                                        onOpenDefaultSettings()
                                    }
                                    Box(modifier = Modifier.fillMaxWidth().padding(horizontal = 16.dp).height(1.dp).background(RailDivider))
                                    OneUiSettingsRow("New window", "Open a separate browser window") {
                                        activeDrawer = ActiveDrawer.None
                                        mobileRailOpen = false
                                        onOpenNewWindow(null)
                                    }
                                }
                            }
                            item {
                                Text(
                                    "Updates & Support",
                                    color = TextMuted,
                                    fontSize = 11.sp,
                                    fontWeight = FontWeight.SemiBold,
                                    modifier = Modifier.padding(start = 8.dp, top = 16.dp, bottom = 5.dp)
                                )
                            }
                            item {
                                Column(modifier = Modifier.fillMaxWidth().clip(RoundedCornerShape(16.dp)).background(CardBg)) {
                                    OneUiSettingsRow("Check for updates", stableStatus, accentSubtitle = pendingStableUrl != null) {
                                        checkUpdateChannel(rotator = false)
                                    }
                                    Box(modifier = Modifier.fillMaxWidth().padding(horizontal = 16.dp).height(1.dp).background(RailDivider))
                                    OneUiSettingsRow("Install latest rotator", rotatorStatus, accentSubtitle = true) {
                                        checkUpdateChannel(rotator = true)
                                    }
                                    Box(modifier = Modifier.fillMaxWidth().padding(horizontal = 16.dp).height(1.dp).background(RailDivider))
                                    Column(
                                        modifier = Modifier
                                            .fillMaxWidth()
                                            .clickable {
                                                activeDrawer = ActiveDrawer.None
                                                mobileRailOpen = false
                                                navigate("https://rewards.bing.com/welcome?rh=7GJ-rluSLLA&ref=rafsrchae")
                                            }
                                            .padding(horizontal = 16.dp, vertical = 10.dp)
                                    ) {
                                        Text("Our Microsoft Referral", color = TextPrimary, fontSize = 13.sp, fontWeight = FontWeight.SemiBold)
                                        Text(
                                            "Consider signing up to Microsoft with our Rewards referral. This allows us to have rewards when you search as well. This is not a requirement.",
                                            color = TextMuted,
                                            fontSize = 11.sp,
                                            lineHeight = 14.sp
                                        )
                                    }
                                }
                            }
                        }
                        Box(
                            modifier = Modifier.fillMaxWidth().padding(vertical = 12.dp),
                            contentAlignment = Alignment.Center
                        ) {
                            Text(
                                text = "Nanami Browser  •  ${BuildConfig.BUILD_LABEL} (${BuildConfig.VERSION_CODE})",
                                color = TextMuted,
                                fontSize = 11.sp
                            )
                        }
                    }
                }
            }
        }

        // Save / Update Password Prompt Card (Samsung One UI bottom toast card)
        AnimatedVisibility(
            visible = pendingSaveCred != null,
            enter = fadeIn(tween(140)) + scaleIn(initialScale = 0.96f),
            exit = fadeOut(tween(120)) + scaleOut(targetScale = 0.96f),
            modifier = Modifier.align(Alignment.BottomCenter).padding(horizontal = 16.dp, vertical = 18.dp)
        ) {
            pendingSaveCred?.let { cred ->
                val dom = extractRegistrableDomain(cred.url.ifBlank { cred.siteName })
                val label = if (cred.username.isNotBlank()) "${cred.username} on $dom" else dom
                Column(
                    modifier = Modifier
                        .widthIn(max = 420.dp)
                        .fillMaxWidth()
                        .clip(RoundedCornerShape(20.dp))
                        .background(PanelBg)
                        .border(1.dp, CardBorder, RoundedCornerShape(20.dp))
                        .padding(16.dp),
                    verticalArrangement = Arrangement.spacedBy(10.dp)
                ) {
                    Text(
                        if (pendingSaveIsUpdate) "Update password?" else "Save password?",
                        color = TextPrimary,
                        fontSize = 15.sp,
                        fontWeight = FontWeight.SemiBold
                    )
                    Text(
                        (if (pendingSaveIsUpdate) "Update saved login for " else "Save login for ") + "$label?",
                        color = TextMuted,
                        fontSize = 12.sp
                    )
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        DrawerTabChip("Not now", false, Modifier.weight(1f)) {
                            pendingSaveCred = null
                        }
                        DrawerTabChip(if (pendingSaveIsUpdate) "Update" else "Save", true, Modifier.weight(1f)) {
                            val updated = upsertSavedPassword(context, savedPasswords, cred)
                            savedPasswords = updated
                            pushAutofillForPage(webViewRef, currentUrl, updated)
                            pendingSaveCred = null
                            Toast.makeText(context, if (pendingSaveIsUpdate) "Password updated" else "Password saved", Toast.LENGTH_SHORT).show()
                        }
                    }
                }
            }
        }

        // New Window Confirmation Prompt Card ("This site wants to open another window.")
        AnimatedVisibility(
            visible = pendingNewWindowUrl != null,
            enter = fadeIn(tween(140)) + scaleIn(initialScale = 0.96f),
            exit = fadeOut(tween(120)) + scaleOut(targetScale = 0.96f),
            modifier = Modifier.align(Alignment.BottomCenter).padding(horizontal = 16.dp, vertical = 18.dp)
        ) {
            pendingNewWindowUrl?.let { targetUrl ->
                val tld = extractRegistrableDomain(targetUrl).ifBlank {
                    NanamiCore.formatHost(targetUrl).ifBlank { "site" }
                }
                Column(
                    modifier = Modifier
                        .widthIn(max = 420.dp)
                        .fillMaxWidth()
                        .clip(RoundedCornerShape(20.dp))
                        .background(PanelBg)
                        .border(1.dp, CardBorder, RoundedCornerShape(20.dp))
                        .padding(16.dp),
                    verticalArrangement = Arrangement.spacedBy(10.dp)
                ) {
                    Text(
                        "Open new window?",
                        color = TextPrimary,
                        fontSize = 15.sp,
                        fontWeight = FontWeight.SemiBold
                    )
                    Text(
                        "This site wants to open another window.",
                        color = TextMuted,
                        fontSize = 12.sp
                    )
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        DrawerTabChip("Cancel", false, Modifier.weight(1f)) {
                            pendingNewWindowUrl = null
                        }
                        DrawerTabChip("Open $tld", true, Modifier.weight(1f)) {
                            val openTarget = targetUrl
                            pendingNewWindowUrl = null
                            onOpenNewWindow(openTarget)
                        }
                    }
                }
            }
        }

        // Always-Ask Save Download Prompt Card
        AnimatedVisibility(
            visible = pendingDownloadPrompt != null,
            enter = fadeIn(tween(140)) + scaleIn(initialScale = 0.96f),
            exit = fadeOut(tween(120)) + scaleOut(targetScale = 0.96f),
            modifier = Modifier.align(Alignment.BottomCenter).padding(horizontal = 16.dp, vertical = 18.dp)
        ) {
            pendingDownloadPrompt?.let { dl ->
                Column(
                    modifier = Modifier
                        .widthIn(max = 420.dp)
                        .fillMaxWidth()
                        .clip(RoundedCornerShape(20.dp))
                        .background(PanelBg)
                        .border(1.dp, CardBorder, RoundedCornerShape(20.dp))
                        .padding(16.dp),
                    verticalArrangement = Arrangement.spacedBy(10.dp)
                ) {
                    Text("Save download", color = TextPrimary, fontSize = 15.sp, fontWeight = FontWeight.SemiBold)
                    Text(
                        "Folder: $downloadFolderLabel",
                        color = TextMuted,
                        fontSize = 11.sp,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis
                    )
                    Box(
                        modifier = Modifier
                            .fillMaxWidth()
                            .clip(RoundedCornerShape(12.dp))
                            .background(CardBg)
                            .border(1.dp, CardBorder, RoundedCornerShape(12.dp))
                            .padding(horizontal = 12.dp, vertical = 10.dp)
                    ) {
                        if (pendingDownloadFilenameInput.isEmpty()) {
                            Text("File name", color = TextMuted, fontSize = 13.sp)
                        }
                        BasicTextField(
                            value = pendingDownloadFilenameInput,
                            onValueChange = { pendingDownloadFilenameInput = it },
                            singleLine = true,
                            cursorBrush = SolidColor(OneUiBlue),
                            textStyle = LocalTextStyle.current.copy(color = TextPrimary, fontSize = 13.sp),
                            modifier = Modifier.fillMaxWidth()
                        )
                    }
                    DrawerTabChip("Choose different folder...", false, Modifier.fillMaxWidth()) {
                        val name = pendingDownloadFilenameInput.trim().ifBlank { dl.suggestedFilename }
                        runCatching { saveDownloadPickerLauncher.launch(name) }
                            .onFailure { Toast.makeText(context, "Could not open file picker", Toast.LENGTH_SHORT).show() }
                    }
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        DrawerTabChip("Cancel", false, Modifier.weight(1f)) {
                            pendingDownloadPrompt = null
                        }
                        DrawerTabChip("Download", true, Modifier.weight(1f)) {
                            val name = pendingDownloadFilenameInput.trim().ifBlank { dl.suggestedFilename }
                            pendingDownloadPrompt = null
                            NanamiDownloadManager.startDownload(
                                context = context,
                                url = dl.url,
                                suggestedFilename = name,
                                mimeType = dl.mimeType,
                                userAgent = dl.userAgent,
                                cookieHeader = dl.cookieHeader,
                                autoOpenWhenDone = name.endsWith(".apk", ignoreCase = true),
                                sourcePageUrl = dl.sourcePageUrl,
                                hasCustomFilename = true
                            )
                            activeDrawer = ActiveDrawer.Downloads
                        }
                    }
                }
            }
        }

        // Site Permission Prompt Card (WebRTC Camera / Microphone / Protected Media)
        AnimatedVisibility(
            visible = pendingSitePermRequest != null,
            enter = fadeIn(tween(140)) + scaleIn(initialScale = 0.96f),
            exit = fadeOut(tween(120)) + scaleOut(targetScale = 0.96f),
            modifier = Modifier.align(Alignment.BottomCenter).padding(horizontal = 16.dp, vertical = 18.dp)
        ) {
            pendingSitePermRequest?.let { req ->
                val host = NanamiCore.formatHost(req.origin?.toString().orEmpty()).ifBlank { "This site" }
                val resList = req.resources.orEmpty().toList()
                val wantsCam = PermissionRequest.RESOURCE_VIDEO_CAPTURE in resList
                val wantsMic = PermissionRequest.RESOURCE_AUDIO_CAPTURE in resList
                val wantsDrm = PermissionRequest.RESOURCE_PROTECTED_MEDIA_ID in resList
                val detail = when {
                    wantsCam && wantsMic -> "$host wants to use your camera and microphone."
                    wantsCam -> "$host wants to use your camera."
                    wantsMic -> "$host wants to use your microphone."
                    wantsDrm -> "$host wants to play protected media."
                    else -> "$host wants to access a device permission."
                }
                Column(
                    modifier = Modifier
                        .widthIn(max = 420.dp)
                        .fillMaxWidth()
                        .clip(RoundedCornerShape(20.dp))
                        .background(PanelBg)
                        .border(1.dp, CardBorder, RoundedCornerShape(20.dp))
                        .padding(16.dp),
                    verticalArrangement = Arrangement.spacedBy(10.dp)
                ) {
                    Text("Site permission", color = TextPrimary, fontSize = 15.sp, fontWeight = FontWeight.SemiBold)
                    Text(detail, color = TextMuted, fontSize = 12.sp)
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        DrawerTabChip("Block", false, Modifier.weight(1f)) {
                            val r = pendingSitePermRequest
                            pendingSitePermRequest = null
                            runCatching { r?.deny() }
                        }
                        DrawerTabChip("Allow", true, Modifier.weight(1f)) {
                            val r = pendingSitePermRequest
                            pendingSitePermRequest = null
                            if (r != null) {
                                val requested = r.resources.orEmpty().toList()
                                val neededRuntime = mutableListOf<String>()
                                if (PermissionRequest.RESOURCE_VIDEO_CAPTURE in requested &&
                                    ContextCompat.checkSelfPermission(context, Manifest.permission.CAMERA) != PackageManager.PERMISSION_GRANTED) {
                                    neededRuntime.add(Manifest.permission.CAMERA)
                                }
                                if (PermissionRequest.RESOURCE_AUDIO_CAPTURE in requested &&
                                    ContextCompat.checkSelfPermission(context, Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED) {
                                    neededRuntime.add(Manifest.permission.RECORD_AUDIO)
                                }
                                val finishGrant: () -> Unit = {
                                    val allowed = requested.filter { item ->
                                        when (item) {
                                            PermissionRequest.RESOURCE_VIDEO_CAPTURE ->
                                                ContextCompat.checkSelfPermission(context, Manifest.permission.CAMERA) == PackageManager.PERMISSION_GRANTED
                                            PermissionRequest.RESOURCE_AUDIO_CAPTURE ->
                                                ContextCompat.checkSelfPermission(context, Manifest.permission.RECORD_AUDIO) == PackageManager.PERMISSION_GRANTED
                                            PermissionRequest.RESOURCE_PROTECTED_MEDIA_ID -> true
                                            else -> false
                                        }
                                    }
                                    runCatching {
                                        if (allowed.isNotEmpty()) r.grant(allowed.toTypedArray()) else r.deny()
                                    }
                                }
                                if (neededRuntime.isEmpty()) {
                                    finishGrant()
                                } else {
                                    pendingRuntimePermAction = { finishGrant() }
                                    runtimePermLauncher.launch(neededRuntime.toTypedArray())
                                }
                            }
                        }
                    }
                }
            }
        }

        // Geolocation Permission Prompt Card
        AnimatedVisibility(
            visible = pendingGeoRequest != null,
            enter = fadeIn(tween(140)) + scaleIn(initialScale = 0.96f),
            exit = fadeOut(tween(120)) + scaleOut(targetScale = 0.96f),
            modifier = Modifier.align(Alignment.BottomCenter).padding(horizontal = 16.dp, vertical = 18.dp)
        ) {
            pendingGeoRequest?.let { (origin, _) ->
                val host = NanamiCore.formatHost(origin).ifBlank { origin }
                Column(
                    modifier = Modifier
                        .widthIn(max = 420.dp)
                        .fillMaxWidth()
                        .clip(RoundedCornerShape(20.dp))
                        .background(PanelBg)
                        .border(1.dp, CardBorder, RoundedCornerShape(20.dp))
                        .padding(16.dp),
                    verticalArrangement = Arrangement.spacedBy(10.dp)
                ) {
                    Text("Site permission", color = TextPrimary, fontSize = 15.sp, fontWeight = FontWeight.SemiBold)
                    Text("$host wants to know your location.", color = TextMuted, fontSize = 12.sp)
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        DrawerTabChip("Block", false, Modifier.weight(1f)) {
                            val pair = pendingGeoRequest
                            pendingGeoRequest = null
                            pair?.let { (org, cb) -> runCatching { cb.invoke(org, false, false) } }
                        }
                        DrawerTabChip("Allow", true, Modifier.weight(1f)) {
                            val pair = pendingGeoRequest
                            pendingGeoRequest = null
                            if (pair != null) {
                                val (org, cb) = pair
                                val hasLoc = ContextCompat.checkSelfPermission(context, Manifest.permission.ACCESS_FINE_LOCATION) == PackageManager.PERMISSION_GRANTED ||
                                    ContextCompat.checkSelfPermission(context, Manifest.permission.ACCESS_COARSE_LOCATION) == PackageManager.PERMISSION_GRANTED
                                if (hasLoc) {
                                    runCatching { cb.invoke(org, true, false) }
                                } else {
                                    pendingRuntimePermAction = { grants ->
                                        val granted = grants[Manifest.permission.ACCESS_FINE_LOCATION] == true ||
                                            grants[Manifest.permission.ACCESS_COARSE_LOCATION] == true
                                        runCatching { cb.invoke(org, granted, false) }
                                    }
                                    runtimePermLauncher.launch(
                                        arrayOf(
                                            Manifest.permission.ACCESS_FINE_LOCATION,
                                            Manifest.permission.ACCESS_COARSE_LOCATION
                                        )
                                    )
                                }
                            }
                        }
                    }
                }
            }
        }

        // Password Add/Edit Dialog Overlay
        editingPassword?.let { draft ->
            PasswordEditorOverlay(
                initial = draft,
                exists = savedPasswords.any { it.id == draft.id },
                onDismiss = { editingPassword = null },
                onDelete = {
                    val label = draft.siteName.ifBlank { draft.url.ifBlank { "this login" } }
                    pendingConfirm = ConfirmActionState(
                        title = "Delete saved login?",
                        message = "Remove saved password for \"$label\"?",
                        confirmLabel = "Delete",
                        isDestructive = true,
                        onConfirm = {
                            val updated = savedPasswords.filterNot { it.id == draft.id }
                            savedPasswords = updated
                            savePasswordsToPrefs(context, updated)
                            pushAutofillForPage(webViewRef, currentUrl, updated)
                            editingPassword = null
                        }
                    )
                },
                onSave = { saved ->
                    val exists = savedPasswords.any { it.id == saved.id }
                    val updated = if (exists) savedPasswords.map { if (it.id == saved.id) saved else it } else listOf(saved) + savedPasswords
                    savedPasswords = updated
                    savePasswordsToPrefs(context, updated)
                    pushAutofillForPage(webViewRef, currentUrl, updated)
                    editingPassword = null
                }
            )
        }

        // Script / CSS Editor Dialog Overlay
        editingScript?.let { draft ->
            ScriptEditorOverlay(
                initial = draft,
                exists = userScripts.any { it.id == draft.id },
                onDismiss = { editingScript = null },
                onDelete = {
                    pendingConfirm = ConfirmActionState(
                        title = "Delete script?",
                        message = "Remove \"${draft.name}\" from Scripts & Styles?",
                        confirmLabel = "Delete",
                        isDestructive = true,
                        onConfirm = {
                            val updated = userScripts.filterNot { it.id == draft.id }
                            userScripts = updated
                            saveScriptsToPrefs(context, updated)
                            editingScript = null
                            webViewRef?.reload()
                        }
                    )
                },
                onSave = { saved ->
                    val exists = userScripts.any { it.id == saved.id }
                    val updated = if (exists) userScripts.map { if (it.id == saved.id) saved else it } else listOf(saved) + userScripts
                    userScripts = updated
                    saveScriptsToPrefs(context, updated)
                    editingScript = null
                    injectScriptsIntoWebView(webViewRef, currentUrl, updated)
                }
            )
        }

        // Samsung One UI Multi-Page Back / Forward History Jump Panel (triggered by long-pressing Back/Forward)
        AnimatedVisibility(
            visible = navJumpTitle != null,
            enter = fadeIn(tween(140)) + scaleIn(
                initialScale = 0.92f,
                animationSpec = spring(dampingRatio = 0.78f, stiffness = Spring.StiffnessMedium)
            ),
            exit = fadeOut(tween(110)) + scaleOut(targetScale = 0.94f, animationSpec = tween(110))
        ) {
            val headerTitle = navJumpTitle ?: ""
            Box(
                modifier = Modifier
                    .fillMaxSize()
                    .background(Color.Black.copy(alpha = 0.65f))
                    .clickable(interactionSource = remember { MutableInteractionSource() }, indication = null) {
                        navJumpTitle = null
                    }
                    .padding(20.dp),
                contentAlignment = Alignment.Center
            ) {
                Column(
                    modifier = Modifier
                        .widthIn(max = 400.dp)
                        .fillMaxWidth()
                        .heightIn(max = 460.dp)
                        .clip(RoundedCornerShape(22.dp))
                        .background(PanelBg)
                        .border(1.dp, CardBorder, RoundedCornerShape(22.dp))
                        .clickable(interactionSource = remember { MutableInteractionSource() }, indication = null, onClick = {})
                        .padding(16.dp),
                    verticalArrangement = Arrangement.spacedBy(10.dp)
                ) {
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        Text(
                            text = headerTitle,
                            color = TextPrimary,
                            fontSize = 16.sp,
                            fontWeight = FontWeight.SemiBold,
                            modifier = Modifier.weight(1f)
                        )
                        Box(
                            modifier = Modifier
                                .size(32.dp)
                                .clip(RoundedCornerShape(10.dp))
                                .background(CardBg)
                                .clickable { navJumpTitle = null },
                            contentAlignment = Alignment.Center
                        ) {
                            Icon(Icons.Rounded.Close, "Close", tint = TextMuted, modifier = Modifier.size(18.dp))
                        }
                    }
                    LazyColumn(verticalArrangement = Arrangement.spacedBy(6.dp)) {
                        items(navJumpEntries) { entry ->
                            Row(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .clip(RoundedCornerShape(14.dp))
                                    .background(CardBg)
                                    .clickable {
                                        navJumpTitle = null
                                        webViewRef?.goBackOrForward(entry.steps)
                                    }
                                    .padding(horizontal = 14.dp, vertical = 11.dp),
                                verticalAlignment = Alignment.CenterVertically,
                                horizontalArrangement = Arrangement.spacedBy(10.dp)
                            ) {
                                Column(modifier = Modifier.weight(1f)) {
                                    Text(
                                        text = entry.title,
                                        color = TextPrimary,
                                        fontSize = 13.5.sp,
                                        fontWeight = FontWeight.SemiBold,
                                        maxLines = 1,
                                        overflow = TextOverflow.Ellipsis
                                    )
                                    Text(
                                        text = entry.host,
                                        color = TextMuted,
                                        fontSize = 11.5.sp,
                                        maxLines = 1,
                                        overflow = TextOverflow.Ellipsis
                                    )
                                }
                                Box(
                                    modifier = Modifier
                                        .clip(RoundedCornerShape(8.dp))
                                        .background(MasterOnBg)
                                        .padding(horizontal = 8.dp, vertical = 4.dp)
                                ) {
                                    Text(
                                        text = if (entry.steps < 0) "${entry.steps}" else "+${entry.steps}",
                                        color = OneUiBlue,
                                        fontSize = 11.5.sp,
                                        fontWeight = FontWeight.Bold
                                    )
                                }
                            }
                        }
                    }
                }
            }
        }

        // Samsung One UI Confirmation Dialog (protects destructive delete/clear actions from accidental taps)
        var lastConfirm by remember { mutableStateOf<ConfirmActionState?>(null) }
        if (pendingConfirm != null) lastConfirm = pendingConfirm
        AnimatedVisibility(
            visible = pendingConfirm != null,
            enter = fadeIn(tween(130)) + scaleIn(
                initialScale = 0.90f,
                animationSpec = spring(dampingRatio = 0.76f, stiffness = Spring.StiffnessMedium)
            ),
            exit = fadeOut(tween(100)) + scaleOut(targetScale = 0.93f, animationSpec = tween(100))
        ) {
            val confirm = pendingConfirm ?: lastConfirm
            if (confirm != null) {
                Box(
                    modifier = Modifier
                        .fillMaxSize()
                        .background(Color.Black.copy(alpha = 0.72f))
                        .clickable(interactionSource = remember { MutableInteractionSource() }, indication = null) {
                            pendingConfirm = null
                        }
                        .padding(24.dp),
                    contentAlignment = Alignment.Center
                ) {
                    Column(
                        modifier = Modifier
                            .widthIn(max = 380.dp)
                            .fillMaxWidth()
                            .clip(RoundedCornerShape(22.dp))
                            .background(PanelBg)
                            .border(1.dp, CardBorder, RoundedCornerShape(22.dp))
                            .clickable(interactionSource = remember { MutableInteractionSource() }, indication = null, onClick = {})
                            .padding(20.dp),
                        verticalArrangement = Arrangement.spacedBy(12.dp)
                    ) {
                        Text(confirm.title, color = TextPrimary, fontSize = 17.sp, fontWeight = FontWeight.SemiBold)
                        Text(confirm.message, color = TextMuted, fontSize = 13.sp, lineHeight = 19.sp)
                        Spacer(Modifier.height(4.dp))
                        Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                            Box(
                                modifier = Modifier
                                    .weight(1f)
                                    .height(44.dp)
                                    .clip(RoundedCornerShape(14.dp))
                                    .background(CardBg)
                                    .clickable { pendingConfirm = null },
                                contentAlignment = Alignment.Center
                            ) {
                                Text("Cancel", color = TextPrimary, fontSize = 13.sp, fontWeight = FontWeight.SemiBold)
                            }
                            Box(
                                modifier = Modifier
                                    .weight(1f)
                                    .height(44.dp)
                                    .clip(RoundedCornerShape(14.dp))
                                    .background(if (confirm.isDestructive) Color(0xFFD94141) else OneUiBlue)
                                    .clickable {
                                        val action = confirm.onConfirm
                                        pendingConfirm = null
                                        action()
                                    },
                                contentAlignment = Alignment.Center
                            ) {
                                Text(confirm.confirmLabel, color = Color.White, fontSize = 13.sp, fontWeight = FontWeight.SemiBold)
                            }
                        }
                    }
                }
            }
        }
        // Fullscreen HTML5 / YouTube Video Overlay (auto-landscape + hidden system bars)
        customFullscreenView?.let { fsView ->
            AndroidView(
                modifier = Modifier.fillMaxSize().background(Color.Black),
                factory = { ctx ->
                    FrameLayout(ctx).apply {
                        setBackgroundColor(android.graphics.Color.BLACK)
                        (fsView.parent as? android.view.ViewGroup)?.removeView(fsView)
                        addView(
                            fsView,
                            FrameLayout.LayoutParams(
                                FrameLayout.LayoutParams.MATCH_PARENT,
                                FrameLayout.LayoutParams.MATCH_PARENT
                            )
                        )
                    }
                }
            )
        }
    }
}

@Composable
private fun MobileGridMenuOverlay(
    currentHost: String,
    canGoBack: Boolean,
    canGoForward: Boolean,
    isLoading: Boolean,
    desktopSiteMode: Boolean,
    isTranslated: Boolean,
    hasActiveDownloads: Boolean,
    hasRunningScripts: Boolean,
    canOpenInApp: Boolean,
    onDismiss: () -> Unit,
    onHome: () -> Unit,
    onOpenSpotlight: () -> Unit,
    onOpenFind: () -> Unit = {},
    onBack: () -> Unit,
    onForward: () -> Unit,
    onBackLongPress: () -> Unit = {},
    onForwardLongPress: () -> Unit = {},
    onReloadOrStop: () -> Unit,
    onToggleDesktopSite: () -> Unit,
    onOpenInApp: () -> Unit,
    onNewWindow: () -> Unit,
    onOpenDrawer: (ActiveDrawer) -> Unit
) {
    Box(
        modifier = Modifier
            .fillMaxSize()
            .background(Color.Black.copy(alpha = 0.58f))
            .clickable(interactionSource = remember { MutableInteractionSource() }, indication = null, onClick = onDismiss)
            .padding(horizontal = 16.dp, vertical = 22.dp),
        contentAlignment = Alignment.BottomCenter
    ) {
        Column(
            modifier = Modifier
                .widthIn(max = 420.dp)
                .fillMaxWidth()
                .clip(RoundedCornerShape(24.dp))
                .background(PanelBg)
                .border(1.dp, CardBorder, RoundedCornerShape(24.dp))
                .clickable(interactionSource = remember { MutableInteractionSource() }, indication = null, onClick = {})
                .padding(16.dp),
            verticalArrangement = Arrangement.spacedBy(12.dp)
        ) {
            // Top Address Bar pill + Nanami Home badge + New Window button
            Row(
                modifier = Modifier.fillMaxWidth(),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                Box(
                    modifier = Modifier
                        .size(40.dp)
                        .clip(RoundedCornerShape(12.dp))
                        .background(CardBg)
                        .clickable(onClick = onHome),
                    contentAlignment = Alignment.Center
                ) {
                    Image(
                        painter = painterResource(id = R.drawable.ic_nanami_browser_logo),
                        contentDescription = "Home",
                        contentScale = ContentScale.Fit,
                        modifier = Modifier.size(28.dp)
                    )
                }

                Row(
                    modifier = Modifier
                        .weight(1f)
                        .height(40.dp)
                        .clip(RoundedCornerShape(14.dp))
                        .background(AccentPill)
                        .clickable(onClick = onOpenSpotlight)
                        .padding(horizontal = 14.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Icon(Icons.Rounded.Public, null, tint = AccentFg, modifier = Modifier.size(18.dp))
                    Spacer(Modifier.width(8.dp))
                    Text(
                        text = currentHost.ifEmpty { "Search or enter address" },
                        color = if (currentHost.isEmpty()) TextMuted else TextPrimary,
                        fontSize = 13.sp,
                        fontWeight = FontWeight.Medium,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis
                    )
                }

                Box(
                    modifier = Modifier
                        .size(40.dp)
                        .clip(RoundedCornerShape(12.dp))
                        .background(CardBg)
                        .clickable(onClick = onNewWindow),
                    contentAlignment = Alignment.Center
                ) {
                    Icon(Icons.Rounded.Add, "New Window", tint = TextPrimary, modifier = Modifier.size(20.dp))
                }
            }

            // Compact Navigation Strip: Back | Forward | Reload | Desktop (long-press Back/Fwd for multi-page history)
            Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                MobileCompactPill(Icons.AutoMirrored.Rounded.ArrowBack, "Back", enabled = canGoBack, accent = false, modifier = Modifier.weight(1f), onLongClick = onBackLongPress, onClick = onBack)
                MobileCompactPill(Icons.AutoMirrored.Rounded.ArrowForward, "Fwd", enabled = canGoForward, accent = false, modifier = Modifier.weight(1f), onLongClick = onForwardLongPress, onClick = onForward)
                MobileCompactPill(
                    if (isLoading) Icons.Rounded.Close else Icons.Rounded.Refresh,
                    if (isLoading) "Stop" else "Reload",
                    enabled = true,
                    accent = isLoading,
                    modifier = Modifier.weight(1f),
                    onClick = onReloadOrStop
                )
                MobileCompactPill(Icons.Rounded.DesktopWindows, "PC", enabled = true, accent = desktopSiteMode, modifier = Modifier.weight(1f), onClick = onToggleDesktopSite)
            }

            // Quick Page Actions Strip: Find | Translate | Open in App
            Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                MobileCompactPill(Icons.Rounded.Search, "Find", enabled = true, accent = false, modifier = Modifier.weight(1f), onClick = onOpenFind)
                MobileCompactPill(Icons.Rounded.Translate, "Translate", enabled = true, accent = isTranslated, modifier = Modifier.weight(1f)) {
                    onOpenDrawer(ActiveDrawer.Translate)
                }
                MobileCompactPill(Icons.AutoMirrored.Rounded.OpenInNew, "Open in app", enabled = canOpenInApp, accent = false, modifier = Modifier.weight(1f), onClick = onOpenInApp)
            }

            // Tool Grid Row 1 (2x3 symmetrical One UI grid)
            Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                MobileGridTile(Icons.Rounded.Download, "Downloads", enabled = true, accent = hasActiveDownloads, modifier = Modifier.weight(1f)) {
                    onOpenDrawer(ActiveDrawer.Downloads)
                }
                MobileGridTile(Icons.Rounded.Key, "Passwords", enabled = true, accent = false, modifier = Modifier.weight(1f)) {
                    onOpenDrawer(ActiveDrawer.Passwords)
                }
                MobileGridTile(Icons.Rounded.Code, "Scripts", enabled = true, accent = hasRunningScripts, modifier = Modifier.weight(1f)) {
                    onOpenDrawer(ActiveDrawer.Scripts)
                }
            }

            // Tool Grid Row 2
            Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                MobileGridTile(Icons.Rounded.Shield, "Ad Block", enabled = true, accent = true, modifier = Modifier.weight(1f)) {
                    onOpenDrawer(ActiveDrawer.Shield)
                }
                MobileGridTile(Icons.Rounded.History, "History", enabled = true, accent = false, modifier = Modifier.weight(1f)) {
                    onOpenDrawer(ActiveDrawer.History)
                }
                MobileGridTile(Icons.Rounded.Settings, "Settings", enabled = true, accent = false, modifier = Modifier.weight(1f)) {
                    onOpenDrawer(ActiveDrawer.Settings)
                }
            }
        }
    }
}

@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun MobileCompactPill(
    icon: ImageVector,
    label: String,
    enabled: Boolean,
    accent: Boolean,
    modifier: Modifier,
    onLongClick: (() -> Unit)? = null,
    onClick: () -> Unit
) {
    val bg = when {
        !enabled -> CardBg.copy(alpha = 0.55f)
        accent -> MasterOnBg
        else -> CardBg
    }
    val tint = when {
        !enabled -> TextMuted.copy(alpha = 0.35f)
        accent -> OneUiBlue
        else -> TextPrimary
    }
    Row(
        modifier = modifier
            .height(38.dp)
            .clip(RoundedCornerShape(12.dp))
            .background(bg)
            .combinedClickable(
                enabled = enabled,
                onClick = onClick,
                onLongClick = onLongClick
            )
            .padding(horizontal = 8.dp),
        horizontalArrangement = Arrangement.Center,
        verticalAlignment = Alignment.CenterVertically
    ) {
        Icon(icon, label, tint = tint, modifier = Modifier.size(18.dp))
        Spacer(Modifier.width(5.dp))
        Text(label, color = if (enabled) TextPrimary else TextMuted.copy(alpha = 0.4f), fontSize = 12.sp, maxLines = 1)
    }
}

@Composable
private fun PasswordEditorOverlay(
    initial: SavedPasswordItem,
    exists: Boolean,
    onDismiss: () -> Unit,
    onDelete: () -> Unit,
    onSave: (SavedPasswordItem) -> Unit
) {
    var site by remember(initial) { mutableStateOf(initial.siteName) }
    var url by remember(initial) { mutableStateOf(initial.url) }
    var username by remember(initial) { mutableStateOf(initial.username) }
    var password by remember(initial) { mutableStateOf(initial.password) }

    Box(
        modifier = Modifier
            .fillMaxSize()
            .background(Color.Black.copy(alpha = 0.72f))
            .clickable(interactionSource = remember { MutableInteractionSource() }, indication = null, onClick = onDismiss)
            .padding(18.dp),
        contentAlignment = Alignment.Center
    ) {
        Column(
            modifier = Modifier
                .widthIn(max = 480.dp)
                .fillMaxWidth()
                .clip(RoundedCornerShape(16.dp))
                .background(PanelBg)
                .border(1.dp, CardBorder, RoundedCornerShape(16.dp))
                .clickable(interactionSource = remember { MutableInteractionSource() }, indication = null, onClick = {})
                .verticalScroll(rememberScrollState())
                .padding(16.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp)
        ) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text(
                    if (exists) "Edit Login" else "Add Login",
                    color = TextPrimary,
                    fontSize = 16.sp,
                    fontWeight = FontWeight.SemiBold,
                    modifier = Modifier.weight(1f)
                )
                if (exists) {
                    Box(
                        modifier = Modifier
                            .size(38.dp)
                            .clip(RoundedCornerShape(10.dp))
                            .background(Color(0x22FF6B6B))
                            .clickable(onClick = onDelete),
                        contentAlignment = Alignment.Center
                    ) {
                        Icon(Icons.Rounded.Delete, "Delete", tint = Color(0xFFFF6B6B), modifier = Modifier.size(20.dp))
                    }
                    Spacer(Modifier.width(8.dp))
                }
                Box(
                    modifier = Modifier
                        .size(38.dp)
                        .clip(RoundedCornerShape(10.dp))
                        .background(CardBg)
                        .clickable(onClick = onDismiss),
                    contentAlignment = Alignment.Center
                ) {
                    Icon(Icons.Rounded.Close, "Close", tint = TextMuted, modifier = Modifier.size(20.dp))
                }
            }

            EditorField("Site name", site, onValueChange = { site = it }, singleLine = true)
            EditorField("Website URL", url, onValueChange = { url = it }, singleLine = true)
            EditorField("Username or email", username, onValueChange = { username = it }, singleLine = true)
            EditorField(
                label = "Password",
                value = password,
                onValueChange = { password = it },
                singleLine = true,
                keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Password),
                visualTransformation = PasswordVisualTransformation()
            )

            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                DrawerTabChip("Cancel", false, Modifier.weight(1f), onClick = onDismiss)
                DrawerTabChip("Save", true, Modifier.weight(1f)) {
                    if (password.isNotEmpty()) {
                        onSave(
                            initial.copy(
                                siteName = site.trim().ifEmpty { NanamiCore.formatHost(url).ifEmpty { url.trim() } },
                                url = url.trim(),
                                username = username.trim(),
                                password = password
                            )
                        )
                    }
                }
            }
        }
    }
}

@Composable
private fun MobileGridTile(
    icon: ImageVector,
    label: String,
    enabled: Boolean,
    accent: Boolean,
    modifier: Modifier,
    onClick: () -> Unit
) {
    val bg = when {
        !enabled -> CardBg.copy(alpha = 0.55f)
        accent -> MasterOnBg
        else -> CardBg
    }
    val tint = when {
        !enabled -> TextMuted.copy(alpha = 0.35f)
        accent -> OneUiBlue
        else -> TextPrimary
    }
    Column(
        modifier = modifier
            .clip(RoundedCornerShape(16.dp))
            .background(bg)
            .clickable(enabled = enabled, onClick = onClick)
            .padding(vertical = 12.dp, horizontal = 4.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.spacedBy(6.dp)
    ) {
        Icon(icon, label, tint = tint, modifier = Modifier.size(22.dp))
        Text(label, color = if (enabled) TextPrimary else TextMuted.copy(alpha = 0.4f), fontSize = 11.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
    }
}

@Composable
private fun OneUiSwitch(checked: Boolean, onCheckedChange: (Boolean) -> Unit) {
    // Smooth Samsung One UI animated pill toggle (40x22dp) with spring thumb glide & subtle mid-slide stretch
    val progress by animateFloatAsState(
        targetValue = if (checked) 1f else 0f,
        animationSpec = spring(dampingRatio = 0.72f, stiffness = 520f),
        label = "oneUiSwitchThumb"
    )
    val trackColor by animateColorAsState(
        targetValue = if (checked) OneUiBlue else Color(0xFF4A4E5C),
        animationSpec = tween(175),
        label = "oneUiSwitchTrack"
    )
    val midStretch = (1f - kotlin.math.abs(progress - 0.5f) * 2f).coerceIn(0f, 1f)
    val thumbWidth = (16f + midStretch * 3.5f).dp
    val maxTravel = 40f - 6f - (16f + midStretch * 3.5f)
    val offsetX = (maxTravel * progress.coerceIn(0f, 1f)).dp

    Box(
        modifier = Modifier
            .height(34.dp)
            .clickable(
                interactionSource = remember { MutableInteractionSource() },
                indication = null,
                onClick = { onCheckedChange(!checked) }
            ),
        contentAlignment = Alignment.Center
    ) {
        Box(
            modifier = Modifier
                .width(40.dp)
                .height(22.dp)
                .clip(RoundedCornerShape(50))
                .background(trackColor)
                .padding(3.dp),
            contentAlignment = Alignment.CenterStart
        ) {
            Box(
                modifier = Modifier
                    .offset(x = offsetX)
                    .width(thumbWidth)
                    .height(16.dp)
                    .clip(RoundedCornerShape(50))
                    .background(Color(0xFFFAFBFF))
            )
        }
    }
}

@Composable
private fun OneUiSettingsRow(title: String, subtitle: String, accentSubtitle: Boolean = false, onClick: () -> Unit) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .clickable(onClick = onClick)
            .padding(horizontal = 16.dp, vertical = 9.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        Column(modifier = Modifier.weight(1f)) {
            Text(title, color = TextPrimary, fontSize = 13.sp, lineHeight = 17.sp, fontWeight = FontWeight.SemiBold, maxLines = 1, overflow = TextOverflow.Ellipsis)
            Text(subtitle, color = if (accentSubtitle) OneUiBlue else TextMuted, fontSize = 11.sp, lineHeight = 14.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
        }
        Icon(Icons.Rounded.ChevronRight, null, tint = TextMuted, modifier = Modifier.size(16.dp))
    }
}

@Composable
private fun ScriptRowCard(
    item: UserScriptItem,
    runningHere: Boolean,
    onToggle: (Boolean) -> Unit,
    onEdit: () -> Unit,
    onDelete: () -> Unit
) {
    Column(
        modifier = Modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(16.dp))
            .background(if (runningHere) MasterOnBg else CardBg)
            .padding(12.dp),
        verticalArrangement = Arrangement.spacedBy(10.dp)
    ) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            verticalAlignment = Alignment.CenterVertically
        ) {
            Column(modifier = Modifier.weight(1f)) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Box(
                        modifier = Modifier
                            .clip(RoundedCornerShape(5.dp))
                            .background(if (item.isCss) CssBadgeBg else JsBadgeBg)
                            .padding(horizontal = 6.dp, vertical = 2.dp)
                    ) {
                        Text(
                            if (item.isCss) "CSS" else "JS",
                            color = if (item.isCss) CssBadgeFg else JsBadgeFg,
                            fontSize = 9.sp,
                            fontWeight = FontWeight.Bold
                        )
                    }
                    Spacer(Modifier.width(7.dp))
                    Text(
                        item.name,
                        color = if (item.enabled) TextPrimary else TextMuted,
                        fontSize = 13.sp,
                        fontWeight = FontWeight.SemiBold,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis
                    )
                }
                Spacer(Modifier.height(3.dp))
                Text(
                    "${if (item.matchPattern == "*://*/*") "All sites" else item.matchPattern}  •  ${if (runningHere) "Running" else if (item.enabled) "Ready" else "Off"}",
                    color = if (runningHere) OneUiBlue else TextMuted,
                    fontSize = 11.sp,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis
                )
            }
            Spacer(Modifier.width(8.dp))
            OneUiSwitch(checked = item.enabled, onCheckedChange = onToggle)
        }

        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Row(
                modifier = Modifier
                    .weight(1f)
                    .height(36.dp)
                    .clip(RoundedCornerShape(10.dp))
                    .background(Color(0xFF232734))
                    .clickable(onClick = onEdit),
                horizontalArrangement = Arrangement.Center,
                verticalAlignment = Alignment.CenterVertically
            ) {
                Icon(Icons.Rounded.Edit, null, tint = TextPrimary, modifier = Modifier.size(16.dp))
                Spacer(Modifier.width(6.dp))
                Text("Edit", color = TextPrimary, fontSize = 12.sp, fontWeight = FontWeight.SemiBold)
            }
            Row(
                modifier = Modifier
                    .weight(1f)
                    .height(36.dp)
                    .clip(RoundedCornerShape(10.dp))
                    .background(Color(0x22FF6B6B))
                    .clickable(onClick = onDelete),
                horizontalArrangement = Arrangement.Center,
                verticalAlignment = Alignment.CenterVertically
            ) {
                Icon(Icons.Rounded.DeleteOutline, null, tint = Color(0xFFFF6B6B), modifier = Modifier.size(16.dp))
                Spacer(Modifier.width(6.dp))
                Text("Delete", color = Color(0xFFFF6B6B), fontSize = 12.sp, fontWeight = FontWeight.SemiBold)
            }
        }
    }
}

@Composable
private fun ScriptEditorOverlay(
    initial: UserScriptItem,
    exists: Boolean,
    onDismiss: () -> Unit,
    onDelete: () -> Unit,
    onSave: (UserScriptItem) -> Unit
) {
    var name by remember(initial) { mutableStateOf(initial.name) }
    var match by remember(initial) { mutableStateOf(initial.matchPattern) }
    var code by remember(initial) { mutableStateOf(initial.code) }

    Box(
        modifier = Modifier
            .fillMaxSize()
            .background(Color.Black.copy(alpha = 0.72f))
            .clickable(interactionSource = remember { MutableInteractionSource() }, indication = null, onClick = onDismiss)
            .padding(18.dp),
        contentAlignment = Alignment.Center
    ) {
        Column(
            modifier = Modifier
                .widthIn(max = 520.dp)
                .fillMaxWidth()
                .clip(RoundedCornerShape(16.dp))
                .background(PanelBg)
                .border(1.dp, CardBorder, RoundedCornerShape(16.dp))
                .clickable(interactionSource = remember { MutableInteractionSource() }, indication = null, onClick = {})
                .verticalScroll(rememberScrollState())
                .padding(16.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp)
        ) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text(
                    if (initial.isCss) "Edit CSS Style" else "Edit JS Script",
                    color = TextPrimary,
                    fontSize = 16.sp,
                    fontWeight = FontWeight.SemiBold,
                    modifier = Modifier.weight(1f)
                )
                if (exists) {
                    Box(
                        modifier = Modifier
                            .size(38.dp)
                            .clip(RoundedCornerShape(10.dp))
                            .background(Color(0x22FF6B6B))
                            .clickable(onClick = onDelete),
                        contentAlignment = Alignment.Center
                    ) {
                        Icon(Icons.Rounded.Delete, "Delete", tint = Color(0xFFFF6B6B), modifier = Modifier.size(20.dp))
                    }
                    Spacer(Modifier.width(8.dp))
                }
                Box(
                    modifier = Modifier
                        .size(38.dp)
                        .clip(RoundedCornerShape(10.dp))
                        .background(CardBg)
                        .clickable(onClick = onDismiss),
                    contentAlignment = Alignment.Center
                ) {
                    Icon(Icons.Rounded.Close, "Close", tint = TextMuted, modifier = Modifier.size(20.dp))
                }
            }

            EditorField("Name", name, onValueChange = { name = it }, singleLine = true)
            EditorField("Match URL pattern (e.g. *://*.youtube.com/*)", match, onValueChange = { match = it }, singleLine = true)
            EditorField("Code", code, onValueChange = { code = it }, singleLine = false, modifier = Modifier.height(170.dp))

            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                DrawerTabChip("Cancel", false, Modifier.weight(1f), onClick = onDismiss)
                DrawerTabChip("Save", true, Modifier.weight(1f)) {
                    onSave(
                        initial.copy(
                            name = name.trim().ifEmpty { "Untitled" },
                            matchPattern = match.trim().ifEmpty { "*://*/*" },
                            code = code
                        )
                    )
                }
            }
        }
    }
}

@Composable
private fun EditorField(
    label: String,
    value: String,
    onValueChange: (String) -> Unit,
    singleLine: Boolean,
    modifier: Modifier = Modifier,
    keyboardOptions: KeyboardOptions = KeyboardOptions.Default,
    visualTransformation: VisualTransformation = VisualTransformation.None
) {
    Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
        Text(label, color = TextMuted, fontSize = 11.sp)
        Box(
            modifier = modifier
                .fillMaxWidth()
                .clip(RoundedCornerShape(10.dp))
                .background(CardBg)
                .border(1.dp, CardBorder, RoundedCornerShape(10.dp))
                .padding(10.dp)
        ) {
            BasicTextField(
                value = value,
                onValueChange = onValueChange,
                singleLine = singleLine,
                keyboardOptions = keyboardOptions,
                visualTransformation = visualTransformation,
                cursorBrush = SolidColor(OneUiBlue),
                textStyle = LocalTextStyle.current.copy(
                    color = TextPrimary,
                    fontSize = 13.sp,
                    fontFamily = if (singleLine) LocalTextStyle.current.fontFamily else FontFamily.Monospace
                ),
                modifier = Modifier.fillMaxSize()
            )
        }
    }
}

@Composable
private fun DrawerTabChip(label: String, active: Boolean, modifier: Modifier, onClick: () -> Unit) {
    Box(
        modifier = modifier
            .clip(RoundedCornerShape(10.dp))
            .background(if (active) AccentPill else CardBg)
            .clickable(onClick = onClick)
            .padding(horizontal = 12.dp, vertical = 9.dp),
        contentAlignment = Alignment.Center
    ) {
        Text(label, color = if (active) AccentFg else TextPrimary, fontSize = 12.sp, fontWeight = FontWeight.SemiBold)
    }
}

@Composable
private fun AnimatedVisibilityScope.SlideoutShell(railOffsetDp: Int, onRight: Boolean, title: String, onDismiss: () -> Unit, content: @Composable () -> Unit) {
    Box(
        modifier = Modifier
            .fillMaxSize()
            .padding(start = if (onRight) 0.dp else railOffsetDp.dp, end = if (onRight) railOffsetDp.dp else 0.dp)
            .background(Color.Black.copy(alpha = 0.55f))
            .clickable(interactionSource = remember { MutableInteractionSource() }, indication = null, onClick = onDismiss),
        contentAlignment = if (onRight) Alignment.CenterEnd else Alignment.CenterStart
    ) {
        Row(
            modifier = Modifier
                .animateEnterExit(
                    enter = slideInHorizontally(
                        animationSpec = spring(dampingRatio = 0.84f, stiffness = Spring.StiffnessMedium)
                    ) { if (onRight) it else -it },
                    exit = slideOutHorizontally(animationSpec = tween(150)) { if (onRight) it else -it }
                )
                .width(296.dp)
                .fillMaxHeight()
                .background(PanelBg)
                .clickable(interactionSource = remember { MutableInteractionSource() }, indication = null, onClick = {})
        ) {
            if (onRight) {
                Box(modifier = Modifier.width(1.dp).fillMaxHeight().background(RailDivider))
            }
            Column(modifier = Modifier.weight(1f).fillMaxHeight()) {
                Row(
                    modifier = Modifier.fillMaxWidth().padding(start = 16.dp, end = 10.dp, top = 12.dp, bottom = 6.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Text(title, color = TextPrimary, fontSize = 17.sp, fontWeight = FontWeight.SemiBold, modifier = Modifier.weight(1f))
                    Box(
                        modifier = Modifier
                            .size(32.dp)
                            .clip(RoundedCornerShape(8.dp))
                            .clickable(onClick = onDismiss),
                        contentAlignment = Alignment.Center
                    ) {
                        Icon(Icons.Rounded.Close, "Close", tint = TextMuted, modifier = Modifier.size(18.dp))
                    }
                }
                content()
            }
            if (!onRight) {
                Box(modifier = Modifier.width(1.dp).fillMaxHeight().background(RailDivider))
            }
        }
    }
}

@Composable
private fun NanamiNavigationRail(
    canGoBack: Boolean,
    canGoForward: Boolean,
    isLoading: Boolean,
    hasActiveDownloads: Boolean,
    isTranslated: Boolean,
    hasRunningScripts: Boolean,
    isFindOpen: Boolean = false,
    onBrandClick: () -> Unit,
    onOpenSpotlight: () -> Unit,
    onOpenFind: () -> Unit = {},
    onBack: () -> Unit,
    onForward: () -> Unit,
    onBackLongPress: () -> Unit = {},
    onForwardLongPress: () -> Unit = {},
    onReloadOrStop: () -> Unit,
    onToggleDrawer: (ActiveDrawer) -> Unit
) {
    BoxWithConstraints(
        modifier = Modifier.width(46.dp).fillMaxHeight().background(RailBg)
    ) {
        val compact = maxHeight < 520.dp
        val colMod = if (compact) {
            Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(vertical = 8.dp)
        } else {
            Modifier.fillMaxSize().padding(vertical = 8.dp)
        }
        Column(
            modifier = colMod,
            horizontalAlignment = Alignment.CenterHorizontally
        ) {
            Box(
                modifier = Modifier.size(34.dp).clip(RoundedCornerShape(8.dp)).clickable(onClick = onBrandClick),
                contentAlignment = Alignment.Center
            ) {
                Image(
                    painter = painterResource(id = R.drawable.ic_nanami_browser_logo),
                    contentDescription = "Nanami Browser",
                    contentScale = ContentScale.Fit,
                    modifier = Modifier.size(28.dp)
                )
            }

            Spacer(Modifier.height(10.dp))

            RailIconButton(Icons.Rounded.Public, "Address", accent = true, enabled = true, onClick = onOpenSpotlight)
            Spacer(Modifier.height(4.dp))
            RailIconButton(Icons.AutoMirrored.Rounded.ArrowBack, "Back", accent = false, enabled = canGoBack, onLongClick = onBackLongPress, onClick = onBack)
            Spacer(Modifier.height(4.dp))
            RailIconButton(Icons.AutoMirrored.Rounded.ArrowForward, "Forward", accent = false, enabled = canGoForward, onLongClick = onForwardLongPress, onClick = onForward)
            Spacer(Modifier.height(4.dp))
            RailIconButton(
                if (isLoading) Icons.Rounded.Close else Icons.Rounded.Refresh,
                if (isLoading) "Stop" else "Reload",
                accent = isLoading,
                enabled = true,
                onClick = onReloadOrStop
            )
            Spacer(Modifier.height(4.dp))
            RailIconButton(Icons.Rounded.Search, "Find in page", accent = isFindOpen, enabled = true, onClick = onOpenFind)

            if (compact) {
                Spacer(Modifier.height(12.dp))
            } else {
                Spacer(Modifier.weight(1f))
            }

            RailIconButton(Icons.Rounded.Download, "Downloads", accent = hasActiveDownloads, enabled = true, onClick = { onToggleDrawer(ActiveDrawer.Downloads) })
            Spacer(Modifier.height(4.dp))
            RailIconButton(Icons.Rounded.Translate, "Translate", accent = isTranslated, enabled = true, onClick = { onToggleDrawer(ActiveDrawer.Translate) })
            Spacer(Modifier.height(4.dp))
            RailIconButton(Icons.Rounded.Code, "Scripts & Styles", accent = hasRunningScripts, enabled = true, onClick = { onToggleDrawer(ActiveDrawer.Scripts) })
            Spacer(Modifier.height(4.dp))
            RailIconButton(Icons.Rounded.Key, "Password Manager", accent = false, enabled = true, onClick = { onToggleDrawer(ActiveDrawer.Passwords) })
            Spacer(Modifier.height(4.dp))
            RailIconButton(Icons.Rounded.Shield, "Ad Blocking", accent = true, enabled = true, onClick = { onToggleDrawer(ActiveDrawer.Shield) })
            Spacer(Modifier.height(4.dp))
            RailIconButton(Icons.Rounded.History, "History & Devices", accent = false, enabled = true, onClick = { onToggleDrawer(ActiveDrawer.History) })
            Spacer(Modifier.height(4.dp))
            RailIconButton(Icons.Rounded.Settings, "Settings", accent = false, enabled = true, onClick = { onToggleDrawer(ActiveDrawer.Settings) })
        }
    }
}

private val androidFaviconCache = java.util.concurrent.ConcurrentHashMap<String, android.graphics.Bitmap>()

@Composable
private fun FaviconHistoryRow(url: String, title: String, subtitle: String, onClick: () -> Unit) {
    val host = remember(url) {
        runCatching { android.net.Uri.parse(url).host?.lowercase().orEmpty() }.getOrDefault("")
    }
    var bmp by remember(host) { mutableStateOf(if (host.isNotBlank()) androidFaviconCache[host] else null) }
    LaunchedEffect(host) {
        if (host.isBlank() || bmp != null) return@LaunchedEffect
        val loaded = withContext(Dispatchers.IO) {
            runCatching {
                val conn = (java.net.URL("https://www.google.com/s2/favicons?domain=$host&sz=64").openConnection() as java.net.HttpURLConnection).apply {
                    connectTimeout = 4000
                    readTimeout = 4000
                    instanceFollowRedirects = true
                }
                val bytes = if (conn.responseCode in 200..299) conn.inputStream.use { it.readBytes() } else null
                conn.disconnect()
                if (bytes != null && bytes.size >= 32) android.graphics.BitmapFactory.decodeByteArray(bytes, 0, bytes.size) else null
            }.getOrNull()
        }
        if (loaded != null) {
            androidFaviconCache[host] = loaded
            bmp = loaded
        }
    }
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(14.dp))
            .background(CardBg)
            .clickable(onClick = onClick)
            .padding(horizontal = 12.dp, vertical = 10.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        val img = bmp
        if (img != null) {
            androidx.compose.foundation.Image(
                bitmap = img.asImageBitmap(),
                contentDescription = null,
                modifier = Modifier.size(20.dp).clip(RoundedCornerShape(4.dp))
            )
        } else {
            Icon(Icons.Rounded.Public, contentDescription = null, tint = TextMuted, modifier = Modifier.size(20.dp))
        }
        Spacer(Modifier.width(10.dp))
        Column(modifier = Modifier.weight(1f)) {
            Text(title.ifBlank { subtitle }, color = TextPrimary, fontSize = 13.sp, fontWeight = FontWeight.Medium, maxLines = 1, overflow = TextOverflow.Ellipsis)
            Text(subtitle, color = TextMuted, fontSize = 11.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
        }
    }
}

@Composable
private fun SettingsActionRow(icon: ImageVector, title: String, subtitle: String, onClick: () -> Unit) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(12.dp))
            .background(CardBg)
            .clickable(onClick = onClick)
            .padding(horizontal = 10.dp, vertical = 10.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        Box(
            modifier = Modifier.size(34.dp).clip(RoundedCornerShape(8.dp)).background(AccentPill),
            contentAlignment = Alignment.Center
        ) {
            Icon(icon, null, tint = AccentFg, modifier = Modifier.size(18.dp))
        }
        Spacer(Modifier.width(10.dp))
        Column(modifier = Modifier.weight(1f)) {
            Text(title, color = TextPrimary, fontSize = 13.sp, fontWeight = FontWeight.SemiBold, maxLines = 1, overflow = TextOverflow.Ellipsis)
            Text(subtitle, color = TextMuted, fontSize = 11.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
        }
        Icon(Icons.Rounded.ChevronRight, null, tint = TextMuted, modifier = Modifier.size(18.dp))
    }
}

@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun RailIconButton(
    icon: ImageVector,
    description: String,
    accent: Boolean,
    enabled: Boolean,
    onLongClick: (() -> Unit)? = null,
    onClick: () -> Unit
) {
    val bg = if (accent) AccentPill else Color.Transparent
    val tint = when {
        !enabled -> TextMuted.copy(alpha = 0.35f)
        accent -> AccentFg
        else -> Color(0xFFE2E5EE)
    }
    Box(
        modifier = Modifier
            .size(34.dp)
            .clip(RoundedCornerShape(8.dp))
            .background(bg)
            .combinedClickable(enabled = enabled, onClick = onClick, onLongClick = onLongClick),
        contentAlignment = Alignment.Center
    ) {
        Icon(icon, description, tint = tint, modifier = Modifier.size(18.dp))
    }
}

private fun formatBytesMobile(bytes: Long): String {
    if (bytes <= 0L) return "0 B"
    return when {
        bytes >= 1024L * 1024L * 1024L -> String.format("%.2f GB", bytes / (1024.0 * 1024.0 * 1024.0))
        bytes >= 1024L * 1024L -> String.format("%.1f MB", bytes / (1024.0 * 1024.0))
        bytes >= 1024L -> String.format("%.0f KB", bytes / 1024.0)
        else -> "$bytes B"
    }
}

private fun formatSpeedMobile(bps: Double): String {
    if (bps < 1024.0) return ""
    return if (bps >= 1024.0 * 1024.0) String.format("%.1f MB/s", bps / (1024.0 * 1024.0))
    else String.format("%.0f KB/s", bps / 1024.0)
}

private fun extractOriginUrlMobile(raw: String): String {
    val trimmed = raw.trim()
    if (!trimmed.startsWith("http://", ignoreCase = true) && !trimmed.startsWith("https://", ignoreCase = true)) {
        return ""
    }
    val uri = runCatching { Uri.parse(trimmed) }.getOrNull() ?: return ""
    val scheme = uri.scheme?.lowercase() ?: return ""
    val authority = uri.encodedAuthority ?: return ""
    return if (authority.isNotBlank()) "$scheme://$authority/" else ""
}

private fun resolveLocalDocDisplayName(ctx: Context, url: String): String {
    val uri = runCatching { Uri.parse(url) }.getOrNull()
    if (uri != null && url.startsWith("content://", ignoreCase = true)) {
        val name = NanamiDownloadManager.resolveDisplayNameForUri(ctx, uri)
        if (name.isNotBlank()) return name
    }
    return NanamiCore.formatHost(url).ifBlank { "Local File" }
}

private fun isLocalPdfUriMobile(ctx: Context, url: String): Boolean {
    val isContent = url.startsWith("content://", ignoreCase = true)
    val isFile = url.startsWith("file://", ignoreCase = true)
    if (!isContent && !isFile) return false
    if (url.startsWith("file:///android_asset/", ignoreCase = true)) return false
    val cleanPath = url.substringBefore('?').substringBefore('#')
    if (cleanPath.endsWith(".pdf", ignoreCase = true)) return true
    val uri = runCatching { Uri.parse(url) }.getOrNull() ?: return false
    if (isContent) {
        val mime = runCatching { ctx.contentResolver.getType(uri) }.getOrNull().orEmpty()
        if (mime.equals("application/pdf", ignoreCase = true)) return true
        val disp = NanamiDownloadManager.resolveDisplayNameForUri(ctx, uri)
        if (disp.endsWith(".pdf", ignoreCase = true)) return true
    }
    return runCatching {
        val header = ByteArray(5)
        val n = if (isContent) {
            ctx.contentResolver.openInputStream(uri)?.use { it.read(header) } ?: 0
        } else {
            val f = uri.path?.let { File(it) }
            if (f != null && f.isFile) f.inputStream().use { it.read(header) } else 0
        }
        n >= 5 && header[0] == '%'.code.toByte() && header[1] == 'P'.code.toByte() &&
            header[2] == 'D'.code.toByte() && header[3] == 'F'.code.toByte() && header[4] == '-'.code.toByte()
    }.getOrDefault(false)
}

@Composable
private fun AndroidWebViewMissingScreen(
    onRetry: () -> Unit
) {
    val ctx = LocalContext.current
    Box(
        modifier = Modifier
            .fillMaxSize()
            .background(Color(0xFF0A0B0F))
            .padding(24.dp),
        contentAlignment = Alignment.Center
    ) {
        Column(
            modifier = Modifier
                .widthIn(max = 420.dp)
                .fillMaxWidth()
                .clip(RoundedCornerShape(20.dp))
                .background(CardBg)
                .border(1.dp, CardBorder, RoundedCornerShape(20.dp))
                .padding(20.dp),
            verticalArrangement = Arrangement.spacedBy(12.dp)
        ) {
            Text(
                "WebView not available",
                color = TextPrimary,
                fontSize = 18.sp,
                fontWeight = FontWeight.Bold
            )
            Text(
                "Nanami Browser could not find or does not have access to this device's Android System WebView.",
                color = Color(0xFFD5D9E6),
                fontSize = 13.sp,
                lineHeight = 19.sp
            )
            Text(
                "Install Android System WebView from the Google Play Store, or download Nanami Browser (with Engine), which includes a lightweight built-in engine.",
                color = TextMuted,
                fontSize = 12.sp,
                lineHeight = 18.sp
            )
            Box(
                modifier = Modifier
                    .fillMaxWidth()
                    .clip(RoundedCornerShape(12.dp))
                    .background(Color(0xFF182742))
                    .padding(12.dp)
            ) {
                Text(
                    "Recommended: Unless needed, use the built-in WebView version to keep the browser lighter and consume fewer resources.",
                    color = OneUiBlue,
                    fontSize = 12.sp,
                    lineHeight = 17.sp,
                    fontWeight = FontWeight.Medium
                )
            }
            DrawerTabChip("Install WebView (Google Play Store)", true, Modifier.fillMaxWidth()) {
                val openedMarket = runCatching {
                    ctx.startActivity(
                        Intent(Intent.ACTION_VIEW, Uri.parse("market://details?id=com.google.android.webview"))
                            .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                    )
                    true
                }.getOrDefault(false)
                if (!openedMarket) {
                    runCatching {
                        ctx.startActivity(
                            Intent(Intent.ACTION_VIEW, Uri.parse("https://play.google.com/store/apps/details?id=com.google.android.webview"))
                                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                        )
                    }
                }
            }
            DrawerTabChip("Download Nanami Browser (with Engine)", false, Modifier.fillMaxWidth()) {
                runCatching {
                    ctx.startActivity(
                        Intent(Intent.ACTION_VIEW, Uri.parse("https://github.com/JmDemisana/nanami-browser/releases"))
                            .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                    )
                }
            }
            DrawerTabChip("Retry check", false, Modifier.fillMaxWidth(), onClick = onRetry)
        }
    }
}

@Composable
private fun AndroidLocalPdfViewer(
    uriString: String,
    title: String,
    showMenuBtn: Boolean,
    onOpenRail: () -> Unit,
    onClose: () -> Unit
) {
    val ctx = LocalContext.current
    val cfg = LocalConfiguration.current
    val density = ctx.resources.displayMetrics.density.coerceAtLeast(1f)
    val baseWidthPx = ((cfg.screenWidthDp * density) * 1.15f).toInt().coerceIn(720, 1440)
    var zoomStep by remember(uriString) { mutableIntStateOf(0) } // 0=1x, 1=1.5x, 2=2x
    val targetWidthPx = when (zoomStep) {
        1 -> (baseWidthPx * 1.35f).toInt().coerceAtMost(1800)
        2 -> (baseWidthPx * 1.7f).toInt().coerceAtMost(2160)
        else -> baseWidthPx
    }

    val renderLock = remember(uriString) { Any() }
    val pageCache = remember(uriString) { LruCache<Int, Bitmap>(5) }
    var pfd by remember(uriString) { mutableStateOf<ParcelFileDescriptor?>(null) }
    var renderer by remember(uriString) { mutableStateOf<PdfRenderer?>(null) }
    val rendererClosed = remember(uriString) { AtomicBoolean(false) }
    var pageCount by remember(uriString) { mutableIntStateOf(0) }
    var loadError by remember(uriString) { mutableStateOf<String?>(null) }

    LaunchedEffect(uriString) {
        rendererClosed.set(false)
        pageCache.evictAll()
        val opened = withContext(Dispatchers.IO) {
            var openedPfd: ParcelFileDescriptor? = null
            var openedRenderer: PdfRenderer? = null
            try {
                val uri = Uri.parse(uriString)
                openedPfd = if (uriString.startsWith("file://", ignoreCase = true)) {
                    val path = uri.path ?: throw IOException("Missing file path")
                    ParcelFileDescriptor.open(File(path), ParcelFileDescriptor.MODE_READ_ONLY)
                } else {
                    ctx.contentResolver.openFileDescriptor(uri, "r")
                }
                if (openedPfd == null) {
                    Triple(null, null, "Could not open this PDF file.")
                } else {
                    openedRenderer = PdfRenderer(openedPfd)
                    val err = if (openedRenderer.pageCount == 0) "This PDF has no pages." else null
                    Triple(openedPfd, openedRenderer, err)
                }
            } catch (e: Throwable) {
                runCatching { openedRenderer?.close() }
                runCatching { openedPfd?.close() }
                Triple(null, null, e.message?.takeIf { it.isNotBlank() } ?: "Could not render this PDF file.")
            }
        }
        if (rendererClosed.get()) {
            withContext(Dispatchers.IO) {
                runCatching { opened.second?.close() }
                runCatching { opened.first?.close() }
            }
            return@LaunchedEffect
        }
        pfd = opened.first
        renderer = opened.second
        pageCount = opened.second?.pageCount ?: 0
        loadError = opened.third
    }

    DisposableEffect(uriString) {
        onDispose {
            rendererClosed.set(true)
            val rToClose = renderer
            val pToClose = pfd
            renderer = null
            pfd = null
            pageCache.evictAll()
            Thread {
                synchronized(renderLock) {
                    runCatching { rToClose?.close() }
                    runCatching { pToClose?.close() }
                }
            }.start()
        }
    }

    Column(
        modifier = Modifier
            .fillMaxSize()
            .background(Color(0xFF101218))
    ) {
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .background(Color(0xFF161820))
                .padding(horizontal = 12.dp, vertical = 10.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(8.dp)
        ) {
            if (showMenuBtn) {
                Box(
                    modifier = Modifier
                        .size(32.dp)
                        .clip(RoundedCornerShape(8.dp))
                        .background(Color(0xFF232734))
                        .clickable(onClick = onOpenRail),
                    contentAlignment = Alignment.Center
                ) {
                    Icon(Icons.Rounded.Public, "Menu", tint = OneUiBlue, modifier = Modifier.size(18.dp))
                }
            }
            Column(modifier = Modifier.weight(1f)) {
                Text(title, color = TextPrimary, fontSize = 13.sp, fontWeight = FontWeight.SemiBold, maxLines = 1, overflow = TextOverflow.Ellipsis)
                if (pageCount > 0) {
                    Text(
                        if (pageCount == 1) "PDF • 1 page" else "PDF • $pageCount pages",
                        color = TextMuted,
                        fontSize = 11.sp
                    )
                }
            }
            if (pageCount > 0) {
                Box(
                    modifier = Modifier
                        .height(32.dp)
                        .clip(RoundedCornerShape(8.dp))
                        .background(Color(0xFF232734))
                        .clickable {
                            zoomStep = (zoomStep + 1) % 3
                            pageCache.evictAll()
                        }
                        .padding(horizontal = 9.dp),
                    contentAlignment = Alignment.Center
                ) {
                    Text(
                        when (zoomStep) {
                            1 -> "1.5x"
                            2 -> "2x"
                            else -> "1x"
                        },
                        color = OneUiBlue,
                        fontSize = 11.sp,
                        fontWeight = FontWeight.SemiBold
                    )
                }
            }
            Box(
                modifier = Modifier
                    .size(32.dp)
                    .clip(RoundedCornerShape(8.dp))
                    .background(Color(0xFF232734))
                    .clickable(onClick = onClose),
                contentAlignment = Alignment.Center
            ) {
                Icon(Icons.Rounded.Close, "Close PDF", tint = TextMuted, modifier = Modifier.size(17.dp))
            }
        }

        val err = loadError
        val activeRenderer = renderer
        if (err != null || activeRenderer == null) {
            Box(modifier = Modifier.fillMaxSize().padding(24.dp), contentAlignment = Alignment.Center) {
                Column(horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.spacedBy(12.dp)) {
                    Text(err ?: "Loading PDF...", color = TextMuted, fontSize = 13.sp, textAlign = TextAlign.Center)
                    if (err != null) {
                        DrawerTabChip("Open with another app", true, Modifier) {
                            runCatching {
                                val openIntent = Intent(Intent.ACTION_VIEW).apply {
                                    setDataAndType(Uri.parse(uriString), "application/pdf")
                                    addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_ACTIVITY_NEW_TASK)
                                }
                                ctx.startActivity(Intent.createChooser(openIntent, "Open PDF"))
                            }
                        }
                    }
                }
            }
        } else {
            val hScroll = rememberScrollState()
            val zoomFactor = when (zoomStep) {
                1 -> 1.5f
                2 -> 2.0f
                else -> 1.0f
            }
            LazyColumn(
                modifier = Modifier.fillMaxSize(),
                contentPadding = PaddingValues(10.dp),
                verticalArrangement = Arrangement.spacedBy(10.dp)
            ) {
                items(pageCount) { pageIdx ->
                    var pageBitmap by remember(uriString, pageIdx, targetWidthPx) {
                        mutableStateOf(pageCache.get(pageIdx))
                    }
                    LaunchedEffect(uriString, pageIdx, activeRenderer, targetWidthPx) {
                        val cached = pageCache.get(pageIdx)
                        if (cached != null) {
                            pageBitmap = cached
                            return@LaunchedEffect
                        }
                        val bmp = withContext(Dispatchers.IO) {
                            if (!currentCoroutineContext().isActive || rendererClosed.get()) return@withContext null
                            synchronized(renderLock) {
                                if (rendererClosed.get()) return@synchronized null
                                runCatching {
                                    activeRenderer.openPage(pageIdx).use { page ->
                                        val w = targetWidthPx
                                        val h = ((page.height.toFloat() / page.width.coerceAtLeast(1).toFloat()) * w)
                                            .toInt()
                                            .coerceIn(100, 3200)
                                        val b = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888)
                                        b.eraseColor(android.graphics.Color.WHITE)
                                        page.render(b, null, null, PdfRenderer.Page.RENDER_MODE_FOR_DISPLAY)
                                        b
                                    }
                                }.getOrNull()
                            }
                        }
                        if (bmp != null && !rendererClosed.get()) {
                            pageCache.put(pageIdx, bmp)
                            pageBitmap = bmp
                        }
                    }
                    val cardModifier = if (zoomFactor > 1f) {
                        Modifier
                            .fillMaxWidth()
                            .horizontalScroll(hScroll)
                            .width((cfg.screenWidthDp * zoomFactor).dp)
                    } else {
                        Modifier.fillMaxWidth()
                    }
                    Box(
                        modifier = cardModifier
                            .clip(RoundedCornerShape(8.dp))
                            .background(Color.White),
                        contentAlignment = Alignment.Center
                    ) {
                        val bmp = pageBitmap
                        if (bmp != null) {
                            val imgBmp = remember(bmp) { bmp.asImageBitmap() }
                            Image(
                                bitmap = imgBmp,
                                contentDescription = "Page ${pageIdx + 1}",
                                contentScale = ContentScale.FillWidth,
                                modifier = Modifier.fillMaxWidth()
                            )
                        } else {
                            Box(
                                modifier = Modifier.fillMaxWidth().height(360.dp),
                                contentAlignment = Alignment.Center
                            ) {
                                CircularProgressIndicator(color = OneUiBlue, modifier = Modifier.size(24.dp), strokeWidth = 2.dp)
                            }
                        }
                    }
                }
            }
        }
    }
}

@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun DownloadCardIconBtn(
    icon: ImageVector,
    description: String,
    modifier: Modifier = Modifier,
    accent: Boolean = false,
    danger: Boolean = false,
    onLongClick: (() -> Unit)? = null,
    onClick: () -> Unit
) {
    val bg = when {
        accent -> AccentPill
        danger -> Color(0x22FF6B6B)
        else -> Color(0xFF232734)
    }
    val tint = when {
        accent -> AccentFg
        danger -> Color(0xFFFF6B6B)
        else -> Color(0xFFD5D9E4)
    }
    Box(
        modifier = modifier
            .height(34.dp)
            .clip(RoundedCornerShape(10.dp))
            .background(bg)
            .combinedClickable(onClick = onClick, onLongClick = onLongClick),
        contentAlignment = Alignment.Center
    ) {
        Icon(icon, description, tint = tint, modifier = Modifier.size(18.dp))
    }
}

@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun AndroidDownloadCard(
    item: AndroidDownloadSnapshot,
    isRecapturing: Boolean = false,
    onRecapture: () -> Unit = {},
    onPause: () -> Unit,
    onResume: () -> Unit,
    onCancel: () -> Unit,
    onRetry: () -> Unit,
    onOpen: () -> Unit,
    onCopyPath: () -> Unit,
    onDeleteFile: (permanent: Boolean) -> Unit,
    onRemove: () -> Unit
) {
    val isActive = item.status == AndroidDownloadStatus.Connecting || item.status == AndroidDownloadStatus.Downloading
    val isApk = item.filename.endsWith(".apk", ignoreCase = true)
    val subColor = when {
        isRecapturing -> OneUiBlue
        item.status == AndroidDownloadStatus.Connecting || item.status == AndroidDownloadStatus.Downloading -> OneUiBlue
        item.status == AndroidDownloadStatus.Completed && item.fileMissing -> Color(0xFFF5B841)
        item.status == AndroidDownloadStatus.Completed -> Color(0xFF3ECF8E)
        item.status == AndroidDownloadStatus.Failed -> Color(0xFFFF6B6B)
        else -> TextMuted
    }
    val subText = when {
        isRecapturing -> "Waiting for link • tap link icon to cancel"
        item.status == AndroidDownloadStatus.Connecting -> item.statusDetail.ifBlank { "Connecting..." }
        item.status == AndroidDownloadStatus.Downloading -> {
            val isPhaseMsg = item.statusDetail.isNotBlank() &&
                (item.isYouTube || item.downloadedBytes <= 0L || item.statusDetail.contains("..."))
            if (isPhaseMsg) {
                item.statusDetail
            } else {
                buildString {
                    append(formatBytesMobile(item.downloadedBytes))
                    if (item.totalBytes > 0) append(" / ${formatBytesMobile(item.totalBytes)}")
                    val sp = formatSpeedMobile(item.speedBytesPerSec)
                    if (sp.isNotEmpty()) append("  •  $sp")
                    val parts = if (item.activeConnections > 0) item.activeConnections else item.segments.size
                    if (parts > 1) {
                        append("  •  $parts parts")
                    } else if (item.statusDetail.isNotBlank()) {
                        append("  •  ${item.statusDetail}")
                    }
                }
            }
        }
        item.status == AndroidDownloadStatus.Paused -> "Paused  •  ${formatBytesMobile(item.downloadedBytes)}" +
            if (item.totalBytes > 0) " / ${formatBytesMobile(item.totalBytes)}" else ""
        item.status == AndroidDownloadStatus.Completed && item.fileMissing ->
            "File deleted  •  ${formatBytesMobile(if (item.totalBytes > 0) item.totalBytes else item.downloadedBytes)}"
        item.status == AndroidDownloadStatus.Completed && item.isSeeding -> buildString {
            append("Seeding  •  ${formatBytesMobile(if (item.totalBytes > 0) item.totalBytes else item.downloadedBytes)}")
            val upSp = formatSpeedMobile(item.uploadSpeedBytesPerSec)
            if (upSp.isNotEmpty()) append("  •  ↑$upSp")
            if (item.peerCount > 0) append("  •  ${item.peerCount}p")
        }
        item.status == AndroidDownloadStatus.Completed ->
            "Completed  •  ${formatBytesMobile(if (item.totalBytes > 0) item.totalBytes else item.downloadedBytes)}" +
                if (item.isTorrent) "  •  Torrent" else ""
        item.status == AndroidDownloadStatus.Failed -> item.errorMessage.ifBlank { "Download failed" }
        else -> "Canceled"
    }

    val showCopy = item.displayPath.isNotBlank()
    val showRecapture = !item.isTorrent && !item.isYouTube &&
        (item.status != AndroidDownloadStatus.Completed || item.fileMissing)

    Column(
        modifier = Modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(16.dp))
            .background(if (isActive) MasterOnBg else CardBg)
            .padding(12.dp),
        verticalArrangement = Arrangement.spacedBy(8.dp)
    ) {
        Column(modifier = Modifier.fillMaxWidth(), verticalArrangement = Arrangement.spacedBy(2.dp)) {
            Text(
                item.filename,
                color = if (item.fileMissing) TextMuted else TextPrimary,
                fontSize = 13.sp,
                fontWeight = FontWeight.SemiBold,
                maxLines = 2,
                overflow = TextOverflow.Ellipsis
            )
            Text(subText, color = subColor, fontSize = 11.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
        }

        if (isActive || item.status == AndroidDownloadStatus.Paused) {
            val fillCol = if (item.status == AndroidDownloadStatus.Paused) TextMuted else OneUiBlue
            if (item.segments.size > 1 && item.totalBytes > 0L) {
                Canvas(
                    modifier = Modifier
                        .fillMaxWidth()
                        .height(7.dp)
                        .clip(RoundedCornerShape(4.dp))
                ) {
                    val corner = CornerRadius(size.height / 2f, size.height / 2f)
                    drawRoundRect(color = Color(0xFF2A2F3D), cornerRadius = corner)
                    val tot = item.totalBytes.toFloat()
                    item.segments.forEach { seg ->
                        if (seg.downloaded > 0L) {
                            val endByte = (seg.start + seg.downloaded).let { eb ->
                                if (seg.end >= seg.start && eb > seg.end + 1L) seg.end + 1L else eb
                            }
                            val x1 = ((seg.start.toFloat() / tot) * size.width).coerceIn(0f, size.width - 1f)
                            val x2 = ((endByte.toFloat() / tot) * size.width).coerceIn(x1 + 1.5f, size.width)
                            drawRoundRect(
                                color = fillCol,
                                topLeft = Offset(x1, 0f),
                                size = Size((x2 - x1).coerceAtLeast(1.5f), size.height),
                                cornerRadius = CornerRadius(size.height / 3f, size.height / 3f)
                            )
                        }
                    }
                }
            } else if (item.totalBytes <= 0L && item.downloadedBytes > 0L && item.status == AndroidDownloadStatus.Downloading) {
                LinearProgressIndicator(
                    modifier = Modifier
                        .fillMaxWidth()
                        .height(7.dp)
                        .clip(RoundedCornerShape(4.dp)),
                    color = OneUiBlue,
                    trackColor = Color(0xFF2A2F3D)
                )
            } else {
                val frac = if (item.totalBytes > 0) (item.downloadedBytes.toFloat() / item.totalBytes.toFloat()).coerceIn(0f, 1f) else 0f
                Box(modifier = Modifier.fillMaxWidth().height(7.dp).clip(RoundedCornerShape(4.dp)).background(Color(0xFF2A2F3D))) {
                    if (frac > 0.01f) {
                        Box(
                            modifier = Modifier
                                .fillMaxWidth(frac)
                                .fillMaxHeight()
                                .background(fillCol)
                        )
                    }
                }
            }
        }

        Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            when (item.status) {
                AndroidDownloadStatus.Connecting, AndroidDownloadStatus.Downloading -> {
                    if (!item.isYouTube) {
                        DownloadCardIconBtn(Icons.Rounded.Pause, "Pause", Modifier.weight(1f), accent = true, onClick = onPause)
                    }
                    if (showRecapture) {
                        DownloadCardIconBtn(
                            if (isRecapturing) Icons.Rounded.LinkOff else Icons.Rounded.Link,
                            if (isRecapturing) "Cancel recapture" else "Recapture link",
                            Modifier.weight(1f),
                            accent = isRecapturing,
                            onClick = onRecapture
                        )
                    }
                    if (showCopy) {
                        DownloadCardIconBtn(Icons.Rounded.ContentCopy, "Copy path", Modifier.weight(1f), onClick = onCopyPath)
                    }
                    DownloadCardIconBtn(Icons.Rounded.Close, "Cancel", Modifier.weight(1f), danger = true, onClick = onCancel)
                }
                AndroidDownloadStatus.Paused -> {
                    DownloadCardIconBtn(Icons.Rounded.PlayArrow, "Resume", Modifier.weight(1f), accent = true, onClick = onResume)
                    if (showRecapture) {
                        DownloadCardIconBtn(
                            if (isRecapturing) Icons.Rounded.LinkOff else Icons.Rounded.Link,
                            if (isRecapturing) "Cancel recapture" else "Recapture link",
                            Modifier.weight(1f),
                            accent = isRecapturing,
                            onClick = onRecapture
                        )
                    }
                    if (showCopy) {
                        DownloadCardIconBtn(Icons.Rounded.ContentCopy, "Copy path", Modifier.weight(1f), onClick = onCopyPath)
                    }
                    DownloadCardIconBtn(Icons.Rounded.Close, "Cancel", Modifier.weight(1f), danger = true, onClick = onCancel)
                }
                AndroidDownloadStatus.Completed -> {
                    if (item.fileMissing) {
                        DownloadCardIconBtn(Icons.Rounded.Refresh, "Re-download", Modifier.weight(1f), accent = true, onClick = onRetry)
                        if (showRecapture) {
                            DownloadCardIconBtn(
                                if (isRecapturing) Icons.Rounded.LinkOff else Icons.Rounded.Link,
                                if (isRecapturing) "Cancel recapture" else "Recapture link",
                                Modifier.weight(1f),
                                accent = isRecapturing,
                                onClick = onRecapture
                            )
                        }
                        DownloadCardIconBtn(Icons.Rounded.Close, "Remove", Modifier.weight(1f), onClick = onRemove)
                    } else {
                        DownloadCardIconBtn(
                            if (isApk) Icons.Rounded.InstallMobile else Icons.AutoMirrored.Rounded.OpenInNew,
                            if (isApk) "Install" else "Open",
                            Modifier.weight(1f),
                            accent = true,
                            onClick = onOpen
                        )
                        if (item.isSeeding) {
                            DownloadCardIconBtn(Icons.Rounded.Stop, "Stop seeding", Modifier.weight(1f), onClick = onPause)
                        }
                        if (showCopy) {
                            DownloadCardIconBtn(Icons.Rounded.ContentCopy, "Copy path", Modifier.weight(1f), onClick = onCopyPath)
                        }
                        DownloadCardIconBtn(
                            Icons.Rounded.DeleteOutline,
                            "Delete file",
                            Modifier.weight(1f),
                            danger = true,
                            onLongClick = { onDeleteFile(true) },
                            onClick = { onDeleteFile(false) }
                        )
                        if (!item.isSeeding) {
                            DownloadCardIconBtn(Icons.Rounded.Close, "Remove", Modifier.weight(1f), onClick = onRemove)
                        }
                    }
                }
                AndroidDownloadStatus.Failed, AndroidDownloadStatus.Canceled -> {
                    DownloadCardIconBtn(Icons.Rounded.Refresh, "Retry", Modifier.weight(1f), accent = true, onClick = onRetry)
                    if (showRecapture) {
                        DownloadCardIconBtn(
                            if (isRecapturing) Icons.Rounded.LinkOff else Icons.Rounded.Link,
                            if (isRecapturing) "Cancel recapture" else "Recapture link",
                            Modifier.weight(1f),
                            accent = isRecapturing,
                            onClick = onRecapture
                        )
                    }
                    DownloadCardIconBtn(Icons.Rounded.Close, "Remove", Modifier.weight(1f), onClick = onRemove)
                }
            }
        }
    }
}

@Composable
private fun AutofillModeOptionRow(
    selected: Boolean,
    title: String,
    subtitle: String?,
    onClick: () -> Unit
) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(12.dp))
            .background(if (selected) MasterOnBg else CardBg)
            .clickable { onClick() }
            .padding(horizontal = 12.dp, vertical = 9.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        Box(
            modifier = Modifier
                .size(16.dp)
                .clip(RoundedCornerShape(50))
                .border(2.dp, if (selected) OneUiBlue else Color(0xFF4A4E5C), RoundedCornerShape(50)),
            contentAlignment = Alignment.Center
        ) {
            if (selected) {
                Box(
                    modifier = Modifier
                        .size(8.dp)
                        .clip(RoundedCornerShape(50))
                        .background(OneUiBlue)
                )
            }
        }
        Spacer(Modifier.width(10.dp))
        Column(modifier = Modifier.weight(1f)) {
            Text(
                text = title,
                color = if (selected) OneUiBlue else TextPrimary,
                fontSize = 12.5.sp,
                fontWeight = FontWeight.SemiBold,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis
            )
            if (!subtitle.isNullOrBlank()) {
                Text(
                    text = subtitle,
                    color = TextMuted,
                    fontSize = 10.5.sp,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis
                )
            }
        }
    }
}

@Composable
private fun SpotlightOverlay(
    initialUrl: String,
    historyEntries: List<Pair<String, String>>,
    searchEngines: List<SearchEngineItem>,
    useGoogleSuggestions: Boolean,
    onDismiss: () -> Unit,
    onSubmit: (String, Boolean) -> Unit,
    onCopyLink: (String) -> Unit
) {
    val initialDisplayText = remember(initialUrl, searchEngines) {
        val sq = extractSearchQueryFromUrlMobile(initialUrl, searchEngines)
        sq.ifBlank { initialUrl }
    }
    var field by remember(initialDisplayText) {
        mutableStateOf(TextFieldValue(text = initialDisplayText, selection = TextRange(0, initialDisplayText.length)))
    }
    val focusRequester = remember { FocusRequester() }
    val rawPreview: ResolvedNavigation? = remember(field.text) {
        if (field.text.isBlank()) null else NanamiCore.resolveInput(field.text)
    }
    val autoDomain = remember(field.text, historyEntries, rawPreview) {
        if (rawPreview?.kind == "search") findBestDomainAutocompleteMobile(field.text, historyEntries) else ""
    }
    val effectiveSubmitText = if (autoDomain.isNotEmpty()) "https://$autoDomain" else field.text
    val previewLabel = when {
        autoDomain.isNotEmpty() -> "Open $autoDomain"
        rawPreview != null -> rawPreview.label
        else -> "Enter address or search"
    }
    val previewKind = if (autoDomain.isNotEmpty()) "url" else rawPreview?.kind

    val localSuggestions = remember(field.text, historyEntries, autoDomain) {
        val q = field.text.trim().lowercase()
        if (q.isEmpty() || q.startsWith(":") || q.startsWith("!")) emptyList()
        else buildList {
            if (autoDomain.isNotEmpty()) {
                add(MobileSuggestion("Search \"${field.text.trim()}\"", field.text.trim(), false))
            }
            historyEntries
                .filter { (t, u) -> t.lowercase().contains(q) || u.lowercase().contains(q) }
                .filterNot { (_, u) -> autoDomain.isNotEmpty() && (u.equals("https://$autoDomain", true) || u.equals("https://$autoDomain/", true)) }
                .take(3)
                .forEach { (t, u) -> add(MobileSuggestion(t.ifBlank { u }, u, true)) }
        }
    }
    var webSuggestions by remember { mutableStateOf<List<MobileSuggestion>>(emptyList()) }

    LaunchedEffect(field.text, useGoogleSuggestions) {
        val q = field.text.trim()
        if (q.length < 2 || q.startsWith(":") || q.startsWith("!")) {
            webSuggestions = emptyList()
            return@LaunchedEffect
        }
        delay(140)
        webSuggestions = fetchSearchSuggestionsMobile(q, useGoogleSuggestions, 4)
    }

    val mergedSuggestions = remember(localSuggestions, webSuggestions) {
        (localSuggestions + webSuggestions).take(6)
    }

    LaunchedEffect(Unit) {
        delay(40)
        focusRequester.requestFocus()
    }

    Box(
        modifier = Modifier
            .fillMaxSize()
            .background(Color.Black.copy(alpha = 0.65f))
            .clickable(interactionSource = remember { MutableInteractionSource() }, indication = null, onClick = onDismiss)
            .padding(horizontal = 18.dp, vertical = 28.dp),
        contentAlignment = Alignment.TopCenter
    ) {
        Column(
            modifier = Modifier
                .widthIn(max = 560.dp)
                .fillMaxWidth()
                .clip(RoundedCornerShape(14.dp))
                .background(CardBg)
                .border(1.dp, OneUiBlue.copy(alpha = 0.65f), RoundedCornerShape(14.dp))
                .verticalScroll(rememberScrollState())
                .clickable(interactionSource = remember { MutableInteractionSource() }, indication = null, onClick = {})
        ) {
            Row(
                modifier = Modifier.fillMaxWidth().padding(horizontal = 14.dp, vertical = 12.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                Icon(Icons.Rounded.Public, null, tint = OneUiBlue, modifier = Modifier.size(19.dp))
                Spacer(Modifier.width(10.dp))
                Box(modifier = Modifier.weight(1f)) {
                    if (field.text.isEmpty()) {
                        Text("Search or enter address", color = TextMuted, fontSize = 15.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
                    }
                    BasicTextField(
                        value = field,
                        onValueChange = { field = it },
                        singleLine = true,
                        cursorBrush = SolidColor(OneUiBlue),
                        textStyle = LocalTextStyle.current.copy(color = TextPrimary, fontSize = 15.sp),
                        keyboardOptions = KeyboardOptions(imeAction = ImeAction.Go),
                        keyboardActions = KeyboardActions(onGo = { onSubmit(effectiveSubmitText, false) }),
                        modifier = Modifier.fillMaxWidth().focusRequester(focusRequester)
                    )
                }
                if (field.text.isNotEmpty()) {
                    Icon(Icons.Rounded.Close, "Clear", tint = TextMuted, modifier = Modifier.size(18.dp).clickable { field = TextFieldValue("") })
                }
            }

            Box(modifier = Modifier.fillMaxWidth().height(1.dp).background(CardBorder))

            Row(
                modifier = Modifier.fillMaxWidth().padding(horizontal = 12.dp, vertical = 9.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                val badge = when (previewKind) {
                    "url" -> "GO"
                    "bang" -> "BANG"
                    "command" -> "CMD"
                    else -> "SEARCH"
                }
                Box(modifier = Modifier.clip(RoundedCornerShape(6.dp)).background(AccentPill).padding(horizontal = 8.dp, vertical = 3.dp)) {
                    Text(badge, color = AccentFg, fontSize = 10.sp, fontWeight = FontWeight.Bold)
                }
                Spacer(Modifier.width(10.dp))
                Text(previewLabel, color = Color(0xFFD5D9E6), fontSize = 12.sp, maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f))
                Spacer(Modifier.width(8.dp))
                if (initialUrl.startsWith("http://") || initialUrl.startsWith("https://")) {
                    Row(
                        modifier = Modifier
                            .clip(RoundedCornerShape(7.dp))
                            .background(Color.White.copy(alpha = 0.06f))
                            .clickable { onCopyLink(initialUrl) }
                            .padding(horizontal = 8.dp, vertical = 5.dp),
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        Icon(Icons.Rounded.ContentCopy, "Copy link", tint = AccentFg, modifier = Modifier.size(13.dp))
                        Spacer(Modifier.width(4.dp))
                        Text("Copy link", color = TextPrimary, fontSize = 11.sp, fontWeight = FontWeight.Medium)
                    }
                    Spacer(Modifier.width(6.dp))
                }
                Row(
                    modifier = Modifier.clip(RoundedCornerShape(7.dp)).background(Color.White.copy(alpha = 0.06f)).clickable { onSubmit(effectiveSubmitText, true) }.padding(horizontal = 8.dp, vertical = 5.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Icon(Icons.AutoMirrored.Rounded.OpenInNew, "New Window", tint = TextPrimary, modifier = Modifier.size(13.dp))
                    Spacer(Modifier.width(4.dp))
                    Text("New Win", color = TextPrimary, fontSize = 11.sp, fontWeight = FontWeight.Medium)
                }
            }

            if (mergedSuggestions.isNotEmpty()) {
                Box(modifier = Modifier.fillMaxWidth().height(1.dp).background(CardBorder))
                Column(modifier = Modifier.fillMaxWidth().padding(vertical = 4.dp)) {
                    mergedSuggestions.forEach { sug ->
                        Row(
                            modifier = Modifier
                                .fillMaxWidth()
                                .clickable { onSubmit(sug.value, false) }
                                .padding(horizontal = 14.dp, vertical = 9.dp),
                            verticalAlignment = Alignment.CenterVertically
                        ) {
                            Icon(
                                imageVector = if (sug.isSite) Icons.Rounded.Public else Icons.Rounded.Search,
                                contentDescription = null,
                                tint = if (sug.isSite) AccentFg else TextMuted,
                                modifier = Modifier.size(16.dp)
                            )
                            Spacer(Modifier.width(10.dp))
                            Column(modifier = Modifier.weight(1f)) {
                                Text(sug.title, color = TextPrimary, fontSize = 13.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
                                if (sug.isSite && sug.value != sug.title) {
                                    Text(sug.value, color = TextMuted, fontSize = 11.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
