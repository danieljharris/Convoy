# Rust API

Crate: `json-migrate` (`rust/json-migrate`).

## `MigrationEngine`

```rust
use json_migrate::MigrationEngine;

let engine = MigrationEngine::new();
engine.register_handler("my_handler", my_fn);
engine.validate(&migrations)?;
let output = engine.migrate_atomic(&input, &migrations, 0, 1)?;
```

`MigrationEngine::with_version_path("/meta/schemaVersion")` overrides the default `/version` pointer.

## Types

- `MigrationDefinition` — engine configuration (version path)
- `MigrationRegistry` — helper around the handler map
- `MigrateResult<T>` / `MigrateError` — migration-time errors

## Modules

| Module | Role |
|--------|------|
| `engine` | Orchestration, version bump |
| `validate` | Chain + op validation |
| `apply` | Op dispatch |
| `chain` | Planning |
| `custom` | Handler registry |
| `derive_enum` | Decision table op |
| `pointer` | RFC6901 |

Public re-exports are listed in `lib.rs`.