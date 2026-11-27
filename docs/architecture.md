# Architecture

Convoy separates **format** (JSON migration objects + schema), **runtime** (C++ headers and Rust crate), and **conformance** (shared fixtures under `conformance/cases/`).

## Components

| Layer | Responsibility |
|-------|----------------|
| `schema/migration.schema.json` | Documents required migration shape and op variants |
| `include/json_migrate/` | Header-only C++ engine, validators, RFC6901 pointer ops |
| `rust/json-migrate/` | Mirror semantics in Rust |
| `conformance/cases/` | Executable contract between implementations |

## Execution flow

1. **Validate** the migration array (structure, version gaps, cycles, unreachable steps, registered custom handlers).
2. **Plan** single-step hops from `fromVersion` to `toVersion`.
3. For each migration: apply `ops` in order, then set document version at `/version` (or configured path) to `toVersion`.

Atomic APIs clone input first; failures leave the caller's original JSON unchanged.

## Version pointer

Schema version is not an op. `MigrationEngine` writes the pointer after each successful step so migrations stay declarative and identical across languages.