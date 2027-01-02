# HD game interface

The prebuilt players include the interface. Set **Aspect** and **UI layout** independently in F1. Compatibility keeps the original positions. It does not disable the new lettering.

## Font Style

Open **F1 → Picture → Text and interface → Font Style** at the title screen or in the field. Press Left or Right to preview and save your choice. Choose Back or press Cancel to return in the field. RecompLauncher’s **Last used** follows your profile. A specific launcher choice or command-line option overrides it for one run.

| Font Style | Command line | Appearance |
| --- | --- | --- |
| HD (default) | `--font-style hd` | Smooth open-font outlines |
| DS Font | `--font-style ds` | Native bitmap grids with separate small and dialogue Latin letters |

**Font Size** is saved independently of Font Style. Left and Right in Picture settings cycle through 85%, 100%, 110% and 120%. The title menu previews the size in the hint at the bottom. The field menu shows multipliers because the original font lacks a printable percent sign. RecompLauncher defaults to **Last used**. A command such as `./dq5 --language en --font-style ds --font-size 110` overrides both for one launch.

Latin dialogue, Party Chat and F10 share a body size for each font setting. The field renderer accounts for the difference between the 4:3 and widescreen grids. Inline Latin text keeps its original rows when shrinking so that scrolling lines retain their own spacing. The layout engine measures the requested size before drawing the first character. It wraps at word or CJK boundaries and can reduce the scale of an entire page to fit the three dialogue rows. The original message cursor, reveal order and save data are unchanged. Party Chat uses the available width beside the portrait and can add pages. F10 lays out recorded glyphs again at the current size. Fixed menu columns, battle messages and joined Arabic rows use their native positions with limited enlargement. Captured images and lettering painted into textures retain their original size.

| Language | HD | DS Font |
| --- | --- | --- |
| English and Spanish | Proportional Latin outlines | [Hand-drawn cells](../tools/ds_font.py) with accents, inverted marks and tabular numerals |
| Japanese | Japanese CJK outlines | Unifont-JP kana and kanji |
| Simplified Chinese | Resource Han Rounded | Unifont Han characters |
| Arabic | Noto Sans Arabic | Unifont positional forms and joined clusters |
| Korean | Korean CJK outlines | Unifont Hangul syllables |

