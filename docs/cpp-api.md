# C++ API

Include **one** header: `<convoy.hpp>`, and link `convoy::convoy` (header-only).

Migration and validation use `result::Result<T>` from vendored **cpp-result** (`Ok`, `Warn`, `Error` with string messages). There is no separate Convoy error type.

```cpp
#include <convoy.hpp>

convoy::MigrationEngine engine;  // schema version at /version by default
// convoy::MigrationEngine engine{"/schemaVersion"};
engine.registerHandler("my_handler", [](convoy::Json& doc, const convoy::Json& op) -> convoy::Result<void> {
  return convoy::pointer::set_at(doc, "/x", 1);
});

convoy::Json output = TRY(engine.migrateAtomic(input, catalog));
```

`MigrationEngine(std::string schema_version_path)` sets the JSON Pointer used to read and bump the **schema/catalog** version (default `convoy::pointer::kDefaultSchemaVersionPointer`, `"/version"`). Application fields such as `/version` can hold unrelated values when you point the engine at `/schemaVersion` instead.

Prefer **`migrateAtomic`** when the caller must keep the original document unchanged on failure (in-memory atomicity only — Convoy does not make consumer file or database writes atomic). `migrate` takes the document by value and may move from the argument.

`migrate` / `migrateAtomic` accept optional `MigrateOptions`: `from_version` / `to_version` (integers) or `from_version_string` / `to_version_string` (semver). When omitted, the engine reads the document version (missing → `0` or `0.0.0`) and migrates through the highest `toVersion` in the catalog. See [format.md](format.md#integer-vs-semver-versions).

Examples may call `result::install_spdlog_status_sink()` (from `<result/spdlog.hpp>`) to log `Warn` / `Error` outcomes; the library itself does not link logging.