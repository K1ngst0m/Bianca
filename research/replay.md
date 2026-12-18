# Short replays and save checks for the Japanese build

## Choose a check for the change

Run from the repository root with Python 3.11+, Pillow, zstd, the verified local Japanese ISO and existing QA samples. Each invocation creates a private `.local/invest/probe-*` directory with its own HOME, cache and copies of the card and state. Supply only a verified Japanese runner. The output contains game material and must stay local. For routine testing run the changed build once and compare it with the table. Use the first command only to rebuild the baseline.

```sh
python -B research/probe.py .local/run/jp/build/ps2run
python -B research/probe.py .local/run/ports/2f1c5779f2f4155f46eb6ebc9637847017cad4fbf7456a03ff38bb63509361e0/build/ps2run
```

Both builds start from the same archived spire6 snapshot and card. A runs 49 steps. B continues for 43 steps from the snapshot and card just written by A on that build. AB runs all 92 steps from spire6 without interruption. Each build runs 184 steps in total. B never reloads archived spire7. Absolute input starts and durations are right for 19 at 138026, up for 17 at 138047, down for 14 at 138075 and right for 16 at 138091. Use RTC 1000000000, KON_LATE=1 and raw image output. Each directory retains log, result.json, frames, card and snapshot. runner.sha256 identifies the tested file. Set the frame limit to the endpoint plus one. The table uses stop cycles from the log. Snapshot g_base is recorded separately.

| Path | Sample frames | EE cycles at stop | v12 snapshot SHA256 prefix |
|---|---|---|---|
| A | 138073 | 679343423553 | f3b4fdce4b48 |
| AB continuous | 138073, 138116 | 679554988635 | 58c9c6790e92 |
| B reloaded | 138116 | 679554988631 | 40415d63b404 |

Both 2091dd3904d3 and d44ba77dbc5f match every row. Final hash prefixes are 98c624ce3be6 for RGB, e4c49ace8bf6 for EE main memory and 4c72a8e9a707 for the card. **AB normally reports state_match=false** because that field compares against archived spire8 from a split run. The probe checks each path against its own full-state hash and exits nonzero on image, card or path-specific state mismatch. It reports cycles separately. For layout or rendering changes, first check format, resolution, card selection and frame order, then compare the same logical state. This probe covers neither performance, audio waveforms, physical controllers nor widescreen presentation.

An extra sample on the older build showed 14 differing file bytes as early as 138074 between continuous and reloaded runs, with identical RGB and 32 MiB of EE RAM. The first difference at file offset 0x20045c4 was g_base, 679343423553 versus 679343423549. At 138116 the difference reached 15 bytes. Saving A and continuing to 138116 without restarting produced the same A hash and matched the continuous run's final cycle and image. Inspect machine_state, load_state and run in local runtime/src/system.cpp, especially the restored budget, due events and kernel service order. The root cause remains open. In an earlier port sequence pier→map→joined took three more cycles than pier→nojoin, with five matching frames. That test omitted KON_LATE and used different audio capture settings. Avoid a fixed cycle correction.

## Cold read after changes to game card loading

```sh
python -B research/probe.py .local/run/ports/2f1c5779f2f4155f46eb6ebc9637847017cad4fbf7456a03ff38bb63509361e0/build/ps2run --cold
```

Copy card one from saved, cold boot without a snapshot and reuse the six presses from coldread2. Compare dimensions and RGB at 1990, 2150 and 2690 and verify that the card stays unchanged. The initial review checked the archived coldread2 log, three PPM/PNG pairs, the saved card hash and the shared slot-five card hash prefix 7dc923d9aaeb in rh168 and mariacold. That review validated the command and interpretation against existing artifacts only. It did not rerun this cold read on the new build, test new-build writes or verify reverse compatibility.

## Limits of the existing evidence

- At QA 0fa7d63, main1→fake76 reached 1029099 with 1432 segments, 58260 input edges and 2471 frame records. Checks covered declared parent snapshot and card hashes, frame boundaries, input.txt and log hashes, logged buttons, load frames, stop reasons, RTC and environment lines. The first two manifests lack settings but their logs agree. A total of 30 non-overlapping exports cover the path. jp-port.txt already includes jp-battle.txt. This review did not rehash every raw card, snapshot and image. Manifest continuity and concatenated input text alone cannot establish a drift-free continuous run.
- qa/export.py validates the selected path internally and skips the link from --after to its first segment. Replay in qa/chain.py binds the original runner and starts from the archived parent to compare images and cards. Repeated single-segment passes can hide upstream differences. Record takes the runner hash at recording time. An old log cannot independently identify the binary. For optimization comparisons preserve the executable hash, actual settings and initial state identity. Compare continuous runs with continuous runs and split runs with split runs.
- At QA f80dcf6, g14→g15 and g15verified both ran 709 steps with 14 edges and matched on two frames, card and snapshot. g15omitted removed the confirm at relative frame 1, pressed at absolute 352324 and released at 352330. The first differing sample at 352748 had 31543 changed pixels with a peak difference of 254. By 353031 the images matched again while EE memory still differed by 3489 bytes. Keep an intermediate sample to catch this failure. The tower routes upsidedown and trainspire had different starting points and inputs. Both report caout1, but at heights 72.52 and 146.35. They cannot establish spontaneous drift under identical input.

