# Validation

Convoy validates migration shape before chains are trusted at runtime. Hosts should call `validate_chain` (and optionally `validate_chain_with_warnings`) when loading migrations.

## Chain rules

- `chain_id` and `migrations` array required.
- Each migration: `id`, `from_version`, `to_version`, `ops`.
- Each hop advances version by exactly one (`to_version == from_version + 1`).

## `derive_enum` mapping rules

| Issue | Severity | Description |
|-------|----------|-------------|
| Duplicate `when` | Error | Two entries with identical `when` objects (JSON equality). |
| `when` key not in `inputs` | Error | Every key in `when` must name an input. |
| Shadowed entry | Warning | An earlier entry’s `when` is a subset of a later entry’s `when` (same values on shared keys), so the later entry can never win under first-match-wins semantics. |

### Shadowing

Entry **A** (lower array index) shadows entry **B** when every key in `A.when` appears in `B.when` with the same value—any document that matches `B` already matches `A` first.

Example: index `0` with `when: { "deviceMode": "basic" }` shadows index `1` with `when: { "deviceMode": "basic", "authenticationMode": "cardOnly" }`.

Shadowing does not block migration apply; use `validate_chain_with_warnings` to surface warnings for tooling.

## Apply-time checks

`derive_enum` is validated again when the op runs (duplicate `when` fails the migration step). Runtime errors also include missing input pointers and “no matching rule” without `default`.