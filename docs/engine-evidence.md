# Engine verification log

See the [work packet](engine-refactor.md) and [C++ contract](../engine/README.md). Run IDs refer to local evidence. No snapshots, game data or player logs are distributed. Reuse the same verified program, clock, starting state, inputs, stopping tick and checkpoint schedule for each comparison.

## Coverage limits

- **Player and independent host.** Build 35 binds the verified program to the session before boot. A second client matched the ship, port, church and sampled geometry. Its original bridge remains available for independent checks and unverified observations. No switch of an external application's default was required for these comparisons.
- **Observations.** The detailed adapters use the Japanese disc. Scene and dialogue are available across the four verified editions. A slot, map model or render signature does not identify a speaker. Global bits have no guaranteed story labels. Target selection, action IDs, offscreen visibility, some floor and exit links, and exact cutscene presentation remain incomplete. Preserve the original input and rendering paths where a reader cannot establish these facts.
- **Extension scope.** The sample character joins a separate roster and contributes in combat through a support ability. The tests do not add a commandable native party slot or ship a content pack. Cases with 8x experience and 6x gold are assisted checkpoints. The ending segment and cold read do not establish a new full playthrough at default rates.
- **Host coverage.** Offline Linux and Windows under Wine were exercised. No native Windows or physical handheld result is claimed. The paired handheld could not be reached during this pass. Older discrete and period machines were unavailable. Recheck Steam shutdown and frame pacing on the device before making a compatibility claim.

## Interaction and recovery

| Check | Observed result |
| --- | --- |
| Reference repeat and negative control | Japanese church save (3,040 steps) and refusal (450) repeated exactly. Omitting a press first diverged at 49429. |
| shadow1, solo1 | Advancing once with two readers and then using the core alone gave matching observations, endpoint EE and cards. A fresh Continue read the card 253 times without writing or erasing it. Images matched at 1900 and 2690. |
| Independent host, both-l254s140 | Matching wire records and windows, 1,030 and 54 focused ticks, 99 and 23 events. The service selection at 49207 first appears on screen at 49211. Keep sampling and display clocks separate. |
| drive1 | Seven typed choices plus full pad samples, without scripted presses. Same two terminal EE images and cards. |
| pad3, disconnect-5dwa_u04 | Restoring an old checkpoint after a virtual disconnect or non-default triggers now matches cold restore on the first sample. Alternate v13 custom pressure and v12 defaults. Physical presence remains independent. |

## Coverage beyond the prompt

- **long1, forks-x4p26qu8.** Ship from boot (20,560), eight branches (11,310) and port to church (23,880). Compared inputs, actors, inventory, dialogue and endpoints, including 8,617 battle samples across three encounters.
- **geometry-es1cxnxa.** 439 samples from four movement routes, 12,114 prop instances and 6,780 linked faces matched the live legacy and stored collision data. Check enabled bits independently. Do not infer a blocked face from zero velocity.
- **timeline1.** 28,161 ship samples, including 25,902 visible fade observations, 12,315 sail poses, 12,406 camera positions and 27,894 roster samples. Recorded 36 stream transitions. The current reference and candidate agreed on the entire final snapshot, including 138558421973 cycles. An older host has three differing dispatch-base bytes outside game RAM.
- **diffreward.** Identical end states and cards against the previous player on the same schedule. A Japanese victory awarded 1,352 EXP and 560 gold at 1x, and 10,816 EXP and 3,360 gold with the optional 8x/6x rules. Assisted results do not certify a full 1x playthrough.
- **rebind3, upgrade, wincold.** All 632 generated translation units agreed across the four editions during hook consolidation. Initial build 35 offline tests covered a retained Arabic disc on Linux, invalid input, interrupted compilation, retry and no-op preparation. A clean Japanese preparation on Wine read the Linux card and matched both images. Native Windows remains untested here.

## Linux timing

Use [frame_cost.cpp](../tools/frame_cost.cpp) as a separate object on both local link lines, with
`-Wl,--wrap=_ZN3ps22ee4live10frame_tickEv,--wrap=_Znwm,--wrap=_Znam`. Set `BIANCA_COST` to a new CSV path per process. Alternate the order of the two players on each pair. Keep the same game objects, compiler, graphics backend, starting card and input trace. Require byte-identical endpoint state and card before accepting timings. Omit observation logging. For this 3,040-step case, the explicit state dump occurs after tick 52040. Keep the extra interval in the raw files.

