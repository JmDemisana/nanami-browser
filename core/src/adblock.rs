//! Pure Rust, zero-dependency ad & tracker filter engine for Nanami Browser.
//!
//! Supports official uBlock Origin / EasyList / EasyPrivacy / Peter Lowe
//! plain-text filter syntax:
//! - Domain anchor rules: `||ads.example.com^`
//! - Hosts-file lines: `0.0.0.0 ads.example.com` / `127.0.0.1 tracker.net`
//! - Path prefix rules: `||example.com/ads/banner`
//! - Exception rules: `@@||allowed.example.com^`
//! - Options: `$third-party`, `$script`, `$image`, `$stylesheet`, `$xmlhttprequest`,
//!   `$subdocument`, `$media`, `$domain=a.com|~b.com`
//! - Cosmetic hiding rules: `example.com##.ad-box` and generic `##.adsbygoogle`

use std::collections::{HashMap, HashSet};
use std::sync::{OnceLock, RwLock};

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
#[repr(i32)]
pub enum ResourceType {
    Other = 0,
    Document = 1,
    Script = 2,
    Image = 3,
    Stylesheet = 4,
    Xhr = 5,
    Subdocument = 6,
    Media = 7,
    Popup = 8,
}

impl ResourceType {
    pub fn from_i32(v: i32) -> Self {
        match v {
            1 => Self::Document,
            2 => Self::Script,
            3 => Self::Image,
            4 => Self::Stylesheet,
            5 => Self::Xhr,
            6 => Self::Subdocument,
            7 => Self::Media,
            8 => Self::Popup,
            _ => Self::Other,
        }
    }
}

#[derive(Debug, Clone)]
struct FilterRule {
    domain: String,
    path_substr: String,
    third_party_only: bool,
    type_mask: u8, // 0 = all types
    include_domains: Vec<String>,
    exclude_domains: Vec<String>,
    deny_allow_domains: Vec<String>,
}

const MASK_SCRIPT: u8 = 1 << 0;
const MASK_IMAGE: u8 = 1 << 1;
const MASK_STYLE: u8 = 1 << 2;
const MASK_XHR: u8 = 1 << 3;
const MASK_SUBDOC: u8 = 1 << 4;
const MASK_MEDIA: u8 = 1 << 5;
const MASK_POPUP: u8 = 1 << 6;

fn type_bit(rt: ResourceType) -> u8 {
    match rt {
        ResourceType::Script => MASK_SCRIPT,
        ResourceType::Image => MASK_IMAGE,
        ResourceType::Stylesheet => MASK_STYLE,
        ResourceType::Xhr => MASK_XHR,
        ResourceType::Subdocument => MASK_SUBDOC,
        ResourceType::Media => MASK_MEDIA,
        ResourceType::Popup => MASK_POPUP,
        _ => 0,
    }
}

pub struct AdblockEngine {
    /// O(1) exact domain + subdomain blocklist (e.g. `||doubleclick.net^`)
    blocked_hosts: HashSet<String>,
    /// O(1) exception domains (`@@||example.com^`)
    exception_hosts: HashSet<String>,
    /// Domains exempted from generic cosmetic rules (`@@||example.com^$generichide`)
    generichide_hosts: HashSet<String>,
    /// Domain-anchored rules with path or option constraints, keyed by anchor domain
    domain_rules: HashMap<String, Vec<FilterRule>>,
    /// Page-scoped wildcard rules (e.g. `*$script,3p,denyallow=...,domain=ryuugames.com`), keyed by page domain
    page_domain_rules: HashMap<String, Vec<FilterRule>>,
    /// Generic URL substring rules (kept small & fast)
    url_substr_rules: Vec<FilterRule>,
    /// Domain-specific cosmetic selectors (`youtube.com##.ytd-ad-slot-renderer`)
    cosmetic_domain: HashMap<String, Vec<String>>,
    /// Generic cosmetic selectors (`##.adsbygoogle`)
    cosmetic_generic: Vec<String>,
    /// Domains paused by the user via the Shield power button
    paused_hosts: HashSet<String>,
    /// Total parsed rules count
    total_rules: usize,
}

impl AdblockEngine {
    pub fn new() -> Self {
        let mut engine = Self::new_empty();
        engine.load_filter_list(BUILTIN_STARTER_FILTERS);
        engine
    }

    pub fn new_empty() -> Self {
        Self {
            blocked_hosts: HashSet::new(),
            exception_hosts: HashSet::new(),
            generichide_hosts: HashSet::new(),
            domain_rules: HashMap::new(),
            page_domain_rules: HashMap::new(),
            url_substr_rules: Vec::new(),
            cosmetic_domain: HashMap::new(),
            cosmetic_generic: Vec::new(),
            paused_hosts: HashSet::new(),
            total_rules: 0,
        }
    }

    pub fn merge_from(&mut self, other: AdblockEngine) {
        self.blocked_hosts.extend(other.blocked_hosts);
        self.exception_hosts.extend(other.exception_hosts);
        self.generichide_hosts.extend(other.generichide_hosts);
        for (k, v) in other.domain_rules {
            self.domain_rules.entry(k).or_default().extend(v);
        }
        for (k, v) in other.page_domain_rules {
            self.page_domain_rules.entry(k).or_default().extend(v);
        }
        if self.url_substr_rules.len() < 4000 {
            let room = 4000 - self.url_substr_rules.len();
            self.url_substr_rules.extend(other.url_substr_rules.into_iter().take(room));
        }
        for (k, v) in other.cosmetic_domain {
            let list = self.cosmetic_domain.entry(k).or_default();
            if list.len() < 400 {
                let room = 400 - list.len();
                list.extend(v.into_iter().take(room));
            }
        }
        if self.cosmetic_generic.len() < 3000 {
            let room = 3000 - self.cosmetic_generic.len();
            self.cosmetic_generic.extend(other.cosmetic_generic.into_iter().take(room));
        }
        self.total_rules = self.total_rules.saturating_add(other.total_rules);
    }

