# HD game interface

The prebuilt players include the interface. Set **Aspect** and **UI layout** independently in F1. Compatibility keeps the original positions. It does not disable the new lettering.

## Source builds

On the build machine, install 7-Zip (the `7z` command), Python 3.11 or newer with Pillow and FreeType, Noto Sans Regular and Medium, Noto Sans Mono Regular and Noto Sans CJK Regular. Pillow must find `NotoSans-Regular.ttf`, `NotoSans-Medium.ttf`, `NotoSansMono-Regular.ttf` and `NotoSansCJK-Regular.ttc`. The tested versions are 2.015, 2.014 for Mono and 2.001 for CJK.

Run this once from the repository root after preparing the game. The Linux and Windows packaging scripts already run this step.

```sh
bash tools/ui-fonts.sh .local/run/hd-ui
./dq5 --mode hd --wide
```

The script downloads [Resource Han Rounded CN Medium v0.990](https://github.com/CyanoHao/Resource-Han-Rounded/releases/tag/v0.990) and checks the extracted file against its SHA-256 digest. For an offline build set `BIANCA_ROUNDED_FACE` to the path of `ResourceHanRoundedCN-Medium.ttf` before running it. See [font credits and licenses](../tools/ui-fonts.txt).

## How it works

The build generates a table of glyph masks from open fonts without reading a disc. The player matches the selected edition's font uploads in memory at startup. The WebGPU renderer uses these matches to draw text, borders, cursors and beveled page arrows at render resolution. Chinese messages use proportional spacing for Latin letters and numbers. Fixed columns keep party stats and save times aligned.

Unrecognized glyphs use the original drawing. Rare characters and names imported from a different language may still display incorrectly. Movies, painted textures and the host overlay keep their own artwork. To compare with the original game lettering, close the game, move `fonts.bft` out of the extracted player folder or source build's `.local/run/hd-ui` folder, and restart. Restore the file to turn HD lettering back on. No save conversion or disc rebuild is needed.
