# Rust API

The `convoy` crate is a **thin FFI wrapper** around `include/convoy.hpp` (not a second implementation). `build.rs` compiles `rust/convoy/cpp/convoy_ffi.cpp` and exchanges JSON as UTF-8 strings.

**Requirements:** GCC 13+ or Clang 18+ for the Cargo **target** (set `CXX` or `CXX_<target>`; see [rust-cross-compile.md](rust-cross-compile.md)). The monorepo git dependency must use `path = "rust/convoy"`.

```rust
use convoy::{MigrateOptions, MigrationEngine, MigrateResult};

let engine = MigrationEngine::new();
engine.register_handler(
    "my_handler",
    Box::new(|doc, op| -> MigrateResult<()> {
        // mutate doc (serde_json::Value) using op
        Ok(())
    }),
);
let output = engine.migrate_atomic(&input, &catalog, MigrateOptions::default())?;
```

- `MigrationEngine::with_version_path("/meta/schemaVersion")` — **schema** version pointer forwarded to C++; default `"/version"`. Use when `/version` is reserved for app/package version.
- Prefer `migrate_atomic` so the input `serde_json::Value` is unchanged if a step fails (in-memory only; not atomic persistence).
- `MigrateOptions` — optional `from_version` / `to_version` (integers) or `from_version_string` / `to_version_string` (semver); default detects document version and latest catalog step.
- `MigrateResult<T>` — `Result<T, String>` for errors.
- `migrate_atomic_with_warnings` / `validate_with_warnings` — return `MigrateOutcome<T>` with `warnings: Vec<String>` from C++ `Result` warn paths.

Custom handlers are Rust closures stored in a process-local registry; C++ `custom` ops call back into Rust via `convoy_invoke_rust_handler`.

## Typed config loading

[`ConfigLoader`](rust-config-loader.md) — migrate → deserialize → validate, with default schema pointer `/schemaVersion`, optional atomic file persist, and upload/startup entry points (`load_from_bytes`, `load_from_path_or_default`).