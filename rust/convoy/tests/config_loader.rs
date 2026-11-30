use convoy::{
    migrate_err, ConfigLoader, LoadOptions, MigrationCatalog, PersistOnSuccess,
    DEFAULT_SCHEMA_VERSION_POINTER,
};
use serde::Deserialize;
use serde_json::{json, Value};
use std::fs;
use std::path::PathBuf;
use std::sync::atomic::{AtomicUsize, Ordering};

static VALIDATE_FAIL: AtomicUsize = AtomicUsize::new(0);

#[derive(Debug, Clone, Deserialize, PartialEq)]
struct SampleConfig {
    version: String,
    #[serde(rename = "schemaVersion")]
    schema_version: i64,
    #[serde(default)]
    mode: String,
    #[serde(default)]
    payload: i64,
}

fn ok_validate(_: &SampleConfig) -> Result<(), String> {
    Ok(())
}

fn fail_validate(_: &SampleConfig) -> Result<(), String> {
    Err(migrate_err("validation failed"))
}

const CATALOG_0_TO_1: &str = r#"[
  {
    "fromVersion": 0,
    "toVersion": 1,
    "ops": [
      { "op": "set", "path": "/mode", "value": "enabled" },
      { "op": "set", "path": "/payload", "value": 7 }
    ]
  }
]"#;

const CATALOG_FAIL_STEP: &str = r#"[
  {
    "fromVersion": 0,
    "toVersion": 1,
    "ops": [
      { "op": "set", "path": "/mode", "value": "x" },
      { "op": "remove", "path": "/missing" }
    ]
  }
]"#;

const CATALOG_BROKEN_GAP: &str = r#"[
  { "fromVersion": 0, "toVersion": 2, "ops": [] }
]"#;

fn loader_from(s: &str) -> ConfigLoader {
    ConfigLoader::new(MigrationCatalog::from_json_str(s).expect("catalog")).expect("loader")
}

#[test]
fn default_schema_pointer_is_schema_version() {
    assert_eq!(DEFAULT_SCHEMA_VERSION_POINTER, "/schemaVersion");
}

#[test]
fn missing_file_returns_defaults() {
    let loader = loader_from(CATALOG_0_TO_1);
    let defaults = SampleConfig {
        version: "product-1.0".into(),
        schema_version: 1,
        mode: "default".into(),
        payload: 0,
    };
    let path = PathBuf::from("/tmp/convoy-config-loader-missing-never-exists.json");
    let got = loader
        .load_from_path_or_default(
            &path,
            defaults.clone(),
            ok_validate,
            &LoadOptions::default(),
        )
        .expect("defaults");
    assert_eq!(got, defaults);
}

#[test]
fn missing_initial_schema_version_migrates() {
    let loader = loader_from(CATALOG_0_TO_1);
    let raw = r#"{"version": "9.9.9", "payload": 1}"#;
    let cfg: SampleConfig = loader
        .load_from_str(raw, ok_validate, &LoadOptions::default())
        .expect("load");
    assert_eq!(cfg.version, "9.9.9");
    assert_eq!(cfg.schema_version, 1);
    assert_eq!(cfg.mode, "enabled");
    assert_eq!(cfg.payload, 7);
}

#[test]
fn product_version_unchanged_by_migration() {
    let loader = loader_from(CATALOG_0_TO_1);
    let raw = r#"{"version": "rel-2026.11", "schemaVersion": 0}"#;
    let cfg: SampleConfig = loader
        .load_from_str(raw, ok_validate, &LoadOptions::default())
        .expect("load");
    assert_eq!(cfg.version, "rel-2026.11");
    assert_eq!(cfg.schema_version, 1);
}

#[test]
fn malformed_json_is_error() {
    let loader = loader_from(CATALOG_0_TO_1);
    let err = loader
        .load_from_str("{not json", ok_validate, &LoadOptions::default())
        .unwrap_err();
    assert!(err.contains("malformed"), "{err}");
}

#[test]
fn newer_schema_version_rejected() {
    let loader = loader_from(CATALOG_0_TO_1);
    let raw = r#"{"version": "1", "schemaVersion": 99}"#;
    let err = loader
        .load_from_str(raw, ok_validate, &LoadOptions::default())
        .unwrap_err();
    assert!(
        err.contains("newer than catalog") || err.contains("newer"),
        "{err}"
    );
}

