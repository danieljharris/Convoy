# Examples

| Path | Description |
|------|-------------|
| `examples/migrations/device-0-to-1.json` | Standalone v0→v1 migration (schema-valid) |
| `examples/cpp_v0_to_v1.cpp` | C++ `MigrationEngine` with `Result<void>` + `TRY_ASSIGN` |
| `examples/cpp_v0_to_v1_try_expr.cpp` | Same flow using try-expression `TRY` (GCC/Clang build only) |
| `examples/rust_v0_to_v1.rs` | Rust equivalent |

Input document:

```json
{"version":0,"config":{"deviceMode":"basic","authenticationMode":"cardOnly"}}
```

Output after `0 → 1`:

```json
{"version":1,"config":{"passthrough":"card"}}
```

Register custom handlers before migrating when migrations reference `custom` ops (see `conformance/cases/custom_op_inc.json`).