#!/usr/bin/env bash
# Build the NX-spaces Switch client on Linux or macOS with devkitPro.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
export DEVKITPRO="${DEVKITPRO:-/opt/devkitpro}"

if [ ! -f "$DEVKITPRO/libnx/switch_rules" ]; then
    echo "error: devkitPro was not found at $DEVKITPRO" >&2
    echo "Install devkitA64, libnx, switch-tools and the Switch portlibs (zlib, minizip)." >&2
    exit 1
fi

JOBS=1
if command -v nproc >/dev/null 2>&1; then
    JOBS="$(nproc)"
elif command -v sysctl >/dev/null 2>&1; then
    JOBS="$(sysctl -n hw.ncpu)"
fi

make -C "$ROOT/client" -j"$JOBS"
echo "Built: $ROOT/client/NX-spaces.nro"
