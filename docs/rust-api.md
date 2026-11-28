# Rust API

```rust
use json_migrate::{MigrateOptions, MigrationEngine};

let engine = MigrationEngine::new();
engine.register_handler("my_handler", my_handler);
let output = engine.migrate_atomic(&input, &catalog, MigrateOptions::default())?;
```

`MigrationEngine::with_version_path("/meta/schemaVersion")` overrides the default `/version` pointer. `MigrateOptions::default()` auto-detects the document version and targets the latest catalog step; set `from_version` or `to_version` to override.

- `MigrateResult<T>` — alias for `Result<T, String>` (message-only errors, aligned with C++ `StatusIssue` text).
- Validation warnings are returned separately via `validate_migrations_with_warnings` as `Vec<String>`; `set_if_absent` no-ops stay `Ok(())` because Rust has no built-in tri-state `Result`.