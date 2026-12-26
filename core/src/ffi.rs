use std::ffi::{c_char, c_int, CStr};
use std::ptr;

use crate::adblock::{global_engine, ResourceType};
use crate::{format_display_host, resolve_input, set_search_engine, CORE_VERSION};

fn write_c_string(src: &str, dst: *mut c_char, cap: usize) -> c_int {
    if dst.is_null() || cap == 0 {
        return -1;
    }
    let bytes = src.as_bytes();
    let max_copy = cap - 1;
    let mut copy_len = bytes.len().min(max_copy);
    // Keep UTF-8 boundary intact if truncated
    while copy_len > 0 && !src.is_char_boundary(copy_len) {
        copy_len -= 1;
    }
    unsafe {
        ptr::copy_nonoverlapping(bytes.as_ptr(), dst as *mut u8, copy_len);
        *dst.add(copy_len) = 0;
    }
    0
}

#[no_mangle]
pub unsafe extern "C" fn nanami_resolve_input(
    input: *const c_char,
    out_url: *mut c_char,
    url_cap: usize,
    out_label: *mut c_char,
    label_cap: usize,
    out_kind: *mut c_int,
) -> c_int {
    let raw = if input.is_null() {
        ""
    } else {
        match CStr::from_ptr(input).to_str() {
            Ok(s) => s,
            Err(_) => return -2,
        }
    };

    let resolved = resolve_input(raw);
    if write_c_string(&resolved.url, out_url, url_cap) != 0 {
        return -3;
    }
    if !out_label.is_null() && label_cap > 0 {
        let _ = write_c_string(&resolved.label, out_label, label_cap);
    }
    if !out_kind.is_null() {
        *out_kind = resolved.kind as c_int;
    }
    0
}

#[no_mangle]
pub unsafe extern "C" fn nanami_set_search_engine(
    name: *const c_char,
    url_template: *const c_char,
) -> c_int {
    let n = if name.is_null() {
        ""
    } else {
        CStr::from_ptr(name).to_str().unwrap_or("")
    };
    let t = if url_template.is_null() {
        ""
    } else {
        CStr::from_ptr(url_template).to_str().unwrap_or("")
    };
    set_search_engine(n, t);
    0
}

#[no_mangle]
pub unsafe extern "C" fn nanami_format_host(
    url: *const c_char,
    out_host: *mut c_char,
    host_cap: usize,
) -> c_int {
    let raw = if url.is_null() {
        ""
    } else {
        match CStr::from_ptr(url).to_str() {
            Ok(s) => s,
            Err(_) => return -2,
        }
    };
    let host = format_display_host(raw);
    write_c_string(&host, out_host, host_cap)
}

#[no_mangle]
pub unsafe extern "C" fn nanami_core_version(out_ver: *mut c_char, ver_cap: usize) -> c_int {
    write_c_string(CORE_VERSION, out_ver, ver_cap)
}

#[no_mangle]
pub unsafe extern "C" fn nanami_adblock_load_text(
    text: *const c_char,
    clear_existing: c_int,
) -> c_int {
    let raw = if text.is_null() {
        ""
    } else {
        match CStr::from_ptr(text).to_str() {
            Ok(s) => s,
            Err(_) => return -2,
        }
    };
    let mut batch = crate::adblock::AdblockEngine::new_empty();
    if !raw.is_empty() {
        batch.load_filter_list(raw);
    }
    if let Ok(mut engine) = global_engine().write() {
        if clear_existing != 0 {
            engine.clear_rules();
        }
        engine.merge_from(batch);
        return engine.rule_count() as c_int;
    }
    -1
}

#[no_mangle]
pub unsafe extern "C" fn nanami_adblock_should_block(
    request_url: *const c_char,
    page_url: *const c_char,
    resource_type: c_int,
) -> c_int {
    if request_url.is_null() {
        return 0;
    }
    let Ok(req) = CStr::from_ptr(request_url).to_str() else {
        return 0;
    };
    let page = if page_url.is_null() {
        ""
    } else {
        CStr::from_ptr(page_url).to_str().unwrap_or("")
    };
    if let Ok(engine) = global_engine().read() {
        return if engine.should_block(req, page, ResourceType::from_i32(resource_type)) {
            1
        } else {
            0
        };
    }
    0
}

#[no_mangle]
pub unsafe extern "C" fn nanami_adblock_set_site_paused(
    host: *const c_char,
    paused: c_int,
) -> c_int {
    if host.is_null() {
        return -1;
    }
    let Ok(h) = CStr::from_ptr(host).to_str() else {
        return -2;
    };
    if let Ok(mut engine) = global_engine().write() {
        engine.set_site_paused(h, paused != 0);
        return 0;
    }
    -1
}

#[no_mangle]
pub unsafe extern "C" fn nanami_adblock_is_site_paused(host: *const c_char) -> c_int {
    if host.is_null() {
        return 0;
    }
    let Ok(h) = CStr::from_ptr(host).to_str() else {
        return 0;
    };
    if let Ok(engine) = global_engine().read() {
        return if engine.is_site_paused(h) { 1 } else { 0 };
    }
    0
}

