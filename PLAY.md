# Bianca player guide

[Home](README.md) · [Build from source](BUILD.md)

Bianca v0.5.0 (runtime 63) adds Italian v1.3, DS item icons, battle portraits, continuous menu audio and frame rates above 60 FPS. When updating, replace the full package and rebuild from your retained disc. In RecompLauncher, run **Set Up** again.

## What you need

Use Windows x64 or Linux x86-64 (Ubuntu 22.04 or newer) with a working Vulkan driver and at least 5 GB free per language. The Windows build has been tested under Wine 11.23 on Linux only. Both builds include an offline compiler. You provide the PS2 game as an ISO or DVD CHD.

Use the original Japanese disc or a supported English v1.2 DQ, Chinese, Arabic, Korean v1.3, [Italian v1.3](PLAY.md#italian-v13) or [Spanish v1.0.2](https://alexen64bits.com/traduccion-dragon-quest-v.html) translation. Setup checks the [SHA-256 of the full disc](tools/sources.py) after expanding any CHD. The edition determines the language. Each edition has its own memory card.

## Download the player

Get [v0.5.0](https://github.com/K1ngst0m/Bianca/releases/tag/v0.5.0). Extract the full Windows ZIP or Linux tar.zst into an empty folder. Keep the tools and license folders together with the program.

**Windows** · Double-click `dq5.exe`. Choose your disc when prompted and leave the console open during setup. The game opens automatically. Double-click again to play. For options, open PowerShell in the extracted folder. Replace `./dq5` in the examples with `.\dq5.exe`. To change discs or prepare manually, run

```powershell
.\dq5.exe --prepare --game="D:\Games\Dragon Quest V.iso"
.\dq5.exe --mode hd --wide --exp 2 --gold 2 --game-speed 2
```

**Linux and Steam Deck** · Open `dq5` in Desktop Mode and choose your disc. If KDialog and Zenity are unavailable, Bianca opens its own file browser. For the AppImage, make it executable first. To unpack it, use

```sh
chmod +x DQ5-v0.5.0-Linux-x64.AppImage
./DQ5-v0.5.0-Linux-x64.AppImage --appimage-extract
```

The extracted AppImage works without FUSE. Use the resulting `squashfs-root` directory just like the extracted tar.zst. The source archive on GitHub uses [different build commands](BUILD.md).

## Journey log

While exploring, press **G** or choose **Settings → Quick saves → Journey log**. Use Left and Right to turn pages, Confirm to filter and Cancel to return. Classic and Remaster both use the current adventure, including older saves.

- **Monsters** lists encounters the game remembers. Filter for companions in your care, including those at the depot. Rates are base chances for loot and first recruitment. Story, battle conditions and boosts still apply.
- **Places** shows known locations. The gold squares show explored terrain in that realm. Filter to see map markers.
- **Treasure chests** groups confirmed records by location. Filter for unopened chests. Locked entries are separate. Some earlier visits, special containers and former companions cannot be reconstructed. There is no completion percentage.

## Optional DS content

You can keep playing with just the PS2 disc. To add Party Chat and extra scenes, select your US or Japanese DS game at first launch. Use a clean `.nds` file or a `.7z` archive containing one DS game. One PS2 disc is enough. Apply the Spanish patch to the original Japanese PS2 image before setup.

| Your PS2 disc | Japanese DS game | US DS game |
| --- | --- | --- |
| Japanese | Japanese | Japanese or DS English |
| English v1.2 DQ | Japanese additions | English additions or DS English |
| Spanish v1.0.2 | Japanese additions | Spanish additions |
| Italian v1.3 | Japanese additions | English additions |
| Chinese, Arabic or Korean | Japanese additions | English additions |

With no cartridge, the disc translation works on its own. The US cartridge lacks one Spanish reply, which uses English. Local text packs can translate the additions for Chinese, Arabic and Korean.

Choose **New adventure → Classic** for the original story or **Remaster** for DS content. The choice stays with that adventure. While walking, press **T** or click the **left stick** to hear from your party. Hold it for a moment to pick someone, including a companion in the wagon where it can follow. Picking a speaker does not change the formation. Dim entries cannot answer right now. Try again after speaking to someone. Portraits are off by default. Turn them on in **Picture → Portraits and icons → Party Chat portraits**.

**Item icons and portraits.** Import your DS game again if you imported it before runtime 63. In **Picture** at the title screen, choose **DS item icons** or **Battle portraits**. In the field, open **Picture → Portraits and icons** for the same choices. Both default to off and work independently of Party Chat portraits. Battle portraits have no border by default. Turn on **Portrait frame** in the same menu to add a silver border and dark background to each battle portrait. The game matches the item names on inventory, shop, equipment and sorting lists. Unmatched rows and missing artwork keep the original display. The importer stores the artwork locally in the companions folder.

**Opening voyage.** In Remaster, return to the deluxe cabin after the sisters board and before going ashore. You can speak to each sister. If you imported DS content with v0.4.2 or earlier, repeat the import once to add the cabin dialogue. DS English can also use the full English script from an existing US import. Keep your current adventure log.

**Add it later** by dropping the DS file onto `dq5.exe`, launching `./dq5 --import-ds`, or using **Game Settings → Change** in RecompLauncher. On Steam Deck, run the command in Desktop Mode or set `--import-ds` as a launch option once. Remove that option before playing. Use the same data folder for setup and play.

```sh
./dq5 --prepare --game="disc.iso" --ds="game.nds"
./dq5 --import-ds "game.7z"
./dq5 --import-ds "game.nds" --offline --art="Bianca-Assets"
```

Both games stay on your device. The first import downloads two small, verified model files from [Bianca-Assets](https://github.com/K1ngst0m/Bianca-Assets/tree/122ff6f9517a05d748b8435eb4e322fa28bd7cae). For offline setup, extract [this art archive](https://github.com/K1ngst0m/Bianca-Assets/archive/122ff6f9517a05d748b8435eb4e322fa28bd7cae.zip) and point `--art` at its root. For offline art in RecompLauncher, run `./dq5 --data="recompdata" --offline --art="Bianca-Assets"` from the extracted player folder before Set Up. Use `dq5.exe` on Windows. No Python is needed.

**Keep your saves.** Back up the data folder before an upgrade. If the expansion is missing or damaged, reimport the DS game into the same data folder. Existing expanded logs stay protected. Classic logs remain playable. Translation authors can add [Chinese, Arabic or Korean companion text](docs/companion-text.md).

### DS English

Import your US cartridge and launch the Japanese or English PS2 edition. In the standalone player, open **Settings → Language & keys → Story text** at the title, choose **DS English** or **Disc text**, then quit and relaunch. On Steam Deck, leave Launch Options empty and use the same shortcut each time so the game finds the same data folder. No terminal is needed. If the US import is missing, check that you opened the same library you used for setup.

RecompLauncher uses its own **Translation** choice. Explicit launch options override the saved choice for one session. On Windows use `dq5.exe`.

```sh
./dq5 --language ja --translation ds-en
./dq5 --language en --translation ds-en
```

Both Classic and Remaster use your local DS data for matched dialogue, names, items, spells and menu labels. Supplemental English covers PS2-specific dialogue, system prompts, additional pages, battle messages and commands. Font Style changes the lettering independently of the translation. Saved names and text already visible in a snapshot keep their original spelling. Unrecognized changes to the disc can leave the original text in place. Use `--translation original` for a single session with disc text.

## Play through RecompLauncher

1. Keep the extracted player folder somewhere writable. The launcher stores your game and saves there.
2. In **Library**, choose **Bring Your Recomps** or **Add a Recomp**. Pick the extracted folder and add **Bianca (Dragon Quest V PS2)**. The launcher needs its public catalog for this step. These steps use 0.95.0-beta.2 on Linux.
3. Open **Game Settings → Insert It**. Select your PS2 disc and choose **Next**. Under **Add-ons**, choose your optional DS copy or leave it empty. Click **Set Up**. Bianca keeps a private ISO and compiles the game locally. When setup finishes, choose **Play**.
4. The launcher remembers your display, battle speed button, boosts, language and mod choices. To add a language, select **Game Settings → Change**, pick another supported disc and choose **Set Up**. Switch between installed languages without rebuilding.

Use the **Saves** tab to back up and restore regular and resource mod cards. The launcher excludes discs, caches and F5 snapshots. To copy your cards manually, quit the game and choose **Game Settings → Open Saves Folder**.

Before upgrading, quit and back up the entire `recompdata` folder. Keep it in place while replacing the player files. If you see **Build It Again**, use the retained ISO. Select the original disc again if the copy is missing or damaged. You can retry interrupted setup.

## Play without a launcher

In the extracted player folder, replace the example path with your disc. You can also replace `./dq5` with the executable AppImage path in both commands.

```sh
./dq5 --prepare --game="path/to/Dragon Quest V.iso"
./dq5 --mode hd --wide
```

Run `./dq5` to play again, or `./dq5 --mode 240i --crt` for interlaced Retro mode. After an update, `./dq5 --prepare` rebuilds from the retained copy if necessary. See `./dq5 --help` for all options.

## Languages

Keep the same data folder when upgrading. Quit, back it up and run `./dq5 --prepare` once to rebuild from the retained disc. Add other languages with **Change → Set Up** or repeat setup with each disc. Allow 5 GB per language. No game data or translations are included.

```sh
./dq5 --prepare --game="path/to/another.iso"
./dq5 --list-languages
./dq5 --language en
```

- Use `ja` for Japanese, `zh` for Chinese, `en` for English, `ar` for Arabic, `es` for Spanish, `it` for Italian or `ko` for Korean. Starting with `./dq5` remembers the last choice. Switching installed languages needs no disc prompt or compilation.
- In **F1 → Language**, use Left or Right, then Enter to choose the next launch. Esc cancels before confirmation. Save at a church and quit normally. Your running session stays open until you quit. On Windows, confirming a missing language prompts for its disc next time you double-click `dq5.exe`.
- In RecompLauncher, choose **Language → Last used (F1)** or pin a language in Game Settings. A pinned language takes precedence over F1.

### Italian v1.3

Apply [Bottega Pixel v1.3](https://www.bottegapixel.it/dragon-quest-v/) to your original Japanese ISO following the patch README. Prepare the resulting disc (2,550,650,880 bytes, CRC32 `76e495be`) and select `it`. The disc supplies the Italian story, menus and battle text. Bianca’s extra settings use English.

While walking, hold Select and press L1 to toggle random encounters or R1 to cycle the patch’s combined EXP and gold multiplier. At 2× or 3× the patch takes priority over both Bianca reward settings. Return it to 1× to resume your separate settings. Turn encounters back on in the patch to use Bianca’s encounter rate. The patch resets its shortcuts to the defaults at cold boot.

### Bring a card across once

Every language has its own card, mods and quick saves. Always keep a backup. To try the same adventure in a second language, quit and **prepare the destination without playing it yet**. Run this example to copy the Japanese card to English. For a launcher installation, add `--data="path/to/recompdata"` pointing at that installation.

```sh
./dq5 --language en --import-card-from ja
./dq5 --language en --kana
```

Import is experimental. Confirm the warning about missing characters before copying. For unattended imports only, add `--accept-name-loss`. It copies all adventure logs once and refuses a destination with a card or backups. No quick saves are copied. The two cards progress independently. Load normally and save to a new slot. Names and locations can be missing or truncated. Keep snapshots with the disc and profile that made them.

Optional **Japanese names in English, Spanish or Italian** (`--kana`) uses your installed Japanese disc to fill missing kana in the selected font. It keeps the selected card, uses separate snapshots and needs room for one extra ISO. Disable mods first. Chinese place names can still display incorrectly. Turn it off to use the original font.

### Local language packs

For a small translation, create `languages/x-example/` in the player data folder. Put the [base disc SHA-256](tools/sources.py) alone in `base.sha256`. Under `DATA/`, match the original case, paths and byte lengths. Supported entries are `MAP/`, `FIELD/`, `FONT/dq5.msf`, `FONT/system.msd`, `BTL/btldata.dat` and `EVENTFLAG/flaglist.tbl`. Pack IDs begin with `x-` and use up to 16 lowercase ASCII letters, digits or hyphens in total.

Select the pack through F1 or `./dq5 --language x-example`. Keep mods and the kana option off. Each pack version gets its own card and cache. Select the original language to return. This format cannot replace an executable or resize resources. Use the corresponding full disc for the supported Chinese and English translations.

## Main menu

Select an adventure log directly. Bianca handles the memory card slot for you.

- **Resume adventure** picks up your last session when Autosave is on and a session is available. Otherwise it opens your latest adventure log. **Choose a log** always opens the books on your card. Use Left and Right to turn pages.
- **New adventure** is selected on an empty card. Finish naming the hero to save in the first unused book. **Settings → New adventures** lets you set stereo or mono, music, effects and text speed for new adventures. Existing logs keep their own settings.
- **Manage logs** in the packaged player lets you back up progress, switch profiles, change mods and adjust menu readability. To delete a book, select **Delete an adventure log**. Confirm in the game. Bianca backs up the whole card before deletion and cancels if that fails. See **Protect your progress** below to restore it.
- At a church, choose the book directly and confirm any overwrite. Card slots are automatic.
- **F1 → Main menu** asks before discarding unsaved progress. **Quit game** saves your session before closing when Autosave is on. The opening plays normally. Press Start or Tab to skip when available.

## Controls

The first time you reach the main menu with a controller, press your preferred confirm button twice. Choose A or B on Xbox and Steam Deck, or Cross or Circle on PlayStation. Press the other button to start over. The choice applies across languages. Keyboard and mouse bindings stay the same.

Two controller options are off by default. Find them under **Settings → Controls → Controller options**.

- **Invert right stick X** reverses horizontal camera input. Vertical input and keyboard and mouse controls stay the same.
- **Quick interaction** lets you talk, examine or pick up objects with your chosen confirm button while exploring. Press Y or Triangle to open the menu. Dialogue, menus and battles keep their usual controls.

**Picked the wrong button?** Press Y or Triangle on the main menu. You can also use **Settings → Controls → Controller options → Confirm button**. Press Y or Triangle to leave without saving. [Button hints](docs/hd-ui.md) follow your choice.

Press **F1** or **Select + Start** to open Settings, including during a battle or a scripted scene. Select **Controls**. In the field, **Plan → Settings** opens the same menu directly. Choose **Sound** for the original volume and stereo controls. Use the arrows or D-pad to navigate, confirm to enter a window, and cancel to go back one level. These are the default bindings.

| In game | Keyboard and mouse | Controller |
| --- | --- | --- |
| Move or navigate | WASD or arrows | Left stick or D-pad |
| Confirm | Enter, E, Space or left click | B / Circle |
| Cancel | Esc, Backspace or right click | A / Cross |
| Square and Triangle | Q and R or side buttons | X and Y |
| Start | Tab or middle click | Start |
| Select | M | Back |
| L1 and R1 | Z and C | Left and right bumpers |
| Toggle the selected CRT filter | F3 | — |
| Zoom in / out | Hold = / − or scroll up / down | Hold Select and tilt the right stick up / down |
| Return to saved zoom | 0 | Select + press the right stick |
| Speed up battles | Hold F4 | Hold R3 with `--r3-speed` |
| Open field settings | F1 | Hold Select and press Start |

### Change controls

Under **Controls**, select Game controls, Zoom controls, Adventure, Shortcuts or Menu controls. Choose an action to see its keyboard, mouse and controller inputs. Select an existing symbol to replace it or **+** to add another. Press Delete or the top face button to remove one entry. Clear binding removes all inputs for the action.

- Press a key, click a button, scroll, tilt a stick or squeeze a trigger. For a combination, hold a keyboard modifier, controller button or trigger before the second input. Release a button by itself to assign it alone. Esc or Guide cancels recording. Use Left Shift + Esc to assign Esc.
- An occupied input opens a choice to swap the two assignments, replace the old one or go back. Shortcuts with a held modifier take priority. Menu directions and confirm/cancel follow their game controls until edited separately. Select **Follow game controls** to link them again.
- If you cannot navigate, hold **Ctrl + Shift + F1** or **Select + Start** for two seconds. The recovery window uses fixed arrow keys or D-pad directions, Enter or either bottom/right face button, and Esc to go back. Choose Restore controls, then select Confirm. This does not change your adventure.
- Layouts are shared across languages and saves. The installed player stores `controls.ini` in its data directory. Source builds use the player directory or the root supplied to `--profile`. The first launch imports existing bindings and zoom options. If several customized layouts differ, choose one. The originals remain available under **Controls → Import layout**. Use `--keys FILE` for an independent editable copy of a layout.

Battle speed targets 2×, including command selection and results. Streamed music plays at normal speed. Sound effects keep their pitch when you speed up the game. Releasing the button, leaving battle or losing window focus ends the temporary speed boost. Enabling R3 reserves the first controller's stick button and its keyboard binding for speed. Headless replays ignore this shortcut.

## Quick saves and dialogue

Rebuild the [HD menu fonts](docs/hd-ui.md) with `bash tools/ui-fonts.sh .local/run/hd-ui` and run [prepare](BUILD.md) again when upgrading a source checkout.

| Action | Keyboard | Controller |
| --- | --- | --- |
| Save in one of five slots | F6 | Back + left bumper |
| Load a manual or automatic save | F7 | Back + right bumper |
| Review dialogue | F10 | Back + Y / Triangle |
| Reveal this page without advancing | Hold Left Ctrl | Hold R2 / RT |

- **Quick saves** and **Dialogue log** are also in **Plan → Settings**. Choose a record by picture, location and local time. Confirm again to overwrite or load it. F7 also works at the title screen. A custom key binding takes priority over the keyboard shortcuts.
- **Last session** records where you stopped when you close the game normally during play with Autosave on. It has its own row in F7. If saving fails, the game stays open. Fix the problem and retry, or turn off Autosave to quit without saving. A crash, forced shutdown or loss of power can still cost progress since the last save.
- **Autosave** starts on. After changing areas or leaving a battle, Bianca waits for the field to settle and rotates through three separate slots. Turn it off in **Quick saves** or **Boosts**. F5 and F8 still use their own snapshots.
- **Quick saves carry over across updates** for the same disc and profile. Loading a record never rolls back the adventure logs on your card. If it has changed, choose the same slot again within six seconds to confirm.
- **Dialogue speed** under **Boosts** changes letter reveal independently of game speed. Choose 1×, 2×, 4× or Instant. Scripted pauses and page turns remain. The log keeps up to 32 completed message pages in memory. Use Left and Right to browse. Loading a snapshot clears the log.
- **Menu audio** keeps the soundtrack and ambient sounds playing while Party Chat, Journey Log or a quick-save browser pauses the adventure.
- **Picture** switches HD, 240p, 240i and frame rate while playing. Custom shader templates keep their original display mode. Picture, boosts, dialogue speed and autosave choices are saved in `preferences.ini` beside your bindings. Changing a launch setting replaces its saved override. Language and resource changes still take effect on the next launch.

## Boosts

Open **F1 → Boosts**, then use Left and Right. EXP, Gold and Game speed each range from 1× (default) to 8×. RecompLauncher remembers the values on the game page. Bianca remembers in-game changes until you change the corresponding launch setting.

- **EXP** (`--exp 2`) and **Gold** (`--gold 3`) multiply rewards from won battles before the game awards them. Change these before the final hit. Turning boosts off keeps rewards you already earned.
- **Game speed** (`--game-speed 2`) speeds up travel, dialogue, menus inside the game and battles. Streamed music stays at normal speed. Actual speed depends on your PC. F4 and optional R3 never stack with this setting.

### Random encounters, drops and recruitment

In **Boosts**, set each chance independently to **Off**, **0.25×**, **0.5×**, **1×** (original), **2×**, **4×**, **8×**, **16×** or **100%** (shown as **MAX** in the field). This example halves encounter chances, doubles drop chances and guarantees eligible recruitment rolls.

```sh
./dq5 --encounter-rate 0.5 --drop-rate 2 --recruit-rate max
```

Use `0` for Off and `max` for 100%. Multipliers apply per roll, capped at 100%. The minimum walking distance, scripted battles, guaranteed items and recruitment requirements still apply. Choose rates before entering battle.

## Protect your progress

You can update without a new church save. On first play, Bianca copies your latest F5 save and the newest record in each manual and automatic slot from the old cache. It leaves the originals in place. Start each profile you use before clearing an old cache. If a record can't be read, the game warns you. Try the version that created it or restore a backup. A missing DS expansion can be reimported.

If setup stops during an upgrade, reopen the same new player with the same data folder. It restores the previous players and receipts before retrying setup. If the disk is full, free space first. Leave the game folder and old cache intact during recovery.

### Move to another PC or Steam Deck

In the packaged player, open **Manage logs** at the title screen. Confirming a change reloads the title. Cancel before confirming to leave everything as it was.

1. Choose **Export to Transfers**. Copy the entire new folder from [your data directory](PLAY.md#where-saves-live) to `Transfers/` on the other device. Keep the folder name intact. Times are UTC.
2. Prepare the same disc language and any DS content or resource mods you used. Choose **Import a copy**. Check the preview and confirm. A church save alone has no screenshot.
3. The copy opens in a new profile. **Switch profile** returns to `main` or another copy. Progress stays separate. Keep your original files until you have played the copy.

For a local backup, use **Back up progress** and **Restore a copy**. Restoring also keeps the previous profile. Backups take disk space and stay on this device. Keep an exported copy elsewhere in case of drive failure.

**Readability** lets you enlarge menu text, darken menu windows and reduce cursor flashing. These preferences apply to PC menus for the current language.

### Command-line transfer to an empty profile

After quitting, export one profile to a **new folder**. Copy the whole folder privately. On the other device, prepare the same disc and optional DS content, then import **before first play**. Use the same language and mod options on both devices. Use `dq5.exe` on Windows and add `--data PATH` for a custom or RecompLauncher library.

```sh
./dq5 --language en --export-progress MyJourney
./dq5 --language en --import-progress MyJourney
```

The folder includes the card, newest F5 save, five manual slots, three autosaves and the last session when present. It excludes games, mods, bindings and older backups. Only import your own trusted files. A checksum catches incomplete copies. An existing destination with progress is never merged or replaced. Keep the original until you have loaded the copy. These commands require the packaged player from v0.3.0 or later. For older builds, copy both `saves/` and `snapshots/` to a fresh installation. RecompLauncher card backups alone exclude snapshots.

### Where saves live

The player checks these locations in order. The first one set wins.

1. `RECOMPLAUNCHER_DATA`
2. `--data=DIR`
3. **Portable mode.** Create an empty file named `portable.txt` beside `dq5.exe`, `dq5` or the AppImage. The player uses `recompdata` in that same folder, even when started from another directory.
4. Windows uses `%LOCALAPPDATA%\Bianca`. Linux uses `$XDG_DATA_HOME/dq5-pc` or `~/.local/share/dq5-pc`.

Use a writable folder. To keep an existing adventure, quit the game and copy your entire data folder to an empty `recompdata` before starting in portable mode. Switching modes does not move or delete data. Keep `portable.txt` and `recompdata` together when updating. Remove just the marker to return to the default folder.

To manage a RecompLauncher installation from a terminal, point every command at the same data folder. From the installation folder you can run `export RECOMPLAUNCHER_DATA="$PWD/recompdata"` first.

- `saves/ja`, `saves/zh`, `saves/en` and `saves/ar` hold cards, backups and bindings. Bianca verifies and backs up the existing card before play.
- `game/` holds the retained ISO and native executable. The last four logs are under `logs/`, newest first from `run0.log`.
- `snapshots/` holds quick saves by disc and profile.
- `cache/` holds shaders, modified disc copies and older builds' original snapshots.

F5 takes a snapshot. F8 loads the newest one for this profile. If the card differs or cannot be verified, loading stops. Press F8 again within six seconds to load while keeping your current card. The command-line equivalents are `--resume` and `--resume --keep-current-card`.

If a card fails its size, format or page checks, the player can offer the latest readable backup. Decline to leave your current card alone. On restore, the damaged file is kept separately under `recovery/`. A verified card can still have an incomplete adventure log.

To restore a backup, quit the game and run `./dq5 --list-backups`. Copy the full hash beside the desired verified entry, then run `./dq5 --restore-card SHA256` with that hash. Use the same edition and mod settings for both commands. This backs up the current card and replaces **every adventure log on the card**. Load from the game menu after restoring.

## Display

- **F1 → Picture → Text and interface → Font Style** switches between **HD** (default) and **DS Font**. DS Font uses bitmap lettering for English, Spanish, Italian, Japanese, Chinese, Arabic and Korean. See [the font guide](docs/hd-ui.md) for examples of what changes. No DS game is required for fonts.
- **F1 → Picture → Text and interface → Font Size** adjusts either font to 85%, 100% (default), 110% or 120%. Dialogue and Party Chat wrap to fit, and the dialogue log uses the current size. Fixed rows and long pages can limit enlargement. Use `--font-size 110` to override the saved size for one launch.
- **Speaker name box** is off by default. Find it under **Picture → Text and interface**. Turn it on to move an identified speaker’s name above the dialogue, including Party Chat. It works with either font and with portraits on or off.
- The profile saves each setting separately. Use `--font-style hd` or `--font-style ds` to override the font for one launch. RecompLauncher’s **Last used** follows the profile.
- **Frame rate** defaults to 60 FPS (59.94 Hz) on WebGPU. The renderer draws intermediate poses for moving characters, cameras and UI. Cuts, movies and unmatched geometry keep their original cadence. Choose `--fps 30` for the original cadence or lower GPU load. Higher choices are `90`, `120`, `144`, `165`, `240` and `unlimited`. Unlimited removes presentation waits for interpolated scenes. Actual throughput depends on GPU memory, rendering time, the compositor and your display. Increase the frame rate at native resolution first, then raise the scale if there is headroom. Game speed, combat and music are independent of this setting.
- **Steam Deck Game Mode** limits interpolation to the refresh rate reported by the display, including when you choose Unlimited. Below 60 Hz it uses the original 30 FPS cadence. Your saved frame rate stays the same.
- The title bar shows how many frames the game sends to the window each second. Skipped frames don’t count. The number can drop when a menu pauses the game.
- **Native** uses the runtime menu's scale, initially 1×. **HD** uses 2× internal resolution. Choose `--mode native` or `--mode hd`.
- **Retro** uses a virtual 320×240 raster. `--mode 240p` filters pairs of rows into 222 active lines. `--mode 240i` alternates fields on the desktop display. Both keep your monitor's current signal.
- **CRT** defaults to off. The default filter is [CRT-Hyllian Fast](https://github.com/libretro/slang-shaders/blob/3f4b8a3570d77de3f954effe053f62e855350885/crt/shaders/hyllian/crt-hyllian-fast.slang). Start with `--crt` and press F3 to toggle it. Adjust scanlines and mask with `--scan 0.72 --mask 0.5`. Both accept values from 0 to 1.
- **F1 → Picture → Camera → Zoom** saves your preferred view from −50% to +100% in 5% steps. Off is the original view.
- **Live zoom** works during exploration, scripted 3D scenes and battles. Hold **=** to zoom in or **−** to zoom out, or use the mouse wheel. On a controller, hold **Select** and tilt the right stick vertically. Tilt farther to move faster. Release to keep the view for as long as you like. Press **0** or **Select + R3** to return to your saved view. Live changes do not overwrite it. Keypad +, − and 0 also work. Menus and movies keep their size.

- **F1 → Controls → Zoom controls** changes bindings, swaps zoom directions, enables or disables live zoom and adjusts speed from 25% to 200%.
- **F1 → Picture → Display → Aspect** switches between Widescreen (default, `--wide`) and Compatibility 4:3 (`--compat`). Movies, the world atlas and unsupported scenes stay at 4:3.
- **[HD game text](docs/hd-ui.md)** is on by default. Chinese dialogue uses rounded lettering and proportional spacing. Status numbers keep their columns.
- **F1 → Picture → Text and interface → Menu** changes the HUD without changing the camera. Wide layout (default) keeps the opening commands at the top left while choosing a book or naming a hero. During play it keeps individual battle cards at their original spacing, anchors menus to the sides and centers dialogue and battle messages at their original width. Compatibility layout keeps the HUD centered. Unrecognized panels use their original positions.
- Change either setting while playing with Left or Right. The layout is remembered per profile. To override it at launch, use `--ui-layout wide` or `--ui-layout compat`. In RecompLauncher, choose **Last used** to follow F1.

### CRT presets

Choose **CRT filter** on the RecompLauncher game page to remember a selection. During play, open **F1 → Picture → Display → CRT** and use Left or Right to compare presets on the paused picture. **F3** turns the selected filter off and back on, including in the menu. Bianca remembers your preset and whether CRT is on.

| Filter | Start with |
| --- | --- |
| CRT-Hyllian | `--crt` |
| zfast-CRT | `--crt-preset zfast-crt` |
| CRT-Beans-Fast-RGB | `--crt-preset crt-beans-fast-rgb` |
| CRT-Beans-RGB | `--crt-preset crt-beans-rgb` |
| CRT-Guest-Advanced | `--crt-preset crt-guest-advanced` |

Try `./dq5 --mode 240p --crt-preset crt-beans-rgb`. If performance drops, try zfast or Beans Fast. The four [upstream presets](shaders/upstream/README.md) use their default parameters. Scanline and mask controls apply to Hyllian and compatible custom templates.

For Retro and CRT, check for `presenting through WebGPU` in the log. SDL fallback and headless captures bypass this step. To customize the filter, copy [display.wgsl](shaders/display.wgsl), keep all five placeholders and use `--crt-template my.wgsl --crt`. Custom templates replace the preset list. The source build also accepts `--shader FILE` for a complete shader with constants filled in. That option disables F3.

## Character models

In **Manage logs**, open **Character models** or **Resource mods**. Select an installed entry, or **PS2** to disable it. An asterisk marks the active choice. Use lowercase letters, digits and hyphens for names (up to 32 characters). For example, install `mods/models/summer.bmodel` or `mods/en/packs/summer/DATA/`. The menu remembers choices per language. Explicit launch options take priority. Turn off forced mod options in the launcher to use the in-game selector.

You can [replace adult Bianca’s regular field model](docs/model-mods.md). No models are bundled.

Quit the game. In RecompLauncher choose **Open Mods Folder**, create a `models` folder and put one file there as `active.bmodel`. Enable **Character model** and press **Play**. Leave **Local resource replacements** off unless you also want a DATA mod.

For direct launches, use `--models` for that file or `--model summer` for `mods/models/summer.bmodel` in the data folder. Switch off or omit the flag and relaunch to restore the original. Changing models preserves the selected card and requires no new disc preparation.

WebGPU replaces only complete matching field draws. Unrecognized outfits and invalid files keep the original. Check `[model]` in the game log for load errors and the first successful replacement.

## HD textures

Bianca can draw the replacement textures you already use with PCSX2. No textures are bundled. Use a pack made for the PS2 game (`SLPM-65555`), with its original file names and DDS or PNG images.

Quit the game and do one of the following:

- Copy the pack to `mods/textures` in the data folder. In RecompLauncher, choose **Open Mods Folder** and create `textures` there. Subfolders are fine.
- Leave the pack where it is. Create a text file named `textures.txt` in `mods`, or beside a standalone player, and write the folder's full path on its first line.
- For one launch, use `--textures DIR`.

You can point to the `replacements` folder or to the game's folder above it. **F1 → Picture → Display → HD textures** switches between the pack and the original while playing. It is on by default and shows **Unavailable** without a pack.

Images load in the background, so a new area can show the original for a moment. HD textures need WebGPU and up to 256 MB of extra video memory. They look best at 2× scale or higher. HD game text and windows keep their own designs. Textures the pack does not include stay original. `[textures]` in the game log shows how many files were found.

## Resource mods

In **Game Settings**, choose **Open Mods Folder**. Place replacements under `ja/DATA/`, `zh/DATA/`, `en/DATA/` or `ar/DATA/`. An existing `DATA/` applies only to your original edition when its language folder lacks a replacement set. Match the original path, case and byte count inside DATA.DAT. Enable **Local resource replacements** and press **Play**. Installation is manual. Bianca has no in-launcher mod store. From the command line use `--mods` or `--mod DIR` for a different folder containing `DATA/`.

The source build can look up a resource's offset and length.

```sh
.local/run/build/disc-probe --disc "path/to/Dragon Quest V.iso" --locate DATA/2D/dq5logo.tx
```

Bianca verifies writes to a separate disc copy and rebuilds a damaged cache. Allow up to one extra ISO per mod set. Each set gets a separate card. Use the same mod options for card management. Disable mods to return to the original game and card. Archive repacking and executable replacements are unsupported.
