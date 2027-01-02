# Bianca C++ session

Use C++20 and CMake 3.20 or newer. The library and synthetic tests build without game data, SDL, a GPU or a network connection.

```sh
cmake -S engine -B build-core -DCMAKE_BUILD_TYPE=Release
cmake --build build-core
ctest --test-dir build-core --output-on-failure
```

Add `-DBIANCA_NATIVE_SOURCE=/path/to/staged/runtime-tree` to include movement, figure and menu tests against the matching host. Supply the repository root of the patched runtime, including its `host` and `runtime` subdirectories. OpenSSL enables the sidecar digest tests and PangoCairo enables offscreen layout checks.

## Drive a local game

Link the `bianca_core` target or use the repository root as an include directory and link `libbianca_core.a`. The player embeds the same sources. A prepared build from revision 35 registers its verified disc and executable pair before boot. Use the same engine headers as that build. The standalone library has no game or platform dependencies. Only the runtime adapter needs the bounded memory view.

Implement [Client](port.hpp) and call `bianca::connect(&client)` before entering the runtime. The client must live through the last tick. Disconnect with `bianca::connect(nullptr)` while the simulation is stopped. The unmodified pad path is the default. Set `controls` only for an exclusive driving client. Scripted presses, axis scripts and replays keep the connection read-only. Requests expire at the end of the callback. Only the first accepted request is used. An empty response on a driving connection means release.

```cpp
#include "engine/port.hpp"

struct Reader : bianca::Client {
    bianca::Cursor cursor;
    void step(const bianca::Session &s, const bianca::Sample &pads,
              bianca::Reply &reply) override {
        const auto &v = s.view();
        const auto delivery = cursor.consume(v);
        // Copy retained data here. An input for tick N+1 uses the stamp of N.
        if (controls && delivery != bianca::Delivery::stale)
            reply.submit({v.stamp, bianca::Intent::sample, pads.pads[0]});
    }
};
```

A synthetic exchange at generation 1, tick 10 and sequence 0 is covered by [test_session.cpp](../tools/test_session.cpp). Window 2 has row 0 focused. Submitting `{v.stamp, Intent::accept, {}, 2, 1}` returns `stale`. Row 0 returns `accepted` and schedules the original confirm mask for tick 11. A second submit returns `busy`. A stale request cannot consume the input slot. The caller still decides how long to hold a raw button. Confirm, back and advance generate a single pulse and reject held buttons.

Use [session.hpp](session.hpp) in feature code. Choose capabilities when opening and check `view.available` for data valid at this tick. The Japanese adapter exposes the complete initial set. Other verified editions expose scene and dialogue in the original view. The English edition also exposes `timeOfDay` when the clock table is valid. All four adapters also support [on-demand game semantics](semantics.md) in API 1.11. Use the return value of each query to check availability at this tick. Reject an unknown build upstream of the adapter. The digest pair comes from trusted preparation. The constructor checks its membership in the [edition table](../tools/editions.inc).

The first latch after restore is already sampled. Submit the next input only after consuming this view. Do not observe again for a redraw or pause. Strings, panels and arrays are borrowed until the simulation resumes. Copy retained values. Positions use native world units. Facing is the negated X/Z direction of the source transform. Window coordinates are native pixels. Raw text uses the active edition's encoding.

A new map, binding or reset invalidates scene handles. Actor instances are local to a session. Model IDs and slots alone cannot identify story characters. Call `session.reset()` on restore before observing even a numerically consecutive frame. Rebuild the current view on a new generation. Process events in sequence once per tick. A gap requires a fresh view. A dimmed parent can retain its cursor while the child owns input. A script can own a prompt with an empty command stack.

Include [geometry.hpp](geometry.hpp) for on-demand Japanese field collision. Call `session.collision(view.stamp, buffer)` on the simulation thread before resuming. Reuse the caller-owned buffer. A stale stamp, mismatched map or incomplete surface clears it and returns false. Apply each enabled prop transform to its local points. Triangle and quad indices are group-relative. Links alone do not establish an active trigger. A stationary actor alone does not establish a collision.

The latch reports logical focus. Presentation may lag it. For instance, the church menu becomes selectable on tick 49207 and first appears on display frame 49211. Keep the display timestamp separate and do not assume a fixed delay.

## Local verification

To link a diagnostic executable on Linux, set `BIANCA_GAME_BUILD` to the prepared CMake build directory, `BIANCA_RUNTIME_ARCHIVE` to the matching runtime archive and `BIANCA_GPU_ARCHIVE` to its wgpu archive. Use absolute paths. Reconfigure before switching builds. The optional `session_probe` target observes the actual pad latch in that executable.

