#!/bin/sh
# Cross-build the Windows test package.  LLVM_MINGW=<llvm-mingw for Linux> build-windows.sh
# Needs generated/port-gen. The program holds the game's translated code: not for distribution.
set -e
: "${LLVM_MINGW:?set LLVM_MINGW to an unpacked llvm-mingw (ucrt, for Linux x86_64)}"
cd "$(dirname "$0")/../.."
# the program loads Vulkan itself: the build needs only the headers and a library to name
mkdir -p build/winvk/include build/winvk/lib
cp -rf /usr/include/vulkan /usr/include/vk_video build/winvk/include/
"$LLVM_MINGW/bin/llvm-ar" rcs build/winvk/lib/libvulkan-1.a
cmake -S port -B build/windows -G Ninja -DCMAKE_BUILD_TYPE=Release -DLLVM_MINGW="$LLVM_MINGW" \
    -DCMAKE_TOOLCHAIN_FILE="$PWD/port/packaging/windows-toolchain.cmake" -DGEN_DIR="$PWD/generated/port-gen" \
    -DWWHD_GAME_RPX=PRJ_030.rpx -DWWHD_BUNDLED_DEPS=ON -DVulkan_INCLUDE_DIR="$PWD/build/winvk/include" \
    -DVulkan_LIBRARY="$PWD/build/winvk/lib/libvulkan-1.a" > build/windows-configure.log
cmake --build build/windows --target wwhd wwhd-extract -j "${JOBS:-8}" > build/windows-build.log 2>&1 ||
    { grep -E 'error:|undefined' build/windows-build.log | head -20; exit 1; }
out=builds/windows; dir=$out/StarFoxZero-test; rm -rf "$dir"; mkdir -p "$dir"
cp -f build/windows/starfoxzero.exe build/windows/wwhd-extract.exe build/windows/_deps/sdl3-build/SDL3.dll \
    "$LLVM_MINGW/x86_64-w64-mingw32/bin/libc++.dll" "$LLVM_MINGW/x86_64-w64-mingw32/bin/libunwind.dll" \
    port/packaging/play.bat "$dir/"
rm -f "$out/StarFoxZero-test-win64.zip"
(cd $out && python3 -m zipfile -c StarFoxZero-test-win64.zip StarFoxZero-test)
ls -l $out/StarFoxZero-test-win64.zip
