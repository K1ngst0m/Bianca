# Build the Linux x86-64 player

See [HD interface build requirements](../docs/hd-ui.md) for the fonts and the optional offline build.

Run these commands from the repository root. You need Linux x86-64, Docker, Git, Bash, curl, unzip, GNU tar, coreutils, diff, zstd and glslangValidator with SPIR-V optimization and Python 3.11+ with jsonschema, Pillow, arabic-reshaper and python-bidi. No disc or BIOS is needed. The build downloads dependencies, notices and the manifest schema before compiling in a container with networking disabled.

```sh
linux/build.sh
python3 -B linux/audit.py .local/run/rl/build-XXXXXXXX/release
```

Replace the example directory with the path printed at the end of the build. Set `DQ5_BUILD_ROOT` before building to use another drive.

The tar.zst archive and AppImage come from the same AppDir. Keep both with their `SHA256SUMS` file. Independent builds may differ because of Ubuntu package updates and compiler build IDs.

The audit extracts both formats and compares their contents. It checks private paths, component notices, native entry points, rejected inputs and backup scope. It also compiles, links and runs a small program using the bundled compiler and headers with system tools removed from the search path.

## Check upgrades

Add `--previous "path/to/old-data"` to the audit command to test an upgrade. Use a trusted, closed test profile and allow space for a disc copy and build cache. The audit copies only `game/` and `saves/` into a temporary folder. It rejects an invalid input, checks that setup is incomplete, prepares from the retained ISO and repeats setup. It checks card and settings hashes, the executable hash and modification time, and stale completion markers.

Also test the [client workflow](../PLAY.md). Confirm that the client offers a rebuild after an incompatible update and retains the game page settings.

Bump [version](version) when changing runtime, host or translation code compiled into `game/play`. Update `prepare.done` in the [manifest](../recomplauncher.json) at the same time. The launcher checks `ready-65`, `library-65`, `disc.iso` and `play` in `{data}/game`. The first disc stays in that directory. Other discs have their own subdirectories with separate players and markers. Setup writes `library-65` only after all retained editions are ready. Documentation and compatible launcher changes can keep the existing version. Preserve setting IDs and choice order.

Under the library lock, setup moves replaced files into `game/.setup-undo`. A failed install restores all affected editions. After a process interruption the next launch of this version restores them before reading language choices. Renaming the log to `.setup-undo.done` commits the library. Cleanup can resume independently. The log never includes a card or snapshot.

Run `c++ -std=c++20 tools/test_setup_transaction.cpp -o /tmp/check-setup && /tmp/check-setup` from the repository root to exercise interrupted updates. The Linux test exits before and after each replacement.

## Check CRT filters

The game page retains the original Off and Hyllian choices at indices 0 and 1. The next four choices select [compiled presets](../shaders/upstream/README.md). The player includes shader sources, conversion instructions and notices under `licenses/crt/`.

Run `./dq5 --mode 240p --crt-preset crt-guest-advanced` in a prepared installation. Check for WebGPU and a 12-pass chain in the game log. Open F1, select CRT and move left to compare Beans RGB (11 passes), Beans Fast RGB (3), zfast (1) and Hyllian. F3 should toggle the same choice inside and outside the menu. Test a window resize and return to play. The interface should remain sharp. If a compiled preset is unavailable, check the log for the Hyllian fallback.

## Check the world map

In a 1920×1080 window, start with Widescreen and open the world map with Square (Q by default) while travelling outdoors. The map and feather cursor should match the 4:3 view, with 240 black pixels on each side. Close the map and check that the scenery fills the window again. Use F1 → Aspect → Compatibility 4:3 to compare the fallback. Repeat with Retro 240p and CRT enabled.

For a frame comparison, use the [Japanese replay](../qa/README.md) at 1126668 (outdoors) and 1127019 (map). Compare the actual window, since the internal frame buffer does not include the presentation viewport.

## Optional DS input

A clean US or Japanese cartridge is optional. So is the Japanese one with its Korean patch. See [player instructions](../PLAY.md#optional-ds-content). Install libcurl development headers on the build host. The Linux launcher uses the system libcurl for optional art downloads only. The SDK, cgltf and stb_image source revisions are pinned in [deps.sh](../extras/deps.sh). The archive reader operates in memory.

## Identify inputs

The manifest lists measured file sizes and CRC32 values for the client's disc picker. The bundled reader expands CHDs locally. The player identifies the edition by [full logical disc SHA-256](../tools/sources.py). A filename or serial alone cannot distinguish the editions.

| Edition | Format | Bytes | CRC32 |
| --- | --- | ---: | --- |
| Japanese | ISO | 2549121024 | f86ffca5 |
| English v1.2 DQ | ISO | 2654199808 | d36dcc95 |
| Arabic patch | ISO | 3931742208 | d1962d29 |
| Italian v1.3 | ISO | 2550650880 | 76e495be |
| Spanish v1.0.2 | ISO | 2654175232 | 563d7a24 |
| Korean patch v1.3 | ISO | 2549626880 | 21c23d07 |
| Chinese patch | ISO | 2558394368 | 78f86839 |
| Chinese patch | CHD | 1216148756 | 7267dbea |

Keep `.chd` in the input label. RecompLauncher 0.95.0-beta.2 checks that text before accepting a compressed disc. See the [SDK guide](https://recomplauncher.com/sdk-files/guide.md), [ADD-SUPPORT](https://github.com/elripalda/RecompLauncher/blob/main/docs/ADD-SUPPORT.md) and [format 1 schema](https://recomplauncher.com/schema/recomplauncher.json).

See [NOTICE](NOTICE) for credits and [component sources](SOURCES.md) for the exact build dependencies. The player includes Ubuntu source package versions in `licenses/ubuntu/packages.txt`. For Retro and CRT checks, confirm that the game log reports WebGPU presentation. SDL fallback does not run the display filter.

## Existing Steam Deck shortcut

For the Bianca installation under `~/Games/Bianca`, install [deck-launch.sh](deck-launch.sh) as `bin/recomplauncher`. The existing `bin/steam-recomplauncher` shortcut can keep its Steam ID and artwork. The script uses the unpacked `recomplauncher/dq5` and its sibling `version` file first, then tries the v0.5.0, v0.4.4, v0.4.3, v0.4.2, v0.4.1, v0.3.3, v0.3.2 and v0.3.1 AppImages and finally the v0.3.0 AppImage. All use `recomplauncher/recompdata`. With no arguments, it starts fullscreen in HD with R3 battle speed available. Explicit arguments replace those defaults. The script clears inherited launcher data routing and rejects a second `--data` argument.

Keep the complete AppImage. Its mounted `version`, executable, shaders, libraries and offline compiler must stay together. Copying a single `dq5` executable over a different extracted package produces a player/toolchain mismatch. After updating the package, use `bin/recomplauncher --prepare` while the game is closed to rebuild retained editions and regenerate their verified completion markers. Preserve the existing saves and caches. Avoid editing a marker to claim another build is installed.

Run `python3 -B tools/test_deck_launch.py` from the repository root to test the shortcut with a substitute executable. Device acceptance also requires starting the existing Bianca Steam shortcut, checking the live window owner and capturing the physical display with `gamescopectl screenshot`.
