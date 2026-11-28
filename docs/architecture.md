# Architecture

Convoy separates **format** (JSON migration objects + schema), **runtime** (C++ header + Rust FFI crate), and **conformance** (shared fixtures under `conformance/cases/`).

## Components

| Layer | Responsibility |
|-------|----------------|
| `schema/migration.schema.json` | Documents required migration shape and op variants |
| `include/convoy.hpp` | Single header-only C++ API (canonical engine) |
| `rust/convoy/` | Rust bindings: JSON-in/string-out FFI to the same C++ engine |
| `conformance/cases/` | Executable contract between C++ and Rust |

## Execution flow

1. **Validate** the migration array (structure, version gaps, cycles, unreachable steps, registered custom handlers).
2. **Plan** single-step hops from `fromVersion` to `toVersion`.
3. For each migration: apply `ops` in order, then set document version at `/version` (or configured path) to `toVersion`.

Atomic APIs clone input first; failures leave the caller's original JSON unchanged.

## Version pointer

Schema version is not an op. `MigrationEngine` writes the pointer after each successful step so migrations stay declarative and identical across languages. Rust achieves parity by calling the C++ engine, not reimplementing ops.