```sh
python3 -B tools/frame_cost.py --old runs/*-old/frame.csv --new runs/*-new/frame.csv --last 52040
```

**opt1.** Ryzen 7 7800X3D, x86-64, 32 GiB, Radeon RX 7800 XT, RADV Mesa 26.3.1, Vulkan, Gentoo Linux 7.3.8. No display. GS work remains enabled. Five pairs against the 0.1.5 player, ticks 49022 through 52040, excluding 20 warm intervals. Each column reports medians across runs except for total misses. Thread time excludes workers. Counts cover ordinary C++ new and new[] calls on the measured thread in linked objects only.

| Player | Ticks/s (range) | Wall p50/95/99 ms | Thread p50/95/99 ms | Slowest 1% ticks/s | Allocations | Over 16.68 ms | Process peak KiB |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Reference | 628.74 (620-634) | 2.475/2.992/4.798 | 2.473/2.986/4.398 | 181.25 | 184234 | 1 | 322972 |
| Candidate | 636.87 (630-640) | 2.427/2.972/4.771 | 2.394/2.968/4.340 | 184.38 | 62985 | 0 | 323560 |

The first five pairs before optimization had a 0.35% throughput loss and 0.67% lower p99 including the state dump, with noisy outliers. Allocation sampling led to stack snapshots for short interrupt lists and borrowing the command queue during synchronous device processing. Repeating with the dump included measured 619.11 vs 627.03 ticks/s and 4.815 vs 4.772 ms p99. The allocation change is clear. Timing ranges overlap. This clears the initial 5% guard for this route only. Latch throughput does not measure presented FPS, GPU time or compatibility on older machines.

## Optional party data

- **party2.** The independent host opened a synthetic four-language conversation at the church on tick 49001. It froze the supporting member and line history for slot 1. The unmodified card writer produced the original card and endpoint EE byte for byte. A fresh process reopened the matching sidecar, removed the pack and read the adventure through Continue. Both cold images and the card matched. The story condition was supplied by the test host here and by a live flag in proof7.
- **party-skill, party-native, party-default.** With default player multipliers, the supporting member granted 2x EXP and 3x gold on a real victory. Four members received 2,704 EXP each and the wallet gained 1,680. The entire endpoint snapshot matched the same boosts without the pack. Disabling it restored the 1x snapshot. This exercises a support ability, without changing native combat slots.
- **party, sidecar, party_layout.** CTest covered eligibility, missing assets and packs, conflict order, partial reveals, history, migration, failed writes and backup recovery. Offscreen Pango/Cairo shaped all four languages, including fallback glyphs and left-to-right numbers in a right-to-left paragraph. These are host API tests, separate from the player's UI.

## Display-free replay

- **cpu6, padcpu4, bad14.** No window or GPU libraries linked. The church branches matched the previous event streams byte for byte with drawing off. The normal software host passed trigger restore and rejected the simulation-only checkpoint.
- **late2.** Matched an instrumented reference, the player reader and the display-free path without drawing. The Japanese stair, ship, two escapes, defeat, assisted last blow and ordinary cold read of slot 15 had identical cycles, EE, card and events. The 3,840-step cold read used normal rates. The late card itself comes from the assisted route.
- **late1, end5, end7.** In the 997-tick ending segment, the guest reads two 512x256 regions after writing the card. The software path handled both, matching EE, card, event stream and 13926582145295 cycles. GPU checkpoint storage differs. The fast mode correctly rejected the first download on tick 2829777. This is a real limit on when pixel work can be omitted.
- **cpuab3.** Five alternating warm pairs on the same CPU, same church save and tick interval as opt1, without drawing or trace output. Median rates without and with the session observer were 878.32 and 878.36 ticks/s (ranges 869-880 and 870-882). Wall p99 was 3.480 and 3.486 ms. Allocation count was 61,450 in both. All ten simulation-only checkpoints matched exactly.

- **cpu-kraqa1o3.** A second client linked the headless objects without linker wrappers, graphics devices or SDL. It disconnected after submitting Cancel and reconnected at 49231. The first complete generation had neutral input, no replayed events, six choices, the balance and track 2. The previous request failed. Fresh confirmation at 49235 reached the next latch. All 34 focus samples and 108 windows matched, as did the two EE checks over 260 ticks. No card write.

## Window measurements

