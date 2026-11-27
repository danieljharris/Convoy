# Convoy (json-migrate)

Header-only **C++20** and **Rust** libraries for versioned JSON document migrations using a shared JSON migration format (RFC6901 pointers, incremental version chains, validation, atomic failure).

## Layout

| Path | Purpose |
|------|---------|
| `include/json_migrate/` | C++ public headers |
| `rust/json-migrate/` | Rust crate |
| `schema/migration.schema.json` | JSON Schema for migrations |
| `conformance/cases/` | Cross-language conformance fixtures |
| `examples/migrations/` | Schema-valid example migration JSON |
| `ports/json-migrate/` | vcpkg overlay port (+ `ports/cpp-result/`) |
| `scripts/validate-migrations-schema.sh` | AJV validation for migration JSON |
| `docs/` | Format, validation, architecture, extensions |
| `third_party/cpp-result/` | Vendored `cpp-result` (slim; `TRY` / `TRY_ASSIGN` / `TRY_STMT`) |
| `third_party/nlohmann/` | Vendored `nlohmann/json` single header |

## `derive_enum` mapping order (important)

`derive_enum` uses a **plain JSON array** of rules: each entry is `{"when": {...}, "value": ...}`.

**Array order is significant.** Runners evaluate entries **top to bottom** in the order they appear in the file (RFC 8259 arrays are ordered). The **first** entry whose `when` matches the input values wins; nothing after it is considered.

Put **more specific rules before more general ones.** If a broad rule appears first, it will match documents that should have used a narrower rule later in the list—those later entries become unreachable at runtime (the validator can warn about this).

```json
"mapping": [
  {
    "when": { "deviceMode": "basic", "authenticationMode": "cardOnly" },
    "value": "card"
  },
  {
    "when": { "deviceMode": "basic" },
    "value": "passthrough"
  }
]
```

For `deviceMode: "basic"` and `authenticationMode: "cardOnly"`, the first line yields `"card"`. Reversing the two entries would incorrectly yield `"passthrough"`.

C++ and Rust preserve JSON array order and **never reorder** mapping entries.

## v0 → v1 example (C++)

```cpp
#include <json_migrate/json_migrate.hpp>
#include <result/result.hpp>

using json_migrate::Json;

int main() {
  Json chain = Json::parse(R"({
    "chain_id": "device",
    "migrations": [{
      "id": "device-0-to-1",
      "from_version": 0,
      "to_version": 1,
      "ops": [
        {
          "op": "derive_enum",
          "inputs": {
            "deviceMode": "/deviceMode",
            "authenticationMode": "/authenticationMode"
          },
          "output": "/authMethod",
          "mapping": [
            {"when": {"deviceMode": "basic", "authenticationMode": "cardOnly"}, "value": "card"},
            {"when": {"deviceMode": "basic"}, "value": "passthrough"}
          ],
          "default": "unknown"
        },
        {"op": "set", "path": "/schema_version", "value": 1}
      ]
    }]
  })");

  Json input{{"schema_version", 0}, {"deviceMode", "basic"}, {"authenticationMode", "cardOnly"}};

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
let input = json!({
    "schema_version": 0,
    "deviceMode": "basic",
    "authenticationMode": "cardOnly"
});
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