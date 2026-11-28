#!/usr/bin/env bash
# Full local/CI smoke: C++ (GCC + Clang) ctest, then Rust convoy crate checks.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "${ROOT}"

export CXX="${CXX:-g++-13}"
export CC="${CC:-gcc-13}"

JOBS="${JOBS:-$(nproc)}"

CMAKE_GEN=()
if command -v ninja >/dev/null 2>&1; then
  CMAKE_GEN=(-G Ninja)
fi

echo "== Convoy test-all (root: ${ROOT}) =="

echo "== C++ / GCC (g++-13) =="
cmake -S . -B build-gcc "${CMAKE_GEN[@]}" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_COMPILER=g++-13
cmake --build build-gcc -j"${JOBS}"
ctest --test-dir build-gcc --output-on-failure

if [[ "${TEST_ALL_SKIP_CLANG:-0}" == "1" ]]; then
  echo "== C++ / Clang: skipped (TEST_ALL_SKIP_CLANG=1; see CI cpp-clang job) =="
else
  echo "== C++ / Clang (clang++-18) =="
  cmake -S . -B build-clang "${CMAKE_GEN[@]}" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_CXX_COMPILER=clang++-18
  cmake --build build-clang -j"${JOBS}"
  ctest --test-dir build-clang --output-on-failure
fi

echo "== Rust (rust/convoy) =="
cd rust/convoy
cargo test
cargo clippy --all-targets -- -D warnings
cargo fmt --check

echo "== test-all: OK =="