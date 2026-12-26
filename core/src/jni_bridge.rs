use jni::objects::{JClass, JObject, JString};
use jni::sys::{jboolean, jint, jobjectArray, jstring};
use jni::JNIEnv;

use crate::adblock::{global_engine, ResourceType};
use crate::{format_display_host, resolve_input, set_search_engine, CORE_VERSION};

#[no_mangle]
pub extern "system" fn Java_io_maru_nanamibrowser_core_NanamiCore_resolveInputNative(
    mut env: JNIEnv,
    _class: JClass,
    input: JString,
) -> jobjectArray {
    let raw: String = env
        .get_string(&input)
        .map(|s| s.into())
        .unwrap_or_default();

    let resolved = resolve_input(&raw);

    let Ok(arr) = env.new_object_array(3, "java/lang/String", JObject::null()) else {
        return std::ptr::null_mut();
    };

    if let Ok(j_url) = env.new_string(&resolved.url) {
        let _ = env.set_object_array_element(&arr, 0, j_url);
    }
    if let Ok(j_label) = env.new_string(&resolved.label) {
        let _ = env.set_object_array_element(&arr, 1, j_label);
    }
    if let Ok(j_kind) = env.new_string(resolved.kind.as_str()) {
        let _ = env.set_object_array_element(&arr, 2, j_kind);
    }

    arr.into_raw()
}

#[no_mangle]
pub extern "system" fn Java_io_maru_nanamibrowser_core_NanamiCore_setSearchEngineNative(
    mut env: JNIEnv,
    _class: JClass,
    name: JString,
    url_template: JString,
) {
    let n: String = env.get_string(&name).map(|s| s.into()).unwrap_or_default();
    let t: String = env
        .get_string(&url_template)
        .map(|s| s.into())
        .unwrap_or_default();
    set_search_engine(&n, &t);
}

#[no_mangle]
pub extern "system" fn Java_io_maru_nanamibrowser_core_NanamiCore_formatHostNative(
    mut env: JNIEnv,
    _class: JClass,
    url: JString,
) -> jstring {
    let raw: String = env.get_string(&url).map(|s| s.into()).unwrap_or_default();
    let host = format_display_host(&raw);
    env.new_string(host)
        .map(|s| s.into_raw())
        .unwrap_or(std::ptr::null_mut())
}

#[no_mangle]
pub extern "system" fn Java_io_maru_nanamibrowser_core_NanamiCore_coreVersionNative(
    env: JNIEnv,
    _class: JClass,
) -> jstring {
    env.new_string(CORE_VERSION)
        .map(|s| s.into_raw())
        .unwrap_or(std::ptr::null_mut())
}

#[no_mangle]
pub extern "system" fn Java_io_maru_nanamibrowser_core_NanamiCore_adblockShouldBlockNative(
    mut env: JNIEnv,
    _class: JClass,
    request_url: JString,
    page_url: JString,
    resource_type: jint,
) -> jboolean {
    let req: String = env.get_string(&request_url).map(|s| s.into()).unwrap_or_default();
    let page: String = env.get_string(&page_url).map(|s| s.into()).unwrap_or_default();
    if let Ok(engine) = global_engine().read() {
        return if engine.should_block(&req, &page, ResourceType::from_i32(resource_type)) {
            1
        } else {
            0
        };
    }
    0
}

#[no_mangle]
pub extern "system" fn Java_io_maru_nanamibrowser_core_NanamiCore_adblockSetSitePausedNative(
    mut env: JNIEnv,
    _class: JClass,
    host: JString,
    paused: jboolean,
) {
    let h: String = env.get_string(&host).map(|s| s.into()).unwrap_or_default();
    if let Ok(mut engine) = global_engine().write() {
        engine.set_site_paused(&h, paused != 0);
    }
}