Use the normal [silent replay procedure](../qa/README.md) on a new private card, substituting the diagnostic executable. Set `BIANCA_TRACE` to a new private file. For a frozen runtime older than build 35 only, configure `-DBIANCA_LEGACY=ON` and set `BIANCA_DISC` and `BIANCA_ELF` to the verified SHA-256 values. Each latch yields a binary record. [session_trace.py](../tools/session_trace.py) decodes Japanese observations offline. The frame-limit tick after the requested end state is separate from the measured interval.

Use [check_session.py](../tools/check_session.py) to compare independent observations. Freeze the original per-frame records as `expected.jsonl` and a `proof.json` with inclusive `first`, `last`, `ee` and `card`. Both digests are full SHA-256 values. Use JSON null if no card file exists. Supply the same fields for each compared tick. Include the EE and card digests in the candidate result. The comparator rejects extra or missing ticks. Preserve separate evidence of card writes even if the final bytes match.

### Replay without a display

Use a separate Linux build directory and a verified build 35 generated directory. Point `native` at the staged, patched source tree. Leave the existing desktop build intact.

```sh
out=$(mktemp -d "$PWD/.local/run/headless.XXXXXXXX")
cmake -S "$native" -B "$out/game" -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_COMPILER=clang++ -DPS2_GENERATED="$gen" -DBIANCA_HEADLESS=ON
cmake --build "$out/game" --target ps2run -j4
cmake -S engine -B "$out/core" -DCMAKE_BUILD_TYPE=Release \
  -DBIANCA_HEADLESS=ON -DBIANCA_GAME_BUILD="$out/game" \
  -DBIANCA_RUNTIME_ARCHIVE="$out/game/libps2runtime.a"
cmake --build "$out/core" --target session_probe session_driver checkpoint_test -j4
```

Use `$out/core/session_probe` as above. No SDL, WebGPU, display, image capture or inferred scanout time is needed. By default the software GS still produces pixels that game code may request. It can load ordinary checkpoints.

For faster simulation, set `BIANCA_NO_RASTER=1` at startup. This mode skips drawing and texture uploads. It writes version 14 checkpoints that only this mode accepts. A guest pixel download stops the run with an error (exit 6 in the frame-limited host). Discard this run's disposable card and restart from the last full checkpoint and matching input card without the switch. A card write can precede the download. Never retry against the just-written card.

### Restore and reconnect

Queue a checkpoint with [checkpoint.hpp](checkpoint.hpp). Only one request may be pending. The callback runs after the translated stack has unwound. On successful restore discard pending input, consume the new generation and wait for its first latch before submitting input. Do not restore a card from a checkpoint. Keep adventure logs and their backups separate.

Normal pressure defaults still write version 12. Version 13 adds 16 pressure bytes per port to the controller section for non-default pressures. Older checkpoints initialize pressure to 255. A virtual disconnect cannot alter the physical hotplug state. To test, link `checkpoint_test` as above. Use the silent replay procedure with a fresh empty working directory, an isolated card, no scripted controls and at least ten latches in one scene. Check for `Checkpoint restore passed`. The test writes two private snapshots and alternates restores in one process.

### Independent presentation (API 1.12)

Use [FrameStream](frames.hpp) from the existing client callback. Rebuild readers with matching headers and library, including the host if it previously skipped display registers in CPU mode. No client is installed in normal play.

```cpp
#include "engine/frames.hpp"
#include "engine/port.hpp"

struct Reader final : bianca::Client {
    bianca::FrameStream stream{{.collision = true}};
    bianca::Cursor reader;
    static void onEvent(const bianca::Event &e) {
        // Consume logical edges once in sequence order.
        (void)e;
    }
    void step(const bianca::Session &game, const bianca::Sample &, bianca::Reply &) override {
        auto now = stream.capture(game);
        if (!now)
            return;
        auto delivery = now->consume(reader, onEvent);
        if (delivery == bianca::Delivery::snapshot) {
            // Rebuild persistent state from now->logic without replaying edges.
        }
        const auto display = stream.span();
        // Publish now and display by value to the renderer.
        (void)display;
    }
};
```

Keep one stream per client. Capture once per input latch on the simulation thread. A renderer may retain immutable frames across later ticks and session destruction. For asynchronous delivery, move the cursor and event handling to the receiving thread and keep the queue ordered. Repeated draws never advance the game. Reset the stream and receiving cursor when switching games.

