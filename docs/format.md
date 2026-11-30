# Migration format (schema)

Validated by `schema/migration.schema.json` (JSON Schema draft 2020-12).

## Migration object

| Field | Type | Required | Description |
|-------|------|----------|-------------|
| `fromVersion` | integer or semver string | yes | Inclusive source schema version |
| `toVersion` | integer or semver string | yes | Target version after the step |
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

## Document schema version (configurable pointer)

Migration chain selection and post-step bumps use a **schema version** field in the document, not necessarily `/version`. The application may use `/version` for its own package or release version.

| API | Default pointer | Configure |
|-----|-----------------|-----------|
| C++ `MigrationEngine` | `/version` (`pointer::kDefaultSchemaVersionPointer`) | `MigrationEngine("/schemaVersion")` or read `version_path()` |
| Rust `MigrationEngine` | `/version` | `MigrationEngine::with_version_path("/schemaVersion")` |

**Missing** the configured pointer is treated as **`0`** for integer chains or **`0.0.0`** for semver chains. **Do not** encode schema version bumps in `ops`; the engine sets the configured pointer after each step.

When `to_version` is omitted, the engine migrates through the highest `toVersion` in the catalog (numeric max or semver precedence). Set `from_version` / `to_version` (integers) or `from_version_string` / `to_version_string` (Rust) / `from_version_string` / `to_version_string` in C++ `MigrateOptions` to override auto-detection.

## Integer vs semver versions

A catalog uses **either** integer versions **or** semver strings — not both. Integer chains still require each step to advance by **exactly 1** (`0 → 1 → 2`). Semver chains may **skip** patch levels (for example `1.2.0 → 1.3.0`) as long as each step’s `toVersion` is **greater** than its `fromVersion` under [SemVer 2.0](https://semver.org/) precedence.

**Semver parsing (Convoy):**

- `MAJOR.MINOR.PATCH` with optional `-prerelease` and `+build` metadata.
- **Build metadata** (`+…`) is stored but **ignored** for ordering.
- **Pre-release** tags sort **below** the matching release (`1.0.0-alpha` &lt; `1.0.0`).
- Shorthand **`1.2`** is expanded to **`1.2.0`** (missing minor/patch components default to `0`).

Example semver catalog (see also `examples/migrations/semver-chain.json`):

```json
[
  {
    "fromVersion": "1.2.0",
    "toVersion": "1.2.1",
    "ops": [{ "op": "set", "path": "/build", "value": "2026-11-28" }]
  },
  {
    "fromVersion": "1.2.1",
    "toVersion": "1.3.0",
    "ops": [{ "op": "move", "from": "/title", "to": "/name" }]
  }
]
```

**Runtime errors:** duplicate `fromVersion`, unreachable steps, no step for the next version on the path, target below the input, or mixed integer/string versions in one chain.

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

- Only the empty pointer `""` addresses the **document root** (the only pointer that may replace the whole document via `set`). `"#"` is URI fragment syntax and is **invalid** as a plain JSON Pointer string here.
- Non-empty pointers (including `/` for an empty object-key segment, or `/a/..` for a literal `..` key) never resolve to the root.
- A lone `/` after the leading slash is an **empty object key** segment (`/a//b` preserves the empty middle segment).
- Pointers must be empty or start with `/`; invalid or incomplete `~` escapes are **errors** (never silently treated as root).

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