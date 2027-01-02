package io.maru.nanamibrowser.engine

import android.app.DownloadManager
import android.content.Context
import android.content.Intent
import android.graphics.Bitmap
import android.graphics.Color as AndroidColor
import android.graphics.pdf.PdfRenderer
import android.net.Uri
import android.os.Bundle
import android.os.Environment
import android.os.ParcelFileDescriptor
import android.provider.OpenableColumns
import android.util.LruCache
import android.webkit.URLUtil
import android.widget.Toast
import androidx.activity.ComponentActivity
import androidx.activity.compose.BackHandler
import androidx.activity.compose.setContent
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.rounded.ArrowBack
import androidx.compose.material.icons.automirrored.rounded.ArrowForward
import androidx.compose.material.icons.rounded.*
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import androidx.core.content.FileProvider
import androidx.core.view.WindowCompat
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import org.json.JSONArray
import org.json.JSONObject
import org.mozilla.geckoview.*
import java.io.File
import java.io.IOException
import java.net.HttpURLConnection
import java.net.URL
import java.net.URLEncoder
import java.util.concurrent.atomic.AtomicBoolean

private object GeckoRuntimeHolder {
    @Volatile
    private var runtime: GeckoRuntime? = null

    fun get(context: Context): GeckoRuntime {
        return runtime ?: synchronized(this) {
            runtime ?: GeckoRuntime.create(
                context.applicationContext,
                GeckoRuntimeSettings.Builder()
                    .javaScriptEnabled(true)
                    .consoleOutput(false)
                    .build()
            ).also { runtime = it }
        }
    }
}

private data class HistoryEntry(val url: String, val title: String, val ts: Long)
private data class SearchEngineSpec(val id: String, val name: String, val template: String)

private val SEARCH_ENGINES = listOf(
    SearchEngineSpec("bing", "Bing", "https://www.bing.com/search?q="),
    SearchEngineSpec("google", "Google", "https://www.google.com/search?q="),
    SearchEngineSpec("duckduckgo", "DuckDuckGo", "https://duckduckgo.com/?q="),
    SearchEngineSpec("brave", "Brave", "https://search.brave.com/search?q="),
    SearchEngineSpec("startpage", "Startpage", "https://www.startpage.com/do/search?q=")
)

class EngineActivity : ComponentActivity() {
    private val incomingUrl = mutableStateOf<String?>(null)

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        WindowCompat.setDecorFitsSystemWindows(window, true)
        incomingUrl.value = extractIntentTarget(intent)

        setContent {
            MaterialTheme(
                colorScheme = darkColorScheme(
                    background = Color(0xFF0A0C10),
                    surface = Color(0xFF131722),
                    primary = Color(0xFF3B82F6),
                    onBackground = Color(0xFFEEF2FA),
                    onSurface = Color(0xFFEEF2FA)
                )
            ) {
                Surface(modifier = Modifier.fillMaxSize(), color = Color(0xFF0A0C10)) {
                    NanamiEngineScreen(initialTarget = incomingUrl.value)
                }
            }
        }
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        setIntent(intent)
        extractIntentTarget(intent)?.let { incomingUrl.value = it }
    }

    private fun extractIntentTarget(intent: Intent?): String? {
        if (intent == null) return null
        val data = intent.dataString?.takeIf { it.isNotBlank() }
        if (data != null) return data
        val q = intent.getStringExtra("query")?.takeIf { it.isNotBlank() }
        return q
    }
}

private fun resolveInputToUri(input: String, engineId: String): String {
    val t = input.trim()
    if (t.isEmpty()) return ""
    if (t.startsWith("http://", true) || t.startsWith("https://", true) ||
        t.startsWith("file://", true) || t.startsWith("content://", true) ||
        t.startsWith("about:", true)
    ) {
        return t
    }
    if (!t.contains(' ') && (t.contains('.') || t.startsWith("localhost", true))) {
        return if (t.startsWith("localhost", true) || Regex("^\\d+\\.\\d+\\.\\d+\\.\\d+").containsMatchIn(t)) {
            "http://$t"
        } else {
            "https://$t"
        }
    }
    val eng = SEARCH_ENGINES.firstOrNull { it.id == engineId } ?: SEARCH_ENGINES.first()
    return eng.template + URLEncoder.encode(t, "UTF-8")
}

private fun loadHistory(ctx: Context): List<HistoryEntry> {
    val raw = ctx.getSharedPreferences("nanami_engine", Context.MODE_PRIVATE).getString("history_json", "[]") ?: "[]"
    return runCatching {
        val arr = JSONArray(raw)
        (0 until arr.length()).mapNotNull { i ->
            val o = arr.optJSONObject(i) ?: return@mapNotNull null
            val u = o.optString("u", "")
            if (u.isBlank()) null else HistoryEntry(u, o.optString("t", u), o.optLong("ts", 0L))
        }
    }.getOrDefault(emptyList())
}