```sh
D=.local/test/pc/jp-d878416f
python -B qa/check.py diff "$D/g15/frame_352748.png" "$D/g15omitted/frame_352748.png"
python -B qa/check.py diff "$D/g15/frame_353031.png" "$D/g15omitted/frame_353031.png"
python -B research/observe.py --stats upsidedown trainspire g14 g15 g15verified g15omitted
```

Expect the first diff to exit 1 and the second to exit 0. See [read-only observations](observation.md) for game fields and limitations.

## Cross-build test of slot five and the faux dowager battle

```sh
# Recheck existing evidence without launching the game.
python -B research/bridge.py --check .local/invest/bridge-_md_yjbc
# Run only for a new Japanese candidate. Defaults to rc/ja versus jp/build.
python -B research/bridge.py
```

Optionally pass `--candidate PATH`. Each executable, cache and card is copied or created in a separate private directory. Each log contains the actual command and output. See results.json for the comparison.

| Build | Path | ps2run SHA256 |
|---|---|---|
| Original QA | .local/run/jp/build/ps2run | 2091dd3904d34afe12d7120ae4472aa865d10d43787183c20c1dff5159ef59f0 |
| Japanese candidate | .local/run/rc/ja/ps2run | d44ba77dbc5ffc8163bab38dc370c80345b3155bc1502cb7d279a03c53a2d71b |

**Regular save.** Both booted from QA's rh168 card without --load-state. The 11 mariacold presses included one Down each at 1910, 1950, 1990 and 2030. Frame 2066 showed slot five, Lv12, Seaside Abbey, 4 hours 16 minutes. Frame 3190 returned to the altar and 4500 was the final sample. Both builds matched all three archived 512×444 RGB frames. Physical card slot 1 held game save slot 5. Each read 295 pages without writes or erases. Both initial and final cards hashed to 7dc923d9aaeba3720b2d861a9347de44f97b5b611b73df6ef2a2794097e0316f. Both stopped at 4501 after 22148410720 cycles.

An additional snapshot at 4500 showed sbf1a, position (0,28,139.75) and daytime 668 on both builds. Order, levels, HP/MP and maxima for six members matched rh168. The first four had HP 70/80/80/40 and MP 27/43/66/6. EE main memory SHA256 began ab21d5384bf1.

**Cold-read snapshots differed.** The original QA SHA256 began 2e40ae5cea28 and the candidate 92b2b3208b22. Only offsets 0x240–0x242 differed. The PS2STATE v12 header and ee tag occupy 0x14 bytes. Cpu follows with 32 registers plus hi/lo at 16 bytes each, then three words for sa, pc and budget. This puts the difference at Cpu::base. QA held 0x004f9480 and the candidate zero. All remaining bytes matched. See runtime/include/ps2/cpu.hpp, call_quiet and dispatch in runtime/src/dispatch.cpp, and the relocatable_ branch in recomp/codegen.cpp. Relocatable modules use this field. The QA cold boot logged 19 EE on-demand translation misses and the candidate zero. Translation coverage could explain the difference, but the final write has yet to be traced. The tool reports raw values and full hashes and accepts only equality or this exact pair in the observed direction. General snapshot interchangeability remains unproven.

**Connecting the tests.** Each battle directory received its own unchanged card from the cold read. Both loaded QA's fake72 snapshot ca98a9753a14 and ran 2386 steps with the 99 presses from fake73. Checks on 99 record links from rh168 to fake73 covered parent states, cards, programs, versions and frame boundaries. Actual runs covered the slot-five cold read and shared later QA starting point. The 98 intervening segments through fake72 received manifest checks only. The test did not replay the entire route from altar to throne. Each build captured all six frames in one uninterrupted battle.

| Frame | First four party HP | Enemy HP in slot order |
|---|---|---|
| 1022525 | 55/70/110/61 | 197/0/3/30 |
| 1022981 | 36/70/110/61 | 119/0/3/30 |
| 1023448 | 36/70/110/61 | 26/0/3/30/31 |
| 1023804 | 36/70/110/61 | 0/0/0/17/31 |
| 1024198 | 36/70/105/61 | 0/0/0/0/19 |
| 1024544 | 36/70/105/61 | 0/0/0/0/0 |

Both sets of six frames matched QA images and both cards stayed unchanged. `PS2_TRACK=746034,e10` covered four party and eight enemy records. Per-frame changes reconstructed the slots. The first four party records were 0/4/11/14 with MP 18/48/65/0. Both change sequences hashed to prefix c112392e613b. The first enemy slot reached zero at 1023513 and other enemies remained visible at 1023804. Both stopped after 5040886109651 cycles. The battle endpoint matched the SHA256 in QA fake73 and fake73check, d30ab9ca4fd3a7ee3c38a36d33cea5fdb52837092d999563372655b7434f8f2d. This test leaves subsequent victory text, other languages and the rest of the route unverified.
