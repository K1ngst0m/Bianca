#!/usr/bin/env bash
# Run only on the build machine. Each fetched archive or header is pinned.
set -euo pipefail
dest=$(realpath -m "$1")
license=$(realpath -m "$2")/cartridge
mkdir -p "$dest" "$license"
cd "$dest"
fetch() {
    local url=$1 file=$2 hash=$3
    if ! printf '%s  %s\n' "$hash" "$file" | sha256sum -c --status; then
        curl --proto '=https' --proto-redir '=https' -fLsS --retry 4 "$url" -o "$file.tmp"
        printf '%s  %s\n' "$hash" "$file.tmp" | sha256sum -c -
        mv "$file.tmp" "$file"
    fi
    printf '%s  %s\n' "$hash" "$url" >> "$license/sources.txt"
}
: > "$license/sources.txt"
fetch https://github.com/ip7z/7zip/releases/download/26.06/lzma2606.7z sdk.7z \
    1d9da340870b12712e9068be178a4436fbad785486b62aed6e2aa88ea1e3bb65
7z x -y -osdk sdk.7z 'C/*' 'DOC/lzma-sdk.txt' >/dev/null
fetch https://raw.githubusercontent.com/jkuhlmann/cgltf/85cd62382dfea638278962690cf515023f33ed00/cgltf.h cgltf.h \
    efb169dee911696b5d35fc8e3f7ea0c56d679debc529eba9ca6aa6443ba9d5e9
fetch https://raw.githubusercontent.com/nothings/stb/21866938dc8288aec83f31bb02e655a0d3847cd7/stb_image.h stb_image.h \
    dfc2aadda6295f67f677587773f25e5bf8c8ad427ed0db7c518525c91e72e020
sed -n '1,31p' sdk/DOC/lzma-sdk.txt | tr -d '\r' > "$license/LZMA.txt"
sed -n '/Copyright (c) 2010 Serge/,/ \*\//p; /Copyright (c) 2018-2021 Johannes/,/ \*\//p' cgltf.h > "$license/cgltf.txt"
sed -n '/Copyright (c) 2017 Sean/,/IN THE SOFTWARE\./p' stb_image.h > "$license/stb_image.txt"
