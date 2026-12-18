#!/bin/bash
# Build environment only. No shell in the player kit.
set -euo pipefail
out=AppDir/libexec
sys=$out/sysroot
lib=x86_64-linux-gnu
gcc=usr/lib/gcc/$lib/12
mkdir -p "$sys"/{usr/include/c++,usr/include/$lib/c++,usr/lib/$lib,lib/$lib,lib64,"$gcc"} "$out"/{resource,lib} AppDir/usr/lib
cp -L /usr/lib/llvm-15/bin/{clang++,ld.lld} "$out/"
cp -rL /usr/lib/llvm-15/lib/clang/15.0.7/include "$out/resource/"
# Restrict loose headers to libc. SDL development dependencies also install
# unrelated files here, with their own licenses and missing include trees.
dpkg-query -L libc6-dev | while IFS= read -r file; do
    if [[ $file =~ ^/usr/include/($lib/)?[^/]+\.h$ ]]; then
        cp -L "$file" "$sys$file"
    fi
done
cp -rL /usr/include/{asm-generic,linux,c++/12} "$sys/usr/include/"
mv "$sys/usr/include/12" "$sys/usr/include/c++/"
cp -rL /usr/include/$lib/{asm,bits,gnu,sys,c++/12} "$sys/usr/include/$lib/"
mv "$sys/usr/include/$lib/12" "$sys/usr/include/$lib/c++/"
cp -L /$gcc/{crt*.o,libgcc.a,libgcc_s.so,libstdc++.so} "$sys/$gcc/"
cp -L /usr/lib/$lib/{*crt*.o,libc_nonshared.a,libc.so,libm.so,libmvec.so.1,libpthread.a,libdl.a} "$sys/usr/lib/$lib/"
cp -L /lib/$lib/{libc.so.6,libm.so.6,libmvec.so.1,libgcc_s.so.1} "$sys/lib/$lib/"
cp -L /lib64/ld-linux-x86-64.so.2 "$sys/lib64/"
ldd "$out"/{clang++,ld.lld} |awk '/=> \//{print $3}' | sort -u | while read -r dep; do
    case "${dep##*/}" in libc.so.*|libm.so.*) continue;; esac
    cp -L "$dep" "$out/lib/"
done
cp -r native/runtime/include "$out/"
cp build/{eerecomp,vurecomp,chdunpack,libps2runtime.a} "$out/"
cp native/third_party/wgpu-native/lib/libwgpu_native.a "$out/"
clang++-15 -std=c++20 -O2 -static-libstdc++ -static-libgcc compiler.cpp -o "$out/cxx"
strip "$out"/{eerecomp,vurecomp,chdunpack,cxx}
