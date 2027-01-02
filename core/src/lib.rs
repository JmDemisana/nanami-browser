use std::sync::{OnceLock, RwLock};

pub mod adblock;
pub mod ffi;
#[cfg(target_os = "android")]
pub mod jni_bridge;
pub mod sync;
pub mod torrent;

pub const CORE_VERSION: &str = env!("CARGO_PKG_VERSION");

const DEFAULT_SEARCH_NAME: &str = "Bing";
const DEFAULT_SEARCH_TEMPLATE: &str = "https://www.bing.com/search?q=%s";

#[derive(Debug, Clone)]
struct SearchEngineConfig {
    name: String,
    url_template: String,
}

fn global_search_engine() -> &'static RwLock<SearchEngineConfig> {
    static ENGINE: OnceLock<RwLock<SearchEngineConfig>> = OnceLock::new();
    ENGINE.get_or_init(|| {
        RwLock::new(SearchEngineConfig {
            name: DEFAULT_SEARCH_NAME.to_string(),
            url_template: DEFAULT_SEARCH_TEMPLATE.to_string(),
        })
    })
}

/// Sets the active search engine used by `resolve_input` for web searches.
/// `url_template` may contain `%s` where the URL-encoded query is inserted;
/// if `%s` is omitted, the encoded query is appended to the end.
pub fn set_search_engine(name: &str, url_template: &str) {
    let clean_name = name.trim();
    let clean_tpl = url_template.trim();
    if let Ok(mut guard) = global_search_engine().write() {
        if clean_name.is_empty() || clean_tpl.is_empty() {
            guard.name = DEFAULT_SEARCH_NAME.to_string();
            guard.url_template = DEFAULT_SEARCH_TEMPLATE.to_string();
        } else {
            guard.name = clean_name.to_string();
            guard.url_template = clean_tpl.to_string();
        }
    }
}

