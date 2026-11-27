# Convoy

**Repository:** [daniel-harris/Convoy](https://cursor.com/codebase/daniel-harris/Convoy) (private)

Header-only **C++20** and **Rust** (`json-migrate` crate) libraries for versioned JSON document migrations using a shared JSON migration format (RFC6901 pointers, incremental version chains, validation, atomic failure).

## Layout

| Path | Purpose |
|------|---------|
| `include/json_migrate/` | C++ public headers (`MigrationEngine`, validators, ops) |
| `rust/json-migrate/` | Rust crate |
| `schema/migration.schema.json` | JSON Schema for a single migration object |
| `conformance/cases/` | Cross-language conformance fixtures |
| `examples/migrations/` | Schema-valid example migration JSON |
| `ports/json-migrate/` | vcpkg overlay port (+ `ports/cpp-result/`) |
| `scripts/validate-migrations-schema.sh` | AJV validation for migration JSON |
| `docs/` | Architecture, APIs, format, testing, packaging |
| `third_party/cpp-result/` | Vendored cpp-result (`TRY_ASSIGN` / `TRY_STMT`; optional `TRY` in `examples/cpp_v0_to_v1_try_expr.cpp` on GCC/Clang) |
| `third_party/nlohmann/` | Vendored `nlohmann/json` single header |

## `derive_enum` mapping order (important)

`derive_enum` uses a **plain JSON array** of rules: each entry is `{"when": {...}, "value": ...}`.

**Array order is significant.** Runners evaluate entries **top to bottom** in the order they appear in the file (RFC 8259 arrays are ordered). The **first** entry whose `when` matches the input values wins; nothing after it is considered.

Put **more specific rules before more general ones.** If a broad rule appears first, it will match documents that should have used a narrower rule later in the list—those later entries become unreachable at runtime (the validator can warn about this).

C++ and Rust preserve JSON array order and **never reorder** mapping entries.

## Migration chain format

A **chain** is a JSON **array** of migration objects (no wrapper id). Each migration has camelCase `fromVersion`, `toVersion`, optional `description`, and `ops`.

Document schema version lives at **`/version`** by default (configurable on `MigrationEngine`). The engine sets `/version` to each step's `toVersion` **after** ops run—do not add manual `set` ops for version.

## v0 → v1 example (C++)

```cpp
#include <json_migrate/json_migrate.hpp>
#include <result/result.hpp>

using json_migrate::Json;
using json_migrate::MigrationEngine;
using result::Ok;
using result::Result;

Result<void> run() {
  const Json migrations = Json::parse(R"([
    {
      "fromVersion": 0,
      "toVersion": 1,
      "description": "Replace deviceMode/authenticationMode with passthrough",
      "ops": [
        {
          "op": "derive_enum",
          "inputs": {
            "deviceMode": "/config/deviceMode",
            "authenticationMode": "/config/authenticationMode"
          },
          "output": "/config/passthrough",
          "mapping": [
            {"when": {"deviceMode": "basic", "authenticationMode": "cardOnly"}, "value": "card"}
          ],
          "default": "none"
        },
        {"op": "remove", "path": "/config/deviceMode"},
        {"op": "remove", "path": "/config/authenticationMode"}
      ]
    }
  ])");

  Json input{{"version", 0},
             {"config", {{"deviceMode", "basic"}, {"authenticationMode", "cardOnly"}}}};

  MigrationEngine engine;
  Json output;
  TRY_ASSIGN(output, engine.migrateAtomic(input, migrations, 0, 1));
  (void)output;
  return Ok();
}
```

Custom operations register with `engine.registerHandler("my_handler", fn)`; migration JSON uses `"handler": "my_handler"` on `custom` ops.

See `examples/cpp_v0_to_v1.cpp`. GCC/Clang try-expression `TRY` variant: `examples/cpp_v0_to_v1_try_expr.cpp` (built when the compiler is GNU or Clang).

## v0 → v1 example (Rust)

```rust
use json_migrate::MigrationEngine;
use serde_json::json;

let migrations = json!(/* same ops as C++ */);
let input = json!({
    "version": 0,
    "config": { "deviceMode": "basic", "authenticationMode": "cardOnly" }
});
let engine = MigrationEngine::new();
// engine.register_handler("my_handler", |doc, op| { ... })?;
let output = engine.migrate_atomic(&input, &migrations, 0, 1)?;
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