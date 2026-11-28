# C++ API

Include **one** header: `<json_migrate.hpp>`, and link `json-migrate::json-migrate` (header-only).

Migration and validation use `result::Result<T>` from vendored **cpp-result** (`Ok`, `Warn`, `Error` with string messages). There is no separate Convoy error type.

```cpp
#include <json_migrate.hpp>

json_migrate::MigrationEngine engine;
engine.registerHandler("my_handler", [](json_migrate::Json& doc, const json_migrate::Json& op) -> json_migrate::Result<void> {
  return json_migrate::pointer::set_at(doc, "/x", 1);
});

json_migrate::Json output = TRY(engine.migrateAtomic(input, catalog));
```

`migrate` / `migrateAtomic` accept optional `MigrateOptions`: `from_version` and `to_version`. When omitted, the engine reads the document version (missing pointer → `0`) and migrates through the highest `toVersion` in the catalog.

Examples may call `result::install_spdlog_status_sink()` (from `<result/spdlog.hpp>`) to log `Warn` / `Error` outcomes; the library itself does not link logging.