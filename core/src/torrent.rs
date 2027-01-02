use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicBool, AtomicI32, Ordering};
use std::sync::{Arc, Mutex, OnceLock};
use std::time::Duration;

use librqbit::api::TorrentIdOrHash;
use librqbit::{
    AddTorrent, AddTorrentOptions, AddTorrentResponse, ManagedTorrent, Session, SessionOptions,
    TorrentStatsState,
};
use tokio::runtime::Runtime;
use tokio::sync::{Mutex as AsyncMutex, Notify};
use tokio::task::JoinHandle;

struct TorrentEntry {
    id: i32,
    source: String,
    output_dir: String,
    save_path: String,
    name: String,
    rqbit_id: Option<usize>,
    handle: Option<Arc<ManagedTorrent>>,
    resolve_task: Option<JoinHandle<()>>,
    user_paused: bool,
    auto_paused_for_seed: bool,
    canceled: bool,
    failed_error: Option<String>,
    last_progress_bytes: u64,
    last_total_bytes: u64,
    finished: bool,
}

struct SessionState {
    session: Option<Arc<Session>>,
    root_dir: Option<PathBuf>,
}

struct TorrentManager {
    rt: Runtime,
    session_state: AsyncMutex<SessionState>,
    entries: Mutex<Vec<TorrentEntry>>,
    next_id: AtomicI32,
    allow_seeding: AtomicBool,
    seeding_notify: Arc<Notify>,
    monitor_started: AtomicBool,
}

static MANAGER: OnceLock<Arc<TorrentManager>> = OnceLock::new();

fn manager() -> &'static Arc<TorrentManager> {
    MANAGER.get_or_init(|| {
        let rt = tokio::runtime::Builder::new_multi_thread()
            .worker_threads(2)
            .thread_name("nanami-bt")
            .enable_all()
            .build()
            .expect("failed to build nanami torrent runtime");
        Arc::new(TorrentManager {
            rt,
            session_state: AsyncMutex::new(SessionState {
                session: None,
                root_dir: None,
            }),
            entries: Mutex::new(Vec::new()),
            next_id: AtomicI32::new(1),
            allow_seeding: AtomicBool::new(false),
            seeding_notify: Arc::new(Notify::new()),
            monitor_started: AtomicBool::new(false),
        })
    })
}

fn ensure_monitor_running(mgr: &Arc<TorrentManager>) {
    if mgr
        .monitor_started
        .compare_exchange(false, true, Ordering::SeqCst, Ordering::SeqCst)
        .is_err()
    {
        return;
    }
    let m = Arc::clone(mgr);
    mgr.rt.spawn(async move {
        loop {
            tokio::select! {
                _ = tokio::time::sleep(Duration::from_millis(1000)) => {}
                _ = m.seeding_notify.notified() => {}
            }

            let session = {
                let g = m.session_state.lock().await;
                g.session.clone()
            };
            let Some(session) = session else {
                continue;
            };

            let allow_seed = m.allow_seeding.load(Ordering::Relaxed);

            enum PendingOp {
                Pause(i32, Arc<ManagedTorrent>, bool), // bool = mark auto_paused_for_seed
                Unpause(i32, Arc<ManagedTorrent>),
            }

            let mut ops: Vec<PendingOp> = Vec::new();
            if let Ok(mut list) = m.entries.lock() {
                for e in list.iter_mut() {
                    let Some(h) = e.handle.as_ref() else {
                        continue;
                    };
                    let stats = h.stats();
                    if stats.total_bytes > 0 {
                        e.last_total_bytes = stats.total_bytes;
                    }
                    if stats.progress_bytes > 0 || stats.finished {
                        e.last_progress_bytes = stats.progress_bytes;
                    }
                    if let Some(nm) = h.name() {
                        if !nm.trim().is_empty() {
                            e.name = nm;
                        }
                    }
                    if stats.finished {
                        e.finished = true;
                        if e.last_total_bytes > 0 {
                            e.last_progress_bytes = e.last_total_bytes;
                        }
                        if !allow_seed && matches!(stats.state, TorrentStatsState::Live) {
                            ops.push(PendingOp::Pause(e.id, Arc::clone(h), true));
                        } else if allow_seed
                            && e.auto_paused_for_seed
                            && !e.user_paused
                            && matches!(stats.state, TorrentStatsState::Paused)
                        {
                            ops.push(PendingOp::Unpause(e.id, Arc::clone(h)));
                        }
                    } else if e.user_paused && matches!(stats.state, TorrentStatsState::Live) {
                        ops.push(PendingOp::Pause(e.id, Arc::clone(h), false));
                    }
                }
            }

            for op in ops {
                match op {
                    PendingOp::Pause(id, handle, auto_seed) => {
                        if session.pause(&handle).await.is_ok() && auto_seed {
                            if let Ok(mut list) = m.entries.lock() {
                                if let Some(e) = list.iter_mut().find(|x| x.id == id) {
                                    e.auto_paused_for_seed = true;
                                }
                            }
                        }
                    }
                    PendingOp::Unpause(id, handle) => {
                        if session.unpause(&handle).await.is_ok() {
                            if let Ok(mut list) = m.entries.lock() {
                                if let Some(e) = list.iter_mut().find(|x| x.id == id) {
                                    e.auto_paused_for_seed = false;
                                }
                            }
                        }
                    }
                }
            }
        }
    });
}

