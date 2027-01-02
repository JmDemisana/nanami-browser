//! Pure Rust, zero-dependency Local Wi-Fi LAN interdevice sync + encrypted
//! pairing-PIN password vault sharing for Nanami Browser.
//!
//! - Page presence beacons broadcast over UDP port 47291 when LAN sync is on.
//! - Password vault sharing binds a temporary local TCP server (auto-expires in
//!   3 minutes or after 5 failed PIN attempts), broadcasts a `NANAMI_VAULT1`
//!   beacon, verifies a 6-digit pairing PIN via HMAC-SHA256 challenge-response
//!   (PIN is never sent over the wire), and transfers credentials encrypted with
//!   ChaCha20 + HMAC-SHA256. Zero cloud servers, zero accounts, zero external crates.

use std::collections::HashMap;
use std::io::{BufRead, BufReader, Read, Write};
use std::net::{SocketAddr, TcpListener, TcpStream, ToSocketAddrs, UdpSocket};
use std::sync::atomic::{AtomicBool, AtomicU64, AtomicUsize, Ordering};
use std::sync::{Mutex, OnceLock};
use std::thread;
use std::time::{Duration, Instant, SystemTime, UNIX_EPOCH};

pub const LAN_DISCOVERY_PORT: u16 = 47291;
pub const LAN_SYNC_PROTOCOL_VERSION: u16 = 1;
const PEER_TTL_SECS: u64 = 18;
const VAULT_PEER_TTL_SECS: u64 = 12;
const VAULT_SHARE_TTL_SECS: u64 = 180;
const VAULT_MAX_FAILED_ATTEMPTS: u32 = 5;

#[derive(Debug, Clone)]
pub struct LanPeer {
    pub device_id: String,
    pub device_name: String,
    pub platform: String,
    pub url: String,
    pub title: String,
    pub last_seen: Instant,
}

#[derive(Debug, Clone)]
pub struct VaultPeer {
    pub device_id: String,
    pub device_name: String,
    pub platform: String,
    pub ip: String,
    pub port: u16,
    pub count: usize,
    pub last_seen: Instant,
}

#[derive(Clone)]
struct ActiveVaultShare {
    session_id: u64,
    port: u16,
    count: usize,
    expires_at: Instant,
    salt: [u8; 16],
    nonce: [u8; 12],
    auth_expected: [u8; 32],
    ciphertext: Vec<u8>,
    tag: [u8; 32],
    failed_attempts: u32,
}

#[derive(Clone)]
struct ActiveVaultReceive {
    session_id: u64,
    port: u16,
    expires_at: Instant,
    salt: [u8; 16],
    nonce: [u8; 12],
    enc_key: [u8; 32],
    mac_key: [u8; 32],
    auth_expected: [u8; 32],
    failed_attempts: u32,
}

struct SyncState {
    started: bool,
    device_id: String,
    device_name: String,
    platform: String,
    current_url: String,
    current_title: String,
    peers: HashMap<String, LanPeer>,
    vault_peers: HashMap<String, VaultPeer>,
    active_share: Option<ActiveVaultShare>,
    active_receive: Option<ActiveVaultReceive>,
    received_tsv: Option<String>,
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
            vault_peers: HashMap::new(),
            active_share: None,
            active_receive: None,
            received_tsv: None,
        }
    }
}

pub fn get_local_lan_ip() -> String {
    if let Ok(sock) = UdpSocket::bind("0.0.0.0:0") {
        if sock.connect("8.8.8.8:80").is_ok() {
            if let Ok(local) = sock.local_addr() {
                let ip = local.ip().to_string();
                if ip != "0.0.0.0" && ip != "127.0.0.1" {
                    return ip;
                }
            }
        }
    }
    "127.0.0.1".to_string()
}

static SYNC_ENABLED: AtomicBool = AtomicBool::new(true);
static SYNC_STATE: OnceLock<Mutex<SyncState>> = OnceLock::new();
static SHARE_SESSION_SEQ: AtomicU64 = AtomicU64::new(1);
static RNG_COUNTER: AtomicU64 = AtomicU64::new(1);

fn state() -> &'static Mutex<SyncState> {
    SYNC_STATE.get_or_init(|| Mutex::new(SyncState::new()))
}

// ============================================================================
// Pure-Rust Crypto Primitives (SHA-256, HMAC-SHA256, ChaCha20) — zero crates
// ============================================================================

const SHA256_K: [u32; 64] = [
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
];

