package io.maru.nanamibrowser.ui

import android.annotation.SuppressLint
import android.graphics.Bitmap
import android.os.Message
import android.webkit.CookieManager
import android.webkit.JavascriptInterface
import android.webkit.WebChromeClient
import android.webkit.WebResourceRequest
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
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.rounded.ArrowBack
import androidx.compose.material.icons.automirrored.rounded.ArrowForward
import androidx.compose.material.icons.automirrored.rounded.OpenInNew
import androidx.compose.material.icons.rounded.Add
import androidx.compose.material.icons.rounded.Close
import androidx.compose.material.icons.rounded.Public
import androidx.compose.material.icons.rounded.Refresh
import androidx.compose.material.icons.rounded.Search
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
import androidx.compose.ui.text.TextRange
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.TextFieldValue
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import io.maru.nanamibrowser.core.NanamiCore
import io.maru.nanamibrowser.core.ResolvedNavigation
import kotlinx.coroutines.delay

private val RailBg = Color(0xFF0A0A0D)
private val RailDivider = Color(0xFF1A1A22)
private val CardBg = Color(0xFF121218)
private val CardBorder = Color(0xFF282B38)
private val Emerald = Color(0xFF10B981)
private val TextPrimary = Color(0xFFF3F4F8)
private val TextMuted = Color(0xFF8F95A6)

private const val START_PAGE_HTML = """<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8" />
<meta name="viewport" content="width=device-width, initial-scale=1" />
<title>Nanami Browser</title>
<style>
  :root {
    color-scheme: dark;
    --bg: #0a0a0d;
    --surface: #121218;
    --border: #232530;
    --text: #f3f4f8;
    --muted: #8f95a6;
    --accent: #10b981;
  }
  * { box-sizing: border-box; }
  html, body {
    margin: 0;
    height: 100%;
    background: radial-gradient(circle at 50% 28%, rgba(16, 185, 129, 0.12), transparent 58%), var(--bg);
    color: var(--text);
    font-family: system-ui, -apple-system, sans-serif;
    display: flex;
    align-items: center;
    justify-content: center;
    user-select: none;
  }
  .wrap { width: min(460px, 86vw); text-align: center; }
  .badge {
    width: 52px; height: 52px; margin: 0 auto 16px; border-radius: 14px;
    background: rgba(16, 185, 129, 0.16); border: 1px solid rgba(16, 185, 129, 0.42);
    color: var(--accent); display: grid; place-items: center;
    font-size: 24px; font-weight: 800;
  }
  h1 { margin: 0 0 6px; font-size: 22px; font-weight: 700; }
  .sub { margin: 0 0 22px; font-size: 13px; color: var(--muted); }
  .btn {
    width: 100%; padding: 14px 16px; border-radius: 14px;
    background: var(--surface); border: 1px solid var(--border);
    color: var(--muted); font-size: 14px; text-align: left;
  }
  .hints {
    margin-top: 18px; display: flex; flex-wrap: wrap; gap: 8px;
    justify-content: center; font-size: 11px; color: var(--muted);
  }
  .chip {
    padding: 4px 9px; border-radius: 8px;
    background: rgba(255,255,255,0.04); border: 1px solid rgba(255,255,255,0.07);
  }
  .chip b { color: #d7dbe7; }
</style>
</head>
<body>
  <div class="wrap">
    <div class="badge">N</div>
    <h1>Nanami Browser</h1>
    <p class="sub">Zero clutter. One window per page.</p>
    <button class="btn" type="button" onclick="if(window.NanamiBridge){window.NanamiBridge.openSpotlight();}">
      Search or enter address...
    </button>
    <div class="hints">
      <span class="chip"><b>!yt</b> YouTube</span>
      <span class="chip"><b>!gh</b> GitHub</span>
      <span class="chip"><b>:default</b> Default App</span>
    </div>
  </div>
</body>
</html>"""