#[no_mangle]
pub extern "system" fn Java_io_maru_nanamibrowser_core_NanamiCore_adblockIsSitePausedNative(
    mut env: JNIEnv,
    _class: JClass,
    host: JString,
) -> jboolean {
    let h: String = env.get_string(&host).map(|s| s.into()).unwrap_or_default();
    if let Ok(engine) = global_engine().read() {
        return if engine.is_site_paused(&h) { 1 } else { 0 };
    }
    0
}

#[no_mangle]
pub extern "system" fn Java_io_maru_nanamibrowser_core_NanamiCore_adblockLoadTextNative(
    mut env: JNIEnv,
    _class: JClass,
    text: JString,
    clear_existing: jboolean,
) -> jint {
    let raw: String = env.get_string(&text).map(|s| s.into()).unwrap_or_default();
    let mut batch = crate::adblock::AdblockEngine::new_empty();
    if !raw.is_empty() {
        batch.load_filter_list(&raw);
    }
    if let Ok(mut engine) = global_engine().write() {
        if clear_existing != 0 {
            engine.clear_rules();
        }
        engine.merge_from(batch);
        return engine.rule_count() as jint;
    }
    0
}

#[no_mangle]
pub extern "system" fn Java_io_maru_nanamibrowser_core_NanamiCore_adblockRuleCountNative(
    _env: JNIEnv,
    _class: JClass,
) -> jint {
    if let Ok(engine) = global_engine().read() {
        return engine.rule_count() as jint;
    }
    0
}

#[no_mangle]
pub extern "system" fn Java_io_maru_nanamibrowser_core_NanamiCore_adblockGetCosmeticCssNative(
    mut env: JNIEnv,
    _class: JClass,
    page_url: JString,
) -> jstring {
    let page: String = env.get_string(&page_url).map(|s| s.into()).unwrap_or_default();
    let css = if let Ok(engine) = global_engine().read() {
        engine.cosmetic_css_for_page(&page)
    } else {
        String::new()
    };
    env.new_string(css)
        .map(|s| s.into_raw())
        .unwrap_or(std::ptr::null_mut())
}

#[no_mangle]
pub extern "system" fn Java_io_maru_nanamibrowser_core_NanamiCore_syncStartNative(
    mut env: JNIEnv,
    _class: JClass,
    device_name: JString,
    platform: JString,
) {
    let name: String = env.get_string(&device_name).map(|s| s.into()).unwrap_or_default();
    let plat: String = env.get_string(&platform).map(|s| s.into()).unwrap_or_default();
    crate::sync::start_lan_sync(&name, &plat);
}

#[no_mangle]
pub extern "system" fn Java_io_maru_nanamibrowser_core_NanamiCore_syncSetEnabledNative(
    _env: JNIEnv,
    _class: JClass,
    enabled: jboolean,
) {
    crate::sync::set_enabled(enabled != 0);
}

#[no_mangle]
pub extern "system" fn Java_io_maru_nanamibrowser_core_NanamiCore_syncIsEnabledNative(
    _env: JNIEnv,
    _class: JClass,
) -> jboolean {
    if crate::sync::is_enabled() { 1 } else { 0 }
}

#[no_mangle]
pub extern "system" fn Java_io_maru_nanamibrowser_core_NanamiCore_syncAnnounceNative(
    mut env: JNIEnv,
    _class: JClass,
    url: JString,
    title: JString,
) {
    let u: String = env.get_string(&url).map(|s| s.into()).unwrap_or_default();
    let t: String = env.get_string(&title).map(|s| s.into()).unwrap_or_default();
    crate::sync::announce_page(&u, &t);
}

#[no_mangle]
pub extern "system" fn Java_io_maru_nanamibrowser_core_NanamiCore_syncGetPeersTsvNative(
    env: JNIEnv,
    _class: JClass,
) -> jstring {
    let tsv = crate::sync::format_peers_tsv();
    env.new_string(tsv)
        .map(|s| s.into_raw())
        .unwrap_or(std::ptr::null_mut())
}