fn sha256(data: &[u8]) -> [u8; 32] {
    let mut h: [u32; 8] = [
        0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
        0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19,
    ];

    let bit_len = (data.len() as u64).wrapping_mul(8);
    let mut padded = Vec::with_capacity(data.len() + 72);
    padded.extend_from_slice(data);
    padded.push(0x80);
    while (padded.len() % 64) != 56 {
        padded.push(0);
    }
    padded.extend_from_slice(&bit_len.to_be_bytes());

    let mut w = [0u32; 64];
    for chunk in padded.chunks_exact(64) {
        for i in 0..16 {
            w[i] = u32::from_be_bytes([
                chunk[i * 4],
                chunk[i * 4 + 1],
                chunk[i * 4 + 2],
                chunk[i * 4 + 3],
            ]);
        }
        for i in 16..64 {
            let s0 = w[i - 15].rotate_right(7) ^ w[i - 15].rotate_right(18) ^ (w[i - 15] >> 3);
            let s1 = w[i - 2].rotate_right(17) ^ w[i - 2].rotate_right(19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16]
                .wrapping_add(s0)
                .wrapping_add(w[i - 7])
                .wrapping_add(s1);
        }

        let [mut a, mut b, mut c, mut d, mut e, mut f, mut g, mut hh] = h;
        for i in 0..64 {
            let s1 = e.rotate_right(6) ^ e.rotate_right(11) ^ e.rotate_right(25);
            let ch = (e & f) ^ ((!e) & g);
            let temp1 = hh
                .wrapping_add(s1)
                .wrapping_add(ch)
                .wrapping_add(SHA256_K[i])
                .wrapping_add(w[i]);
            let s0 = a.rotate_right(2) ^ a.rotate_right(13) ^ a.rotate_right(22);
            let maj = (a & b) ^ (a & c) ^ (b & c);
            let temp2 = s0.wrapping_add(maj);

            hh = g;
            g = f;
            f = e;
            e = d.wrapping_add(temp1);
            d = c;
            c = b;
            b = a;
            a = temp1.wrapping_add(temp2);
        }

        h[0] = h[0].wrapping_add(a);
        h[1] = h[1].wrapping_add(b);
        h[2] = h[2].wrapping_add(c);
        h[3] = h[3].wrapping_add(d);
        h[4] = h[4].wrapping_add(e);
        h[5] = h[5].wrapping_add(f);
        h[6] = h[6].wrapping_add(g);
        h[7] = h[7].wrapping_add(hh);
    }

    let mut out = [0u8; 32];
    for (i, word) in h.iter().enumerate() {
        out[i * 4..(i + 1) * 4].copy_from_slice(&word.to_be_bytes());
    }
    out
}

fn hmac_sha256(key: &[u8], data: &[u8]) -> [u8; 32] {
    let mut k_block = [0u8; 64];
    if key.len() > 64 {
        let kh = sha256(key);
        k_block[..32].copy_from_slice(&kh);
    } else {
        k_block[..key.len()].copy_from_slice(key);
    }

    let mut inner = Vec::with_capacity(64 + data.len());
    for &b in &k_block {
        inner.push(b ^ 0x36);
    }
    inner.extend_from_slice(data);
    let inner_hash = sha256(&inner);

    let mut outer = [0u8; 96];
    for i in 0..64 {
        outer[i] = k_block[i] ^ 0x5c;
    }
    outer[64..96].copy_from_slice(&inner_hash);
    sha256(&outer)
}

fn chacha_quarter_round(st: &mut [u32; 16], a: usize, b: usize, c: usize, d: usize) {
    st[a] = st[a].wrapping_add(st[b]);
    st[d] ^= st[a];
    st[d] = st[d].rotate_left(16);

    st[c] = st[c].wrapping_add(st[d]);
    st[b] ^= st[c];
    st[b] = st[b].rotate_left(12);

    st[a] = st[a].wrapping_add(st[b]);
    st[d] ^= st[a];
    st[d] = st[d].rotate_left(8);

    st[c] = st[c].wrapping_add(st[d]);
    st[b] ^= st[c];
    st[b] = st[b].rotate_left(7);
}

fn chacha20_block(key: &[u8; 32], counter: u32, nonce: &[u8; 12]) -> [u8; 64] {
    let mut init = [0u32; 16];
    init[0] = 0x61707865;
    init[1] = 0x3320646e;
    init[2] = 0x79622d32;
    init[3] = 0x6b206574;
    for i in 0..8 {
        init[4 + i] = u32::from_le_bytes([
            key[i * 4],
            key[i * 4 + 1],
            key[i * 4 + 2],
            key[i * 4 + 3],
        ]);
    }
    init[12] = counter;
    for i in 0..3 {
        init[13 + i] = u32::from_le_bytes([
            nonce[i * 4],
            nonce[i * 4 + 1],
            nonce[i * 4 + 2],
            nonce[i * 4 + 3],
        ]);
    }

    let mut work = init;
    for _ in 0..10 {
        chacha_quarter_round(&mut work, 0, 4, 8, 12);
        chacha_quarter_round(&mut work, 1, 5, 9, 13);
        chacha_quarter_round(&mut work, 2, 6, 10, 14);
        chacha_quarter_round(&mut work, 3, 7, 11, 15);
        chacha_quarter_round(&mut work, 0, 5, 10, 15);
        chacha_quarter_round(&mut work, 1, 6, 11, 12);
        chacha_quarter_round(&mut work, 2, 7, 8, 13);
        chacha_quarter_round(&mut work, 3, 4, 9, 14);
    }

    let mut out = [0u8; 64];
    for i in 0..16 {
        let v = work[i].wrapping_add(init[i]);
        out[i * 4..(i + 1) * 4].copy_from_slice(&v.to_le_bytes());
    }
    out
}

fn chacha20_xor(key: &[u8; 32], nonce: &[u8; 12], data: &[u8]) -> Vec<u8> {
    let mut out = Vec::with_capacity(data.len());
    let mut counter: u32 = 1;
    for chunk in data.chunks(64) {
        let ks = chacha20_block(key, counter, nonce);
        for (i, &b) in chunk.iter().enumerate() {
            out.push(b ^ ks[i]);
        }
        counter = counter.wrapping_add(1);
    }
    out
}

fn ct_eq(a: &[u8], b: &[u8]) -> bool {
    if a.len() != b.len() {
        return false;
    }
    let mut diff = 0u8;
    for (&x, &y) in a.iter().zip(b.iter()) {
        diff |= x ^ y;
    }
    diff == 0
}

