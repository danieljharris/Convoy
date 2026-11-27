# Migration format

Convoy migrations are JSON documents validated by `schema/migration.schema.json`.

## Migration document

| Field | Type | Description |
|-------|------|-------------|
| `id` | string | Stable migration identifier |
| `description` | string | Optional human notes |
| `from_version` | integer | Inclusive source schema version |
| `to_version` | integer | Target version (must be `from_version + 1` in a chain) |
| `ops` | array | Ordered list of operations |

## Chain document

```json
{
  "chain_id": "example",
  "migrations": [ { "id": "...", "from_version": 0, "to_version": 1, "ops": [] } ]
}
```

Chains are applied incrementally: version `0 → 2` runs `0→1` then `1→2`. If any step fails, callers using `migrate_chain_atomic` leave the original input JSON unchanged.

## Operations

| `op` | Fields | Behavior |
|------|--------|----------|
| `set` | `path`, `value` | RFC6901 `path` receives `value` |
| `remove` | `path` | Removes value at `path` |
| `copy` | `from`, `to` | Copies value |
| `move` | `from`, `to` | Copy then remove source |
| `rename` | `from`, `to` | Like `move` for object keys / array indices |
| `set_if_absent` | `path`, `value` | Sets only when `path` does not resolve |
| `derive_enum` | `path`, `map` | Replaces string token using `map` |
| `custom` | `name`, `args?` | Dispatch to a host-registered handler |

Pointers follow [RFC 6901](https://datatracker.ietf.org/doc/html/rfc6901) (`~0`, `~1` escapes).