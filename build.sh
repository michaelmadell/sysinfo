#!/usr/bin/env bash
set -euo pipefail

if [ "${1:-}" = "--container" ]; then
    docker build -t sysinfo-debian11 -f tools/docker/Dockerfile.debian11 .
    docker run --rm -v "$PWD":/src -w /src -e BUILD_DIR=build-linux-release sysinfo-debian11 ./build.sh
    exit 0
fi

BUILD_DIR="${BUILD_DIR:-build-linux}"
ENABLE_TESTING="${ENABLE_TESTING:-ON}"

GENERATOR_ARGS=()
if command -v ninja >/dev/null 2>&1; then
    GENERATOR_ARGS=(-G Ninja)
fi

cmake -S . -B "$BUILD_DIR" "${GENERATOR_ARGS[@]}" \
    -DCMAKE_BUILD_TYPE=Release \
    -DENABLE_TESTING="$ENABLE_TESTING"
cmake --build "$BUILD_DIR" --parallel "$(nproc)"