async fn get_or_init_session(
    mgr: &Arc<TorrentManager>,
    output_dir: &Path,
) -> Result<(Arc<Session>, PathBuf), String> {
    let mut guard = mgr.session_state.lock().await;
    if let (Some(s), Some(root)) = (guard.session.as_ref(), guard.root_dir.as_ref()) {
        return Ok((Arc::clone(s), root.clone()));
    }

    let _ = std::fs::create_dir_all(output_dir);

    let opts = SessionOptions {
        disable_dht: false,
        disable_dht_persistence: true,
        fastresume: false,
        persistence: None,
        listen_port_range: Some(4240..4320),
        enable_upnp_port_forwarding: false,
        ..Default::default()
    };

    let session = match Session::new_with_opts(output_dir.to_path_buf(), opts).await {
        Ok(s) => s,
        Err(_) => {
            let fallback_opts = SessionOptions {
                disable_dht: false,
                disable_dht_persistence: true,
                fastresume: false,
                persistence: None,
                listen_port_range: None,
                enable_upnp_port_forwarding: false,
                ..Default::default()
            };
            Session::new_with_opts(output_dir.to_path_buf(), fallback_opts)
                .await
                .map_err(|e| format!("Torrent engine init failed: {e}"))?
        }
    };

    let root = output_dir.to_path_buf();
    guard.session = Some(Arc::clone(&session));
    guard.root_dir = Some(root.clone());
    Ok((session, root))
}

fn percent_decode_simple(input: &str) -> String {
    let bytes = input.as_bytes();
    let mut out = Vec::with_capacity(bytes.len());
    let mut i = 0;
    while i < bytes.len() {
        if bytes[i] == b'+' {
            out.push(b' ');
            i += 1;
        } else if bytes[i] == b'%' && i + 2 < bytes.len() {
            if let (Some(h), Some(l)) = (hex_val(bytes[i + 1]), hex_val(bytes[i + 2])) {
                out.push((h << 4) | l);
                i += 3;
                continue;
            }
            out.push(bytes[i]);
            i += 1;
        } else {
            out.push(bytes[i]);
            i += 1;
        }
    }
    String::from_utf8_lossy(&out).into_owned()
}

fn hex_val(b: u8) -> Option<u8> {
    match b {
        b'0'..=b'9' => Some(b - b'0'),
        b'a'..=b'f' => Some(b - b'a' + 10),
        b'A'..=b'F' => Some(b - b'A' + 10),
        _ => None,
    }
}

pub fn extract_initial_name(source: &str) -> String {
    let trimmed = source.trim();
    if trimmed.len() >= 7 && trimmed[..7].eq_ignore_ascii_case("magnet:") {
        if let Some(q_idx) = trimmed.find('?') {
            for pair in trimmed[q_idx + 1..].split('&') {
                if let Some((k, v)) = pair.split_once('=') {
                    if k.eq_ignore_ascii_case("dn") && !v.is_empty() {
                        let decoded = percent_decode_simple(v).trim().to_string();
                        if !decoded.is_empty() {
                            return decoded;
                        }
                    }
                }
            }
        }
        return "Magnet Torrent".to_string();
    }

    if trimmed.starts_with("http://") || trimmed.starts_with("https://") {
        let without_q = trimmed.split(['?', '#']).next().unwrap_or(trimmed);
        if let Some(tail) = without_q.rsplit('/').next() {
            let decoded = percent_decode_simple(tail);
            let stem = decoded
                .strip_suffix(".torrent")
                .or_else(|| decoded.strip_suffix(".TORRENT"))
                .unwrap_or(&decoded)
                .trim();
            if !stem.is_empty() {
                return stem.to_string();
            }
        }
        return "Torrent Download".to_string();
    }

    let p = Path::new(trimmed);
    if let Some(stem) = p.file_stem().and_then(|s| s.to_str()) {
        if !stem.trim().is_empty() {
            return stem.trim().to_string();
        }
    }
    "Torrent Download".to_string()
}

