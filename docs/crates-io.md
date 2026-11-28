# crates.io

Rust crate lives at `rust/convoy/` (FFI wrapper over `convoy.hpp`).

## Local development

```bash
cd rust/convoy
CXX=g++-13 cargo test
CXX=g++-13 cargo clippy --all-targets -- -D warnings
cargo fmt --check
```

## Publishing checklist

1. Bump version in `Cargo.toml` with any format-breaking schema change.
2. Run full conformance (`cargo test`) and C++ ctest on the same commit.
3. Resolve vendoring of `include/` and `third_party/` for the crate tarball.
4. `cargo publish` from `rust/convoy` (after `cargo package` smoke check).

Conformance fixtures remain the cross-language contract; Rust calls the same C++ engine as the headers.