pub fn build_search_url(url_template: &str, query: &str) -> String {
    let encoded = url_encode(query);
    let tpl = url_template.trim();
    if tpl.is_empty() {
        return format!("https://www.bing.com/search?q={encoded}");
    }
    if tpl.contains("%s") {
        tpl.replace("%s", &encoded)
    } else if tpl.contains("%S") {
        tpl.replace("%S", &encoded)
    } else {
        format!("{tpl}{encoded}")
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
#[repr(i32)]
pub enum NavigationKind {
    Url = 0,
    Search = 1,
    Bang = 2,
    Command = 3,
}

impl NavigationKind {
    pub fn as_str(self) -> &'static str {
        match self {
            NavigationKind::Url => "url",
            NavigationKind::Search => "search",
            NavigationKind::Bang => "bang",
            NavigationKind::Command => "command",
        }
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ResolvedNavigation {
    pub url: String,
    pub label: String,
    pub kind: NavigationKind,
}

/// Resolves raw user input from the Spotlight search bar using the active search engine.
pub fn resolve_input(raw: &str) -> ResolvedNavigation {
    let (eng_name, eng_tpl) = global_search_engine()
        .read()
        .map(|g| (g.name.clone(), g.url_template.clone()))
        .unwrap_or_else(|_| (DEFAULT_SEARCH_NAME.to_string(), DEFAULT_SEARCH_TEMPLATE.to_string()));
    resolve_input_with_engine(raw, &eng_name, &eng_tpl)
}

/// Resolves raw user input from the Spotlight search bar using an explicit search engine.
pub fn resolve_input_with_engine(
    raw: &str,
    engine_name: &str,
    url_template: &str,
) -> ResolvedNavigation {
    let trimmed = raw.trim();
    if trimmed.is_empty() {
        return ResolvedNavigation {
            url: "nanami://command/home".to_string(),
            label: "Open Start Page".to_string(),
            kind: NavigationKind::Command,
        };
    }

    // 1. Internal Spotlight commands (":default", ":new", ":home", ":reload")
    if let Some(cmd) = trimmed.strip_prefix(':') {
        let cmd_lower = cmd.trim().to_ascii_lowercase();
        match cmd_lower.as_str() {
            "default" | "def" => {
                return ResolvedNavigation {
                    url: "nanami://command/default".to_string(),
                    label: "Open Default Browser Settings".to_string(),
                    kind: NavigationKind::Command,
                };
            }
            "new" | "n" | "window" => {
                return ResolvedNavigation {
                    url: "nanami://command/new".to_string(),
                    label: "Open New Window".to_string(),
                    kind: NavigationKind::Command,
                };
            }
            "home" | "start" => {
                return ResolvedNavigation {
                    url: "nanami://command/home".to_string(),
                    label: "Open Start Page".to_string(),
                    kind: NavigationKind::Command,
                };
            }
            "reload" | "r" => {
                return ResolvedNavigation {
                    url: "nanami://command/reload".to_string(),
                    label: "Reload Current Page".to_string(),
                    kind: NavigationKind::Command,
                };
            }
            _ => {}
        }
    }

    // 2. Quick search bangs ("!yt ...", "!g ...", "!gh ...", "!w ...", "!ddg ...", "!mdn ...")
    if let Some(rest) = trimmed.strip_prefix('!') {
        let mut parts = rest.splitn(2, char::is_whitespace);
        let bang = parts.next().unwrap_or("").to_ascii_lowercase();
        let query = parts.next().unwrap_or("").trim();
        if let Some((engine_name, base_url, empty_url)) = match_bang(&bang) {
            if query.is_empty() {
                return ResolvedNavigation {
                    url: empty_url.to_string(),
                    label: format!("Open {engine_name}"),
                    kind: NavigationKind::Bang,
                };
            } else {
                return ResolvedNavigation {
                    url: format!("{base_url}{}", url_encode(query)),
                    label: format!("Search {engine_name}"),
                    kind: NavigationKind::Bang,
                };
            }
        }
    }

    // 2.5. Local file paths (Windows C:\..., UNC \\server\..., Unix /storage/...) and file:// or content:// URIs
    if let Some(local_url) = try_resolve_local_file_url(trimmed) {
        let host = format_display_host(&local_url);
        let label = if host.is_empty() {
            "Open Local File".to_string()
        } else {
            format!("Open {host}")
        };
        return ResolvedNavigation {
            url: local_url,
            label,
            kind: NavigationKind::Url,
        };
    }

    // 3. Explicit scheme
    if has_explicit_scheme(trimmed) {
        let host = format_display_host(trimmed);
        let label = if host.is_empty() {
            format!("Open {trimmed}")
        } else {
            format!("Open {host}")
        };
        return ResolvedNavigation {
            url: trimmed.to_string(),
            label,
            kind: NavigationKind::Url,
        };
    }

    // 4. Localhost, IPv4, IPv6, or explicit domain:port without scheme
    if !trimmed.contains(char::is_whitespace) && is_local_or_ip_authority(trimmed) {
        let authority = trimmed.split(['/', '?', '#']).next().unwrap_or("");
        let is_443 = authority.ends_with(":443");
        let scheme = if is_443 { "https" } else { "http" };
        let url = format!("{scheme}://{trimmed}");
        let host = format_display_host(&url);
        return ResolvedNavigation {
            url,
            label: format!("Open {host}"),
            kind: NavigationKind::Url,
        };
    }

    // 5. Domain heuristic (e.g. "youtube.com", "maruchan.pages.dev/path") -> https://
    if !trimmed.contains(char::is_whitespace) && looks_like_domain(trimmed) {
        let url = format!("https://{trimmed}");
        let host = format_display_host(&url);
        return ResolvedNavigation {
            url,
            label: format!("Open {host}"),
            kind: NavigationKind::Url,
        };
    }

    // 6. Default web search (active configured engine: Bing, Google, or custom)
    let clean_name = if engine_name.trim().is_empty() {
        DEFAULT_SEARCH_NAME
    } else {
        engine_name.trim()
    };
    ResolvedNavigation {
        url: build_search_url(url_template, trimmed),
        label: format!("Search {clean_name}"),
        kind: NavigationKind::Search,
    }
}

/// Extracts a clean short host label from a full URL.
pub fn format_display_host(url: &str) -> String {
    let trimmed = url.trim();
    if trimmed.is_empty() || trimmed == "about:blank" || trimmed.starts_with("data:") {
        return "New Window".to_string();
    }
    if trimmed.starts_with("nanami://") {
        return "Nanami".to_string();
    }
    if trimmed.as_bytes().get(..7).map(|b| b.eq_ignore_ascii_case(b"magnet:")).unwrap_or(false) {
        return "Torrent".to_string();
    }
    if trimmed.as_bytes().get(..7).map(|b| b.eq_ignore_ascii_case(b"file://")).unwrap_or(false) {
        let no_qf = trimmed.split(['?', '#']).next().unwrap_or(trimmed);
        let after = &no_qf[7..];
        let seg = after
            .rsplit('/')
            .find(|s| !s.is_empty() && !(s.len() == 2 && s.as_bytes()[1] == b':'))
            .unwrap_or("");
        let decoded = percent_decode_lossy(seg);
        return if decoded.is_empty() {
            "Local File".to_string()
        } else {
            decoded
        };
    }
    if trimmed.as_bytes().get(..10).map(|b| b.eq_ignore_ascii_case(b"content://")).unwrap_or(false) {
        let no_qf = trimmed.split(['?', '#']).next().unwrap_or(trimmed);
        let seg = no_qf[10..].rsplit('/').find(|s| !s.is_empty()).unwrap_or("");
        let decoded = percent_decode_lossy(seg);
        let tail = decoded.rsplit(['/', '\\', ':']).find(|s| !s.is_empty()).unwrap_or("");
        return if !tail.is_empty() && tail.contains('.') {
            tail.to_string()
        } else {
            "Local File".to_string()
        };
    }

    let after_scheme = if let Some(idx) = trimmed.find("://") {
        &trimmed[idx + 3..]
    } else {
        trimmed
    };

    let authority = after_scheme
        .split(['/', '?', '#'])
        .next()
        .unwrap_or("")
        .trim();

    // Strip optional userinfo (user@host)
    let host_port = authority.rsplit('@').next().unwrap_or(authority);

    // Strip leading www.
    let cleaned = host_port
        .strip_prefix("www.")
        .or_else(|| host_port.strip_prefix("WWW."))
        .unwrap_or(host_port);

    if cleaned.is_empty() {
        trimmed.to_string()
    } else {
        cleaned.to_string()
    }
}

/// RFC 3986 percent-encoding for UTF-8 query strings.
pub fn url_encode(input: &str) -> String {
    let mut out = String::with_capacity(input.len() + 16);
    for byte in input.bytes() {
        match byte {
            b'A'..=b'Z' | b'a'..=b'z' | b'0'..=b'9' | b'-' | b'_' | b'.' | b'~' => {
                out.push(byte as char);
            }
            b' ' => out.push_str("%20"),
            _ => {
                const HEX: &[u8; 16] = b"0123456789ABCDEF";
                out.push('%');
                out.push(HEX[(byte >> 4) as usize] as char);
                out.push(HEX[(byte & 0x0F) as usize] as char);
            }
        }
    }
    out
}

fn match_bang(bang: &str) -> Option<(&'static str, &'static str, &'static str)> {
    match bang {
        "b" | "bing" => Some(("Bing", "https://www.bing.com/search?q=", "https://www.bing.com")),
        "g" | "google" => Some(("Google", "https://www.google.com/search?q=", "https://www.google.com")),
        "yt" | "youtube" => Some((
            "YouTube",
            "https://www.youtube.com/results?search_query=",
            "https://www.youtube.com",
        )),
        "gh" | "github" => Some((
            "GitHub",
            "https://github.com/search?q=",
            "https://github.com",
        )),
        "w" | "wiki" => Some((
            "Wikipedia",
            "https://en.wikipedia.org/w/index.php?search=",
            "https://en.wikipedia.org",
        )),
        "ddg" => Some((
            "DuckDuckGo",
            "https://duckduckgo.com/?q=",
            "https://duckduckgo.com",
        )),
        "mdn" => Some((
            "MDN",
            "https://developer.mozilla.org/en-US/search?q=",
            "https://developer.mozilla.org",
        )),
        _ => None,
    }
}

fn encode_file_path_bytes(path: &str, keep_drive_colon: bool) -> String {
    const HEX: &[u8; 16] = b"0123456789ABCDEF";
    let mut out = String::with_capacity(path.len() + 16);
    for (i, byte) in path.bytes().enumerate() {
        let is_drive_colon = keep_drive_colon && i == 1 && byte == b':';
        if is_drive_colon
            || matches!(
                byte,
                b'A'..=b'Z'
                    | b'a'..=b'z'
                    | b'0'..=b'9'
                    | b'/'
                    | b'-'
                    | b'_'
                    | b'.'
                    | b'~'
                    | b'!'
                    | b'$'
                    | b'&'
                    | b'\''
                    | b'('
                    | b')'
                    | b'*'
                    | b'+'
                    | b','
                    | b';'
                    | b'='
                    | b'@'
            )
        {
            out.push(byte as char);
        } else {
            out.push('%');
            out.push(HEX[(byte >> 4) as usize] as char);
            out.push(HEX[(byte & 0x0F) as usize] as char);
        }
    }
    out
}

fn percent_decode_lossy(input: &str) -> String {
    let bytes = input.as_bytes();
    let mut out: Vec<u8> = Vec::with_capacity(bytes.len());
    let mut i = 0;
    while i < bytes.len() {
        if bytes[i] == b'%' && i + 2 < bytes.len() {
            let hi = (bytes[i + 1] as char).to_digit(16);
            let lo = (bytes[i + 2] as char).to_digit(16);
            if let (Some(h), Some(l)) = (hi, lo) {
                out.push(((h << 4) | l) as u8);
                i += 3;
                continue;
            }
        }
        out.push(bytes[i]);
        i += 1;
    }
    String::from_utf8_lossy(&out).into_owned()
}

fn looks_like_unix_file_path(s: &str) -> bool {
    if !s.starts_with('/') || s.starts_with("//") || s.len() < 3 {
        return false;
    }
    let lower = s.to_ascii_lowercase();
    if lower.starts_with("/r/") {
        return false;
    }
    const KNOWN_ROOTS: &[&str] = &[
        "/storage/",
        "/sdcard/",
        "/mnt/",
        "/data/",
        "/users/",
        "/home/",
        "/tmp/",
        "/var/",
        "/opt/",
        "/etc/",
    ];
    if KNOWN_ROOTS.iter().any(|r| lower.starts_with(r)) {
        return true;
    }
    const VIEWABLE_EXTS: &[&str] = &[
        ".html", ".htm", ".xhtml", ".shtml", ".mhtml", ".mht", ".pdf", ".svg", ".xml", ".txt",
        ".json", ".png", ".jpg", ".jpeg", ".webp", ".gif", ".mp4", ".webm", ".mp3",
    ];
    VIEWABLE_EXTS.iter().any(|ext| lower.ends_with(ext))
}

fn try_resolve_local_file_url(raw: &str) -> Option<String> {
    let candidate = if raw.len() >= 2 && raw.starts_with('"') && raw.ends_with('"') {
        raw[1..raw.len() - 1].trim()
    } else {
        raw
    };
    if candidate.is_empty() {
        return None;
    }

    // Explicit file:// URI (may contain spaces or backslashes on Windows)
    if candidate.as_bytes().get(..7).map(|b| b.eq_ignore_ascii_case(b"file://")).unwrap_or(false) {
        let rest = candidate[7..].replace('\\', "/");
        let fixed_rest = if rest.len() >= 2
            && rest.as_bytes()[0].is_ascii_alphabetic()
            && rest.as_bytes()[1] == b':'
        {
            format!("/{rest}")
        } else {
            rest
        };
        let mut out = String::with_capacity(7 + fixed_rest.len() + 8);
        out.push_str("file://");
        for ch in fixed_rest.chars() {
            if ch == ' ' {
                out.push_str("%20");
            } else if ch == '\t' {
                out.push_str("%09");
            } else {
                out.push(ch);
            }
        }
        return Some(out);
    }

    // Explicit Android content:// URI (preserve even if legacy providers include spaces)
    if candidate.as_bytes().get(..10).map(|b| b.eq_ignore_ascii_case(b"content://")).unwrap_or(false) {
        let mut out = String::with_capacity(candidate.len() + 8);
        for ch in candidate.chars() {
            if ch == ' ' {
                out.push_str("%20");
            } else {
                out.push(ch);
            }
        }
        return Some(out);
    }

    // Strip Windows extended-length path prefixes (\\?\UNC\... and \\?\C:\...)
    let mut owned_norm = String::new();
    let candidate = if candidate.as_bytes().get(..8).map(|b| b.eq_ignore_ascii_case(b"\\\\?\\unc\\")).unwrap_or(false) {
        owned_norm.push_str("\\\\");
        owned_norm.push_str(&candidate[8..]);
        owned_norm.as_str()
    } else if let Some(rest) = candidate.strip_prefix("\\\\?\\") {
        rest
    } else {
        candidate
    };

    // Windows drive path: C:\path\file.pdf or C:/path/file.html
    let bytes = candidate.as_bytes();
    if bytes.len() >= 3
        && bytes[0].is_ascii_alphabetic()
        && bytes[1] == b':'
        && (bytes[2] == b'\\' || bytes[2] == b'/')
    {
        let normalized = candidate.replace('\\', "/");
        let encoded = encode_file_path_bytes(&normalized, true);
        return Some(format!("file:///{encoded}"));
    }

    // Windows UNC path: \\server\share\file.pdf
    if let Some(unc_rest) = candidate.strip_prefix("\\\\") {
        if let Some((host, tail)) = unc_rest.split_once('\\') {
            if !host.is_empty() && !host.contains(char::is_whitespace) && !tail.is_empty() {
                let norm_tail = tail.replace('\\', "/");
                let encoded_tail = encode_file_path_bytes(&norm_tail, false);
                return Some(format!("file://{host}/{encoded_tail}"));
            }
        }
    }

    // Unix / Android absolute path: /storage/emulated/0/Download/file.pdf
    if looks_like_unix_file_path(candidate) {
        let encoded = encode_file_path_bytes(candidate, false);
        return Some(format!("file://{encoded}"));
    }

    None
}

fn has_explicit_scheme(s: &str) -> bool {
    if s.contains(char::is_whitespace) {
        return false;
    }
    let lower = s.to_ascii_lowercase();
    if lower.starts_with("edge://") || lower.starts_with("chrome://") {
        return false;
    }
    if lower.starts_with("about:") || lower.starts_with("mailto:") || lower.starts_with("magnet:") {
        return true;
    }
    if let Some(pos) = s.find("://") {
        let scheme = &s[..pos];
        let mut chars = scheme.chars();
        if let Some(first) = chars.next() {
            if first.is_ascii_alphabetic()
                && chars.all(|c| c.is_ascii_alphanumeric() || c == '+' || c == '-' || c == '.')
            {
                return true;
            }
        }
    }
    false
}

fn is_local_or_ip_authority(s: &str) -> bool {
    let authority = s.split(['/', '?', '#']).next().unwrap_or("");
    // Bracketed IPv6 literal, e.g. [::1] or [::1]:8080
    if let Some(rest) = authority.strip_prefix('[') {
        if let Some((ip6, tail)) = rest.split_once(']') {
            if ip6.contains(':')
                && ip6.bytes().all(|b| b.is_ascii_hexdigit() || b == b':')
                && (tail.is_empty()
                    || tail
                        .strip_prefix(':')
                        .map(|p| !p.is_empty() && p.parse::<u16>().is_ok())
                        .unwrap_or(false))
            {
                return true;
            }
        }
        return false;
    }
    let host = authority.split(':').next().unwrap_or("");
    if host.eq_ignore_ascii_case("localhost") {
        return true;
    }
    // Check IPv4 (e.g. 127.0.0.1 or 192.168.1.50:8080)
    let octets: Vec<&str> = host.split('.').collect();
    if octets.len() == 4 && octets.iter().all(|o| !o.is_empty() && o.parse::<u8>().is_ok()) {
        return true;
    }
    // Only treat host:port as URL if host itself is a valid domain (prevents "12:30", "error:404", "john:316" from becoming URLs)
    if let Some((h, port_str)) = authority.split_once(':') {
        if !port_str.is_empty()
            && port_str.bytes().all(|b| b.is_ascii_digit())
            && port_str.parse::<u16>().is_ok()
            && looks_like_domain(h)
        {
            return true;
        }
    }
    false
}

fn looks_like_domain(s: &str) -> bool {
    let authority = s.split(['/', '?', '#']).next().unwrap_or("");
    let host = authority.split(':').next().unwrap_or("");
    if host.is_empty() || host.starts_with('.') || host.ends_with('.') || !host.contains('.') {
        return false;
    }
    let labels: Vec<&str> = host.split('.').collect();
    if labels.len() < 2 {
        return false;
    }
    for label in &labels {
        if label.is_empty() || label.starts_with('-') || label.ends_with('-') {
            return false;
        }
        if !label
            .bytes()
            .all(|b| b.is_ascii_alphanumeric() || b == b'-')
        {
            return false;
        }
    }
    let tld = labels.last().copied().unwrap_or("");
    (tld.len() >= 2 && tld.bytes().all(|b| b.is_ascii_alphabetic()))
        || (tld.len() > 4 && tld.to_ascii_lowercase().starts_with("xn--"))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn resolves_domains_and_urls() {
        let r = resolve_input("maruchan.pages.dev");
        assert_eq!(r.url, "https://maruchan.pages.dev");
        assert_eq!(r.kind, NavigationKind::Url);
        assert_eq!(r.label, "Open maruchan.pages.dev");

        let r2 = resolve_input("https://www.youtube.com/watch?v=123");
        assert_eq!(r2.url, "https://www.youtube.com/watch?v=123");
        assert_eq!(r2.label, "Open youtube.com");
    }

    #[test]
    fn resolves_localhost_and_ip() {
        let r = resolve_input("localhost:3000/api");
        assert_eq!(r.url, "http://localhost:3000/api");
        assert_eq!(r.kind, NavigationKind::Url);

        let r2 = resolve_input("192.168.1.42:8080");
        assert_eq!(r2.url, "http://192.168.1.42:8080");
        assert_eq!(r2.kind, NavigationKind::Url);
    }

    #[test]
    fn resolves_bangs_and_search() {
        let r = resolve_input("!yt pastel palettes");
        assert_eq!(
            r.url,
            "https://www.youtube.com/results?search_query=pastel%20palettes"
        );
        assert_eq!(r.kind, NavigationKind::Bang);
        assert_eq!(r.label, "Search YouTube");

        let r2 = resolve_input("rust win32 webview2");
        assert_eq!(
            r2.url,
            "https://www.bing.com/search?q=rust%20win32%20webview2"
        );
        assert_eq!(r2.kind, NavigationKind::Search);
        assert_eq!(r2.label, "Search Bing");
    }

    #[test]
    fn resolves_custom_search_engines() {
        let g = resolve_input_with_engine(
            "shizuku osaka",
            "Google",
            "https://www.google.com/search?q=%s",
        );
        assert_eq!(g.url, "https://www.google.com/search?q=shizuku%20osaka");
        assert_eq!(g.label, "Search Google");
        assert_eq!(g.kind, NavigationKind::Search);

        let custom = resolve_input_with_engine(
            "gumi vocaloid",
            "Kagi",
            "https://kagi.com/search?q=%s&l=en",
        );
        assert_eq!(custom.url, "https://kagi.com/search?q=gumi%20vocaloid&l=en");
        assert_eq!(custom.label, "Search Kagi");

        let prefix_only = resolve_input_with_engine(
            "mozart",
            "MySearch",
            "https://example.com/find?term=",
        );
        assert_eq!(prefix_only.url, "https://example.com/find?term=mozart");
        assert_eq!(prefix_only.label, "Search MySearch");
    }

    #[test]
    fn resolves_commands() {
        let r = resolve_input(":default");
        assert_eq!(r.url, "nanami://command/default");
        assert_eq!(r.kind, NavigationKind::Command);

        let r2 = resolve_input(":new");
        assert_eq!(r2.url, "nanami://command/new");
        assert_eq!(r2.kind, NavigationKind::Command);
    }

    #[test]
    fn formats_hosts() {
        assert_eq!(format_display_host("https://www.github.com/JmDemisana"), "github.com");
        assert_eq!(format_display_host("http://localhost:5173/test"), "localhost:5173");
        assert_eq!(format_display_host("about:blank"), "New Window");
        assert_eq!(format_display_host("magnet:?xt=urn:btih:abc123"), "Torrent");
    }

    #[test]
    fn resolves_magnet_links() {
        let m = "magnet:?xt=urn:btih:08ada5a7a6183aae1e09d831df6748d566095a10&dn=Sintel";
        let r = resolve_input(m);
        assert_eq!(r.url, m);
        assert_eq!(r.kind, NavigationKind::Url);
        assert_eq!(r.label, "Open Torrent");
    }

    #[test]
    fn resolves_local_html_and_pdf_files() {
        let r1 = resolve_input(r"C:\Users\Maru\My Docs\thesis final.pdf");
        assert_eq!(r1.kind, NavigationKind::Url);
        assert_eq!(r1.url, "file:///C:/Users/Maru/My%20Docs/thesis%20final.pdf");
        assert_eq!(r1.label, "Open thesis final.pdf");

        let r2 = resolve_input(r#""D:\projects\index.html""#);
        assert_eq!(r2.kind, NavigationKind::Url);
        assert_eq!(r2.url, "file:///D:/projects/index.html");
        assert_eq!(r2.label, "Open index.html");

        let r3 = resolve_input(r"C:\Docs\50% & #1?.pdf");
        assert_eq!(r3.kind, NavigationKind::Url);
        assert_eq!(r3.url, "file:///C:/Docs/50%25%20&%20%231%3F.pdf");

        let r4 = resolve_input(r"\\nas\docs\My File.html");
        assert_eq!(r4.kind, NavigationKind::Url);
        assert_eq!(r4.url, "file://nas/docs/My%20File.html");

        let r5 = resolve_input("file:///C:/Users/My Folder/page.html#top");
        assert_eq!(r5.kind, NavigationKind::Url);
        assert_eq!(r5.url, "file:///C:/Users/My%20Folder/page.html#top");
        assert_eq!(r5.label, "Open page.html");

        let r6 = resolve_input("/storage/emulated/0/Download/my doc.pdf");
        assert_eq!(r6.kind, NavigationKind::Url);
        assert_eq!(r6.url, "file:///storage/emulated/0/Download/my%20doc.pdf");
        assert_eq!(r6.label, "Open my doc.pdf");

        let r7 = resolve_input("content://com.android.providers.downloads.documents/document/42");
        assert_eq!(r7.kind, NavigationKind::Url);
        assert_eq!(r7.url, "content://com.android.providers.downloads.documents/document/42");

        let r8 = resolve_input(r"\\?\C:\Docs\My File.pdf");
        assert_eq!(r8.kind, NavigationKind::Url);
        assert_eq!(r8.url, "file:///C:/Docs/My%20File.pdf");

        let r9 = resolve_input(r"\\?\UNC\nas\docs\My Page.html");
        assert_eq!(r9.kind, NavigationKind::Url);
        assert_eq!(r9.url, "file://nas/docs/My%20Page.html");

        // Ensure quoted web searches, /r/ queries, and non-ASCII UTF-8 queries remain safe searches
        let s1 = resolve_input(r#""how to open pdf""#);
        assert_eq!(s1.kind, NavigationKind::Search);
        let s2 = resolve_input("/r/anime");
        assert_eq!(s2.kind, NavigationKind::Search);
        let s3 = resolve_input("日本語テスト検索");
        assert_eq!(s3.kind, NavigationKind::Search);
    }
}