    pub fn clear_rules(&mut self) {
        self.blocked_hosts.clear();
        self.exception_hosts.clear();
        self.generichide_hosts.clear();
        self.domain_rules.clear();
        self.page_domain_rules.clear();
        self.url_substr_rules.clear();
        self.cosmetic_domain.clear();
        self.cosmetic_generic.clear();
        self.total_rules = 0;
        self.load_filter_list(BUILTIN_STARTER_FILTERS);
    }

    pub fn rule_count(&self) -> usize {
        self.total_rules
    }

    pub fn set_site_paused(&mut self, host: &str, paused: bool) {
        let norm = normalize_host(host);
        if norm.is_empty() {
            return;
        }
        if paused {
            self.paused_hosts.insert(norm);
        } else {
            self.paused_hosts.remove(&norm);
        }
    }

    pub fn is_site_paused(&self, host: &str) -> bool {
        let norm = normalize_host(host);
        if norm.is_empty() {
            return false;
        }
        check_host_hierarchy(&norm, &self.paused_hosts)
    }

    pub fn load_filter_list(&mut self, content: &str) {
        for raw_line in content.lines() {
            let line = raw_line.trim();
            if line.is_empty()
                || line.starts_with('!')
                || line.starts_with('[')
                || line.starts_with('#') && !line.starts_with("##")
            {
                continue;
            }

            // Cosmetic rules (`domain##selector` or `##selector`)
            if let Some((dom_part, sel_part)) = line.split_once("##") {
                // Skip extended/non-standard procedural selectors that invalidate standard CSS
                if sel_part.is_empty()
                    || sel_part.contains("+js(")
                    || sel_part.contains(":has-text(")
                    || sel_part.contains(":-abp-")
                    || sel_part.contains(":matches-")
                    || sel_part.contains(":xpath(")
                    || sel_part.contains(":upward(")
                    || sel_part.contains(":style(")
                    || sel_part.contains(":remove(")
                    || sel_part.contains(":remove-attr(")
                    || sel_part.contains(":remove-class(")
                    || sel_part.contains(":watch-attr(")
                    || sel_part.contains(":others(")
                    || sel_part.contains(":min-text-length(")
                    || sel_part.contains('{')
                    || sel_part.contains('}')
                    || sel_part.starts_with('^')
                {
                    continue;
                }
                if dom_part.is_empty() {
                    if self.cosmetic_generic.len() < 3000 {
                        self.cosmetic_generic.push(sel_part.to_string());
                        self.total_rules += 1;
                    }
                } else if !dom_part.contains('~') {
                    for d in dom_part.split(',') {
                        let d_norm = normalize_host(d);
                        if !d_norm.is_empty() {
                            let list = self.cosmetic_domain.entry(d_norm).or_default();
                            if list.len() < 400 {
                                list.push(sel_part.to_string());
                                self.total_rules += 1;
                            }
                        }
                    }
                }
                continue;
            }

            // Ignore cosmetic exception lines (`#@#`) and scriptlets (`##+js`)
            if line.contains("#@#") || line.contains("#?#") {
                continue;
            }

            // Hosts-file format (`0.0.0.0 ads.example.com` or `127.0.0.1 tracker.net`)
            if line.starts_with("0.0.0.0 ") || line.starts_with("127.0.0.1 ") {
                if let Some(host_tok) = line.split_whitespace().nth(1) {
                    let h = normalize_host(host_tok);
                    if !h.is_empty() && h != "localhost" && h.contains('.') {
                        if self.blocked_hosts.insert(h) {
                            self.total_rules += 1;
                        }
                    }
                }
                continue;
            }

            // Exception rules (`@@||domain^` and `@@||domain^$generichide`)
            // Only treat completely unconditional exceptions (no `$domain=`, `$script`, etc.)
            // as global host exemptions so scoped exceptions never disable major ad networks.
            if let Some(rest) = line.strip_prefix("@@") {
                let (pattern, opts) = split_options(rest);
                if opts.is_empty() {
                    if let Some(dom) = extract_pure_domain_anchor(pattern) {
                        if self.exception_hosts.insert(dom) {
                            self.total_rules += 1;
                        }
                    }
                } else {
                    let is_generichide = opts
                        .split(',')
                        .any(|tok| matches!(tok.trim().to_ascii_lowercase().as_str(), "generichide" | "ghide"));
                    if is_generichide {
                        if let Some(dom) = extract_pure_domain_anchor(pattern) {
                            if self.generichide_hosts.insert(dom) {
                                self.total_rules += 1;
                            }
                        }
                    }
                }
                continue;
            }

            // Standard network filter rules
            let (pattern, opts_str) = split_options(line);
            if pattern.is_empty() || pattern.starts_with('/') && pattern.ends_with('/') {
                // Skip raw regex filters for speed
                continue;
            }

            let parsed_opts = parse_options(opts_str);
            if parsed_opts.skip {
                continue;
            }

            // Fast path: pure `||domain.com^` with no options -> O(1) HashSet!
            if parsed_opts.is_plain() {
                if let Some(dom) = extract_pure_domain_anchor(pattern) {
                    if self.blocked_hosts.insert(dom) {
                        self.total_rules += 1;
                    }
                    continue;
                }
            }

            // Domain-anchored rule with path or options (`||example.com/ads*` or `||example.com^$third-party`)
            if let Some(after_anchor) = pattern.strip_prefix("||") {
                let (dom_raw, path_raw) = split_anchor_domain_and_path(after_anchor);
                let dom = normalize_host(dom_raw);
                if !dom.is_empty() && dom.contains('.') && !dom.contains('*') {
                    let clean_path = path_raw.trim_matches(['^', '*']).to_ascii_lowercase();
                    let rule = FilterRule {
                        domain: dom.clone(),
                        path_substr: clean_path,
                        third_party_only: parsed_opts.third_party_only,
                        type_mask: parsed_opts.type_mask,
                        include_domains: parsed_opts.include_domains,
                        exclude_domains: parsed_opts.exclude_domains,
                        deny_allow_domains: parsed_opts.deny_allow_domains,
                    };
                    self.domain_rules.entry(dom).or_default().push(rule);
                    self.total_rules += 1;
                    continue;
                }
            }

            // Page-domain-scoped wildcard rules (e.g. `*$script,3p,denyallow=...,domain=ryuugames.com|...`)
            if (pattern == "*" || pattern.is_empty())
                && !parsed_opts.include_domains.is_empty()
                && (parsed_opts.third_party_only
                    || parsed_opts.type_mask != 0
                    || !parsed_opts.deny_allow_domains.is_empty())
            {
                let shared_rule = FilterRule {
                    domain: String::new(),
                    path_substr: String::new(),
                    third_party_only: parsed_opts.third_party_only,
                    type_mask: parsed_opts.type_mask,
                    include_domains: Vec::new(), // already keyed by page domain
                    exclude_domains: parsed_opts.exclude_domains,
                    deny_allow_domains: parsed_opts.deny_allow_domains,
                };
                for inc in parsed_opts.include_domains {
                    let inc_clean = inc.trim_end_matches(".*").to_string();
                    if !inc_clean.is_empty() && !inc_clean.contains('*') {
                        self.page_domain_rules
                            .entry(inc_clean)
                            .or_default()
                            .push(shared_rule.clone());
                    }
                }
                self.total_rules += 1;
                continue;
            }

            // Compact path-pattern rules (keep bounded so matching stays microseconds)
            if self.url_substr_rules.len() < 4000 {
                let clean = pattern.trim_matches(['|', '^', '*']).to_ascii_lowercase();
                let min_len = if clean.starts_with('/') { 7 } else { 10 };
                if clean.len() >= min_len && !clean.contains('*') && !clean.contains('^') {
                    self.url_substr_rules.push(FilterRule {
                        domain: String::new(),
                        path_substr: clean,
                        third_party_only: parsed_opts.third_party_only,
                        type_mask: parsed_opts.type_mask,
                        include_domains: parsed_opts.include_domains,
                        exclude_domains: parsed_opts.exclude_domains,
                        deny_allow_domains: parsed_opts.deny_allow_domains,
                    });
                    self.total_rules += 1;
                }
            }
        }
    }

