//! Pure Rust, zero-dependency Local Wi-Fi LAN interdevice sync for Nanami Browser.
//!
//! Any device running Nanami Browser on the same Wi-Fi network broadcasts a tiny
//! UDP presence beacon on port 47291 containing its device name, platform, and
//! currently open page (only when LAN sync is enabled and viewing http/https).
//! Zero cloud servers, zero accounts, zero external crates.

use std::collections::HashMap;
use std::net::UdpSocket;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Mutex, OnceLock};
use std::thread;
use std::time::{Duration, Instant, SystemTime, UNIX_EPOCH};

pub const LAN_DISCOVERY_PORT: u16 = 47291;
pub const LAN_SYNC_PROTOCOL_VERSION: u16 = 1;
const PEER_TTL_SECS: u64 = 18;

#[derive(Debug, Clone)]
pub struct LanPeer {
    pub device_id: String,
    pub device_name: String,
    pub platform: String,
    pub url: String,
    pub title: String,
    pub last_seen: Instant,
}

struct SyncState {
    started: bool,
    device_id: String,
    device_name: String,
    platform: String,
    current_url: String,
    current_title: String,
    peers: HashMap<String, LanPeer>,
}

impl SyncState {
    fn new() -> Self {
        let nanos = SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .map(|d| d.as_nanos())
            .unwrap_or(1);
        let pid = std::process::id();
        let device_id = format!("{:x}-{:x}", pid, (nanos & 0xFFFF_FFFF) as u32);
        let fallback_name = std::env::var("COMPUTERNAME")
            .or_else(|_| std::env::var("HOSTNAME"))
            .unwrap_or_else(|_| "Nanami Device".to_string());
        Self {
            started: false,
            device_id,
            device_name: sanitize_field(&fallback_name),
            platform: if cfg!(target_os = "android") {
                "Android".to_string()
            } else {
                "Windows".to_string()
            },
            current_url: String::new(),
            current_title: String::new(),
            peers: HashMap::new(),
        }
    }
}

static SYNC_ENABLED: AtomicBool = AtomicBool::new(true);
static SYNC_STATE: OnceLock<Mutex<SyncState>> = OnceLock::new();

fn state() -> &'static Mutex<SyncState> {
    SYNC_STATE.get_or_init(|| Mutex::new(SyncState::new()))
}

fn sanitize_field(s: &str) -> String {
    s.chars()
        .map(|c| match c {
            '|' | '\n' | '\r' | '\t' => ' ',
            _ => c,
        })
        .take(240)
        .collect::<String>()
        .trim()
        .to_string()
}

fn build_beacon(st: &SyncState) -> Option<String> {
    let url = st.current_url.trim();
    if !(url.starts_with("http://") || url.starts_with("https://")) {
        return None;
    }
    let title = if st.current_title.is_empty() {
        crate::format_display_host(url)
    } else {
        st.current_title.clone()
    };
    Some(format!(
        "NANAMI1|{}|{}|{}|{}|{}",
        st.device_id,
        sanitize_field(&st.device_name),
        sanitize_field(&st.platform),
        sanitize_field(url),
        sanitize_field(&title)
    ))
}

fn send_beacon_once(payload: &str) {
    if let Ok(sock) = UdpSocket::bind("0.0.0.0:0") {
        let _ = sock.set_broadcast(true);
        let target = format!("255.255.255.255:{LAN_DISCOVERY_PORT}");
        let _ = sock.send_to(payload.as_bytes(), target);
    }
}

fn parse_beacon(raw: &str) -> Option<LanPeer> {
    let mut parts = raw.splitn(6, '|');
    if parts.next()? != "NANAMI1" {
        return None;
    }
    let device_id = parts.next()?.trim().to_string();
    let device_name = parts.next()?.trim().to_string();
    let platform = parts.next()?.trim().to_string();
    let url = parts.next()?.trim().to_string();
    let title = parts.next().unwrap_or("").trim().to_string();

    if device_id.is_empty() || !(url.starts_with("http://") || url.starts_with("https://")) {
        return None;
    }
    Some(LanPeer {
        device_id,
        device_name: if device_name.is_empty() {
            "Nanami Device".to_string()
        } else {
            device_name
        },
        platform: if platform.is_empty() {
            "Device".to_string()
        } else {
            platform
        },
        url,
        title,
        last_seen: Instant::now(),
    })
}