**matrix1, gpu1.** Same CPU and OS as opt1, x86-64 with AVX2, both Vulkan devices on RADV 26.3.1. dgpu is the RX 7800 XT. igpu is the Ryzen 7 7800X3D integrated Radeon (Raphael). Real WebGPU windows on a private 1280x720 Wayland output. No physical display timing or audio output. Base is 1x, hd is 2x, crtp is 240p with CRT-Hyllian. The two unfiltered retro modes use 1x. The overworld includes travel through trees and turns. Covered Japanese town, church, spell and overworld, English Slime damage and name dialogue.

Link the prepared Linux host objects with [frame_cost.cpp](../tools/frame_cost.cpp) and [present_cost.cpp](../tools/present_cost.cpp). Add the WebGPU include path and the following linker options to an instrumented executable only.

```text
-Wl,--wrap=_ZN3ps22ee4live10frame_tickEv,--wrap=_Znwm,--wrap=_Znam,--wrap=wgpuSurfacePresent,--wrap=wgpuDeviceGetQueue,--wrap=_Exit
```

Use a private copy of each card and a new output directory per run. Set `PS2_GPU_SUBMIT_THREAD=0`, `PS2_PRESENT_SKIP=0`, `PS2_NO_LIMIT=1`, `DQ5_SAMPLE_LOG=1`, `BIANCA_COST=frame.csv` and `BIANCA_PRESENT_COST=present.csv`. For GPU costs, repeat separately with `PS2_GPU_PROFILE=FIRST,LAST,gpu.txt` for at least 125 presents. Read the timestamp period from the timer log (10 ns here). For pacing, unset the profiler and the uncapped flag.

```sh
python3 tools/presentation_cost.py frame.csv present.csv --gpu gpu.txt --period 10
```

Each triple is p50/95/99 in ms. First is process initialization to first handoff with existing caches. Other CPU and handoff measurements exclude 60 warm intervals. GPU values sum timestamped passes per complete presentation, excluding queue gaps. CPU and GPU work overlap. Over counts wall ticks longer than 16.68 ms. The 1% low is the reciprocal of the mean slowest 1% of handoff gaps. RAM is peak process RSS. VRAM is the largest sampled per-client resident amount in DRM fdinfo and can include shared memory. Pose counts are distinct submitted page/pose pairs and secondary motion samples in the full log, not distinct pictures.

