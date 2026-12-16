use jni::objects::{JClass, JObject, JString};
use jni::sys::{jobjectArray, jstring};
use jni::JNIEnv;

use crate::{format_display_host, resolve_input, CORE_VERSION};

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
