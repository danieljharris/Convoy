#![allow(non_camel_case_types, dead_code)]

use std::os::raw::{c_char, c_int};

pub type ConvoyEngine = std::ffi::c_void;

pub const CONVOY_STATUS_OK: c_int = 0;
pub const CONVOY_STATUS_ERROR: c_int = 1;
pub const CONVOY_STATUS_WARN: c_int = 2;

#[repr(C)]
pub struct ConvoyCustomResult {
    pub status: c_int,
    pub doc_json: *mut c_char,
    pub message: *mut c_char,
}

extern "C" {
    pub fn convoy_engine_create(version_path: *const c_char) -> *mut ConvoyEngine;
    pub fn convoy_engine_destroy(engine: *mut ConvoyEngine);
    pub fn convoy_engine_register_rust_handler(handler_name: *const c_char);
    pub fn convoy_engine_validate(
        engine: *mut ConvoyEngine,
        catalog_json: *const c_char,
    ) -> *mut c_char;
    pub fn convoy_engine_migrate_atomic(
        engine: *mut ConvoyEngine,
        input_json: *const c_char,
        catalog_json: *const c_char,
        has_from_version: c_int,
        from_version: c_int,
        has_to_version: c_int,
        to_version: c_int,
    ) -> *mut c_char;
    pub fn convoy_engine_migrate_atomic_str(
        engine: *mut ConvoyEngine,
        input_json: *const c_char,
        catalog_json: *const c_char,
        has_from_version: c_int,
        from_version: c_int,
        from_version_str: *const c_char,
        has_to_version: c_int,
        to_version: c_int,
        to_version_str: *const c_char,
    ) -> *mut c_char;
    pub fn convoy_merge_migration_steps_json(steps_json: *const c_char) -> *mut c_char;
    pub fn convoy_migrations_steps_array_json(catalog_json: *const c_char) -> *mut c_char;
    pub fn convoy_schema_version_status_json(
        engine: *mut ConvoyEngine,
        catalog_json: *const c_char,
        document_json: *const c_char,
    ) -> *mut c_char;
    pub fn convoy_free_string(s: *mut c_char);
}

pub(crate) fn strdup(s: &str) -> *mut c_char {
    std::ffi::CString::new(s).expect("NUL in strdup").into_raw()
}