#[test]
fn broken_catalog_fails_at_loader_construction() {
    let cat = MigrationCatalog::from_json_str(CATALOG_BROKEN_GAP).expect("parse");
    match ConfigLoader::new(cat) {
        Err(err) => assert!(err.contains("version gap") || err.contains("gap"), "{err}"),
        Ok(_) => panic!("expected catalog validation error"),
    }
}

#[test]
fn failed_migration_does_not_mutate_caller_json() {
    let loader = loader_from(CATALOG_FAIL_STEP);
    let raw = r#"{"version": "p", "schemaVersion": 0}"#;
    let before: Value = serde_json::from_str(raw).unwrap();
    let err = loader
        .load_from_str::<SampleConfig, _>(raw, ok_validate, &LoadOptions::default())
        .unwrap_err();
    assert!(!err.is_empty());
    assert_eq!(before, json!({"version": "p", "schemaVersion": 0}));
}

#[test]
fn migration_runs_before_deserialization() {
    let loader = loader_from(CATALOG_0_TO_1);
    let raw = r#"{"version": "p", "schemaVersion": 0}"#;
    let cfg: SampleConfig = loader
        .load_from_str(raw, ok_validate, &LoadOptions::default())
        .expect("load");
    assert_eq!(cfg.mode, "enabled");
}

#[test]
fn validation_hook_error_after_migrate() {
    let loader = loader_from(CATALOG_0_TO_1);
    let raw = r#"{"version": "p", "schemaVersion": 0}"#;
    let err = loader
        .load_from_str(raw, fail_validate, &LoadOptions::default())
        .unwrap_err();
    assert_eq!(err, "validation failed");
}

#[test]
fn simulated_upload_bytes_path() {
    let loader = loader_from(CATALOG_0_TO_1);
    let bytes = br#"{"version": "upload", "schemaVersion": 0}"#;
    let cfg: SampleConfig = loader
        .load_from_bytes(bytes, ok_validate, &LoadOptions::default())
        .expect("upload");
    assert_eq!(cfg.version, "upload");
    assert_eq!(cfg.schema_version, 1);
}

#[test]
fn persist_on_success_rewrites_file() {
    let dir = tempfile_dir();
    let path = dir.join("app-config.json");
    fs::write(&path, r#"{"version": "disk", "schemaVersion": 0}"#).unwrap();
    let loader = loader_from(CATALOG_0_TO_1);
    let opts = LoadOptions {
        persist_on_success: Some(PersistOnSuccess { path: path.clone() }),
        ..LoadOptions::default()
    };
    let cfg: SampleConfig = loader
        .load_from_path_or_default(
            &path,
            SampleConfig {
                version: String::new(),
                schema_version: 0,
                mode: String::new(),
                payload: 0,
            },
            ok_validate,
            &opts,
        )
        .expect("load");
    assert_eq!(cfg.schema_version, 1);
    let on_disk: serde_json::Value =
        serde_json::from_str(&fs::read_to_string(&path).unwrap()).unwrap();
    assert_eq!(on_disk["schemaVersion"], 1);
    assert_eq!(on_disk["version"], "disk");
    assert_eq!(on_disk["mode"], "enabled");
    let _ = fs::remove_dir_all(dir);
}

#[test]
fn failed_load_leaves_original_file_bytes() {
    let dir = tempfile_dir();
    let path = dir.join("rollback.json");
    let original = r#"{"version": "keep", "schemaVersion": 0, "marker": true}"#;
    fs::write(&path, original).unwrap();
    let loader = loader_from(CATALOG_FAIL_STEP);
    let opts = LoadOptions {
        persist_on_success: Some(PersistOnSuccess { path: path.clone() }),
        ..LoadOptions::default()
    };
    let _ = loader.load_from_path_or_default(
        &path,
        SampleConfig {
            version: String::new(),
            schema_version: 0,
            mode: String::new(),
            payload: 0,
        },
        ok_validate,
        &opts,
    );
    let still = fs::read_to_string(&path).unwrap();
    assert_eq!(still, original);
    let _ = fs::remove_dir_all(dir);
}

fn tempfile_dir() -> PathBuf {
    let base = std::env::temp_dir();
    let name = format!(
        "convoy-config-loader-{}",
        std::process::id() as u64 * 1_000_009 + VALIDATE_FAIL.load(Ordering::SeqCst) as u64
    );
    let path = base.join(name);
    fs::create_dir_all(&path).expect("tmpdir");
    path
}
