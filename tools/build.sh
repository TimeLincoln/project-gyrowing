#!/bin/sh
# Build Star Fox Zero: translate the game's code, configure, compile -> build/sfz/starfoxzero.
# Needs the game under game/files. Runs under a memory cap where systemd is available.
set -e
cd "$(dirname "$0")/.."
cap() {
    if command -v systemd-run >/dev/null 2>&1; then
        systemd-run --user --scope -q -p MemoryMax=12G -p MemorySwapMax=0 choom -n 1000 -- "$@"
    else
        "$@"
    fi
}
RECOMP_GAME=sfz cap python3 -B port/tools/recomp/recomp.py game/files/code/PRJ_030.rpx generated/port-gen
cd port
cap cmake --preset sfz
cap cmake --build --preset sfz