#[no_mangle]
pub extern "system" fn Java_io_maru_nanamibrowser_core_NanamiCore_vaultShareStartNative(
    mut env: JNIEnv,
    _class: JClass,
    creds_tsv: JString,
    count: jint,
) -> jstring {
    let tsv: String = env.get_string(&creds_tsv).map(|s| s.into()).unwrap_or_default();
    let res = match crate::sync::start_vault_share(&tsv, count.max(0) as usize) {
        Ok((code, port)) => format!("{code}|{port}"),
        Err(_) => String::new(),
    };
    env.new_string(res)
        .map(|s| s.into_raw())
        .unwrap_or(std::ptr::null_mut())
}

#[no_mangle]
pub extern "system" fn Java_io_maru_nanamibrowser_core_NanamiCore_vaultShareStopNative(
    _env: JNIEnv,
    _class: JClass,
) {
    crate::sync::stop_vault_share();
}

#[no_mangle]
pub extern "system" fn Java_io_maru_nanamibrowser_core_NanamiCore_vaultShareIsActiveNative(
    _env: JNIEnv,
    _class: JClass,
) -> jboolean {
    if crate::sync::is_vault_share_active() { 1 } else { 0 }
}

#[no_mangle]
pub extern "system" fn Java_io_maru_nanamibrowser_core_NanamiCore_vaultGetPeersTsvNative(
    env: JNIEnv,
    _class: JClass,
) -> jstring {
    let tsv = crate::sync::format_vault_peers_tsv();
    env.new_string(tsv)
        .map(|s| s.into_raw())
        .unwrap_or(std::ptr::null_mut())
}

#[no_mangle]
pub extern "system" fn Java_io_maru_nanamibrowser_core_NanamiCore_vaultPullNative(
    mut env: JNIEnv,
    _class: JClass,
    ip: JString,
    port: jint,
    code: JString,
) -> jstring {
    let ip_str: String = env.get_string(&ip).map(|s| s.into()).unwrap_or_default();
    let code_str: String = env.get_string(&code).map(|s| s.into()).unwrap_or_default();
    let out = if port <= 0 || port > 65535 {
        "ERR:-3".to_string()
    } else {
        match crate::sync::pull_vault_from_peer(&ip_str, port as u16, &code_str) {
            Ok(tsv) => format!("OK:{tsv}"),
            Err(e) => format!("ERR:{e}"),
        }
    };
    env.new_string(out)
        .map(|s| s.into_raw())
        .unwrap_or(std::ptr::null_mut())
}

#[no_mangle]
pub extern "system" fn Java_io_maru_nanamibrowser_core_NanamiCore_syncLocalIpNative(
    env: JNIEnv,
    _class: JClass,
) -> jstring {
    let ip = crate::sync::get_local_lan_ip();
    env.new_string(ip)
        .map(|s| s.into_raw())
        .unwrap_or(std::ptr::null_mut())
}

#[no_mangle]
pub extern "system" fn Java_io_maru_nanamibrowser_core_NanamiCore_vaultReceiveStartNative(
    env: JNIEnv,
    _class: JClass,
) -> jstring {
    let res = match crate::sync::start_vault_receive() {
        Ok((code, ip, port)) => format!("{code}|{ip}|{port}"),
        Err(_) => String::new(),
    };
    env.new_string(res)
        .map(|s| s.into_raw())
        .unwrap_or(std::ptr::null_mut())
}

#[no_mangle]
pub extern "system" fn Java_io_maru_nanamibrowser_core_NanamiCore_vaultReceiveStopNative(
    _env: JNIEnv,
    _class: JClass,
) {
    crate::sync::stop_vault_receive();
}

#[no_mangle]
pub extern "system" fn Java_io_maru_nanamibrowser_core_NanamiCore_vaultReceiveIsActiveNative(
    _env: JNIEnv,
    _class: JClass,
) -> jboolean {
    if crate::sync::is_vault_receive_active() { 1 } else { 0 }
}