private fun saveHistory(ctx: Context, list: List<HistoryEntry>) {
    val arr = JSONArray()
    list.take(150).forEach {
        arr.put(JSONObject().put("u", it.url).put("t", it.title).put("ts", it.ts))
    }
    ctx.getSharedPreferences("nanami_engine", Context.MODE_PRIVATE)
        .edit()
        .putString("history_json", arr.toString())
        .apply()
}

private fun queryDisplayName(ctx: Context, uri: Uri): String {
    return runCatching {
        ctx.contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { c ->
            if (c.moveToFirst()) c.getString(0) else null
        }
    }.getOrNull()?.takeIf { it.isNotBlank() } ?: uri.lastPathSegment ?: "Document"
}

private fun isLocalPdfUri(ctx: Context, uriString: String): Boolean {
    if (!uriString.startsWith("content://", true) && !uriString.startsWith("file://", true)) return false
    val uri = Uri.parse(uriString)
    val mime = runCatching { ctx.contentResolver.getType(uri) }.getOrNull().orEmpty()
    if (mime.equals("application/pdf", true)) return true
    val name = queryDisplayName(ctx, uri)
    return name.endsWith(".pdf", true) || uriString.substringBefore('?').endsWith(".pdf", true)
}

@Composable
private fun NanamiEngineScreen(initialTarget: String?) {
    val ctx = LocalContext.current
    val scope = rememberCoroutineScope()
    val prefs = remember { ctx.getSharedPreferences("nanami_engine", Context.MODE_PRIVATE) }

    var searchEngine by remember { mutableStateOf(prefs.getString("search_engine", "bing") ?: "bing") }
    var trackingProtection by remember { mutableStateOf(prefs.getBoolean("tracking_protection", true)) }
    var currentUrl by remember { mutableStateOf("") }
    var pageTitle by remember { mutableStateOf("Nanami Browser (Engine)") }
    var canGoBack by remember { mutableStateOf(false) }
    var canGoForward by remember { mutableStateOf(false) }
    var progress by remember { mutableIntStateOf(0) }
    var isLoading by remember { mutableStateOf(false) }
    var hasNavigated by remember { mutableStateOf(false) }

    var showSpotlight by remember { mutableStateOf(false) }
    var spotlightInput by remember { mutableStateOf("") }
    var activeDrawer by remember { mutableStateOf<String?>(null) } // "history" | "settings" | null
    var historyList by remember { mutableStateOf(loadHistory(ctx)) }
    var localPdfUri by remember { mutableStateOf<String?>(null) }
    var localPdfTitle by remember { mutableStateOf("PDF Document") }

    var stableStatus by remember { mutableStateOf("Check stable release (android-engine)") }
    var pendingStableUrl by remember { mutableStateOf<String?>(null) }
    var rotatorStatus by remember { mutableStateOf("Check latest rotator (android-engine)") }
    var pendingRotatorUrl by remember { mutableStateOf<String?>(null) }

    val session = remember {
        GeckoSession(
            GeckoSessionSettings.Builder()
                .useTrackingProtection(trackingProtection)
                .build()
        )
    }

    fun recordVisit(u: String, t: String) {
        if (!u.startsWith("http://", true) && !u.startsWith("https://", true)) return
        val next = listOf(HistoryEntry(u, t.ifBlank { u }, System.currentTimeMillis())) +
            historyList.filterNot { it.url == u }
        historyList = next.take(150)
        saveHistory(ctx, historyList)
    }

    fun openTarget(raw: String) {
        val resolved = resolveInputToUri(raw, searchEngine)
        if (resolved.isBlank()) return
        showSpotlight = false
        activeDrawer = null
        if (isLocalPdfUri(ctx, resolved)) {
            localPdfUri = resolved
            localPdfTitle = queryDisplayName(ctx, Uri.parse(resolved))
            currentUrl = resolved
            pageTitle = localPdfTitle
            hasNavigated = true
            return
        }
        localPdfUri = null
        hasNavigated = true
        if (resolved.startsWith("content://", true)) {
            scope.launch {
                val htmlBytes = withContext(Dispatchers.IO) {
                    runCatching { ctx.contentResolver.openInputStream(Uri.parse(resolved))?.use { it.readBytes() } }.getOrNull()
                }
                if (htmlBytes != null) {
                    session.load(
                        GeckoSession.Loader()
                            .data(htmlBytes, "text/html")
                    )
                }
            }
        } else {
            session.loadUri(resolved)
        }
    }

    DisposableEffect(session) {
        val runtime = GeckoRuntimeHolder.get(ctx)
        session.navigationDelegate = object : GeckoSession.NavigationDelegate {
            override fun onLocationChange(
                s: GeckoSession,
                url: String?,
                perms: MutableList<GeckoSession.PermissionDelegate.ContentPermission>,
                hasUserGesture: Boolean
            ) {
                if (!url.isNullOrBlank()) {
                    currentUrl = url
                    hasNavigated = true
                    recordVisit(url, pageTitle)
                }
            }

            override fun onCanGoBack(s: GeckoSession, can: Boolean) {
                canGoBack = can
            }

            override fun onCanGoForward(s: GeckoSession, can: Boolean) {
                canGoForward = can
            }

            override fun onLoadRequest(
                s: GeckoSession,
                request: GeckoSession.NavigationDelegate.LoadRequest
            ): GeckoResult<AllowOrDeny> {
                val uri = request.uri
                if (uri.startsWith("mailto:", true) || uri.startsWith("tel:", true) || uri.startsWith("market:", true)) {
                    runCatching {
                        ctx.startActivity(Intent(Intent.ACTION_VIEW, Uri.parse(uri)).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
                    }
                    return GeckoResult.fromValue(AllowOrDeny.DENY)
                }
                return GeckoResult.fromValue(AllowOrDeny.ALLOW)
            }

            override fun onNewSession(s: GeckoSession, uri: String): GeckoResult<GeckoSession>? {
                if (uri.startsWith("http://", true) || uri.startsWith("https://", true)) {
                    s.loadUri(uri)
                }
                return null
            }
        }
        session.progressDelegate = object : GeckoSession.ProgressDelegate {
            override fun onPageStart(s: GeckoSession, url: String) {
                isLoading = true
                progress = 12
            }

            override fun onPageStop(s: GeckoSession, success: Boolean) {
                isLoading = false
                progress = 100
            }

            override fun onProgressChange(s: GeckoSession, p: Int) {
                progress = p
            }
        }
        session.contentDelegate = object : GeckoSession.ContentDelegate {
            override fun onTitleChange(s: GeckoSession, title: String?) {
                if (!title.isNullOrBlank()) {
                    pageTitle = title
                    if (currentUrl.isNotBlank()) recordVisit(currentUrl, title)
                }
            }

            override fun onExternalResponse(s: GeckoSession, response: WebResponse) {
                val uriStr = response.uri
                if (uriStr.startsWith("http://", true) || uriStr.startsWith("https://", true)) {
                    runCatching {
                        val dm = ctx.getSystemService(Context.DOWNLOAD_SERVICE) as DownloadManager
                        val mime = response.headers.entries.firstOrNull { it.key.equals("content-type", true) }?.value ?: "application/octet-stream"
                        val disp = response.headers.entries.firstOrNull { it.key.equals("content-disposition", true) }?.value
                        val fileName = URLUtil.guessFileName(uriStr, disp, mime)
                        val req = DownloadManager.Request(Uri.parse(uriStr))
                            .setTitle(fileName)
                            .setMimeType(mime)
                            .setNotificationVisibility(DownloadManager.Request.VISIBILITY_VISIBLE_NOTIFY_COMPLETED)
                            .setDestinationInExternalPublicDir(Environment.DIRECTORY_DOWNLOADS, fileName)
                        dm.enqueue(req)
                        Toast.makeText(ctx, "Downloading $fileName", Toast.LENGTH_SHORT).show()
                    }.onFailure {
                        Toast.makeText(ctx, "Download failed: ${it.message}", Toast.LENGTH_SHORT).show()
                    }
                }
            }
        }
        if (!session.isOpen) {
            session.open(runtime)
        }
        onDispose {
            runCatching { session.close() }
        }
    }

    LaunchedEffect(initialTarget) {
        if (!initialTarget.isNullOrBlank()) {
            openTarget(initialTarget)
        }
    }

    BackHandler(enabled = showSpotlight || activeDrawer != null || localPdfUri != null || canGoBack) {
        when {
            showSpotlight -> showSpotlight = false
            activeDrawer != null -> activeDrawer = null
            localPdfUri != null -> localPdfUri = null
            canGoBack -> session.goBack()
        }
    }

    fun checkEditionUpdate(rotator: Boolean) {
        val pending = if (rotator) pendingRotatorUrl else pendingStableUrl
        if (!pending.isNullOrBlank()) {
            scope.launch {
                if (rotator) rotatorStatus = "Downloading APK..." else stableStatus = "Downloading APK..."
                val apkFile = withContext(Dispatchers.IO) {
                    runCatching {
                        val conn = (URL(pending).openConnection() as HttpURLConnection).apply {
                            instanceFollowRedirects = true
                            connectTimeout = 15000
                            readTimeout = 60000
                        }
                        val out = File(ctx.cacheDir, "nanami-engine-update.apk")
                        conn.inputStream.use { inp -> out.outputStream().use { inp.copyTo(it) } }
                        out
                    }.getOrNull()
                }
                if (apkFile != null && apkFile.exists()) {
                    val uri = FileProvider.getUriForFile(ctx, "${BuildConfig.APPLICATION_ID}.fileprovider", apkFile)
                    val inst = Intent(Intent.ACTION_VIEW).apply {
                        setDataAndType(uri, "application/vnd.android.package-archive")
                        addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_ACTIVITY_NEW_TASK)
                    }
                    runCatching { ctx.startActivity(inst) }
                    if (rotator) rotatorStatus = "Installer opened" else stableStatus = "Installer opened"
                } else {
                    if (rotator) rotatorStatus = "Download failed, tap to retry" else stableStatus = "Download failed, tap to retry"
                }
            }
            return
        }

        val tag = if (rotator) "android-engine-rotator" else "android-engine-stable"
        if (rotator) rotatorStatus = "Checking $tag..." else stableStatus = "Checking $tag..."
        scope.launch {
            val json = withContext(Dispatchers.IO) {
                runCatching {
                    val url = "https://github.com/JmDemisana/nanami-browser/releases/download/$tag/update.json?t=${System.currentTimeMillis()}"
                    val conn = (URL(url).openConnection() as HttpURLConnection).apply {
                        instanceFollowRedirects = true
                        connectTimeout = 10000
                        readTimeout = 10000
                    }
                    if (conn.responseCode !in 200..299) null
                    else JSONObject(conn.inputStream.bufferedReader().use { it.readText() })
                }.getOrNull()
            }
            if (json == null) {
                val msg = "No build found on $tag yet"
                if (rotator) rotatorStatus = msg else stableStatus = msg
                return@launch
            }
            val remoteCode = json.optInt("buildCode", 0)
            val remoteLabel = json.optString("buildLabel", tag)
            val apkUrl = json.optString("androidUrl", "")
            val onRotator = BuildConfig.BUILD_LABEL.startsWith("Rotator", true)
            fun seqOf(l: String) = l.substringAfterLast('-', "").trim().toIntOrNull() ?: 0
            val needsUpdate = if (rotator) {
                remoteCode > BuildConfig.VERSION_CODE || !onRotator || (remoteCode == BuildConfig.VERSION_CODE && seqOf(remoteLabel) > seqOf(BuildConfig.BUILD_LABEL))
            } else {
                remoteCode > BuildConfig.VERSION_CODE || (onRotator && remoteCode == BuildConfig.VERSION_CODE)
            }
            if (needsUpdate && apkUrl.isNotBlank()) {
                if (rotator) {
                    pendingRotatorUrl = apkUrl
                    rotatorStatus = "Tap to install $remoteLabel"
                } else {
                    pendingStableUrl = apkUrl
                    stableStatus = "Tap to install $remoteLabel"
                }
            } else {
                val ok = "Up to date ($remoteLabel)"
                if (rotator) rotatorStatus = ok else stableStatus = ok
            }
        }
    }

    Box(modifier = Modifier.fillMaxSize().background(Color(0xFF0A0C10))) {
        Column(modifier = Modifier.fillMaxSize()) {
            // Top loading indicator
            if (isLoading && progress in 1..99) {
                LinearProgressIndicator(
                    progress = { progress / 100f },
                    modifier = Modifier.fillMaxWidth().height(2.5.dp),
                    color = Color(0xFF3B82F6),
                    trackColor = Color(0xFF131722)
                )
            }

            // Main content area
            Box(modifier = Modifier.weight(1f).fillMaxWidth()) {
                if (localPdfUri != null) {
                    EnginePdfViewer(
                        uriString = localPdfUri!!,
                        title = localPdfTitle,
                        onClose = { localPdfUri = null }
                    )
                } else if (hasNavigated) {
                    AndroidView(
                        modifier = Modifier.fillMaxSize(),
                        factory = { context ->
                            GeckoView(context).apply {
                                setSession(session)
                            }
                        },
                        onRelease = { gv ->
                            runCatching { gv.releaseSession() }
                        }
                    )
                } else {
                    Column(
                        modifier = Modifier.fillMaxSize().padding(28.dp),
                        horizontalAlignment = Alignment.CenterHorizontally,
                        verticalArrangement = Arrangement.Center
                    ) {
                        Image(
                            painter = painterResource(id = R.drawable.ic_nanami_browser_logo),
                            contentDescription = "Nanami Browser Engine",
                            modifier = Modifier.size(72.dp).clip(RoundedCornerShape(20.dp))
                        )
                        Spacer(Modifier.height(14.dp))
                        Text("Nanami Browser", fontSize = 22.sp, fontWeight = FontWeight.Bold, color = Color(0xFFEEF2FA))
                        Spacer(Modifier.height(4.dp))
                        Text("Bundled Engine Edition (${BuildConfig.BUILD_LABEL})", fontSize = 13.sp, color = Color(0xFF93A0B8))
                        Spacer(Modifier.height(18.dp))
                        Button(
                            onClick = {
                                spotlightInput = currentUrl
                                showSpotlight = true
                            },
                            shape = RoundedCornerShape(999.dp),
                            colors = ButtonDefaults.buttonColors(containerColor = Color(0xFF1E2535))
                        ) {
                            Icon(Icons.Rounded.Search, contentDescription = null, modifier = Modifier.size(18.dp))
                            Spacer(Modifier.width(8.dp))
                            Text("Enter URL or search", color = Color(0xFFEEF2FA))
                        }
                        Spacer(Modifier.height(14.dp))
                        Text(
                            "Runs on its own standalone browser engine without Android System WebView. Separate update track: android-engine.",
                            fontSize = 11.5.sp,
                            color = Color(0xFF7B879E),
                            lineHeight = 16.sp
                        )
                    }
                }
            }

            // Bottom One UI control bar
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .background(Color(0xFF11151E))
                    .border(width = 0.5.dp, color = Color(0xFF242C3E))
                    .padding(horizontal = 8.dp, vertical = 6.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.SpaceBetween
            ) {
                IconButton(onClick = { if (canGoBack) session.goBack() }, enabled = canGoBack) {
                    Icon(Icons.AutoMirrored.Rounded.ArrowBack, contentDescription = "Back", tint = if (canGoBack) Color(0xFFEEF2FA) else Color(0xFF4B5568))
                }
                IconButton(onClick = { if (canGoForward) session.goForward() }, enabled = canGoForward) {
                    Icon(Icons.AutoMirrored.Rounded.ArrowForward, contentDescription = "Forward", tint = if (canGoForward) Color(0xFFEEF2FA) else Color(0xFF4B5568))
                }
                Row(
                    modifier = Modifier
                        .weight(1f)
                        .padding(horizontal = 6.dp)
                        .clip(RoundedCornerShape(14.dp))
                        .background(Color(0xFF1C2333))
                        .clickable {
                            spotlightInput = currentUrl
                            showSpotlight = true
                        }
                        .padding(horizontal = 12.dp, vertical = 10.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Icon(Icons.Rounded.Public, contentDescription = null, tint = Color(0xFF60A5FA), modifier = Modifier.size(16.dp))
                    Spacer(Modifier.width(8.dp))
                    Text(
                        text = if (currentUrl.isBlank()) "Search or enter URL" else pageTitle,
                        color = Color(0xFFEEF2FA),
                        fontSize = 13.sp,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis
                    )
                }
                IconButton(onClick = { if (isLoading) session.stop() else if (hasNavigated) session.reload() }) {
                    Icon(if (isLoading) Icons.Rounded.Close else Icons.Rounded.Refresh, contentDescription = "Reload", tint = Color(0xFFEEF2FA))
                }
                IconButton(onClick = { activeDrawer = if (activeDrawer == "history") null else "history" }) {
                    Icon(Icons.Rounded.History, contentDescription = "History", tint = if (activeDrawer == "history") Color(0xFF60A5FA) else Color(0xFFEEF2FA))
                }
                IconButton(onClick = { activeDrawer = if (activeDrawer == "settings") null else "settings" }) {
                    Icon(Icons.Rounded.Settings, contentDescription = "Settings", tint = if (activeDrawer == "settings") Color(0xFF60A5FA) else Color(0xFFEEF2FA))
                }
            }
        }

        // Spotlight Overlay
        if (showSpotlight) {
            Box(
                modifier = Modifier
                    .fillMaxSize()
                    .background(Color(0xE607090E))
                    .clickable { showSpotlight = false }
                    .padding(16.dp)
            ) {
                Column(
                    modifier = Modifier
                        .fillMaxWidth()
                        .align(Alignment.TopCenter)
                        .padding(top = 36.dp)
                        .clip(RoundedCornerShape(22.dp))
                        .background(Color(0xFF151A26))
                        .border(1.dp, Color(0xFF2B354B), RoundedCornerShape(22.dp))
                        .clickable(enabled = false) {}
                        .padding(14.dp)
                ) {
                    Row(
                        modifier = Modifier
                            .fillMaxWidth()
                            .clip(RoundedCornerShape(14.dp))
                            .background(Color(0xFF0E121B))
                            .border(1.dp, Color(0xFF3B82F6), RoundedCornerShape(14.dp))
                            .padding(horizontal = 12.dp, vertical = 12.dp),
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        Icon(Icons.Rounded.Search, contentDescription = null, tint = Color(0xFF60A5FA), modifier = Modifier.size(18.dp))
                        Spacer(Modifier.width(8.dp))
                        BasicTextField(
                            value = spotlightInput,
                            onValueChange = { spotlightInput = it },
                            singleLine = true,
                            textStyle = TextStyle(color = Color(0xFFEEF2FA), fontSize = 15.sp),
                            cursorBrush = SolidColor(Color(0xFF3B82F6)),
                            keyboardOptions = KeyboardOptions(imeAction = ImeAction.Go),
                            keyboardActions = KeyboardActions(onGo = { openTarget(spotlightInput) }),
                            modifier = Modifier.weight(1f)
                        )
                        if (spotlightInput.isNotEmpty()) {
                            Icon(
                                Icons.Rounded.Close,
                                contentDescription = "Clear",
                                tint = Color(0xFF93A0B8),
                                modifier = Modifier.size(18.dp).clickable { spotlightInput = "" }
                            )
                        }
                    }
                    val filtered = historyList.filter {
                        spotlightInput.isBlank() || it.title.contains(spotlightInput, true) || it.url.contains(spotlightInput, true)
                    }.take(6)
                    if (filtered.isNotEmpty()) {
                        Spacer(Modifier.height(10.dp))
                        filtered.forEach { item ->
                            Column(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .clip(RoundedCornerShape(12.dp))
                                    .clickable { openTarget(item.url) }
                                    .padding(horizontal = 10.dp, vertical = 8.dp)
                            ) {
                                Text(item.title, color = Color(0xFFEEF2FA), fontSize = 13.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
                                Text(item.url, color = Color(0xFF8C9AB3), fontSize = 11.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
                            }
                        }
                    }
                }
            }
        }

        // Slide-over Drawer (History / Settings)
        if (activeDrawer != null) {
            Box(
                modifier = Modifier
                    .fillMaxSize()
                    .background(Color(0xB3000000))
                    .clickable { activeDrawer = null }
            ) {
                Column(
                    modifier = Modifier
                        .fillMaxHeight()
                        .widthIn(max = 360.dp)
                        .fillMaxWidth(0.88f)
                        .align(Alignment.CenterEnd)
                        .background(Color(0xFF131823))
                        .clickable(enabled = false) {}
                        .padding(16.dp)
                ) {
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.SpaceBetween
                    ) {
                        Text(
                            text = if (activeDrawer == "history") "History" else "Settings",
                            fontSize = 19.sp,
                            fontWeight = FontWeight.Bold,
                            color = Color(0xFFEEF2FA)
                        )
                        IconButton(onClick = { activeDrawer = null }) {
                            Icon(Icons.Rounded.Close, contentDescription = "Close", tint = Color(0xFF93A0B8))
                        }
                    }
                    Spacer(Modifier.height(8.dp))

                    if (activeDrawer == "history") {
                        OutlinedButton(
                            onClick = {
                                historyList = emptyList()
                                saveHistory(ctx, emptyList())
                            },
                            modifier = Modifier.fillMaxWidth()
                        ) {
                            Text("Clear History", color = Color(0xFFFCA5A5))
                        }
                        Spacer(Modifier.height(10.dp))
                        LazyColumn(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                            items(historyList) { item ->
                                Column(
                                    modifier = Modifier
                                        .fillMaxWidth()
                                        .clip(RoundedCornerShape(14.dp))
                                        .background(Color(0xFF1C2333))
                                        .clickable { openTarget(item.url) }
                                        .padding(12.dp)
                                ) {
                                    Text(item.title, color = Color(0xFFEEF2FA), fontSize = 13.5.sp, fontWeight = FontWeight.SemiBold, maxLines = 1, overflow = TextOverflow.Ellipsis)
                                    Text(item.url, color = Color(0xFF93A0B8), fontSize = 11.5.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
                                }
                            }
                        }
                    } else {
                        Column(
                            modifier = Modifier.verticalScroll(rememberScrollState()),
                            verticalArrangement = Arrangement.spacedBy(12.dp)
                        ) {
                            // Search engine card
                            Column(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .clip(RoundedCornerShape(16.dp))
                                    .background(Color(0xFF1C2333))
                                    .padding(14.dp),
                                verticalArrangement = Arrangement.spacedBy(8.dp)
                            ) {
                                Text("Search Engine", fontWeight = FontWeight.SemiBold, color = Color(0xFFEEF2FA))
                                SEARCH_ENGINES.forEach { eng ->
                                    val selected = eng.id == searchEngine
                                    Row(
                                        modifier = Modifier
                                            .fillMaxWidth()
                                            .clip(RoundedCornerShape(10.dp))
                                            .background(if (selected) Color(0x333B82F6) else Color.Transparent)
                                            .clickable {
                                                searchEngine = eng.id
                                                prefs.edit().putString("search_engine", eng.id).apply()
                                            }
                                            .padding(horizontal = 10.dp, vertical = 8.dp),
                                        verticalAlignment = Alignment.CenterVertically,
                                        horizontalArrangement = Arrangement.SpaceBetween
                                    ) {
                                        Text(eng.name, color = if (selected) Color(0xFF93C5FD) else Color(0xFFEEF2FA), fontSize = 13.5.sp)
                                        if (selected) Icon(Icons.Rounded.Check, contentDescription = null, tint = Color(0xFF60A5FA), modifier = Modifier.size(18.dp))
                                    }
                                }
                            }

                            // Shield card
                            Row(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .clip(RoundedCornerShape(16.dp))
                                    .background(Color(0xFF1C2333))
                                    .padding(14.dp),
                                verticalAlignment = Alignment.CenterVertically,
                                horizontalArrangement = Arrangement.SpaceBetween
                            ) {
                                Column(modifier = Modifier.weight(1f)) {
                                    Text("Built-in Tracking Shield", fontWeight = FontWeight.SemiBold, color = Color(0xFFEEF2FA))
                                    Text("Blocks trackers & ad networks inside GeckoView", fontSize = 12.sp, color = Color(0xFF93A0B8))
                                }
                                Switch(
                                    checked = trackingProtection,
                                    onCheckedChange = {
                                        trackingProtection = it
                                        prefs.edit().putBoolean("tracking_protection", it).apply()
                                        session.settings.useTrackingProtection = it
                                    }
                                )
                            }

                            // Edition & Separate Updates card
                            Column(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .clip(RoundedCornerShape(16.dp))
                                    .background(Color(0xFF1C2333))
                                    .padding(14.dp),
                                verticalArrangement = Arrangement.spacedBy(8.dp)
                            ) {
                                Text("Android (APK, with Engine)", fontWeight = FontWeight.SemiBold, color = Color(0xFFEEF2FA))
                                Text("${BuildConfig.BUILD_LABEL} • Track: ${BuildConfig.EDITION_ID}", fontSize = 12.sp, color = Color(0xFF93C5FD))
                                Text(
                                    "Unless you need the standalone engine because Android System WebView is unavailable, the WebView edition is recommended to keep the browser lighter and use fewer resources.",
                                    fontSize = 12.sp,
                                    color = Color(0xFF93A0B8),
                                    lineHeight = 17.sp
                                )
                                Button(
                                    onClick = { checkEditionUpdate(false) },
                                    modifier = Modifier.fillMaxWidth(),
                                    colors = ButtonDefaults.buttonColors(containerColor = Color(0xFF3B82F6))
                                ) {
                                    Text(stableStatus, color = Color.White, fontSize = 12.5.sp)
                                }
                                OutlinedButton(
                                    onClick = { checkEditionUpdate(true) },
                                    modifier = Modifier.fillMaxWidth()
                                ) {
                                    Text(rotatorStatus, color = Color(0xFFEEF2FA), fontSize = 12.5.sp)
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun EnginePdfViewer(uriString: String, title: String, onClose: () -> Unit) {
    val ctx = LocalContext.current
    val cfg = LocalConfiguration.current
    val density = ctx.resources.displayMetrics.density.coerceAtLeast(1f)
    val targetWidthPx = ((cfg.screenWidthDp * density) * 1.2f).toInt().coerceIn(720, 1440)
    val cache = remember(uriString) { LruCache<Int, Bitmap>(5) }
    val renderLock = remember(uriString) { Any() }
    val closed = remember(uriString) { AtomicBoolean(false) }

    var pfd by remember(uriString) { mutableStateOf<ParcelFileDescriptor?>(null) }
    var renderer by remember(uriString) { mutableStateOf<PdfRenderer?>(null) }
    var pageCount by remember(uriString) { mutableIntStateOf(0) }
    var errorMsg by remember(uriString) { mutableStateOf<String?>(null) }

    LaunchedEffect(uriString) {
        closed.set(false)
        cache.evictAll()
        val opened = withContext(Dispatchers.IO) {
            var fd: ParcelFileDescriptor? = null
            var r: PdfRenderer? = null
            try {
                val uri = Uri.parse(uriString)
                fd = if (uriString.startsWith("file://", true)) {
                    ParcelFileDescriptor.open(File(uri.path ?: throw IOException("Missing path")), ParcelFileDescriptor.MODE_READ_ONLY)
                } else {
                    ctx.contentResolver.openFileDescriptor(uri, "r")
                }
                if (fd == null) Triple(null, null, "Could not open PDF.")
                else {
                    r = PdfRenderer(fd)
                    Triple(fd, r, if (r.pageCount == 0) "Empty PDF." else null)
                }
            } catch (e: Throwable) {
                runCatching { r?.close() }
                runCatching { fd?.close() }
                Triple(null, null, e.message ?: "Could not open PDF.")
            }
        }
        if (closed.get()) {
            withContext(Dispatchers.IO) {
                runCatching { opened.second?.close() }
                runCatching { opened.first?.close() }
            }
            return@LaunchedEffect
        }
        pfd = opened.first
        renderer = opened.second
        pageCount = opened.second?.pageCount ?: 0
        errorMsg = opened.third
    }

    DisposableEffect(uriString) {
        onDispose {
            closed.set(true)
            cache.evictAll()
            val r = renderer
            val fd = pfd
            renderer = null
            pfd = null
            Thread {
                synchronized(renderLock) {
                    runCatching { r?.close() }
                    runCatching { fd?.close() }
                }
            }.start()
        }
    }

    Column(modifier = Modifier.fillMaxSize().background(Color(0xFF0A0C10))) {
        Row(
            modifier = Modifier.fillMaxWidth().background(Color(0xFF131722)).padding(horizontal = 12.dp, vertical = 10.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.SpaceBetween
        ) {
            Text(title, color = Color(0xFFEEF2FA), fontWeight = FontWeight.SemiBold, maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f))
            IconButton(onClick = onClose) {
                Icon(Icons.Rounded.Close, contentDescription = "Close PDF", tint = Color(0xFFEEF2FA))
            }
        }
        if (errorMsg != null) {
            Box(modifier = Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
                Text(errorMsg!!, color = Color(0xFFFCA5A5))
            }
        } else {
            LazyColumn(
                modifier = Modifier.fillMaxSize().horizontalScroll(rememberScrollState()),
                contentPadding = PaddingValues(12.dp),
                verticalArrangement = Arrangement.spacedBy(12.dp)
            ) {
                items(pageCount) { idx ->
                    var bmp by remember(uriString, idx) { mutableStateOf(cache.get(idx)) }
                    LaunchedEffect(uriString, idx, renderer) {
                        val r = renderer ?: return@LaunchedEffect
                        if (bmp != null) return@LaunchedEffect
                        val rendered = withContext(Dispatchers.IO) {
                            synchronized(renderLock) {
                                if (closed.get()) return@synchronized null
                                runCatching {
                                    r.openPage(idx).use { page ->
                                        val h = (targetWidthPx.toFloat() * page.height / page.width.coerceAtLeast(1)).toInt().coerceIn(200, 3200)
                                        Bitmap.createBitmap(targetWidthPx, h, Bitmap.Config.ARGB_8888).apply {
                                            eraseColor(AndroidColor.WHITE)
                                            page.render(this, null, null, PdfRenderer.Page.RENDER_MODE_FOR_DISPLAY)
                                        }
                                    }
                                }.getOrNull()
                            }
                        }
                        if (rendered != null) {
                            cache.put(idx, rendered)
                            bmp = rendered
                        }
                    }
                    if (bmp != null) {
                        Image(
                            bitmap = bmp!!.asImageBitmap(),
                            contentDescription = "Page ${idx + 1}",
                            contentScale = ContentScale.FillWidth,
                            modifier = Modifier.width(cfg.screenWidthDp.dp - 24.dp).clip(RoundedCornerShape(10.dp))
                        )
                    } else {
                        Box(
                            modifier = Modifier.width(cfg.screenWidthDp.dp - 24.dp).height(420.dp).clip(RoundedCornerShape(10.dp)).background(Color(0xFF1A2030)),
                            contentAlignment = Alignment.Center
                        ) {
                            Text("Rendering page ${idx + 1}...", color = Color(0xFF93A0B8))
                        }
                    }
                }
            }
        }
    }
}
