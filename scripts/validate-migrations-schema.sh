#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SCHEMA="${ROOT}/schema/migration.schema.json"

if ! command -v jq >/dev/null 2>&1; then
  echo "jq is required for schema validation" >&2
  exit 1
fi

validate_json() {
  local file="$1"
  npx --yes ajv-cli@5 validate -s "${SCHEMA}" -d "${file}" --spec=draft2020
}

validate_migration_object() {
  local label="$1"
  local file="$2"
  echo "schema: ${label}"
  validate_json "${file}"
}

extract_migration_steps() {
  local file="$1"
  if jq -e 'type == "object" and has("steps")' "${file}" >/dev/null 2>&1; then
    jq -c '.steps[]' "${file}"
    return
  fi
  validate_migration_object "${file}" "${file}" >/dev/null
}

TMPDIR_VALIDATION="$(mktemp -d)"
trap 'rm -rf "${TMPDIR_VALIDATION}"' EXIT

if [[ -d "${ROOT}/examples/migrations" ]]; then
  for example in "${ROOT}"/examples/migrations/*.json; do
  while IFS= read -r migration; do
    tmp="${TMPDIR_VALIDATION}/migration.json"
    printf '%s' "${migration}" > "${tmp}"
    validate_migration_object "${example}" "${tmp}"
  done < <(extract_migration_steps "${example}")
  done
fi

for case_file in "${ROOT}"/conformance/cases/*.json; do
  if jq -e '.migrationFiles' "${case_file}" >/dev/null 2>&1; then
    continue
  fi
  if jq -e '.migrations.steps' "${case_file}" >/dev/null 2>&1; then
    mapfile -t migrations < <(jq -c '.migrations.steps[]' "${case_file}")
  else
    mapfile -t migrations < <(jq -c '.migrations[]' "${case_file}" 2>/dev/null || true)
  fi
  if [[ ${#migrations[@]} -eq 0 ]]; then
    continue
  fi
  idx=0
  for migration in "${migrations[@]}"; do
    tmp="${TMPDIR_VALIDATION}/migration.json"
    printf '%s' "${migration}" > "${tmp}"
    validate_migration_object "${case_file} [migration ${idx}]" "${tmp}"
    idx=$((idx + 1))
  done
done

echo "schema validation: ok"