# RecompLauncher integration and independent acceptance tests

## Release design

Place a format 1 `recomplauncher.json` at the root of the Linux x86_64 package. Use the same standalone executable for setup and play. List the actual AppImage filename first and `dq5` second. After extraction keep AppRun, usr and the manifest together with their relative paths intact. Write all mutable data under `{data}` and exclude it from the distribution. Separate the original disc, compilation cache, private cards and discs derived from mods. The game should also support direct CLI setup and play outside the launcher. The SDK does not install build tools or system drivers. The [official SDK](https://recomplauncher.com/sdk), [full guide](https://recomplauncher.com/sdk-files/guide.md) and [ADD-SUPPORT](https://github.com/elripalda/RecompLauncher/blob/main/docs/ADD-SUPPORT.md) describe portable releases, inputs, configuration and validation.

**Make an incompatible build visible to the client.** Starting with R08 at least one filename in `prepare.done` includes the build compatibility version, currently `{data}/game/ready-3`. Write it atomically only after verifying the disc and executable. A version inside an unchanged marker file cannot trigger a Launcher rebuild. Retain `{data}/game/disc.iso` and pair `keeps_copy: true` with `folders.game`. After an upgrade or loss of the marker, setup must work with the entire `--game={input:game}` argument omitted. Return to disc selection if the internal copy is gone. Exclude stale `ready` markers and caches from the package. The manual R05 → R07 upgrade below demonstrates how the old marker failed in R07.

## Sources and tools

The [online Draft 7 schema](https://recomplauncher.com/schema/recomplauncher.json) fetched on 2026-12-17 had SHA256 `1beee7546938e082dad4ab39aefbc205c82043a3801adbed7c75cda6cc747de5`, matching [main that day](https://github.com/elripalda/RecompLauncher/blob/d84beacbd191e3dd5687cef8a55a8531a4562875/docs/recomplauncher.schema.json). Only descriptions differed from the schema in [v0.95.0-beta.2](https://github.com/elripalda/RecompLauncher/releases/tag/v0.95.0-beta.2). R04, R05, R07, R08 and R09 passed both schemas. The inspected [standalone SDK](https://github.com/elripalda/RecompLauncher-SDK) tree provided documentation, examples and a schema. No separate official validation CLI was found. The guide's `--cli` belongs to the game. The [official launch arguments](https://github.com/elripalda/RecompLauncher/blob/v0.95.0-beta.2/src-tauri/src/lib.rs#L11533) include `--play <library-entry-ID>`, `--desktop`, `--bigpicture` and `--quit`. The tests below used the UI Play button. To repeat schema checks with a generic validator in the private directory, verify that each result says OK.

```sh
cd .local/invest/rl
PYTHONPATH=schema-lib python -B validate.py devcheck/recomplauncher.json R05-before/recomplauncher.json R07/squashfs-root/recomplauncher.json R08/squashfs-root/recomplauncher.json R09/squashfs-root/recomplauncher.json
for n in R07 R08 R09; do (cd "$n" && sha256sum -c SHA256SUMS && diff -qr tarroot squashfs-root); done
```

The official Arch package `recomplauncher-0.95.0beta.2-1-x86_64.pkg.tar.zst` matched the release SHA256 `a26f852461b106b2963fe9c68609d407dd1241548496682ea913266361f8dd5a`. Its ELF references symbols up to GLIBC_2.43. Alongside GTK3, WebKitGTK 4.1 and libsoup3 it needs appindicator. The first local launch failed during dynamic loading of appindicator, which ldd alone missed. Adding ayatana and dbusmenu libraries from the matching official Launcher AppImage to the private environment resolved it. This glibc requirement applies to the tested package only.

R05's dq5 and generated play reference symbols up to GLIBC_2.35. Dynamic dependencies of play include libSDL2-2.0.so.0, libstdc++ up to GLIBCXX_3.4.30, libgcc_s, libm, libc and the loader. The package includes an offline compiler kit. It still needs a working Vulkan driver and a window system capable of presentation. The test host ran Gentoo with an RX 7800 XT and RADV. Other distributions and systems without Vulkan remain unverified.

## Import paths and scope

All local evidence paths below are relative to `.local/invest/rl/` and stay out of version control. Tests used the unmodified official client. boxgpu used bwrap to isolate HOME, networking, IPC, DBus and headless sway, with a dedicated rtgpu and read-only user disc mounts. SDL used dummy audio, so the tests exclude listening quality. No login, upload or personal library was involved. Host files in inputs are mount placeholders. Select discs inside the isolated environment.

- On a clean install without an account or prior builds, Settings hides Developers. The [UI condition](https://github.com/elripalda/RecompLauncher/blob/v0.95.0-beta.2/ui/app.js#L1036) requires a verified developer or an existing local build outside the own category. With an empty catalog cache, Bring Your Games requests the catalog and fails offline. See shots/ownresult.png.
- The user import test started with an empty installed list and an offline cache of the unmodified [official public catalog](https://recomplauncher.com/pc-catalog.json), SHA256 prefix 5fbba537959a38bb. The path was Settings → Bring Your Games → Pick a Folder → Go Through Them → Add Without Updates. R04 and R05 each used a separate empty installation library. The client created own-dragon-quest-v. Continue through Library → Dragon Quest V → Play → Choose → Set Up → Game Settings → Play. These own entries have no online updates. Publication, automatic client updates, cloud features, verified developer login and an uncached online first install remain untested.
- A supplementary test used seeded-home with a single synthetic older local build entry pointing to an isolated previous/dq5. It contained no identity or authentication data. Developer Tools → Add a Build from a Folder imported the actual R04 directory. In shots/dev04.png the UI reports Everything checks out and Play starts dq5. This validation never invokes the compiler. Real-disc setup needs a separate test. The user import test did not use this synthetic library.

## Three sources and the setup protocol

Require one game file with iso and chd allowed. BOOT2 is identical across versions, so the serial cannot select a language. Applying the same ISO9660 check to both formats would reject a CHD container. Under the [official validation rules](https://recomplauncher.com/sdk-files/guide.md), dumps describe the original submitted file. Size and CRC32 provide guidance and a miss still allows continuation. Setup must decode a CHD to its logical ISO and check the full disc SHA256 against the allowlist. The following values come from independent local checks and R04–09 manifests. Only the first 16 SHA256 digits appear here. Full hashes are in each version's local meta.json.

| Source | Input bytes | Input CRC32 | Logical ISO SHA256 prefix |
|---|---:|---|---|
| Japanese ISO | 2549121024 | f86ffca5 | d878416ff6f135de |
| English v1.2 DQ ISO | 2654199808 | d36dcc95 | e51796e3677f6b5b |
| Chinese patch CHD | 1216148756 | 7267dbea | 9eeebaf246322b7c |
| Chinese patch logical ISO | 2558394368 | 78f86839 | 9eeebaf246322b7c |

The Chinese CHD and decoded ISO have different container fingerprints and one logical disc fingerprint. Other valid compression choices can change the container CRC32. For a wrong disc, emit UTF-8 `wrong-input game REASON` and exit nonzero. Report missing tools and other installation failures separately. Noninteractive setup prints single-line progress such as `progress 0.25 Compiling` and exits 0 on success. Equivalent CLI arguments follow.

```sh
./dq5 --prepare "--game=$DISC" "--data=$PWD/recompdata"
./dq5 "--data=$PWD/recompdata" --mode 240p --wide --crt --fullscreen --r3-speed
```

The [release path resolver](https://github.com/elripalda/RecompLauncher/blob/v0.95.0-beta.2/src-tauri/src/profile.rs#L1027) first tries AppRun in a matching subdirectory or at the root when the named AppImage is missing. Only then does it try later entries. Avoid relying on APPIMAGE or the working directory. In this release `{data}` resolves to recompdata under the installation directory. The saves setting points to its saves folder. The regular card is saves/ja/card.ps2 and logs/run0.log rotates on restart. Use in=args for each setting. The first choice is the default. Keep existing IDs and option ordering stable. When retaining a game-specific settings file, follow the [settings guide](https://recomplauncher.com/sdk-files/guide.md) and modify only declared keys.

## Reproducible checks

1. The R04 manifest SHA256 was `d61e5aa6066683df4d658ba8bfee1841fad6bfc1f4830f167567cd8ea8bcc64f`. There was no AppRun. R04-home recorded exe=dq5. Play opened disc selection. After validating the Japanese disc, setup exited with code 3 for a missing offline compiler and wrote no completion marker. See shots/fail04.png. The hardware readiness hint at the right of the Launcher window cannot establish setup completion.
2. The R05 tar.zst SHA256 was `5f02b760db48d4e210d29af8bfc20fc20835c8639fdcc0d2a94dfde585cdf010`. It used the same manifest and byte-identical AppRun and dq5 files. check-05 records a single argument containing spaces. shots/state05.png shows validation and completion. Setup created game/{ready,disc.iso,play}. Select 240p, widescreen, CRT, fullscreen and F4 or R3, then fully quit and restart. The picks in R05.choices and R05.restart matched. Both pixman/run{1,0}.log files began `Play ja mode=240p wide=1 crt=1 fullscreen=1 r3_speed=1`. This used SDL presentation and provided no filter-effect evidence.
3. An isolated sway session used WLR_BACKENDS=headless, WLR_RENDERER=gles2, WLR_RENDER_DRM_DEVICE=/dev/dri/renderD128, WLR_HEADLESS_OUTPUTS=1 and SDL_VIDEODRIVER=wayland. After switching to windowed mode, official Play produced WebGPU, Mailbox and F3 off/on records in gpu/run0.log. gpu.window records the window rectangle. Toggle F3 twice on a static image. Across the 800×1000 window, 71449 pixels changed by more than 5 in any RGB channel on the first toggle and zero differed after restoration. The central 800×450 region gave 62471 and zero. See crt-full.txt.
4. An independent mariacold card copy had SHA256 prefix 7dc923d9aaeba372. Return to Native, 4:3 and CRT off through the official UI and cold boot without a snapshot. Four Down presses and confirmation loaded slot five with 295 pages read, zero writes and zero erases. See fifth-proof/{pad,hashes,run0.log,compare}. native.py takes the centered 4:3 region from the same window and correlates luminance averaged into 96×80 cells. Correlation was 0.9953 against frame 2066 at slot five and 0.9984 against frame 3190 at the altar. This supports visual similarity only. Pixel equality and save writes require separate checks.

## Manual upgrade comparison

Replace the program at the same installation path while preserving recompdata. R05-before is the pre-upgrade installation and R07/before-home is the corresponding library backup. Before upgrading, select 240i, 16:9, CRT on, fullscreen and F4 or R3. R07 and R08 started from independent copies of this pair. For each release verify SHA256SUMS, run the real AppImage with `--appimage-extract` inside isolation and compare its output recursively against the same release's extracted tar. Regular file contents matched. Each upgrade used the real AppImage extraction. The official client opened AppRun through the original own entry. Direct FUSE mounting, importing an intact AppImage container and downloading a published release remain untested.

| Check | R05 → R07 | R05 → R08 |
|---|---|---|
| AppImage SHA256 prefix | e7d6ba5dab691462 | 3ae218590764d5ab |
| tar.zst SHA256 prefix | bed61e6173545be2 | d8f4e68307bfde7f |
| Program version file | 2 → 3 | 2 → 3 |
| Completion marker | Still ready | Changed to ready-3 |
| First Play | Client considered it ready. Program rejected the old marker. | Build It Again, then setup after confirmation |
| Recovery | Change → Set Up reused the previous external Japanese ISO | Empty external input directory, internal ISO reused without --game |
| Five settings | Preserved, playable after rebuild | Preserved, playable after rebuild |

- See R07/directerr.log for the original failure and shots/upplay.png for the UI. R07/startlog confirms the external disc argument during recovery. After rebuilding, R07/proof/run0.log records WebGPU, both F3 transitions and exit. R07/iso.before and R07/iso.after cover the original and internal ISO hashes.
- R08 upgraded directly from R05. In box08, inputs was an empty tmpfs as shown in mounts08. The previous manifest retained a path that no longer existed on disk. See shots/upplay8.png for the prompt, R08/rebuild for arguments and shots/rebuilt8.png for completion. Setup created game/ready-3, game/disc.iso and game/play and removed the old ready. The five picks matched in R08/before.json, after.json and proof/entry.json. proof/run0.log records 240i, fullscreen, widescreen, CRT, R3, WebGPU, F3 off and on and 483 frames. R08/iso.after matched the Japanese source SHA256. Card and backup hashes in proof/hashes stayed unchanged.
- In Game Settings use End and click Open Mods Folder. Dolphin opened this installation's recompdata/mods, recorded in R08/dolphin and shots/opendir8.png. Enable Local resource replacements and restart. Both R08/mods-on.json and mods-restart.json showed mods=1. Disable it before the regular card test. This covers UI and persistence only. Resource replacement effects remain unverified.
- After exit, temporarily moving ready-3 out of the private copy and reopening Play produced Build It Again. With the whole game directory and external disc missing, Play returned to Insert Your Copy and requested a file. See shots/missing8.png and shots/nodisc8.png. Cancel both prompts and restore the files. These tests leave detection of existing but corrupt files open.
- After restoration, official Play cold-loaded the same regular card. The pad, compare, hashes and run0.log files under R08/cold/ record 3251 frames, 295 pages read, zero writes or erases and luminance correlations of 0.9953 and 0.9984. The isolated R08 installation path still ends in R05 to preserve the original entry's absolute path.

## Chinese CHD and language changes

R08 listed the chd extension and original CRC32. Choosing the Chinese CHD still opened Make a Plain Copy before setup ran. The [compression check in the release profile.rs](https://github.com/elripalda/RecompLauncher/blob/v0.95.0-beta.2/src-tauri/src/profile.rs#L2947) requires the lowercased input label to contain `.chd` or `chd` followed by a space. The old label ended with `CHD)`. Adding only the dot to a private fixture's label opened Reading CHD directly. See shots/chdstatus.png, multi/fixture.diff and shots/fixture-setup.png. Keep the literal strings `.iso` and `.chd` in all translations.

Commit cbd4851 fixed the label. R09 AppImage and tar.zst SHA256 prefixes were 806bc41e0d0510d6 and c3d796ee9b80993d respectively. With the unmodified contents extracted from the real AppImage, start from the original private R08 Japanese library and follow Game Settings → Change → Choose → Chinese CHD → Set Up. The client matched the Chinese container, opened Reading CHD and passed the original CHD path to AppRun. Setup verified the decoded Chinese logical disc. See shots/R09-chd.png and R09/zh-command. No conversion or write occurred alongside the original disc.

The same R09 entry then accepted the English v1.2 DQ ISO. The client matched the input CRC32 and the program identified the logical ISO again, generated play and selected the appropriate language's card path. Both Chinese and English ran for 599 frames in a window with WebGPU and working F3 toggles. The new languages reported new, unformatted. This verifies separate card paths only. Neither language received a save write test. The Japanese regular card and backup hashes stayed unchanged. Japanese gameplay evidence comes from R08 and English and Chinese from R09. Recheck with `python -B audit-play.py` and see R09/results and R09/{zh,en}/{setup,run0.log,ready-3,hashes,entry.json}.

## Limits of the update test

The [update handler](https://github.com/elripalda/RecompLauncher/blob/v0.95.0-beta.2/ui/app.js#L4567) queues background rebuilding only when Build Again After Updates is enabled and silent setup conditions are met. Manual replacement tests manifest handling, the setup protocol and reuse of existing data. This entry came from Add Without Updates. Online release discovery, client file replacement, automatic backups and rollback after failure remain unverified. After publication test a normal update on an official managed entry and compare cards, settings, inputs, rebuild count and Play across the upgrade. This review published nothing, submitted no catalog entry and uploaded no feedback.
