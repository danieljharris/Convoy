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

TMPDIR_VALIDATION="$(mktemp -d)"
trap 'rm -rf "${TMPDIR_VALIDATION}"' EXIT

if [[ -d "${ROOT}/examples/migrations" ]]; then
  for example in "${ROOT}"/examples/migrations/*.json; do
    validate_migration_object "${example}" "${example}"
  done
fi

for case_file in "${ROOT}"/conformance/cases/*.json; do
  mapfile -t migrations < <(jq -c '.migrations[]' "${case_file}" 2>/dev/null || true)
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