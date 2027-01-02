package io.maru.nanamibrowser

import android.app.ActivityManager
import android.app.SearchManager
import android.content.Context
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
import androidx.compose.material3.Typography
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.Font
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import io.maru.nanamibrowser.ui.NanamiBrowserScreen

private val NanamiFontFamily = FontFamily(
    Font(R.font.plus_jakarta_sans_regular, FontWeight.Normal),
    Font(R.font.plus_jakarta_sans_medium, FontWeight.Medium),
    Font(R.font.plus_jakarta_sans_semibold, FontWeight.SemiBold),
    Font(R.font.plus_jakarta_sans_bold, FontWeight.Bold)
)

private val NanamiTypography = Typography().let { base ->
    base.copy(
        displayLarge = base.displayLarge.copy(fontFamily = NanamiFontFamily),
        displayMedium = base.displayMedium.copy(fontFamily = NanamiFontFamily),
        displaySmall = base.displaySmall.copy(fontFamily = NanamiFontFamily),
        headlineLarge = base.headlineLarge.copy(fontFamily = NanamiFontFamily),
        headlineMedium = base.headlineMedium.copy(fontFamily = NanamiFontFamily),
        headlineSmall = base.headlineSmall.copy(fontFamily = NanamiFontFamily),
        titleLarge = base.titleLarge.copy(fontFamily = NanamiFontFamily),
        titleMedium = base.titleMedium.copy(fontFamily = NanamiFontFamily),
        titleSmall = base.titleSmall.copy(fontFamily = NanamiFontFamily),
        bodyLarge = base.bodyLarge.copy(fontFamily = NanamiFontFamily),
        bodyMedium = base.bodyMedium.copy(fontFamily = NanamiFontFamily),
        bodySmall = base.bodySmall.copy(fontFamily = NanamiFontFamily),
        labelLarge = base.labelLarge.copy(fontFamily = NanamiFontFamily),
        labelMedium = base.labelMedium.copy(fontFamily = NanamiFontFamily),
        labelSmall = base.labelSmall.copy(fontFamily = NanamiFontFamily)
    )
}

class MainActivity : ComponentActivity() {

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        enableEdgeToEdge(
            statusBarStyle = SystemBarStyle.dark(android.graphics.Color.parseColor("#0A0A0D")),
            navigationBarStyle = SystemBarStyle.dark(android.graphics.Color.parseColor("#0A0A0D"))
        )

        val initialUrl = extractInitialUrl(intent)

        setContent {
            val prefs = remember { getSharedPreferences("nanami_browser", Context.MODE_PRIVATE) }
            var useBuiltinFont by remember { mutableStateOf(prefs.getBoolean("use_builtin_font", false)) }

            MaterialTheme(
                colorScheme = darkColorScheme(
                    primary = Color(0xFF10B981),
                    background = Color(0xFF0A0A0D),
                    surface = Color(0xFF121218)
                ),
                typography = if (useBuiltinFont) NanamiTypography else Typography()
            ) {
                NanamiBrowserScreen(
                    initialUrl = initialUrl,
                    onOpenNewWindow = { targetUrl -> openNewWindow(targetUrl) },
                    onOpenDefaultSettings = { openDefaultBrowserSettings() },
                    onTitleChanged = { title -> updateRecentsTitle(title) },
                    useBuiltinFont = useBuiltinFont,
                    onToggleBuiltinFont = { enabled ->
                        useBuiltinFont = enabled
                        prefs.edit().putBoolean("use_builtin_font", enabled).apply()
                    }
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
                if (url.startsWith("content://", ignoreCase = true) || url.startsWith("file://", ignoreCase = true)) {
                    addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
                }
            }
        }
        runCatching {
            startActivity(intent)
        }.onFailure {
            if (!url.isNullOrBlank()) {
                val fallback = Intent(this, MainActivity::class.java).apply {
                    addFlags(Intent.FLAG_ACTIVITY_NEW_DOCUMENT or Intent.FLAG_ACTIVITY_MULTIPLE_TASK)
                    putExtra(EXTRA_URL, url)
                }
                runCatching { startActivity(fallback) }
            }
        }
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
