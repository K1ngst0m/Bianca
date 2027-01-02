#!/bin/bash
set -euo pipefail
name=DQ5-v0.5.0-Linux-x64
dest=${1:-release}
mkdir -p "$dest"
test ! -e AppDir/recompdata
test -x AppDir/libexec/picker
for item in companions.bft licenses/cartridge/{sources,LZMA,stb_image,cgltf}.txt fonts.bft licenses/ui-fonts.txt crt/{zfast-crt,crt-beans-fast-rgb,crt-beans-rgb,crt-guest-advanced}/chain.txt licenses/crt/source.tar.gz dq5 AppRun version recomplauncher.json PLAY.txt NOTICE licenses/ubuntu/packages.txt libexec/cxx libexec/chdunpack libexec/host.o libexec/rewards.hpp libexec/libps2runtime.a; do
    test -s "AppDir/$item"
done
if find AppDir \( -type l -o -iname '*.bmodel' -o -iname '*.nds' -o -iname '*.7z' -o -iname '*.bwords' -o -iname '*.bchat' -o -iname '*.btext' -o -iname '*.glb' -o -name '*.iso' -o -name '*.chd' -o -name '*.elf' -o -name '*.state' -o -name '*.ps2' -o -name 'unit_*.cpp' -o -name '*.sh' -o -name '*.py' \) -print | grep .; then exit 1; fi
tar --sort=name --owner=0 --group=0 --mtime=@0 -C AppDir -cf - . | zstd -T4 -5 -f -o "$dest/$name.tar.zst"
mksquashfs AppDir payload.sqfs -noappend -no-progress -all-root -comp zstd -Xcompression-level 8 -processors 4 -mkfs-time 0 -all-time 0
cat runtime payload.sqfs >"$dest/$name.AppImage"
chmod 755 "$dest/$name.AppImage"
chmod 644 "$dest/$name.tar.zst"
cd "$dest"
sha256sum "$name".{AppImage,tar.zst} >SHA256SUMS
