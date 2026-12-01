#!/usr/bin/env bash
# Baut Milly nativ unter Linux (Client, Server & Tests).
# Nutzung:
#   ./tools/build_linux.sh [release|debug|asan|kern] [--tests]
set -euo pipefail

WURZEL="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TYP="release"
MIT_TESTS=0

for arg in "$@"; do
    case "$arg" in
        release|debug|asan|kern) TYP="$arg" ;;
        --tests) MIT_TESTS=1 ;;
        -h|--hilfe|--help)
            echo "Nutzung: ./tools/build_linux.sh [release|debug|asan|kern] [--tests]"
            echo "  release  Vollständiger Linux-Client, Server & Tests (Standard)"
            echo "  debug    Debug-Build mit Symbolen"
            echo "  asan     Debug-Build mit AddressSanitizer"
            echo "  kern     Nur Spielkern, Server & Tests (ohne Grafik/Sound)"
            echo "  --tests  Führt nach dem Bau sofort milly_tests aus"
            exit 0
            ;;
        *)
            echo "Unbekannte Option: $arg (siehe --hilfe)" >&2
            exit 2
            ;;
    esac
done

for werkzeug in cmake c++; do
    if ! command -v "$werkzeug" >/dev/null 2>&1; then
        echo "FEHLER: '$werkzeug' fehlt. Bitte zuerst C++-Werkzeuge installieren:" >&2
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

BAU_ORDNER="$WURZEL/build/linux-$TYP"
CMAKE_ARGS=()

case "$TYP" in
    release)
        CMAKE_ARGS=(-DCMAKE_BUILD_TYPE=Release -DMILLY_CORE_ONLY=OFF)
        ;;
    debug)
        CMAKE_ARGS=(-DCMAKE_BUILD_TYPE=Debug -DMILLY_CORE_ONLY=OFF)
        ;;
    asan)
        CMAKE_ARGS=(-DCMAKE_BUILD_TYPE=Debug -DMILLY_CORE_ONLY=OFF -DMILLY_ASAN=ON)
        ;;
    kern)
        CMAKE_ARGS=(-DCMAKE_BUILD_TYPE=Release -DMILLY_CORE_ONLY=ON)
        ;;
esac

echo "==> Konfiguriere Milly ($TYP) in $BAU_ORDNER ..."
cmake -S "$WURZEL" -B "$BAU_ORDNER" "${GENERATOR[@]}" "${CMAKE_ARGS[@]}"

KERNE="$(nproc 2>/dev/null || echo 4)"
echo "==> Baue Milly ($TYP) mit $KERNE Kernen ..."
cmake --build "$BAU_ORDNER" -j "$KERNE"

if [[ "$TYP" == "release" && -f "$BAU_ORDNER/bin/milly" ]]; then
    cp "$BAU_ORDNER/bin/milly" "$WURZEL/Milly"
    chmod +x "$WURZEL/Milly"
    echo "==> Fertig! Spiel starten mit: ./Milly"
elif [[ "$TYP" != "kern" && -f "$BAU_ORDNER/bin/milly" ]]; then
    echo "==> Fertig! Spiel starten mit: $BAU_ORDNER/bin/milly"
else
    echo "==> Fertig! Server: $BAU_ORDNER/bin/milly_server"
fi

if [[ "$MIT_TESTS" -eq 1 && -x "$BAU_ORDNER/bin/milly_tests" ]]; then
    echo "==> Starte Kern-Tests ..."
    (cd "$WURZEL" && "$BAU_ORDNER/bin/milly_tests")
fi