fn resolve_save_path(base_dir: &Path, handle: &ManagedTorrent) -> String {
    let resolved = handle
        .with_metadata(|m| {
            if m.file_infos.len() == 1 {
                return base_dir.join(&m.file_infos[0].relative_filename);
            }
            if let Some(nm) = m.name.as_deref() {
                if !nm.is_empty() {
                    let cand = base_dir.join(nm);
                    if cand.exists() {
                        return cand;
                    }
                    return cand;
                }
            }
            if let Some(nm) = handle.name() {
                if !nm.is_empty() {
                    return base_dir.join(nm);
                }
            }
            base_dir.to_path_buf()
        })
        .unwrap_or_else(|_| base_dir.to_path_buf());
    resolved.to_string_lossy().into_owned()
}

fn sanitize_tsv_field(s: &str) -> String {
    s.chars()
        .map(|c| match c {
            '\t' | '\r' | '\n' => ' ',
            _ => c,
        })
        .collect()
}

fn spawn_add_for_entry(mgr: Arc<TorrentManager>, entry_id: i32, source: String, output_dir: String) {
    let mgr_for_task = Arc::clone(&mgr);
    let jh = mgr.rt.spawn(async move {
        let out_path = PathBuf::from(&output_dir);
        let (session, root_dir) = match get_or_init_session(&mgr_for_task, &out_path).await {
            Ok(pair) => pair,
            Err(err) => {
                if let Ok(mut list) = mgr_for_task.entries.lock() {
                    if let Some(e) = list.iter_mut().find(|x| x.id == entry_id) {
                        e.failed_error = Some(err);
                        e.resolve_task = None;
                    }
                }
                return;
            }
        };

        let is_url = source.len() >= 7
            && (source[..7].eq_ignore_ascii_case("magnet:")
                || source[..7].eq_ignore_ascii_case("http://")
                || (source.len() >= 8 && source[..8].eq_ignore_ascii_case("https://")));

        let add_torrent = if is_url {
            AddTorrent::from_url(source.clone())
        } else {
            match std::fs::read(&source) {
                Ok(bytes) => AddTorrent::from_bytes(bytes),
                Err(e) => {
                    if let Ok(mut list) = mgr_for_task.entries.lock() {
                        if let Some(entry) = list.iter_mut().find(|x| x.id == entry_id) {
                            entry.failed_error = Some(format!("Could not read .torrent file: {e}"));
                            entry.resolve_task = None;
                        }
                    }
                    return;
                }
            }
        };

        let use_custom_out = out_path != root_dir;
        let opts = AddTorrentOptions {
            paused: false,
            overwrite: true,
            output_folder: if use_custom_out {
                Some(output_dir.clone())
            } else {
                None
            },
            ..Default::default()
        };

        let add_res = session.add_torrent(add_torrent, Some(opts)).await;
        match add_res {
            Ok(resp) => {
                let (rid, handle) = match resp {
                    AddTorrentResponse::Added(id, h) => (id, h),
                    AddTorrentResponse::AlreadyManaged(id, h) => (id, h),
                    AddTorrentResponse::ListOnly(_) => return,
                };

                let resolved_name = handle
                    .name()
                    .filter(|s| !s.trim().is_empty())
                    .unwrap_or_else(|| extract_initial_name(&source));
                let resolved_save = resolve_save_path(&out_path, &handle);

                let mut should_delete_immediately = false;
                let mut should_pause_immediately = false;
                let mut unpause_existing = false;

                if let Ok(mut list) = mgr_for_task.entries.lock() {
                    let already_owned_by_other = list
                        .iter()
                        .any(|x| x.id != entry_id && x.rqbit_id == Some(rid));

                    if already_owned_by_other {
                        list.retain(|x| x.id != entry_id);
                        if let Some(existing) = list.iter_mut().find(|x| x.rqbit_id == Some(rid)) {
                            existing.user_paused = false;
                            existing.canceled = false;
                            existing.failed_error = None;
                            existing.name = resolved_name;
                            existing.save_path = resolved_save;
                            unpause_existing = true;
                        }
                    } else if let Some(entry) = list.iter_mut().find(|x| x.id == entry_id) {
                        entry.resolve_task = None;
                        if entry.canceled {
                            should_delete_immediately = true;
                        } else {
                            entry.rqbit_id = Some(rid);
                            entry.handle = Some(Arc::clone(&handle));
                            entry.name = resolved_name;
                            entry.save_path = resolved_save;
                            entry.failed_error = None;
                            if entry.user_paused {
                                should_pause_immediately = true;
                            }
                        }
                    } else {
                        should_delete_immediately = true;
                    }
                }

                if should_delete_immediately {
                    let _ = session.delete(TorrentIdOrHash::Id(rid), true).await;
                } else if should_pause_immediately {
                    let _ = session.pause(&handle).await;
                } else if unpause_existing {
                    let _ = session.unpause(&handle).await;
                }
                mgr_for_task.seeding_notify.notify_one();
            }
            Err(e) => {
                let err_msg = format!("{e}");
                let short_err = err_msg
                    .lines()
                    .next()
                    .unwrap_or("Torrent failed")
                    .chars()
                    .take(160)
                    .collect::<String>();
                if let Ok(mut list) = mgr_for_task.entries.lock() {
                    if let Some(entry) = list.iter_mut().find(|x| x.id == entry_id) {
                        entry.resolve_task = None;
                        if !entry.canceled {
                            entry.failed_error = Some(short_err);
                        }
                    }
                }
            }
        }
    });

    if let Ok(mut list) = mgr.entries.lock() {
        if let Some(entry) = list.iter_mut().find(|x| x.id == entry_id) {
            entry.resolve_task = Some(jh);
        }
    }
}

