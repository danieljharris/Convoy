# Convoy

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

**Versioned JSON document migrations for C++20 and Rust** — one migration file format, RFC 6901 pointers, and matching runtimes on both sides.

## Quick start

Convoy is **not** in the official vcpkg registry yet. Use the **overlay ports** in this repo (`ports/convoy` and `ports/cpp-result`). On Linux, use **GCC 13+** (`g++-13`) for C++20.

### C++ (vcpkg manifest + overlay)

`vcpkg.json` (sits next to your `CMakeLists.txt`):

```json
{
  "name": "my-service",
  "version-string": "0.1.0",
  "dependencies": ["convoy"],
  "vcpkg-configuration": {
    "overlay-ports": [
      "/path/to/Convoy/ports"
    ]
  }
}
```

Replace `/path/to/Convoy` with a clone of [github.com/danieljharris/Convoy](https://github.com/danieljharris/Convoy). Then install deps (from your project directory):

```bash
/path/to/vcpkg/vcpkg install
```

`CMakeLists.txt`:

```cmake
cmake_minimum_required(VERSION 3.20)
project(my_service LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
find_package(convoy CONFIG REQUIRED)
add_executable(my_service main.cpp)
target_link_libraries(my_service PRIVATE convoy::convoy)
```

Configure with the vcpkg toolchain file and build.

`migrations.json` (one step, v0→v1):

```json
[
  {
    "fromVersion": 0,
    "toVersion": 1,
    "ops": [{ "op": "set", "path": "/value", "value": 2 }]
  }
]
```

`main.cpp` — load the catalog, migrate to **latest** (no target version); use `TRY` for `Result` errors:

```cpp
#include <convoy.hpp>
#include <result/result.hpp>

#include <fstream>
#include <iostream>
#include <sstream>

using convoy::Json;
using convoy::MigrationEngine;
using convoy::MigrateOptions;
using result::Result;

static Result<Json> read_file_json(const char* path) {
  std::ifstream in(path);
  if (!in) {
    return result::Error("failed to open file");
  }
  std::stringstream buffer;
  buffer << in.rdbuf();
  return Json::parse(buffer.str());
}

Result<int> run_quickstart() {
  Json catalog = TRY(read_file_json("migrations.json"));
  Json input = Json{{"version", 0}, {"value", 1}};
  MigrationEngine engine;
  Json output = TRY(engine.migrateAtomic(input, catalog, MigrateOptions{}));
  std::cout << output.dump() << '\n';
  return Ok(0);
}

int main() {
  auto done = run_quickstart();
  if (done.isError()) {
    std::cerr << done.error().message << '\n';
    return 1;
  }
  return done.value();
}
```

### Rust (git dependency)

The crate is **not** on crates.io yet. Point Cargo at the Git repo (crate path in the monorepo):

`Cargo.toml`:

```toml
[package]
name = "my-tool"
version = "0.1.0"
edition = "2021"

[dependencies]
convoy = { git = "https://github.com/danieljharris/Convoy", path = "rust/convoy" }
serde_json = "1"
```

You need a **C++23-capable compiler** (GCC 13+ or Clang 18+) on the build machine. Set `CXX=g++-13` if the default `c++` is too old. The crate compiles `convoy.hpp` via `build.rs` and links against vendored headers in the monorepo (`include/`, `third_party/`).

`migrations.json` — same as the C++ quick start.

`src/main.rs`:

```rust
use convoy::{MigrateOptions, MigrationEngine};
use serde_json::json;
use std::fs;

fn main() -> Result<(), Box<dyn std::error::Error>> {
    let catalog: serde_json::Value = serde_json::from_str(&fs::read_to_string("migrations.json")?)?;
    let input = json!({ "version": 0, "value": 1 });
    let engine = MigrationEngine::new();
    let output = engine.migrate_atomic(&input, &catalog, MigrateOptions::default())?;
    println!("{}", serde_json::to_string(&output)?);
    Ok(())
}
```

Run with `cargo run` from the directory that contains `migrations.json`.

## Why Convoy

Persisted JSON picks up schema drift: renamed fields, merged enums, defaults for new keys. Convoy keeps migrations as **data** (JSON arrays of steps) instead of ad‑hoc code paths, so C++ services and Rust tools can share the same chain, validate it up front, and apply it atomically.

Each step is a camelCase migration object (`fromVersion`, `toVersion`, `ops`). The **schema** version pointer defaults to **`/version`** (`MigrationEngine{"/schemaVersion"}` or Rust `with_version_path` when `/version` is your app release). `migrateAtomic` / `migrate_atomic` apply ops in memory without mutating the caller's input on failure.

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

## Inspired by / comparison

Convoy’s canonical examples use a **versioned task document** (`id`, `title`, `description`, …) — the same shape Rust schema crates such as [version-migrate](https://github.com/ynishi/version-migrate) and [serde_versioned](https://github.com/taka-k0bayashi/serde_versioned) use in their docs. Step **v0→v1** adds `description` when absent (like version-migrate’s Task v1→v1.1); step **v1→v2** **moves** a `workspace` section into `settings`, similar to how [evolvejson](https://github.com/VitaliBabkin/evolvejson) relocates config keys. Convoy expresses those changes as JSON migration **ops**, not derived structs.

## Example migration

The unified scenario is a **task record** evolving **v0 → v2** (every built-in op appears across the chain). Canonical files: [`examples/migrations/task-0-to-1.json`](examples/migrations/task-0-to-1.json), [`examples/migrations/task-1-to-2.json`](examples/migrations/task-1-to-2.json), and [`examples/migrations/task-chain.json`](examples/migrations/task-chain.json) (top-level step **array** — shared with conformance).

v0 → v1 (excerpt — `set_if_absent` description, `derive_enum` priority, `remove` legacy fields):

```json
{
  "fromVersion": 0,
  "toVersion": 1,
  "ops": [
    { "op": "set_if_absent", "path": "/description", "value": "" },
    {
      "op": "derive_enum",
      "inputs": { "legacyPriority": "/legacyPriority", "contextHint": "/contextHint" },
      "output": "/priorityBand",
      "mapping": [
        { "when": { "legacyPriority": "urgent", "contextHint": "customer" }, "value": "critical" },
        { "when": { "legacyPriority": "urgent" }, "value": "high" }
      ],
      "default": "normal"
    },
    { "op": "remove", "path": "/legacyPriority" },
    { "op": "remove", "path": "/contextHint" }
  ]
}
```

v1 → v2 adds `copy`, `rename`, `set`, `move`, and a registered `custom` handler (`conformance_inc` in tests). See [`docs/examples.md`](docs/examples.md) for full input/output.

**Semver strings:** catalogs can use versions such as `"1.2.0"` → `"1.2.1"` → `"1.3.0"` (see [`examples/migrations/semver-chain.json`](examples/migrations/semver-chain.json)). Integer chains (`0`, `1`, `2`) stay unchanged. Details: [`docs/format.md`](docs/format.md).

### C++

Detect the document version from `/version` (missing → `0`). Omit the target to migrate through the latest step in the catalog.

```cpp
#include <convoy.hpp>
#include <result/result.hpp>

using convoy::Json;
using convoy::MigrationEngine;
using result::Ok;
using result::Result;

Result<void> run(const Json& catalog) {
  Json input{{"version", 0},
              {"id", "task-1"},
              {"title", "Ship release"},
              {"legacyPriority", "urgent"},
              {"contextHint", "customer"},
              {"openCount", 3},
              {"workspace", Json::object()},
              {"extras", {{"note~draft", true}}}};

  MigrationEngine engine;
  engine.registerHandler("conformance_inc", example_inc);

  const Json snapshot = input;
  Json output = TRY(engine.migrateAtomic(input, catalog));
  (void)output;
  if (input != snapshot) {
    return result::Error("input was mutated");
  }
  return Ok();
}
```

Full programs: [`examples/cpp_task_chain.cpp`](examples/cpp_task_chain.cpp) (multi-file chain; `--catalog` loads `task-chain.json`; [`examples/cpp_task_chain_try_expr.cpp`](examples/cpp_task_chain_try_expr.cpp) uses `TRY`).

### Rust

Same semantics: version from the document, default target = latest step in the catalog.

```rust
use convoy::{MigrationEngine, MigrateOptions};
use serde_json::{json, Value};

let catalog = load_migration_chain()?;
let input = json!({
    "version": 0,
    "id": "task-1",
    "title": "Ship release",
    "legacyPriority": "urgent",
    "contextHint": "customer",
    "openCount": 3,
    "workspace": {},
    "extras": { "note~draft": true }
});
let engine = MigrationEngine::new();
engine.register_handler("conformance_inc", Box::new(conformance_inc));
let output = engine.migrate_atomic(&input, &catalog, MigrateOptions::default())?;
```

`load_migration_chain` and the handler mirror [`examples/rust_task_chain.rs`](examples/rust_task_chain.rs) (`include_str!` for each step file). The `convoy` crate lives under [`rust/convoy/`](rust/convoy/).

**Shared format:** use the same migration JSON for C++ and Rust; [`conformance/cases/`](conformance/cases/) is the cross-language contract.

## Installation

### C++ (header-only, C++20, nlohmann/json)

**In-tree build** (default — vendored [`third_party/cpp-result/`](third_party/cpp-result/) and [`third_party/nlohmann/`](third_party/nlohmann/)):

```bash
cmake -S . -B build -DCMAKE_CXX_COMPILER=g++-13
cmake --build build
target_link_libraries(myapp PRIVATE convoy::convoy)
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
# Add Convoy include + link convoy::convoy from your subdirectory or install tree.
```

Upstream [Cpp-Result](https://github.com/danieljharris/Cpp-Result) is the canonical home for the `result` headers Convoy uses via `TRY_ASSIGN` / `Result<T>`.

**vcpkg overlay** — see [`docs/vcpkg.md`](docs/vcpkg.md) and [`ports/convoy/`](ports/convoy/). The overlay installs vendored `cpp-result` from this repo; set `CONVOY_USE_VCPKG_DEPS=ON` to consume registry `nlohmann-json` and the overlay `cpp-result` port.

### Rust

The crate is **not** on crates.io yet. Depend on the Git repo (crate path in the monorepo):

```toml
[dependencies]
convoy = { git = "https://github.com/danieljharris/Convoy", path = "rust/convoy" }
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

cd rust/convoy
CXX=g++-13 cargo test
CXX=g++-13 cargo clippy --all-targets -- -D warnings
```

Details: [`docs/testing.md`](docs/testing.md). CI runs GCC, Clang, Rust, and vcpkg overlay jobs (see [`.github/workflows/ci.yml`](.github/workflows/ci.yml)).

## Development

Open this repository in a [Dev Container](https://containers.dev/) (VS Code or compatible editor: **Dev Containers: Reopen in Container**). The image under `.devcontainer/` installs GCC 13, Clang 18, CMake, Ninja, Node (for AJV schema tests), vcpkg (`VCPKG_ROOT=/opt/vcpkg`), and Rust stable with clippy and rustfmt. `CXX` defaults to `g++-13`.

Run the full smoke suite from the repo root:

```bash
bash scripts/test-all.sh
```

By default this configures and runs **ctest** with **g++-13** and **clang++-18**, then the Rust checks. The image installs **cpp-devcontainer**-style Clang wrappers (`-D__cpp_concepts=202002L` for libstdc++). Set `TEST_ALL_SKIP_CLANG=1` only to opt out of the Clang leg (e.g. a partial toolchain).

Overlay vcpkg installs (same as CI) use ports in this repo:

```bash
"${VCPKG_ROOT}/vcpkg" install convoy cpp-result \
  --overlay-ports="${PWD}/ports" --triplet x64-linux
```

The shared C++ devcontainer patterns live in [github.com/danieljharris/cpp-devcontainer](https://github.com/danieljharris/cpp-devcontainer); Convoy keeps a project-local image tuned for GCC 13 and the Rust FFI crate.

## Repository layout

| Path | Purpose |
|------|---------|
| `include/convoy.hpp` | Single public C++ header |
| `rust/convoy/` | Rust FFI crate (wraps `convoy.hpp`) |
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