- **Logic**. Read the owned `logic` view, including windows, owner, messages and event stamps. A dropped tick or generation change requires a fresh snapshot. Check the stamp on `field`, `stage`, `screen`, `line` and optional collision data. Unavailable records have no generation. The copied line has no live session pointer. Resolve any session-specific speaker overrides inside the callback.
- **Transition**. Preload from `logic.loading` while rendering the current `logic.map`. `displayStage` can still show the outgoing cast when the camera and lead remain attached. Use the stricter `Session::stage` for script decisions. A zero `binding` means no scene is ready. Rebind on a new nonzero value and never interpolate across the cut.
- **Timing**. `screen` contains controller values. `logic.display.queued` and `.visible` distinguish submitted and displayed black fades. `queuedFlash` and `visibleFlash` hold verified field-strip RGBA, low byte red, alpha 0–128. Unknown effects stay absent. A CPU host calling the adapter directly must provide the live display page to track submissions. The initial front is unknown. `front()` can retain a previous scene across a black hold. Its stamp identifies the source of the field submission, not a universal delay for panels or subtitles.
- **Motion**. `now->motion[i]` is paired with `now->field.actor(i)`. Track the instance and animation separately. `action` changes on binding, a new clip number, activation or a clock rewind (including a loop). `animationSince` starts at first observation. `sampled` advances even at rest. `movedAt` and `previousMove` describe measured displacements, zero when unknown. Preserve repeated samples. Reset filters on a new segment. Use the original pose length for scaled bases. On the stage node, read validated `residentCoverage` separately from visibility, and `propClock` as the raw display word, independently of any interaction.
- **High refresh**. `now->motion[i].pose(alpha)` and `now->camera(alpha)` sample adjacent logic ticks. For a buffered renderer, `span().from` and `.to` hold successive distinct front submissions with their own source ticks. Use `ticks` as the elapsed interval and `changed` to notice page flips. Sample `motion(i).pose(alpha)` and `camera(alpha)` on that span. Zero selects the previous endpoint and one the current endpoint. Cuts snap to the new endpoint. `FrameOptions` configures displacement, camera direction and hold limits. Apply any additional smoothing only in the presenter. Keep collision, commands, dialogue and events on the exact logical tick.

### Story, characters, dialogue and turns

See the [extension guide](semantics.md) for an example that gates a line by party membership and story progress. Use the same stamp for every read. These queries are optional and independent of the original input, view and event stream.

### Progress and battle controls (API 1.7)

Call `session.flags(v.stamp, flags)` with an owned `bianca::EventFlags` buffer. The Japanese adapter copies the 10,240-bit global bank on demand. It rejects a stale stamp, an unknown scene or an unrecognized bank table and clears the buffer. `flags.test(id)` returns an optional boolean. Compare to `true` for an active flag. Checking only for a value would accept a known clear bit. Keep edition-specific meanings in a verified mapping. For local and temporary banks, use the [story query](story.hpp).

`v.battleCommand()` returns the single focused party or member command panel. Send `Intent::accept` with that window and row to press confirm on the following latch. The game resolves command availability. An accepted press does not imply a completed action. Enemy lists, dimmed parents and ambiguous transitions do not accept this request. Use raw input for target selection and cancellation. A hit can precede the displayed result by several ticks.

For a digital-only check, start with a frozen trace, the matching initial checkpoint and a fresh copy of the matching card. The first sample must already match. Use the same frame limit, RTC and game settings. Remove the input script and all press and axis arguments for the driver.

```bash
python3 tools/session_trace.py "$baseline" --buttons "$out/buttons"
BIANCA_BUTTONS="$out/buttons" BIANCA_TRACE="$out/actual" BIANCA_PROGRESS="$out/progress" \
  bash qa/silent.sh "$out/core/session_driver" "${run_args[@]}"
cmp "$baseline" "$out/actual"
```

The driver takes the next button mask from the recording. On a fresh confirm edge at a recognized menu it submits the candidate's current window and row. All other masks use raw input. Check the reported choices, end memory and card separately. `BIANCA_PROGRESS` logs the tick, generation, card status and flag availability. Each `flags` record gives the first bit number and value of one changed byte. Start with zero bytes after a generation change or an unavailable sample. HP and victory records belong to the preceding tick header.

### Combat and card I/O (API 1.6)

Use [battle.hpp](battle.hpp) via `Sample`. Each callback sees the current `card` status. Counters are cumulative for the process, even across checkpoint restores. Dirty pages still need a flush. A successful host file replacement increments `commits`. Formatting and saving can produce two commits. Use the slot and adventure-log fingerprint for save identity. Failure leaves the writer responsible for retry.

`combat.victory` is a one-latch tally before distribution. It reports original and applied amounts. Check later roster and wallet values for the actual result. Rejoining after the tally does not replay it. Treat `overflow` as incomplete evidence. `changes` compares HP at adjacent latches within one encounter. Party records have stable IDs within the adventure. Enemy indices are local to a slot and group. A gap, group replacement or restore discards the comparison. Do not infer a killer, legal target, escape, defeat or status effect from a difference alone.

### Playback (API 1.5)

