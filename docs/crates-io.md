# crates.io

Rust crate lives at `rust/json-migrate/`.

## Local development

```bash
cd rust/json-migrate
cargo test
cargo clippy --all-targets -- -D warnings
cargo fmt --check
```

## Publishing checklist

1. Bump version in `Cargo.toml` with any format-breaking schema change.
2. Run full conformance (`cargo test`) and C++ ctest on the same commit.
3. `cargo publish` from `rust/json-migrate` (after `cargo package` smoke check).

The crate exposes `MigrationEngine`, validators, and pointer helpers aligned with the C++ headers; conformance fixtures are the cross-language contract.