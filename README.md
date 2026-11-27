# Convoy

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

**Versioned JSON document migrations for C++20 and Rust** — one migration file format, RFC 6901 pointers, and matching runtimes on both sides.

## Why Convoy

Persisted JSON picks up schema drift: renamed fields, merged enums, defaults for new keys. Convoy keeps migrations as **data** (JSON arrays of steps) instead of ad‑hoc code paths, so C++ services and Rust tools can share the same chain, validate it up front, and apply it atomically.

Each step is a camelCase migration object (`fromVersion`, `toVersion`, `ops`). Document schema version lives at **`/version`** by default; `MigrationEngine` bumps it after each step — do not add manual `set` ops for version.

## Features

| Operation | Purpose |
|-----------|---------|
| `set` | Write `value` at RFC 6901 `path` |
| `remove` | Delete the value at `path` |
| `copy` | Copy from `from` to `to` |
| `move` | Copy then remove `from` |
| `rename` | Rename object keys / array slots (`from` → `to`) |
| `set_if_absent` | Set `value` only when `path` does not resolve |
| `derive_enum` | Decision table: read named inputs, write first matching `value` to `output` |
| `custom` | Host-registered handler (`handler` name + optional `args`) |

Pointers use [RFC 6901](https://datatracker.ietf.org/doc/html/rfc6901) (`~0` / `~1` escapes). Chains are plain JSON **arrays** of migration objects (no wrapper). Validation covers chain continuity, op shape, `derive_enum` shadowing, and registered custom handlers.

## `derive_enum` mapping order

`derive_enum` uses a **plain JSON array** of rules: each entry is `{"when": {...}, "value": ...}`.

**Array order matters.** Runners walk the array **top to bottom**; the **first** entry whose `when` matches wins. Put **narrower rules before broader ones**. C++ and Rust preserve file order and never reorder entries.

## Example migration

The reference scenario is a **user profile / settings document** evolving **v1 → v2 → v3**. Canonical migration JSON: [`examples/migrations/profile-1-to-2.json`](examples/migrations/profile-1-to-2.json) and [`examples/migrations/profile-2-to-3.json`](examples/migrations/profile-2-to-3.json) (shared byte-for-byte with conformance).

v1 → v2 (excerpt — all built-in ops plus an RFC 6901 rename of `extras/note~draft`):

```json
{
  "fromVersion": 1,
  "toVersion": 2,
  "description": "Normalize profile theme, prefs, and RFC 6901 key renames",
  "ops": [
    {
      "op": "derive_enum",
      "inputs": {
        "legacyTheme": "/profile/legacyTheme",
        "accentHint": "/profile/accentHint"
      },
      "output": "/profile/themePreset",
      "mapping": [
        {"when": {"legacyTheme": "standard", "accentHint": "warm"}, "value": "sunrise"},
        {"when": {"legacyTheme": "standard"}, "value": "default"}
      ],
      "default": "classic"
    },
    {"op": "remove", "path": "/profile/legacyTheme"},
    {"op": "remove", "path": "/profile/accentHint"},
    {"op": "set_if_absent", "path": "/prefs/locale", "value": "en-US"},
    {"op": "copy", "from": "/profile/displayName", "to": "/profile/label"},
    {"op": "rename", "from": "/extras/note~0draft", "to": "/extras/note-draft"},
    {"op": "set", "path": "/profile/formatted", "value": true}
  ]
}
```

v2 → v3 uses `move` and a registered `custom` handler (`conformance_inc` in tests). See [`docs/examples.md`](docs/examples.md) for full input/output.

### C++

```cpp
#include <json_migrate/json_migrate.hpp>
#include <result/result.hpp>

using json_migrate::Json;
using json_migrate::MigrationEngine;
using result::Ok;
using result::Result;

Result<void> run(const Json& migrations) {
  Json input{
      {"version", 1},
      {"profile",
       {{"displayName", "Alex"},
        {"legacyTheme", "standard"},
        {"accentHint", "warm"},
        {"visitCount", 4}}},
      {"prefs", Json::object()},
      {"extras", {{"note~draft", true}}}}};

  MigrationEngine engine;
  engine.registerHandler("conformance_inc", /* see examples/cpp_profile_chain.cpp */);

  Json output;
  TRY_ASSIGN(output, engine.migrateAtomic(input, migrations, 1, 3));
  (void)output;
  return Ok();
}
```

Full programs: [`examples/cpp_profile_chain.cpp`](examples/cpp_profile_chain.cpp) (loads the shared JSON files; [`examples/cpp_profile_chain_try_expr.cpp`](examples/cpp_profile_chain_try_expr.cpp) for GCC/Clang `TRY`).

### Rust

```rust
use json_migrate::MigrationEngine;
use serde_json::json;

// include_str!("migrations/profile-1-to-2.json") + profile-2-to-3 — see examples/rust_profile_chain.rs
let migrations = /* same JSON files as C++ */;
let input = json!({
    "version": 1,
    "profile": {
        "displayName": "Alex",
        "legacyTheme": "standard",
        "accentHint": "warm",
        "visitCount": 4
    },
    "prefs": {},
    "extras": { "note~draft": true }
});
let engine = MigrationEngine::new();
engine.register_handler("conformance_inc", /* see examples/rust_profile_chain.rs */);
let output = engine.migrate_atomic(&input, &migrations, 1, 3)?;
```

See [`examples/rust_profile_chain.rs`](examples/rust_profile_chain.rs). The `json-migrate` crate lives under [`rust/json-migrate/`](rust/json-migrate/).

**Shared format:** use the same migration JSON for C++ and Rust; [`conformance/cases/`](conformance/cases/) is the cross-language contract.

## Installation

### C++ (header-only, C++20, nlohmann/json)

**In-tree build** (default — vendored [`third_party/cpp-result/`](third_party/cpp-result/) and [`third_party/nlohmann/`](third_party/nlohmann/)):

```bash
cmake -S . -B build -DCMAKE_CXX_COMPILER=g++-13
cmake --build build
target_link_libraries(myapp PRIVATE json-migrate::json-migrate)
```

**CMake FetchContent** (pin refs you trust):

```cmake
include(FetchContent)
FetchContent_Declare(cpp-result
  GIT_REPOSITORY https://github.com/danieljharris/Cpp-Result.git
  GIT_TAG main)
FetchContent_Declare(nlohmann_json
  GIT_REPOSITORY https://github.com/nlohmann/json.git
  GIT_TAG v3.11.3)
FetchContent_MakeAvailable(cpp-result nlohmann_json)
# Add Convoy include + link json-migrate::json-migrate from your subdirectory or install tree.
```

Upstream [Cpp-Result](https://github.com/danieljharris/Cpp-Result) is the canonical home for the `result` headers Convoy uses via `TRY_ASSIGN` / `Result<T>`.

**vcpkg overlay** — see [`docs/vcpkg.md`](docs/vcpkg.md) and [`ports/json-migrate/`](ports/json-migrate/). The overlay installs vendored `cpp-result` from this repo; set `JSON_MIGRATE_USE_VCPKG_DEPS=ON` to consume registry `nlohmann-json` and the overlay `cpp-result` port.

### Rust

The crate is **not** on crates.io yet. Depend on the Git repo (crate path in the monorepo):

```toml
[dependencies]
json-migrate = { git = "https://github.com/danieljharris/Convoy", path = "rust/json-migrate" }
serde_json = "1"
```

Publishing notes: [`docs/crates-io.md`](docs/crates-io.md).

## Documentation

| Topic | Guide |
|-------|--------|
| Architecture | [`docs/architecture.md`](docs/architecture.md) |
| Migration JSON format | [`docs/format.md`](docs/format.md) |
| C++ API | [`docs/cpp-api.md`](docs/cpp-api.md) |
| Rust API | [`docs/rust-api.md`](docs/rust-api.md) |
| Validation | [`docs/validation-strategy.md`](docs/validation-strategy.md) |
| Custom ops | [`docs/extension-strategy.md`](docs/extension-strategy.md) |
| Examples | [`docs/examples.md`](docs/examples.md) |
| Testing | [`docs/testing.md`](docs/testing.md) |
| vcpkg | [`docs/vcpkg.md`](docs/vcpkg.md) |

JSON Schema: [`schema/migration.schema.json`](schema/migration.schema.json).

## Build and test

```bash
cmake -S . -B build -DCMAKE_CXX_COMPILER=g++-13
cmake --build build
ctest --test-dir build --output-on-failure

cd rust/json-migrate
cargo test
cargo clippy --all-targets -- -D warnings
```

Details: [`docs/testing.md`](docs/testing.md). CI runs GCC, Clang, Rust, and vcpkg overlay jobs (see [`.github/workflows/ci.yml`](.github/workflows/ci.yml)).

## Repository layout

| Path | Purpose |
|------|---------|
| `include/json_migrate/` | C++ public headers |
| `rust/json-migrate/` | Rust crate |
| `conformance/cases/` | Shared cross-language fixtures |
| `examples/migrations/` | Example migration JSON |
| `ports/` | vcpkg overlay ports |
| `scripts/validate-migrations-schema.sh` | AJV check for migration JSON |

## Contributing

Open a pull request against [`main`](https://github.com/danieljharris/Convoy) with:

- C++ and Rust conformance updates when migration semantics change
- `scripts/validate-migrations-schema.sh` passing for any new example JSON
- Matching `cargo test` and `ctest` on the same commit

Related libraries (separate repos): [jsonable](https://github.com/danieljharris/jsonable), [Cpp-Result](https://github.com/danieljharris/Cpp-Result), [Classy](https://github.com/danieljharris/Classy), [cpp-devcontainer](https://github.com/danieljharris/cpp-devcontainer).

## License

MIT — see [`LICENSE`](LICENSE).