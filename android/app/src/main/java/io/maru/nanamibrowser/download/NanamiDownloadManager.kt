package io.maru.nanamibrowser.download

import android.app.DownloadManager
import android.content.ClipData
import android.content.ClipboardManager
import android.content.ContentValues
import android.content.Context
import android.content.Intent
import android.net.ConnectivityManager
import android.net.Network
import android.net.NetworkCapabilities
import android.net.Uri
import android.os.Build
import android.os.Environment
import android.provider.DocumentsContract
import android.provider.MediaStore
import android.provider.OpenableColumns
import android.provider.Settings
import android.webkit.MimeTypeMap
import android.widget.Toast
import androidx.core.content.FileProvider
import com.yausername.ffmpeg.FFmpeg
import com.yausername.youtubedl_android.YoutubeDL
import com.yausername.youtubedl_android.YoutubeDLRequest
import io.maru.nanamibrowser.core.NanamiCore
import io.maru.nanamibrowser.core.TorrentSnapshot
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.async
import kotlinx.coroutines.awaitAll
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import org.json.JSONArray
import org.json.JSONObject
import java.io.File
import java.io.RandomAccessFile
import java.net.HttpURLConnection
import java.net.URL
import java.net.URLDecoder
import java.util.Collections
import java.util.concurrent.atomic.AtomicBoolean
import java.util.concurrent.atomic.AtomicInteger
import java.util.concurrent.atomic.AtomicLong
import java.util.concurrent.locks.ReentrantReadWriteLock

enum class AndroidDownloadStatus {
    Connecting, Downloading, Paused, Completed, Failed, Canceled
}

data class AndroidSegmentProgress(
    val start: Long,
    val end: Long,
    val downloaded: Long
)

data class AndroidDownloadSnapshot(
    val id: Int,
    val url: String,
    val sourcePageUrl: String = "",
    val filename: String,
    val filePath: String,
    val displayPath: String,
    val mediaUri: String,
    val mimeType: String,
    val status: AndroidDownloadStatus,
    val totalBytes: Long,
    val downloadedBytes: Long,
    val speedBytesPerSec: Double,
    val activeConnections: Int = 0,
    val segments: List<AndroidSegmentProgress>,
    val statusDetail: String = "",
    val errorMessage: String = "",
    val fileMissing: Boolean = false,
    val isYouTube: Boolean = false,
    val isTorrent: Boolean = false,
    val isSeeding: Boolean = false,
    val uploadSpeedBytesPerSec: Double = 0.0,
    val peerCount: Int = 0
)

