use std::ffi::{c_char, c_int, CStr};
use std::ptr;

use crate::{format_display_host, resolve_input, CORE_VERSION};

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
