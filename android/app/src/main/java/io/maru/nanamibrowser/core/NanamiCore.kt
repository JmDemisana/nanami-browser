package io.maru.nanamibrowser.core

import java.net.URLEncoder

data class ResolvedNavigation(
    val url: String,
    val label: String,
    val kind: String
)

data class LanPeer(
    val deviceName: String,
    val platform: String,
    val title: String,
    val url: String
)

object NanamiCore {
    private val nativeLoaded: Boolean = runCatching {
        System.loadLibrary("nanami_core")
        true
    }.getOrDefault(false)

    @JvmStatic private external fun resolveInputNative(input: String): Array<String>?
    @JvmStatic private external fun formatHostNative(url: String): String?
    @JvmStatic private external fun coreVersionNative(): String?

    @JvmStatic private external fun adblockShouldBlockNative(requestUrl: String, pageUrl: String, resourceType: Int): Boolean
    @JvmStatic private external fun adblockSetSitePausedNative(host: String, paused: Boolean)
    @JvmStatic private external fun adblockIsSitePausedNative(host: String): Boolean
    @JvmStatic private external fun adblockLoadTextNative(text: String, clearExisting: Boolean): Int
    @JvmStatic private external fun adblockRuleCountNative(): Int
    @JvmStatic private external fun adblockGetCosmeticCssNative(pageUrl: String): String?

    @JvmStatic private external fun syncStartNative(deviceName: String, platform: String)
    @JvmStatic private external fun syncSetEnabledNative(enabled: Boolean)
    @JvmStatic private external fun syncIsEnabledNative(): Boolean
    @JvmStatic private external fun syncAnnounceNative(url: String, title: String)
    @JvmStatic private external fun syncGetPeersTsvNative(): String?

    fun resolveInput(raw: String): ResolvedNavigation {
        if (nativeLoaded) {
            val parts = runCatching { resolveInputNative(raw) }.getOrNull()
            if (parts != null && parts.size >= 3) {
                return ResolvedNavigation(parts[0], parts[1], parts[2])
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

    fun version(): String = if (nativeLoaded) runCatching { coreVersionNative() }.getOrNull().orEmpty().ifBlank { "0.2.0" } else "0.2.0"

    fun adblockShouldBlock(requestUrl: String, pageUrl: String, resourceType: Int): Boolean =
        nativeLoaded && runCatching { adblockShouldBlockNative(requestUrl, pageUrl, resourceType) }.getOrDefault(false)

    fun adblockSetSitePaused(host: String, paused: Boolean) {
        if (nativeLoaded) runCatching { adblockSetSitePausedNative(host, paused) }
    }

    fun adblockIsSitePaused(host: String): Boolean =
        nativeLoaded && runCatching { adblockIsSitePausedNative(host) }.getOrDefault(false)

    fun adblockLoadText(text: String, clearExisting: Boolean): Int =
        if (nativeLoaded) runCatching { adblockLoadTextNative(text, clearExisting) }.getOrDefault(0) else 0

    fun adblockRuleCount(): Int =
        if (nativeLoaded) runCatching { adblockRuleCountNative() }.getOrDefault(0) else 0

    fun adblockGetCosmeticCss(pageUrl: String): String =
        if (nativeLoaded) runCatching { adblockGetCosmeticCssNative(pageUrl) }.getOrNull().orEmpty() else ""

    fun syncStart(deviceName: String, platform: String) {
        if (nativeLoaded) runCatching { syncStartNative(deviceName, platform) }
    }

    fun syncSetEnabled(enabled: Boolean) {
        if (nativeLoaded) runCatching { syncSetEnabledNative(enabled) }
    }

    fun syncIsEnabled(): Boolean =
        if (nativeLoaded) runCatching { syncIsEnabledNative() }.getOrDefault(true) else true

    fun syncAnnounce(url: String, title: String) {
        if (nativeLoaded) runCatching { syncAnnounceNative(url, title) }
    }

    fun syncGetPeers(): List<LanPeer> {
        if (!nativeLoaded) return emptyList()
        val raw = runCatching { syncGetPeersTsvNative() }.getOrNull().orEmpty()
        if (raw.isBlank()) return emptyList()
        return raw.lineSequence().mapNotNull { line ->
            val parts = line.split('\t')
            if (parts.size >= 4) LanPeer(parts[0], parts[1], parts[2], parts[3]) else null
        }.toList()
    }

    private fun fallbackResolve(raw: String): ResolvedNavigation {
        val trimmed = raw.trim()
        if (trimmed.isEmpty()) return ResolvedNavigation("nanami://command/home", "Open Start Page", "command")
        if (trimmed.equals(":default", ignoreCase = true)) return ResolvedNavigation("nanami://command/default", "Open Default Browser Settings", "command")
        if (trimmed.equals(":new", ignoreCase = true)) return ResolvedNavigation("nanami://command/new", "Open New Window", "command")
        if (trimmed.startsWith("http://") || trimmed.startsWith("https://")) return ResolvedNavigation(trimmed, "Open ${formatHost(trimmed)}", "url")
        if (!trimmed.contains(' ') && trimmed.contains('.')) return ResolvedNavigation("https://$trimmed", "Open $trimmed", "url")
        val encoded = URLEncoder.encode(trimmed, "UTF-8").replace("+", "%20")
        return ResolvedNavigation("https://www.bing.com/search?q=$encoded", "Search Bing", "search")
    }
}
