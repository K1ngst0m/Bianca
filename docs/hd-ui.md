# HD game interface

The prebuilt players include the interface. Set **Aspect** and **UI layout** independently in F1. Compatibility keeps the original positions. It does not disable the new lettering.

## Font Style

Build 51 includes **F1 → Picture → Font Style** at the title screen and in the field. Left or Right changes the lettering immediately. Choose Back or press Cancel to return in the field. Older profiles start in HD. A launcher choice or `--font-style hd` or `--font-style ds` takes precedence for that run. RecompLauncher’s **Last used** leaves the saved preference in effect.

HD and DS Style use the same advances, baselines, line breaks and reveal timing. The renderer selects coverage after positioning each glyph. DS Style samples each open-font mask on a 16 by 16 grid with two intermediate ink levels for fine strokes and dots. The original game selects which text to draw and when. Changing fonts requires no DS import, new game, disc conversion or recompilation.

## Source builds

On the build machine, install 7-Zip (the `7z` command), Python 3.11 or newer with a FreeType and libraqm enabled build of Pillow, Noto Sans Arabic Medium, Noto Sans Regular and Medium, Noto Sans Mono Regular and Noto Sans CJK Regular. Use the official Pillow wheel in a virtual environment if your system build lacks libraqm. Check with `python3 -c "from PIL import features; assert features.check('raqm')"`. Pillow must find `NotoSansArabic-Medium.ttf`, `NotoSans-Regular.ttf`, `NotoSans-Medium.ttf`, `NotoSansMono-Regular.ttf` and `NotoSansCJK-Regular.ttc`. The tested versions are 2.015, 2.014 for Mono and 2.001 for CJK.

Run this once from the repository root after preparing the game. The Linux and Windows packaging scripts already run this step.

```sh
bash tools/ui-fonts.sh .local/run/hd-ui
./dq5 --mode hd --wide
```

The script downloads [Resource Han Rounded CN Medium v0.990](https://github.com/CyanoHao/Resource-Han-Rounded/releases/tag/v0.990) and checks the extracted file against its SHA-256 digest. For an offline build set `BIANCA_ROUNDED_FACE` to the path of `ResourceHanRoundedCN-Medium.ttf` before running it. See [font credits and licenses](../tools/ui-fonts.txt).

## How it works

The build generates a table of glyph masks from open fonts without reading a disc. The player matches the selected edition's font uploads in memory at startup. The WebGPU renderer uses these matches to draw text, borders, cursors and beveled page arrows at render resolution. English dialogue uses the font's letter widths and a shared baseline while keeping the original line breaks. Rebuild the font bank and runtime together to update older English installations. Chinese messages use proportional spacing for Latin letters and numbers. Fixed columns keep party stats and save times aligned.

For the Arabic patch, the font builder shapes PC menus right to left before splitting them into tiles. Key names and numbers retain their own order. The disc already selects positional forms for game text. The renderer matches those forms directly, including aliases used by name entry. Each line uses a shared baseline and type size. The disc supplies the letter advances and line order. Rebuild both the font bank and runtime when upgrading from build 29. It reads the active resource archive, skipping the unused Japanese copy on the same disc.

Unrecognized glyphs use the original drawing. Rare characters and names imported from a different language may still display incorrectly. The dialogue log keeps a picture of a window containing an unmatched glyph so the line stays complete. A missing place-name glyph falls back to a printable character or a question mark. Movies, painted textures and saved screenshots keep their original artwork. To compare with the original game lettering, close the game, move `fonts.bft` out of the extracted player folder or source build's `.local/run/hd-ui` folder, and restart. Restore the file to turn HD lettering back on. No save conversion or disc rebuild is needed.

## Regression checks

After staging the runtime, run these from the repository root. Set `native` to the staged tree. Run the menu test again with `BIANCA_COMMAND_FONT` set to a generated `fonts.bft` and `DQ5_LANGUAGE` set to each of `ja`, `zh`, `en` and `ar`.

```sh
python3 -B -m unittest discover -s tools
c++ -std=c++20 -O2 -I"$native/runtime/include" -I"$native/runtime/src/gs/gpu" tools/test_figures.cpp -o "$native/figures"
c++ -std=c++20 -O2 -I"$native/host" -I"$native/runtime/include" tools/test_quickmenu.cpp "$native/host/quickmenu.cpp" -o "$native/menu"
c++ -std=c++20 -O2 tools/test_journal.cpp -o "$native/journal"
"$native/figures" && "$native/menu" && "$native/journal"
```

## Button hints

The HD renderer adapts recognized button references in the original text. It shows the primary keyboard binding, mouse binding or controller button used for that action. Pressing a button switches the hints, while small stick movements are ignored. PlayStation uses the original symbols. Xbox and Steam Deck use A/B/X/Y and LB/RB. Confirm and cancel hints follow your [button choice](../PLAY.md).

If Steam Input presents a PlayStation pad as an Xbox controller, set `DQ5_PROMPTS=ps`. The other overrides are `xbox` and `keyboard`. Leave it unset for automatic detection. Unknown keys and older font banks keep the original symbols. After updating a source checkout, rerun the font build above and prepare each installed language.
