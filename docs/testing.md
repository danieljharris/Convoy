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
cd rust/json-migrate
cargo test
```

- Unit tests in `src/engine.rs`
- Integration: `tests/conformance.rs`, `tests/schema_validation.rs`

## Conformance fixtures

Each case includes `migrations` (array). Optional fields:

- `expect_error` — migration or validation must fail
- `validate_only` — only `engine.validate(migrations)` is run

15 cases as of the camelCase format (including four validation-only cases).