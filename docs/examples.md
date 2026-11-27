# Examples

Shared migration JSON lives under `examples/migrations/` (`profile-1-to-2.json` and `profile-2-to-3.json`). C++ loads them from disk; Rust embeds the same files with `include_str!`.

| Path | Description |
|------|-------------|
| `examples/migrations/profile-1-to-2.json` | v1→v2: all built-in ops + RFC 6901 rename |
| `examples/migrations/profile-2-to-3.json` | v2→v3: `move` + `conformance_inc` custom handler |
| `examples/cpp_profile_chain.cpp` | C++ chain 1→3 with `TRY_ASSIGN` |
| `examples/cpp_profile_chain_try_expr.cpp` | Same flow using try-expression `TRY` (GCC/Clang only) |
| `examples/rust_profile_chain.rs` | Rust equivalent |

Input document (v1):

```json
{
  "version": 1,
  "profile": {
    "displayName": "Alex",
    "legacyTheme": "standard",
    "accentHint": "warm",
    "visitCount": 4
  },
  "prefs": {},
  "extras": { "note~draft": true }
}
```

Output after `1 → 3`:

```json
{
  "version": 3,
  "profile": {
    "displayName": "Alex",
    "visitCount": 5,
    "themePreset": "sunrise",
    "label": "Alex",
    "formatted": true
  },
  "settings": { "locale": "en-US" },
  "extras": { "note-draft": true }
}
```

Register custom handlers before migrating when migrations reference `custom` ops (see `conformance/cases/custom_op_inc.json` and the `conformance_inc` handler in conformance tests).