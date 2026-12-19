package io.maru.nanamibrowser

import android.app.ActivityManager
import android.app.SearchManager
import android.content.Intent
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.provider.Settings
import androidx.activity.ComponentActivity
import androidx.activity.SystemBarStyle
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.darkColorScheme
import androidx.compose.ui.graphics.Color
import io.maru.nanamibrowser.ui.NanamiBrowserScreen

class MainActivity : ComponentActivity() {

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        enableEdgeToEdge(
            statusBarStyle = SystemBarStyle.dark(android.graphics.Color.parseColor("#0A0A0D")),
            navigationBarStyle = SystemBarStyle.dark(android.graphics.Color.parseColor("#0A0A0D"))
        )

        val initialUrl = extractInitialUrl(intent)

        setContent {
            MaterialTheme(
                colorScheme = darkColorScheme(
                    primary = Color(0xFF10B981),
                    background = Color(0xFF0A0A0D),
                    surface = Color(0xFF121218)
                )
            ) {
                NanamiBrowserScreen(
                    initialUrl = initialUrl,
                    onOpenNewWindow = { targetUrl -> openNewWindow(targetUrl) },
                    onOpenDefaultSettings = { openDefaultBrowserSettings() },
                    onTitleChanged = { title -> updateRecentsTitle(title) }
                )
            }
        }
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        val incomingUrl = extractInitialUrl(intent)
        if (!incomingUrl.isNullOrBlank()) {
            openNewWindow(incomingUrl)
        }
    }

    private fun extractInitialUrl(intent: Intent?): String? {
        if (intent == null) return null
        val extraUrl = intent.getStringExtra(EXTRA_URL)
        if (!extraUrl.isNullOrBlank()) return extraUrl

        return when (intent.action) {
            Intent.ACTION_VIEW -> intent.dataString
            Intent.ACTION_WEB_SEARCH -> intent.getStringExtra(SearchManager.QUERY)
            else -> null
        }
    }

    private fun openNewWindow(url: String?) {
        val intent = Intent(this, MainActivity::class.java).apply {
            addFlags(Intent.FLAG_ACTIVITY_NEW_DOCUMENT or Intent.FLAG_ACTIVITY_MULTIPLE_TASK)
            if (!url.isNullOrBlank()) {
                data = Uri.parse(url)
                putExtra(EXTRA_URL, url)
            }
        }
        startActivity(intent)
    }

    private fun openDefaultBrowserSettings() {
        val intent = Intent(Settings.ACTION_MANAGE_DEFAULT_APPS_SETTINGS)
        runCatching { startActivity(intent) }.onFailure {
            runCatching { startActivity(Intent(Settings.ACTION_SETTINGS)) }
        }
    }

    @Suppress("DEPRECATION")
    private fun updateRecentsTitle(title: String) {
        val label = title.ifBlank { "Nanami Browser" }
        val desc = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            ActivityManager.TaskDescription.Builder()
                .setLabel(label)
                .setPrimaryColor(android.graphics.Color.parseColor("#0A0A0D"))
                .build()
        } else {
            ActivityManager.TaskDescription(label)
        }
        setTaskDescription(desc)
    }

    companion object {
        const val EXTRA_URL = "io.maru.nanamibrowser.EXTRA_URL"
    }
}
