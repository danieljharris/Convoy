# Validation strategy

Validation runs **before** migration execution in `MigrationEngine::migrate` / `migrate_atomic`.

## Chain structure

| Check | Error |
|-------|-------|
| `toVersion != fromVersion + 1` | version gap |
| Duplicate `fromVersion` | cycle |
| Migration not on main path from minimum `fromVersion` | unreachable migration |
| `custom` op with unknown `handler` | missing handler |

Conformance fixtures `validate_*.json` exercise these with `"validate_only": true`.

## Per-migration ops

- Required fields per op kind (schema + runtime)
- `derive_enum`: duplicate identical `when` objects are **errors**
- `derive_enum`: strict-subset shadowing between earlier and later `when` objects emits **warnings** (`validate_migrations_with_warnings`)

## Atomic failure

If any op fails after validation, the working document is discarded and atomic callers see the original input unchanged.

## Schema validation

`scripts/validate-migrations-schema.sh` validates example migrations and each migration embedded in conformance cases via AJV (requires `jq` and Node for `npx ajv-cli`).