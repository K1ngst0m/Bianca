# Build and test Bianca

[Home](README.md) · [Player guide](PLAY.md)

These commands run from the repository root or extracted source kit. The source launcher uses `./dq5 prepare`. The [prebuilt player](PLAY.md) uses `./dq5 --prepare` and has its own data directory.

To build player packages from a full checkout, follow the [Windows cross-build guide](https://github.com/K1ngst0m/Bianca/tree/main/windows) or [Linux packaging guide](https://github.com/K1ngst0m/Bianca/tree/main/linux). The commands below build a Linux copy for personal use.

## Dependencies

Use Linux x86-64 with a Vulkan driver. Install Bash, Git, curl, unzip, GNU coreutils, CMake, Ninja, a recent Clang with a C++20 standard library, Python 3.11+ with Pillow, glslangValidator with SPIR-V optimization, pkg-config and development packages for zlib, zstd, libavutil and SDL2.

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

After upgrading, repeat preparation for each language to rebuild its runtime menu. The first build downloads pinned dependencies and can take several minutes. You can retry after an interruption. The original disc is opened read-only. CHDs expand locally. Keep the ISO in place and repeat preparation if you move it. Each recognized disc gets a language shortcut after a full SHA-256 check.

Use `./dq5 prepare` once per disc. Choose a language below for the first launch. Later, `./dq5` follows the last windowed selection. Under **F1 → Language**, use Left or Right, then Enter to select the next launch or Esc to cancel. Save and quit normally. Each edition uses its own executable, resources and saves.

The source launcher uses registered files in place. To use the card import, language packs or English kana fallback in the [player guide](PLAY.md), build the packaged player from the full repository.

```sh
./dq5 --language ja --mode hd
./dq5 --language ja --mode 240p --crt-preset crt-guest-advanced
./dq5 --language zh --mode 240p --crt
./dq5 --language en --fullscreen
./dq5 --language ar --mode hd --wide
```

Run `./dq5 help` to see the full option list. Windowed play uses widescreen in supported scenes. Use `--compat` for 4:3. Press Tab to skip supported intros, Enter to confirm and F11 to toggle full screen.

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

Save at a church before changing builds. F5 snapshots depend on the build. Use `--resume` to open the latest one. If the card has changed since the snapshot or the saved card copy is missing, Bianca stops. Use `--resume --keep-current-card` only if you want to load that snapshot with your current card.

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

[ps2-native-recomp](https://github.com/exoteric33/ps2-native-recomp/tree/041bc897304148e6a39578b00655781008d6cdef) translates Emotion Engine code to C++. The runtime handles the IOP and devices. It can translate missing code during play, which may cause brief pauses. See the [runtime patch](tools/runtime.patch), [upstream license](tools/runtime.LICENSE) and [libchdr](https://github.com/rtissera/libchdr/tree/72db197125ab29f1ef3bec4066884ec0e10851c8) used by the disc probe.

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
