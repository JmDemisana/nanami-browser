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

data class VaultPeer(
    val deviceName: String,
    val platform: String,
    val ip: String,
    val port: Int,
    val count: Int
)

data class VaultShareSession(
    val code: String,
    val port: Int
)

data class VaultReceiveSession(
    val code: String,
    val ip: String,
    val port: Int
)

data class VaultPullOutcome(
    val ok: Boolean,
    val errorCode: Int = 0, // -2 = wrong/expired code, -3 = unreachable
    val tsv: String = ""
)

object NanamiCore {
    private val nativeLoaded: Boolean = runCatching {
        System.loadLibrary("nanami_core")
        true
    }.getOrDefault(false)

    @JvmStatic private external fun resolveInputNative(input: String): Array<String>?
    @JvmStatic private external fun setSearchEngineNative(name: String, urlTemplate: String)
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

    @JvmStatic private external fun vaultShareStartNative(credsTsv: String, count: Int): String?
    @JvmStatic private external fun vaultShareStopNative()
    @JvmStatic private external fun vaultShareIsActiveNative(): Boolean
    @JvmStatic private external fun vaultGetPeersTsvNative(): String?
    @JvmStatic private external fun vaultPullNative(ip: String, port: Int, code: String): String?
    @JvmStatic private external fun syncLocalIpNative(): String?
    @JvmStatic private external fun vaultReceiveStartNative(): String?
    @JvmStatic private external fun vaultReceiveStopNative()
    @JvmStatic private external fun vaultReceiveIsActiveNative(): Boolean
    @JvmStatic private external fun vaultTakeReceivedNative(): String?
    @JvmStatic private external fun vaultPushNative(ip: String, port: Int, code: String, credsTsv: String): Int

    @Volatile private var fallbackEngineName: String = "Bing"
    @Volatile private var fallbackEngineTemplate: String = "https://www.bing.com/search?q=%s"

    fun setSearchEngine(name: String, urlTemplate: String) {
        val cleanName = name.trim().ifEmpty { "Bing" }
        val cleanTpl = urlTemplate.trim().ifEmpty { "https://www.bing.com/search?q=%s" }
        fallbackEngineName = cleanName
        fallbackEngineTemplate = cleanTpl
        if (nativeLoaded) runCatching { setSearchEngineNative(cleanName, cleanTpl) }
    }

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

    fun vaultShareStart(credsTsv: String, count: Int): VaultShareSession? {
        if (!nativeLoaded) return null
        val raw = runCatching { vaultShareStartNative(credsTsv, count) }.getOrNull().orEmpty()
        val parts = raw.split('|')
        if (parts.size == 2 && parts[0].length == 6) {
            val port = parts[1].toIntOrNull() ?: return null
            if (port > 0) return VaultShareSession(parts[0], port)
        }
        return null
    }

    fun vaultShareStop() {
        if (nativeLoaded) runCatching { vaultShareStopNative() }
    }

    fun vaultShareIsActive(): Boolean =
        nativeLoaded && runCatching { vaultShareIsActiveNative() }.getOrDefault(false)

    fun vaultGetPeers(): List<VaultPeer> {
        if (!nativeLoaded) return emptyList()
        val raw = runCatching { vaultGetPeersTsvNative() }.getOrNull().orEmpty()
        if (raw.isBlank()) return emptyList()
        return raw.lineSequence().mapNotNull { line ->
            val parts = line.split('\t')
            if (parts.size >= 5) {
                val port = parts[3].toIntOrNull() ?: return@mapNotNull null
                val cnt = parts[4].toIntOrNull() ?: 0
                VaultPeer(parts[0], parts[1], parts[2], port, cnt)
            } else null
        }.toList()
    }

    fun vaultPull(ip: String, port: Int, code: String): VaultPullOutcome {
        if (!nativeLoaded) return VaultPullOutcome(false, -3)
        val raw = runCatching { vaultPullNative(ip, port, code) }.getOrNull().orEmpty()
        if (raw.startsWith("OK:")) {
            return VaultPullOutcome(true, 0, raw.removePrefix("OK:"))
        }
        val err = raw.removePrefix("ERR:").toIntOrNull() ?: -3
        return VaultPullOutcome(false, err)
    }

    fun syncLocalIp(): String =
        if (nativeLoaded) runCatching { syncLocalIpNative() }.getOrNull().orEmpty().ifBlank { "127.0.0.1" } else "127.0.0.1"

    fun vaultReceiveStart(): VaultReceiveSession? {
        if (!nativeLoaded) return null
        val raw = runCatching { vaultReceiveStartNative() }.getOrNull().orEmpty()
        val parts = raw.split('|')
        if (parts.size == 3 && parts[0].length == 6) {
            val port = parts[2].toIntOrNull() ?: return null
            if (port > 0) return VaultReceiveSession(parts[0], parts[1], port)
        }
        return null
    }

    fun vaultReceiveStop() {
        if (nativeLoaded) runCatching { vaultReceiveStopNative() }
    }

    fun vaultReceiveIsActive(): Boolean =
        nativeLoaded && runCatching { vaultReceiveIsActiveNative() }.getOrDefault(false)

    fun vaultTakeReceived(): String? {
        if (!nativeLoaded) return null
        val s = runCatching { vaultTakeReceivedNative() }.getOrNull().orEmpty()
        return s.ifEmpty { null }
    }

    fun vaultPush(ip: String, port: Int, code: String, credsTsv: String): Int =
        if (nativeLoaded) runCatching { vaultPushNative(ip, port, code, credsTsv) }.getOrDefault(-3) else -3

    private fun fallbackResolve(raw: String): ResolvedNavigation {
        val trimmed = raw.trim()
        if (trimmed.isEmpty()) return ResolvedNavigation("nanami://command/home", "Open Start Page", "command")
        if (trimmed.equals(":default", ignoreCase = true)) return ResolvedNavigation("nanami://command/default", "Open Default Browser Settings", "command")
        if (trimmed.equals(":new", ignoreCase = true)) return ResolvedNavigation("nanami://command/new", "Open New Window", "command")
        if (trimmed.startsWith("http://") || trimmed.startsWith("https://")) return ResolvedNavigation(trimmed, "Open ${formatHost(trimmed)}", "url")
        if (!trimmed.contains(' ') && trimmed.contains('.')) return ResolvedNavigation("https://$trimmed", "Open $trimmed", "url")
        val encoded = URLEncoder.encode(trimmed, "UTF-8").replace("+", "%20")
        val tpl = fallbackEngineTemplate
        val searchUrl = when {
            tpl.contains("%s") -> tpl.replace("%s", encoded)
            tpl.contains("%S") -> tpl.replace("%S", encoded)
            else -> "$tpl$encoded"
        }
        return ResolvedNavigation(searchUrl, "Search $fallbackEngineName", "search")
    }
}
