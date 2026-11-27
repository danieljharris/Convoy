#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
PREFIX="${ROOT}/build-install-smoke/prefix"
BUILD="${ROOT}/build-install-smoke"
rm -rf "${BUILD}"
cmake -S "${ROOT}" -B "${BUILD}" -DCMAKE_CXX_COMPILER="${CXX:-g++-13}" -DCMAKE_BUILD_TYPE=Release
cmake --build "${BUILD}" -j"$(nproc)"
cmake --install "${BUILD}" --prefix "${PREFIX}"
cmake -S "${ROOT}/tests/install_smoke" -B "${BUILD}/consumer" \
  -DCMAKE_CXX_COMPILER="${CXX:-g++-13}" \
  -DCMAKE_PREFIX_PATH="${PREFIX}"
cmake --build "${BUILD}/consumer" -j"$(nproc)"
"${BUILD}/consumer/install_smoke_consumer"