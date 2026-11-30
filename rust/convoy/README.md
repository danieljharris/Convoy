# convoy (Rust crate)

Thin Rust bindings over the header-only C++ engine in [`include/convoy.hpp`](../../include/convoy.hpp). The migration logic is **not** reimplemented in Rust; `build.rs` compiles `cpp/convoy_ffi.cpp` via the [`cc`](https://crates.io/crates/cc) crate and exchanges JSON as strings at the FFI boundary.

## Requirements

- **C++23 compiler** (GCC 13+, Clang 18+, or equivalent) for the Cargo **target** (`CXX` or `CXX_<target>`; see [../../docs/rust-cross-compile.md](../../docs/rust-cross-compile.md))
- Git dependency must use the monorepo path: `path = "rust/convoy"` so `../../include` and `third_party/` resolve

For loading persisted JSON configs (migrate → deserialize → validate), see [`docs/rust-config-loader.md`](../../docs/rust-config-loader.md).

## Why `cc` instead of `cxx`

`cxx` excels at typed Rust↔C++ interop for stable C++ APIs, but Convoy’s engine is a large header-only template surface (`MigrationEngine`, `nlohmann::json`, `result::Result`). A small **C ABI shim** plus JSON strings keeps one compilation unit, avoids generating bridges for every method, and gives a direct path for **Rust function pointers** as custom op handlers.