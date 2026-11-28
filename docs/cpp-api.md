# C++ API

Include **one** header: `<convoy.hpp>`, and link `convoy::convoy` (header-only).

Migration and validation use `result::Result<T>` from vendored **cpp-result** (`Ok`, `Warn`, `Error` with string messages). There is no separate Convoy error type.

```cpp
#include <convoy.hpp>

convoy::MigrationEngine engine;
engine.registerHandler("my_handler", [](convoy::Json& doc, const convoy::Json& op) -> convoy::Result<void> {
  return convoy::pointer::set_at(doc, "/x", 1);
});

convoy::Json output = TRY(engine.migrateAtomic(input, catalog));
```

`migrate` / `migrateAtomic` accept optional `MigrateOptions`: `from_version` / `to_version` (integers) or `from_version_string` / `to_version_string` (semver). When omitted, the engine reads the document version (missing → `0` or `0.0.0`) and migrates through the highest `toVersion` in the catalog. See [format.md](format.md#integer-vs-semver-versions).

Examples may call `result::install_spdlog_status_sink()` (from `<result/spdlog.hpp>`) to log `Warn` / `Error` outcomes; the library itself does not link logging.