    pub fn should_block(&self, request_url: &str, page_url: &str, resource_type: ResourceType) -> bool {
        // Never block top-level user navigations
        if resource_type == ResourceType::Document {
            return false;
        }
        let req_host = extract_host_lower(request_url);
        if req_host.is_empty() {
            return false;
        }
        let page_host = extract_host_lower(page_url);

        // Respect per-site power switch
        if !page_host.is_empty() && check_host_hierarchy(&page_host, &self.paused_hosts) {
            return false;
        }

        // Respect allowlist exceptions
        if check_host_hierarchy(&req_host, &self.exception_hosts) {
            return false;
        }

        // 1. O(1) pure domain / subdomain lookup
        if check_host_hierarchy(&req_host, &self.blocked_hosts) {
            return true;
        }

        let is_third_party = !page_host.is_empty() && !same_site(&req_host, &page_host);
        let rt_bit = type_bit(resource_type);
        let req_lower = request_url.to_ascii_lowercase();

        // 2. Domain-anchored constrained rules
        let mut cursor = req_host.as_str();
        loop {
            if let Some(rules) = self.domain_rules.get(cursor) {
                for rule in rules {
                    if rule_matches(rule, &req_host, &req_lower, &page_host, is_third_party, rt_bit) {
                        return true;
                    }
                }
            }
            if let Some(dot) = cursor.find('.') {
                cursor = &cursor[dot + 1..];
            } else {
                break;
            }
        }

        // 3. Page-scoped wildcard rules (e.g. `*$script,3p,denyallow=...,domain=ryuugames.com`)
        if !page_host.is_empty() {
            let mut pcur = page_host.as_str();
            loop {
                if let Some(rules) = self.page_domain_rules.get(pcur) {
                    for rule in rules {
                        if rule_matches(rule, &req_host, &req_lower, &page_host, is_third_party, rt_bit) {
                            return true;
                        }
                    }
                }
                if let Some(dot) = pcur.find('.') {
                    pcur = &pcur[dot + 1..];
                } else {
                    break;
                }
            }
        }

        // 4. Small URL substring ruleset
        for rule in &self.url_substr_rules {
            if rule_matches(rule, &req_host, &req_lower, &page_host, is_third_party, rt_bit) {
                return true;
            }
        }

        false
    }

