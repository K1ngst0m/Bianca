# Build and test Bianca

[Home](README.md) · [Player guide](PLAY.md)

These commands run from the repository root or extracted source kit. The source launcher uses `./dq5 prepare`. The [prebuilt player](PLAY.md) uses `./dq5 --prepare` and has its own data directory.

To build player packages from a full checkout, follow the [Windows cross-build guide](https://github.com/K1ngst0m/Bianca/tree/main/windows) or [Linux packaging guide](https://github.com/K1ngst0m/Bianca/tree/main/linux). The commands below build a Linux copy for personal use.

## Dependencies

Use Linux x86-64 with a Vulkan driver. Install Bash, Git, curl, unzip, GNU coreutils, CMake, Ninja, a recent Clang with a C++20 standard library, Python 3.11+ with Pillow, arabic-reshaper and python-bidi, glslangValidator with SPIR-V optimization, pkg-config and development packages for zlib, zstd, libavutil and SDL2.

See [HD interface build requirements](docs/hd-ui.md) for the fonts and the optional offline build.

## First run

Extract the source kit into a writable folder you plan to keep. Replace the example path with your PS2 ISO or CHD.

```sh
./dq5 doctor
./dq5 prepare "path/to/Dragon Quest V.iso"
bash tools/ui-fonts.sh .local/run/hd-ui
./dq5 list
./dq5
```

After upgrading, repeat preparation for each language. The launcher checks the build version, disc and executable before play. If preparation is incomplete, you can still inspect the disc and manage card backups. The first build downloads pinned dependencies and can take several minutes. You can retry after an interruption. The original disc is opened read-only. CHDs expand locally. Keep the ISO in place and repeat preparation if you move it. Each recognized disc gets a language shortcut after a full SHA-256 check.

Use `./dq5 prepare` once per disc. Choose a language below for the first launch. Later, `./dq5` follows the last windowed selection. Under **F1 → Language**, use Left or Right, then Enter to select the next launch or Esc to cancel. Save and quit normally. Each edition uses its own executable, resources and saves.

The source launcher uses registered files in place. To use the in-game progress manager, card import, language packs or English kana fallback in the [player guide](PLAY.md), build the packaged player from the full repository.

```sh
./dq5 --language ja --mode hd
./dq5 --language ja --mode 240p --crt-preset crt-guest-advanced
./dq5 --language zh --mode 240p --crt
./dq5 --language en --fullscreen
./dq5 --language ar --mode hd --wide
./dq5 --language it --mode native --fps 120
```

Run `./dq5 help` to see the full option list. Windowed play uses widescreen in supported scenes. Use `--compat` for 4:3. Press Tab to skip supported intros, Enter to confirm and F11 to toggle full screen.

## Optional DS content

Use [the player guide](PLAY.md#optional-ds-content) for the portable builds. In a source checkout, prepare your PS2 disc, then install a C++20 compiler, OpenSSL and curl development headers, 7-Zip, Fontconfig, Noto Sans CJK JP, Noto Sans Arabic and Pillow. The first build fetches the pinned [decoder sources](extras/deps.sh). The same C++ importer runs on both platforms.

```sh
./dq5 import-ds "path/to/cartridge.nds"
./dq5
```

Use `--art=DIR --offline` with a [local art checkout](PLAY.md#optional-ds-content) to avoid an art download. Add either version once. The Japanese cartridge supplies Japanese and the US cartridge supplies English, Spanish and Japanese. Use `./dq5 --translation ds-en` with a Japanese or English PS2 disc to try [DS English](PLAY.md#ds-english). All six PS2 editions use the same built-in response map. A Japanese PS2 disc is only required to play the Japanese PS2 edition. [Chinese and Arabic text packs](docs/companion-text.md) can override individual pages.

Choose **New adventure** to pick a story for that log. **Classic** keeps the PS2 story. **Remaster** adds Party Chat and extra scenes from the DS edition. Both keep the PC display and gameplay options. You can cancel before naming the hero. Once saved, the choice stays with that adventure, including copies.

Rebuild the font table for Italian accents and the new settings labels. Reimport the cartridge to create the optional `items.bicons` alongside existing libraries. Save files need no conversion.

Without a DS library the game skips this question. Older logs keep the original story unless you already married Debora in an earlier build. Keep the library installed to continue an enhanced adventure.

- **Party Chat** — Press **T** or click the **left stick** while walking. Try it after talking to a villager. Confirm to advance, or cancel to close. The active party, location, time and story affect who responds. Some DS events have no matching trigger and the party may stay quiet.
- **First meeting** — Look for Debora on the ship and at the gathering in Mostroferrato. Talk to her upstairs as the story progresses. If you imported a cartridge before build 39, repeat the import once to add the new scenes.
- **Proposal** — After returning the Water Ring, walk up to Debora, Flora (Nera) or Bianca and use Talk. Debora stands on the far left. You can back out at either question and talk to someone else.
- **Saves** — Keep a separate log before proposing if you want to try another path. New logs record your choice of spouse independently of her name. Older logs still use Debora's original name to recognize her.

Debora has her own proposal, wedding dialogue and family scenes. Her portrait, party chat, growth, spells and equipment rules come from the cartridge. The children inherit her hair color. Revisit her family after the wedding. Special costumes use [the original animated rig](pc/bride.hpp). Scenes without a matching DS event keep the PS2 script.

For custom field models, run `./dq5 import-debora FOLDER` with both `Debora-Young.glb` and `Debora-Adult.glb`. Use a painted, unlit mesh on the [21 named joints](docs/model-mods.md), one embedded PNG, vertex colors and inverse binds, Y up and +Z forward. Both ages follow their own in-game actors. Only the childhood and adult field outfits change. Back up custom models before reimporting. Import the cartridge again to restore the default pair.

The importer reads verified dumps and writes private files under `.local/run/companions/`. Keep those files local. To choose a library explicitly, set `BIANCA_DS` to its absolute path. This example pairs English Party Chat with the Japanese game.

```sh
BIANCA_DS="$PWD/.local/run/companions/en.bchat" ./dq5 --language ja
```

For a custom font or a standalone output file, see `python3 tools/import_ds.py --help`.

## Character models

After updating an older checkout, run `./dq5 prepare` with your disc once to build the new runtime. Put your [v1 model](docs/model-mods.md) in `.local/run/mods/models/active.bmodel` and run `./dq5 --models`. Use `./dq5 --model summer` to select `summer.bmodel` instead. Omit both flags to disable the replacement.

Run the author and runtime checks without a disc or GPU.

```sh
python3 -B tools/test_model_pack.py
mkdir -p .local/run
c++ -std=c++20 tools/test_model_loader.cpp -o .local/run/test-model-loader
.local/run/test-model-loader
```

## CRT compilation

Preparation verifies the [pinned shader sources](shaders/upstream/README.md), then compiles each vertex and fragment stage to SPIR-V. WebGPU runs these passes on the same device as the game. To check the conversion independently without a disc, run these commands.

```sh
python3 -B shaders/upstream/fetch.py .local/run/slang
python3 -B tools/crt.py .local/run/slang .local/run/crt
```

The converter fixes the upstream parameters at their defaults. Guest uses two feedback buffers and two mipmap chains. Its optional color LUTs are disabled by default and omitted from the player. The shader compiler is only needed at build time.

## Source profiles

Startup reports the disc hash, executable hash and profile path. The default is `.local/run/player/<disc SHA-256>/`. Use `--profile .local/run/player2` for separate progress. The launcher locks the profile and keeps verified, deduplicated backups of an existing `card.ps2`.

Quick saves stay in `states/` inside the profile across builds. Use `--resume` to open the latest F5 snapshot. If the card has changed since the snapshot or the saved card copy is missing, Bianca shows a warning and skips the automatic load. Use `--resume --keep-current-card` only if you want to load that snapshot with your current card.

To restore a memory card, exit the game and list its backups.

```sh
./dq5 --language ja --list-backups
./dq5 --language ja --restore-card SHA256
```

Replace `SHA256` with the 64-character hash of a record marked `"verified": true`. Use the same language, profile and mods for both commands. Restoration backs up the current card and replaces **all slots**. Reopen the game and load normally. If the current card has an unexpected size, the launcher stops. Preserve the damaged file separately before attempting recovery.

If a snapshot from an early build loses title music or stalls during the port dialogue, restart and load a church save. The launcher sets `PS2_SPU2_KON_LATE=1`. Set this variable when running `ps2run` directly as well.

## Build in stages

```sh
cmake -S . -B .local/run/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build .local/run/build --target disc-probe
python3 -B tools/build.py --disc "path/to/Dragon Quest V.iso" -j 8
```

If you already have the libchdr sources, add `-DFETCHCONTENT_SOURCE_DIR_LIBCHDR="$PWD/.local/run/libchdr"` to the first command. Inspect the boot ELF and file table with `./dq5 --disc "path/to/disc.iso" --probe`. Omit `--probe` to launch a prepared disc.

[ps2-native-recomp](https://github.com/exoteric33/ps2-native-recomp/tree/041bc897304148e6a39578b00655781008d6cdef) translates the Emotion Engine code and the VU1 graphics programs from your disc to C++ during setup. The [vector program reader](tools/vector_programs.hpp) follows the upload table in the verified boot file, including alternate programs that share vector memory. The player links these programs into the executable. Playing requires no compiler or cache of native code. GPU drivers may still compile shaders. The runtime handles the IOP and devices. See the [runtime patch](tools/runtime.patch), [upstream license](tools/runtime.LICENSE) and [libchdr](https://github.com/rtissera/libchdr/tree/72db197125ab29f1ef3bec4066884ec0e10851c8) used by the disc probe.

Generated code and executables live under `.local/run/ports/<ELF SHA-256>/`. Keep discs, generated files, cards, captures and logs private.

## Replay a short input sequence

```sh
out=$(mktemp -d .local/run/replay-XXXXXX)
printf '0 start down\n8 start up\n250 start down\n258 start up\n410 down down\n416 down up\n426 confirm down\n432 confirm up\n' >"$out/input.txt"
./dq5 --language ja --headless --offset 900 --frames 496 \
  --replay "$out/input.txt" --capture "$out/name.bmp" \
  >"$out/events.jsonl" 2>"$out/runtime.log"
```

This should reach name entry on the Japanese edition. The game starts with 900 neutral refreshes and runs another 496. Each input line contains a zero-based relative frame, action and `down` or `up`. The absolute sample number is the offset plus the relative frame plus one. Confirm maps to Circle and cancel maps to Cross.

Headless mode defaults to a fresh profile and a fixed clock of 1000000000. Check that the JSONL `stopped` event reaches the requested endpoint with reason `frame limit reached`. The final `capture` record includes dimensions and a hash. Add `--trace` for system calls and IOP activity.

## Check widescreen rendering

Press F5 with a command window visible and exit. Use a trusted native v12 snapshot matching the selected edition and scene. Scene names are `field`, `world` and `battle`.

```sh
python3 -B tools/check_display.py ja battle "path/to/quick.state"
```

The tool compares two nine-frame runs. It checks camera projection, menu and glyph positions, textures and clipping. Add `--effects` to check a snapshot just before a hit or spell with visible sprites.

To test a prepared Linux player, point the tool at the extracted program, its data directory and an existing private scratch directory. The tool reads the original disc copy and snapshot and writes the test runs separately.

```sh
python3 -B tools/check_display.py ja battle "path/to/quick.state" \
  --player "path/to/player" --data "path/to/recompdata" --scratch "path/to/scratch"
```