#[no_mangle]
pub unsafe extern "C" fn nanami_adblock_get_cosmetic_css(
    page_url: *const c_char,
    out_css: *mut c_char,
    css_cap: usize,
) -> c_int {
    if out_css.is_null() || css_cap == 0 {
        return -1;
    }
    let page = if page_url.is_null() {
        ""
    } else {
        CStr::from_ptr(page_url).to_str().unwrap_or("")
    };
    if let Ok(engine) = global_engine().read() {
        let css = engine.cosmetic_css_for_page(page);
        let slice = if css.len() >= css_cap {
            let max_end = css_cap - 1;
            let mut end = max_end;
            while end > 0 && !css.is_char_boundary(end) {
                end -= 1;
            }
            if let Some(nl) = css[..end].rfind('\n') {
                &css[..nl + 1]
            } else {
                &css[..end]
            }
        } else {
            css.as_str()
        };
        if write_c_string(slice, out_css, css_cap) == 0 {
            return slice.len() as c_int;
        }
    }
    0
}

#[no_mangle]
pub extern "C" fn nanami_adblock_rule_count() -> c_int {
    if let Ok(engine) = global_engine().read() {
        return engine.rule_count() as c_int;
    }
    0
}

#[no_mangle]
pub unsafe extern "C" fn nanami_sync_start(
    device_name: *const c_char,
    platform: *const c_char,
) {
    let name = if device_name.is_null() {
        ""
    } else {
        CStr::from_ptr(device_name).to_str().unwrap_or("")
    };
    let plat = if platform.is_null() {
        ""
    } else {
        CStr::from_ptr(platform).to_str().unwrap_or("")
    };
    crate::sync::start_lan_sync(name, plat);
}

#[no_mangle]
pub extern "C" fn nanami_sync_set_enabled(enabled: c_int) {
    crate::sync::set_enabled(enabled != 0);
}

#[no_mangle]
pub extern "C" fn nanami_sync_is_enabled() -> c_int {
    if crate::sync::is_enabled() { 1 } else { 0 }
}

#[no_mangle]
pub unsafe extern "C" fn nanami_sync_announce(url: *const c_char, title: *const c_char) {
    let u = if url.is_null() {
        ""
    } else {
        CStr::from_ptr(url).to_str().unwrap_or("")
    };
    let t = if title.is_null() {
        ""
    } else {
        CStr::from_ptr(title).to_str().unwrap_or("")
    };
    crate::sync::announce_page(u, t);
}

#[no_mangle]
pub unsafe extern "C" fn nanami_sync_get_peers_tsv(out_buf: *mut c_char, cap: usize) -> c_int {
    if out_buf.is_null() || cap == 0 {
        return -1;
    }
    let tsv = crate::sync::format_peers_tsv();
    write_c_string(&tsv, out_buf, cap)
}

#[no_mangle]
pub unsafe extern "C" fn nanami_vault_share_start(
    creds_tsv: *const c_char,
    count: c_int,
    out_code: *mut c_char,
    code_cap: usize,
) -> c_int {
    if out_code.is_null() || code_cap < 7 {
        return -1;
    }
    let tsv = if creds_tsv.is_null() {
        ""
    } else {
        CStr::from_ptr(creds_tsv).to_str().unwrap_or("")
    };
    match crate::sync::start_vault_share(tsv, count.max(0) as usize) {
        Ok((code, port)) => {
            if write_c_string(&code, out_code, code_cap) != 0 {
                return -1;
            }
            port as c_int
        }
        Err(_) => -1,
    }
}

#[no_mangle]
pub extern "C" fn nanami_vault_share_stop() {
    crate::sync::stop_vault_share();
}

#[no_mangle]
pub extern "C" fn nanami_vault_share_is_active() -> c_int {
    if crate::sync::is_vault_share_active() { 1 } else { 0 }
}

#[no_mangle]
pub unsafe extern "C" fn nanami_vault_get_peers_tsv(out_buf: *mut c_char, cap: usize) -> c_int {
    if out_buf.is_null() || cap == 0 {
        return -1;
    }
    let tsv = crate::sync::format_vault_peers_tsv();
    write_c_string(&tsv, out_buf, cap)
}

#[no_mangle]
pub unsafe extern "C" fn nanami_vault_pull(
    ip: *const c_char,
    port: c_int,
    code: *const c_char,
    out_tsv: *mut c_char,
    tsv_cap: usize,
) -> c_int {
    if ip.is_null() || code.is_null() || out_tsv.is_null() || tsv_cap == 0 || port <= 0 || port > 65535 {
        return -1;
    }
    let Ok(ip_str) = CStr::from_ptr(ip).to_str() else {
        return -1;
    };
    let Ok(code_str) = CStr::from_ptr(code).to_str() else {
        return -1;
    };
    match crate::sync::pull_vault_from_peer(ip_str, port as u16, code_str) {
        Ok(tsv) => {
            if tsv.len() + 1 > tsv_cap {
                return -4;
            }
            if write_c_string(&tsv, out_tsv, tsv_cap) != 0 {
                return -4;
            }
            tsv.len() as c_int
        }
        Err(err_code) => err_code as c_int,
    }
}