    pub fn cosmetic_css_for_page(&self, page_url: &str) -> String {
        let is_http = page_url.as_bytes().get(..7).map(|b| b.eq_ignore_ascii_case(b"http://")).unwrap_or(false)
            || page_url.as_bytes().get(..8).map(|b| b.eq_ignore_ascii_case(b"https://")).unwrap_or(false);
        if !is_http {
            return String::new();
        }
        let page_host = extract_host_lower(page_url);
        if page_host.is_empty() || check_host_hierarchy(&page_host, &self.paused_hosts) {
            return String::new();
        }

        let mut selectors: Vec<&str> = Vec::new();
        let mut seen: HashSet<&str> = HashSet::new();

        // Emit domain-specific selectors FIRST so per-site rules (YouTube, Ryuugames, etc.)
        // are never truncated when generic lists are large.
        if !page_host.is_empty() {
            let mut cursor = page_host.as_str();
            loop {
                if let Some(list) = self.cosmetic_domain.get(cursor) {
                    for s in list {
                        if seen.insert(s.as_str()) {
                            selectors.push(s.as_str());
                        }
                    }
                }
                if let Some(dot) = cursor.find('.') {
                    cursor = &cursor[dot + 1..];
                } else {
                    break;
                }
            }
        }

        let skip_generic = !page_host.is_empty()
            && check_host_hierarchy(&page_host, &self.generichide_hosts);
        if !skip_generic {
            for s in &self.cosmetic_generic {
                if seen.insert(s.as_str()) {
                    selectors.push(s.as_str());
                }
            }
        }

        if selectors.is_empty() {
            return String::new();
        }
        // Emit in small chunks so a single unusual selector from an external list can never invalidate all other rules
        let mut out = String::with_capacity(selectors.len() * 24);
        for chunk in selectors.chunks(16) {
            out.push_str(&chunk.join(","));
            out.push_str("{display:none!important;}\n");
        }
        out
    }
}

struct ParsedOptions {
    third_party_only: bool,
    type_mask: u8,
    include_domains: Vec<String>,
    exclude_domains: Vec<String>,
    deny_allow_domains: Vec<String>,
    skip: bool,
}

impl ParsedOptions {
    fn is_plain(&self) -> bool {
        !self.third_party_only
            && self.type_mask == 0
            && self.include_domains.is_empty()
            && self.exclude_domains.is_empty()
            && self.deny_allow_domains.is_empty()
    }
}

fn split_options(line: &str) -> (&str, &str) {
    if let Some(idx) = line.rfind('$') {
        (&line[..idx], &line[idx + 1..])
    } else {
        (line, "")
    }
}

fn parse_options(opts: &str) -> ParsedOptions {
    let mut out = ParsedOptions {
        third_party_only: false,
        type_mask: 0,
        include_domains: Vec::new(),
        exclude_domains: Vec::new(),
        deny_allow_domains: Vec::new(),
        skip: false,
    };
    if opts.is_empty() {
        return out;
    }
    let mut saw_document = false;
    let mut saw_popup = false;
    for tok in opts.split(',') {
        let t = tok.trim();
        if t.is_empty() {
            continue;
        }
        match t {
            "third-party" | "3p" | "strict3p" => out.third_party_only = true,
            "~third-party" | "1p" | "first-party" => out.skip = true,
            "script" => out.type_mask |= MASK_SCRIPT,
            "image" => out.type_mask |= MASK_IMAGE,
            "stylesheet" | "css" => out.type_mask |= MASK_STYLE,
            "xmlhttprequest" | "xhr" | "fetch" | "ping" => out.type_mask |= MASK_XHR,
            "subdocument" | "frame" => out.type_mask |= MASK_SUBDOC,
            "media" => out.type_mask |= MASK_MEDIA,
            "popup" | "popunder" => {
                saw_popup = true;
                out.type_mask |= MASK_POPUP;
            }
            "document" | "doc" => saw_document = true,
            "important" | "all" | "match-case" => {}
            "csp" | "redirect" | "redirect-rule" | "removeparam" | "badfilter" | "generichide" | "elemhide" => {
                out.skip = true;
            }
            _ if t.starts_with("domain=") || t.starts_with("from=") => {
                let list = if let Some(v) = t.strip_prefix("domain=") { v } else { &t[5..] };
                for d in list.split('|') {
                    if let Some(ex) = d.strip_prefix('~') {
                        let norm = normalize_host(ex);
                        if !norm.is_empty() {
                            out.exclude_domains.push(norm);
                        }
                    } else {
                        let norm = normalize_host(d);
                        if !norm.is_empty() {
                            out.include_domains.push(norm);
                        }
                    }
                }
            }
            _ if t.starts_with("denyallow=") => {
                for d in t[10..].split('|') {
                    let norm = normalize_host(d);
                    if !norm.is_empty() {
                        out.deny_allow_domains.push(norm);
                    }
                }
            }
            _ => {
                // Skip rules with unrecognized/unsupported modifiers (header=, replace=,
                // redirect-rule=, urlskip=, to=, ~script, ~image, ~xhr, ~3p, etc.)
                // so they never widen into a false whole-domain block.
                out.skip = true;
            }
        }
    }
    if saw_document && !saw_popup && (out.type_mask & !MASK_POPUP) == 0 {
        out.skip = true;
    }
    out
}

fn extract_pure_domain_anchor(pattern: &str) -> Option<String> {
    let rest = pattern.strip_prefix("||")?;
    let trimmed = rest.strip_suffix('^').unwrap_or(rest);
    if trimmed.is_empty()
        || trimmed.contains('/')
        || trimmed.contains('*')
        || trimmed.contains('^')
        || !trimmed.contains('.')
    {
        return None;
    }
    let norm = normalize_host(trimmed);
    if norm.is_empty() {
        None
    } else {
        Some(norm)
    }
}

