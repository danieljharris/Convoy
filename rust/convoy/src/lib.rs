//! Rust bindings for [Convoy](https://github.com/danieljharris/Convoy): the migration engine runs in C++
//! (`convoy.hpp`). JSON crosses the FFI boundary as UTF-8 strings (`serde_json::Value` on this side).

mod config_loader;
mod envelope;
mod ffi;
mod handlers;

pub use config_loader::{
    atomic_write_json, ConfigLoader, LoadOptions, MigrationCatalog, PersistOnSuccess,
    ValidateConfig, DEFAULT_SCHEMA_VERSION_POINTER,
};
pub use envelope::{parse_envelope, Envelope};
pub use handlers::CustomOpFn;

use std::ffi::{CStr, CString};
use std::os::raw::c_char;
use std::ptr;

pub type MigrateError = String;
pub type MigrateResult<T> = Result<T, MigrateError>;

/// Successful migration or validation, optionally carrying C++ `Result` warnings.
#[derive(Debug, Clone)]
pub struct MigrateOutcome<T> {
    pub value: T,
    pub warnings: Vec<String>,
}

impl<T> MigrateOutcome<T> {
    pub fn into_result(self) -> MigrateResult<T> {
        Ok(self.value)
    }
}

#[derive(Debug, Clone, Default)]
pub struct MigrateOptions {
    pub from_version: Option<i64>,
    pub to_version: Option<i64>,
    pub from_version_string: Option<String>,
    pub to_version_string: Option<String>,
}

pub fn migrate_err(message: impl Into<String>) -> MigrateError {
    message.into()
}

pub struct MigrationEngine {
    raw: *mut ffi::ConvoyEngine,
}

impl MigrationEngine {
    pub fn new() -> Self {
        Self::with_version_path("/version")
    }

    pub fn with_version_path(version_path: &str) -> Self {
        let c_path = CString::new(version_path).expect("version path contains NUL");
        let raw = unsafe { ffi::convoy_engine_create(c_path.as_ptr()) };
        assert!(!raw.is_null(), "convoy_engine_create failed");
        Self { raw }
    }

    pub fn register_handler(&self, name: impl Into<String>, handler: CustomOpFn) {
        let name = name.into();
        handlers::install_handler(name.clone(), handler);
        let c_name = CString::new(name).expect("handler name contains NUL");
        unsafe { ffi::convoy_engine_register_rust_handler(c_name.as_ptr()) };
    }

    pub fn validate(&self, catalog: &serde_json::Value) -> MigrateResult<()> {
        self.validate_with_warnings(catalog).map(|_| ())
    }

    pub fn validate_with_warnings(
        &self,
        catalog: &serde_json::Value,
    ) -> MigrateResult<MigrateOutcome<()>> {
        let catalog_s = serde_json::to_string(catalog).map_err(|e| e.to_string())?;
        let c_catalog = CString::new(catalog_s).expect("catalog JSON contains NUL");
        let out = unsafe { ffi::convoy_engine_validate(self.raw, c_catalog.as_ptr()) };
        unit_outcome_from_c_str(out)
    }

    pub fn migrate_atomic(
        &self,
        input: &serde_json::Value,
        catalog: &serde_json::Value,
        options: MigrateOptions,
    ) -> MigrateResult<serde_json::Value> {
        self.migrate_atomic_with_warnings(input, catalog, options)
            .map(|o| o.value)
    }

    /// Ensures document schema version is not newer than the catalog latest (C++ engine).
    pub fn schema_version_status(
        &self,
        catalog: &serde_json::Value,
        document: &serde_json::Value,
    ) -> MigrateResult<serde_json::Value> {
        let catalog_s = serde_json::to_string(catalog).map_err(|e| e.to_string())?;
        let doc_s = serde_json::to_string(document).map_err(|e| e.to_string())?;
        let c_catalog = CString::new(catalog_s).expect("catalog JSON contains NUL");
        let c_doc = CString::new(doc_s).expect("document JSON contains NUL");
        let out = unsafe {
            ffi::convoy_schema_version_status_json(self.raw, c_catalog.as_ptr(), c_doc.as_ptr())
        };
        outcome_from_c_str(out).map(|o| o.value)
    }

    pub fn migrate_atomic_with_warnings(
        &self,
        input: &serde_json::Value,
        catalog: &serde_json::Value,
        options: MigrateOptions,
    ) -> MigrateResult<MigrateOutcome<serde_json::Value>> {
        let input_s = serde_json::to_string(input).map_err(|e| e.to_string())?;
        let catalog_s = serde_json::to_string(catalog).map_err(|e| e.to_string())?;
        let c_input = CString::new(input_s).expect("input JSON contains NUL");
        let c_catalog = CString::new(catalog_s).expect("catalog JSON contains NUL");

        let (has_from, from_v) = option_i64_pair(options.from_version);
        let (has_to, to_v) = option_i64_pair(options.to_version);
        let c_from_str = options
            .from_version_string
            .as_ref()
            .map(|s| CString::new(s.as_str()).expect("from_version_string contains NUL"));
        let c_to_str = options
            .to_version_string
            .as_ref()
            .map(|s| CString::new(s.as_str()).expect("to_version_string contains NUL"));

        let out = unsafe {
            ffi::convoy_engine_migrate_atomic_str(
                self.raw,
                c_input.as_ptr(),
                c_catalog.as_ptr(),
                has_from,
                from_v as i32,
                c_from_str.as_ref().map_or(std::ptr::null(), |c| c.as_ptr()),
                has_to,
                to_v as i32,
                c_to_str.as_ref().map_or(std::ptr::null(), |c| c.as_ptr()),
            )
        };
        outcome_from_c_str(out)
    }
}

impl Default for MigrationEngine {
    fn default() -> Self {
        Self::new()
    }
}

