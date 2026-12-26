# Bianca shared engine refactor

**Goal-driven work packet** | [v0.1.5-preview](https://github.com/K1ngst0m/Bianca/tree/v0.1.5-preview) at `80d27bc` | Build 35 · API 1.7

> Give Bianca a faithful, fast C++ game core with independent presentation, and make new characters, dialogue and gameplay possible without editing PS2 internals.

## Start here

Start with the [C++ contract](../engine/README.md) and [verification log](engine-evidence.md). The player and display-free host link the same simulation. The original game program and data are still required. Nothing in this packet replaces its rules.

The first interaction was the Japanese church save and refusal. The negative control failed at the expected input. The shared reader then matched the reference in shadow mode and on its own. Start a new migration with that same sequence. Switch one verified field at a time. Keep the independent reader for unverified fields.

**Finish line.** Close the refactor only when all five outcomes below have reproducible evidence. A change in directory structure alone closes none of them.

- [x] The player and an independent host drive the same rules, timing, world, battles and saves through a versioned interface. Either presentation can be removed from a headless run.
- [x] A recorded journey and its branches preserve original decisions, movement, rewards, music cues and ordinary save results across client changes and restores.
- [x] Feature and renderer code can operate without knowing EE addresses, generated labels, disc offsets or private checkpoint layouts.
- [x] A new conversation, party member and gameplay rule work through supported extension points. Disabling them restores the original path and preserves the player's adventure logs.
- [x] Comparable timings establish the cost of the interface, the gains from optimization and the slowest verified hardware for each playable profile.

**Scope of the checks.** The five outcomes refer to the recorded fixtures, the support character example and measured machines. Native Windows, handheld pacing and period hardware remain unverified. The integrated GPU misses the HD 2x target. See the [coverage limits](engine-evidence.md) before using an observation in a new client.

The first pass preserves behavior. Ship deliberate rule or art changes separately and make them optional. The final scope excludes a new presentation, a new translation, a DS content distribution and a complete Debora storyline.

## One simulation, independent presentation

| Owner | Responsibility | Boundary |
| --- | --- | --- |
| Bianca C++ core | Advance time, own RNG, maps, collision, triggers, actors, dialogue, party, battles, audio timeline and saves | Sole writer of simulation and card state |
| Edition adapters | Run locally translated code and the pinned runtime, decode verified observations, apply authorized actions | Isolate EE, IOP, VU, GS, SPU2, hook sites and version differences here |
| Bianca player | Original rendering path, native drawing where proven, HD UI, motion, retro modes, CRT, controller prompts and PC features | Consume the core, submit input and requests |
| Headless host | Replays, input, observation and optional presentation | Consume the same facts, keep presentation choices local |
| Tools and QA | Python for builds, extraction, pack authoring, traces, benchmarks and independent comparisons | No Python dependency for offline play or per-tick work |

Preserve the existing binary protocol as the implementation moves behind the C++ interface. Keep the parity harness and Japanese reference independent of the new decoder. Measure process overhead before considering a C ABI.

Bianca owns the public C++ types, headless library target, adapters and contract tests. Consumers own their bridge shims, decoders and presentation tests. Deliver versioned headers, link instructions and a synthetic request/response recording together. A clean consumer build must link locally prepared objects without copying source files or importing a window system into the core.

### Session contract

1. **Open.** Verify the logical disc hash, executable identity, runtime revision, profile, rules and supported capabilities. Negotiate a major/minor version. Reject incompatible majors and missing required capabilities. Treat optional unknown fields as unavailable. Never guess an edition from a serial or reuse another edition's offsets.
2. **Step.** Consume one complete input sample at the existing VBlank boundary with the recorded order, edge behavior and status latches. Return after the same boundary as the old host. Preserve sub-rate game updates. Pause and redraw advance no ticks. Speed controls change scheduled work without multiplying audio pitch or changing event order.
3. **Observe.** Return immutable state plus ordered events. Key static map data by edition, map and revision. Reuse buffers for dynamic data. Document units, axes, timing, ownership and lifetimes. A borrowed view expires at the next mutation. Clients copy what they retain. Use bounded binary records in the live path and JSONL for offline inspection.
4. **Act.** Initially accept only the existing raw controls. Introduce typed requests for validated actions as their semantics become proven. Resolve each once at a safe tick, check control ownership and reject stale targets without mutation. Preserve raw replay as a separate input mode.
5. **Recover.** On load, map replacement or restore, invalidate stale handles. Publish a complete first view with a generation, tick and event cursor. Deliver subsequent events in sequence exactly once. A gap forces resynchronization. A client joining mid-dialogue can rebuild the scene from current data without replaying boot, rewards or one-shot sounds.
6. **Save and close.** Distinguish original adventure logs and card writes from build-specific checkpoints. Preserve RNG, pending input and timing on supported restores. Keep the single card writer, locking, backups and failure handling. Close flushes committed work and releases devices and locks.

| Surface | Minimum facts for both clients |
| --- | --- |
| Scene and movement | Map, floor, loading, fade, control owner, camera intent, exits, static geometry references, walkable surfaces, dynamic collision, triggers and interactables |
| Cast | Stable character identity distinct from a spawned instance, model, position, facing, pose, action and visibility including offscreen actors |
| Conversation and UI | Text identity and resolved text, speaker, reveal position, ordered windows, service layer, parent dimming, choices, cursor, focus and input owner |
| Progress and battle | Story flags, roster, inventory, party stats, opponents, legal commands, targets, actions, damage, effects, rewards and save status |
| Sound | Current track, playback position, loop and transition state, ordered sound cues and stop events |

Mark unproven observations as unknown. Neither a nearby actor slot nor a render signature establishes identity or interactivity. Preserve raw diagnostics separately for investigating mismatches. See [observation limits](../research/observation.md).

## Execution and acceptance

### 0. Freeze the reference

- Pin the released tree, upstream `ps2-native-recomp` revision `041bc897304148e6a39578b00655781008d6cdef`, preparation version 34, generated build identity, bridge protocol, disc and executable hashes, clock, settings, checkpoint format, input schedule and initial card digest. Keep the original Japanese recording immutable. Use independent writable copies for every replay.
- Capture the old bridge output, independent raw observations, end memory and card hashes, window samples and timing before changing the first reader. Record whether the run uses original controls or PC shortcuts. Prove the comparator fails when one input changes.
- Use the consumer's actual parity manifests and commands. Save their exact invocation with the reference. If a fixture is missing, name the missing artifact and continue with independent tests. Never regenerate expected values with the candidate.

**Exit** when an unchanged repeat agrees, a negative control fails at the expected observation, and another developer can reproduce both. Keep the frozen executable available for rollback.

### 1. Prove one real interaction end to end

Run the following consumer fixtures in Japanese with default rules. Their clock and inputs are distinct from Bianca's longer town replay.

| Case | Required observation |
| --- | --- |
| Church save, 3,040 steps | Priest interaction, card selection, seven adventure-log choices, intended write, Continue and cold read from a fresh process |
| Service prompt, frame 49207 | Ordinary menu stack empty, six service choices, first item focused |
| Nested prompt, frame 49993 | Dimmed parent windows retain their selections. Only the child has focus, with **No** selected by default |
| Refusal, 450 steps | Correct return of control, no card write attempt and unchanged card bytes |
| Restore on either branch | Complete prompt and focus immediately, same next choice and result, no repeated write, reward or audio cue |

Run old and new readers against **one** advancing runtime in shadow mode. Compare each with the frozen reference at every step for raw input, position, control owner, scene, dialogue, options and focus. Compare the matched endpoint EE memory and whole card byte for byte. Then run the new reader alone through the old protocol, repeat the cold read and measure overhead. Do not issue duplicate inputs or saves.

**Exit** with zero unexplained differences and a measured cost inside the budget below. On divergence, capture the first bad tick, preceding checkpoint and smallest reproducer. Route the bridge back to the old reader while fixing the decoder. A matching final screenshot cannot clear a transient mismatch.

### 2. Expand the core and migrate both clients

| Order | Exercise | Exit evidence |
| --- | --- | --- |
| A | Ship from cold boot, 20,560 steps and eight branches | Input ownership, transfers, dialogue and branch outcomes match on every path |
| B | Vista port to Santa Rosa church, 23,880 steps | Three encounters, two floors, service and first save match through cold load |
| C | Walkability scans and scripted movement | Compare accepted and blocked movement, stairs, doors, floor transitions, offscreen triggers, followers and vehicles |
| D | Battles, rewards, story and recovery | Match targets, RNG outcomes, timing, party, item counts and cards after victory, escape, defeat, restore and later story checkpoints |
| E | Both clients and headless replay | Same input yields the same game facts with each renderer, with rendering disabled and across a client reconnect |

Migrate scene, actors, interaction, dialogue, battle, saves and sound in testable slices. For each slice switch the consumer only after shadow parity. Keep raw probes in QA. Remove the old production reader once both clients pass without it. Use the original save path as the final interoperability check.

Extend the recorded main route toward the ending. Keep the known assisted run with 8x EXP, 6x gold and 4x speed from its recorded changeover separate from 1x evidence. Compare each edition against its own reference. Do not infer a complete default-speed run or cross-disc equivalence from the assisted route.

### 3. Reduce maintenance cost without changing behavior

| Current entry points | Change | Proof before retirement |
| --- | --- | --- |
| [Runtime patch](../tools/runtime.patch), [builder](../tools/build.py), [Linux build](../linux/build.hpp), [Windows build](../windows/game.hpp) | Extract owned host, input, cards, audio and graphics logic into ordinary C++ modules. Keep a small, pinned integration patch and shared edition-specific hook definitions. Check expected matches and fail closed on ambiguity. | Fresh offline preparation on both systems, identical hook coverage, trace parity and a reversible patch against the pinned upstream |
| [Journal](../pc/journal_game.hpp), [books](../pc/books.hpp), [rewards](../tools/rewards.hpp), [model adapter](../models/adult.hpp) | Move raw reads and generated-code hooks behind semantic queries and actions. Migrate one feature at a time. | Feature-off equivalence, feature-on behavior, invalid-edition fallback and a dependency check preventing direct low-level access from features |
| [Development launcher](../tools/dq5.py.in), [player](../linux/player.cpp), RecompLauncher | Give preparation, options, precedence, profiles, language, Mods and upgrades one shared definition. Keep platform and build tooling thin. | A table of accepted and rejected inputs produces the same effective session everywhere. Test persisted choices, command-line overrides and fresh launches. |

Keep intentional source and player storage differences explicit. Change readiness markers, build versions and launcher manifests together only when compatibility requires it. Test retained-disc rebuilds, interrupted preparation, retry, and a subsequent launch without rebuilding. Never mark an incomplete build ready or overwrite another language's saves.

### 4. Prove extensibility with original test data

- **Party conversation first.** Register a synthetic dialogue conditioned on location, story flags and a party member. Test eligible and ineligible states, priority, speaker, optional portrait, fallback text, reveal, history, cancellation and reload. The conversation must leave story progression and RNG unchanged.
- **Character next.** Register a synthetic character, join and leave, participate in battle, save, reload and disable the pack. Resolve models, animation, party dialogue and roster references by stable IDs. Test missing visuals and a missing pack. This validates the path for a future character such as Debora.
- **Gameplay rule.** Implement one optional reward modifier through a typed battle outcome. Verify independent multipliers, limits, no effect on escape or defeat, and exact original behavior at 1x.

Use opt-in versioned data with validated paths, sizes, IDs, dependencies and deterministic conflict handling. Keep extension state in a versioned sidecar bound to the edition, profile, slot and base adventure-log fingerprint. Stage updates consistently with card commits. Test interrupted writes, mismatched pairs, migration, backup recovery and loading with the extension absent. Preserve the last good pair and a usable original save. Never silently synchronize cards across editions.

**Exit** when a feature author can complete all three examples without touching the runtime patch, generated units or edition offsets. Check Japanese, Chinese, English and Arabic layout, glyph fallback, right-to-left text and numbers. Publish only original synthetic fixtures. See [model Mods](model-mods.md) and [HD UI](hd-ui.md).

### 5. Optimize the measured bottlenecks

**Target.** Deliver smooth real-time play on progressively older PCs, aiming for 60 FPS or better even on hardware from around 2006. This hardware target is unverified. Name the CPU, instruction set, RAM, GPU, driver, OS and graphics API before comparing results. Test a current reference PC, Steam Deck, older discrete and integrated GPUs, then a named period machine. Report incompatible devices explicitly.

1. Record cold startup and warmed runs separately. Replay identical town crowds, forest turns, overworld travel, menu text, spells and battle damage. Measure simulation only, simulation plus observation, original graphics and full presentation independently.
2. Report tick throughput, CPU and GPU frame time p50/p95/p99, allocations, stalls, resident memory, VRAM, missed intervals and 1% lows. Compare alternating baseline and candidate runs on one machine with the same inputs and outputs. Exclude shadow instrumentation from shipping-cost measurements.
3. **Proposed initial budget.** Across five matched warm pairs, limit median headless throughput loss and p99 tick-cost increase to 5% each against the old bridge. Record noise and allocation deltas. Investigate unstable results before advancing. Tune budgets from evidence and record any change.
4. Start at 1280x720 output, 1x rendering, CRT off. Record HD 2x, 240p, 240i and CRT costs separately. At 60000/1001 Hz the interval is about 16.68 ms. For a proposed real-time pass, sustain 1x game time with p99 frame work inside that interval on every warmed route. Report unique motion updates, repeated presents and frame pacing separately. Preserve original pose cadence where required. Fast-forward and repeated frames cannot prove higher throughput.
5. Optimize the largest verified cost first. Reuse buffers, cache static scene data, reduce synchronization and redundant draws, then measure again. Replace hot translated routines individually only with matched deterministic results and a retained reference path.
6. Prototype native drawing for recognized geometry, actors, camera and UI only where it pays off. Route unknown passes through the existing GS path without omitting or drawing objects twice. If API support blocks older devices, measure a lightweight backend prototype before committing to it.

A performance claim needs a named device and a trace. A compatibility failure leaves that hardware goal open. Never buy speed by changing collision, input timing, story, battle cadence or music.

## Regression and handoff

Run the shortest affected fixtures per change. At integration boundaries verify the following player-visible cases.

| Surface | Checks |
| --- | --- |
| Motion and camera | Tree stability on frames 1129424-1129432, party and creature movement, camera turns and no interpolation through cuts |
| HUD and dialogue | English CRT Slime attack 39709-39843, Japanese HD damage 1131100-1131130, stable wide anchors during shake, English naming at 362932, Arabic shaping and aligned figures |
| Display and controls | Live widescreen and compatibility layouts, HD, 240p, 240i field phase, CRT feedback and toggles, keyboard, controller, pause and return to Steam |
| Persistence and audio | Adventure logs, quick slots, autosaves, dialogue history, per-language settings, sound cues, pitch at speed and clean shutdown |
| Distribution | Clean Windows and Linux player installs, Steam Deck, RecompLauncher preparation and upgrade. Label Wine coverage separately from native Windows. |

Use matching checkpoints and timing for every frame anchor. The [92-step boundary probe](../research/replay.md) records a four-cycle split-versus-continuous difference. Compare like schedules and retain the raw cycle count. Investigate any new drift. Internal snapshots are build-specific.

### Local starting checks

From a full checkout with the dependencies and patched runtime in [BUILD.md](../BUILD.md), run these checks without a disc. They validate fixtures, asset-free player tests and the session library. Install PangoCairo and OpenSSL development files for the optional layout and sidecar checks. The independent bridge runs above remain required.

```bash
set -eu
out=$(mktemp -d .local/run/engine-check.XXXXXXXX)
cmake -S engine -B "$out" -DCMAKE_BUILD_TYPE=Release -DBIANCA_NATIVE_SOURCE="$PWD/.local/run/native"
cmake --build "$out" -j4
bash qa/silent.sh ctest --test-dir "$out" --output-on-failure
for name in session boundary launch cost arabic model_pack; do
    python3 -B "tools/test_$name.py"
done
python3 -B qa/check.py lint qa/opening.txt 497 >/dev/null
python3 -B qa/check.py lint qa/jp-santa.txt 18520 >/dev/null
python3 -B qa/check.py lint qa/jp-assisted-flight.txt 18191 >/dev/null
```

Follow the [replay guide](../qa/README.md) for game runs. The local 18,520-step town fixture formats its card. Use a disposable blank copy. For a negative control the cabin replay omitting input 35 should match at 8890 and differ at 8960. Keep Linux runs inside `qa/silent.sh`, Wine in an isolated muted prefix without sound devices or audio sockets, and audio comparisons offline. Never retry with real sound.

Keep discs read-only. Keep generated game code, assets, cards, captures and private traces outside Git. Use a fresh private directory per run. No deployment, release or distribution of game content is part of this packet.

### Resume record

Leave one record per completed slice or blocker. Store raw evidence privately and refer to it by run ID. Resume at the first unproven check. Revert only the failing slice if a comparison, save or compatibility check fails.

```text
Outcome and scope
Reference and candidate revisions, protocol, edition, rules, device
Fixture, input digest, seed and card digests, RTC, command, tick range
Expected and actual result, first differing tick, evidence ID
Performance before and after, run count and variance
Fallback tested, remaining gaps, next executable action
```