fn split_anchor_domain_and_path(after_anchor: &str) -> (&str, &str) {
    for (i, ch) in after_anchor.char_indices() {
        if ch == '/' || ch == '^' || ch == '?' {
            return (&after_anchor[..i], &after_anchor[i..]);
        }
    }
    (after_anchor, "")
}

fn rule_matches(
    rule: &FilterRule,
    req_host: &str,
    req_lower: &str,
    page_host: &str,
    is_third_party: bool,
    rt_bit: u8,
) -> bool {
    if rule.third_party_only && !is_third_party {
        return false;
    }
    if (rule.type_mask & MASK_POPUP) != 0 && (rule.type_mask & !MASK_POPUP) == 0 {
        // Pure `$popup` rule only applies to popup/new-window requests
        if rt_bit != MASK_POPUP {
            return false;
        }
    } else if rule.type_mask != 0 && (rule.type_mask & rt_bit) == 0 {
        return false;
    }
    if !rule.deny_allow_domains.is_empty()
        && rule.deny_allow_domains.iter().any(|d| host_matches_pattern(req_host, d))
    {
        return false;
    }
    if !rule.exclude_domains.is_empty() && !page_host.is_empty() {
        if rule.exclude_domains.iter().any(|d| host_matches(page_host, d)) {
            return false;
        }
    }
    if !rule.include_domains.is_empty() {
        if page_host.is_empty() || !rule.include_domains.iter().any(|d| host_matches(page_host, d)) {
            return false;
        }
    }
    if !rule.path_substr.is_empty() && !path_matches_wildcard(req_lower, &rule.path_substr) {
        return false;
    }
    true
}

fn host_matches_pattern(host: &str, pat: &str) -> bool {
    if let Some(prefix) = pat.strip_suffix(".*") {
        // e.g. `streamtape.*` matches `streamtape.com`, `sub.streamtape.to`, etc.
        if host.starts_with(prefix) && host.as_bytes().get(prefix.len()) == Some(&b'.') {
            return true;
        }
        let needle = format!(".{}.", prefix);
        return host.contains(&needle);
    }
    host_matches(host, pat)
}

fn path_matches_wildcard(haystack: &str, pattern: &str) -> bool {
    if !pattern.contains('*') {
        return haystack.contains(pattern);
    }
    let mut rest = haystack;
    for part in pattern.split('*') {
        if part.is_empty() {
            continue;
        }
        if let Some(pos) = rest.find(part) {
            rest = &rest[pos + part.len()..];
        } else {
            return false;
        }
    }
    true
}

fn normalize_host(s: &str) -> String {
    let mut h = s.trim().to_ascii_lowercase();
    if let Some(rest) = h.strip_prefix('[') {
        if let Some((ip6, _)) = rest.split_once(']') {
            return ip6.to_string();
        }
    }
    if let Some((no_port, _)) = h.split_once(':') {
        h = no_port.to_string();
    }
    let h = h.strip_prefix("www.").unwrap_or(&h);
    h.trim_matches('.').to_string()
}

pub fn extract_host_lower(url: &str) -> String {
    let s = url.trim();
    let after = if let Some(idx) = s.find("://") {
        &s[idx + 3..]
    } else {
        s
    };
    let auth = after.split(['/', '?', '#']).next().unwrap_or("");
    let host_port = auth.rsplit('@').next().unwrap_or(auth);
    normalize_host(host_port)
}

fn check_host_hierarchy(host: &str, set: &HashSet<String>) -> bool {
    let mut cursor = host;
    loop {
        if set.contains(cursor) {
            return true;
        }
        if let Some(dot) = cursor.find('.') {
            cursor = &cursor[dot + 1..];
        } else {
            return false;
        }
    }
}

fn host_matches(host: &str, rule_domain: &str) -> bool {
    host == rule_domain || (host.len() > rule_domain.len() && host.ends_with(rule_domain) && host.as_bytes()[host.len() - rule_domain.len() - 1] == b'.')
}

fn same_site(a: &str, b: &str) -> bool {
    if a == b {
        return true;
    }
    let root_a = registrable_approx(a);
    let root_b = registrable_approx(b);
    !root_a.is_empty() && root_a == root_b
}

fn registrable_approx(host: &str) -> &str {
    let parts: Vec<&str> = host.split('.').collect();
    if parts.len() <= 2 {
        return host;
    }
    let last = parts[parts.len() - 1];
    let second = parts[parts.len() - 2];
    // Handle common two-part ccTLDs like .co.uk, .com.ph
    if last.len() == 2 && matches!(second, "co" | "com" | "org" | "net" | "gov" | "edu") && parts.len() >= 3 {
        let idx = host.len() - (parts[parts.len() - 3].len() + second.len() + last.len() + 2);
        &host[idx..]
    } else {
        let idx = host.len() - (second.len() + last.len() + 1);
        &host[idx..]
    }
}

static GLOBAL_ENGINE: OnceLock<RwLock<AdblockEngine>> = OnceLock::new();

pub fn global_engine() -> &'static RwLock<AdblockEngine> {
    GLOBAL_ENGINE.get_or_init(|| RwLock::new(AdblockEngine::new()))
}

