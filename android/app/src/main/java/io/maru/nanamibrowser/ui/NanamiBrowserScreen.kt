package io.maru.nanamibrowser.ui

import android.annotation.SuppressLint
import android.graphics.Bitmap
import android.os.Build
import android.os.Message
import android.webkit.CookieManager
import android.webkit.WebChromeClient
import android.webkit.WebResourceRequest
import android.webkit.WebResourceResponse
import android.webkit.WebSettings
import android.webkit.WebView
import android.webkit.WebViewClient
import androidx.activity.compose.BackHandler
import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.scaleIn
import androidx.compose.animation.scaleOut
import androidx.compose.animation.slideInHorizontally
import androidx.compose.animation.slideOutHorizontally
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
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
import androidx.compose.material.icons.rounded.History
import androidx.compose.material.icons.rounded.Key
import androidx.compose.material.icons.rounded.Person
import androidx.compose.material.icons.rounded.PowerSettingsNew
import androidx.compose.material.icons.rounded.Public
import androidx.compose.material.icons.rounded.Refresh
import androidx.compose.material.icons.rounded.Settings
import androidx.compose.material.icons.rounded.Shield
import androidx.compose.material3.Icon
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.TextRange
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.TextFieldValue
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import io.maru.nanamibrowser.R
import io.maru.nanamibrowser.core.LanPeer
import io.maru.nanamibrowser.core.NanamiCore
import io.maru.nanamibrowser.core.ResolvedNavigation
import kotlinx.coroutines.delay
import java.io.ByteArrayInputStream

private val RailBg = Color(0xFF141519)
private val RailDivider = Color(0xFF23252D)
private val CardBg = Color(0xFF16171C)
private val CardBorder = Color(0xFF252833)
private val Accent = Color(0xFF2A7FFF)
private val AccentPill = Color(0xFF1D2D47)
private val AccentFg = Color(0xFF4D9AFF)
private val TextPrimary = Color(0xFFF3F4F8)
private val TextMuted = Color(0xFF888FA3)

private data class BrowserUaPreset(val name: String, val ua: String)

private val BROWSER_UA_PRESETS = listOf(
    BrowserUaPreset("Nanami Browser", "Mozilla/5.0 (Linux; Android 15; SM-A556E) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/136.0.0.0 Mobile Safari/537.36 NanamiBrowser/0.2"),
    BrowserUaPreset("Google Chrome", "Mozilla/5.0 (Linux; Android 15; SM-A556E) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/136.0.0.0 Mobile Safari/537.36"),
    BrowserUaPreset("Safari", "Mozilla/5.0 (iPhone; CPU iPhone OS 18_0 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.0 Mobile/15E148 Safari/604.1"),
    BrowserUaPreset("Microsoft Edge", "Mozilla/5.0 (Linux; Android 15; SM-A556E) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/136.0.0.0 Mobile Safari/537.36 EdgA/136.0.0.0"),
    BrowserUaPreset("Mozilla Firefox", "Mozilla/5.0 (Android 15; Mobile; rv:138.0) Gecko/138.0 Firefox/138.0"),
    BrowserUaPreset("Samsung Browser", "Mozilla/5.0 (Linux; Android 15; SM-A556E) AppleWebKit/537.36 (KHTML, like Gecko) SamsungBrowser/27.0 Chrome/130.0.0.0 Mobile Safari/537.36")
)

private enum class ActiveDrawer { None, Shield, History, Settings }

private const val START_PAGE_HTML = """<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8" />
<meta name="viewport" content="width=device-width, initial-scale=1" />
<title>Nanami Browser</title>
<style>
  html, body {
    margin: 0; height: 100%; background: #000000; color: #ffffff;
    font-family: system-ui, -apple-system, sans-serif;
    display: flex; align-items: center; justify-content: center;
    padding: 0 24px; text-align: center; user-select: none;
  }
  p { margin: 0; font-size: 15px; color: #ffffff; opacity: 0.92; }
</style>
</head>
<body><p>Open a site by clicking on the address button</p></body>
</html>"""