| Route | GPU | First ms | Latch wall | Main thread | GPU passes | Over | 1% low | Allocations | RAM / VRAM MiB | Poses / second samples |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| church-base | dgpu | 480 | 0.96/1.40/3.28 | 0.85/1.14/1.52 | 0.15/2.56/2.75 | 0 | 236.7 | 7503 | 236 / 249 | 249 / 70 |
| church-base | igpu | 490 | 6.95/8.81/8.98 | 0.92/1.33/1.62 | 3.68/9.85/10.03 | 0 | 101.5 | 7503 | 255 / 208 | 249 / 70 |
| road-240i | dgpu | 498 | 2.54/3.63/3.83 | 2.54/3.63/3.83 | 0.03/3.32/3.50 | 0 | 211.8 | 9641 | 243 / 255 | 332 / 329 |
| road-240i | igpu | 494 | 3.53/4.81/5.19 | 2.63/3.94/4.51 | 0.47/6.92/6.99 | 0 | 125.5 | 9641 | 249 / 208 | 332 / 329 |
| road-240p | dgpu | 489 | 2.57/3.71/4.33 | 2.57/3.68/4.32 | 0.04/3.31/3.57 | 0 | 186.5 | 9641 | 235 / 249 | 332 / 329 |
| road-240p | igpu | 500 | 3.50/4.79/5.50 | 2.62/3.82/4.37 | 1.22/6.90/6.97 | 0 | 125.7 | 9641 | 249 / 208 | 332 / 329 |
| road-base | dgpu | 504 | 2.58/3.64/4.18 | 2.58/3.64/4.17 | 0.45/3.54/3.64 | 0 | 220.1 | 9641 | 235 / 255 | 332 / 329 |
| road-base | igpu | 483 | 6.51/7.79/8.08 | 2.72/3.77/4.17 | 3.55/9.91/9.99 | 0 | 93.8 | 9641 | 243 / 208 | 332 / 329 |
| road-crtp | dgpu | 486 | 2.53/3.59/3.95 | 2.53/3.58/3.95 | 0.07/3.45/3.56 | 0 | 202.4 | 9641 | 235 / 265 | 332 / 329 |
| road-crtp | igpu | 482 | 4.53/5.92/6.24 | 2.63/3.86/4.50 | 7.11/7.89/7.96 | 0 | 114.4 | 9641 | 243 / 208 | 332 / 329 |
| road-hd | dgpu | 513 | 2.56/3.63/4.11 | 2.56/3.63/4.10 | 0.42/3.82/4.00 | 0 | 220.1 | 9641 | 251 / 523 | 332 / 329 |
| road-hd | igpu | 707 | 11.87/22.79/26.10 | 2.69/3.85/4.43 | 22.21/22.86/22.99 | 299 | 35.2 | 9641 | 338 / 464 | 332 / 329 |
| slime-base | dgpu | 540 | 1.03/1.56/2.94 | 0.97/1.32/1.59 | 0.42/2.22/2.39 | 0 | 251.2 | 5063 | 290 / 257 | 187 / 184 |
| slime-base | igpu | 517 | 4.93/11.55/11.95 | 1.03/1.79/1.97 | 10.53/11.56/11.76 | 0 | 77.2 | 5063 | 290 / 208 | 187 / 184 |
| spell-base | dgpu | 473 | 1.13/1.70/3.04 | 1.07/1.48/2.06 | 0.14/2.80/3.05 | 0 | 218.0 | 16328 | 236 / 259 | 540 / 536 |
| spell-base | igpu | 467 | 7.38/10.66/13.48 | 1.17/1.94/2.30 | 3.50/11.49/11.60 | 0 | 67.5 | 16328 | 242 / 208 | 540 / 536 |
| town-base | dgpu | 488 | 1.53/1.95/3.40 | 0.67/1.83/2.44 | 0.14/3.09/3.19 | 0 | 211.8 | 5841 | 235 / 268 | 205 / 143 |
| town-base | igpu | 482 | 6.43/8.50/8.70 | 0.72/2.20/2.68 | 8.94/9.94/10.22 | 0 | 99.0 | 5841 | 242 / 208 | 205 / 143 |
| words-base | dgpu | 624 | 1.31/3.45/4.06 | 0.63/3.44/4.02 | 0.14/3.08/3.26 | 0 | 238.5 | 7393 | 261 / 266 | 256 / 24 |
| words-base | igpu | 522 | 6.41/7.50/7.97 | 0.71/4.34/4.81 | 4.20/9.80/9.88 | 0 | 97.7 | 7393 | 265 / 208 | 256 / 24 |

**steady.** Paced overworld handoffs averaged 60.40 Hz on integrated 1x and discrete 2x, and 60.37 Hz on integrated 2x. The p99 gaps were 21.74, 22.37 and 24.95 ms respectively. Zero, zero and six gaps exceeded 1.5 intervals. The integrated 2x profile fails the work budget despite its average. The previous player on that device also exceeded budget (25.19 ms uncapped p99, same cycles). The integrated 1x routes here stayed within the uncapped work budget. No physical Deck, older discrete card or period PC was tested in this comparison.

**nativepath, pic1, equality.** Smaller and larger tiles and strip routing worsened integrated 2x time. An experimental fixed-function path reached 9.24 ms p99 on the road, but omitted intermediate motion and changed text. Rejected. Kept the original shader. Compared the actual game buffers on both player builds at 21 ticks including 1129423-32, 39709/39788/39843, 1131100/1131112/1131130 and 362931-33. All matched byte for byte. These buffers precede final output filtering.

## Sound

**sound0, sound1.** Separate Japanese runs of the two frozen church branches through the legacy and new observers. Compared 137 start and 137 release requests on save, 38 of each on refusal, in order against the native key trace. The two stream channel cursors agreed on all 3,492 latches including terminal samples. Each branch had one discontinuity at attachment. Native chip WAV, old event records and full ending checkpoint matched byte for byte on both branches. No output device was present. Synthetic tests cover queue overflow, a pending start and recovery.

## Launch policy

Build 35 uses the same C++ session plan for packaged play, launcher arguments and the source wrapper. Run `python3 -B tools/test_launch.py` to compare the settings table, source handoff, stale variables, output shaders and rejection cases. The source wrapper requires a fresh `./dq5 prepare` after updating from an older build. It still owns replay arguments and stores profiles by disc hash. Packaged players keep the existing language directories and separate cache roots. Resource Mod identities keep their original serialization so an update does not move saves.

