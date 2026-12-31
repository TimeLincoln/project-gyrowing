#!/bin/sh
# Build the Linux AppImage.  build-appimage.sh VERSION OUTPUT_DIR
# Needs podman, generated/port-gen (tools/build.sh makes it) and
#   LLVM_MINGW  an unpacked llvm-mingw for Linux x86_64 (its clang is what the player compiles with)
# Nothing of the game is packed: the launcher makes the program from the player's own copy. generated/ is only read,
# to configure the host build and to see which system headers and libraries the game's code needs.
set -e
version=${1:?usage: build-appimage.sh VERSION OUTPUT_DIR}
mkdir -p "${2:?usage: build-appimage.sh VERSION OUTPUT_DIR}"
out=$(cd "$2" && pwd)
root=$(cd "$(dirname "$0")/../.." && pwd)
build=${SFZ_APPIMAGE_BUILD:-$root/build/appimage}
mkdir -p "$build"
llvm=$(realpath "${LLVM_MINGW:?}")
podman build -q -t localhost/starfoxzero-build "$root/port/packaging" >/dev/null
podman run --rm --memory="${MEMORY:-12g}" --memory-swap="${MEMORY:-12g}" -v "$root:$root" -v "$build:$build" -v "$out:$out" \
    -v "$llvm:$llvm:ro" -w "$root" localhost/starfoxzero-build \
    sh port/packaging/inside.sh "$build" "$out" "$version" "${JOBS:-8}" "$llvm"