#[no_mangle]
pub unsafe extern "C" fn nanami_sync_local_ip(out_ip: *mut c_char, cap: usize) -> c_int {
    let ip = crate::sync::get_local_lan_ip();
    write_c_string(&ip, out_ip, cap)
}

#[no_mangle]
pub unsafe extern "C" fn nanami_vault_receive_start(
    out_code: *mut c_char,
    code_cap: usize,
    out_ip: *mut c_char,
    ip_cap: usize,
) -> c_int {
    if out_code.is_null() || code_cap < 7 || out_ip.is_null() || ip_cap < 8 {
        return -1;
    }
    match crate::sync::start_vault_receive() {
        Ok((code, ip, port)) => {
            let _ = write_c_string(&code, out_code, code_cap);
            let _ = write_c_string(&ip, out_ip, ip_cap);
            port as c_int
        }
        Err(_) => -1,
    }
}

#[no_mangle]
pub extern "C" fn nanami_vault_receive_stop() {
    crate::sync::stop_vault_receive();
}

#[no_mangle]
pub extern "C" fn nanami_vault_receive_is_active() -> c_int {
    if crate::sync::is_vault_receive_active() { 1 } else { 0 }
}

#[no_mangle]
pub unsafe extern "C" fn nanami_vault_take_received(out_tsv: *mut c_char, cap: usize) -> c_int {
    if out_tsv.is_null() || cap == 0 {
        return -1;
    }
    match crate::sync::take_received_vault_tsv_if_fits(cap) {
        Ok(Some(tsv)) => {
            if write_c_string(&tsv, out_tsv, cap) != 0 {
                return -4;
            }
            tsv.len() as c_int
        }
        Ok(None) => -1,
        Err(()) => -4,
    }
}

#[no_mangle]
pub unsafe extern "C" fn nanami_vault_push(
    ip: *const c_char,
    port: c_int,
    code: *const c_char,
    creds_tsv: *const c_char,
) -> c_int {
    if ip.is_null() || code.is_null() || creds_tsv.is_null() || port <= 0 || port > 65535 {
        return -1;
    }
    let Ok(ip_str) = CStr::from_ptr(ip).to_str() else { return -1 };
    let Ok(code_str) = CStr::from_ptr(code).to_str() else { return -1 };
    let Ok(tsv_str) = CStr::from_ptr(creds_tsv).to_str() else { return -1 };
    match crate::sync::push_vault_to_peer(ip_str, port as u16, code_str, tsv_str) {
        Ok(()) => 0,
        Err(e) => e as c_int,
    }
}

#[no_mangle]
pub unsafe extern "C" fn nanami_torrent_add(
    source: *const c_char,
    output_dir: *const c_char,
    err_buf: *mut c_char,
    err_cap: usize,
) -> c_int {
    if source.is_null() || output_dir.is_null() {
        return -1;
    }
    let Ok(src) = CStr::from_ptr(source).to_str() else {
        return -1;
    };
    let Ok(out) = CStr::from_ptr(output_dir).to_str() else {
        return -1;
    };
    match crate::torrent::add_torrent_source(src, out) {
        Ok(id) => id as c_int,
        Err(e) => {
            if !err_buf.is_null() && err_cap > 0 {
                let _ = write_c_string(&e, err_buf, err_cap);
            }
            -1
        }
    }
}

#[no_mangle]
pub extern "C" fn nanami_torrent_pause(id: c_int) -> c_int {
    if crate::torrent::pause_torrent(id) { 1 } else { 0 }
}

#[no_mangle]
pub extern "C" fn nanami_torrent_resume(id: c_int) -> c_int {
    if crate::torrent::resume_torrent(id) { 1 } else { 0 }
}

#[no_mangle]
pub extern "C" fn nanami_torrent_cancel(id: c_int) -> c_int {
    if crate::torrent::cancel_torrent(id) { 1 } else { 0 }
}

#[no_mangle]
pub extern "C" fn nanami_torrent_delete(id: c_int, delete_files: c_int) -> c_int {
    if crate::torrent::delete_torrent(id, delete_files != 0) { 1 } else { 0 }
}

#[no_mangle]
pub extern "C" fn nanami_torrent_set_seeding_allowed(allowed: c_int) -> c_int {
    crate::torrent::set_seeding_allowed(allowed != 0);
    1
}

#[no_mangle]
pub unsafe extern "C" fn nanami_torrent_list_tsv(out_buf: *mut c_char, cap: usize) -> c_int {
    if out_buf.is_null() || cap == 0 {
        return -1;
    }
    let tsv = crate::torrent::list_torrents_tsv();
    write_c_string(&tsv, out_buf, cap)
}
