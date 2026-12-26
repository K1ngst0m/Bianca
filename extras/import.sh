#!/bin/bash
# Developer checkout only. Portable distributions already contain the importer.
set -euo pipefail
src=$(cd -- "$(dirname -- "$0")" && pwd -P)
work="$src/../.local/run"
build="$work/build/cartridge"
mkdir -p "$build" "$work/hd-ui"
exec 9>"$build/lock"
flock 9
bin="$build/import"
for file in "$src"/*.{cpp,c,hpp,sh}; do
    if [[ ! -x "$bin" || "$file" -nt "$bin" ]]; then
        bash "$src/deps.sh" "$build/deps" "$build/licenses"
        bash "$src/codec.sh" "$build/deps/sdk" "$build/obj"
        "${CXX:-c++}" -std=c++20 -O2 -I"$build/deps" -I"$build/deps/sdk/C" \
            "$src/import.cpp" "$build"/obj/*.o -lcrypto -ldl -o "$bin.new"
        mv "$bin.new" "$bin"
        break
    fi
done
font="$work/hd-ui/companions.bft"
tools="$src/../tools"
if [[ ! -s "$font" || "$tools/companion_fonts.py" -nt "$font" || "$tools/arabic.py" -nt "$font" ||
      "$tools/han_codec.py" -nt "$font" ]]; then
    python3 -B "$tools/companion_fonts.py" "$font.new"
    mv "$font.new" "$font"
fi
exec "$bin" "$work" "$@"
