package io.maru.nanamibrowser.core

import java.net.URLEncoder

data class ResolvedNavigation(
    val url: String,
    val label: String,
    val kind: String
)

object NanamiCore {
    private val nativeLoaded: Boolean = runCatching {
        System.loadLibrary("nanami_core")
        true
    }.getOrDefault(false)

    @JvmStatic
    private external fun resolveInputNative(input: String): Array<String>?

    @JvmStatic
    private external fun formatHostNative(url: String): String?

    @JvmStatic
    private external fun coreVersionNative(): String?

    fun resolveInput(raw: String): ResolvedNavigation {
        if (nativeLoaded) {
            val parts = runCatching { resolveInputNative(raw) }.getOrNull()
            if (parts != null && parts.size >= 3) {
                return ResolvedNavigation(
                    url = parts[0],
                    label = parts[1],
                    kind = parts[2]
                )
            }
        }
        return fallbackResolve(raw)
    }

    fun formatHost(url: String): String {
        if (nativeLoaded) {
            val host = runCatching { formatHostNative(url) }.getOrNull()
            if (!host.isNullOrBlank()) return host
        }
        return url.removePrefix("https://").removePrefix("http://").substringBefore('/')
            .ifBlank { "New Window" }
    }

    fun version(): String {
        if (nativeLoaded) {
            val v = runCatching { coreVersionNative() }.getOrNull()
            if (!v.isNullOrBlank()) return v
        }
        return "0.1.0"
    }

    private fun fallbackResolve(raw: String): ResolvedNavigation {
        val trimmed = raw.trim()
        if (trimmed.isEmpty()) {
            return ResolvedNavigation("nanami://command/home", "Open Start Page", "command")
        }
        if (trimmed.equals(":default", ignoreCase = true)) {
            return ResolvedNavigation("nanami://command/default", "Open Default Browser Settings", "command")
        }
        if (trimmed.equals(":new", ignoreCase = true)) {
            return ResolvedNavigation("nanami://command/new", "Open New Window", "command")
        }
        if (trimmed.startsWith("http://") || trimmed.startsWith("https://")) {
            return ResolvedNavigation(trimmed, "Open ${formatHost(trimmed)}", "url")
        }
        if (!trimmed.contains(' ') && trimmed.contains('.')) {
            return ResolvedNavigation("https://$trimmed", "Open $trimmed", "url")
        }
        val encoded = URLEncoder.encode(trimmed, "UTF-8").replace("+", "%20")
        return ResolvedNavigation("https://www.google.com/search?q=$encoded", "Search Google", "search")
    }
}