impl Drop for MigrationEngine {
    fn drop(&mut self) {
        unsafe { ffi::convoy_engine_destroy(self.raw) };
    }
}

unsafe impl Send for MigrationEngine {}
unsafe impl Sync for MigrationEngine {}

pub fn merge_migration_steps(steps: Vec<serde_json::Value>) -> MigrateResult<serde_json::Value> {
    let steps_s =
        serde_json::to_string(&serde_json::Value::Array(steps)).map_err(|e| e.to_string())?;
    let c_steps = CString::new(steps_s).expect("steps JSON contains NUL");
    let out = unsafe { ffi::convoy_merge_migration_steps_json(c_steps.as_ptr()) };
    outcome_from_c_str(out).map(|o| o.value)
}

pub fn migrations_steps_array(catalog: &serde_json::Value) -> MigrateResult<serde_json::Value> {
    let catalog_s = serde_json::to_string(catalog).map_err(|e| e.to_string())?;
    let c_catalog = CString::new(catalog_s).expect("catalog JSON contains NUL");
    let out = unsafe { ffi::convoy_migrations_steps_array_json(c_catalog.as_ptr()) };
    outcome_from_c_str(out).map(|o| o.value)
}

fn option_i64_pair(v: Option<i64>) -> (i32, i64) {
    match v {
        Some(n) => (1, n),
        None => (0, 0),
    }
}

fn unit_outcome_from_c_str(ptr: *mut c_char) -> MigrateResult<MigrateOutcome<()>> {
    if ptr.is_null() {
        return Err("FFI returned null".to_string());
    }
    let s = unsafe {
        let c_str = CStr::from_ptr(ptr);
        let owned = c_str.to_string_lossy().into_owned();
        ffi::convoy_free_string(ptr);
        owned
    };
    let env: Envelope = parse_envelope(&s)?;
    match env {
        Envelope::Ok { warnings, .. } | Envelope::Warn { warnings, .. } => Ok(MigrateOutcome {
            value: (),
            warnings,
        }),
        Envelope::Error { message } => Err(message),
    }
}

fn outcome_from_c_str<T: serde::de::DeserializeOwned>(
    ptr: *mut c_char,
) -> MigrateResult<MigrateOutcome<T>> {
    if ptr.is_null() {
        return Err("FFI returned null".to_string());
    }
    let s = unsafe {
        let c_str = CStr::from_ptr(ptr);
        let owned = c_str.to_string_lossy().into_owned();
        ffi::convoy_free_string(ptr);
        owned
    };
    let env: Envelope = parse_envelope(&s)?;
    match env {
        Envelope::Ok { value, warnings } => {
            let raw = value.ok_or_else(|| "missing value in ok envelope".to_string())?;
            let value: T = serde_json::from_value(raw).map_err(|e| e.to_string())?;
            Ok(MigrateOutcome { value, warnings })
        }
        Envelope::Warn { value, warnings } => {
            let raw = value.ok_or_else(|| "missing value in warn envelope".to_string())?;
            let value: T = serde_json::from_value(raw).map_err(|e| e.to_string())?;
            Ok(MigrateOutcome { value, warnings })
        }
        Envelope::Error { message } => Err(message),
    }
}

/// Called from C++ when a custom op runs (see `convoy_ffi.cpp`).
#[allow(clippy::not_unsafe_ptr_arg_deref)]
#[no_mangle]
pub extern "C" fn convoy_invoke_rust_handler(
    handler_name: *const c_char,
    doc_json: *const c_char,
    op_json: *const c_char,
) -> ffi::ConvoyCustomResult {
    let mut result = ffi::ConvoyCustomResult {
        status: ffi::CONVOY_STATUS_ERROR,
        doc_json: ptr::null_mut(),
        message: ptr::null_mut(),
    };

    if handler_name.is_null() || doc_json.is_null() || op_json.is_null() {
        result.message = ffi::strdup("null argument to rust handler");
        return result;
    }

    let (name, doc_s, op_s) = unsafe {
        (
            CStr::from_ptr(handler_name),
            CStr::from_ptr(doc_json),
            CStr::from_ptr(op_json),
        )
    };

    let name = match name.to_str() {
        Ok(s) => s,
        Err(_) => {
            result.message = ffi::strdup("invalid handler name encoding");
            return result;
        }
    };

    let mut doc: serde_json::Value = match serde_json::from_str(doc_s.to_string_lossy().as_ref()) {
        Ok(v) => v,
        Err(e) => {
            result.message = ffi::strdup(&format!("invalid document JSON: {e}"));
            return result;
        }
    };
    let op: serde_json::Value = match serde_json::from_str(op_s.to_string_lossy().as_ref()) {
        Ok(v) => v,
        Err(e) => {
            result.message = ffi::strdup(&format!("invalid op JSON: {e}"));
            return result;
        }
    };

    let handler_outcome = handlers::dispatch(name, &mut doc, &op);
    match handler_outcome {
        Ok(warnings) => {
            let dumped = match serde_json::to_string(&doc) {
                Ok(s) => s,
                Err(e) => {
                    result.status = ffi::CONVOY_STATUS_ERROR;
                    result.message = ffi::strdup(&format!("failed to serialize document: {e}"));
                    return result;
                }
            };
            result.doc_json = ffi::strdup(&dumped);
            result.status = if warnings.is_empty() {
                ffi::CONVOY_STATUS_OK
            } else {
                ffi::CONVOY_STATUS_WARN
            };
            if !warnings.is_empty() {
                result.message = ffi::strdup(&warnings.join("; "));
            }
        }
        Err(msg) => {
            result.status = ffi::CONVOY_STATUS_ERROR;
            result.message = ffi::strdup(&msg);
        }
    }
    result
}