object NanamiDownloadManager {
    const val TORRENT_ID_BASE = 1_000_000
    private const val DEFAULT_SEGMENTS = 8
    private const val MIN_SPLIT_SIZE = 1024L * 1024L
    private const val MIN_TAIL_SPLIT_REMAINING = 2L * 1024L * 1024L
    private const val IO_BUFFER_BYTES = 256 * 1024
    private const val MAX_DYNAMIC_SEGMENTS = 48
    private const val MAX_FALLBACK_DISCARD_BYTES = 16L * 1024L * 1024L

    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.IO)
    private val nextId = AtomicInteger(1)
    private val initialized = AtomicBoolean(false)
    private val ytInitLock = Any()
    private val ytExecLock = ReentrantReadWriteLock()
    @Volatile private var ytInitialized = false

    private class SegmentRuntime(val start: Long, endInitial: Long) {
        val end = AtomicLong(endInitial)
        val downloaded = AtomicLong(0)
        val active = AtomicBoolean(false)
        val done = AtomicBoolean(false)
    }

    private class TaskRuntime(
        val id: Int,
        @Volatile var url: String,
        @Volatile var finalUrl: String,
        @Volatile var sourcePageUrl: String,
        @Volatile var filename: String,
        @Volatile var filePath: String,
        @Volatile var partPath: String,
        @Volatile var mediaUri: String,
        @Volatile var mimeType: String,
        @Volatile var userAgent: String,
        @Volatile var cookieHeader: String,
        val autoOpenWhenDone: Boolean,
        val ytFormat: String = "",
        @Volatile var customDestUri: String = "",
        @Volatile var hasCustomFilename: Boolean = false
    ) {
        @Volatile var status: AndroidDownloadStatus = AndroidDownloadStatus.Connecting
        val running = AtomicBoolean(false)
        val pauseRequested = AtomicBoolean(false)
        val cancelRequested = AtomicBoolean(false)
        val supportsRanges = AtomicBoolean(false)
        val totalBytes = AtomicLong(0)
        val downloadedBytes = AtomicLong(0)
        val activeConnections = AtomicInteger(0)
        @Volatile var speedBytesPerSec: Double = 0.0
        @Volatile var statusDetail: String = ""
        @Volatile var errorMessage: String = ""
        @Volatile var processId: String = ""
        @Volatile var fileMissing: Boolean = false
        val segsLock = Any()
        val segments = mutableListOf<SegmentRuntime>()
        val activeConns: MutableSet<HttpURLConnection> = Collections.synchronizedSet(HashSet())

        fun abortActiveConnections() {
            val snap = synchronized(activeConns) { activeConns.toList() }
            snap.forEach { runCatching { it.disconnect() } }
        }
    }

    private val tasksLock = Any()
    private val tasks = mutableListOf<TaskRuntime>()
    @Volatile private var torrentSnapshots: List<TorrentSnapshot> = emptyList()
    private val torrentPollerRunning = AtomicBoolean(false)
    private val networkCallbackRegistered = AtomicBoolean(false)
    @Volatile private var appContextRef: Context? = null
    private val _downloads = MutableStateFlow<List<AndroidDownloadSnapshot>>(emptyList())
    val downloads: StateFlow<List<AndroidDownloadSnapshot>> = _downloads.asStateFlow()
    private val _seedTorrentsOnWifi = MutableStateFlow(false)
    val seedTorrentsOnWifi: StateFlow<Boolean> = _seedTorrentsOnWifi.asStateFlow()
    private val _singleNodeDownload = MutableStateFlow(false)
    val singleNodeDownload: StateFlow<Boolean> = _singleNodeDownload.asStateFlow()
    private val _askDownloadLocation = MutableStateFlow(false)
    val askDownloadLocation: StateFlow<Boolean> = _askDownloadLocation.asStateFlow()
    private val _customDownloadTreeUri = MutableStateFlow("")
    val customDownloadTreeUri: StateFlow<String> = _customDownloadTreeUri.asStateFlow()
    private val _downloadFolderLabel = MutableStateFlow("Downloads (default)")
    val downloadFolderLabel: StateFlow<String> = _downloadFolderLabel.asStateFlow()
    private val _onWifiNetwork = MutableStateFlow(true)
    val onWifiNetwork: StateFlow<Boolean> = _onWifiNetwork.asStateFlow()
    private val lastServiceActive = AtomicBoolean(false)

    fun onServiceStopped() {
        lastServiceActive.set(false)
    }

    fun setSingleNodeDownload(context: Context, enabled: Boolean) {
        val appCtx = context.applicationContext
        appContextRef = appCtx
        _singleNodeDownload.value = enabled
        appCtx.getSharedPreferences("nanami_browser", Context.MODE_PRIVATE)
            .edit()
            .putBoolean("single_node_download", enabled)
            .apply()
    }

    fun setAskDownloadLocation(context: Context, enabled: Boolean) {
        val appCtx = context.applicationContext
        appContextRef = appCtx
        _askDownloadLocation.value = enabled
        appCtx.getSharedPreferences("nanami_browser", Context.MODE_PRIVATE)
            .edit()
            .putBoolean("ask_download_location", enabled)
            .apply()
    }

    private fun formatTreeUriLabel(treeUri: Uri): String {
        val docId = runCatching { DocumentsContract.getTreeDocumentId(treeUri) }.getOrNull().orEmpty()
        if (docId.isBlank()) return treeUri.lastPathSegment?.ifBlank { "Custom folder" } ?: "Custom folder"
        val parts = docId.split(":", limit = 2)
        val root = parts.getOrNull(0).orEmpty()
        val rel = parts.getOrNull(1).orEmpty().trim('/')
        val prefix = when {
            root.equals("primary", ignoreCase = true) -> "Internal storage"
            root.isBlank() -> ""
            else -> "External ($root)"
        }
        return when {
            prefix.isNotEmpty() && rel.isNotEmpty() -> "$prefix / $rel"
            rel.isNotEmpty() -> rel
            prefix.isNotEmpty() -> prefix
            else -> "Custom folder"
        }
    }

    fun setCustomDownloadFolder(context: Context, treeUri: Uri?) {
        val appCtx = context.applicationContext
        appContextRef = appCtx
        val prefs = appCtx.getSharedPreferences("nanami_browser", Context.MODE_PRIVATE)
        if (treeUri == null) {
            _customDownloadTreeUri.value = ""
            _downloadFolderLabel.value = "Downloads (default)"
            prefs.edit()
                .remove("custom_download_tree_uri")
                .remove("custom_download_label")
                .apply()
            return
        }
        runCatching {
            appCtx.contentResolver.takePersistableUriPermission(
                treeUri,
                Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_WRITE_URI_PERMISSION
            )
        }
        val label = formatTreeUriLabel(treeUri)
        _customDownloadTreeUri.value = treeUri.toString()
        _downloadFolderLabel.value = label
        prefs.edit()
            .putString("custom_download_tree_uri", treeUri.toString())
            .putString("custom_download_label", label)
            .apply()
    }

    fun openDownloadsFolder(context: Context) {
        val customUriStr = _customDownloadTreeUri.value
        if (customUriStr.isNotBlank()) {
            val openedCustom = runCatching {
                val treeUri = Uri.parse(customUriStr)
                val docId = DocumentsContract.getTreeDocumentId(treeUri)
                val docUri = DocumentsContract.buildDocumentUriUsingTree(treeUri, docId)
                val intent = Intent(Intent.ACTION_VIEW).apply {
                    setDataAndType(docUri, DocumentsContract.Document.MIME_TYPE_DIR)
                    addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_ACTIVITY_NEW_TASK)
                }
                context.startActivity(intent)
                true
            }.getOrDefault(false)
            if (openedCustom) return
        }
        val openedDownloads = runCatching {
            context.startActivity(
                Intent(DownloadManager.ACTION_VIEW_DOWNLOADS).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
            )
            true
        }.getOrDefault(false)
        if (!openedDownloads) {
            Toast.makeText(context, "Could not open Downloads folder", Toast.LENGTH_SHORT).show()
        }
    }

    fun resolveDisplayNameForUri(context: Context, uri: Uri): String {
        return runCatching {
            context.contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { c ->
                if (c.moveToFirst()) c.getString(0).orEmpty() else ""
            }.orEmpty()
        }.getOrDefault("")
    }

    fun pauseAllActive(context: Context) {
        val appCtx = context.applicationContext
        val torrentIds = torrentSnapshots.filter { it.status == 0 || it.status == 1 || it.seeding }.map { it.id }
        if (torrentIds.isNotEmpty()) {
            scope.launch {
                torrentIds.forEach { NanamiCore.torrentPause(it) }
                torrentSnapshots = NanamiCore.torrentList()
                publishSnapshots()
            }
        }
        synchronized(tasksLock) {
            tasks.forEach { t ->
                if (t.status == AndroidDownloadStatus.Connecting || t.status == AndroidDownloadStatus.Downloading) {
                    if (t.ytFormat.isNotBlank()) {
                        t.cancelRequested.set(true)
                        if (t.processId.isNotBlank()) {
                            runCatching { YoutubeDL.getInstance().destroyProcessById(t.processId) }
                        }
                    } else {
                        t.pauseRequested.set(true)
                    }
                }
            }
        }
        saveHistory(appCtx)
        publishSnapshots()
    }

    fun isOnWifi(context: Context): Boolean {
        return runCatching {
            val cm = context.applicationContext.getSystemService(Context.CONNECTIVITY_SERVICE) as? ConnectivityManager
                ?: return false
            val net = cm.activeNetwork ?: return false
            val caps = cm.getNetworkCapabilities(net) ?: return false
            caps.hasTransport(NetworkCapabilities.TRANSPORT_WIFI) &&
                caps.hasCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET)
        }.getOrDefault(false)
    }

    fun syncTorrentSeedingPolicy(context: Context) {
        val wifi = isOnWifi(context)
        _onWifiNetwork.value = wifi
        NanamiCore.torrentSetSeedingAllowed(_seedTorrentsOnWifi.value && wifi)
    }

    fun setSeedTorrentsOnWifi(context: Context, enabled: Boolean) {
        val appCtx = context.applicationContext
        appContextRef = appCtx
        _seedTorrentsOnWifi.value = enabled
        appCtx.getSharedPreferences("nanami_browser", Context.MODE_PRIVATE)
            .edit()
            .putBoolean("seed_torrents_on_wifi", enabled)
            .apply()
        syncTorrentSeedingPolicy(appCtx)
        scope.launch {
            torrentSnapshots = NanamiCore.torrentList()
            if (torrentSnapshots.isNotEmpty()) {
                ensureTorrentPollerRunning(appCtx)
            }
            publishSnapshots()
        }
    }

    private fun registerWifiMonitor(appCtx: Context) {
        if (!networkCallbackRegistered.compareAndSet(false, true)) return
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.N) return
        runCatching {
            val cm = appCtx.getSystemService(Context.CONNECTIVITY_SERVICE) as? ConnectivityManager ?: return
            cm.registerDefaultNetworkCallback(object : ConnectivityManager.NetworkCallback() {
                override fun onAvailable(network: Network) {
                    syncTorrentSeedingPolicy(appCtx)
                }

                override fun onLost(network: Network) {
                    syncTorrentSeedingPolicy(appCtx)
                }

                override fun onCapabilitiesChanged(network: Network, networkCapabilities: NetworkCapabilities) {
                    val wifi = networkCapabilities.hasTransport(NetworkCapabilities.TRANSPORT_WIFI) &&
                        networkCapabilities.hasCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET)
                    _onWifiNetwork.value = wifi
                    NanamiCore.torrentSetSeedingAllowed(_seedTorrentsOnWifi.value && wifi)
                }
            })
        }
    }

    private fun ensureTorrentPollerRunning(appCtx: Context) {
        if (!torrentPollerRunning.compareAndSet(false, true)) return
        scope.launch {
            try {
                var tick = 0
                while (true) {
                    delay(500)
                    if (++tick >= 6) {
                        tick = 0
                        syncTorrentSeedingPolicy(appCtx)
                    }
                    val list = NanamiCore.torrentList()
                    torrentSnapshots = list
                    publishSnapshots()
                    val anyActive = list.any { it.status == 0 || it.status == 1 || it.seeding }
                    if (list.isEmpty() || !anyActive) break
                }
            } finally {
                torrentPollerRunning.set(false)
            }
        }
    }

    fun startTorrentDownload(context: Context, source: String) {
        val appCtx = context.applicationContext
        ensureLoaded(appCtx)
        syncTorrentSeedingPolicy(appCtx)
        scope.launch {
            val baseDl = appCtx.getExternalFilesDir(Environment.DIRECTORY_DOWNLOADS) ?: appCtx.cacheDir
            val torrentDir = File(baseDl, "Torrents").apply { mkdirs() }
            val tid = NanamiCore.torrentAdd(source, torrentDir.absolutePath)
            if (tid > 0) {
                torrentSnapshots = NanamiCore.torrentList()
                publishSnapshots()
                ensureTorrentPollerRunning(appCtx)
            } else {
                withContext(Dispatchers.Main) {
                    Toast.makeText(appCtx, "Could not start torrent download", Toast.LENGTH_SHORT).show()
                }
            }
        }
    }

    fun startTorrentFromUrl(context: Context, url: String, userAgent: String, cookieHeader: String) {
        val appCtx = context.applicationContext
        ensureLoaded(appCtx)
        scope.launch {
            var conn: HttpURLConnection? = null
            val tmpFile = File(appCtx.cacheDir, "nanami_dl_${System.currentTimeMillis()}.torrent")
            val ok = try {
                conn = openFollowingRedirects(
                    urlStr = url,
                    userAgent = userAgent.ifBlank { "NanamiBrowser/Rotator" },
                    cookieHeader = cookieHeader,
                    rangeHeader = null
                )
                val code = conn.responseCode
                if (code in 200..299) {
                    conn.inputStream.use { inp ->
                        tmpFile.outputStream().use { out -> inp.copyTo(out) }
                    }
                    tmpFile.exists() && tmpFile.length() > 0L
                } else {
                    false
                }
            } catch (_: Throwable) {
                false
            } finally {
                conn?.disconnect()
            }
            if (ok) {
                startTorrentDownload(appCtx, tmpFile.absolutePath)
            } else {
                runCatching { tmpFile.delete() }
                withContext(Dispatchers.Main) {
                    Toast.makeText(appCtx, "Could not fetch .torrent file", Toast.LENGTH_SHORT).show()
                }
            }
        }
    }

    fun ensureLoaded(context: Context) {
        val appCtx = context.applicationContext
        appContextRef = appCtx
        if (!initialized.compareAndSet(false, true)) return
        val prefs = appCtx.getSharedPreferences("nanami_browser", Context.MODE_PRIVATE)
        _seedTorrentsOnWifi.value = prefs.getBoolean("seed_torrents_on_wifi", false)
        _singleNodeDownload.value = prefs.getBoolean("single_node_download", false)
        _askDownloadLocation.value = prefs.getBoolean("ask_download_location", false)
        _customDownloadTreeUri.value = prefs.getString("custom_download_tree_uri", "").orEmpty()
        _downloadFolderLabel.value = prefs.getString("custom_download_label", "").orEmpty().ifBlank { "Downloads (default)" }
        registerWifiMonitor(appCtx)
        syncTorrentSeedingPolicy(appCtx)
        val raw = prefs.getString("downloads_v1", null) ?: return
        runCatching {
            val arr = JSONArray(raw)
            synchronized(tasksLock) {
                for (i in 0 until arr.length()) {
                    val o = arr.getJSONObject(i)
                    val stName = o.optString("status", "Completed")
                    var st = runCatching { AndroidDownloadStatus.valueOf(stName) }.getOrDefault(AndroidDownloadStatus.Completed)
                    if (st == AndroidDownloadStatus.Connecting || st == AndroidDownloadStatus.Downloading) {
                        st = AndroidDownloadStatus.Paused
                    }
                    val total = o.optLong("totalBytes", 0L)
                    val savedFilePath = o.optString("filePath", "")
                    val savedPartPath = o.optString("partPath", "").ifBlank {
                        if (savedFilePath.isNotBlank()) "$savedFilePath.part" else ""
                    }
                    val task = TaskRuntime(
                        id = nextId.getAndIncrement(),
                        url = o.optString("url", ""),
                        finalUrl = o.optString("finalUrl", "").ifBlank { o.optString("url", "") },
                        sourcePageUrl = o.optString("sourcePageUrl", ""),
                        filename = o.optString("filename", "download.bin"),
                        filePath = savedFilePath,
                        partPath = savedPartPath,
                        mediaUri = o.optString("mediaUri", ""),
                        mimeType = o.optString("mimeType", "application/octet-stream"),
                        userAgent = "",
                        cookieHeader = "",
                        autoOpenWhenDone = false,
                        ytFormat = o.optString("ytFormat", ""),
                        customDestUri = o.optString("customDestUri", ""),
                        hasCustomFilename = o.optBoolean("hasCustomFilename", false)
                    ).apply {
                        status = st
                        totalBytes.set(total)
                        supportsRanges.set(o.optBoolean("supportsRanges", false))
                        if (st == AndroidDownloadStatus.Completed) {
                            downloadedBytes.set(total)
                        } else {
                            var sumDl = 0L
                            val segArr = o.optJSONArray("segments")
                            if (segArr != null && segArr.length() > 0) {
                                synchronized(segsLock) {
                                    for (j in 0 until segArr.length()) {
                                        val so = segArr.optJSONObject(j) ?: continue
                                        val sStart = so.optLong("s", 0L)
                                        val sEnd = so.optLong("e", -1L)
                                        var sDl = so.optLong("d", 0L).coerceAtLeast(0L)
                                        if (sEnd >= sStart) {
                                            val maxLen = sEnd - sStart + 1L
                                            if (sDl > maxLen) sDl = maxLen
                                        }
                                        val seg = SegmentRuntime(sStart, sEnd).apply {
                                            downloaded.set(sDl)
                                            done.set(so.optBoolean("done", false) || (sEnd >= sStart && sStart + sDl > sEnd))
                                        }
                                        segments.add(seg)
                                        sumDl += sDl
                                    }
                                }
                            }
                            downloadedBytes.set(if (sumDl > 0L) sumDl else o.optLong("downloadedBytes", 0L))
                        }
                    }
                    tasks.add(task)
                }
            }
            publishSnapshots()
            refreshPresence(context)
        }
    }

    private fun saveHistory(context: Context) {
        val arr = JSONArray()
        synchronized(tasksLock) {
            tasks.take(60).forEach { t ->
                arr.put(
                    JSONObject().apply {
                        put("url", t.url)
                        put("finalUrl", t.finalUrl)
                        put("sourcePageUrl", t.sourcePageUrl)
                        put("filename", t.filename)
                        put("filePath", t.filePath)
                        put("partPath", t.partPath)
                        put("mediaUri", t.mediaUri)
                        put("mimeType", t.mimeType)
                        put("status", t.status.name)
                        put("totalBytes", t.totalBytes.get())
                        put("downloadedBytes", t.downloadedBytes.get())
                        put("supportsRanges", t.supportsRanges.get())
                        put("ytFormat", t.ytFormat)
                        put("customDestUri", t.customDestUri)
                        put("hasCustomFilename", t.hasCustomFilename)
                        if (t.ytFormat.isBlank() &&
                            (t.status == AndroidDownloadStatus.Connecting ||
                                t.status == AndroidDownloadStatus.Downloading ||
                                t.status == AndroidDownloadStatus.Paused ||
                                t.status == AndroidDownloadStatus.Failed)
                        ) {
                            val segArr = JSONArray()
                            synchronized(t.segsLock) {
                                t.segments.forEach { s ->
                                    segArr.put(
                                        JSONObject().apply {
                                            put("s", s.start)
                                            put("e", s.end.get())
                                            put("d", s.downloaded.get())
                                            put("done", s.done.get())
                                        }
                                    )
                                }
                            }
                            if (segArr.length() > 0) put("segments", segArr)
                        }
                    }
                )
            }
        }
        context.applicationContext.getSharedPreferences("nanami_browser", Context.MODE_PRIVATE)
            .edit()
            .putString("downloads_v1", arr.toString())
            .apply()
    }

    private fun checkIsFileMissing(t: TaskRuntime): Boolean {
        if (t.status != AndroidDownloadStatus.Completed) return false
        val ctx = appContextRef
        if (t.mediaUri.isNotBlank() && ctx != null) {
            val uri = runCatching { Uri.parse(t.mediaUri) }.getOrNull()
            if (uri != null) {
                if (DocumentsContract.isDocumentUri(ctx, uri)) {
                    val existsDoc = runCatching {
                        ctx.contentResolver.query(
                            uri,
                            arrayOf(DocumentsContract.Document.COLUMN_DOCUMENT_ID),
                            null, null, null
                        )?.use { it.moveToFirst() } ?: false
                    }.getOrElse {
                        runCatching {
                            ctx.contentResolver.openAssetFileDescriptor(uri, "r")?.use { true } ?: false
                        }.getOrDefault(false)
                    }
                    return !existsDoc
                }
                val existsInMedia = runCatching {
                    val cols = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                        arrayOf(MediaStore.MediaColumns._ID, MediaStore.MediaColumns.IS_TRASHED)
                    } else {
                        arrayOf(MediaStore.MediaColumns._ID)
                    }
                    ctx.contentResolver.query(uri, cols, null, null, null)?.use { c ->
                        if (!c.moveToFirst()) false
                        else if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) c.getInt(1) == 0
                        else true
                    } ?: false
                }.getOrDefault(false)
                if (!existsInMedia) return true
                return false
            }
        }
        return t.filePath.isBlank() || !File(t.filePath).exists()
    }

    fun refreshPresence(context: Context) {
        appContextRef = context.applicationContext
        ensureLoaded(context)
        scope.launch {
            val snapshotTasks = synchronized(tasksLock) { tasks.toList() }
            var changed = false
            for (t in snapshotTasks) {
                val missing = checkIsFileMissing(t)
                if (t.fileMissing != missing) {
                    t.fileMissing = missing
                    changed = true
                }
            }
            if (changed) publishSnapshots()
        }
    }

    private fun publishSnapshots() {
        val torrentItems = torrentSnapshots.map { t ->
            val st = when (t.status) {
                0 -> AndroidDownloadStatus.Connecting
                1 -> AndroidDownloadStatus.Downloading
                2 -> AndroidDownloadStatus.Paused
                3 -> AndroidDownloadStatus.Completed
                4 -> AndroidDownloadStatus.Failed
                else -> AndroidDownloadStatus.Canceled
            }
            val detail = when (st) {
                AndroidDownloadStatus.Connecting ->
                    if (t.totalBytes > 0L) "Checking torrent files..." else "Fetching torrent metadata..."
                AndroidDownloadStatus.Downloading ->
                    if (t.downloadedBytes == 0L && t.peers == 0) {
                        "Finding peers..."
                    } else {
                        "${t.peers} ${if (t.peers == 1) "peer" else "peers"}  •  Torrent"
                    }
                else -> ""
            }
            val missing = st == AndroidDownloadStatus.Completed &&
                t.savePath.isNotBlank() &&
                !File(t.savePath).exists()
            AndroidDownloadSnapshot(
                id = TORRENT_ID_BASE + t.id,
                url = "",
                filename = t.name.ifBlank { "Torrent Download" },
                filePath = t.savePath,
                displayPath = t.savePath,
                mediaUri = "",
                mimeType = guessMime(t.name),
                status = st,
                totalBytes = t.totalBytes,
                downloadedBytes = t.downloadedBytes,
                speedBytesPerSec = t.downloadSpeedBps,
                activeConnections = if (st == AndroidDownloadStatus.Downloading) 1 else 0,
                segments = emptyList(),
                statusDetail = detail,
                errorMessage = t.error,
                fileMissing = missing,
                isYouTube = false,
                isTorrent = true,
                isSeeding = t.seeding,
                uploadSpeedBytesPerSec = t.uploadSpeedBps,
                peerCount = t.peers
            )
        }
        val list = synchronized(tasksLock) {
            tasks.map { t ->
                val dispPath = when {
                    t.mediaUri.isNotBlank() && t.mediaUri.startsWith("content://", ignoreCase = true) -> {
                        val u = runCatching { Uri.parse(t.mediaUri) }.getOrNull()
                        val docId = u?.let { runCatching { DocumentsContract.getDocumentId(it) }.getOrNull() }.orEmpty()
                        when {
                            docId.contains(":") -> {
                                val parts = docId.split(":", limit = 2)
                                val rel = parts.getOrNull(1).orEmpty().trim('/')
                                if (rel.isNotBlank()) "/storage/emulated/0/$rel" else t.filename
                            }
                            t.mediaUri.contains("media/external/downloads", ignoreCase = true) ->
                                "/storage/emulated/0/Download/${t.filename}"
                            else -> t.filename
                        }
                    }
                    else -> t.filePath
                }
                val segSnaps = synchronized(t.segsLock) {
                    t.segments.map { AndroidSegmentProgress(it.start, it.end.get(), it.downloaded.get()) }
                }
                AndroidDownloadSnapshot(
                    id = t.id,
                    url = t.url,
                    sourcePageUrl = t.sourcePageUrl,
                    filename = t.filename,
                    filePath = t.filePath,
                    displayPath = dispPath,
                    mediaUri = t.mediaUri,
                    mimeType = t.mimeType,
                    status = t.status,
                    totalBytes = t.totalBytes.get(),
                    downloadedBytes = t.downloadedBytes.get(),
                    speedBytesPerSec = t.speedBytesPerSec,
                    activeConnections = t.activeConnections.get(),
                    segments = segSnaps,
                    statusDetail = t.statusDetail,
                    errorMessage = t.errorMessage,
                    fileMissing = t.fileMissing,
                    isYouTube = t.ytFormat.isNotBlank()
                )
            }
        }
        _downloads.value = torrentItems + list
        val activeNow = hasActiveDownloads()
        val ctx = appContextRef
        if (ctx != null) {
            if (activeNow && lastServiceActive.compareAndSet(false, true)) {
                NanamiDownloadService.syncRunningState(ctx, true)
            } else if (!activeNow && lastServiceActive.compareAndSet(true, false)) {
                NanamiDownloadService.syncRunningState(ctx, false)
            }
        }
    }

    fun hasActiveDownloads(): Boolean = _downloads.value.any {
        it.status == AndroidDownloadStatus.Connecting ||
            it.status == AndroidDownloadStatus.Downloading ||
            it.isSeeding
    }

    fun startDownload(
        context: Context,
        url: String,
        suggestedFilename: String = "",
        mimeType: String = "",
        userAgent: String = "",
        cookieHeader: String = "",
        autoOpenWhenDone: Boolean = false,
        sourcePageUrl: String = "",
        customDestUri: String = "",
        hasCustomFilename: Boolean = false
    ): Int {
        val appCtx = context.applicationContext
        ensureLoaded(appCtx)
        val dlDir = appCtx.getExternalFilesDir(Environment.DIRECTORY_DOWNLOADS) ?: appCtx.cacheDir
        dlDir.mkdirs()

        val initialName = sanitizeFilename(suggestedFilename.ifBlank { guessFilenameFromUrl(url) })
        val outFile = deduplicateFile(dlDir, initialName)
        val resolvedMime = mimeType.ifBlank { guessMime(initialName) }

        val task = TaskRuntime(
            id = nextId.getAndIncrement(),
            url = url,
            finalUrl = url,
            sourcePageUrl = sourcePageUrl,
            filename = outFile.name,
            filePath = outFile.absolutePath,
            partPath = "${outFile.absolutePath}.part",
            mediaUri = "",
            mimeType = resolvedMime,
            userAgent = userAgent.ifBlank { "NanamiBrowser/Rotator" },
            cookieHeader = cookieHeader,
            autoOpenWhenDone = autoOpenWhenDone,
            customDestUri = customDestUri,
            hasCustomFilename = hasCustomFilename
        )

        synchronized(tasksLock) {
            tasks.add(0, task)
        }
        saveHistory(appCtx)
        publishSnapshots()
        launchTask(appCtx, task, isResume = false)
        return task.id
    }

    fun recaptureLink(
        context: Context,
        id: Int,
        newUrl: String,
        userAgent: String = "",
        cookieHeader: String = "",
        newSourcePageUrl: String = ""
    ): Boolean {
        if (id <= 0 || id >= TORRENT_ID_BASE || newUrl.isBlank()) return false
        val appCtx = context.applicationContext
        ensureLoaded(appCtx)
        val task = synchronized(tasksLock) {
            tasks.firstOrNull { it.id == id && it.ytFormat.isBlank() }
        } ?: return false
        task.pauseRequested.set(true)
        task.abortActiveConnections()
        if (task.fileMissing) {
            task.mediaUri = ""
            task.customDestUri = ""
        }
        task.url = newUrl
        task.finalUrl = newUrl
        if (newSourcePageUrl.isNotBlank()) task.sourcePageUrl = newSourcePageUrl
        if (userAgent.isNotBlank()) task.userAgent = userAgent
        task.cookieHeader = cookieHeader
        task.errorMessage = ""
        task.fileMissing = false
        task.statusDetail = "Recaptured link, resuming..."
        task.status = AndroidDownloadStatus.Connecting
        saveHistory(appCtx)
        publishSnapshots()
        launchTask(appCtx, task, isResume = true, isRecapture = true)
        return true
    }

    fun startYouTubeDownload(
        context: Context,
        videoUrl: String,
        suggestedTitle: String,
        format: String
    ): Int {
        val appCtx = context.applicationContext
        ensureLoaded(appCtx)
        val fmt = format.lowercase().takeIf { it == "mp4" || it == "m4a" || it == "mp3" } ?: "mp4"
        val cleanTitle = suggestedTitle
            .removeSuffix(" - YouTube")
            .removeSuffix(" - YouTube Music")
            .trim()
            .ifBlank { "YouTube $fmt" }
        val displayName = sanitizeFilename("$cleanTitle.$fmt")
        val mime = when (fmt) {
            "mp4" -> "video/mp4"
            "m4a" -> "audio/mp4"
            else -> "audio/mpeg"
        }

        val task = TaskRuntime(
            id = nextId.getAndIncrement(),
            url = videoUrl,
            finalUrl = videoUrl,
            sourcePageUrl = videoUrl,
            filename = displayName,
            filePath = "",
            partPath = "",
            mediaUri = "",
            mimeType = mime,
            userAgent = "NanamiBrowser/3.0",
            cookieHeader = "",
            autoOpenWhenDone = false,
            ytFormat = fmt
        ).apply {
            status = AndroidDownloadStatus.Connecting
            statusDetail = "Preparing yt-dlp..."
        }

        synchronized(tasksLock) {
            tasks.add(0, task)
        }
        saveHistory(appCtx)
        publishSnapshots()
        launchYouTubeTask(appCtx, task)
        return task.id
    }

    private fun ensureYoutubeDlReady(appCtx: Context) {
        if (ytInitialized) return
        synchronized(ytInitLock) {
            if (ytInitialized) return
            YoutubeDL.getInstance().init(appCtx)
            runCatching { FFmpeg.getInstance().init(appCtx) }
            ytInitialized = true
        }
    }

    private fun ensureYoutubeDlUpdated(appCtx: Context, force: Boolean, onStatus: (String) -> Unit): Boolean {
        val wlock = ytExecLock.writeLock()
        // Never delete ytdlpDir while another concurrent YouTube download is running
        if (!wlock.tryLock()) return false
        return try {
            val prefs = appCtx.getSharedPreferences("nanami_browser", Context.MODE_PRIVATE)
            val now = System.currentTimeMillis()
            val lastCheck = prefs.getLong("ytdlp_last_update_ms", 0L)
            val hasUpdatedBefore = !YoutubeDL.getInstance().version(appCtx).isNullOrBlank()
            val stale = !hasUpdatedBefore || (now - lastCheck) >= 24L * 60L * 60L * 1000L
            if (!force && !stale) return false

            onStatus("Updating yt-dlp...")
            val updatedOk = runCatching {
                YoutubeDL.getInstance().updateYoutubeDL(appCtx, YoutubeDL.UpdateChannel.NIGHTLY)
                true
            }.getOrElse {
                runCatching {
                    YoutubeDL.getInstance().updateYoutubeDL(appCtx, YoutubeDL.UpdateChannel.STABLE)
                    true
                }.getOrDefault(false)
            }
            if (updatedOk) {
                prefs.edit().putLong("ytdlp_last_update_ms", System.currentTimeMillis()).apply()
            }
            updatedOk
        } finally {
            wlock.unlock()
        }
    }

    private fun isRetryableYouTubeErrorMobile(msg: String): Boolean {
        if (msg.isBlank()) return true
        val low = msg.lowercase()
        return low.contains("403") ||
            low.contains("forbidden") ||
            low.contains("sign in") ||
            low.contains("nsig") ||
            low.contains("cipher") ||
            low.contains("po token") ||
            low.contains("unable to extract") ||
            low.contains("failed to extract") ||
            low.contains("requested format") ||
            low.contains("js challenge")
    }

    private fun launchYouTubeTask(appCtx: Context, task: TaskRuntime) {
        if (!task.running.compareAndSet(false, true)) return
        task.status = AndroidDownloadStatus.Connecting
        scope.launch {
            task.pauseRequested.set(false)
            task.cancelRequested.set(false)
            task.downloadedBytes.set(0)
            task.totalBytes.set(10000)
            task.speedBytesPerSec = 0.0
            task.errorMessage = ""
            task.status = AndroidDownloadStatus.Connecting
            task.statusDetail = "Initializing yt-dlp..."
            val basePid = "nanami_yt_${task.id}_${System.currentTimeMillis()}"
            task.processId = basePid
            publishSnapshots()

            val workDir = File(appCtx.cacheDir, "ytdl_${task.id}_${System.currentTimeMillis()}").apply { mkdirs() }
            val ytdlpCacheDir = File(appCtx.cacheDir, "ytdlp_cache").apply { mkdirs() }
            val retryCacheDir = File(workDir, "cache").apply { mkdirs() }
            try {
                ensureYoutubeDlReady(appCtx)
                if (task.cancelRequested.get()) {
                    task.status = AndroidDownloadStatus.Canceled
                    task.statusDetail = ""
                    publishSnapshots()
                    return@launch
                }

                var updatedThisRun = ensureYoutubeDlUpdated(appCtx, force = false) { st ->
                    task.statusDetail = st
                    publishSnapshots()
                }
                if (task.cancelRequested.get()) {
                    task.status = AndroidDownloadStatus.Canceled
                    task.statusDetail = ""
                    publishSnapshots()
                    return@launch
                }

                var liveRejected = false

                fun runAttempt(
                    attemptIdx: Int,
                    detailMsg: String,
                    forceIpv4: Boolean,
                    playerClients: String?
                ): Throwable? {
                    workDir.listFiles()?.forEach { runCatching { it.deleteRecursively() } }
                    val attemptPid = "${basePid}_a$attemptIdx"
                    task.processId = attemptPid
                    task.downloadedBytes.set(0)
                    task.totalBytes.set(10000)
                    task.status = AndroidDownloadStatus.Connecting
                    task.statusDetail = detailMsg
                    publishSnapshots()

                    val req = YoutubeDLRequest(task.url).apply {
                        addOption("--no-playlist")
                        addOption("--match-filter", "!is_live")
                        addOption("--retries", "3")
                        addOption("--fragment-retries", "3")
                        addOption("--cache-dir", if (attemptIdx == 1) ytdlpCacheDir.absolutePath else retryCacheDir.absolutePath)
                        addOption("--remote-components", "ejs:github")
                        if (forceIpv4) addOption("-4")
                        if (!playerClients.isNullOrBlank()) {
                            addOption("--extractor-args", "youtube:player_client=$playerClients")
                        }
                        addOption("-o", "${workDir.absolutePath}/%(title).100B.%(ext)s")
                        when (task.ytFormat) {
                            "mp4" -> {
                                addOption("-f", "bv*[ext=mp4]+ba[ext=m4a]/b[ext=mp4]/bv*+ba/b")
                                addOption("--merge-output-format", "mp4")
                            }
                            "mp3" -> {
                                addOption("-f", "ba/b")
                                addOption("-x")
                                addOption("--audio-format", "mp3")
                                addOption("--audio-quality", "0")
                            }
                            else -> {
                                addOption("-f", "ba[ext=m4a]/ba[acodec^=mp4a]/ba")
                                addOption("-x")
                                addOption("--audio-format", "m4a")
                            }
                        }
                    }

                    var lastYtPublishMs = 0L
                    val rlock = ytExecLock.readLock()
                    rlock.lock()
                    return try {
                        YoutubeDL.getInstance().execute(req, attemptPid) { progress, _, line ->
                            if (task.cancelRequested.get()) return@execute
                            if (line.contains("does not pass filter") && line.contains("is_live")) {
                                liveRejected = true
                                return@execute
                            }
                            task.status = AndroidDownloadStatus.Downloading
                            if (progress >= 0f) {
                                val clamped = progress.coerceIn(0f, 100f)
                                task.totalBytes.set(10000L)
                                task.downloadedBytes.set((clamped * 100f).toLong())
                                task.statusDetail = "${clamped.toInt()}%  •  yt-dlp"
                            } else if (line.contains("[ExtractAudio]") || line.contains("[Merger]") || line.contains("[Fixup")) {
                                task.statusDetail = if (task.ytFormat == "mp3") "Converting to MP3..." else "Finalizing file..."
                            }
                            val nowMs = System.currentTimeMillis()
                            if (nowMs - lastYtPublishMs >= 250L) {
                                lastYtPublishMs = nowMs
                                publishSnapshots()
                            }
                        }
                        null
                    } catch (err: Throwable) {
                        err
                    } finally {
                        rlock.unlock()
                    }
                }

                var attemptErr = runAttempt(1, "Fetching YouTube stream...", forceIpv4 = false, playerClients = null)

                // Self-healing retry chain for HTTP 403 Forbidden / stale cipher / IPv6 blocks
                if (attemptErr != null && !liveRejected && !task.cancelRequested.get()) {
                    val errText = attemptErr.message.orEmpty()
                    if (isRetryableYouTubeErrorMobile(errText)) {
                        runCatching { retryCacheDir.listFiles()?.forEach { it.deleteRecursively() } }
                        if (!updatedThisRun) {
                            updatedThisRun = ensureYoutubeDlUpdated(appCtx, force = true) { st ->
                                task.statusDetail = st
                                publishSnapshots()
                            }
                        }
                        if (!task.cancelRequested.get()) {
                            attemptErr = runAttempt(
                                2,
                                "Retrying YouTube (IPv4 + fresh cache)...",
                                forceIpv4 = true,
                                playerClients = null
                            )
                        }
                        if (attemptErr != null && !liveRejected && !task.cancelRequested.get()) {
                            runCatching { retryCacheDir.listFiles()?.forEach { it.deleteRecursively() } }
                            attemptErr = runAttempt(
                                3,
                                "Retrying YouTube (alternate client)...",
                                forceIpv4 = false,
                                playerClients = "visionos,web_safari,ios"
                            )
                        }
                    }
                }

                if (attemptErr != null && !liveRejected) throw attemptErr

                if (task.cancelRequested.get()) {
                    task.status = AndroidDownloadStatus.Canceled
                    task.statusDetail = ""
                    saveHistory(appCtx)
                    publishSnapshots()
                    return@launch
                }

                val outCandidate = workDir.listFiles()
                    ?.filter { it.isFile && !it.name.endsWith(".part") && !it.name.endsWith(".ytdl") }
                    ?.maxByOrNull { it.length() }

                if (liveRejected) {
                    task.errorMessage = "Cannot download an ongoing livestream"
                    task.statusDetail = ""
                    task.status = AndroidDownloadStatus.Failed
                } else if (outCandidate == null || !outCandidate.exists() || outCandidate.length() <= 0L) {
                    task.errorMessage = "No media file produced by yt-dlp"
                    task.statusDetail = ""
                    task.status = AndroidDownloadStatus.Failed
                } else {
                    val dlDir = appCtx.getExternalFilesDir(Environment.DIRECTORY_DOWNLOADS) ?: appCtx.cacheDir
                    dlDir.mkdirs()
                    val destFile = deduplicateFile(dlDir, sanitizeFilename(outCandidate.name))
                    outCandidate.copyTo(destFile, overwrite = true)

                    val size = destFile.length()
                    task.filename = destFile.name
                    task.mimeType = guessMime(destFile.name).ifBlank { task.mimeType }
                    task.filePath = destFile.absolutePath
                    task.totalBytes.set(size)
                    task.downloadedBytes.set(size)
                    task.statusDetail = ""
                    exportCompletedTaskFile(appCtx, task, destFile, isApkFile = false)
                    task.fileMissing = false
                    task.status = AndroidDownloadStatus.Completed
                }
            } catch (e: Throwable) {
                task.statusDetail = ""
                if (task.cancelRequested.get()) {
                    task.status = AndroidDownloadStatus.Canceled
                } else {
                    val msg = e.message?.lines()?.lastOrNull { it.contains("ERROR:", ignoreCase = true) }
                        ?: e.message
                        ?: "YouTube download failed"
                    task.errorMessage = msg.removePrefix("ERROR:").trim().take(120)
                    task.status = AndroidDownloadStatus.Failed
                }
            } finally {
                task.processId = ""
                task.speedBytesPerSec = 0.0
                task.running.set(false)
                runCatching { workDir.deleteRecursively() }
                saveHistory(appCtx)
                publishSnapshots()
            }
        }
    }

    fun pause(id: Int) {
        if (id >= TORRENT_ID_BASE) {
            scope.launch {
                NanamiCore.torrentPause(id - TORRENT_ID_BASE)
                torrentSnapshots = NanamiCore.torrentList()
                publishSnapshots()
            }
            return
        }
        synchronized(tasksLock) {
            tasks.firstOrNull { it.id == id }?.let { t ->
                t.pauseRequested.set(true)
                t.abortActiveConnections()
            }
        }
    }

    fun resume(context: Context, id: Int) {
        val appCtx = context.applicationContext
        if (id >= TORRENT_ID_BASE) {
            syncTorrentSeedingPolicy(appCtx)
            scope.launch {
                NanamiCore.torrentResume(id - TORRENT_ID_BASE)
                torrentSnapshots = NanamiCore.torrentList()
                publishSnapshots()
                ensureTorrentPollerRunning(appCtx)
            }
            return
        }
        val task = synchronized(tasksLock) {
            tasks.firstOrNull { it.id == id && (it.status == AndroidDownloadStatus.Paused || it.status == AndroidDownloadStatus.Failed) }
        } ?: return
        if (task.ytFormat.isNotBlank()) {
            launchYouTubeTask(appCtx, task)
            return
        }
        val partFilePath = task.partPath.ifBlank { if (task.filePath.isNotBlank()) "${task.filePath}.part" else "" }
        task.partPath = partFilePath
        val hasSegs = synchronized(task.segsLock) { task.segments.isNotEmpty() }
        val canResume = task.supportsRanges.get() && partFilePath.isNotBlank() && File(partFilePath).exists() && hasSegs
        if (!canResume) {
            task.downloadedBytes.set(0)
            synchronized(task.segsLock) { task.segments.clear() }
        }
        launchTask(appCtx, task, isResume = canResume)
    }

    fun cancel(context: Context, id: Int) {
        val appCtx = context.applicationContext
        if (id >= TORRENT_ID_BASE) {
            scope.launch {
                NanamiCore.torrentCancel(id - TORRENT_ID_BASE)
                torrentSnapshots = NanamiCore.torrentList()
                publishSnapshots()
            }
            return
        }
        var staleCustomUri = ""
        synchronized(tasksLock) {
            val t = tasks.firstOrNull { it.id == id } ?: return@synchronized
            t.cancelRequested.set(true)
            t.abortActiveConnections()
            if (t.processId.isNotBlank()) {
                runCatching { YoutubeDL.getInstance().destroyProcessById(t.processId) }
            }
            if (t.status != AndroidDownloadStatus.Completed && t.customDestUri.isNotBlank()) {
                staleCustomUri = t.customDestUri
                t.customDestUri = ""
            }
            if (t.status == AndroidDownloadStatus.Paused) {
                t.status = AndroidDownloadStatus.Canceled
                runCatching { if (t.partPath.isNotBlank()) File(t.partPath).delete() }
                runCatching { if (t.filePath.isNotBlank()) File(t.filePath).delete() }
            }
        }
        if (staleCustomUri.isNotBlank()) {
            runCatching { DocumentsContract.deleteDocument(appCtx.contentResolver, Uri.parse(staleCustomUri)) }
        }
        saveHistory(appCtx)
        publishSnapshots()
    }

    fun retry(context: Context, id: Int) {
        val appCtx = context.applicationContext
        if (id >= TORRENT_ID_BASE) {
            syncTorrentSeedingPolicy(appCtx)
            scope.launch {
                NanamiCore.torrentResume(id - TORRENT_ID_BASE)
                torrentSnapshots = NanamiCore.torrentList()
                publishSnapshots()
                ensureTorrentPollerRunning(appCtx)
            }
            return
        }
        val task = synchronized(tasksLock) { tasks.firstOrNull { it.id == id } } ?: return
        if (task.status == AndroidDownloadStatus.Connecting || task.status == AndroidDownloadStatus.Downloading) return
        val wasFailed = (task.status == AndroidDownloadStatus.Failed)
        task.errorMessage = ""
        if (task.fileMissing) {
            task.mediaUri = ""
            task.customDestUri = ""
        }
        if (task.ytFormat.isNotBlank()) {
            task.downloadedBytes.set(0)
            synchronized(task.segsLock) { task.segments.clear() }
            launchYouTubeTask(appCtx, task)
            return
        }
        val partFilePath = task.partPath.ifBlank { if (task.filePath.isNotBlank()) "${task.filePath}.part" else "" }
        task.partPath = partFilePath
        val hasSegs = synchronized(task.segsLock) { task.segments.isNotEmpty() }
        val canResume = wasFailed &&
            task.supportsRanges.get() &&
            hasSegs &&
            task.downloadedBytes.get() > 0L &&
            partFilePath.isNotBlank() &&
            File(partFilePath).exists()
        if (!canResume) {
            task.downloadedBytes.set(0)
            synchronized(task.segsLock) { task.segments.clear() }
        }
        launchTask(appCtx, task, isResume = canResume)
    }

    fun remove(context: Context, id: Int) {
        val appCtx = context.applicationContext
        if (id >= TORRENT_ID_BASE) {
            scope.launch {
                NanamiCore.torrentDelete(id - TORRENT_ID_BASE, false)
                torrentSnapshots = NanamiCore.torrentList()
                publishSnapshots()
            }
            return
        }
        var partToDelete = ""
        var staleCustomUri = ""
        synchronized(tasksLock) {
            val idx = tasks.indexOfFirst { it.id == id }
            if (idx >= 0) {
                val t = tasks[idx]
                t.cancelRequested.set(true)
                t.abortActiveConnections()
                if (t.processId.isNotBlank()) {
                    runCatching { YoutubeDL.getInstance().destroyProcessById(t.processId) }
                }
                if (t.status != AndroidDownloadStatus.Completed) {
                    partToDelete = t.partPath.ifBlank { if (t.filePath.isNotBlank()) "${t.filePath}.part" else "" }
                    if (t.customDestUri.isNotBlank()) staleCustomUri = t.customDestUri
                }
                tasks.removeAt(idx)
            }
        }
        if (partToDelete.isNotBlank()) runCatching { File(partToDelete).delete() }
        if (staleCustomUri.isNotBlank()) {
            runCatching { DocumentsContract.deleteDocument(appCtx.contentResolver, Uri.parse(staleCustomUri)) }
        }
        saveHistory(appCtx)
        publishSnapshots()
    }

    fun deleteFileAndRemove(context: Context, id: Int, permanent: Boolean) {
        val appCtx = context.applicationContext
        if (id >= TORRENT_ID_BASE) {
            scope.launch {
                NanamiCore.torrentDelete(id - TORRENT_ID_BASE, true)
                torrentSnapshots = NanamiCore.torrentList()
                publishSnapshots()
                withContext(Dispatchers.Main) {
                    Toast.makeText(context, "Deleted torrent files", Toast.LENGTH_SHORT).show()
                }
            }
            return
        }
        var filePath = ""
        var partPath = ""
        var mediaUri = ""
        synchronized(tasksLock) {
            val idx = tasks.indexOfFirst { it.id == id }
            if (idx >= 0) {
                val t = tasks[idx]
                t.cancelRequested.set(true)
                if (t.processId.isNotBlank()) {
                    runCatching { YoutubeDL.getInstance().destroyProcessById(t.processId) }
                }
                filePath = t.filePath
                partPath = t.partPath.ifBlank { if (t.filePath.isNotBlank()) "${t.filePath}.part" else "" }
                mediaUri = t.mediaUri
                tasks.removeAt(idx)
            }
        }
        saveHistory(appCtx)

        var movedToTrash = false
        if (mediaUri.isNotBlank()) {
            val uri = runCatching { Uri.parse(mediaUri) }.getOrNull()
            if (uri != null) {
                if (DocumentsContract.isDocumentUri(appCtx, uri)) {
                    runCatching { DocumentsContract.deleteDocument(appCtx.contentResolver, uri) }
                } else if (!permanent && Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                    val trashed = runCatching {
                        val cv = ContentValues().apply { put(MediaStore.MediaColumns.IS_TRASHED, 1) }
                        appCtx.contentResolver.update(uri, cv, null, null) > 0
                    }.getOrDefault(false)
                    if (trashed) {
                        movedToTrash = true
                    } else {
                        runCatching { appCtx.contentResolver.delete(uri, null, null) }
                    }
                } else {
                    runCatching { appCtx.contentResolver.delete(uri, null, null) }
                }
            }
        }
        if (partPath.isNotBlank()) {
            runCatching { File(partPath).delete() }
        }
        if (filePath.isNotBlank()) {
            runCatching { File(filePath).delete() }
        }
        publishSnapshots()
        Toast.makeText(
            context,
            when {
                permanent -> "Permanently deleted"
                movedToTrash -> "Moved to Trash"
                else -> "Deleted file"
            },
            Toast.LENGTH_SHORT
        ).show()
    }

    fun copyFilePath(context: Context, item: AndroidDownloadSnapshot) {
        val cm = context.getSystemService(Context.CLIPBOARD_SERVICE) as? ClipboardManager
        cm?.setPrimaryClip(ClipData.newPlainText("File path", item.displayPath))
        Toast.makeText(context, "Copied file path", Toast.LENGTH_SHORT).show()
    }

    fun clearFinished(context: Context) {
        val appCtx = context.applicationContext
        scope.launch {
            val current = NanamiCore.torrentList()
            current.forEach { t ->
                if ((t.status == 3 && !t.seeding) || t.status == 4 || t.status == 5) {
                    NanamiCore.torrentDelete(t.id, false)
                }
            }
            torrentSnapshots = NanamiCore.torrentList()
            publishSnapshots()
        }
        synchronized(tasksLock) {
            tasks.removeAll {
                it.status == AndroidDownloadStatus.Completed ||
                    it.status == AndroidDownloadStatus.Failed ||
                    it.status == AndroidDownloadStatus.Canceled
            }
        }
        saveHistory(appCtx)
        publishSnapshots()
    }

    fun openDownloadedFile(context: Context, item: AndroidDownloadSnapshot) {
        var file = if (item.filePath.isNotBlank()) File(item.filePath) else null
        if (item.fileMissing || ((file == null || !file.exists()) && item.mediaUri.isBlank())) {
            refreshPresence(context)
            Toast.makeText(context, "File was deleted from device", Toast.LENGTH_SHORT).show()
            return
        }
        if (file != null && file.isDirectory) {
            val largestFile = file.walkTopDown().filter { it.isFile && !it.name.startsWith(".") }.maxByOrNull { it.length() }
            if (largestFile != null) {
                file = largestFile
            } else {
                copyFilePath(context, item)
                Toast.makeText(context, "Saved folder path copied", Toast.LENGTH_SHORT).show()
                return
            }
        }
        val effectiveName = file?.name ?: item.filename
        val isApk = effectiveName.endsWith(".apk", ignoreCase = true)
        if (isApk && Build.VERSION.SDK_INT >= Build.VERSION_CODES.O && !context.packageManager.canRequestPackageInstalls()) {
            Toast.makeText(context, "Allow installing unknown apps for Nanami Browser, then tap Install again.", Toast.LENGTH_LONG).show()
            runCatching {
                context.startActivity(
                    Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES, Uri.parse("package:${context.packageName}"))
                        .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                )
            }
            return
        }
        runCatching {
            val uri = if (file != null && file.exists()) {
                FileProvider.getUriForFile(context, "${context.packageName}.fileprovider", file)
            } else {
                Uri.parse(item.mediaUri)
            }
            val mime = if (isApk) {
                "application/vnd.android.package-archive"
            } else if (item.isTorrent) {
                guessMime(effectiveName)
            } else {
                item.mimeType.ifBlank { guessMime(effectiveName) }
            }
            val intent = Intent(Intent.ACTION_VIEW).apply {
                setDataAndType(uri, mime)
                addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_ACTIVITY_NEW_TASK)
            }
            context.startActivity(intent)
        }.onFailure {
            Toast.makeText(context, "No app available to open ${item.filename}", Toast.LENGTH_SHORT).show()
        }
    }

    private fun claimOrSplitSegment(task: TaskRuntime, allowSplit: Boolean): SegmentRuntime? {
        synchronized(task.segsLock) {
            for (s in task.segments) {
                if (!s.done.get() && !s.active.get()) {
                    s.active.set(true)
                    return s
                }
            }
            if (!allowSplit || task.segments.size >= MAX_DYNAMIC_SEGMENTS) return null

            var donor: SegmentRuntime? = null
            var bestRem = 0L
            for (s in task.segments) {
                if (s.done.get()) continue
                val endVal = s.end.get()
                val cur = s.start + s.downloaded.get()
                if (endVal >= cur) {
                    val rem = endVal - cur + 1L
                    if (rem > bestRem) {
                        bestRem = rem
                        donor = s
                    }
                }
            }
            if (donor != null && bestRem >= MIN_TAIL_SPLIT_REMAINING * 2L) {
                val oldEnd = donor.end.get()
                val cur = donor.start + donor.downloaded.get()
                val splitPoint = cur + (oldEnd - cur) / 2L
                if (splitPoint > cur && splitPoint < oldEnd) {
                    donor.end.set(splitPoint)
                    val next = SegmentRuntime(splitPoint + 1L, oldEnd).apply {
                        active.set(true)
                    }
                    task.segments.add(next)
                    return next
                }
            }
            return null
        }
    }

    private fun launchTask(appCtx: Context, task: TaskRuntime, isResume: Boolean, isRecapture: Boolean = false) {
        scope.launch {
            var acquired = false
            for (w in 0 until 240) {
                if (task.running.compareAndSet(false, true)) {
                    acquired = true
                    break
                }
                delay(25L)
            }
            if (!acquired) return@launch
            try {
                runHttpTask(appCtx, task, isResume, isRecapture)
            } finally {
                task.running.set(false)
            }
        }
    }

    private suspend fun runHttpTask(appCtx: Context, task: TaskRuntime, isResumeInitial: Boolean, isRecapture: Boolean) {
            task.pauseRequested.set(false)
            task.cancelRequested.set(false)
            task.status = AndroidDownloadStatus.Connecting
            task.speedBytesPerSec = 0.0
            task.activeConnections.set(0)
            task.statusDetail = if (isRecapture) "Recaptured link, resuming..." else ""
            publishSnapshots()

            if (task.filePath.isBlank()) {
                val dlDir = appCtx.getExternalFilesDir(Environment.DIRECTORY_DOWNLOADS) ?: appCtx.cacheDir
                dlDir.mkdirs()
                val fresh = deduplicateFile(dlDir, sanitizeFilename(task.filename.ifBlank { guessFilenameFromUrl(task.url) }))
                task.filename = fresh.name
                task.filePath = fresh.absolutePath
                task.partPath = "${fresh.absolutePath}.part"
            } else if (task.partPath.isBlank()) {
                task.partPath = "${task.filePath}.part"
            }

            var isResume = isResumeInitial
            val singleNodePref = _singleNodeDownload.value
            if (isRecapture) {
                val hasSegs = synchronized(task.segsLock) { task.segments.isNotEmpty() }
                val partExists = task.partPath.isNotBlank() && File(task.partPath).exists()
                val wantResume = partExists && hasSegs && task.downloadedBytes.get() > 0L
                if (wantResume) {
                    val probe = probeUrl(task.url, task.userAgent, task.cookieHeader)
                    if (task.cancelRequested.get()) {
                        task.status = AndroidDownloadStatus.Canceled
                        publishSnapshots()
                        return
                    }
                    val existingTotal = task.totalBytes.get()
                    val sizeMatches = probe.contentLength <= 0L || existingTotal <= 0L || probe.contentLength == existingTotal
                    if (probe.supportsRanges && sizeMatches) {
                        task.finalUrl = probe.finalUrl
                        task.supportsRanges.set(true)
                        if (existingTotal <= 0L && probe.contentLength > 0L) task.totalBytes.set(probe.contentLength)
                        isResume = true
                        saveHistory(appCtx)
                    } else {
                        task.downloadedBytes.set(0L)
                        task.totalBytes.set(0L)
                        synchronized(task.segsLock) { task.segments.clear() }
                        isResume = false
                    }
                } else {
                    task.downloadedBytes.set(0L)
                    task.totalBytes.set(0L)
                    synchronized(task.segsLock) { task.segments.clear() }
                    isResume = false
                }
            }

            val hasExistingSegs = synchronized(task.segsLock) { task.segments.isNotEmpty() }
            val useSingleFresh = !isResume && singleNodePref
            if (!isResume || !hasExistingSegs) {
                if (useSingleFresh) {
                    task.finalUrl = task.url
                    task.supportsRanges.set(false)
                    task.downloadedBytes.set(0L)
                    task.statusDetail = "Single node"
                } else {
                    val probe = probeUrl(task.url, task.userAgent, task.cookieHeader)
                    if (task.cancelRequested.get()) {
                        task.status = AndroidDownloadStatus.Canceled
                        publishSnapshots()
                        return
                    }
                    task.finalUrl = probe.finalUrl
                    task.supportsRanges.set(probe.supportsRanges)
                    if (probe.contentLength > 0) task.totalBytes.set(probe.contentLength)
                    if (probe.dispFilename.isNotBlank() && !isRecapture && !task.hasCustomFilename && task.customDestUri.isBlank()) {
                        val dlDir = appCtx.getExternalFilesDir(Environment.DIRECTORY_DOWNLOADS) ?: appCtx.cacheDir
                        val fresh = deduplicateFile(dlDir, sanitizeFilename(probe.dispFilename))
                        task.filename = fresh.name
                        task.filePath = fresh.absolutePath
                        task.partPath = "${fresh.absolutePath}.part"
                        task.mimeType = guessMime(fresh.name)
                    }
                }

                val total = task.totalBytes.get()
                val segCount = if (!useSingleFresh && task.supportsRanges.get() && total >= MIN_SPLIT_SIZE) DEFAULT_SEGMENTS else 1
                synchronized(task.segsLock) {
                    task.segments.clear()
                    if (segCount > 1) {
                        val chunk = total / segCount
                        for (i in 0 until segCount) {
                            val start = i * chunk
                            val end = if (i == segCount - 1) total - 1 else (i + 1) * chunk - 1
                            task.segments.add(SegmentRuntime(start, end))
                        }
                    } else {
                        task.segments.add(SegmentRuntime(0, if (!useSingleFresh && total > 0) total - 1 else -1L))
                    }
                }

                val partFile = File(task.partPath)
                runCatching {
                    RandomAccessFile(partFile, "rw").use { raf ->
                        raf.setLength(if (!useSingleFresh && total > 0) total else 0L)
                    }
                }.onFailure {
                    task.errorMessage = "Could not create file"
                    task.status = AndroidDownloadStatus.Failed
                    publishSnapshots()
                    return
                }
                saveHistory(appCtx)
            } else {
                task.statusDetail = if (singleNodePref) "Single node" else ""
                synchronized(task.segsLock) {
                    task.segments.forEach { it.active.set(false) }
                }
            }

            task.status = AndroidDownloadStatus.Downloading
            publishSnapshots()

            val anyFailed = AtomicBoolean(false)
            val rangeRejected = AtomicBoolean(false)
            val doneSampling = AtomicBoolean(false)

            val meterJob = scope.launch {
                var prevBytes = task.downloadedBytes.get()
                var prevTime = System.nanoTime()
                var ticks = 0
                while (!doneSampling.get()) {
                    delay(250)
                    if (doneSampling.get()) break
                    val now = System.nanoTime()
                    val secs = (now - prevTime) / 1_000_000_000.0
                    val cur = task.downloadedBytes.get()
                    if (secs > 0.05) {
                        val delta = (cur - prevBytes).coerceAtLeast(0L)
                        val inst = delta / secs
                        task.speedBytesPerSec = if (task.speedBytesPerSec <= 0.1) inst else (task.speedBytesPerSec * 0.65 + inst * 0.35)
                        prevBytes = cur
                        prevTime = now
                    }
                    if (++ticks % 8 == 0) {
                        saveHistory(appCtx)
                    }
                    publishSnapshots()
                }
            }

            var forceSingleFallback = useSingleFresh
            var attemptSingleFallback = false
            do {
                if (attemptSingleFallback) {
                    attemptSingleFallback = false
                    forceSingleFallback = true
                    rangeRejected.set(false)
                    anyFailed.set(false)
                    task.supportsRanges.set(false)
                    task.downloadedBytes.set(0)
                    task.statusDetail = "Single stream"
                    synchronized(task.segsLock) {
                        task.segments.clear()
                        task.segments.add(SegmentRuntime(0, -1L))
                    }
                    runCatching {
                        RandomAccessFile(File(task.partPath), "rw").use { raf ->
                            raf.setLength(0L)
                        }
                    }
                }

                val initialSegCount = synchronized(task.segsLock) { task.segments.size }
                val multiSegment = initialSegCount > 1 && !forceSingleFallback
                val allowSplit = multiSegment && !singleNodePref
                val workerCount = if (allowSplit) DEFAULT_SEGMENTS else 1
                val partFile = File(task.partPath)

                val jobs = (0 until workerCount).map { workerIdx ->
                    scope.async(Dispatchers.IO) {
                        if (allowSplit && workerIdx > 0) {
                            val staggerMs = workerIdx * 60L
                            var slept = 0L
                            while (slept < staggerMs && !task.cancelRequested.get() && !task.pauseRequested.get() && !rangeRejected.get()) {
                                delay(20L)
                                slept += 20L
                            }
                        }

                        while (!task.cancelRequested.get() && !task.pauseRequested.get() && !rangeRejected.get()) {
                            val seg = claimOrSplitSegment(task, allowSplit = allowSplit) ?: break
                            task.activeConnections.incrementAndGet()
                            var segOk = false
                            try {
                                val maxConsecutiveFailures = 4
                                val maxTotalAttempts = 12
                                var consecutiveFailures = 0
                                var totalAttempts = 0

                                while (totalAttempts < maxTotalAttempts && consecutiveFailures < maxConsecutiveFailures) {
                                    if (task.cancelRequested.get() || task.pauseRequested.get() || rangeRejected.get()) break
                                    val checkEnd = seg.end.get()
                                    if (checkEnd >= seg.start && seg.start + seg.downloaded.get() > checkEnd) {
                                        seg.done.set(true)
                                        segOk = true
                                        break
                                    }
                                    if (totalAttempts > 0) {
                                        val delayMs = (700L * consecutiveFailures.coerceAtLeast(1)).coerceAtMost(4000L)
                                        var slept = 0L
                                        while (slept < delayMs && !task.cancelRequested.get() && !task.pauseRequested.get() && !rangeRejected.get()) {
                                            delay(100L)
                                            slept += 100L
                                        }
                                        if (task.cancelRequested.get() || task.pauseRequested.get() || rangeRejected.get()) break
                                    }
                                    totalAttempts++
                                    val beforeAttempt = seg.downloaded.get()
                                    var attemptOk = false
                                    var conn: HttpURLConnection? = null
                                    try {
                                        val curEnd = seg.end.get()
                                        var resumePos = seg.start + seg.downloaded.get()
                                        val sentRange = multiSegment || (task.supportsRanges.get() && seg.downloaded.get() > 0)
                                        val reqRange = if (sentRange) {
                                            if (curEnd >= seg.start) "bytes=$resumePos-$curEnd" else "bytes=$resumePos-"
                                        } else null

                                        conn = openFollowingRedirects(
                                            urlStr = task.finalUrl,
                                            userAgent = task.userAgent,
                                            cookieHeader = task.cookieHeader,
                                            rangeHeader = reqRange
                                        )
                                        task.activeConns.add(conn)
                                        val code = conn.responseCode
                                        val statusOk = if (multiSegment) (code == 206) else (code in 200..299)
                                        if (multiSegment && !statusOk) {
                                            val isTransient = (code == 429 || code == 500 || code == 502 || code == 503 || code == 504)
                                            if (!isTransient) {
                                                rangeRejected.set(true)
                                            }
                                        }
                                        if (statusOk) {
                                            var restartedFromZero = false
                                            if (!multiSegment && sentRange && code == 200) {
                                                restartedFromZero = true
                                                resumePos = 0L
                                                seg.downloaded.set(0L)
                                                task.downloadedBytes.set(0L)
                                            }
                                            if (!multiSegment) {
                                                val cl = conn.contentLengthLong
                                                if (code == 200 && (task.totalBytes.get() <= 0 || restartedFromZero || forceSingleFallback)) {
                                                    if (cl > 0) task.totalBytes.set(cl)
                                                } else if (code == 206 && task.totalBytes.get() <= 0) {
                                                    val crTotal = conn.getHeaderField("Content-Range").orEmpty()
                                                        .substringAfter('/', "").trim().toLongOrNull() ?: -1L
                                                    if (crTotal > 0) {
                                                        task.totalBytes.set(crTotal)
                                                    } else if (cl > 0) {
                                                        task.totalBytes.set(resumePos + cl)
                                                    }
                                                }
                                                if (useSingleFresh && code == 200) {
                                                    val ar = conn.getHeaderField("Accept-Ranges").orEmpty().lowercase()
                                                    if (ar.contains("bytes")) {
                                                        task.supportsRanges.set(true)
                                                    }
                                                }
                                            }
                                            val buf = ByteArray(IO_BUFFER_BYTES)
                                            RandomAccessFile(partFile, "rw").use { raf ->
                                                if (restartedFromZero) raf.setLength(0L)
                                                raf.seek(resumePos)
                                                attemptOk = true
                                                conn.inputStream.use { input ->
                                                    while (!task.cancelRequested.get() && !task.pauseRequested.get() && !rangeRejected.get()) {
                                                        val n = input.read(buf)
                                                        if (n <= 0) break
                                                        val targetEnd = seg.end.get()
                                                        var toWrite = n
                                                        var hitSplitEnd = false
                                                        if (targetEnd >= seg.start) {
                                                            val writtenSoFar = seg.start + seg.downloaded.get()
                                                            if (writtenSoFar > targetEnd) {
                                                                hitSplitEnd = true
                                                                break
                                                            }
                                                            val rem = targetEnd - writtenSoFar + 1L
                                                            if (n.toLong() > rem) {
                                                                toWrite = rem.toInt()
                                                                hitSplitEnd = true
                                                            }
                                                        }
                                                        if (toWrite > 0) {
                                                            raf.write(buf, 0, toWrite)
                                                            seg.downloaded.addAndGet(toWrite.toLong())
                                                            task.downloadedBytes.addAndGet(toWrite.toLong())
                                                        }
                                                        if (hitSplitEnd) break
                                                    }
                                                }
                                            }
                                            val liveEnd = seg.end.get()
                                            if (liveEnd >= seg.start && seg.start + seg.downloaded.get() > liveEnd) {
                                                seg.done.set(true)
                                                attemptOk = true
                                            } else if (attemptOk && !task.cancelRequested.get() && !task.pauseRequested.get() && !rangeRejected.get()) {
                                                if (liveEnd >= seg.start) {
                                                    attemptOk = false
                                                } else if (!multiSegment && task.totalBytes.get() > 0 && task.downloadedBytes.get() < task.totalBytes.get()) {
                                                    attemptOk = false
                                                } else {
                                                    seg.done.set(true)
                                                }
                                            }
                                        }
                                    } catch (_: Throwable) {
                                        attemptOk = false
                                    } finally {
                                        if (conn != null) {
                                            task.activeConns.remove(conn)
                                            conn.disconnect()
                                        }
                                    }

                                    if (attemptOk) {
                                        segOk = true
                                        break
                                    }
                                    if (rangeRejected.get() || task.cancelRequested.get() || task.pauseRequested.get()) break
                                    if (!multiSegment && !task.supportsRanges.get() && seg.downloaded.get() > 0L) break

                                    val gained = seg.downloaded.get() - beforeAttempt
                                    if (gained > 0L) {
                                        consecutiveFailures = 1
                                    } else {
                                        consecutiveFailures++
                                    }
                                }

                                if (!segOk && !task.cancelRequested.get() && !task.pauseRequested.get()) {
                                    anyFailed.set(true)
                                    break
                                }
                            } finally {
                                seg.active.set(false)
                                task.activeConnections.decrementAndGet()
                            }
                        }
                    }
                }

                jobs.awaitAll()
                val shouldFallback = multiSegment && !forceSingleFallback &&
                    !task.cancelRequested.get() && !task.pauseRequested.get() &&
                    ((rangeRejected.get() && task.downloadedBytes.get() < MAX_FALLBACK_DISCARD_BYTES) ||
                        (anyFailed.get() && task.downloadedBytes.get() == 0L))
                if (shouldFallback) {
                    attemptSingleFallback = true
                }
            } while (attemptSingleFallback)

            doneSampling.set(true)
            meterJob.cancel()
            task.speedBytesPerSec = 0.0
            task.activeConnections.set(0)
            task.statusDetail = ""

            val expectedTotal = task.totalBytes.get()
            val actualDl = task.downloadedBytes.get()
            val allSegsDone = synchronized(task.segsLock) {
                task.segments.isNotEmpty() && task.segments.all { s ->
                    val endVal = s.end.get()
                    s.done.get() || (endVal >= s.start && s.start + s.downloaded.get() > endVal)
                }
            }
            val totalIncomplete = !allSegsDone || (expectedTotal > 0 && actualDl < expectedTotal)
            if (allSegsDone && (expectedTotal <= 0 || actualDl >= expectedTotal)) {
                anyFailed.set(false)
            }

            when {
                task.cancelRequested.get() -> {
                    task.status = AndroidDownloadStatus.Canceled
                    runCatching { if (task.partPath.isNotBlank()) File(task.partPath).delete() }
                    runCatching { if (task.filePath.isNotBlank()) File(task.filePath).delete() }
                }
                task.pauseRequested.get() -> {
                    task.status = AndroidDownloadStatus.Paused
                }
                anyFailed.get() || totalIncomplete -> {
                    if (task.errorMessage.isBlank()) {
                        task.errorMessage = if (totalIncomplete && !anyFailed.get()) "Download incomplete" else "Network interrupted"
                    }
                    task.status = AndroidDownloadStatus.Failed
                }
                else -> {
                    val partFile = File(task.partPath)
                    val finalFile = File(task.filePath)
                    val finalized = if (partFile.exists()) {
                        if (finalFile.exists()) finalFile.delete()
                        partFile.renameTo(finalFile) || runCatching {
                            partFile.copyTo(finalFile, overwrite = true)
                            partFile.delete()
                            true
                        }.getOrDefault(false)
                    } else {
                        finalFile.exists()
                    }
                    if (!finalized) {
                        task.errorMessage = "Could not finalize file"
                        task.status = AndroidDownloadStatus.Failed
                    } else {
                        if (task.totalBytes.get() <= 0 && actualDl > 0) task.totalBytes.set(actualDl)
                        task.fileMissing = false
                        task.status = AndroidDownloadStatus.Completed
                        // Export to explicitly chosen SAF file, custom Downloads folder, or public Android Downloads
                        if (task.filePath.isNotBlank()) {
                            val srcFile = File(task.filePath)
                            val isApkFile = task.filename.endsWith(".apk", ignoreCase = true)
                            exportCompletedTaskFile(appCtx, task, srcFile, isApkFile)
                        }
                    }
                }
            }

            saveHistory(appCtx)
            publishSnapshots()

            if (task.status == AndroidDownloadStatus.Completed && task.autoOpenWhenDone) {
                val snap = _downloads.value.firstOrNull { it.id == task.id }
                if (snap != null) {
                    withContext(Dispatchers.Main) {
                        openDownloadedFile(appCtx, snap)
                    }
                }
            }
    }

    private fun exportCompletedTaskFile(appCtx: Context, task: TaskRuntime, srcFile: File, isApkFile: Boolean) {
        if (!srcFile.exists()) return
        if (task.customDestUri.isNotBlank()) {
            val copied = exportToCustomUri(appCtx, srcFile, task.customDestUri)
            if (copied) {
                task.mediaUri = task.customDestUri
                if (!isApkFile) {
                    runCatching { srcFile.delete() }
                    task.filePath = ""
                }
                return
            }
        }
        if (isApkFile) return
        val customTree = _customDownloadTreeUri.value
        val exportedUri = if (customTree.isNotBlank()) {
            exportToSafTree(appCtx, customTree, srcFile, task.filename, task.mimeType)
                .ifBlank { exportToPublicDownloads(appCtx, srcFile, task.filename, task.mimeType) }
        } else {
            exportToPublicDownloads(appCtx, srcFile, task.filename, task.mimeType)
        }
        task.mediaUri = exportedUri
        if (exportedUri.isNotBlank() && Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            runCatching { srcFile.delete() }
            task.filePath = ""
        }
    }

    private fun exportToCustomUri(context: Context, src: File, destUriStr: String): Boolean {
        if (!src.exists() || destUriStr.isBlank()) return false
        return runCatching {
            val uri = Uri.parse(destUriStr)
            val out = context.contentResolver.openOutputStream(uri, "w") ?: return false
            out.use { o -> src.inputStream().use { inp -> inp.copyTo(o) } }
            true
        }.getOrDefault(false)
    }

    private fun exportToSafTree(context: Context, treeUriStr: String, src: File, filename: String, mimeType: String): String {
        if (!src.exists() || treeUriStr.isBlank()) return ""
        var docUri: Uri? = null
        return try {
            val treeUri = Uri.parse(treeUriStr)
            val parentDocId = DocumentsContract.getTreeDocumentId(treeUri)
            val parentDocUri = DocumentsContract.buildDocumentUriUsingTree(treeUri, parentDocId)
            docUri = DocumentsContract.createDocument(
                context.contentResolver,
                parentDocUri,
                mimeType.ifBlank { "application/octet-stream" },
                filename
            ) ?: return ""
            val out = context.contentResolver.openOutputStream(docUri, "w")
                ?: throw IllegalStateException("Null SAF output stream")
            out.use { o -> src.inputStream().use { inp -> inp.copyTo(o) } }
            docUri.toString()
        } catch (_: Throwable) {
            if (docUri != null) {
                runCatching { DocumentsContract.deleteDocument(context.contentResolver, docUri) }
            }
            ""
        }
    }

    private fun exportToPublicDownloads(context: Context, src: File, filename: String, mimeType: String): String {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.Q || !src.exists()) return ""
        val resolver = context.contentResolver
        var uri: Uri? = null
        return try {
            val values = ContentValues().apply {
                put(MediaStore.Downloads.DISPLAY_NAME, filename)
                put(MediaStore.Downloads.MIME_TYPE, mimeType.ifBlank { "application/octet-stream" })
                put(MediaStore.Downloads.IS_PENDING, 1)
            }
            uri = resolver.insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, values) ?: return ""
            val out = resolver.openOutputStream(uri) ?: throw IllegalStateException("Null MediaStore output stream")
            out.use { o -> src.inputStream().use { inp -> inp.copyTo(o) } }
            values.clear()
            values.put(MediaStore.Downloads.IS_PENDING, 0)
            resolver.update(uri, values, null, null)
            uri.toString()
        } catch (_: Throwable) {
            if (uri != null) {
                runCatching { resolver.delete(uri, null, null) }
            }
            ""
        }
    }

    private data class ProbeResult(
        val finalUrl: String,
        val dispFilename: String,
        val contentLength: Long,
        val supportsRanges: Boolean
    )

    private fun urlOriginKey(urlStr: String): String {
        val u = runCatching { URL(urlStr) }.getOrNull() ?: return ""
        val port = if (u.port >= 0) u.port else u.defaultPort
        return "${u.protocol.lowercase()}://${u.host.lowercase()}:$port"
    }

    private fun openFollowingRedirects(
        urlStr: String,
        userAgent: String,
        cookieHeader: String,
        rangeHeader: String?
    ): HttpURLConnection {
        val initialOrigin = urlOriginKey(urlStr)
        var current = urlStr
        fun buildConn(targetUrl: String): HttpURLConnection {
            val sameOrigin = initialOrigin.isNotEmpty() && urlOriginKey(targetUrl) == initialOrigin
            return (URL(targetUrl).openConnection() as HttpURLConnection).apply {
                instanceFollowRedirects = false
                connectTimeout = 15000
                readTimeout = 45000
                setRequestProperty("User-Agent", userAgent)
                if (sameOrigin && cookieHeader.isNotBlank()) setRequestProperty("Cookie", cookieHeader)
                if (!rangeHeader.isNullOrBlank()) setRequestProperty("Range", rangeHeader)
            }
        }
        repeat(8) {
            val conn = buildConn(current)
            val code = conn.responseCode
            if (code in 300..399) {
                val loc = conn.getHeaderField("Location")
                if (loc.isNullOrBlank()) return conn
                conn.disconnect()
                current = URL(URL(current), loc).toString()
            } else {
                return conn
            }
        }
        return buildConn(current)
    }

    private fun probeUrl(url: String, userAgent: String, cookieHeader: String): ProbeResult {
        var conn: HttpURLConnection? = null
        return try {
            conn = openFollowingRedirects(url, userAgent, cookieHeader, "bytes=0-0")
            val finalUrl = conn.url?.toString() ?: url
            val code = conn.responseCode
            val disp = parseContentDisposition(conn.getHeaderField("Content-Disposition").orEmpty())
            when {
                code == 206 -> {
                    val cr = conn.getHeaderField("Content-Range").orEmpty()
                    val total = cr.substringAfter('/', "").trim().toLongOrNull() ?: -1L
                    ProbeResult(finalUrl, disp, total, true)
                }
                code in 200..299 -> {
                    val cl = conn.contentLengthLong
                    val ar = conn.getHeaderField("Accept-Ranges").orEmpty().lowercase().contains("bytes")
                    ProbeResult(finalUrl, disp, cl, ar)
                }
                else -> ProbeResult(finalUrl, disp, -1L, false)
            }
        } catch (_: Throwable) {
            ProbeResult(url, "", -1L, false)
        } finally {
            conn?.disconnect()
        }
    }

    private fun parseContentDisposition(header: String): String {
        val starIdx = header.indexOf("filename*=", ignoreCase = true)
        if (starIdx >= 0) {
            val rawStar = header.substring(starIdx + 10).trim().substringBefore(";").trim().trim('"')
            val firstTick = rawStar.indexOf('\'')
            val secondTick = if (firstTick >= 0) rawStar.indexOf('\'', firstTick + 1) else -1
            val encoded = if (secondTick >= 0) rawStar.substring(secondTick + 1) else rawStar
            val decoded = runCatching { URLDecoder.decode(encoded, "UTF-8") }.getOrDefault(encoded).trim()
            if (decoded.isNotEmpty()) return decoded
        }
        val idx = header.indexOf("filename=", ignoreCase = true)
        if (idx < 0) return ""
        val rest = header.substring(idx + 9).trim()
        return if (rest.startsWith("\"")) {
            rest.substring(1).substringBefore("\"")
        } else {
            rest.substringBefore(";").trim()
        }
    }

    private fun sanitizeFilename(raw: String): String {
        val cleaned = raw.replace(Regex("[\\\\/:*?\"<>|\\p{Cntrl}]"), "_").trim(' ', '.')
        return cleaned.ifBlank { "download.bin" }.take(120)
    }

    private fun guessFilenameFromUrl(url: String): String {
        val clean = url.substringBefore('?').substringBefore('#')
        val tail = clean.substringAfterLast('/')
        val decoded = runCatching { URLDecoder.decode(tail, "UTF-8") }.getOrDefault(tail)
        return if (decoded.isNotBlank() && decoded.contains('.')) decoded else "download.bin"
    }

    private fun deduplicateFile(dir: File, name: String): File {
        fun isFree(f: File) = !f.exists() && !File("${f.absolutePath}.part").exists()
        var cand = File(dir, name)
        if (isFree(cand)) return cand
        val dot = name.lastIndexOf('.')
        val base = if (dot > 0) name.substring(0, dot) else name
        val ext = if (dot > 0) name.substring(dot) else ""
        for (i in 1..999) {
            cand = File(dir, "$base ($i)$ext")
            if (isFree(cand)) return cand
        }
        return File(dir, name)
    }

    private fun guessMime(name: String): String {
        if (name.endsWith(".apk", ignoreCase = true)) return "application/vnd.android.package-archive"
        val ext = name.substringAfterLast('.', "").lowercase()
        return MimeTypeMap.getSingleton().getMimeTypeFromExtension(ext) ?: "application/octet-stream"
    }
}