pub fn add_torrent_source(source: &str, output_dir: &str) -> Result<i32, String> {
    let trimmed_src = source.trim();
    let trimmed_out = output_dir.trim();
    if trimmed_src.is_empty() {
        return Err("Empty torrent source".to_string());
    }
    if trimmed_out.is_empty() {
        return Err("Empty output directory".to_string());
    }

    let mgr = Arc::clone(manager());
    ensure_monitor_running(&mgr);

    // If the exact same source is already managed and active/paused/failed, reuse & resume/retry it
    let mut respawn_failed: Option<(i32, String, String)> = None;
    if let Ok(mut list) = mgr.entries.lock() {
        if let Some(existing) = list.iter_mut().find(|e| e.source == trimmed_src && !e.canceled) {
            let existing_id = existing.id;
            if existing.failed_error.is_some()
                && existing.handle.is_none()
                && existing.resolve_task.is_none()
            {
                existing.failed_error = None;
                existing.user_paused = false;
                existing.auto_paused_for_seed = false;
                existing.output_dir = trimmed_out.to_string();
                existing.save_path = trimmed_out.to_string();
                respawn_failed = Some((existing_id, existing.source.clone(), existing.output_dir.clone()));
            } else if existing.user_paused {
                existing.user_paused = false;
                existing.auto_paused_for_seed = false;
                if let Some(h) = existing.handle.clone() {
                    let m = Arc::clone(&mgr);
                    mgr.rt.spawn(async move {
                        let s = { m.session_state.lock().await.session.clone() };
                        if let Some(session) = s {
                            let _ = session.unpause(&h).await;
                        }
                    });
                }
            }
            if respawn_failed.is_none() {
                return Ok(existing_id);
            }
        }
    }
    if let Some((existing_id, src, out_dir)) = respawn_failed {
        spawn_add_for_entry(mgr, existing_id, src, out_dir);
        return Ok(existing_id);
    }

    let id = mgr.next_id.fetch_add(1, Ordering::SeqCst);
    let initial_name = extract_initial_name(trimmed_src);
    let entry = TorrentEntry {
        id,
        source: trimmed_src.to_string(),
        output_dir: trimmed_out.to_string(),
        save_path: trimmed_out.to_string(),
        name: initial_name,
        rqbit_id: None,
        handle: None,
        resolve_task: None,
        user_paused: false,
        auto_paused_for_seed: false,
        canceled: false,
        failed_error: None,
        last_progress_bytes: 0,
        last_total_bytes: 0,
        finished: false,
    };

    if let Ok(mut list) = mgr.entries.lock() {
        list.insert(0, entry);
    }

    spawn_add_for_entry(mgr, id, trimmed_src.to_string(), trimmed_out.to_string());
    Ok(id)
}

