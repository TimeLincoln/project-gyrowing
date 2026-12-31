#!/bin/sh
# Cross-build the Windows package on Linux (.github/workflows/windows.yml runs this).
#   build-windows.sh VERSION OUTPUT_DIR
#   LLVM_MINGW          llvm-mingw (ucrt) for Linux x86_64
#   LLVM_MINGW_WINDOWS  the same release for Windows x86_64 (goes in the package)
#   TRANSLATOR          translator.exe (PyInstaller of port/tools/recomp/recomp.py, built on Windows)
#   VULKAN_HEADERS      the include folder of Vulkan-Headers 1.4.309 or later (default /usr/include)
# No game file is needed or packed.
set -e
version=${1:?usage: build-windows.sh VERSION OUTPUT_DIR}
mkdir -p "${2:?usage: build-windows.sh VERSION OUTPUT_DIR}"; out=$(cd "$2" && pwd)
llvm=$(realpath "${LLVM_MINGW:?}"); cc=$(realpath "${LLVM_MINGW_WINDOWS:?}"); translator=$(realpath "${TRANSLATOR:?}")
vk=${VULKAN_HEADERS:-/usr/include}
cd "$(dirname "$0")/../.."
build=build/windows-release; rm -rf "$build"; mkdir -p "$build/winvk/include" "$build/winvk/lib"
sh port/packaging/stub-gen.sh "$build/stub-gen"
# the program loads Vulkan itself: the build needs only the headers and a library to name
cp -R "$vk/vulkan" "$vk/vk_video" "$build/winvk/include/"
"$llvm/bin/llvm-ar" rcs "$build/winvk/lib/libvulkan-1.a"
cmake -S port -B "$build/port" -G Ninja -DCMAKE_BUILD_TYPE=Release -DLLVM_MINGW="$llvm" \
    -DCMAKE_TOOLCHAIN_FILE="$PWD/port/packaging/windows-toolchain.cmake" -DGEN_DIR="$PWD/$build/stub-gen" \
    -DWWHD_VERSION="v$version" -DWWHD_GAME_RPX=PRJ_030.rpx -DWWHD_BUNDLED_DEPS=ON \
    -DVulkan_INCLUDE_DIR="$PWD/$build/winvk/include" -DVulkan_LIBRARY="$PWD/$build/winvk/lib/libvulkan-1.a" \
    > "$build/configure.log" 2>&1 || { tail -40 "$build/configure.log"; exit 1; }
# everything the program links, apart from the game's library
libs=$(ninja -C "$build/port" -t query starfoxzero.exe | sed -n '/input:/,/outputs:/p' | grep -E '\.(obj|res|o|a)$' | grep -vE 'gamecode|^ *\|\|' | sed 's/^ *| *//;s/^ *//')
ninja -C "$build/port" -j "${JOBS:-8}" $libs wwhd-extract.exe > "$build/build.log" 2>&1 ||
    { grep -E 'error|undefined' "$build/build.log" | head -20; tail -5 "$build/build.log"; exit 1; }
name=StarFoxZero-$version-windows-x64
rm -rf "$build/package"
python3 port/packaging/make_kit.py "$build/port" "$build/package/StarFoxZero" --version "$version" --llvm "$llvm" \
    --windows --gen "$build/stub-gen" --cc "$cc" --translator "$translator"
rm -f "$out/$name.zip"
(cd "$build/package" && python3 -m zipfile -c "$out/$name.zip" StarFoxZero)
ls -l "$out/$name.zip"