- **sourcecheck, upgrade3, wincold3.** The source kit and both players now write the same version, logical disc and executable digest receipt. A fresh source tree built the Japanese disc from cached dependencies offline and ran 48 steps (239,100,128 cycles). Removing its receipt prevented play but allowed inspection and card management. Interrupted Linux preparation from the retained Arabic image kept the old player and all four save files intact. Retry succeeded and another prepare skipped compilation. Wine reused the fresh Japanese build on the second request. Cold load matched both Linux frames and the whole card with 253 page reads and zero writes.
- **upgrade2, wincold2.** The shared plan ran through offline preparation again. The retained Arabic library recovered after interruption. All four existing save files stayed identical. A clean Japanese install on Wine opened the same adventure log and reproduced both Linux frame buffers.
- **client/check3.** RecompLauncher 0.95.0-beta.2 launched an Arabic local entry on Linux with 240p, CRT-Beans-RGB and 2x/3x/2x experience, gold and speed. F3 disabled and restored all eleven passes. The game stopped on window close after 494 ticks.
- **cpu-kraqa1o3.** An independent CPU client disconnected during the checkpoint completion callback at 49230. On 49231 its replacement saw neutral input and both windows without stale events. A fresh choice arrived at 49236. Across 260 steps both tracked memory samples matched the independent reference.

## Battle and save observations

- **flag2, battle7, driver7.** From the Japanese port to the first church save, the driver took 26 typed confirm edges including four party and ten member commands. It reproduced the frozen 23,880 steps plus the terminal latch. Software drawing and no drawing agreed on the entire observation stream, HP changes (28), awards (3/3, 25/30, 18/22), save counters, EE, whole card and 256050858703 cycles. The graphics portions of the private checkpoints differ across backends. The two runs without drawing also matched each other's entire checkpoint.
- **flag2.** Compared all 1,280 global flag bytes with independent word tracking at each of 23,671 available samples. Withheld the other 210. The typed driver produced the same progress trace. **proof7** gated a synthetic conversation on a sampled set bit in the church, preserving the card and both cold images. The bit has no assigned narrative meaning.
- **Command timing.** Party and member panels held row zero at 30240 and 30330. At 30338 the member panel dimmed while the enemy list had no cursor. A strike message appeared at 30390. Slot zero dropped from 7 to 2 at 30406. The damage text arrived at 30426. An independent recording confirmed the ordering. The selected target and action ID are unknown.
- **proof6.** The independent driver saw the same two enemy HP changes in three Japanese runs, 101 to 44 at 1548034 and 44 to 0 at 1548144. Exactly one victory arrived at 1548304. The default tally stayed at 1352/560. Both the support rule and the ordinary 2x/3x settings reported 2704/1680. Four EXP deltas, wallet delta, full snapshots and card digests matched the corresponding controls.
- **proof6/save, cold.** The process reported successful file replacements at 50715 and 51472, with 3068 reads, 1906 writes, 172 erases and no failure. The next cold session reported 253 reads and no writes. Both memory and card matched the frozen run. Both display buffers matched.
- **launch3.** The offline Linux player on a virtual Wayland seat accepted controller Start, saved the lower face button as confirm and opened an Arabic log. Keyboard history, quick save, slot selection and quick load restored tick 1700. The card was unchanged. A headless compositor needs a persistent virtual keyboard to keep input focus.

## Full-surface drawing

**pairfill, fill3.** The largest two raster batches on the integrated GPU were a depth and color clear and a destination blend that only replaced alpha. Whole-page CT32/Z24 sprites can cover both the normal and motion surfaces without building tile lists. Check [eligibility](../shaders/fill.hpp) before using the [compute pass](../shaders/fill.wgsl). Partial rectangles, masks, aliasing, unrecognized modes and external draw shaders keep the original path. The 2-by-3 reduction in the final display shader now uses the same six samples in the same order without a dynamic loop.

Repeat with the same overworld input and the matrix1 setup. For the control use `BIANCA_FILL=0` and `PS2_BLIT_SHADER` pointing to the pinned upstream blit shader. For the candidate unset both. Alternate their order. Profile separately. For window comparisons set `PS2_BLIT_CHECK` to the original blit shader on each run.

| Integrated GPU at HD 2x | Control | Candidate |
| --- | --- | --- |
| Median uncapped ticks/s across five pairs | 74.76 | 93.87 |
| Median latch wall p95 and p99 (ms) | 22.71 / 25.74 | 17.82 / 24.06 |
| p99 range (ms) | 25.36 to 25.92 | 23.01 to 24.25 |
| Median simulation thread p99 (ms) | 4.80 | 4.66 |

