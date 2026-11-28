# Migration format (schema)

Validated by `schema/migration.schema.json` (JSON Schema draft 2020-12).

## Migration object

| Field | Type | Required | Description |
|-------|------|----------|-------------|
| `fromVersion` | integer | yes | Inclusive source schema version |
| `toVersion` | integer | yes | Target version (`fromVersion + 1` in a valid chain) |
| `description` | string | no | Human notes |
| `ops` | array | yes | Ordered operations |

## Chain / catalog

A **catalog** is either:

- a JSON **array** of migration objects (a chained migration **file** on disk is always this shape);
- a **single** migration object (one hop), normalized to a one-element array at runtime.

Load several files and merge with `merge_migration_steps` (sorts by `fromVersion`, rejects duplicates). Runtimes normalize catalogs with `migrations_steps_array` before validate/migrate.

```json
[
  { "fromVersion": 0, "toVersion": 1, "ops": [] },
  { "fromVersion": 1, "toVersion": 2, "ops": [] }
]
```

## Document version

Stored at **`/version`** by default (configure with `MigrationEngine::with_version_path` / Rust equivalent). **Missing** `/version` is treated as **`0`**. **Do not** encode version bumps in `ops`; `MigrationEngine` sets the pointer after each step.

When `to_version` is omitted, the engine migrates through the highest `toVersion` in the catalog. Set `from_version` or `to_version` in `MigrateOptions` to override auto-detection.

## Operations

| `op` | Fields | Behavior |
|------|--------|----------|
| `set` | `path`, `value` | RFC6901 `path` receives `value` |
| `remove` | `path` | Removes value at `path` |
| `copy` | `from`, `to` | Copies value |
| `move` | `from`, `to` | Copy then remove source |
| `rename` | `from`, `to` | Like `move` for object keys / array indices |
| `set_if_absent` | `path`, `value` | Sets only when `path` does not resolve |
| `derive_enum` | `inputs`, `output`, `mapping`, `default?` | Decision table over input pointers |
| `custom` | `handler`, `args?` | Host-registered handler |

Pointers follow [RFC 6901](https://datatracker.ietf.org/doc/html/rfc6901) (`~0`, `~1` escapes).

## `derive_enum`

Reads named inputs (RFC6901 pointer per key), evaluates `mapping` rules in **array order**, and writes the first matching `value` to `output`. Optional `default` applies when nothing matches.

Each `mapping` element:

```json
{
  "when": { "legacyTheme": "standard", "accentHint": "warm" },
  "value": "card"
}
```

- **`when`**: exact JSON equality on input literals.
- **First match wins**; list narrower rules before broader ones.

See [validation-strategy.md](validation-strategy.md) for duplicate-`when` errors and shadowing warnings.