fn derive_vault_keys(pin: &str, salt: &[u8; 16]) -> ([u8; 32], [u8; 32]) {
    let clean_pin: String = pin.chars().filter(|c| c.is_ascii_digit()).collect();
    let mut buf = Vec::with_capacity(32 + clean_pin.len() + 16);
    buf.extend_from_slice(b"NANAMI_VAULT_KDF_V1");
    buf.extend_from_slice(clean_pin.as_bytes());
    buf.extend_from_slice(salt);
    let mut h = sha256(&buf);

    for i in 0..25_000u32 {
        buf.clear();
        buf.extend_from_slice(&h);
        buf.extend_from_slice(clean_pin.as_bytes());
        buf.extend_from_slice(salt);
        buf.extend_from_slice(&i.to_le_bytes());
        h = sha256(&buf);
    }

    let enc_key = hmac_sha256(&h, b"nanami-vault-enc-v1");
    let mac_key = hmac_sha256(&h, b"nanami-vault-mac-v1");
    (enc_key, mac_key)
}

fn compute_auth_proof(mac_key: &[u8; 32], nonce: &[u8; 12]) -> [u8; 32] {
    let mut msg = Vec::with_capacity(24);
    msg.extend_from_slice(b"NANAMI_AUTH1");
    msg.extend_from_slice(nonce);
    hmac_sha256(mac_key, &msg)
}

fn compute_vault_tag(mac_key: &[u8; 32], salt: &[u8; 16], nonce: &[u8; 12], ct: &[u8]) -> [u8; 32] {
    let mut msg = Vec::with_capacity(28 + ct.len());
    msg.extend_from_slice(salt);
    msg.extend_from_slice(nonce);
    msg.extend_from_slice(ct);
    hmac_sha256(mac_key, &msg)
}

fn random_bytes_32() -> [u8; 32] {
    let mut seed = Vec::with_capacity(96);
    let nanos = SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .map(|d| d.as_nanos())
        .unwrap_or(0);
    seed.extend_from_slice(&nanos.to_le_bytes());
    seed.extend_from_slice(&std::process::id().to_le_bytes());
    let seq = RNG_COUNTER.fetch_add(1, Ordering::Relaxed);
    seed.extend_from_slice(&seq.to_le_bytes());
    let stack_var = 0u64;
    let addr = (&stack_var as *const u64) as usize;
    seed.extend_from_slice(&addr.to_le_bytes());

    #[cfg(unix)]
    {
        use std::io::Read;
        if let Ok(mut f) = std::fs::File::open("/dev/urandom") {
            let mut os_rand = [0u8; 32];
            if f.read_exact(&mut os_rand).is_ok() {
                seed.extend_from_slice(&os_rand);
            }
        }
    }

    #[cfg(windows)]
    {
        #[link(name = "bcrypt")]
        extern "system" {
            fn BCryptGenRandom(
                h_algorithm: *mut std::ffi::c_void,
                pb_buffer: *mut u8,
                cb_buffer: u32,
                dw_flags: u32,
            ) -> i32;
        }
        const BCRYPT_USE_SYSTEM_PREFERRED_RNG: u32 = 0x0000_0002;
        let mut os_rand = [0u8; 32];
        let status = unsafe {
            BCryptGenRandom(
                std::ptr::null_mut(),
                os_rand.as_mut_ptr(),
                os_rand.len() as u32,
                BCRYPT_USE_SYSTEM_PREFERRED_RNG,
            )
        };
        if status == 0 {
            seed.extend_from_slice(&os_rand);
        }
    }

    let t0 = Instant::now();
    thread::yield_now();
    seed.extend_from_slice(&(t0.elapsed().as_nanos()).to_le_bytes());

    sha256(&seed)
}

fn to_hex(bytes: &[u8]) -> String {
    const HEX: &[u8; 16] = b"0123456789abcdef";
    let mut out = String::with_capacity(bytes.len() * 2);
    for &b in bytes {
        out.push(HEX[(b >> 4) as usize] as char);
        out.push(HEX[(b & 0x0f) as usize] as char);
    }
    out
}

fn from_hex(s: &str) -> Option<Vec<u8>> {
    let bytes = s.trim().as_bytes();
    if bytes.len() % 2 != 0 {
        return None;
    }
    let mut out = Vec::with_capacity(bytes.len() / 2);
    for pair in bytes.chunks_exact(2) {
        let hi = match pair[0] {
            b'0'..=b'9' => pair[0] - b'0',
            b'a'..=b'f' => pair[0] - b'a' + 10,
            b'A'..=b'F' => pair[0] - b'A' + 10,
            _ => return None,
        };
        let lo = match pair[1] {
            b'0'..=b'9' => pair[1] - b'0',
            b'a'..=b'f' => pair[1] - b'a' + 10,
            b'A'..=b'F' => pair[1] - b'A' + 10,
            _ => return None,
        };
        out.push((hi << 4) | lo);
    }
    Some(out)
}

// ============================================================================
// LAN Presence + Vault Discovery Beacons
// ============================================================================

