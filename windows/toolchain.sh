#!/usr/bin/env bash
# Copy the x64 driver, compiler and linker plus their self-contained headers and libraries.
set -euo pipefail
win=llvm-mingw-20260908-ucrt-x86_64
triple=x86_64-w64-mingw32
out=Bianca/libexec
mkdir -p "$out"/{bin,lib/clang/23/lib/windows,"$triple"/lib,host}
cp "$win"/bin/{clang++.exe,clang-23.exe,ld.lld.exe,libclang-cpp.dll,libLLVM-23.dll,libc++.dll,libunwind.dll,libffi-8.dll,libwinpthread-1.dll,x86_64-*.cfg,mingw32-common.cfg} "$out/bin/"
cp -r "$win/include" "$win/LICENSE.TXT" "$out/"
cp -r "$win/lib/clang/23/include" "$out/lib/clang/23/"
cp "$win/lib/clang/23/lib/windows/libclang_rt.builtins-x86_64.a" "$out/lib/clang/23/lib/windows/"
cp "$win/$triple"/lib/{*.o,lib{mingw32,mingwex,moldname,ucrt,msvcrt,kernel32,user32,advapi32,shell32,ntdll,gdi32,ws2_32,crypt32,bcrypt,winmm,userenv,synchronization,dinput8,dxguid,dxerr8,imm32,ole32,oleaut32,setupapi,version,uuid,winspool,comdlg32}.a,libc++*.a,libunwind*.a,libwinpthread*.a,libpthread*.a} "$out/$triple/lib/"
cp -r native/runtime/include "$out/host/"
cp build/{eerecomp,vurecomp,chdunpack}.exe build/libps2runtime.a native/third_party/sdl2/lib/libSDL2.a native/third_party/wgpu-native-win/lib/libwgpu_native.a "$out/"
cp build/CMakeFiles/ps2run.dir/host/*.cpp.obj "$out/host/"
native/third_party/llvm-mingw/bin/llvm-strip "$out"/*.exe
