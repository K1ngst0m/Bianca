#!/usr/bin/env bash
# Developer build on Linux. All player-side executables are native Windows x64.
set -euo pipefail
root=$(cd -- "$(dirname -- "$0")/.." && pwd -P)
src="$root/windows"
parent="${DQ5_BUILD_ROOT:-$root/.local/run/windows}"
mkdir -p "$parent"
parent=$(cd -- "$parent" && pwd -P)
job=$(mktemp -d "$parent/build-XXXXXXXX")
echo "Build directory: $job"
cd "$job"
mkdir -p Bianca/licenses/toolchain dummy
git init -q native
git -C native fetch --depth=1 https://github.com/exoteric33/ps2-native-recomp.git 041bc897304148e6a39578b00655781008d6cdef
git -C native checkout -q --detach FETCH_HEAD
git -C native apply "$root/tools/runtime.patch"
cp "$root/shaders/chain.hpp" "$root/shaders/skin.hpp" native/runtime/src/gs/gpu/
mkdir -p native/runtime/src/pc
cp "$root"/pc/*.hpp native/runtime/src/pc/
mkdir -p native/runtime/src/gs/models
cp "$root"/models/*.hpp native/runtime/src/gs/models/
# Never embed the developer's absolute path as a compiler fallback.
sed -i '/set_property(SOURCE runtime\/src\/live_build.cpp .*PS2_LIVE_DEFAULT_CXX/d' native/CMakeLists.txt
bash native/scripts/fetch_win_cross.sh
fetch() {
    curl -fsSL --retry 3 -o "$2" "$1"
    printf '%s  %s\n' "$3" "$2" | sha256sum -c -
}
fetch https://github.com/mstorsjo/llvm-mingw/releases/download/20260908/llvm-mingw-20260908-ucrt-x86_64.zip win.zip \
    1bcf74d06b724aeecaa6412ca85f5b26fb1da770e7cdcefa9263c9c5c3ad34b6
unzip -q win.zip
fetch https://codeload.github.com/mstorsjo/llvm-mingw/tar.gz/refs/tags/20260908 llvm.tgz \
    6409ef0f7278489698477dd008418b91b62245995c5e2f3c6b22500ef95d42e2
fetch https://codeload.github.com/mingw-w64/mingw-w64/tar.gz/9f55f4a2d3b9783dab76d9808be3d6279b99ec2a mingw.tgz \
    42b54413471ecedb316ea98bc681f0152cade9e93cc631751f8bfdc6ea46e245
fetch https://raw.githubusercontent.com/libffi/libffi/v3.4.7/LICENSE Bianca/licenses/toolchain/libffi.txt \
    67894089811f93fca47a76f85e017da6f8582d4ba0905963c6e0f1ad6df7a195
tar -xOf llvm.tgz llvm-mingw-20260908/LICENSE.txt > Bianca/licenses/toolchain/llvm-mingw.txt
tar -xzf mingw.tgz -C Bianca/licenses/toolchain --strip-components=1 --wildcards '*/COPYING*'
python3 -B "$root/linux/notices.py"
cp -r notices/{crates,objc2.txt,rust-std-*.txt,wgpu-*} Bianca/licenses/
cp native/LICENSE Bianca/licenses/ps2-native-recomp.txt
fetch https://raw.githubusercontent.com/libsdl-org/SDL/release-2.32.10/LICENSE.txt Bianca/licenses/SDL2.txt \
    97f35b302b361680ec1e891e95d2d52097bb95abff361434916d99dc1305f127
cp -rL /usr/share/common-licenses Bianca/licenses/
python3 -B "$root/shaders/upstream/fetch.py" slang
python3 -B "$root/tools/crt.py" slang Bianca/crt --notices Bianca/licenses/crt
bash "$root/tools/ui-fonts.sh" Bianca
bash "$src/assemble.sh" "$root"
python3 -B "$src/pack.py"
