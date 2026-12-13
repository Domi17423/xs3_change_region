#!/usr/bin/env bash
#
# Build the two images and publish them into dist/ with a checksum file:
#   dist/x4c_change_region.bin, dist/x4pro_change_region.bin
#
#   tools/deliver.sh                 build + publish
#   tools/deliver.sh --no-build      publish the current .pio/build images
#   tools/deliver.sh --dry-run       print the plan, change nothing

set -uo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT="$(dirname "$HERE")"
DIST="$PROJECT/dist"
ENVS=(x4c x4pro)

build=1
dry=0
for arg in "$@"; do
    case "$arg" in
        --no-build) build=0 ;;
        --dry-run)  dry=1 ;;
        -h|--help)  sed -n '3,8p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) echo "deliver: unknown option '$arg'" >&2; exit 2 ;;
    esac
done

# Toolchain discovery: $PIO wins, then a project-local venv, then a PlatformIO
# install in the home directory, then whatever is on PATH. Publishing existing
# images needs none of it.
if (( ! build )); then
    :
elif [[ -n "${PIO:-}" && -x "${PIO}" ]]; then
    :
elif [[ -x "$PROJECT/.pio-venv/bin/pio" ]]; then
    PIO="$PROJECT/.pio-venv/bin/pio"
elif [[ -x "$HOME/.platformio/penv/bin/pio" ]]; then
    PIO="$HOME/.platformio/penv/bin/pio"
elif command -v pio >/dev/null; then
    PIO="$(command -v pio)"
else
    echo "deliver: no PlatformIO found (create .pio-venv or install pio)" >&2
    exit 1
fi

# Default core directory; pass PLATFORMIO_CORE_DIR to reuse an existing one.
if [[ -z "${PLATFORMIO_CORE_DIR:-}" && -d "$PROJECT/.pio-core" ]]; then
    export PLATFORMIO_CORE_DIR="$PROJECT/.pio-core"
fi

if ((build)); then
    echo "== building ${ENVS[*]} (core: ${PLATFORMIO_CORE_DIR:-default}) =="
    if ! "$PIO" run -d "$PROJECT"; then
        echo "deliver: build failed, nothing published" >&2
        exit 1
    fi
fi

for env in "${ENVS[@]}"; do
    img="$PROJECT/.pio/build/$env/firmware.bin"
    [[ -f "$img" ]] || { echo "deliver: missing $img" >&2; exit 1; }
    if grep -qaE '/home/|/projects/' "$img"; then
        echo "deliver: $img still embeds absolute build paths (stale .pio cache)" >&2
        exit 1
    fi
done

if ((dry)); then
    for env in "${ENVS[@]}"; do
        echo "  [dry-run] cp .pio/build/$env/firmware.bin dist/${env}_change_region.bin"
    done
    exit 0
fi

mkdir -p "$DIST"
for env in "${ENVS[@]}"; do
    out="$DIST/${env}_change_region.bin"
    cp -f "$PROJECT/.pio/build/$env/firmware.bin" "$out"
    echo "== $env -> $(basename "$out"): $(stat -c %s "$out") bytes =="
done

( cd "$DIST" && sha256sum *_change_region.bin > SHA256SUMS )
cat "$DIST/SHA256SUMS"