All ten ended at 5557449400024 cycles. With the revised blit held constant, the integrated GPU p99 fell from 22.29 to 18.05 ms. Paced p99 was 23.56 ms with six missed intervals. The HD profile still exceeds budget. Keep 1x available. Exact final-window hashes matched on 126 integrated overworld and 124 discrete spell frames. Both paths also matched the original blit within each run. A trial using a constant reciprocal differed by one channel level and was discarded. The game buffers used for the tree, attack, English dialogue and town controls still matched.

**launch5.** The Arabic main menu changed aspect twice, toggled UI layout and cycled HD, 240p, 240i and HD without restarting. Changing experience to 2x persisted across launch with the original 1x base. An explicit 4x launch replaced that override, then a 1x launch restored 1x. The other five rates and card bytes were unchanged.

## Profile comparison

**final8, hd7, retro8.** Rechecked the six routes with the page fill and revised blit enabled. The device, display and inputs match matrix1. Each row summarizes six unpaced runs with separate GPU instrumentation on identical schedules. The same route ended on the same cycle count in every configuration. Add `--uncapped` to the presentation command above to check one route. A missing GPU trace leaves the result unknown. For matched headless comparisons `within_overhead_budget` is unknown below five pairs.

Pass means at least 60000/1001 simulation ticks per second with latch wall time, main-thread cost and GPU work each at or below 16.68 ms at p99. Columns give the lowest throughput and 1% low, and the largest p99 in each category across routes. The worst values can come from different scenes. These rates measure work in a virtual window. They cannot predict panel refresh, unique animation frames or Steam pacing.

| Profile | Renderer | Passed | Min ticks/s | Wall p99 ms | Thread p99 ms | GPU p99 ms | Handoff 1% low Hz |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Native 1x | RX 7800 XT | 6/6 | 562.55 | 3.99 | 3.99 | 3.60 | 209.22 |
| Native 1x | Raphael | 6/6 | 138.41 | 13.22 | 4.78 | 11.26 | 68.97 |
| HD 2x | RX 7800 XT | 6/6 | 540.98 | 4.34 | 4.16 | 3.95 | 186.78 |
| HD 2x | Raphael | 0/6 | 57.68 | 45.89 | 4.91 | 33.45 | 21.07 |
| 240p | RX 7800 XT | 6/6 | 557.50 | 4.18 | 4.00 | 3.45 | 213.47 |
| 240p | Raphael | 6/6 | 236.82 | 10.32 | 3.81 | 8.41 | 86.75 |
| 240i | RX 7800 XT | 6/6 | 563.19 | 4.41 | 4.41 | 3.41 | 216.14 |
| 240i | Raphael | 6/6 | 236.15 | 10.21 | 4.44 | 8.41 | 86.79 |
| 240p + CRT-Hyllian | RX 7800 XT | 6/6 | 555.07 | 4.03 | 3.89 | 3.54 | 212.90 |
| 240p + CRT-Hyllian | Raphael | 6/6 | 190.72 | 11.35 | 4.35 | 9.41 | 79.87 |

The integrated Radeon is the slowest tested device within budget for native 1x and both retro modes, including the tested CRT preset. Only the discrete card passed HD 2x on every route. In the integrated HD Slime encounter, throughput dropped to 57.68 ticks/s. The spell route also missed the interval despite averaging more than 60. This is a device recommendation for this workload, not a minimum system specification.

**sdl8.** To measure the lightweight fallback, compile the handoff counter with `-DBIANCA_MEASURE_SDL`. Replace the two WebGPU linker wrappers with `--wrap=SDL_RenderPresent`. Use `PS2_GS=software PS2_SDL_RENDERER=1 SDL_RENDER_DRIVER=software` at 1x. The counter requires an actual software renderer. This mode cannot apply the WebGPU filters. The church, overworld and Slime battle ran at 55.07, 59.22 and 34.44 ticks/s with wall p99 of 36.39, 32.15 and 69.98 ms. All three ended at the same cycle counts as WebGPU. Retain this as a fallback. It does not meet the real-time target.

**Regression checks.** The standalone Release build passed nine CTest cases. The staged host passed twelve including motion, figures and menu input. Six Python suites passed 30 cases. These include a controller at rest, music and effect timing, rotating automatic slots, model pack validation, Arabic shaping, readiness, trace gaps and the measurement budgets. The static dependency check also covers the extension example and party and sidecar implementations.