pub fn pause_torrent(id: i32) -> bool {
    let Some(mgr) = MANAGER.get().cloned() else {
        return false;
    };
    let handle_opt = {
        let Ok(mut list) = mgr.entries.lock() else {
            return false;
        };
        let Some(entry) = list.iter_mut().find(|e| e.id == id) else {
            return false;
        };
        entry.user_paused = true;
        entry.auto_paused_for_seed = false;
        entry.handle.clone()
    };

    if let Some(handle) = handle_opt {
        let m = Arc::clone(&mgr);
        mgr.rt.spawn(async move {
            let s = { m.session_state.lock().await.session.clone() };
            if let Some(session) = s {
                let _ = session.pause(&handle).await;
            }
        });
    }
    true
}

pub fn resume_torrent(id: i32) -> bool {
    let Some(mgr) = MANAGER.get().cloned() else {
        return false;
    };
    let (handle_opt, readd_info) = {
        let Ok(mut list) = mgr.entries.lock() else {
            return false;
        };
        let Some(entry) = list.iter_mut().find(|e| e.id == id) else {
            return false;
        };
        entry.user_paused = false;
        entry.auto_paused_for_seed = false;
        entry.canceled = false;
        entry.failed_error = None;
        if let Some(h) = entry.handle.clone() {
            (Some(h), None)
        } else if entry.resolve_task.is_none() {
            (None, Some((entry.source.clone(), entry.output_dir.clone())))
        } else {
            (None, None)
        }
    };

    if let Some(handle) = handle_opt {
        let m = Arc::clone(&mgr);
        mgr.rt.spawn(async move {
            let s = { m.session_state.lock().await.session.clone() };
            if let Some(session) = s {
                let _ = session.unpause(&handle).await;
            }
        });
    } else if let Some((source, output_dir)) = readd_info {
        spawn_add_for_entry(mgr, id, source, output_dir);
    }
    true
}

pub fn cancel_torrent(id: i32) -> bool {
    let Some(mgr) = MANAGER.get().cloned() else {
        return false;
    };
    let rid_opt = {
        let Ok(mut list) = mgr.entries.lock() else {
            return false;
        };
        let Some(entry) = list.iter_mut().find(|e| e.id == id) else {
            return false;
        };
        entry.canceled = true;
        entry.user_paused = false;
        entry.auto_paused_for_seed = false;
        // Let any in-flight resolve_task finish and observe `entry.canceled` so it cleanly deletes from librqbit::Session
        let _ = entry.resolve_task.take();
        entry.handle = None;
        entry.rqbit_id.take()
    };

    if let Some(rid) = rid_opt {
        let m = Arc::clone(&mgr);
        mgr.rt.spawn(async move {
            let s = { m.session_state.lock().await.session.clone() };
            if let Some(session) = s {
                let _ = session.delete(TorrentIdOrHash::Id(rid), true).await;
            }
        });
    }
    true
}

pub fn delete_torrent(id: i32, delete_files: bool) -> bool {
    let Some(mgr) = MANAGER.get().cloned() else {
        return false;
    };
    let (rid_opt, fallback_save_path, base_output_dir) = {
        let Ok(mut list) = mgr.entries.lock() else {
            return false;
        };
        let Some(pos) = list.iter().position(|e| e.id == id) else {
            return false;
        };
        let mut entry = list.remove(pos);
        // Let any in-flight resolve_task observe removal from `entries` and delete cleanly from librqbit::Session
        let _ = entry.resolve_task.take();
        (entry.rqbit_id.take(), entry.save_path, entry.output_dir)
    };

    if let Some(rid) = rid_opt {
        let m = Arc::clone(&mgr);
        mgr.rt.spawn(async move {
            let s = { m.session_state.lock().await.session.clone() };
            if let Some(session) = s {
                let _ = session.delete(TorrentIdOrHash::Id(rid), delete_files).await;
            }
        });
    } else if delete_files && !fallback_save_path.is_empty() && fallback_save_path != base_output_dir
    {
        let p = PathBuf::from(&fallback_save_path);
        if p.is_file() {
            let _ = std::fs::remove_file(&p);
        } else if p.is_dir() {
            let _ = std::fs::remove_dir_all(&p);
        }
    }
    true
}