pub fn start_lan_sync(device_name: &str, platform: &str) {
    let mut should_spawn = false;
    if let Ok(mut st) = state().lock() {
        if !device_name.trim().is_empty() {
            st.device_name = sanitize_field(device_name);
        }
        if !platform.trim().is_empty() {
            st.platform = sanitize_field(platform);
        }
        if !st.started {
            st.started = true;
            should_spawn = true;
        }
    }
    if !should_spawn {
        return;
    }

    // Listener thread
    let _ = thread::Builder::new()
        .name("nanami-lan-recv".to_string())
        .spawn(|| {
            let bind_addr = format!("0.0.0.0:{LAN_DISCOVERY_PORT}");
            let mut buf = [0u8; 2048];
            loop {
                match UdpSocket::bind(&bind_addr) {
                    Ok(sock) => {
                        let _ = sock.set_read_timeout(Some(Duration::from_secs(2)));
                        loop {
                            match sock.recv_from(&mut buf) {
                                Ok((len, _addr)) => {
                                    if !SYNC_ENABLED.load(Ordering::Relaxed) {
                                        continue;
                                    }
                                    if let Ok(text) = std::str::from_utf8(&buf[..len]) {
                                        if let Some(peer) = parse_beacon(text) {
                                            if let Ok(mut st) = state().lock() {
                                                if peer.device_id != st.device_id {
                                                    st.peers.insert(peer.device_id.clone(), peer);
                                                }
                                            }
                                        }
                                    }
                                }
                                Err(_) => {
                                    // Periodic expiry cleanup on timeout
                                    if let Ok(mut st) = state().lock() {
                                        let now = Instant::now();
                                        st.peers.retain(|_, p| {
                                            now.duration_since(p.last_seen).as_secs() <= PEER_TTL_SECS
                                        });
                                    }
                                }
                            }
                        }
                    }
                    Err(_) => {
                        // Another local Nanami Browser window holds the listener port; retry softly
                        thread::sleep(Duration::from_secs(5));
                    }
                }
            }
        });

    // Broadcaster thread
    let _ = thread::Builder::new()
        .name("nanami-lan-send".to_string())
        .spawn(|| loop {
            thread::sleep(Duration::from_secs(3));
            if !SYNC_ENABLED.load(Ordering::Relaxed) {
                continue;
            }
            let payload = state().lock().ok().and_then(|st| build_beacon(&st));
            if let Some(p) = payload {
                send_beacon_once(&p);
            }
        });
}

pub fn set_enabled(enabled: bool) {
    SYNC_ENABLED.store(enabled, Ordering::Relaxed);
    if !enabled {
        if let Ok(mut st) = state().lock() {
            st.peers.clear();
        }
    }
}

pub fn is_enabled() -> bool {
    SYNC_ENABLED.load(Ordering::Relaxed)
}

pub fn announce_page(url: &str, title: &str) {
    let payload = if let Ok(mut st) = state().lock() {
        st.current_url = url.trim().to_string();
        st.current_title = title.trim().to_string();
        if SYNC_ENABLED.load(Ordering::Relaxed) {
            build_beacon(&st)
        } else {
            None
        }
    } else {
        None
    };

    if let Some(p) = payload {
        let _ = thread::spawn(move || send_beacon_once(&p));
    }
}

/// Returns active LAN peers formatted as TSV lines: `device_name\tplatform\ttitle\turl\n`
pub fn format_peers_tsv() -> String {
    let Ok(mut st) = state().lock() else {
        return String::new();
    };
    let now = Instant::now();
    st.peers
        .retain(|_, p| now.duration_since(p.last_seen).as_secs() <= PEER_TTL_SECS);

    let mut list: Vec<&LanPeer> = st.peers.values().collect();
    list.sort_by(|a, b| b.last_seen.cmp(&a.last_seen));

    let mut out = String::new();
    for p in list {
        out.push_str(&p.device_name);
        out.push('\t');
        out.push_str(&p.platform);
        out.push('\t');
        out.push_str(if p.title.is_empty() { &p.url } else { &p.title });
        out.push('\t');
        out.push_str(&p.url);
        out.push('\n');
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn parses_lan_beacon_cleanly() {
        let p = parse_beacon("NANAMI1|abc-1|Galaxy A55|Android|https://youtube.com/watch?v=1|Music Video")
            .expect("valid beacon");
        assert_eq!(p.device_name, "Galaxy A55");
        assert_eq!(p.platform, "Android");
        assert_eq!(p.url, "https://youtube.com/watch?v=1");
        assert_eq!(p.title, "Music Video");
    }
}
