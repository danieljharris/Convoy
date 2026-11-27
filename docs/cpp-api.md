# C++ API

Include `<json_migrate/json_migrate.hpp>` and link `json-migrate::json-migrate` (header-only).

## `MigrationEngine`

```cpp
json_migrate::MigrationEngine engine; // default version path "/version"
engine.registerHandler("my_handler", [](Json& doc, const Json& op) -> json_migrate::MigrateResult<void> { ... });

auto check = engine.validate(migrations);              // Result<void>
auto out = engine.migrateAtomic(input, migrations, 0, 1); // Result<Json>
```

Construct with a custom version pointer: `MigrationEngine("/meta/schemaVersion")`.

## Validation

- `validate_migrations(migrations)` — chain structure + handlers
- `validate_migration(migration)` — per-step ops + derive_enum warnings
- `validate_derive_enum_op(op, &warnings)` — duplicate `when` errors, shadow warnings

## Free functions

Legacy helpers remain for compatibility:

- `migrate_chain` / `migrate_chain_atomic` — default `MigrationEngine`
- `plan_chain`, `load_migrations`, `apply_migration_ops`, `apply_op`
- `registerHandler` / `register_custom_op` — global handler registry

## Errors

Migration failures use `MigrateResult<T>` (`result`-style). Chain planning and validation use `Result<T>` from `cpp-result`.