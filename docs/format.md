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
| `derive_enum` | `inputs`, `output`, `mapping`, `default?` | Decision table over input pointers |
| `custom` | `name`, `args?` | Dispatch to a host-registered handler |

Pointers follow [RFC 6901](https://datatracker.ietf.org/doc/html/rfc6901) (`~0`, `~1` escapes).

## `derive_enum`

Reads named inputs (RFC6901 pointer per key), evaluates `mapping` rules in **array order**, and writes the first matching `value` to `output`. Optional `default` applies when nothing matches.

Each `mapping` element is a plain object:

```json
"mapping": [
  {
    "when": { "deviceMode": "basic", "authenticationMode": "cardOnly" },
    "value": "card"
  },
  {
    "when": { "deviceMode": "basic" },
    "value": "passthrough"
  }
]
```

- **`when`**: object of input names → literal values (exact JSON equality).
- **`value`**: written to `output` when `when` matches.

RFC 8259 defines JSON arrays as ordered sequences. **First match wins**; list narrower conditions above broader ones. Implementations must not sort or reorder `mapping`.

See [validation.md](validation.md) for duplicate-`when` errors and shadowing warnings.