@SuppressLint("SetJavaScriptEnabled")
@Composable
fun NanamiBrowserScreen(
    initialUrl: String?,
    onOpenNewWindow: (String?) -> Unit,
    onOpenDefaultSettings: () -> Unit,
    onTitleChanged: (String) -> Unit
) {
    var webViewRef by remember { mutableStateOf<WebView?>(null) }
    var currentUrl by remember { mutableStateOf(initialUrl.orEmpty()) }
    var isStartPage by remember { mutableStateOf(initialUrl.isNullOrBlank()) }
    var isLoading by remember { mutableStateOf(false) }
    var canGoBack by remember { mutableStateOf(false) }
    var canGoForward by remember { mutableStateOf(false) }

    var railExpanded by remember { mutableStateOf(true) }
    var spotlightVisible by remember { mutableStateOf(false) }
    var activeDrawer by remember { mutableStateOf(ActiveDrawer.None) }
    var blockedOnPage by remember { mutableIntStateOf(0) }
    var uaPresetIdx by remember { mutableIntStateOf(0) }
    var lanSyncEnabled by remember { mutableStateOf(true) }
    val historyList = remember { mutableStateListOf<Pair<String, String>>() }

    LaunchedEffect(Unit) {
        NanamiCore.syncStart(Build.MODEL ?: "Android", "Android")
    }

    fun loadStartPage(wv: WebView?) {
        isStartPage = true
        currentUrl = ""
        blockedOnPage = 0
        onTitleChanged("Nanami Browser")
        wv?.loadDataWithBaseURL("about:blank", START_PAGE_HTML, "text/html", "UTF-8", null)
    }

    fun navigate(url: String) {
        isStartPage = false
        currentUrl = url
        blockedOnPage = 0
        webViewRef?.loadUrl(url)
    }

    fun handleSubmit(rawInput: String, openInNewWindow: Boolean) {
        spotlightVisible = false
        val resolved = NanamiCore.resolveInput(rawInput)
        if (resolved.kind == "command") {
            when (resolved.url) {
                "nanami://command/default" -> { onOpenDefaultSettings(); return }
                "nanami://command/new" -> { onOpenNewWindow(null); return }
                "nanami://command/home" -> { loadStartPage(webViewRef); return }
                "nanami://command/reload" -> { webViewRef?.reload(); return }
            }
        }
        if (openInNewWindow) onOpenNewWindow(resolved.url) else navigate(resolved.url)
    }

    BackHandler(enabled = spotlightVisible || activeDrawer != ActiveDrawer.None || canGoBack) {
        when {
            spotlightVisible -> spotlightVisible = false
            activeDrawer != ActiveDrawer.None -> activeDrawer = ActiveDrawer.None
            webViewRef?.canGoBack() == true -> webViewRef?.goBack()
        }
    }

    Box(
        modifier = Modifier
            .fillMaxSize()
            .background(Color.Black)
            .systemBarsPadding()
    ) {
        Row(modifier = Modifier.fillMaxSize()) {
            AnimatedVisibility(
                visible = railExpanded,
                enter = slideInHorizontally { -it } + fadeIn(),
                exit = slideOutHorizontally { -it } + fadeOut()
            ) {
                Row {
                    NanamiNavigationRail(
                        canGoBack = canGoBack,
                        canGoForward = canGoForward,
                        isLoading = isLoading,
                        onToggleRail = { railExpanded = false },
                        onOpenSpotlight = {
                            activeDrawer = ActiveDrawer.None
                            spotlightVisible = true
                        },
                        onBack = { webViewRef?.goBack() },
                        onForward = { webViewRef?.goForward() },
                        onReloadOrStop = {
                            if (isLoading) webViewRef?.stopLoading()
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
            }

            Box(modifier = Modifier.weight(1f).fillMaxHeight().background(Color.Black)) {
                AndroidView(
                    modifier = Modifier.fillMaxSize(),
                    factory = { ctx ->
                        WebView(ctx).apply {
                            setBackgroundColor(android.graphics.Color.BLACK)
                            CookieManager.getInstance().setAcceptCookie(true)
                            CookieManager.getInstance().setAcceptThirdPartyCookies(this, true)

                            settings.apply {
                                javaScriptEnabled = true
                                domStorageEnabled = true
                                databaseEnabled = true
                                useWideViewPort = true
                                loadWithOverviewMode = true
                                builtInZoomControls = true
                                displayZoomControls = false
                                mediaPlaybackRequiresUserGesture = false
                                setSupportMultipleWindows(true)
                                mixedContentMode = WebSettings.MIXED_CONTENT_COMPATIBILITY_MODE
                                userAgentString = BROWSER_UA_PRESETS[uaPresetIdx].ua
                            }

                            webViewClient = object : WebViewClient() {
                                override fun shouldInterceptRequest(
                                    view: WebView?,
                                    request: WebResourceRequest?
                                ): WebResourceResponse? {
                                    val reqUrl = request?.url?.toString() ?: return null
                                    if (request.isForMainFrame) return null
                                    if (NanamiCore.adblockShouldBlock(reqUrl, currentUrl, 0)) {
                                        blockedOnPage += 1
                                        return WebResourceResponse("text/plain", "utf-8", ByteArrayInputStream(ByteArray(0)))
                                    }
                                    return null
                                }

                                override fun shouldOverrideUrlLoading(view: WebView?, request: WebResourceRequest?): Boolean {
                                    val uri = request?.url ?: return false
                                    val scheme = uri.scheme?.lowercase().orEmpty()
                                    if (scheme == "http" || scheme == "https" || scheme == "about" || scheme == "data" || scheme == "blob") {
                                        return false
                                    }
                                    runCatching {
                                        ctx.startActivity(android.content.Intent(android.content.Intent.ACTION_VIEW, uri))
                                    }
                                    return true
                                }

                                override fun onPageStarted(view: WebView?, url: String?, favicon: Bitmap?) {
                                    isLoading = true
                                    blockedOnPage = 0
                                    if (!url.isNullOrBlank() && url != "about:blank" && !url.startsWith("data:")) {
                                        currentUrl = url
                                        isStartPage = false
                                    }
                                    canGoBack = view?.canGoBack() == true
                                    canGoForward = view?.canGoForward() == true
                                }

                                override fun onPageFinished(view: WebView?, url: String?) {
                                    isLoading = false
                                    canGoBack = view?.canGoBack() == true
                                    canGoForward = view?.canGoForward() == true
                                    if (!isStartPage && !url.isNullOrBlank()) {
                                        val title = view?.title?.takeIf { it.isNotBlank() } ?: NanamiCore.formatHost(url)
                                        onTitleChanged(title)
                                        historyList.removeAll { it.second == url }
                                        historyList.add(0, title to url)
                                        if (historyList.size > 100) historyList.removeAt(historyList.lastIndex)
                                        NanamiCore.syncAnnounce(url, title)
                                    }
                                }
                            }

                            webChromeClient = object : WebChromeClient() {
                                override fun onProgressChanged(view: WebView?, newProgress: Int) {
                                    isLoading = newProgress in 1..99
                                }

                                override fun onReceivedTitle(view: WebView?, title: String?) {
                                    if (!isStartPage && !title.isNullOrBlank()) {
                                        onTitleChanged(title)
                                        NanamiCore.syncAnnounce(currentUrl, title)
                                    }
                                }

                                override fun onCreateWindow(view: WebView?, isDialog: Boolean, isUserGesture: Boolean, resultMsg: Message?): Boolean {
                                    val href = view?.hitTestResult?.extra
                                    if (!href.isNullOrBlank()) onOpenNewWindow(href)
                                    return false
                                }
                            }

                            webViewRef = this
                            if (!initialUrl.isNullOrBlank()) {
                                val resolved = NanamiCore.resolveInput(initialUrl)
                                isStartPage = false
                                currentUrl = resolved.url
                                loadUrl(resolved.url)
                            } else {
                                loadStartPage(this)
                            }
                        }
                    }
                )

                if (!railExpanded) {
                    Surface(
                        shape = RoundedCornerShape(topEnd = 10.dp, bottomEnd = 10.dp),
                        color = RailBg.copy(alpha = 0.90f),
                        modifier = Modifier
                            .align(Alignment.CenterStart)
                            .border(1.dp, RailDivider, RoundedCornerShape(topEnd = 10.dp, bottomEnd = 10.dp))
                            .clickable { railExpanded = true }
                    ) {
                        Box(modifier = Modifier.padding(horizontal = 6.dp, vertical = 10.dp)) {
                            Image(
                                painter = painterResource(id = R.drawable.ic_nanami_browser_logo),
                                contentDescription = "Show Sidebar",
                                contentScale = ContentScale.Fit,
                                modifier = Modifier.size(20.dp)
                            )
                        }
                    }
                }
            }
        }

        AnimatedVisibility(
            visible = spotlightVisible,
            enter = fadeIn() + scaleIn(initialScale = 0.96f),
            exit = fadeOut() + scaleOut(targetScale = 0.96f)
        ) {
            SpotlightOverlay(
                initialUrl = if (isStartPage) "" else currentUrl,
                onDismiss = { spotlightVisible = false },
                onSubmit = { input, newWin -> handleSubmit(input, newWin) }
            )
        }

        val railOffset = if (railExpanded) 47 else 0
        AnimatedVisibility(visible = activeDrawer == ActiveDrawer.Shield, enter = fadeIn(), exit = fadeOut()) {
            val host = if (isStartPage) "" else NanamiCore.formatHost(currentUrl)
            var paused by remember(host) { mutableStateOf(host.isNotEmpty() && NanamiCore.adblockIsSitePaused(host)) }
            SlideoutShell(railOffset, "Ad Blocking", onDismiss = { activeDrawer = ActiveDrawer.None }) {
                Column(
                    modifier = Modifier.fillMaxWidth().padding(16.dp),
                    horizontalAlignment = Alignment.CenterHorizontally
                ) {
                    Box(
                        modifier = Modifier
                            .size(84.dp)
                            .clip(CircleShape)
                            .background(if (paused) Color(0xFF262933) else AccentPill)
                            .clickable(enabled = host.isNotEmpty()) {
                                paused = !paused
                                NanamiCore.adblockSetSitePaused(host, paused)
                                webViewRef?.reload()
                            },
                        contentAlignment = Alignment.Center
                    ) {
                        Icon(
                            imageVector = Icons.Rounded.PowerSettingsNew,
                            contentDescription = "Toggle Shield",
                            tint = if (paused) TextMuted else AccentFg,
                            modifier = Modifier.size(38.dp)
                        )
                    }
                    Spacer(Modifier.height(10.dp))
                    Text(
                        text = if (host.isEmpty()) "Protection ready" else if (paused) "Paused on $host" else "Active on $host",
                        color = if (paused) TextMuted else TextPrimary,
                        fontSize = 13.sp
                    )
                    Spacer(Modifier.height(14.dp))
                    Text(
                        text = "$blockedOnPage blocked  |  ${NanamiCore.adblockRuleCount()} rules",
                        color = TextMuted,
                        fontSize = 12.sp
                    )
                }
            }
        }

        AnimatedVisibility(visible = activeDrawer == ActiveDrawer.History, enter = fadeIn(), exit = fadeOut()) {
            var tab by remember { mutableIntStateOf(0) }
            val peers: List<LanPeer> = remember(activeDrawer, tab) { NanamiCore.syncGetPeers() }
            SlideoutShell(railOffset, "History & Devices", onDismiss = { activeDrawer = ActiveDrawer.None }) {
                Column(modifier = Modifier.fillMaxSize().padding(12.dp)) {
                    Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                        DrawerTabChip("History", tab == 0, Modifier.weight(1f)) { tab = 0 }
                        DrawerTabChip("Devices (${peers.size})", tab == 1, Modifier.weight(1f)) { tab = 1 }
                    }
                    Spacer(Modifier.height(10.dp))
                    LazyColumn(modifier = Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                        if (tab == 0) {
                            items(historyList) { (t, u) ->
                                SettingsActionRow(Icons.Rounded.History, t, u) {
                                    activeDrawer = ActiveDrawer.None
                                    navigate(u)
                                }
                            }
                        } else {
                            items(peers) { peer ->
                                SettingsActionRow(Icons.Rounded.Public, peer.title, "${peer.deviceName} (${peer.platform})") {
                                    activeDrawer = ActiveDrawer.None
                                    navigate(peer.url)
                                }
                            }
                        }
                    }
                    Spacer(Modifier.height(8.dp))
                    DrawerTabChip(
                        if (tab == 0) "Clear History" else if (lanSyncEnabled) "Local Wi-Fi Sync: ON" else "Local Wi-Fi Sync: OFF",
                        tab == 1 && lanSyncEnabled,
                        Modifier.fillMaxWidth()
                    ) {
                        if (tab == 0) historyList.clear()
                        else {
                            lanSyncEnabled = !lanSyncEnabled
                            NanamiCore.syncSetEnabled(lanSyncEnabled)
                        }
                    }
                }
            }
        }

        AnimatedVisibility(visible = activeDrawer == ActiveDrawer.Settings, enter = fadeIn(), exit = fadeOut()) {
            SlideoutShell(railOffset, "Settings", onDismiss = { activeDrawer = ActiveDrawer.None }) {
                Column(modifier = Modifier.fillMaxSize().padding(14.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    SettingsActionRow(Icons.Rounded.Public, "Default Browser", "Set Nanami as your default app") {
                        activeDrawer = ActiveDrawer.None
                        onOpenDefaultSettings()
                    }
                    SettingsActionRow(
                        Icons.Rounded.Person,
                        "Broadcast Browser As",
                        "${BROWSER_UA_PRESETS[uaPresetIdx].name} (tap to switch)"
                    ) {
                        uaPresetIdx = (uaPresetIdx + 1) % BROWSER_UA_PRESETS.size
                        webViewRef?.settings?.userAgentString = BROWSER_UA_PRESETS[uaPresetIdx].ua
                        if (!isStartPage) webViewRef?.reload()
                    }
                    SettingsActionRow(Icons.Rounded.Add, "New Window", "Open another window in Recents") {
                        activeDrawer = ActiveDrawer.None
                        onOpenNewWindow(null)
                    }
                    Spacer(Modifier.weight(1f))
                    Text("Search: Bing  |  Nanami Browser v0.2", color = TextMuted, fontSize = 11.sp)
                }
            }
        }
    }
}

@Composable
private fun DrawerTabChip(label: String, active: Boolean, modifier: Modifier, onClick: () -> Unit) {
    Box(
        modifier = modifier
            .clip(RoundedCornerShape(8.dp))
            .background(if (active) AccentPill else Color(0xFF1B1D24))
            .clickable(onClick = onClick)
            .padding(vertical = 8.dp),
        contentAlignment = Alignment.Center
    ) {
        Text(label, color = if (active) AccentFg else TextPrimary, fontSize = 12.sp, fontWeight = FontWeight.SemiBold)
    }
}

@Composable
private fun SlideoutShell(railOffsetDp: Int, title: String, onDismiss: () -> Unit, content: @Composable () -> Unit) {
    Box(
        modifier = Modifier
            .fillMaxSize()
            .padding(start = railOffsetDp.dp)
            .background(Color.Black.copy(alpha = 0.55f))
            .clickable(interactionSource = remember { MutableInteractionSource() }, indication = null, onClick = onDismiss)
    ) {
        Column(
            modifier = Modifier
                .width(284.dp)
                .fillMaxHeight()
                .background(RailBg)
                .border(1.dp, RailDivider)
                .clickable(interactionSource = remember { MutableInteractionSource() }, indication = null, onClick = {})
        ) {
            Row(
                modifier = Modifier.fillMaxWidth().padding(horizontal = 16.dp, vertical = 14.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                Text(title, color = TextPrimary, fontSize = 16.sp, fontWeight = FontWeight.SemiBold, modifier = Modifier.weight(1f))
                Icon(Icons.Rounded.Close, "Close", tint = TextMuted, modifier = Modifier.size(20.dp).clickable(onClick = onDismiss))
            }
            Box(modifier = Modifier.fillMaxWidth().height(1.dp).background(RailDivider))
            content()
        }
    }
}

@Composable
private fun NanamiNavigationRail(
    canGoBack: Boolean,
    canGoForward: Boolean,
    isLoading: Boolean,
    onToggleRail: () -> Unit,
    onOpenSpotlight: () -> Unit,
    onBack: () -> Unit,
    onForward: () -> Unit,
    onReloadOrStop: () -> Unit,
    onToggleDrawer: (ActiveDrawer) -> Unit
) {
    Column(
        modifier = Modifier.width(46.dp).fillMaxHeight().background(RailBg).padding(vertical = 8.dp),
        horizontalAlignment = Alignment.CenterHorizontally
    ) {
        Box(
            modifier = Modifier.size(34.dp).clip(RoundedCornerShape(8.dp)).clickable(onClick = onToggleRail),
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
        RailIconButton(Icons.AutoMirrored.Rounded.ArrowBack, "Back", accent = false, enabled = canGoBack, onClick = onBack)
        Spacer(Modifier.height(4.dp))
        RailIconButton(Icons.AutoMirrored.Rounded.ArrowForward, "Forward", accent = false, enabled = canGoForward, onClick = onForward)
        Spacer(Modifier.height(4.dp))
        RailIconButton(
            if (isLoading) Icons.Rounded.Close else Icons.Rounded.Refresh,
            if (isLoading) "Stop" else "Reload",
            accent = isLoading,
            enabled = true,
            onClick = onReloadOrStop
        )

        Spacer(Modifier.weight(1f))

        RailIconButton(Icons.Rounded.Shield, "Ad Blocking", accent = true, enabled = true, onClick = { onToggleDrawer(ActiveDrawer.Shield) })
        Spacer(Modifier.height(4.dp))
        RailIconButton(Icons.Rounded.History, "History & Devices", accent = false, enabled = true, onClick = { onToggleDrawer(ActiveDrawer.History) })
        Spacer(Modifier.height(4.dp))
        RailIconButton(Icons.Rounded.Settings, "Settings", accent = false, enabled = true, onClick = { onToggleDrawer(ActiveDrawer.Settings) })
    }
}

@Composable
private fun SettingsActionRow(icon: ImageVector, title: String, subtitle: String, onClick: () -> Unit) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(10.dp))
            .background(Color(0xFF1B1D24))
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

@Composable
private fun RailIconButton(icon: ImageVector, description: String, accent: Boolean, enabled: Boolean, onClick: () -> Unit) {
    val bg = if (accent) AccentPill else Color.Transparent
    val tint = when {
        !enabled -> TextMuted.copy(alpha = 0.35f)
        accent -> AccentFg
        else -> Color(0xFFE2E5EE)
    }
    Box(
        modifier = Modifier.size(34.dp).clip(RoundedCornerShape(8.dp)).background(bg).clickable(enabled = enabled, onClick = onClick),
        contentAlignment = Alignment.Center
    ) {
        Icon(icon, description, tint = tint, modifier = Modifier.size(18.dp))
    }
}

@Composable
private fun SpotlightOverlay(initialUrl: String, onDismiss: () -> Unit, onSubmit: (String, Boolean) -> Unit) {
    var field by remember(initialUrl) {
        mutableStateOf(TextFieldValue(text = initialUrl, selection = TextRange(0, initialUrl.length)))
    }
    val focusRequester = remember { FocusRequester() }
    val preview: ResolvedNavigation? = remember(field.text) {
        if (field.text.isBlank()) null else NanamiCore.resolveInput(field.text)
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
            .padding(horizontal = 18.dp, vertical = 54.dp),
        contentAlignment = Alignment.TopCenter
    ) {
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .widthIn(max = 560.dp)
                .clip(RoundedCornerShape(14.dp))
                .background(CardBg)
                .border(1.dp, Accent.copy(alpha = 0.65f), RoundedCornerShape(14.dp))
                .clickable(interactionSource = remember { MutableInteractionSource() }, indication = null, onClick = {})
        ) {
            Row(
                modifier = Modifier.fillMaxWidth().padding(horizontal = 14.dp, vertical = 12.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                Icon(Icons.Rounded.Public, null, tint = Accent, modifier = Modifier.size(19.dp))
                Spacer(Modifier.width(10.dp))
                Box(modifier = Modifier.weight(1f)) {
                    if (field.text.isEmpty()) {
                        Text("URL, search, !yt / !gh, or :default", color = TextMuted, fontSize = 15.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
                    }
                    BasicTextField(
                        value = field,
                        onValueChange = { field = it },
                        singleLine = true,
                        cursorBrush = SolidColor(Accent),
                        textStyle = TextStyle(color = TextPrimary, fontSize = 15.sp),
                        keyboardOptions = KeyboardOptions(imeAction = ImeAction.Go),
                        keyboardActions = KeyboardActions(onGo = { onSubmit(field.text, false) }),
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
                val badge = when (preview?.kind) {
                    "url" -> "GO"
                    "bang" -> "BANG"
                    "command" -> "CMD"
                    else -> "SEARCH"
                }
                Box(modifier = Modifier.clip(RoundedCornerShape(6.dp)).background(AccentPill).padding(horizontal = 8.dp, vertical = 3.dp)) {
                    Text(badge, color = AccentFg, fontSize = 10.sp, fontWeight = FontWeight.Bold)
                }
                Spacer(Modifier.width(10.dp))
                Text(preview?.label ?: "Enter address or search", color = Color(0xFFD5D9E6), fontSize = 12.sp, maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f))
                Spacer(Modifier.width(8.dp))
                Row(
                    modifier = Modifier.clip(RoundedCornerShape(7.dp)).background(Color.White.copy(alpha = 0.06f)).clickable { onSubmit(field.text, true) }.padding(horizontal = 8.dp, vertical = 5.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Icon(Icons.AutoMirrored.Rounded.OpenInNew, "New Window", tint = TextPrimary, modifier = Modifier.size(13.dp))
                    Spacer(Modifier.width(4.dp))
                    Text("New Win", color = TextPrimary, fontSize = 11.sp, fontWeight = FontWeight.Medium)
                }
            }
        }
    }
}
