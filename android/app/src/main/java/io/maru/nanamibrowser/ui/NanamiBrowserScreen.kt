package io.maru.nanamibrowser.ui

import android.annotation.SuppressLint
import android.graphics.Bitmap
import android.os.Message
import android.webkit.CookieManager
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
import androidx.compose.foundation.Image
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
import androidx.compose.material.icons.rounded.ChevronRight
import androidx.compose.material.icons.rounded.Close
import androidx.compose.material.icons.rounded.Public
import androidx.compose.material.icons.rounded.Refresh
import androidx.compose.material.icons.rounded.Settings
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
import io.maru.nanamibrowser.core.NanamiCore
import io.maru.nanamibrowser.core.ResolvedNavigation
import kotlinx.coroutines.delay

private val RailBg = Color(0xFF141519)
private val RailDivider = Color(0xFF23252D)
private val CardBg = Color(0xFF16171C)
private val CardBorder = Color(0xFF252833)
private val Accent = Color(0xFF2A7FFF)
private val AccentPill = Color(0xFF1D2D47)
private val TextPrimary = Color(0xFFF3F4F8)
private val TextMuted = Color(0xFF888FA3)

private const val START_PAGE_HTML = """<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8" />
<meta name="viewport" content="width=device-width, initial-scale=1" />
<title>Nanami Browser</title>
<style>
  html, body {
    margin: 0;
    height: 100%;
    background: #000000;
    color: #ffffff;
    font-family: system-ui, -apple-system, sans-serif;
    display: flex;
    align-items: center;
    justify-content: center;
    padding: 0 24px;
    text-align: center;
    user-select: none;
  }
  p {
    margin: 0;
    font-size: 15px;
    color: #ffffff;
    opacity: 0.92;
  }
</style>
</head>
<body>
  <p>Open a site by clicking on the address button</p>
</body>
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
    var settingsVisible by remember { mutableStateOf(false) }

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

    BackHandler(enabled = spotlightVisible || settingsVisible || canGoBack) {
        when {
            spotlightVisible -> spotlightVisible = false
            settingsVisible -> settingsVisible = false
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
                            settingsVisible = false
                            spotlightVisible = true
                        },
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
                        onOpenSettings = {
                            spotlightVisible = false
                            settingsVisible = !settingsVisible
                        }
                    )
                    Box(
                        modifier = Modifier
                            .width(1.dp)
                            .fillMaxHeight()
                            .background(RailDivider)
                    )
                }
            }

            Box(
                modifier = Modifier
                    .weight(1f)
                    .fillMaxHeight()
                    .background(Color.Black)
            ) {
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
                            }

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

                if (!railExpanded) {
                    Surface(
                        shape = RoundedCornerShape(topEnd = 10.dp, bottomEnd = 10.dp),
                        color = RailBg.copy(alpha = 0.90f),
                        modifier = Modifier
                            .align(Alignment.CenterStart)
                            .border(
                                width = 1.dp,
                                color = RailDivider,
                                shape = RoundedCornerShape(topEnd = 10.dp, bottomEnd = 10.dp)
                            )
                            .clickable { railExpanded = true }
                    ) {
                        Box(
                            modifier = Modifier.padding(horizontal = 6.dp, vertical = 10.dp),
                            contentAlignment = Alignment.Center
                        ) {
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

        AnimatedVisibility(
            visible = settingsVisible,
            enter = fadeIn(),
            exit = fadeOut()
        ) {
            SettingsSlideoutOverlay(
                railOffsetDp = if (railExpanded) 47 else 0,
                onDismiss = { settingsVisible = false },
                onDefaultSettings = {
                    settingsVisible = false
                    onOpenDefaultSettings()
                },
                onNewWindow = {
                    settingsVisible = false
                    onOpenNewWindow(null)
                }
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
    onBack: () -> Unit,
    onForward: () -> Unit,
    onReloadOrStop: () -> Unit,
    onOpenSettings: () -> Unit
) {
    Column(
        modifier = Modifier
            .width(46.dp)
            .fillMaxHeight()
            .background(RailBg)
            .padding(vertical = 8.dp),
        horizontalAlignment = Alignment.CenterHorizontally
    ) {
        Box(
            modifier = Modifier
                .size(34.dp)
                .clip(RoundedCornerShape(8.dp))
                .clickable(onClick = onToggleRail),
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

        RailIconButton(Icons.Rounded.Settings, "Settings", accent = false, enabled = true, onClick = onOpenSettings)
    }
}

@Composable
private fun SettingsSlideoutOverlay(
    railOffsetDp: Int,
    onDismiss: () -> Unit,
    onDefaultSettings: () -> Unit,
    onNewWindow: () -> Unit
) {
    Box(
        modifier = Modifier
            .fillMaxSize()
            .padding(start = railOffsetDp.dp)
            .background(Color.Black.copy(alpha = 0.55f))
            .clickable(
                interactionSource = remember { MutableInteractionSource() },
                indication = null,
                onClick = onDismiss
            )
    ) {
        Column(
            modifier = Modifier
                .width(276.dp)
                .fillMaxHeight()
                .background(RailBg)
                .border(1.dp, RailDivider)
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
                Text(
                    text = "Settings",
                    color = TextPrimary,
                    fontSize = 16.sp,
                    fontWeight = FontWeight.SemiBold,
                    modifier = Modifier.weight(1f)
                )
                Icon(
                    imageVector = Icons.Rounded.Close,
                    contentDescription = "Close",
                    tint = TextMuted,
                    modifier = Modifier
                        .size(20.dp)
                        .clickable(onClick = onDismiss)
                )
            }
            Box(
                modifier = Modifier
                    .fillMaxWidth()
                    .height(1.dp)
                    .background(RailDivider)
            )

            Column(
                modifier = Modifier
                    .weight(1f)
                    .padding(14.dp),
                verticalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                SettingsActionRow(
                    icon = Icons.Rounded.Public,
                    title = "Default Browser",
                    subtitle = "Set Nanami as your default app",
                    onClick = onDefaultSettings
                )
                SettingsActionRow(
                    icon = Icons.Rounded.Add,
                    title = "New Window",
                    subtitle = "Open another window in Recents",
                    onClick = onNewWindow
                )
            }

            Box(
                modifier = Modifier
                    .fillMaxWidth()
                    .height(1.dp)
                    .background(RailDivider)
            )
            Text(
                text = "Search: Bing  |  Nanami Browser v0.1",
                color = TextMuted,
                fontSize = 11.sp,
                modifier = Modifier.padding(horizontal = 16.dp, vertical = 12.dp)
            )
        }
    }
}

@Composable
private fun SettingsActionRow(
    icon: ImageVector,
    title: String,
    subtitle: String,
    onClick: () -> Unit
) {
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
            modifier = Modifier
                .size(34.dp)
                .clip(RoundedCornerShape(8.dp))
                .background(AccentPill),
            contentAlignment = Alignment.Center
        ) {
            Icon(
                imageVector = icon,
                contentDescription = null,
                tint = Color(0xFF4D9AFF),
                modifier = Modifier.size(18.dp)
            )
        }
        Spacer(Modifier.width(10.dp))
        Column(modifier = Modifier.weight(1f)) {
            Text(
                text = title,
                color = TextPrimary,
                fontSize = 13.sp,
                fontWeight = FontWeight.SemiBold,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis
            )
            Text(
                text = subtitle,
                color = TextMuted,
                fontSize = 11.sp,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis
            )
        }
        Icon(
            imageVector = Icons.Rounded.ChevronRight,
            contentDescription = null,
            tint = TextMuted,
            modifier = Modifier.size(18.dp)
        )
    }
}

@Composable
private fun RailIconButton(
    icon: ImageVector,
    description: String,
    accent: Boolean,
    enabled: Boolean,
    onClick: () -> Unit
) {
    val bg = if (accent) AccentPill else Color.Transparent
    val tint = when {
        !enabled -> TextMuted.copy(alpha = 0.35f)
        accent -> Color(0xFF4D9AFF)
        else -> Color(0xFFE2E5EE)
    }

    Box(
        modifier = Modifier
            .size(34.dp)
            .clip(RoundedCornerShape(8.dp))
            .background(bg)
            .clickable(enabled = enabled, onClick = onClick),
        contentAlignment = Alignment.Center
    ) {
        Icon(
            imageVector = icon,
            contentDescription = description,
            tint = tint,
            modifier = Modifier.size(18.dp)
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
                .clip(RoundedCornerShape(14.dp))
                .background(CardBg)
                .border(1.dp, Accent.copy(alpha = 0.65f), RoundedCornerShape(14.dp))
                .clickable(
                    interactionSource = remember { MutableInteractionSource() },
                    indication = null,
                    onClick = {}
                )
        ) {
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(horizontal = 14.dp, vertical = 12.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                Icon(
                    imageVector = Icons.Rounded.Public,
                    contentDescription = null,
                    tint = Accent,
                    modifier = Modifier.size(19.dp)
                )
                Spacer(Modifier.width(10.dp))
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
                        cursorBrush = SolidColor(Accent),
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
                            .size(18.dp)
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
                    .padding(horizontal = 12.dp, vertical = 9.dp),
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
                        .background(AccentPill)
                        .padding(horizontal = 8.dp, vertical = 3.dp)
                ) {
                    Text(
                        text = badge,
                        color = Color(0xFF4D9AFF),
                        fontSize = 10.sp,
                        fontWeight = FontWeight.Bold
                    )
                }
                Spacer(Modifier.width(10.dp))
                Text(
                    text = preview?.label ?: "Enter address or search",
                    color = Color(0xFFD5D9E6),
                    fontSize = 12.sp,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                    modifier = Modifier.weight(1f)
                )
                Spacer(Modifier.width(8.dp))
                Row(
                    modifier = Modifier
                        .clip(RoundedCornerShape(7.dp))
                        .background(Color.White.copy(alpha = 0.06f))
                        .clickable { onSubmit(field.text, true) }
                        .padding(horizontal = 8.dp, vertical = 5.dp),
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
