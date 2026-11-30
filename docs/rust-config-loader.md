# Rust typed config loader

The `convoy` crate provides [`ConfigLoader`](https://github.com/danieljharris/Convoy/blob/main/rust/convoy/src/config_loader.rs) for a common pattern: **load persisted JSON → migrate through the C++ engine → deserialize to a Rust type → application validation**.

This is generic framework support — supply your own `MigrationCatalog`, migrations, and `ValidateConfig` logic. No product-specific types live in Convoy.

## Schema vs product version

- **Schema version** — JSON Pointer configured on the loader (default **`/schemaVersion`**). `MigrationEngine` reads and bumps this field during migration.
- **Product `version`** (or any other field) — untouched unless your migration ops change it.

## Pipeline

1. Parse UTF-8 JSON into `serde_json::Value` (or start from `load_from_path_or_default`).
2. **`schema_version_status`** (C++): reject documents **newer** than the catalog supports.
3. **`migrate_atomic`** (C++): apply the catalog; caller's in-memory JSON is unchanged on failure.
4. **`serde::DeserializeOwned`** into your type.
5. Your validation hook (`Fn(&T) -> Result<(), String>` or [`ValidateConfig`](rust-api.md)).
6. Optional **`persist_on_success`**: write migrated JSON via temp file + `fsync` + `rename` in the same directory (startup load only).

**Missing file** (`load_from_path_or_default`): returns caller **defaults** with no migration. Malformed JSON, broken catalog, newer schema, failed migration, or validation errors return explicit `Err` — no silent downgrade.

## Catalog sources

```rust
use convoy::MigrationCatalog;

MigrationCatalog::from_include_str(include_str!("../migrations/app-chain.json"))?;
MigrationCatalog::from_path(path)?;
MigrationCatalog::from_value(json_array);
```

`ConfigLoader::new` runs `engine.validate(catalog)` once at construction.

## Example (startup file)

```rust
use convoy::{ConfigLoader, LoadOptions, MigrationCatalog, PersistOnSuccess};
use std::path::Path;

let loader = ConfigLoader::new(MigrationCatalog::from_include_str(CATALOG)?)?;
let mut options = LoadOptions::default();
options.persist_on_success = Some(PersistOnSuccess {
    path: Path::new("/var/lib/myapp/config.json").to_path_buf(),
});
let cfg: MyConfig = loader.load_from_path_or_default(
    &options.persist_on_success.as_ref().unwrap().path,
    MyConfig::default(),
    |c| c.validate_config(),
    &options,
)?;
```

## Simulated upload (bytes)

Use `load_from_bytes` or `load_from_str` with **`persist_on_success: None`** so an upload handler can validate and migrate without touching on-disk startup state.

## C++ support

`convoy_schema_version_status_json` in the FFI layer compares the document schema version (engine `version_path`) to the catalog latest via `read_document_version` / `chain_latest_version` in `convoy.hpp`.

## Persistence semantics

In-memory atomicity comes from `migrate_atomic`. Disk persistence is **opt-in** and only runs after a successful migrate + deserialize + validate. A failure before `rename` leaves the original file unchanged.

See also [rust-api.md](rust-api.md), [format.md](format.md), and [validation-strategy.md](validation-strategy.md).