These are open-font and original designs inspired by DS typography. They require no DS import. A missing alternate keeps the HD mask. Graphic symbols, pre-rendered tiles and painted text can keep their original artwork. Rebuild the font bank and prepare the player when upgrading a source checkout. Existing Party Chat scripts work without reimporting. See the [player guide](../PLAY.md#optional-ds-content) for the additional cabin conversation.

**Speaker name box** in Picture settings is independent of Font Style and Party Chat portraits. By default names appear inline. Turn it on for an attached name box when the dialogue identifies a speaker. The name appears on the right for Arabic. The attached box adds space above the body text. In Japanese, Chinese and Korean, the renderer removes the original two-space continuation indent and can join a short opening phrase with the next line. When new dialogue starts below older rows, the renderer preserves their scrolling positions. Repeated credits for the same speaker share one stationary name box. Different speakers keep their inline credits while the rows share a window. Dialogue history follows the same layout.

The game shader and PC panels share the [window profile](../pc/window_profile.hpp). Dimensions use original window units. The shader build substitutes the profile constants into the window fragment.

## Source builds

Install curl, 7-Zip (the `7z` command) and Python 3.11 or newer. The font build requires FreeType and libraqm in Pillow. In an activated virtual environment, the tested packages are installed with

```sh
python3 -m pip install Pillow==13.0.0 arabic-reshaper==3.1.0 python-bidi==0.6.12
python3 -c "from PIL import features; assert features.check('raqm')"
```

Run this once from the repository root after preparing the game. The Linux and Windows packaging scripts already run this step.

```sh
bash tools/ui-fonts.sh .local/run/hd-ui
./dq5 --mode hd --wide
```

The script downloads [Resource Han Rounded CN Medium v0.990](https://github.com/CyanoHao/Resource-Han-Rounded/releases/tag/v0.990) and checks the extracted file against its SHA-256 digest. Noto and Unifont inputs are pinned in [ui-fonts.lock](../tools/ui-fonts.lock). For an offline build set `BIANCA_ROUNDED_FACE` to the path of `ResourceHanRoundedCN-Medium.ttf` and `BIANCA_FONT_DIR` to a directory containing the other files under the names in that manifest. See [font credits and licenses](../tools/ui-fonts.txt).

## Layout and rendering

* [FontCatalog](../pc/font_catalog.hpp) validates the BFT1/BFT2 header and HD directory. BFT2 adds a directory of mapping IDs, offsets, advances, widths and heights, followed by row-aligned 1-bit grids. HD aliases can have independent bitmap designs. The host caches masks for menu lines and decodes Party Chat cells on demand. The GPU uploads only variants needed by the active edition.
* [TextDecoder and ParagraphLayout](../pc/text_layout.hpp) preserve source offsets, explicit breaks, word boundaries and continuation indents. Both advances and visible ink bounds enter the layout. A single Japanese word space targets half a cell after side bearings. A named CJK page can reclaim a short opening line when the next phrase fits. Word and punctuation boundaries constrain wrapping. Unsupported or oversized pages retain the native placement. Pagination and reveal timing stay with the game.
* [The dialogue adapter](../shaders/skin.hpp) matches the visible credit to a scenario page and caches its layout. The history viewer reuses the page and both pens to redraw letters after a style switch. Party Chat wraps Unicode independently of the portrait area. F1, save panels and history share the host glyph painter and frame profile.
* [The native adapter](../shaders/native_text.hpp) retains the game’s fixed menu and combat anchors, shake offsets, cursor columns and edition-specific spacing. [GameFont](../shaders/game_font.hpp) resolves the active disc’s aliases separately from paragraph layout.



The build generates a table of glyph masks from open fonts without reading a disc. The player matches the selected edition's font uploads in memory at startup. The WebGPU renderer uses these matches to draw text, borders, cursors and beveled page arrows at render resolution. English dialogue uses the font's letter widths and a shared baseline while keeping the original line breaks. Rebuild the font bank and runtime together to update older English installations. Chinese messages use proportional spacing for Latin letters and numbers. Fixed columns keep party stats and save times aligned.

For the Arabic patch, the font builder shapes PC menus right to left before splitting them into tiles. Key names and numbers retain their own order. The disc already selects positional forms for game text. The renderer matches those forms directly, including aliases used by name entry. Each line uses a shared baseline and type size. The disc supplies the letter advances and line order. Rebuild both the font bank and runtime when upgrading from build 29. It reads the active resource archive, skipping the unused Japanese copy on the same disc.

The Korean patch places 1,245 syllables on Japanese codes and draws them in narrower cells. [hangul_codec.py](../tools/hangul_codec.py) lists the characters and [korean.py](../tools/korean.py) holds the PC labels and sprite measurements. Menu syllables are packed as 16 by 20 samples while other symbols keep 24 by 24. The player matches both sizes. Lines wrap between words, using the patch's own word space.

Unrecognized glyphs use the original drawing. Rare characters and names imported from a different language may still display incorrectly. The dialogue log keeps a picture of a window containing an unmatched glyph so the line stays complete. A missing place-name glyph falls back to a printable character or a question mark. Movies, painted textures and saved screenshots keep their original artwork. To compare with the original game lettering, close the game, move `fonts.bft` out of the extracted player folder or source build's `.local/run/hd-ui` folder, and restart. Restore the file to turn HD lettering back on. No save conversion or disc rebuild is needed.

## Regression checks

After staging the runtime, run these from the repository root. Set `native` to the staged tree. Run the menu test again with `BIANCA_COMMAND_FONT` set to a generated `fonts.bft` and `DQ5_LANGUAGE` set to each of `ja`, `zh`, `en`, `es` and `ar`.

```sh
python3 -B -m unittest discover -s tools
python3 -B qa/typography.py .local/run/hd-ui/fonts.bft
c++ -std=c++20 -O2 tools/test_text_layout.cpp -o "$native/layout" && "$native/layout"
c++ -std=c++20 -O2 -I"$native/runtime/include" -I"$native/runtime/src/gs/gpu" tools/test_figures.cpp -o "$native/figures"
c++ -std=c++20 -O2 -I"$native/host" -I"$native/runtime/include" tools/test_quickmenu.cpp "$native/host/quickmenu.cpp" -o "$native/menu"
c++ -std=c++20 -O2 tools/test_journal.cpp -o "$native/journal"
"$native/figures" && "$native/menu" && "$native/journal"
```

### Local visual regression

Keep captures, private saves and discs outside the source kit. Start from a separate staged runtime with the normal player patches applied. Apply [the frame hold](../qa/typography-hold.patch) only to that disposable tree, then rebuild its player. For example, from the checkout root run `git apply --directory=.local/qa-native qa/typography-hold.patch` for a tree under `.local/qa-native`. Never ship the frame hold.

Use a local JSON record for each scene. It needs `id`, `lang`, an absolute `seed` path, an absolute target `frame` after the seed, and optionally a `card` path and a `keys` array of frame/button/duration strings accepted by `--press`. Use a matching player and disc for each edition. Keep input paths outside `/tmp` and `/run`. With bubblewrap, Sway, Xwayland, grim and a Vulkan driver installed, run

```sh
bash qa/typography-screen.sh .local/run/hd-ui/fonts.bft --cases "$case" \
  --player "$player" --disc "$iso" --styles raw hd ds --named
```

Pass `--font-size 85`, `--font-size 100`, `--font-size 110` or `--font-size 120` and use a separate output directory per size. The capture report checks that each pair used the same size.

The wrapper runs an isolated 1920 × 1080 display with dummy audio. Set `SIZE=1280x800` to change resolution. Omit `--named` for inline credits. The command records PNGs, logs, player and input hashes, frame numbers and dimensions in `.local/review/typography/runs`. A byte-identical pair calls for inspection. A map without any glyphs can legitimately stay unchanged. A difference alone cannot establish that text fits. Inspect long pages, small punctuation, word spacing, the lower margin and the name transition. Exercise F1, F10 and Party Chat interactively as well. Raw framebuffer dumps can bypass the host preferences.

For a full batch, run `python3 -B qa/typography_report.py "$out" --expected 280` on a directory of 70 HD/DS pairs per edition for Japanese, Chinese, English and Arabic. It verifies matched input, frame and player metadata, activation logs and image hashes, then reports the changed pixel count and bounds. Spanish uses its own replay routes and can be reported separately with the appropriate pair count.

The local 1080p baseline uses save panel 01-01 and night dialogue 02-02. Run `python3 -B qa/typography_metrics.py "$named" --inline "$inline"` with the two capture directories. It measures the Japanese word space and the name-to-body gap using visible ink. It samples the silver edge on the **inline** English window since the name tab covers the bright reference strip. The black reference has peak 169 and a half-height width of 11 pixels. The light and dark scene references are 187.5 and 178.1 on a 0–255 scale.

For an interactive history check, record the English 02-02 page, advance once, open F10 and save the display as `en-log-dson.png` with DS and the name box active. Repeat for `hdon` and `ds` (inline). Then capture the same page after changing styles in F1 before opening F10. Save these as `en-log-switched-hdon.png`, `en-log-switched-hd.png` and `en-log-switched-dson.png`, using the initial style in the filename. Pass `--history "$folder"` to the metrics script to check that the final visible letter pixels agree in both directions.

### Comparing player revisions

Use [the sampler](../qa/typography_sample.py) with the isolated QA builds described above. Each full round compares 40 pairs plus a configurable list of regression cases. The comparison holds the disc, font bank, snapshot, card, input and frame constant between revisions. A pixel difference highlights a change for review. Both revisions can share a defect.

The rotation covers five editions (`en`, `ja`, `zh`, `ar`, `es`). In each edition every round selects one case from each of eight pools and uses all eight combinations of HD or DS Font with 85%, 100%, 110% or 120%. Rotate after each run. Eight rounds schedule all 320 language, pool, font and size combinations. Sixteen schedule both name-box settings for each combination. These counts describe the plan. They do not establish how many distinct screens were captured or whether they were correct.

| Pool | Vary the material in the pool |
| --- | --- |
| `dialogue` | Named, anonymous, long, top and bottom dialogue |
| `choice` | Text with choices, prompts and cursor positions |
| `system` | System messages, title, naming and adventure log |
| `field` | Exploration menu, party stats, spells, destinations |
| `items` | Equipment, counts, item actions and comparisons |
| `command` | Battle commands, target selection and roster |
| `feedback` | Attack, damage, rewards, level up and status |
| `services` | Shops, inn, church and save dialogs |

Keep the input JSON and assets private. The top level has a shared `bank` path, `pinned` array and a record for each edition. Each record has `disc`, `baseline` and `candidate` paths, a `cases` object keyed by local scene ID and a `groups` object mapping each pool above to a nonempty array of IDs. Case records use the replay format above. The sampler supplies `id` and `lang`. For routes that need a DS library, set the edition's `companions` directory and the top-level `companion_font` path. A replay may set `max_encounters` to true. Here is one edition fragment showing the structure.

```json
{
  "bank": "/local/fonts.bft",
  "pinned": [["en", "scroll", "ds", 100, true]],
  "en": {
    "baseline": "/local/before/en",
    "candidate": "/local/after/en",
    "disc": "/local/en.iso",
    "cases": {
      "scroll": {"seed": "/local/birth/seed", "frame": 7484, "keys": ["7400:circle:6", "7460:circle:6"]},
      "night": {"seed": "/local/town/seed", "frame": 114459}
    },
    "groups": {"dialogue": ["night"]}
  }
}
```

A pinned entry specifies language, scene ID, style, size and whether to show the name box. Keep before, during and after frames for rolling text, repeated labels, mixed speakers and right-to-left scripts. Use `--focus` for only these cases. They never increase the rotation coverage. Include independent scenes in each pool, add new incidents to the pinned list, and keep some scenes outside the list for validation.

```sh
cfg=.local/type-sample/matrix.json
python3 -B qa/typography_sample.py "$cfg" --rotation 0 --plan
SIZE=1280x720 bash qa/typography-screen.sh --sample "$cfg" --rotation 0 --out .local/type-sample/r0
python3 -B qa/typography_sample.py --coverage .local/type-sample/r0
```

Use a new output directory per run. Open `index.html` and record `pass` or `fail` plus notes in `review.tsv`. Inspect changed and unchanged frames for row collisions, clipping, lost glyphs, missing or duplicated credits, direction, selection state and text inside the panel. Use `wrong-scene` for an incorrect scene or an unreadable frame so it cannot count toward coverage. A known missing glyph still fails visual review. Replay transitions in motion when still frames cannot establish continuity.

Pass multiple completed directories from the same build comparison to `--coverage`. The report lists pending decisions, failures, duplicate images and missing combinations. A nonzero exit flags incomplete reviews, failures or duplicates. Repeated candidate images cannot inflate coverage. Check `captured` and `reviewed_pass` separately. A clean sample covers its recorded frames only. Check F1, F10, Party Chat, other resolutions and physical devices separately.

### Checking translation separately

Font Style and DS English are independent. A snapshot with text already on screen retains the old dialogue. Start before the first interaction. The local ship replay uses a Japanese frame 8960 seed from the opening route and a US cartridge import. It checks the drawer message, both item prompts and the captain in order for both font styles. A missing lookup, disc fallback or different decision between styles fails the check.

```sh
bash qa/typography-screen.sh .local/run/hd-ui/fonts.bft --cases qa/ship-english.json \
  --ds-english .local/run/companions --seed "$ship_seed" --named \
  --out "$out" --player "$player" --disc "$iso"
python3 -B qa/typography_report.py "$out" --expected 1
```

The disc audit uses the live message formatter and return buffer on every field and system record. It checks all eight party contexts, including the additional pages in a single response. Empty slots and two character inventories contain no dialogue. Exclude these from the page count. A single untranslated record or a page count or size mismatch fails the check. The output only contains ordinal numbers, message IDs, DS keys and coverage masks.

After preparing the players and importing the US cartridge, run the following from the checkout.

```sh
cmake --build .local/run/build --target translation-check
for lang in ja en; do
  .local/run/build/translation-check "$lang" .local/run/companions/en.bwords \
    --disc "$(cat ".local/run/$lang.path")" > ".local/run/$lang.coverage" || exit 1
done
```

The cartridge is tried first for single pages and opening lines. Supplemental English is bound to a specific message ID and source fingerprint. The formatter copies validated substitutions and presentation cues from the local disc. When a page cannot be bound, the game retains the original block to keep the page cursor valid. Check menus, battle records and names in saved games separately.

For battle text, use a local v12 Japanese snapshot with the battle tables loaded. This checks the 357 populated records, item and skill labels, active monster names and supplemental display cells. It also checks that restoring the original labels leaves memory byte-identical. The tool reads the snapshot without writing to it.

```sh
BIANCA_TRANSLATION=ds-en DQ5_LANGUAGE=ja BIANCA_COMPANIONS="$PWD/.local/run/companions" \
  .local/run/build/translation-check --battle "$battle_snapshot"
```

For a local formatter audit, use matching private message exports for the reference and current versions. Each input row has a decimal message ID and the hex-encoded disc source bytes separated by whitespace. Compare the same export in the same order. The output records the row, message ID, DS key and an eight-bit mask for the four party sizes with and without the hero in front. A lost branch or changed mapped key on a previously supported row fails the comparison. Run once without the last argument to create the reference while building against the earlier checkout.

```sh
c++ -std=c++20 -O2 -I. -I"$native/runtime/include" qa/translation_coverage.cpp -o "$native/coverage"
"$native/coverage" ja .local/run/companions/en.bwords "$baseline" < "$rows" > "$current"
```

Run this separately for Japanese and English field and system text. Formatter coverage does not measure on-screen visibility, retained save names, menu widths or translation quality. Keep the local text exports and screenshots out of source control.

## Button hints

The HD renderer adapts recognized button references in the original text. It shows the primary keyboard binding, mouse binding or controller button used for that action. Pressing a button switches the hints, while small stick movements are ignored. PlayStation uses the original symbols. Xbox and Steam Deck use A/B/X/Y and LB/RB. Confirm and cancel hints follow your [button choice](../PLAY.md).

If Steam Input presents a PlayStation pad as an Xbox controller, set `DQ5_PROMPTS=ps`. The other overrides are `xbox` and `keyboard`. Leave it unset for automatic detection. Unknown keys and older font banks keep the original symbols. After updating a source checkout, rerun the font build above and prepare each installed language.
