#!/usr/bin/env bash
# Build the public-domain, read-only in-memory archive decoder.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
src=$(realpath "${1:?LZMA SDK directory}")/C
out=${2:?object directory}
mkdir -p "$out"
flags=(-O2 -fPIC -DNDEBUG "-ffile-prefix-map=$src=decoder" "-ffile-prefix-map=$here=extras")
cd "$out"
files=(Bcj2 Bra Bra86 BraIA64 CpuArch Delta Lzma2Dec LzmaDec Ppmd7 Ppmd7Dec
       7zCrc 7zCrcOpt 7zAlloc 7zArcIn 7zBuf 7zBuf2 7zDec 7zFile 7zStream)
for f in "${files[@]}"; do
    if [[ ! -e $f.o || $src/$f.c -nt $f.o || $here/codec.sh -nt $f.o ]]; then
        "${CC:-cc}" "${flags[@]}" -DZ7_EXTRACT_ONLY -DZ7_PPMD_SUPPORT -c "$src/$f.c" -o "$f.o"
    fi
done
"${CC:-cc}" "${flags[@]}" -I"$src/../.." -c "$here/decoders.c" -o decoders.o
