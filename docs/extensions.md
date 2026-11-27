# Format extensions

Convoy migrations are versioned at the schema level (`migration.schema.json`). Libraries should reject unknown top-level migration fields (`additionalProperties: false` on the migration document).

## `derive_enum` mapping

The supported mapping shape is a plain array of rules:

```json
{ "when": { ... }, "value": ... }
```

Precedence is **array order only** (first match wins). Do not add alternate precedence fields without a schema revision and conformance updates.

## Custom operations

The `custom` op allows proprietary transforms without forking the core op enum. Handlers receive the full op object (including `args`). Unknown custom names fail at apply time.

## Version bumps

Breaking changes to required fields or op shapes should bump the schema `$id` or a documented format revision and add conformance cases before release.