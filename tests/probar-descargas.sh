#!/usr/bin/env bash
# Real download state machine and files in an isolated test directory.
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
c++ -std=c++11 -O0 -pthread -Itests/mock -Isrc -o "$tmp/flow" tests/download_flow.cpp \
    src/catalog.cpp src/store_catalog.cpp src/store_runtime.cpp src/store_activity.cpp \
    src/store_view.cpp src/package_verify.cpp src/sha256.cpp
cd "$tmp"
for mode in online offline new resume retained corrupt mismatch symlink absent replaced delete cancel multi legacy conflict queue stale memory ranking retry private custom batch external; do
    mkdir -p "$mode/build"
    (cd "$mode"; timeout 18s ../flow "$mode")
done