private class StartPageBridge(private val onOpenSpotlight: () -> Unit) {
    @JavascriptInterface
    fun openSpotlight() {
        onOpenSpotlight()
    }
}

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
    var loadProgress by remember { mutableIntStateOf(0) }
    var canGoBack by remember { mutableStateOf(false) }
    var canGoForward by remember { mutableStateOf(false) }

    var railExpanded by remember { mutableStateOf(true) }
    var spotlightVisible by remember { mutableStateOf(false) }

    fun loadStartPage(wv: WebView?) {
        isStartPage = true
        currentUrl = ""
        onTitleChanged("Nanami Browser")
        wv?.loadDataWithBaseURL("about:blank", START_PAGE_HTML, "text/html", "UTF-8", null)
    }

    fun navigate(url: String) {
        isStartPage = false
        currentUrl = url
        webViewRef?.loadUrl(url)
    }

    fun handleSubmit(rawInput: String, openInNewWindow: Boolean) {
        spotlightVisible = false
        val resolved = NanamiCore.resolveInput(rawInput)
        if (resolved.kind == "command") {
            when (resolved.url) {
                "nanami://command/default" -> {
                    onOpenDefaultSettings()
                    return
                }
                "nanami://command/new" -> {
                    onOpenNewWindow(null)
                    return
                }
                "nanami://command/home" -> {
                    loadStartPage(webViewRef)
                    return
                }
                "nanami://command/reload" -> {
                    webViewRef?.reload()
                    return
                }
            }
        }
        if (openInNewWindow) {
            onOpenNewWindow(resolved.url)
        } else {
            navigate(resolved.url)
        }
    }

    // Intercept system back button: dismiss Spotlight first, then WebView history
    BackHandler(enabled = spotlightVisible || canGoBack) {
        if (spotlightVisible) {
            spotlightVisible = false
        } else if (webViewRef?.canGoBack() == true) {
            webViewRef?.goBack()
        }
    }

    Box(
        modifier = Modifier
            .fillMaxSize()
            .background(RailBg)
            .systemBarsPadding()
    ) {
        Row(modifier = Modifier.fillMaxSize()) {
            // Slim Nanami Navigation Rail (matches Nanami Movies / Anime aesthetic)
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
                        onOpenSpotlight = { spotlightVisible = true },
                        onNewWindow = { onOpenNewWindow(null) },
                        onBack = { webViewRef?.goBack() },
                        onForward = { webViewRef?.goForward() },
                        onReloadOrStop = {
                            if (isLoading) {
                                webViewRef?.stopLoading()
                            } else if (isStartPage) {
                                loadStartPage(webViewRef)
                            } else {
                                webViewRef?.reload()
                            }
                        },
                        onDefaultSettings = onOpenDefaultSettings
                    )
                    Box(
                        modifier = Modifier
                            .width(1.dp)
                            .fillMaxHeight()
                            .background(RailDivider)
                    )
                }
            }

            // Main WebView viewport
            Box(
                modifier = Modifier
                    .weight(1f)
                    .fillMaxHeight()
                    .background(RailBg)
            ) {
                AndroidView(
                    modifier = Modifier.fillMaxSize(),
                    factory = { ctx ->
                        WebView(ctx).apply {
                            setBackgroundColor(android.graphics.Color.parseColor("#0A0A0D"))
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
                            }

                            addJavascriptInterface(
                                StartPageBridge {
                                    post { spotlightVisible = true }
                                },
                                "NanamiBridge"
                            )

                            webViewClient = object : WebViewClient() {
                                override fun shouldOverrideUrlLoading(
                                    view: WebView?,
                                    request: WebResourceRequest?
                                ): Boolean {
                                    val uri = request?.url ?: return false
                                    val scheme = uri.scheme?.lowercase().orEmpty()
                                    if (scheme == "http" || scheme == "https" || scheme == "about" || scheme == "data" || scheme == "blob") {
                                        return false
                                    }
                                    runCatching {
                                        val externalIntent = android.content.Intent(android.content.Intent.ACTION_VIEW, uri)
                                        ctx.startActivity(externalIntent)
                                    }
                                    return true
                                }

                                override fun onPageStarted(view: WebView?, url: String?, favicon: Bitmap?) {
                                    isLoading = true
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
                                    if (!isStartPage) {
                                        val title = view?.title?.takeIf { it.isNotBlank() }
                                            ?: NanamiCore.formatHost(url.orEmpty())
                                        onTitleChanged(title)
                                    }
                                }
                            }

                            webChromeClient = object : WebChromeClient() {
                                override fun onProgressChanged(view: WebView?, newProgress: Int) {
                                    loadProgress = newProgress
                                    isLoading = newProgress in 1..99
                                }

                                override fun onReceivedTitle(view: WebView?, title: String?) {
                                    if (!isStartPage && !title.isNullOrBlank()) {
                                        onTitleChanged(title)
                                    }
                                }

                                override fun onCreateWindow(
                                    view: WebView?,
                                    isDialog: Boolean,
                                    isUserGesture: Boolean,
                                    resultMsg: Message?
                                ): Boolean {
                                    val href = view?.hitTestResult?.extra
                                    if (!href.isNullOrBlank()) {
                                        onOpenNewWindow(href)
                                        return false
                                    }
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

                // Slim emerald progress bar along top of WebView
                if (isLoading) {
                    val fraction = (loadProgress.coerceIn(5, 100)) / 100f
                    Box(
                        modifier = Modifier
                            .fillMaxWidth(fraction)
                            .height(2.dp)
                            .background(Emerald)
                            .align(Alignment.TopStart)
                    )
                }

                // Subtle edge restore pill when sidebar rail is collapsed for full-width reading
                if (!railExpanded) {
                    Surface(
                        shape = RoundedCornerShape(topEnd = 12.dp, bottomEnd = 12.dp),
                        color = RailBg.copy(alpha = 0.88f),
                        modifier = Modifier
                            .align(Alignment.CenterStart)
                            .border(
                                width = 1.dp,
                                color = Emerald.copy(alpha = 0.45f),
                                shape = RoundedCornerShape(topEnd = 12.dp, bottomEnd = 12.dp)
                            )
                            .clickable { railExpanded = true }
                    ) {
                        Box(
                            modifier = Modifier.padding(horizontal = 8.dp, vertical = 14.dp),
                            contentAlignment = Alignment.Center
                        ) {
                            Text(
                                text = "N",
                                color = Emerald,
                                fontWeight = FontWeight.Black,
                                fontSize = 14.sp
                            )
                        }
                    }
                }
            }
        }

        // Spotlight Search Overlay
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
    }
}

@Composable
private fun NanamiNavigationRail(
    canGoBack: Boolean,
    canGoForward: Boolean,
    isLoading: Boolean,
    onToggleRail: () -> Unit,
    onOpenSpotlight: () -> Unit,
    onNewWindow: () -> Unit,
    onBack: () -> Unit,
    onForward: () -> Unit,
    onReloadOrStop: () -> Unit,
    onDefaultSettings: () -> Unit
) {
    Column(
        modifier = Modifier
            .width(62.dp)
            .fillMaxHeight()
            .background(RailBg)
            .padding(vertical = 12.dp),
        horizontalAlignment = Alignment.CenterHorizontally
    ) {
        // Brand tile (tap to collapse rail for full-width reading)
        Box(
            modifier = Modifier
                .size(40.dp)
                .clip(RoundedCornerShape(11.dp))
                .background(Emerald.copy(alpha = 0.18f))
                .border(1.dp, Emerald.copy(alpha = 0.42f), RoundedCornerShape(11.dp))
                .clickable(onClick = onToggleRail),
            contentAlignment = Alignment.Center
        ) {
            Text(
                text = "N",
                color = Emerald,
                fontWeight = FontWeight.Black,
                fontSize = 18.sp
            )
        }

        Spacer(Modifier.height(14.dp))

        RailButton(
            icon = Icons.Rounded.Search,
            label = "Go",
            accent = true,
            enabled = true,
            onClick = onOpenSpotlight
        )
        Spacer(Modifier.height(6.dp))
        RailButton(
            icon = Icons.Rounded.Add,
            label = "New",
            accent = false,
            enabled = true,
            onClick = onNewWindow
        )
        Spacer(Modifier.height(6.dp))
        RailButton(
            icon = Icons.AutoMirrored.Rounded.ArrowBack,
            label = "Back",
            accent = false,
            enabled = canGoBack,
            onClick = onBack
        )
        Spacer(Modifier.height(6.dp))
        RailButton(
            icon = Icons.AutoMirrored.Rounded.ArrowForward,
            label = "Next",
            accent = false,
            enabled = canGoForward,
            onClick = onForward
        )
        Spacer(Modifier.height(6.dp))
        RailButton(
            icon = if (isLoading) Icons.Rounded.Close else Icons.Rounded.Refresh,
            label = if (isLoading) "Stop" else "Reload",
            accent = false,
            enabled = true,
            onClick = onReloadOrStop
        )

        Spacer(Modifier.weight(1f))

        RailButton(
            icon = Icons.Rounded.Public,
            label = "Default",
            accent = false,
            enabled = true,
            onClick = onDefaultSettings
        )
    }
}

@Composable
private fun RailButton(
    icon: ImageVector,
    label: String,
    accent: Boolean,
    enabled: Boolean,
    onClick: () -> Unit
) {
    val bg = when {
        accent -> Emerald.copy(alpha = 0.14f)
        else -> Color.Transparent
    }
    val tint = when {
        !enabled -> TextMuted.copy(alpha = 0.35f)
        accent -> Emerald
        else -> Color(0xFFD5D7DF)
    }

    Column(
        modifier = Modifier
            .fillMaxWidth()
            .padding(horizontal = 6.dp)
            .clip(RoundedCornerShape(10.dp))
            .background(bg)
            .clickable(enabled = enabled, onClick = onClick)
            .padding(vertical = 7.dp),
        horizontalAlignment = Alignment.CenterHorizontally
    ) {
        Icon(
            imageVector = icon,
            contentDescription = label,
            tint = tint,
            modifier = Modifier.size(20.dp)
        )
        Spacer(Modifier.height(2.dp))
        Text(
            text = label,
            color = tint,
            fontSize = 9.sp,
            fontWeight = if (accent) FontWeight.SemiBold else FontWeight.Normal,
            maxLines = 1,
            overflow = TextOverflow.Clip
        )
    }
}

@Composable
private fun SpotlightOverlay(
    initialUrl: String,
    onDismiss: () -> Unit,
    onSubmit: (String, Boolean) -> Unit
) {
    var field by remember(initialUrl) {
        mutableStateOf(
            TextFieldValue(
                text = initialUrl,
                selection = TextRange(0, initialUrl.length)
            )
        )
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
            .clickable(
                interactionSource = remember { MutableInteractionSource() },
                indication = null,
                onClick = onDismiss
            )
            .padding(horizontal = 18.dp, vertical = 54.dp),
        contentAlignment = Alignment.TopCenter
    ) {
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .widthIn(max = 560.dp)
                .clip(RoundedCornerShape(16.dp))
                .background(CardBg)
                .border(1.dp, Emerald.copy(alpha = 0.55f), RoundedCornerShape(16.dp))
                .clickable(
                    interactionSource = remember { MutableInteractionSource() },
                    indication = null,
                    onClick = {}
                )
        ) {
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(horizontal = 16.dp, vertical = 14.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                Icon(
                    imageVector = Icons.Rounded.Search,
                    contentDescription = null,
                    tint = Emerald,
                    modifier = Modifier.size(20.dp)
                )
                Spacer(Modifier.width(12.dp))
                Box(modifier = Modifier.weight(1f)) {
                    if (field.text.isEmpty()) {
                        Text(
                            text = "URL, search, !yt / !gh, or :default",
                            color = TextMuted,
                            fontSize = 15.sp,
                            maxLines = 1,
                            overflow = TextOverflow.Ellipsis
                        )
                    }
                    BasicTextField(
                        value = field,
                        onValueChange = { field = it },
                        singleLine = true,
                        cursorBrush = SolidColor(Emerald),
                        textStyle = TextStyle(
                            color = TextPrimary,
                            fontSize = 15.sp,
                            fontWeight = FontWeight.Normal
                        ),
                        keyboardOptions = KeyboardOptions(imeAction = ImeAction.Go),
                        keyboardActions = KeyboardActions(
                            onGo = { onSubmit(field.text, false) }
                        ),
                        modifier = Modifier
                            .fillMaxWidth()
                            .focusRequester(focusRequester)
                    )
                }
                if (field.text.isNotEmpty()) {
                    Icon(
                        imageVector = Icons.Rounded.Close,
                        contentDescription = "Clear",
                        tint = TextMuted,
                        modifier = Modifier
                            .size(20.dp)
                            .clickable { field = TextFieldValue("") }
                    )
                }
            }

            Box(
                modifier = Modifier
                    .fillMaxWidth()
                    .height(1.dp)
                    .background(CardBorder)
            )

            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(horizontal = 14.dp, vertical = 10.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                val badge = when (preview?.kind) {
                    "url" -> "GO"
                    "bang" -> "BANG"
                    "command" -> "CMD"
                    else -> "SEARCH"
                }
                Box(
                    modifier = Modifier
                        .clip(RoundedCornerShape(6.dp))
                        .background(Emerald.copy(alpha = 0.16f))
                        .padding(horizontal = 8.dp, vertical = 3.dp)
                ) {
                    Text(
                        text = badge,
                        color = Emerald,
                        fontSize = 10.sp,
                        fontWeight = FontWeight.Bold
                    )
                }
                Spacer(Modifier.width(10.dp))
                Text(
                    text = preview?.label ?: "Enter address or search",
                    color = Color(0xFFDFE3EE),
                    fontSize = 12.sp,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                    modifier = Modifier.weight(1f)
                )
                Spacer(Modifier.width(8.dp))
                Row(
                    modifier = Modifier
                        .clip(RoundedCornerShape(8.dp))
                        .background(Color.White.copy(alpha = 0.06f))
                        .clickable { onSubmit(field.text, true) }
                        .padding(horizontal = 9.dp, vertical = 5.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Icon(
                        imageVector = Icons.AutoMirrored.Rounded.OpenInNew,
                        contentDescription = "New Window",
                        tint = TextPrimary,
                        modifier = Modifier.size(13.dp)
                    )
                    Spacer(Modifier.width(4.dp))
                    Text(
                        text = "New Win",
                        color = TextPrimary,
                        fontSize = 11.sp,
                        fontWeight = FontWeight.Medium
                    )
                }
            }
        }
    }
}
