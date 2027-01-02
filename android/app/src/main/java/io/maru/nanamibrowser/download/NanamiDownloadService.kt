package io.maru.nanamibrowser.download

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.Context
import android.content.Intent
import android.content.pm.ServiceInfo
import android.os.Build
import android.os.IBinder
import androidx.core.app.NotificationCompat
import androidx.core.app.ServiceCompat
import androidx.core.content.ContextCompat
import io.maru.nanamibrowser.MainActivity
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.flow.collectLatest
import kotlinx.coroutines.launch

class NanamiDownloadService : Service() {

    private val serviceScope = CoroutineScope(SupervisorJob() + Dispatchers.Default)
    private var collectorStarted = false

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onCreate() {
        super.onCreate()
        ensureChannel()
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        if (intent?.action == ACTION_STOP_ALL) {
            NanamiDownloadManager.pauseAllActive(applicationContext)
            stopSelfCleanly()
            return START_NOT_STICKY
        }

        val current = NanamiDownloadManager.downloads.value
        val active = current.filter {
            it.status == AndroidDownloadStatus.Connecting ||
                it.status == AndroidDownloadStatus.Downloading ||
                it.isSeeding
        }
        val notif = buildNotification(active)
        val fgOk = runCatching {
            val fgsType = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
                ServiceInfo.FOREGROUND_SERVICE_TYPE_DATA_SYNC
            } else {
                0
            }
            ServiceCompat.startForeground(this, NOTIF_ID, notif, fgsType)
            true
        }.getOrDefault(false)

        if (!fgOk || active.isEmpty()) {
            stopSelfCleanly()
            return START_NOT_STICKY
        }

        if (!collectorStarted) {
            collectorStarted = true
            serviceScope.launch {
                var lastUpdateMs = 0L
                NanamiDownloadManager.downloads.collectLatest { list ->
                    val running = list.filter {
                        it.status == AndroidDownloadStatus.Connecting ||
                            it.status == AndroidDownloadStatus.Downloading ||
                            it.isSeeding
                    }
                    if (running.isEmpty()) {
                        stopSelfCleanly()
                        return@collectLatest
                    }
                    val now = System.currentTimeMillis()
                    if (now - lastUpdateMs >= 450L) {
                        lastUpdateMs = now
                        val nm = getSystemService(Context.NOTIFICATION_SERVICE) as? NotificationManager
                        nm?.notify(NOTIF_ID, buildNotification(running))
                    }
                }
            }
        }
        return START_NOT_STICKY
    }

    override fun onTimeout(startId: Int, fgsType: Int) {
        // Android 15+ enforces a 6-hour dataSync FGS limit; pause cleanly instead of crashing
        NanamiDownloadManager.pauseAllActive(applicationContext)
        stopSelfCleanly()
    }

    override fun onTaskRemoved(rootIntent: Intent?) {
        // Keep active downloads running even if browser windows are closed/swiped away
        super.onTaskRemoved(rootIntent)
    }

    override fun onDestroy() {
        NanamiDownloadManager.onServiceStopped()
        serviceScope.cancel()
        super.onDestroy()
    }

    private fun stopSelfCleanly() {
        NanamiDownloadManager.onServiceStopped()
        runCatching { ServiceCompat.stopForeground(this, ServiceCompat.STOP_FOREGROUND_REMOVE) }
        stopSelf()
    }

    private fun ensureChannel() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            val nm = getSystemService(Context.NOTIFICATION_SERVICE) as? NotificationManager ?: return
            if (nm.getNotificationChannel(CHANNEL_ID) == null) {
                val ch = NotificationChannel(
                    CHANNEL_ID,
                    "Downloads",
                    NotificationManager.IMPORTANCE_LOW
                ).apply {
                    description = "Active Nanami Browser downloads running in the background"
                    setShowBadge(false)
                }
                nm.createNotificationChannel(ch)
            }
        }
    }

    private fun buildNotification(active: List<AndroidDownloadSnapshot>): Notification {
        val openIntent = Intent(this, MainActivity::class.java).apply {
            addFlags(Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_SINGLE_TOP)
        }
        val openPi = PendingIntent.getActivity(
            this,
            100,
            openIntent,
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE
        )

        val stopIntent = Intent(this, NanamiDownloadService::class.java).apply {
            action = ACTION_STOP_ALL
        }
        val stopPi = PendingIntent.getService(
            this,
            101,
            stopIntent,
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE
        )

        val primary = active.firstOrNull()
        val title = when {
            active.isEmpty() -> "Nanami Downloads"
            active.size == 1 && primary != null -> {
                if (primary.isSeeding) "Seeding ${primary.filename}" else "Downloading ${primary.filename}"
            }
            else -> "Downloading ${active.size} files"
        }

        val totalSum = active.filter { !it.isSeeding && it.totalBytes > 0L }.sumOf { it.totalBytes }
        val dlSum = active.filter { !it.isSeeding && it.totalBytes > 0L }.sumOf { it.downloadedBytes }
        val speedSum = active.filter { !it.isSeeding }.sumOf { it.speedBytesPerSec }
        val pct = if (totalSum > 0L) ((dlSum * 100L) / totalSum).toInt().coerceIn(0, 100) else -1

        val speedStr = when {
            speedSum >= 1024.0 * 1024.0 -> String.format("%.1f MB/s", speedSum / (1024.0 * 1024.0))
            speedSum >= 1024.0 -> String.format("%.0f KB/s", speedSum / 1024.0)
            else -> ""
        }
        val subText = buildString {
            if (primary != null && primary.isSeeding && active.size == 1) {
                append("Seeding on Wi-Fi")
            } else {
                if (pct >= 0) append("$pct%")
                else append("In progress")
                if (speedStr.isNotEmpty()) append("  •  $speedStr")
            }
        }

        val builder = NotificationCompat.Builder(this, CHANNEL_ID)
            .setSmallIcon(android.R.drawable.stat_sys_download)
            .setContentTitle(title)
            .setContentText(subText)
            .setOngoing(true)
            .setOnlyAlertOnce(true)
            .setSilent(true)
            .setPriority(NotificationCompat.PRIORITY_LOW)
            .setContentIntent(openPi)
            .addAction(0, "Stop all", stopPi)

        if (pct >= 0) {
            builder.setProgress(100, pct, false)
        } else {
            builder.setProgress(0, 0, true)
        }
        return builder.build()
    }

    companion object {
        private const val CHANNEL_ID = "nanami_downloads_bg"
        private const val NOTIF_ID = 4201
        private const val ACTION_SYNC = "io.maru.nanamibrowser.action.DOWNLOAD_SYNC"
        private const val ACTION_STOP_ALL = "io.maru.nanamibrowser.action.DOWNLOAD_STOP_ALL"

        fun syncRunningState(context: Context, active: Boolean) {
            val appCtx = context.applicationContext
            if (active) {
                val ok = runCatching {
                    val intent = Intent(appCtx, NanamiDownloadService::class.java).apply {
                        action = ACTION_SYNC
                    }
                    ContextCompat.startForegroundService(appCtx, intent)
                    true
                }.getOrDefault(false)
                if (!ok) NanamiDownloadManager.onServiceStopped()
            } else {
                NanamiDownloadManager.onServiceStopped()
                runCatching {
                    appCtx.stopService(Intent(appCtx, NanamiDownloadService::class.java))
                }
            }
        }
    }
}
