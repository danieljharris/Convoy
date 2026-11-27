# Extension strategy

## Custom operations

Register handlers in process before running migrations that reference them:

- C++: `engine.registerHandler("name", lambda)`
- Rust: `engine.register_handler("name", fn)`

Migration JSON uses `"op": "custom", "handler": "name"`. Validation fails if the handler is missing.

## New built-in ops

1. Add schema branch under `$defs/op` in `schema/migration.schema.json`.
2. Implement in C++ `apply.hpp` and Rust `apply.rs`.
3. Add conformance case(s) and update `docs/format.md`.
4. Keep C++ and Rust behavior aligned via shared fixtures.

## `derive_enum` precedence

Precedence is **array order only** (first match wins). Do not add alternate precedence fields without a schema revision and new conformance cases.

## Format evolution

Breaking changes to required fields or op shapes should bump the schema `$id` or a documented format revision and add conformance cases before release.