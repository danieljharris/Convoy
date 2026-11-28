# Examples

Task migrations live under `examples/migrations/`: `task-0-to-1.json`, `task-1-to-2.json`, and the combined catalog `task-chain.json` (`{"steps":[...]}`). C++ loads them from disk; Rust embeds the same bytes with `include_str!`.

| Path | Description |
|------|-------------|
| `examples/migrations/task-0-to-1.json` | v0→v1: `set_if_absent`, `derive_enum`, `remove` |
| `examples/migrations/task-1-to-2.json` | v1→v2: `copy`, `rename`, `set`, `move`, `custom` |
| `examples/migrations/task-chain.json` | Both steps in one `{"steps":[...]}` catalog |
| `examples/cpp_task_chain.cpp` | Multi-file chain 0→latest; pass `--catalog` for `task-chain.json` |
| `examples/cpp_task_chain_try_expr.cpp` | Same flow with try-expression `TRY` (GCC/Clang) |
| `examples/rust_task_chain.rs` | Rust equivalent (`--catalog` for bundled chain file) |

Input document (v0):

```json
{
  "version": 0,
  "id": "task-1",
  "title": "Ship release",
  "legacyPriority": "urgent",
  "contextHint": "customer",
  "openCount": 3,
  "workspace": {},
  "extras": { "note~draft": true }
}
```

Output after default migrate (0 → latest, version 2):

```json
{
  "version": 2,
  "id": "task-1",
  "title": "Ship release",
  "description": "",
  "priorityBand": "critical",
  "summary": "Ship release",
  "archived": false,
  "openCount": 4,
  "settings": { "locale": "en-US" },
  "extras": { "note-draft": true }
}
```

Register custom handlers before migrating when migrations reference `custom` ops (see `conformance/cases/custom_op_inc.json` and the `conformance_inc` handler in conformance tests).