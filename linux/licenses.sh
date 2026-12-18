#!/bin/bash
set -euo pipefail
out=AppDir/licenses
mkdir -p "$out/ubuntu"
cp -r notices/. "$out/"
cp native/LICENSE "$out/ps2-native-recomp.txt"
cp SDL2-2.32.10/LICENSE.txt "$out/SDL2.txt"
cp -rL /usr/share/common-licenses "$out/"
packages=(clang-15 libclang-common-15-dev lld-15 libclang-cpp15 libllvm15 libedit2 libxml2 libbsd0
          libmd0 libicu70 zlib1g libffi8 libtinfo6 liblzma5 libgcc-12-dev libstdc++-12-dev
          libstdc++6 libgcc-s1 libc6-dev libc6 linux-libc-dev libssl-dev libasound2-dev
          libdrm-dev libwayland-dev libx11-dev libdbus-1-dev libpulse-dev libudev-dev)
for pkg in "${packages[@]}"; do
    cp -L "/usr/share/doc/$pkg/copyright" "$out/ubuntu/$pkg.txt"
done
dpkg-query -W -f='${Package} ${Version} ${source:Package} ${source:Version}\n' "${packages[@]}" > "$out/ubuntu/packages.txt"
# This translation is not shipped. Omit its unrelated localization credit.
sed -i '/^Files: po\/zh_CN\.po$/,/^$/d' "$out/ubuntu/libpulse-dev.txt"
