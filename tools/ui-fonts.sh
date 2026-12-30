#!/usr/bin/env bash
# Developer build only. No disc, translated executable or local profile is needed.
set -euo pipefail
src=$(cd "$(dirname "$0")" && pwd)
dest=${1:?expected output directory}
mkdir -p "$dest/licenses"
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
export XDG_DATA_HOME="$scratch"
if [[ -n "${BIANCA_FONT_DIR:-}" ]]; then
    ln -s "$(realpath "$BIANCA_FONT_DIR")" "$scratch/fonts"
fi
python3 -B "$src/font_sources.py"
font=${BIANCA_ROUNDED_FACE:-}
if [[ -z $font ]]; then
    curl -fLsS --retry 3 https://github.com/CyanoHao/Resource-Han-Rounded/releases/download/v0.990/RHR-CN-0.990.7z -o "$scratch/font.7z"
    7z e -y "-o$scratch" "$scratch/font.7z" -r ResourceHanRoundedCN-Medium.ttf
    font=$scratch/ResourceHanRoundedCN-Medium.ttf
fi
python3 -B "$src/hd_ui.py" "$font" "$dest/fonts.bft.new"
mv "$dest/fonts.bft.new" "$dest/fonts.bft"
python3 -B "$src/companion_fonts.py" "$dest/companions.bft.new"
mv "$dest/companions.bft.new" "$dest/companions.bft"
cp "$src/ui-fonts.txt" "$dest/licenses/"