`Sample::playback` contains a clock and borrowed spans. Each of 48 channels reports envelope phase, pending start and pitch. The recognized stereo stream provides a source sample position within its DMA ring. It cannot recover absolute song time. Key-on and key-off are requests. End and loop are decoded block boundaries, including short instrumental loops. Events use the simulation clock at dispatch, in processing order, with 32-sample audio blocks. Do not schedule effects from screen timestamps.

On `discontinuity` use only current channels. First attachment, recovery and overflow discard any partial event queue. No sound device is required. To audit, set `BIANCA_SOUND` to a new private file for the session probe, use `PS2_TRACE_KON=1` for independent key requests, and set `PS2_DUMP_AUDIO` to a private WAV path for chip output. Voice 0 through 23 of each core map to channels 0 through 23 and 24 through 47 respectively.

### Presentation and progression

Use the presence bits and optional values in [timeline.hpp](timeline.hpp). On the Japanese edition, `party` is the native order including reserves. Each `record` is scoped to the loaded adventure. Bad pointers, duplicate records and impossible stats invalidate the whole roster. An empty roster cannot establish character identity. The field pose is separate from the roster.

`music` reports the requested stream, the observed track, its channel status and any known script wait. A stream event means one of those values changed. A pending request alone does not establish audible playback. A reconnect starts with the current track and no repeated cues.

`display.camera` requires a matching live scene owner and a normalized forward vector. A scanout page identifies which submitted fade has reached the display. An absent amount is unknown, including the first frame after restore. `display.queued` can already have advanced. Use `session.ship(view.stamp)` for same-tick sail weights and the three gangway transforms. Missing packet submissions leave weights unavailable. No geometry or textures are distributed with the library.

## Optional party extensions (API 1.4)

Use the [sample packs](../tools/party_example.hpp) as an authoring example. They contain only original test data. The sample is a supporting party member with a victory ability. It does not reserve a native combat slot. This is a C++ host API. The stock player does not load untrusted native plugins or enable the sample.

1. Supply version 1 [data](party.hpp) to `Party::install`. Either the whole catalog registers or the previous one stays live. Pack names and the two components of qualified identifiers accept 1-48 lowercase ASCII letters, digits, hyphens or underscores. Treat these IDs as persistent, never as paths. Dependencies have to resolve without cycles. Each member and line must belong to its declaring pack. Duplicate IDs are errors. Resolve model, motion and portrait IDs against a trusted asset registry. Missing assets produce empty handles and leave the simulation intact.
2. Call `join` or `leave` on stable member IDs. At a safe dialogue boundary, pass the verified map, active story flags and language to `begin`. The host owns those facts. Unknown flags stay absent. The highest priority wins, then the lexically first line ID. The language order is English, Japanese, Chinese, Arabic, Spanish, Korean. Empty translations fall back to the required English line. Shape the complete UTF-8 string, respect the returned paragraph direction, and reveal through `visibleBytes`. See the [offscreen layout example](../tools/test_party_layout.cpp). Cancel leaves history unchanged. Finish adds a complete page once. History holds up to 64 line IDs.
3. On party changes, rebind [support](extensions.hpp) with `bianca::support(team.battle().value_or(bianca::party::Support{}).rule)`. Only the first eligible stable member ID participates. A non-default player boost takes precedence independently per reward. No multipliers stack. No call to the victory routine occurs on defeat or escape. Explicitly clear support with `bianca::support({})` when disabling the pack. A presentation reconnect alone must not change active rules.
4. For an ordinary save the trusted host supplies a [Store](sidecar.hpp) with a private directory under the existing single-writer lock, a validated profile name, SHA-256 and the platform's durable file writer. Before writing the chosen slot, call `bianca::stage(store.freeze(team, slot))`. A draft contains a copy, never live simulation pointers. Clear it with `bianca::stage(nullptr)` on completion, cancellation or restore. The adapter checks that the selected log actually changed. It publishes and verifies the new sidecar before the existing atomic card replacement. Failure leaves the previous card and sidecar usable. Identical retries are safe. A conflicting draft for the same fingerprint is rejected.
5. Load only using the exact selected adventure-log bytes and `session.disc()`, profile and one-based slot. A missing or invalid pair returns false without changing the supplied party. Use a fresh party per load and keep the base log usable. Old card backups select the corresponding immutable sidecars. No cross-edition copying occurs. Version 1 sidecars have membership only. A subsequent save uses version 2 with history and current reveal. Unavailable members and history stay dormant. A missing line cannot be resumed. Quick states need their own matched extension state.

The static library builds without third-party dependencies. With test dependencies installed, CTest also runs an OpenSSL-backed disk failure test and a Pango/Cairo typography test. The latter skips on missing local glyph coverage. See [test_party.cpp](../tools/test_party.cpp) and [test_sidecar.cpp](../tools/test_sidecar.cpp) for cancellation, malformed IDs and UTF-8, fallback, migration, interruption and recovery.
