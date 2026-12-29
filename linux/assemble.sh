#!/usr/bin/env bash
# Developer-side build, in an offline Ubuntu 22.04 container with no game inputs.
set -euo pipefail
export CPLUS_INCLUDE_PATH=/w
# Jammy libstdc++ lacks <format>. These two code generators use fmt instead.
sed -i 's|#include <format>|#define FMT_HEADER_ONLY\n#include <fmt/format.h>|;s/std::format(/fmt::format(/g' \
    native/recomp/{codegen,vurecomp_gen}.cpp
# Clang 15 needs explicit captures of structured bindings.
sed -i '/s.first == entry; }/s/\[\&\]/[entry=entry]/' native/recomp/vurecomp_gen.cpp
sed -i 's/wait_for(process, \[\&\] {/wait_for(process, [\&,\&process=process] {/' native/runtime/src/live_build.cpp
cmake -S native -B build -G Ninja -DCMAKE_CXX_COMPILER=clang++-15 -DCMAKE_BUILD_TYPE=Release -DPS2_REQUIRE_SDL2=ON
cmake --build build -j8 --target chdunpack eerecomp vurecomp ps2runtime
unset CPLUS_INCLUDE_PATH
bash toolchain.sh
cmake -S SDL2-2.32.10 -B sdl -G Ninja -DCMAKE_C_COMPILER=clang-15 -DCMAKE_CXX_COMPILER=clang++-15 \
    -DCMAKE_BUILD_TYPE=Release -DSDL_STATIC=OFF -DSDL_TEST=OFF -DSDL_TESTS=OFF -DSDL_WAYLAND=ON
cmake --build sdl -j8 --target SDL2
cp -L sdl/libSDL2-2.0.so.0 AppDir/usr/lib/
mkdir -p hostobj
printf '%s\n' main crash switch_file cpu_check profile window keymap quickmenu stretch |
  xargs -P6 -n1 sh -c 'clang++-15 -std=gnu++20 -O3 -DNDEBUG -DPS2_GPU -DPS2_WINDOW -DPS2_PROFILE \
    -I native/runtime/include -include /w/sdl/include-config-release/SDL2/SDL_config.h \
    -I SDL2-2.32.10/include -I sdl/include-config-release/SDL2 -c native/host/"$0".cpp -o hostobj/"$0".o'
ld.lld-15 -r hostobj/*.o -o AppDir/libexec/host.o
CC=clang-15 bash extras/codec.sh deps/sdk codec
clang++-15 -I. -iquote native/runtime/src/pc -Ideps -Ideps/sdk/C -std=c++20 -O2 -static-libgcc -static-libstdc++ -DDQ5_BUILD="$(cat AppDir/version)" player.cpp \
    codec/*.o /usr/lib/x86_64-linux-gnu/libcrypto.a -ldl -pthread -o AppDir/dq5
strip AppDir/dq5
cp AppDir/dq5 AppDir/AppRun
cp AppDir/dq5.svg AppDir/.DirIcon
clang++-15 -std=c++20 -O2 -static-libgcc -static-libstdc++ \
    -include /w/sdl/include-config-release/SDL2/SDL_config.h \
    -I SDL2-2.32.10/include -I sdl/include-config-release/SDL2 picker.cpp \
    AppDir/usr/lib/libSDL2-2.0.so.0 -Wl,-rpath,'$ORIGIN/../usr/lib' -o AppDir/libexec/picker
strip AppDir/libexec/picker
bash licenses.sh
bash pack.sh
