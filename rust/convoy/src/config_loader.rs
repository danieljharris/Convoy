//! Typed config loading: parse JSON → migrate (C++ engine) → deserialize → validate.

use crate::{migrate_err, MigrateOptions, MigrateResult, MigrationEngine};
use serde::de::DeserializeOwned;
use serde_json::Value;
use std::fs::{self, File, OpenOptions};
use std::io::{self, Write};
use std::path::{Path, PathBuf};

/// Default JSON Pointer for the persisted **schema/catalog** version field.
pub const DEFAULT_SCHEMA_VERSION_POINTER: &str = "/schemaVersion";

/// Application-supplied migration catalog (array or single step).
#[derive(Debug, Clone)]
pub struct MigrationCatalog {
    inner: Value,
}

impl MigrationCatalog {
    pub fn from_value(inner: Value) -> Self {
        Self { inner }
    }

    pub fn from_json_str(text: &str) -> MigrateResult<Self> {
        let inner: Value =
            serde_json::from_str(text).map_err(|e| format!("invalid catalog JSON: {e}"))?;
        Ok(Self { inner })
    }

    pub fn from_path(path: &Path) -> MigrateResult<Self> {
        let text = fs::read_to_string(path)
            .map_err(|e| format!("failed to read catalog {}: {e}", path.display()))?;
        Self::from_json_str(&text)
    }

    pub fn from_include_str(text: &'static str) -> MigrateResult<Self> {
        Self::from_json_str(text)
    }

    pub fn as_value(&self) -> &Value {
        &self.inner
    }
}

/// After a successful startup load, atomically replace this file with migrated JSON.
#[derive(Debug, Clone)]
pub struct PersistOnSuccess {
    pub path: PathBuf,
}

/// Migration options and optional persistence (startup file replace).
#[derive(Debug, Clone, Default)]
pub struct LoadOptions {
    pub migrate: MigrateOptions,
    pub persist_on_success: Option<PersistOnSuccess>,
}

/// Application validation hook after deserialize.
pub trait ValidateConfig {
    fn validate_config(&self) -> MigrateResult<()>;
}

/// Loader: validate catalog once, then load documents through the C++ engine.
pub struct ConfigLoader {
    engine: MigrationEngine,
    catalog: Value,
}

impl ConfigLoader {
    pub fn new(catalog: MigrationCatalog) -> MigrateResult<Self> {
        Self::with_schema_version_path(catalog, DEFAULT_SCHEMA_VERSION_POINTER)
    }

    pub fn with_schema_version_path(
        catalog: MigrationCatalog,
        schema_version_path: &str,
    ) -> MigrateResult<Self> {
        let engine = MigrationEngine::with_version_path(schema_version_path);
        let inner = catalog.inner;
        engine.validate(&inner)?;
        Ok(Self {
            engine,
            catalog: inner,
        })
    }

    pub fn engine(&self) -> &MigrationEngine {
        &self.engine
    }

    pub fn catalog(&self) -> &Value {
        &self.catalog
    }

    pub fn load_from_str<T, V>(
        &self,
        raw: &str,
        validate: V,
        options: &LoadOptions,
    ) -> MigrateResult<T>
    where
        T: DeserializeOwned,
        V: FnOnce(&T) -> MigrateResult<()>,
    {
        let value: Value = serde_json::from_str(raw)
            .map_err(|e| migrate_err(format!("malformed config JSON: {e}")))?;
        self.load_from_value(value, validate, options)
    }

    pub fn load_from_bytes<T, V>(
        &self,
        bytes: &[u8],
        validate: V,
        options: &LoadOptions,
    ) -> MigrateResult<T>
    where
        T: DeserializeOwned,
        V: FnOnce(&T) -> MigrateResult<()>,
    {
        let raw = std::str::from_utf8(bytes)
            .map_err(|e| migrate_err(format!("config bytes are not valid UTF-8: {e}")))?;
        self.load_from_str(raw, validate, options)
    }

    /// Missing file → `defaults` with no migration. Existing file → full pipeline; failures leave the file unchanged.
    pub fn load_from_path_or_default<T, V>(
        &self,
        path: &Path,
        defaults: T,
        validate: V,
        options: &LoadOptions,
    ) -> MigrateResult<T>
    where
        T: DeserializeOwned,
        V: FnOnce(&T) -> MigrateResult<()>,
    {
        if !path.exists() {
            return Ok(defaults);
        }
        let bytes =
            fs::read(path).map_err(|e| migrate_err(format!("read {}: {e}", path.display())))?;
        if let Some(persist) = &options.persist_on_success {
            if persist.path != path {
                return Err(migrate_err(
                    "persist_on_success.path must match the load path for startup persistence",
                ));
            }
        }
        self.load_from_bytes(&bytes, validate, options)
    }

    pub fn load_from_value<T, V>(
        &self,
        document: Value,
        validate: V,
        options: &LoadOptions,
    ) -> MigrateResult<T>
    where
        T: DeserializeOwned,
        V: FnOnce(&T) -> MigrateResult<()>,
    {
        self.engine
            .schema_version_status(&self.catalog, &document)?;
        let migrated =
            self.engine
                .migrate_atomic(&document, &self.catalog, options.migrate.clone())?;
        let typed: T = serde_json::from_value(migrated.clone()).map_err(|e| {
            migrate_err(format!(
                "config does not match expected type after migration: {e}"
            ))
        })?;
        validate(&typed)?;
        if let Some(persist) = &options.persist_on_success {
            atomic_write_json(&persist.path, &migrated)
                .map_err(|e| migrate_err(format!("persist config: {e}")))?;
        }
        Ok(typed)
    }
}

/// Temp file in the same directory, `fsync`, then `rename` (original preserved until success).
pub fn atomic_write_json(path: &Path, value: &Value) -> io::Result<()> {
    let dir = path.parent().ok_or_else(|| {
        io::Error::new(
            io::ErrorKind::InvalidInput,
            "persist path must include a parent directory",
        )
    })?;
    fs::create_dir_all(dir)?;
    let file_name = path
        .file_name()
        .and_then(|s| s.to_str())
        .ok_or_else(|| io::Error::new(io::ErrorKind::InvalidInput, "invalid file name"))?;
    let tmp_path = dir.join(format!(".convoy-{file_name}.tmp"));

    let bytes = serde_json::to_vec_pretty(value)
        .map_err(|e| io::Error::new(io::ErrorKind::Other, format!("serialize config JSON: {e}")))?;

    {
        let mut file = File::create(&tmp_path)?;
        file.write_all(&bytes)?;
        file.sync_all()?;
    }

    fs::rename(&tmp_path, path)?;

    if let Ok(dir_file) = OpenOptions::new().read(true).open(dir) {
        let _ = dir_file.sync_all();
    }

    Ok(())
}
