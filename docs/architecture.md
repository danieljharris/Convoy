# Architecture

Convoy separates **format** (JSON migrations + schema), **runtime** (C++ headers + Rust crate), and **conformance** (shared fixtures).

## Data flow

```mermaid
flowchart LR
  Chain[Migration chain JSON] --> Plan[plan_chain]
  Plan --> Steps[Ordered migrations]
  Steps --> Apply[apply_migration_doc]
  Apply --> Ops[apply_op per op]
  Ops --> Doc[Mutated document]
```

- **plan_chain** selects migrations from `from_version` to `to_version` with single-version hops only (no downgrade).
- **apply_migration_doc** runs migration `ops` in array order.
- **migrate_chain_atomic** clones input for callers who keep the original document immutable on failure.

## `derive_enum` semantics

Mapping is a JSON array of `{ "when", "value" }` objects. Both C++ (`nlohmann::json`) and Rust (`serde_json`) iterate the array in **serialized order** without sorting. Precedence is **first match wins** (top to bottom). This matches RFC 8259’s ordered array model.

## Languages

| Component | C++ | Rust |
|-----------|-----|------|
| Pointers | `pointer.hpp` | `pointer.rs` |
| Ops | `apply.hpp` | `apply.rs` |
| `derive_enum` | `derive_enum.hpp` | `derive_enum.rs` |
| Validation | `validate.hpp` | `validate.rs` |
| Custom ops | Registry in `custom_ops.hpp` | `custom.rs` |

Both implementations share semantics enforced by `conformance/cases/*.json`.

## Error model

C++ uses vendored **cpp-result** (`Result<T, MigrateError>`). Rust uses `MigrateResult<T>` with optional `op` and `pointer` context. Validation errors use plain messages; apply errors attach context for debugging.

## Extension points

- **custom** ops: host registers handlers by name.
- Schema and docs in `docs/extensions.md` describe format evolution.