fn sanitize_field(s: &str) -> String {
    let mut out = String::with_capacity(s.len().min(1024));
    for c in s.chars().take(1024) {
        match c {
            '|' => out.push_str("%7C"),
            '\n' | '\r' | '\t' => out.push(' '),
            _ => out.push(c),
        }
    }
    out.trim().to_string()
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

fn build_vault_beacon(st: &SyncState) -> Option<String> {
    let share = st.active_share.as_ref()?;
    if Instant::now() >= share.expires_at {
        return None;
    }
    Some(format!(
        "NANAMI_VAULT1|{}|{}|{}|{}|{}",
        st.device_id,
        sanitize_field(&st.device_name),
        sanitize_field(&st.platform),
        share.port,
        share.count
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

fn parse_vault_beacon(raw: &str, src_ip: String) -> Option<VaultPeer> {
    let mut parts = raw.splitn(6, '|');
    if parts.next()? != "NANAMI_VAULT1" {
        return None;
    }
    let device_id = parts.next()?.trim().to_string();
    let device_name = parts.next()?.trim().to_string();
    let platform = parts.next()?.trim().to_string();
    let port: u16 = parts.next()?.trim().parse().ok()?;
    let count: usize = parts.next()?.trim().parse().ok()?;
    if device_id.is_empty() || port == 0 {
        return None;
    }
    Some(VaultPeer {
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
        ip: src_ip,
        port,
        count,
        last_seen: Instant::now(),
    })
}

#[cfg(windows)]
fn bind_reusable_udp(port: u16) -> std::io::Result<UdpSocket> {
    use std::os::windows::io::{FromRawSocket, RawSocket};
    let _init = UdpSocket::bind("0.0.0.0:0");
    #[repr(C)]
    struct SockAddrIn {
        sin_family: u16,
        sin_port: u16,
        sin_addr: u32,
        sin_zero: [u8; 8],
    }
    #[link(name = "ws2_32")]
    extern "system" {
        fn socket(af: i32, sock_type: i32, protocol: i32) -> usize;
        fn setsockopt(s: usize, level: i32, optname: i32, optval: *const u8, optlen: i32) -> i32;
        fn bind(s: usize, name: *const SockAddrIn, namelen: i32) -> i32;
        fn closesocket(s: usize) -> i32;
    }
    const AF_INET: i32 = 2;
    const SOCK_DGRAM: i32 = 2;
    const IPPROTO_UDP: i32 = 17;
    const SOL_SOCKET: i32 = 0xFFFF;
    const SO_REUSEADDR: i32 = 0x0004;
    const INVALID_SOCKET: usize = !0usize;

    unsafe {
        let s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if s == INVALID_SOCKET {
            return UdpSocket::bind(("0.0.0.0", port));
        }
        let yes: i32 = 1;
        let _ = setsockopt(
            s,
            SOL_SOCKET,
            SO_REUSEADDR,
            (&yes as *const i32).cast::<u8>(),
            std::mem::size_of::<i32>() as i32,
        );
        let addr = SockAddrIn {
            sin_family: AF_INET as u16,
            sin_port: port.to_be(),
            sin_addr: 0,
            sin_zero: [0; 8],
        };
        if bind(s, &addr, std::mem::size_of::<SockAddrIn>() as i32) != 0 {
            closesocket(s);
            return Err(std::io::Error::last_os_error());
        }
        Ok(UdpSocket::from_raw_socket(s as RawSocket))
    }
}

#[cfg(not(windows))]
fn bind_reusable_udp(port: u16) -> std::io::Result<UdpSocket> {
    UdpSocket::bind(("0.0.0.0", port))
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
            let mut buf = [0u8; 2048];
            loop {
                match bind_reusable_udp(LAN_DISCOVERY_PORT) {
                    Ok(sock) => {
                        let _ = sock.set_read_timeout(Some(Duration::from_secs(2)));
                        loop {
                            match sock.recv_from(&mut buf) {
                                Ok((len, src_addr)) => {
                                    if let Ok(text) = std::str::from_utf8(&buf[..len]) {
                                        if text.starts_with("NANAMI_VAULT1|") {
                                            if let Some(vp) = parse_vault_beacon(text, src_addr.ip().to_string()) {
                                                if let Ok(mut st) = state().lock() {
                                                    if vp.device_id != st.device_id {
                                                        st.vault_peers.insert(vp.device_id.clone(), vp);
                                                    }
                                                }
                                            }
                                        } else if SYNC_ENABLED.load(Ordering::Relaxed) {
                                            if let Some(peer) = parse_beacon(text) {
                                                if let Ok(mut st) = state().lock() {
                                                    if peer.device_id != st.device_id {
                                                        st.peers.insert(peer.device_id.clone(), peer);
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                                Err(_) => {
                                    if let Ok(mut st) = state().lock() {
                                        let now = Instant::now();
                                        st.peers.retain(|_, p| {
                                            now.duration_since(p.last_seen).as_secs() <= PEER_TTL_SECS
                                        });
                                        st.vault_peers.retain(|_, p| {
                                            now.duration_since(p.last_seen).as_secs() <= VAULT_PEER_TTL_SECS
                                        });
                                        if let Some(ref sh) = st.active_share {
                                            if now >= sh.expires_at {
                                                st.active_share = None;
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                    Err(_) => {
                        thread::sleep(Duration::from_secs(4));
                    }
                }
            }
        });

    // Broadcaster thread
    let _ = thread::Builder::new()
        .name("nanami-lan-send".to_string())
        .spawn(|| loop {
            thread::sleep(Duration::from_secs(2));
            let (page_payload, vault_payload) = if let Ok(mut st) = state().lock() {
                if let Some(ref sh) = st.active_share {
                    if Instant::now() >= sh.expires_at {
                        st.active_share = None;
                    }
                }
                let p = if SYNC_ENABLED.load(Ordering::Relaxed) {
                    build_beacon(&st)
                } else {
                    None
                };
                let v = build_vault_beacon(&st);
                (p, v)
            } else {
                (None, None)
            };

            if let Some(p) = page_payload {
                send_beacon_once(&p);
            }
            if let Some(v) = vault_payload {
                send_beacon_once(&v);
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

// ============================================================================
// Encrypted Pairing-PIN Vault Share & Pull
// ============================================================================

const MAX_VAULT_CONCURRENT_CLIENTS: usize = 4;
const MAX_VAULT_AUTH_LINE_BYTES: u64 = 4096;
const MAX_VAULT_PUSH_LINE_BYTES: u64 = 2 * 1024 * 1024;
static VAULT_ACTIVE_CLIENTS: AtomicUsize = AtomicUsize::new(0);

struct VaultClientGuard;
impl VaultClientGuard {
    fn try_acquire() -> Option<Self> {
        let prev = VAULT_ACTIVE_CLIENTS.fetch_add(1, Ordering::AcqRel);
        if prev >= MAX_VAULT_CONCURRENT_CLIENTS {
            VAULT_ACTIVE_CLIENTS.fetch_sub(1, Ordering::AcqRel);
            None
        } else {
            Some(Self)
        }
    }
}
impl Drop for VaultClientGuard {
    fn drop(&mut self) {
        VAULT_ACTIVE_CLIENTS.fetch_sub(1, Ordering::AcqRel);
    }
}

fn read_bounded_line(stream: &TcpStream, max_bytes: u64) -> Option<String> {
    let cloned = stream.try_clone().ok()?;
    let mut limited = BufReader::new(cloned).take(max_bytes + 1);
    let mut line = String::new();
    let n = limited.read_line(&mut line).ok()?;
    if n == 0 || (n as u64) > max_bytes || !line.ends_with('\n') {
        return None;
    }
    Some(line)
}

fn handle_vault_client(mut stream: TcpStream, session_id: u64) {
    let _guard = match VaultClientGuard::try_acquire() {
        Some(g) => g,
        None => return,
    };
    let _ = stream.set_read_timeout(Some(Duration::from_secs(6)));
    let _ = stream.set_write_timeout(Some(Duration::from_secs(6)));

    let challenge = {
        let Ok(st) = state().lock() else { return };
        let Some(ref sh) = st.active_share else { return };
        if sh.session_id != session_id || Instant::now() >= sh.expires_at {
            return;
        }
        format!("CHALLENGE|{}|{}\n", to_hex(&sh.salt), to_hex(&sh.nonce))
    };

    if stream.write_all(challenge.as_bytes()).is_err() {
        return;
    }
    let _ = stream.flush();

    let Some(line) = read_bounded_line(&stream, MAX_VAULT_AUTH_LINE_BYTES) else {
        return;
    };
    let trimmed = line.trim();
    let Some(proof_hex) = trimmed.strip_prefix("AUTH|") else {
        let _ = stream.write_all(b"ERR|BAD_REQ\n");
        return;
    };
    let Some(proof_bytes) = from_hex(proof_hex) else {
        let _ = stream.write_all(b"ERR|BAD_REQ\n");
        return;
    };

    let response = {
        let Ok(mut st) = state().lock() else { return };
        let Some(ref mut sh) = st.active_share else {
            let _ = stream.write_all(b"ERR|EXPIRED\n");
            return;
        };
        if sh.session_id != session_id || Instant::now() >= sh.expires_at {
            st.active_share = None;
            let _ = stream.write_all(b"ERR|EXPIRED\n");
            return;
        }
        if ct_eq(&proof_bytes, &sh.auth_expected) {
            format!("OK|{}|{}\n", to_hex(&sh.ciphertext), to_hex(&sh.tag))
        } else {
            sh.failed_attempts += 1;
            if sh.failed_attempts >= VAULT_MAX_FAILED_ATTEMPTS {
                st.active_share = None;
            }
            "ERR|WRONG_CODE\n".to_string()
        }
    };

    let _ = stream.write_all(response.as_bytes());
    let _ = stream.flush();
}

/// Starts a temporary 3-minute PIN-protected encrypted vault share server.
/// Returns `(six_digit_code, bound_tcp_port)` on success.
pub fn start_vault_share(creds_tsv: &str, count: usize) -> Result<(String, u16), &'static str> {
    let listener = TcpListener::bind("0.0.0.0:0").map_err(|_| "bind_failed")?;
    let port = listener.local_addr().map_err(|_| "addr_failed")?.port();
    let _ = listener.set_nonblocking(true);

    let r1 = random_bytes_32();
    let r2 = random_bytes_32();
    let pin_num = u32::from_le_bytes([r1[0], r1[1], r1[2], r1[3]]) % 1_000_000;
    let code = format!("{:06}", pin_num);

    let mut salt = [0u8; 16];
    salt.copy_from_slice(&r1[4..20]);
    let mut nonce = [0u8; 12];
    nonce.copy_from_slice(&r2[0..12]);

    let (enc_key, mac_key) = derive_vault_keys(&code, &salt);
    let auth_expected = compute_auth_proof(&mac_key, &nonce);
    let ciphertext = chacha20_xor(&enc_key, &nonce, creds_tsv.as_bytes());
    let tag = compute_vault_tag(&mac_key, &salt, &nonce, &ciphertext);

    let session_id = SHARE_SESSION_SEQ.fetch_add(1, Ordering::Relaxed);
    let share = ActiveVaultShare {
        session_id,
        port,
        count,
        expires_at: Instant::now() + Duration::from_secs(VAULT_SHARE_TTL_SECS),
        salt,
        nonce,
        auth_expected,
        ciphertext,
        tag,
        failed_attempts: 0,
    };

    let first_beacon = {
        let Ok(mut st) = state().lock() else {
            return Err("lock_failed");
        };
        st.active_share = Some(share);
        build_vault_beacon(&st)
    };

    if let Some(b) = first_beacon {
        let _ = thread::spawn(move || send_beacon_once(&b));
    }

    let _ = thread::Builder::new()
        .name(format!("nanami-vault-srv-{session_id}"))
        .spawn(move || loop {
            let still_active = state()
                .lock()
                .ok()
                .and_then(|mut st| {
                    if let Some(ref sh) = st.active_share {
                        if sh.session_id == session_id {
                            if Instant::now() < sh.expires_at {
                                return Some(true);
                            } else {
                                st.active_share = None;
                            }
                        }
                    }
                    Some(false)
                })
                .unwrap_or(false);

            if !still_active {
                break;
            }

            match listener.accept() {
                Ok((stream, _addr)) => {
                    let _ = thread::spawn(move || handle_vault_client(stream, session_id));
                }
                Err(ref e) if e.kind() == std::io::ErrorKind::WouldBlock => {
                    thread::sleep(Duration::from_millis(120));
                }
                Err(_) => break,
            }
        });

    Ok((code, port))
}

pub fn stop_vault_share() {
    if let Ok(mut st) = state().lock() {
        st.active_share = None;
    }
}

pub fn is_vault_share_active() -> bool {
    let Ok(mut st) = state().lock() else {
        return false;
    };
    if let Some(ref sh) = st.active_share {
        if Instant::now() < sh.expires_at {
            return true;
        }
        st.active_share = None;
    }
    false
}

/// Returns active nearby vault sharers as TSV lines:
/// `device_name\tplatform\tip\tport\tcount\n`
pub fn format_vault_peers_tsv() -> String {
    let Ok(mut st) = state().lock() else {
        return String::new();
    };
    let now = Instant::now();
    st.vault_peers
        .retain(|_, p| now.duration_since(p.last_seen).as_secs() <= VAULT_PEER_TTL_SECS);

    let mut list: Vec<&VaultPeer> = st.vault_peers.values().collect();
    list.sort_by(|a, b| b.last_seen.cmp(&a.last_seen));

    let mut out = String::new();
    for p in list {
        out.push_str(&p.device_name);
        out.push('\t');
        out.push_str(&p.platform);
        out.push('\t');
        out.push_str(&p.ip);
        out.push('\t');
        out.push_str(&p.port.to_string());
        out.push('\t');
        out.push_str(&p.count.to_string());
        out.push('\n');
    }
    out
}

/// Pulls encrypted credentials from a nearby sharing device using the 6-digit PIN.
/// Error codes: -2 = wrong PIN / expired, -3 = network/unreachable/protocol error.
pub fn pull_vault_from_peer(ip: &str, port: u16, code: &str) -> Result<String, i32> {
    let addr_str = format!("{}:{}", ip.trim(), port);
    let sock_addr: SocketAddr = addr_str
        .to_socket_addrs()
        .ok()
        .and_then(|mut it| it.next())
        .ok_or(-3)?;

    let mut stream = TcpStream::connect_timeout(&sock_addr, Duration::from_secs(5)).map_err(|_| -3)?;
    let _ = stream.set_read_timeout(Some(Duration::from_secs(8)));
    let _ = stream.set_write_timeout(Some(Duration::from_secs(6)));

    let challenge_line = read_bounded_line(&stream, 1024).ok_or(-3)?;
    let mut cparts = challenge_line.trim().splitn(3, '|');
    if cparts.next() != Some("CHALLENGE") {
        return Err(-3);
    }
    let salt_vec = from_hex(cparts.next().ok_or(-3)?).ok_or(-3)?;
    let nonce_vec = from_hex(cparts.next().ok_or(-3)?).ok_or(-3)?;
    if salt_vec.len() != 16 || nonce_vec.len() != 12 {
        return Err(-3);
    }
    let mut salt = [0u8; 16];
    salt.copy_from_slice(&salt_vec);
    let mut nonce = [0u8; 12];
    nonce.copy_from_slice(&nonce_vec);

    let (enc_key, mac_key) = derive_vault_keys(code, &salt);
    let proof = compute_auth_proof(&mac_key, &nonce);
    let auth_msg = format!("AUTH|{}\n", to_hex(&proof));
    stream.write_all(auth_msg.as_bytes()).map_err(|_| -3)?;
    let _ = stream.flush();

    let resp_line = read_bounded_line(&stream, 4 * 1024 * 1024).ok_or(-3)?;
    let resp = resp_line.trim();
    if resp.starts_with("ERR|WRONG_CODE") || resp.starts_with("ERR|EXPIRED") {
        return Err(-2);
    }
    let mut rparts = resp.splitn(3, '|');
    if rparts.next() != Some("OK") {
        return Err(-3);
    }
    let ct = from_hex(rparts.next().ok_or(-3)?).ok_or(-3)?;
    let tag = from_hex(rparts.next().ok_or(-3)?).ok_or(-3)?;
    let expected_tag = compute_vault_tag(&mac_key, &salt, &nonce, &ct);
    if !ct_eq(&tag, &expected_tag) {
        return Err(-2);
    }

    let plain = chacha20_xor(&enc_key, &nonce, &ct);
    String::from_utf8(plain).map_err(|_| -3)
}

fn handle_vault_push_client(mut stream: TcpStream, session_id: u64) {
    let _guard = match VaultClientGuard::try_acquire() {
        Some(g) => g,
        None => return,
    };
    let _ = stream.set_read_timeout(Some(Duration::from_secs(8)));
    let _ = stream.set_write_timeout(Some(Duration::from_secs(6)));

    let challenge = {
        let Ok(st) = state().lock() else { return };
        let Some(ref rx) = st.active_receive else { return };
        if rx.session_id != session_id || Instant::now() >= rx.expires_at {
            return;
        }
        format!("CHALLENGE|{}|{}\n", to_hex(&rx.salt), to_hex(&rx.nonce))
    };

    if stream.write_all(challenge.as_bytes()).is_err() {
        return;
    }
    let _ = stream.flush();

    let Some(line) = read_bounded_line(&stream, MAX_VAULT_PUSH_LINE_BYTES) else {
        return;
    };
    let trimmed = line.trim();
    let mut parts = trimmed.splitn(4, '|');
    if parts.next() != Some("PUSH") {
        let _ = stream.write_all(b"ERR|BAD_REQ\n");
        return;
    }
    let (Some(proof_hex), Some(ct_hex), Some(tag_hex)) = (parts.next(), parts.next(), parts.next()) else {
        let _ = stream.write_all(b"ERR|BAD_REQ\n");
        return;
    };
    let (Some(proof_bytes), Some(ct), Some(tag)) = (from_hex(proof_hex), from_hex(ct_hex), from_hex(tag_hex)) else {
        let _ = stream.write_all(b"ERR|BAD_REQ\n");
        return;
    };

    let response = {
        let Ok(mut st) = state().lock() else { return };
        let Some(ref mut rx) = st.active_receive else {
            let _ = stream.write_all(b"ERR|EXPIRED\n");
            return;
        };
        if rx.session_id != session_id || Instant::now() >= rx.expires_at {
            st.active_receive = None;
            let _ = stream.write_all(b"ERR|EXPIRED\n");
            return;
        }
        if !ct_eq(&proof_bytes, &rx.auth_expected) {
            rx.failed_attempts += 1;
            if rx.failed_attempts >= VAULT_MAX_FAILED_ATTEMPTS {
                st.active_receive = None;
            }
            "ERR|WRONG_CODE\n"
        } else {
            let expected_tag = compute_vault_tag(&rx.mac_key, &rx.salt, &rx.nonce, &ct);
            if !ct_eq(&tag, &expected_tag) {
                rx.failed_attempts += 1;
                if rx.failed_attempts >= VAULT_MAX_FAILED_ATTEMPTS {
                    st.active_receive = None;
                }
                "ERR|WRONG_CODE\n"
            } else {
                let plain = chacha20_xor(&rx.enc_key, &rx.nonce, &ct);
                match String::from_utf8(plain) {
                    Ok(tsv) => {
                        st.received_tsv = Some(tsv);
                        st.active_receive = None;
                        "OK|RECEIVED\n"
                    }
                    Err(_) => "ERR|BAD_DATA\n",
                }
            }
        }
    };

    let _ = stream.write_all(response.as_bytes());
    let _ = stream.flush();
}

/// Starts a temporary 3-minute PIN-protected encrypted vault RECEIVE server
/// (ideal for Android receiving directly from a Windows PC on Public Wi-Fi where
/// Windows allows outbound TCP but blocks inbound TCP!).
/// Returns `(six_digit_code, local_ip, bound_port)`.
pub fn start_vault_receive() -> Result<(String, String, u16), &'static str> {
    let listener = TcpListener::bind("0.0.0.0:0").map_err(|_| "bind_failed")?;
    let port = listener.local_addr().map_err(|_| "addr_failed")?.port();
    let _ = listener.set_nonblocking(true);

    let r1 = random_bytes_32();
    let r2 = random_bytes_32();
    let pin_num = u32::from_le_bytes([r1[0], r1[1], r1[2], r1[3]]) % 1_000_000;
    let code = format!("{:06}", pin_num);

    let mut salt = [0u8; 16];
    salt.copy_from_slice(&r1[4..20]);
    let mut nonce = [0u8; 12];
    nonce.copy_from_slice(&r2[0..12]);

    let (enc_key, mac_key) = derive_vault_keys(&code, &salt);
    let auth_expected = compute_auth_proof(&mac_key, &nonce);

    let session_id = SHARE_SESSION_SEQ.fetch_add(1, Ordering::Relaxed);
    let rx = ActiveVaultReceive {
        session_id,
        port,
        expires_at: Instant::now() + Duration::from_secs(VAULT_SHARE_TTL_SECS),
        salt,
        nonce,
        enc_key,
        mac_key,
        auth_expected,
        failed_attempts: 0,
    };

    if let Ok(mut st) = state().lock() {
        st.received_tsv = None;
        st.active_receive = Some(rx);
    } else {
        return Err("lock_failed");
    }

    let _ = thread::Builder::new()
        .name(format!("nanami-vault-rx-{session_id}"))
        .spawn(move || loop {
            let still_active = state()
                .lock()
                .ok()
                .and_then(|mut st| {
                    if let Some(ref rx) = st.active_receive {
                        if rx.session_id == session_id {
                            if Instant::now() < rx.expires_at {
                                return Some(true);
                            } else {
                                st.active_receive = None;
                            }
                        }
                    }
                    Some(false)
                })
                .unwrap_or(false);

            if !still_active {
                break;
            }

            match listener.accept() {
                Ok((stream, _addr)) => {
                    let _ = thread::spawn(move || handle_vault_push_client(stream, session_id));
                }
                Err(ref e) if e.kind() == std::io::ErrorKind::WouldBlock => {
                    thread::sleep(Duration::from_millis(120));
                }
                Err(_) => break,
            }
        });

    Ok((code, get_local_lan_ip(), port))
}

pub fn stop_vault_receive() {
    if let Ok(mut st) = state().lock() {
        st.active_receive = None;
    }
}

pub fn is_vault_receive_active() -> bool {
    let Ok(mut st) = state().lock() else {
        return false;
    };
    if let Some(ref rx) = st.active_receive {
        if Instant::now() < rx.expires_at {
            return true;
        }
        st.active_receive = None;
    }
    false
}

pub fn take_received_vault_tsv_if_fits(max_len_with_nul: usize) -> Result<Option<String>, ()> {
    let Ok(mut st) = state().lock() else { return Ok(None) };
    if let Some(ref tsv) = st.received_tsv {
        if tsv.len() + 1 > max_len_with_nul {
            return Err(());
        }
    }
    Ok(st.received_tsv.take())
}

pub fn take_received_vault_tsv() -> Option<String> {
    state().lock().ok()?.received_tsv.take()
}

/// Connects outbound over TCP to a receiving device (`ip:port`), authenticates with
/// its 6-digit code, and pushes our encrypted credentials TSV. Works even when the
/// sender's OS firewall (e.g. Windows Public Wi-Fi) blocks all inbound connections.
pub fn push_vault_to_peer(ip: &str, port: u16, code: &str, creds_tsv: &str) -> Result<(), i32> {
    let addr_str = format!("{}:{}", ip.trim(), port);
    let sock_addr: SocketAddr = addr_str
        .to_socket_addrs()
        .ok()
        .and_then(|mut it| it.next())
        .ok_or(-3)?;

    let mut stream = TcpStream::connect_timeout(&sock_addr, Duration::from_secs(5)).map_err(|_| -3)?;
    let _ = stream.set_read_timeout(Some(Duration::from_secs(8)));
    let _ = stream.set_write_timeout(Some(Duration::from_secs(8)));

    let challenge_line = read_bounded_line(&stream, 1024).ok_or(-3)?;
    let mut cparts = challenge_line.trim().splitn(3, '|');
    if cparts.next() != Some("CHALLENGE") {
        return Err(-3);
    }
    let salt_vec = from_hex(cparts.next().ok_or(-3)?).ok_or(-3)?;
    let nonce_vec = from_hex(cparts.next().ok_or(-3)?).ok_or(-3)?;
    if salt_vec.len() != 16 || nonce_vec.len() != 12 {
        return Err(-3);
    }
    let mut salt = [0u8; 16];
    salt.copy_from_slice(&salt_vec);
    let mut nonce = [0u8; 12];
    nonce.copy_from_slice(&nonce_vec);

    let (enc_key, mac_key) = derive_vault_keys(code, &salt);
    let proof = compute_auth_proof(&mac_key, &nonce);
    let ct = chacha20_xor(&enc_key, &nonce, creds_tsv.as_bytes());
    let tag = compute_vault_tag(&mac_key, &salt, &nonce, &ct);

    let msg = format!("PUSH|{}|{}|{}\n", to_hex(&proof), to_hex(&ct), to_hex(&tag));
    stream.write_all(msg.as_bytes()).map_err(|_| -3)?;
    let _ = stream.flush();

    let resp_line = read_bounded_line(&stream, 1024).ok_or(-3)?;
    let resp = resp_line.trim();
    if resp.starts_with("OK|RECEIVED") {
        Ok(())
    } else if resp.starts_with("ERR|WRONG_CODE") || resp.starts_with("ERR|EXPIRED") {
        Err(-2)
    } else {
        Err(-3)
    }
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

    #[test]
    fn sha256_matches_standard_vector() {
        let digest = sha256(b"abc");
        assert_eq!(
            to_hex(&digest),
            "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"
        );
    }

    #[test]
    fn vault_share_and_pull_roundtrip_and_rejects_wrong_pin() {
        let sample = "GitHub\thttps://github.com/login\tmaru\ts3cr3t!\nPixiv\thttps://www.pixiv.net\tsenpai\tpass123\n";
        let (code, port) = start_vault_share(sample, 2).expect("share started");
        assert_eq!(code.len(), 6);
        assert!(is_vault_share_active());

        let wrong_pin = if code == "000000" { "111111" } else { "000000" };
        let bad = pull_vault_from_peer("127.0.0.1", port, wrong_pin);
        assert_eq!(bad, Err(-2));

        let ok = pull_vault_from_peer("127.0.0.1", port, &code).expect("valid pull");
        assert_eq!(ok, sample);

        stop_vault_share();
        assert!(!is_vault_share_active());
    }

    #[test]
    fn vault_receive_and_push_roundtrip_and_rejects_wrong_pin() {
        let sample = "GitHub\thttps://github.com/login\tmaru\ts3cr3t!\n";
        let (code, _ip, port) = start_vault_receive().expect("receive started");
        assert!(is_vault_receive_active());

        let wrong_pin = if code == "000000" { "111111" } else { "000000" };
        assert_eq!(push_vault_to_peer("127.0.0.1", port, wrong_pin, sample), Err(-2));
        assert!(take_received_vault_tsv().is_none());

        push_vault_to_peer("127.0.0.1", port, &code, sample).expect("push ok");
        let got = take_received_vault_tsv().expect("received tsv");
        assert_eq!(got, sample);
        assert!(!is_vault_receive_active());
    }
}
