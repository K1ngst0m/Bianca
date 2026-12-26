#!/usr/bin/env bash
# Run in the isolated build directory set up by build.sh.
set -euo pipefail
root=$1
src="$root/windows"
llvm="$PWD/native/third_party/llvm-mingw/bin"
# Ask upstream CMake for host objects only. The player builds every game unit.
mkdir -p dummy
touch dummy/empty.cpp
cmake -S native -B build -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/win-x86_64-mingw.cmake \
    -DCMAKE_BUILD_TYPE=Release -DPS2_REQUIRE_SDL2=ON -DPS2_GENERATED="$PWD/dummy" \
    -DCMAKE_CXX_FLAGS="-ffp-contract=off -ffile-prefix-map=\"$PWD\"=."
mapfile -t host < <(ninja -C build -t targets all | sed -n 's/^\(CMakeFiles\/ps2run.dir\/host\/.*cpp.obj\):.*/\1/p')
test "${#host[@]}" -gt 0
ninja -C build -j8 chdunpack eerecomp vurecomp ps2runtime "${host[@]}"
bash "$src/toolchain.sh"
cp "$root/tools/rewards.hpp" Bianca/libexec/
cp "$root"/{config/keys.ini,shaders/display.wgsl,linux/version} "$src"/{PLAY.txt,NOTICE} Bianca/
sed 's|"{data}/game/play"|"{data}/game/play.exe"|' "$root/recomplauncher.json" > Bianca/recomplauncher.json
rsvg-convert -w 256 -h 256 "$root/linux/dq5.svg" > icon.png
magick icon.png -define icon:auto-resize=256,128,64,48,32,24,16 Bianca.ico
cp "$src/icon.rc" .
"$llvm/x86_64-w64-mingw32-windres" icon.rc -O coff -o Bianca/libexec/icon.o
CC="$llvm/x86_64-w64-mingw32-clang" bash "$root/extras/codec.sh" deps/sdk codec
"$llvm/x86_64-w64-mingw32-clang++" -I "$root" -Ideps -Ideps/sdk/C -ffile-prefix-map="$PWD"=. -ffile-prefix-map="$root"=. \
    -std=c++20 -O2 -static -s -municode -DDQ5_BUILD="$(cat Bianca/version)" -I "$root/pc" -I "$root/tools" "$root/linux/player.cpp" \
    codec/*.o Bianca/libexec/icon.o -lwinhttp -lbcrypt -lcomdlg32 -o Bianca/dq5.exe
