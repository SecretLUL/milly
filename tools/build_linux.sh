#!/usr/bin/env bash
# Builds Milly natively on Linux (client, server & tests).
# Usage:
#   ./tools/build_linux.sh [release|debug|asan|core] [--tests]
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TYPE="release"
RUN_TESTS=0

for arg in "$@"; do
    case "$arg" in
        release|debug|asan|core) TYPE="$arg" ;;
        --tests) RUN_TESTS=1 ;;
        -h|--help)
            echo "Usage: ./tools/build_linux.sh [release|debug|asan|core] [--tests]"
            echo "  release  Full Linux client, server & tests (default)"
            echo "  debug    Debug build with symbols"
            echo "  asan     Debug build with AddressSanitizer"
            echo "  core     Game core, server & tests only (no graphics/audio)"
            echo "  --tests  Run milly_tests immediately after building"
            exit 0
            ;;
        *)
            echo "Unknown option: $arg (see --help)" >&2
            exit 2
            ;;
    esac
done

for tool in cmake c++; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        echo "ERROR: '$tool' is missing. Please install C++ build tools first:" >&2
        echo "  Ubuntu/Debian: sudo apt install build-essential cmake ninja-build git libgl-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libcurl4-openssl-dev" >&2
        echo "  Fedora:        sudo dnf install gcc-c++ cmake ninja-build git mesa-libGL-devel libX11-devel libXrandr-devel libXinerama-devel libXcursor-devel libXi-devel libcurl-devel" >&2
        echo "  Arch:          sudo pacman -S base-devel cmake ninja git mesa libx11 libxrandr libxinerama libxcursor libxi curl" >&2
        exit 1
    fi
done

GENERATOR=()
if command -v ninja >/dev/null 2>&1; then
    GENERATOR=(-G Ninja)
fi

BUILD_DIR="$ROOT/build/linux-$TYPE"
CMAKE_ARGS=()

case "$TYPE" in
    release)
        CMAKE_ARGS=(-DCMAKE_BUILD_TYPE=Release -DMILLY_CORE_ONLY=OFF)
        ;;
    debug)
        CMAKE_ARGS=(-DCMAKE_BUILD_TYPE=Debug -DMILLY_CORE_ONLY=OFF)
        ;;
    asan)
        CMAKE_ARGS=(-DCMAKE_BUILD_TYPE=Debug -DMILLY_CORE_ONLY=OFF -DMILLY_ASAN=ON)
        ;;
    core)
        CMAKE_ARGS=(-DCMAKE_BUILD_TYPE=Release -DMILLY_CORE_ONLY=ON)
        ;;
esac

echo "==> Configuring Milly ($TYPE) in $BUILD_DIR ..."
cmake -S "$ROOT" -B "$BUILD_DIR" "${GENERATOR[@]}" "${CMAKE_ARGS[@]}"

JOBS="$(nproc 2>/dev/null || echo 4)"
echo "==> Building Milly ($TYPE) with $JOBS jobs ..."
cmake --build "$BUILD_DIR" -j "$JOBS"

if [[ "$TYPE" == "release" && -f "$BUILD_DIR/bin/milly" ]]; then
    cp "$BUILD_DIR/bin/milly" "$ROOT/Milly"
    chmod +x "$ROOT/Milly"
    echo "==> Done! Start game with: ./Milly"
elif [[ "$TYPE" != "core" && -f "$BUILD_DIR/bin/milly" ]]; then
    echo "==> Done! Start game with: $BUILD_DIR/bin/milly"
else
    echo "==> Done! Server: $BUILD_DIR/bin/milly_server"
fi

if [[ "$RUN_TESTS" -eq 1 && -x "$BUILD_DIR/bin/milly_tests" ]]; then
    echo "==> Running core tests ..."
    (cd "$ROOT" && "$BUILD_DIR/bin/milly_tests")
fi
