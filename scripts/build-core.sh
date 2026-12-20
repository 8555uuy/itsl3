#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cmake -S "$ROOT" -B "$ROOT/build-core" -G Ninja \
  -DITSL3_BUILD_APP=OFF -DITSL3_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build "$ROOT/build-core" --parallel
ctest --test-dir "$ROOT/build-core" --output-on-failure