pub fn set_seeding_allowed(allowed: bool) {
    if let Some(mgr) = MANAGER.get() {
        let prev = mgr.allow_seeding.swap(allowed, Ordering::SeqCst);
        if prev != allowed {
            mgr.seeding_notify.notify_one();
        }
    } else {
        // Store early if called before first torrent is added
        let mgr = manager();
        mgr.allow_seeding.store(allowed, Ordering::SeqCst);
    }
}

pub fn is_seeding_allowed() -> bool {
    MANAGER
        .get()
        .map(|m| m.allow_seeding.load(Ordering::Relaxed))
        .unwrap_or(false)
}

/// Formats all managed torrents as TSV lines:
/// `id\tstatus\tdownloaded\ttotal\tdown_bps\tup_bps\tpeers\tseeding\tname\tsave_path\terror`
/// Status codes match DownloadStatus:
/// 0=Connecting, 1=Downloading, 2=Paused, 3=Completed, 4=Failed, 5=Canceled
pub fn list_torrents_tsv() -> String {
    let Some(mgr) = MANAGER.get() else {
        return String::new();
    };
    let Ok(list) = mgr.entries.lock() else {
        return String::new();
    };
    if list.is_empty() {
        return String::new();
    }

    let mut out = String::new();
    for e in list.iter() {
        let mut status: i32;
        let mut downloaded = e.last_progress_bytes;
        let mut total = e.last_total_bytes;
        let mut down_bps: u64 = 0;
        let mut up_bps: u64 = 0;
        let mut peers: usize = 0;
        let mut seeding: i32 = 0;
        let mut name = e.name.clone();
        let mut err = e.failed_error.clone().unwrap_or_default();

        if e.canceled {
            status = 5;
        } else if let Some(handle) = e.handle.as_ref() {
            let stats = handle.stats();
            if let Some(nm) = handle.name() {
                if !nm.trim().is_empty() {
                    name = nm;
                }
            }
            downloaded = stats.progress_bytes;
            total = stats.total_bytes;
            if let Some(live) = stats.live.as_ref() {
                down_bps = (live.download_speed.mbps * 1024.0 * 1024.0).max(0.0) as u64;
                up_bps = (live.upload_speed.mbps * 1024.0 * 1024.0).max(0.0) as u64;
                peers = live.snapshot.peer_stats.live;
            }
            if let Some(se) = stats.error.as_ref() {
                err = se.clone();
            }

            if stats.finished {
                status = 3;
                if total > 0 {
                    downloaded = total;
                }
                if matches!(stats.state, TorrentStatsState::Live) {
                    seeding = 1;
                }
            } else {
                status = match stats.state {
                    TorrentStatsState::Initializing => 0,
                    TorrentStatsState::Live => 1,
                    TorrentStatsState::Paused => 2,
                    TorrentStatsState::Error => 4,
                };
                if e.user_paused && status != 4 {
                    status = 2;
                }
            }
        } else if !err.is_empty() {
            status = 4;
        } else if e.user_paused {
            status = 2;
        } else {
            status = 0; // Connecting / fetching magnet metadata
        }

        out.push_str(&format!(
            "{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\n",
            e.id,
            status,
            downloaded,
            total,
            down_bps,
            up_bps,
            peers,
            seeding,
            sanitize_tsv_field(&name),
            sanitize_tsv_field(&e.save_path),
            sanitize_tsv_field(&err),
        ));
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn extracts_magnet_display_name() {
        let m = "magnet:?xt=urn:btih:08ada5a7a6183aae1e09d831df6748d566095a10&dn=Sintel+2010%201080p.mkv&tr=udp://tracker.example:6969";
        assert_eq!(extract_initial_name(m), "Sintel 2010 1080p.mkv");
    }

    #[test]
    fn extracts_local_torrent_stem() {
        assert_eq!(
            extract_initial_name("/storage/emulated/0/Download/ubuntu-24.04.iso.torrent"),
            "ubuntu-24.04.iso"
        );
    }

    #[test]
    fn sanitizes_tsv_fields() {
        assert_eq!(sanitize_tsv_field("a\tb\nc\rd"), "a b c d");
    }

    #[test]
    fn rejects_empty_torrent_inputs() {
        assert!(add_torrent_source("", "/tmp").is_err());
        assert!(add_torrent_source("magnet:?xt=urn:btih:abc", "").is_err());
    }

    #[test]
    fn toggles_seeding_flag() {
        set_seeding_allowed(false);
        assert!(!is_seeding_allowed());
        set_seeding_allowed(true);
        assert!(is_seeding_allowed());
        set_seeding_allowed(false);
    }
}
