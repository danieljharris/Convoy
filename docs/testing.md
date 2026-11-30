# Testing

## C++ (CTest)

```bash
cmake -S . -B build-gcc -DCMAKE_CXX_COMPILER=g++-13
cmake --build build-gcc
ctest --test-dir build-gcc --output-on-failure
```

Targets:

- `test_unit` — engine, TRY macros, derive_enum validation warnings
- `test_conformance` — all `conformance/cases/*.json`
- Schema test — runs `scripts/validate-migrations-schema.sh`
- `install_smoke` — installed package consumer

Repeat with `clang++-18` for libc++ coverage where CI configures libstdc++ 13 headers.

## Rust

```bash
cd rust/convoy
CXX=g++-13 cargo test
CXX=g++-13 cargo clippy --all-targets -- -D warnings
```

Requires GCC 13+ (or Clang 18+) so `build.rs` can compile `convoy.hpp` and vendored `cpp-result` (C++23).

Cross-target compile/link (no test execution on the host): see [rust-cross-compile.md](rust-cross-compile.md).

- Integration: `tests/conformance.rs`, `tests/config_loader.rs` (same `conformance/cases/` as C++ where applicable)
- `tests/schema_validation.rs` shells out to `scripts/validate-migrations-schema.sh`

## Conformance fixtures

Each case includes `migrations` (array). Optional fields:

- `expect_error` — migration or validation must fail
- `validate_only` — only `engine.validate(migrations)` is run

18 task and validation cases. C++ and Rust both exercise the same JSON contract; Rust drives the shared C++ engine via FFI.