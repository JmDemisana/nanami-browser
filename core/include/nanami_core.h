#pragma once

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum NanamiNavigationKind {
    NANAMI_NAV_URL = 0,
    NANAMI_NAV_SEARCH = 1,
    NANAMI_NAV_BANG = 2,
    NANAMI_NAV_COMMAND = 3
} NanamiNavigationKind;

// Resolves raw user input from the Spotlight bar into a target URL or internal command.
// Returns 0 on success, non-zero on error.
int nanami_resolve_input(
    const char* input,
    char* out_url,
    size_t url_cap,
    char* out_label,
    size_t label_cap,
    int* out_kind
);

// Formats a URL into a short display host (e.g. "https://www.youtube.com/watch" -> "youtube.com").
// Returns 0 on success, non-zero on error.
int nanami_format_host(
    const char* url,
    char* out_host,
    size_t host_cap
);

// Writes the core version string (e.g. "0.1.0") into out_ver.
int nanami_core_version(
    char* out_ver,
    size_t ver_cap
);

// --- Native Nanami Shield (uBlock-syntax filter engine, zero third-party deps) ---
int nanami_adblock_load_text(const char* text, int clear_existing);
int nanami_adblock_should_block(const char* request_url, const char* page_url, int resource_type);
int nanami_adblock_set_site_paused(const char* host, int paused);
int nanami_adblock_is_site_paused(const char* host);
int nanami_adblock_get_cosmetic_css(const char* page_url, char* out_css, size_t css_cap);
int nanami_adblock_rule_count(void);

// --- Local Wi-Fi LAN Device Sync (UDP broadcast, zero cloud) ---
void nanami_sync_start(const char* device_name, const char* platform);
void nanami_sync_set_enabled(int enabled);
int nanami_sync_is_enabled(void);
void nanami_sync_announce(const char* url, const char* title);
int nanami_sync_get_peers_tsv(char* out_buf, size_t cap);

#ifdef __cplusplus
}
#endif
