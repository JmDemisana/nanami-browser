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

#ifdef __cplusplus
}
#endif
