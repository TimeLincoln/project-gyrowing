#!/bin/sh
# Runs in the container (build-appimage.sh).
set -e
root=$(pwd); build=$1; out=$2; version=$3; jobs=$4; llvm=$5
log=$build/build.log
git config --global --add safe.directory "$root"
if ! { cmake -S port -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_C_COMPILER=clang-23 -DCMAKE_CXX_COMPILER=clang++-23 \
        -DCMAKE_AR=/usr/bin/llvm-ar-23 -DCMAKE_RANLIB=/usr/bin/llvm-ranlib-23 \
        -DWWHD_VERSION="v$version" -DGEN_DIR="$root/generated/port-gen" -DWWHD_GAME_RPX=PRJ_030.rpx -DWWHD_BUNDLED_DEPS=ON \
        -DCMAKE_EXE_LINKER_FLAGS="-fuse-ld=lld-23 -static-libstdc++ -static-libgcc" \
        -DCMAKE_BUILD_WITH_INSTALL_RPATH=ON '-DCMAKE_INSTALL_RPATH=$ORIGIN'; } > "$build/configure.log" 2>&1; then
    tail -40 "$build/configure.log"; exit 1
fi
cmake --build "$build" --target wwhd wwhd-extract --parallel "$jobs" > "$log" 2>&1 || { grep -E 'error|undefined' "$log" | head -20; tail -5 "$log"; exit 1; }
echo "built: $(objdump -T "$build/starfoxzero" | grep -oE 'GLIBC_[0-9.]+' | sort -Vu | tail -1)"

rm -rf "$build/translator"
pyinstaller --onefile --name translator --distpath "$build/translator" --workpath "$build/translator/work" \
    --specpath "$build/translator" --paths port/tools --paths port/tools/recomp \
    --add-data "$root/port/tools/recomp/hooks_sfz.txt:." port/tools/recomp/recomp.py > "$build/translator.log" 2>&1 \
    || { tail -20 "$build/translator.log"; exit 1; }

# The package holds the launcher and its kit (make_kit.py): nothing made from the game.
app=$build/AppDir
rm -rf "$app"
python3 port/packaging/make_kit.py "$build" "$app" --version "$version" --llvm "$llvm"
cp port/packaging/starfoxzero.desktop port/packaging/starfoxzero.svg "$app/"
ln -s launcher "$app/AppRun"
export ARCH=x86_64 VERSION="$version"
/appimagetool --appimage-extract-and-run --no-appstream "$app" "$out/StarFoxZero-$version-x86_64.AppImage" > "$build/package.log" 2>&1 \
    || { tail -20 "$build/package.log"; exit 1; }
ls -l "$out/StarFoxZero-$version-x86_64.AppImage"