/// Built-in core uBlock/tracker starter list so blocking works immediately offline on first launch.
const BUILTIN_STARTER_FILTERS: &str = r#"
! Nanami Shield Built-in Core Filters
||doubleclick.net^
||googlesyndication.com^
||googleadservices.com^
||googletagservices.com^
||googletagmanager.com^
||google-analytics.com^
||pagead2.googlesyndication.com^
||adservice.google.com^
||adnxs.com^
||adsrvr.org^
||amazon-adsystem.com^
||taboola.com^
||outbrain.com^
||criteo.com^
||criteo.net^
||pubmatic.com^
||rubiconproject.com^
||openx.net^
||casalemedia.com^
||smartadserver.com^
||scorecardresearch.com^
||quantserve.com^
||hotjar.com^
||clarity.ms^
||mixpanel.com^
||segment.io^
||amplitude.com^
||fullstory.com^
||popads.net^
||popcash.net^
||propellerads.com^
||ahuramazda.org^
||pinkyplayground.org^
||aichattings.com^
||l.erodalabs.com^
||l.erodatalabs.com^
||golove.ai^$popup
||joyfun.ai^$popup
||dreemy.ai^$popup
||theporndude.com^$popup
&ag_custom_domain=
*$script,3p,denyallow=ryuugames.com|cloudflare.com|cloudflareinsights.com|googleapis.com|gstatic.com|jquery.com|jsdelivr.net|cdnjs.cloudflare.com|wp.com|wordpress.org|gravatar.com,domain=ryuugames.com
||mgid.com^
||revcontent.com^
||zedo.com^
||advertising.com^
||bidswitch.net^
||sharethrough.com^
||triplelift.com^
||yieldmo.com^
||33across.com^
||spotxchange.com^
||moatads.com^
||doubleverify.com^
||adsafeprotected.com^
||bat.bing.com^
||analytics.tiktok.com^
||ads-twitter.com^
||ads.reddit.com^
||events.redditmedia.com^
||metrika.yandex.ru^
||mc.yandex.ru^
||connect.facebook.net/signals^
||youtube.com/api/stats/ads^
||youtube.com/pagead/^
||youtube.com/ptracking^
||youtube.com/get_midroll_info^
||youtube.com/youtubei/v1/log_event^
||youtube.com/youtubei/v1/ad_break^
||youtube.com/api/stats/qoe?*&adformat=
||jnn-pa.googleapis.com^
||googleads.g.doubleclick.net^
||ad.doubleclick.net^
||static.doubleclick.net^
/ads.js
/pagead.js
/adsbygoogle.js
/adframe.js
/show_ads.js
/prebid.js
##.adsbygoogle
##ins.adsbygoogle
##[id^="google_ads_iframe"]
##.sponsored-content
##.adsbox
##.ad-box
##.ad_box
##.ad-banner
##.banner-ad
##.banner_ad
##.ad-slot
##.ad-unit
##.ad-container
##.ad-wrapper
##.textAd
##.text_ad
##.text_ads
##.text-ad
##.text-ads
##.text-ad-links
##.pub_300x250
##.pub_300x250m
##.pub_728x90
###AdHeader
###AdContainer
###AD_Top
###ad-banner
###adsbox
##[data-ad-slot]
##[data-ad-client]
youtube.com##ytd-ad-slot-renderer
youtube.com##ytd-in-feed-ad-layout-renderer
youtube.com##ytd-promoted-sparkles-web-renderer
youtube.com##ytd-promoted-sparkles-text-search-renderer
youtube.com##ytd-display-ad-renderer
youtube.com##ytd-action-companion-ad-renderer
youtube.com##ytd-banner-promo-renderer
youtube.com##ytd-statement-banner-renderer
youtube.com##ytm-promoted-sparkles-web-renderer
youtube.com##ytm-ad-slot-renderer
youtube.com###masthead-ad
youtube.com###player-ads
youtube.com##.ytp-ad-module
youtube.com##.ytp-ad-overlay-container
youtube.com##.ytp-ad-image-overlay
youtube.com##ad-slot-renderer
youtube.com##ytd-search-pyv-renderer
youtube.com##ytd-promoted-video-renderer
youtube.com##ytd-compact-promoted-video-renderer
youtube.com##ytd-brand-video-singleton-renderer
youtube.com##ytd-brand-video-shelf-renderer
youtube.com##ytm-promoted-sparkles-text-search-renderer
youtube.com##ytm-promoted-video-renderer
youtube.com##ytm-in-feed-ad-layout-renderer
youtube.com##ytm-companion-ad-renderer
youtube.com##ytm-brand-video-singleton-renderer
youtube.com##ytm-brand-video-shelf-renderer
youtube.com##feed-ad-metadata-view-model
youtube.com##ad-avatar-lockup-view-model
youtube.com##yt-ad-badge-view-model
youtube.com##ad-badge-view-model
youtube.com##ytd-engagement-panel-section-list-renderer[target-id="engagement-panel-ads"]
youtube.com##ytd-rich-item-renderer:has(ytd-ad-slot-renderer, ad-slot-renderer)
youtube.com##ytd-item-section-renderer:has(> #contents > ytd-ad-slot-renderer:only-child)
youtube.com##ytm-item-section-renderer:has(ad-slot-renderer, ytm-ad-slot-renderer, ytm-promoted-sparkles-text-search-renderer, ytm-promoted-sparkles-web-renderer, ytm-promoted-video-renderer)
youtube.com##ytm-rich-item-renderer:has(ad-slot-renderer, ytm-ad-slot-renderer)
ryuugames.com###wpfront-notification-bar
ryuugames.com###wpfront-notification-bar-spacer
ryuugames.com###wpfront-notification-bar-open-button
ryuugames.com##.wpfront-notification-bar-container
ryuugames.com##[data-shb]
ryuugames.com##iframe[srcdoc][sandbox*="allow-popups"]
ryuugames.com##.td-banner-wrap-full
ryuugames.com##.td-a-rec
ryuugames.com##.ryuu-ad
ryuugames.com##[class*="adbuster" i]
ryuugames.com###block-32
ryuugames.com###block-34
ryuugames.com###block-39
ryuugames.com##a[href*="ag_custom_domain="]
ryuugames.com##[href^="https://aichattings.com/"]
ryuugames.com##[href^="https://pinkyplayground.org/"]
ryuugames.com##[href^="https://golove.ai/"]
ryuugames.com##[href^="https://joyfun.ai/"]
ryuugames.com##[href^="https://www.dreemy.ai/"]
ryuugames.com##[href^="https://dreemy.ai/"]
ryuugames.com##[href^="https://l.erodalabs.com/"]
ryuugames.com##[href^="https://l.erodatalabs.com/"]
ryuugames.com##a[href^="https://theporndude.com/"]
ryuugames.com##li:has(> a[href*="ag_custom_domain="])
ryuugames.com##li:has(> a[href*="pinkyplayground.org"])
ryuugames.com##li:has(> a[href*="joyfun.ai"])
ryuugames.com##li:has(> a[href*="dreemy.ai"])
@@||adshnk.com^$generichide
@@||adshrink.it^$generichide
||free-content.pro^
||best-links.org^
||adtogametrk.com^
||litl.cc^$popup
||veepn.g2afse.com^
||nullrefer.ir^$popup
||anchoreth.com/nor-r.html^
||adshnk.com/nor-r.html^
||t5rtfgvb.pro^
||search.bergfried.tech^
||networkloop.xyz^
||azpresearch.club^
||mightreservoir.com^
||rotation.ads-not-by-this-site.de^
||af.xdock.co^
||bodelen.com^
||earandmarketing.com^
||erdecisesgeorg.info^
||pairom.com^
||ecpms.net^
||landing.candynetwork.ai^
||inmobicdn.net^
adshnk.com##.custom-desktop-banner
adshnk.com###banner-container-adguardx
adshnk.com###t_modal
adshnk.com###si_modal
adshnk.com##.custom-modal
adshnk.com##.fc-ab-root
adshnk.com##.fc-dialog-overlay
adshnk.com##iframe[src*="free-content.pro"]
adshnk.com##iframe[src*="best-links.org"]
adshnk.com##iframe[src*="mightreservoir.com"]
adshrink.it##.custom-desktop-banner
adshrink.it###banner-container-adguardx
adshrink.it###t_modal
adshrink.it###si_modal
adshrink.it##.custom-modal
adshrink.it##.fc-ab-root
adshrink.it##.fc-dialog-overlay
adshrink.it##iframe[src*="free-content.pro"]
adshrink.it##iframe[src*="best-links.org"]
adshrink.it##iframe[src*="mightreservoir.com"]
anchoreth.com###banner-container-adguardx
"#;

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn blocks_known_ad_domains_and_respects_pause() {
        let mut engine = AdblockEngine::new();
        assert!(engine.should_block(
            "https://pagead2.googlesyndication.com/pagead/js/adsbygoogle.js",
            "https://example.com/",
            ResourceType::Script
        ));
        assert!(!engine.should_block(
            "https://example.com/app.js",
            "https://example.com/",
            ResourceType::Script
        ));

        engine.set_site_paused("example.com", true);
        assert!(engine.is_site_paused("www.example.com"));
        assert!(!engine.should_block(
            "https://pagead2.googlesyndication.com/pagead/js/adsbygoogle.js",
            "https://example.com/",
            ResourceType::Script
        ));
    }

    #[test]
    fn parses_custom_ubo_and_hosts_rules() {
        let mut engine = AdblockEngine::new();
        engine.load_filter_list(
            "0.0.0.0 eviltracker.test\n||promo.site.org/banner$third-party\n@@||allowed.eviltracker.test^\nnews.test##.sticky-ad\n",
        );
        assert!(engine.should_block("https://sub.eviltracker.test/x.js", "https://news.test/", ResourceType::Script));
        assert!(!engine.should_block("https://allowed.eviltracker.test/x.js", "https://news.test/", ResourceType::Script));
        assert!(engine.should_block("https://promo.site.org/banner.png", "https://news.test/", ResourceType::Image));
        assert!(!engine.should_block("https://promo.site.org/banner.png", "https://site.org/", ResourceType::Image));
        let css = engine.cosmetic_css_for_page("https://news.test/article");
        assert!(css.contains(".sticky-ad"));
    }

    #[test]
    fn blocks_popup_and_denyallow_wildcard_rules() {
        let mut engine = AdblockEngine::new();
        engine.load_filter_list(
            "||evilpop.test^$popup\n*$script,3p,denyallow=mega.nz|cdn.*,domain=games.test\n",
        );
        // Pure $popup rule blocks popups on any page, not normal script fetches on other pages
        assert!(engine.should_block("https://evilpop.test/ad", "https://games.test/", ResourceType::Popup));
        assert!(engine.should_block("https://evilpop.test/ad", "https://other.test/", ResourceType::Popup));
        assert!(!engine.should_block("https://evilpop.test/lib.js", "https://other.test/", ResourceType::Script));
        // Page-scoped 3p script denyallow blocks unknown 3p ad scripts while keeping 1p and allowed CDNs
        assert!(engine.should_block("https://random-ad.org/1/abc", "https://games.test/", ResourceType::Script));
        assert!(!engine.should_block("https://games.test/wp-content/app.js", "https://games.test/", ResourceType::Script));
        assert!(!engine.should_block("https://mega.nz/embed.js", "https://games.test/", ResourceType::Script));
        assert!(!engine.should_block("https://static.cdn.org/a.js", "https://games.test/", ResourceType::Script));
        // Built-in adbuster rules block ryuugames ad scripts (including DGA .cfd) and popups while keeping age-gate 1p
        assert!(engine.should_block("https://ahuramazda.org/1/52596c4daf2a259b628ea68fc6691b5e", "https://www.ryuugames.com/", ResourceType::Script));
        assert!(engine.should_block("https://6cko3r562hm57.g1v92f1xmm2fn8ihnf.cfd/k2BzwmiretmJnWI9In4MFpyNh/JVQjA", "https://www.ryuugames.com/", ResourceType::Script));
        assert!(!engine.should_block("https://www.ryuugames.com/wp-content/plugins/age-gate/dist/age-gate.js?ver=3.7.2", "https://www.ryuugames.com/", ResourceType::Script));
        assert!(!engine.should_block("https://www.ryuugames.com/wp-json/age-gate/v3/check", "https://www.ryuugames.com/", ResourceType::Xhr));
        assert!(engine.should_block("https://evil.example/?x=1&ag_custom_domain=welcomebar", "https://www.ryuugames.com/", ResourceType::Popup));
        let ryuu_css = engine.cosmetic_css_for_page("https://www.ryuugames.com/");
        assert!(ryuu_css.contains("#wpfront-notification-bar"));
        assert!(ryuu_css.contains("[data-shb]"));
    }

    #[test]
    fn skips_unhandled_modifiers_merges_and_prioritizes_domain_cosmetic_css() {
        let mut engine = AdblockEngine::new();
        engine.load_filter_list(
            "||workers.dev^$header=x-target-domain:pagead2.googlesyndication.com\n\
             ||example.com^$redirect-rule=noop.js\n\
             ||site.org^$~script\n\
             ||foo.net^$to=~bar.net\n\
             ||test.dev^$urlskip=u\n",
        );
        assert!(!engine.should_block("https://my-app.workers.dev/app.js", "https://my-app.workers.dev/", ResourceType::Script));
        assert!(!engine.should_block("https://example.com/main.js", "https://example.com/", ResourceType::Script));
        assert!(!engine.should_block("https://site.org/data.json", "https://site.org/", ResourceType::Xhr));
        assert!(!engine.should_block("https://foo.net/img.png", "https://other.org/", ResourceType::Image));
        assert!(!engine.should_block("https://test.dev/x.js", "https://other.org/", ResourceType::Script));

        engine.set_site_paused("paused.example", true);
        let mut batch = AdblockEngine::new_empty();
        batch.load_filter_list("||merged-ad.test^\n");
        engine.merge_from(batch);
        assert!(engine.is_site_paused("paused.example"));
        assert!(engine.should_block("https://merged-ad.test/ad.js", "https://news.test/", ResourceType::Script));

        let yt_css = engine.cosmetic_css_for_page("https://www.youtube.com/results?search_query=test");
        let idx_yt_slot = yt_css.find("ytd-ad-slot-renderer").expect("ytd-ad-slot-renderer missing");
        let idx_ad_slot = yt_css.find("ad-slot-renderer").expect("ad-slot-renderer missing");
        let idx_pyv = yt_css.find("ytd-search-pyv-renderer").expect("ytd-search-pyv-renderer missing");
        let idx_ytm = yt_css.find("ytm-promoted-sparkles-text-search-renderer").expect("ytm search ad missing");
        let idx_gen = yt_css.find(".adsbygoogle").expect(".adsbygoogle missing");
        assert!(idx_yt_slot < idx_gen && idx_ad_slot < idx_gen && idx_pyv < idx_gen && idx_ytm < idx_gen);
    }

    #[test]
    fn respects_generichide_on_adshrink_while_blocking_site_ads() {
        let engine = AdblockEngine::new();
        let adshnk_css = engine.cosmetic_css_for_page("https://adshnk.com/AXiJLa");
        assert!(adshnk_css.contains(".custom-desktop-banner"));
        assert!(adshnk_css.contains("#t_modal"));
        assert!(adshnk_css.contains("#si_modal"));
        assert!(adshnk_css.contains(".custom-modal"));
        assert!(!adshnk_css.contains(".adsbox"));
        assert!(engine.should_block("https://free-content.pro/s?EDQsU0O5", "https://adshnk.com/AXiJLa", ResourceType::Subdocument));
        assert!(engine.should_block("https://litl.cc/nkimj", "https://anchoreth.com/r-adsh", ResourceType::Popup));
        assert!(engine.should_block("https://nullrefer.ir/?https://anchoreth.com/nor-r.html", "https://adshnk.com/YcMZWm", ResourceType::Popup));
        assert!(engine.should_block("https://anchoreth.com/nor-r.html", "https://adshnk.com/YcMZWm", ResourceType::Popup));
        assert!(!engine.should_block("https://anchoreth.com/r-adsh?t=i&v=abc", "https://adshnk.com/YcMZWm", ResourceType::Document));
        assert!(engine.should_block("https://search.bergfried.tech/v4.2/balancer/?pid=networkloop", "https://adshnk.com/YcMZWm", ResourceType::Popup));
    }
}