#[no_mangle]
pub extern "system" fn Java_io_maru_nanamibrowser_core_NanamiCore_vaultTakeReceivedNative(
    env: JNIEnv,
    _class: JClass,
) -> jstring {
    let res = crate::sync::take_received_vault_tsv().unwrap_or_default();
    env.new_string(res)
        .map(|s| s.into_raw())
        .unwrap_or(std::ptr::null_mut())
}

#[no_mangle]
pub extern "system" fn Java_io_maru_nanamibrowser_core_NanamiCore_vaultPushNative(
    mut env: JNIEnv,
    _class: JClass,
    ip: JString,
    port: jint,
    code: JString,
    creds_tsv: JString,
) -> jint {
    let ip_str: String = env.get_string(&ip).map(|s| s.into()).unwrap_or_default();
    let code_str: String = env.get_string(&code).map(|s| s.into()).unwrap_or_default();
    let tsv_str: String = env.get_string(&creds_tsv).map(|s| s.into()).unwrap_or_default();
    if port <= 0 || port > 65535 {
        return -3;
    }
    match crate::sync::push_vault_to_peer(&ip_str, port as u16, &code_str, &tsv_str) {
        Ok(()) => 0,
        Err(e) => e as jint,
    }
}

#[no_mangle]
pub extern "system" fn Java_io_maru_nanamibrowser_core_NanamiCore_torrentAddNative(
    mut env: JNIEnv,
    _class: JClass,
    source: JString,
    output_dir: JString,
) -> jint {
    let src: String = env.get_string(&source).map(|s| s.into()).unwrap_or_default();
    let out: String = env.get_string(&output_dir).map(|s| s.into()).unwrap_or_default();
    match crate::torrent::add_torrent_source(&src, &out) {
        Ok(id) => id as jint,
        Err(_) => -1,
    }
}

#[no_mangle]
pub extern "system" fn Java_io_maru_nanamibrowser_core_NanamiCore_torrentPauseNative(
    _env: JNIEnv,
    _class: JClass,
    id: jint,
) -> jboolean {
    if crate::torrent::pause_torrent(id) { 1 } else { 0 }
}

#[no_mangle]
pub extern "system" fn Java_io_maru_nanamibrowser_core_NanamiCore_torrentResumeNative(
    _env: JNIEnv,
    _class: JClass,
    id: jint,
) -> jboolean {
    if crate::torrent::resume_torrent(id) { 1 } else { 0 }
}

#[no_mangle]
pub extern "system" fn Java_io_maru_nanamibrowser_core_NanamiCore_torrentCancelNative(
    _env: JNIEnv,
    _class: JClass,
    id: jint,
) -> jboolean {
    if crate::torrent::cancel_torrent(id) { 1 } else { 0 }
}

#[no_mangle]
pub extern "system" fn Java_io_maru_nanamibrowser_core_NanamiCore_torrentDeleteNative(
    _env: JNIEnv,
    _class: JClass,
    id: jint,
    delete_files: jboolean,
) -> jboolean {
    if crate::torrent::delete_torrent(id, delete_files != 0) { 1 } else { 0 }
}

#[no_mangle]
pub extern "system" fn Java_io_maru_nanamibrowser_core_NanamiCore_torrentSetSeedingAllowedNative(
    _env: JNIEnv,
    _class: JClass,
    allowed: jboolean,
) {
    crate::torrent::set_seeding_allowed(allowed != 0);
}

#[no_mangle]
pub extern "system" fn Java_io_maru_nanamibrowser_core_NanamiCore_torrentListTsvNative(
    env: JNIEnv,
    _class: JClass,
) -> jstring {
    let tsv = crate::torrent::list_torrents_tsv();
    env.new_string(tsv)
        .map(|s| s.into_raw())
        .unwrap_or(std::ptr::null_mut())
}
