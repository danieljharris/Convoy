# Convoy (json-migrate)

Header-only **C++20** and **Rust** libraries for versioned JSON document migrations using a shared JSON migration format (RFC6901 pointers, incremental version chains, validation, atomic failure).

## Layout

| Path | Purpose |
|------|---------|
| `include/json_migrate/` | C++ public headers |
| `rust/json-migrate/` | Rust crate |
| `schema/migration.schema.json` | JSON Schema for migrations |
| `conformance/cases/` | Cross-language conformance fixtures |
| `docs/format.md` | Format reference |
| `third_party/cpp-result/` | Vendored `cpp-result` (slim; `TRY` / `TRY_ASSIGN` / `TRY_STMT`) |
| `third_party/nlohmann/` | Vendored `nlohmann/json` single header |

## v0 → v1 example (C++)

```cpp
#include <json_migrate/json_migrate.hpp>
#include <result/result.hpp>

using json_migrate::Json;

int main() {
  Json chain = Json::parse(R"({
    "chain_id": "example",
    "migrations": [{
      "id": "example-0-to-1",
      "from_version": 0,
      "to_version": 1,
      "ops": [
        {"op": "rename", "from": "/user_name", "to": "/username"},
        {"op": "derive_enum", "path": "/status", "map": {"active": 1, "inactive": 0}},
        {"op": "set", "path": "/schema_version", "value": 1}
      ]
    }]
  })");

  Json input{{"schema_version", 0}, {"user_name", "ada"}, {"status", "active"}};

#if RESULT_TRY_EXPRESSION
  Json output = TRY(json_migrate::migrate_chain_atomic(input, chain, 0, 1));
#else
  Json output{};
  TRY_ASSIGN(output, json_migrate::migrate_chain_atomic(input, chain, 0, 1));
#endif
  (void)output;
}
```

See `examples/cpp_v0_to_v1.cpp`.

## v0 → v1 example (Rust)

```rust
use json_migrate::migrate_chain_atomic;
use serde_json::json;

let chain = json!({ /* same migration chain as C++ */ });
let input = json!({"schema_version": 0, "user_name": "ada", "status": "active"});
let output = migrate_chain_atomic(&input, &chain, 0, 1)?;
```

See `examples/rust_v0_to_v1.rs` and `rust/json-migrate`.

## Build & test

```bash
cmake -S . -B build -DCMAKE_CXX_COMPILER=g++-13
cmake --build build
ctest --test-dir build --output-on-failure

cd rust/json-migrate
cargo test
cargo clippy --all-targets -- -D warnings
```

CMake exports `json-migrate::json-migrate` (see `tests/install_smoke/`).

## License

MIT — see [LICENSE](LICENSE).