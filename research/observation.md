# Read-only observations on the Japanese build

Run these commands from the repository root. The observer prints one JSON record per argument in order. It reads existing QA segments without running the game, loading states into it or writing snapshots to disk.

```sh
python -B research/observe.py control-no-left cabin control-repeat north sail port
python -B research/observe.py --near 2 face open loot exit captain orders crewman lefttalk
python -B research/observe.py ladder deck hatch hold arrival quay aboard
```

The observer checks the Japanese disc SHA256 recorded in proof.json, the actual snapshot SHA256, the PS2STATE v12 header and a fingerprint of the Japanese ELF's static region. For a delta against a base state it asks zstd to decompress into memory. Only the tested Japanese x86-64 runner layout is supported. EE addresses below are relative to RAM at snapshot offset 0x5c4. These offsets do not apply to memory cards, PCSX2 states or other languages.

| Field | Source and limitations |
|---|---|
| map / load_map | Short identifiers at 0x7b7840 / 0x8271cc. The following segments confirm snb1a → snf1a at ladder and snout → snf1c at hatch. Treat differences as transitions. Equal names can still occur during fades or scripts. |
| map_key | Reverse lookup in the game's three-level scene table. At 0x61c400 the game calls 0x4c9a80 with a category character, area index and scene index. Categories occupy 0x150 bytes each from 0x6ae770. Each area record occupies 12 bytes and +8 points to a table of fixed 20-byte names. Only exact matches yield zero-based indices. Ship keys are [s,13,index] with deck 0, entrance 1, initial cabin 2, captain's room 3, lower entrance 4 and room with two sailors 5. The port is [s,0,0] and the throne room [c,3,7]. The save format for these locations remains unverified. |
| data_index | The resident DATA.DAT directory at 0x8e5d80 has 3499 entries of 64 bytes. Match the main asset by scene name for a zero-based archive index. Japanese examples include cabin snb1a=235, deck snout=1301, captain's room snf1b=356, sailors' room snb1b=265 and port saout=1229. The relation to script IDs is unknown. |
| xyz | Float position at 0x7b7b00 with fourth component 1. Every component must agree within 0.001 with the copy at 0x7b77d0. Z runs along the ground and Y is height. Compare coordinates only within the same map. |
| facing_xz | Negate the floats at 0x7b7b10 and 0x7b7b18 and check for unit length. With the fixed cabin camera right is +X and up is +Z. After camera rotation interpret these as world vectors. |
| message | Signed 16-bit value at 0x7454b2, read at 0x4cb8a0 and cleared at 0x4cc540. Visible dialogue or item text in open, loot, orders, guard and arrival gives 1 or 2. The wake menu and walking in cabin give 0. This alone cannot identify every prompt awaiting a button. |
| field_mask / hint | A 32-bit value at 0x7b7804. In verified scenes u32[0x7b50a0] is 0x7b76d0. Code at 0x54ec70 and 0x54ece0 sets and clears bits at +0x134. The checks at 0x54eca0 and 0x54ecc0 each test one of the low two bits. Ship movement usually shows 00ffffff and scripts or transitions can show 00fffffd. Menus and dialogue have other combinations. Use the hint alongside map consistency and message state. Never drive automatic input or assert success from it. |
| near | Optional. Count at 0x8e476c, entries every 16 bytes from 0x8e4770, player first. Check against corresponding entries at the end of the object table at 0x7b7b00 with stride 0x3e0 and count at 0x7fb7b8. See 0x54d414..0x54d480 for the stride. Sort by 3D distance. delta_xyz is target minus player. Slot numbers establish neither identity nor interactivity. |

## Quick checks

- At step 8960, control-no-left has XZ (33.00,41.54). Both cabin and control-repeat have (3.86,41.48) facing left. An independent right/down run moved from (33.00,41.54) to (41.75,38.25). The directional signs agree for all four inputs.
- On deck, north, sail and port give (26.00,−79.10), (45.87,−11.35) and (26.22,44.30) for up-right then up-left. Position stays fixed from face to loot. Moving down in exit changes Z from 67.75 to 5.41.
- The nearest target is about 8 units away when talking to the captain in orders, the right sailor in crewman, the left sailor in lefttalk and the father in tell. The left sailor is compact slot 2 and the others slot 1. This distance applies only to those stopping points.
- Prefer existing evidence. If frame-level checks are needed, enable `PS2_TRACK=7b7b00,20` for position and facing or `PS2_TRACK=7454b0,4` for the message halfword on the next QA segment. Check against visible motion and map identity. Cutscenes and battles can retain previous map values.

## Port dialogue and audio waits

```sh
python -B research/observe.py --audio slot scene cabin main1 map stock2 coast wait
```

- `page_hash` takes the first 12 hex digits of the SHA256 of the nonempty text buffer at 0x745a7c, terminated by zero within 512 bytes. It omits the text itself. The original dialogue checks used message 1 and 2. The current observer also checks 3. Matching buffers can still have text appearing progressively. In older Japanese samples stock2 matches harbor and coast matches wait. The two pairs differ, distinguishing adjacent stalls. A closed page can leave stale data.
- `stream.pending` is the signed request at 0x70424c. Negative values indicate special states. `track` and `status` are the stream ID at 0x818bd0 and hexadecimal state at 0x818bf4. At 0x579930 the game polls channel 0. Dispatch at 0x579978 requires status 0, track −1 and a nonnegative request. One observation of −1/5000 can mean playback is stopping. Check for a transition through 6000 back to 0.
- `waiting_for` reads 0x843aa0 only when 0x843aaa is 1. For port request 33, `awaiting_start` reads bit 0x20 at 0x84cf27. At 0x5ab320 the game calls 0x579a80 to check the track and status 5000. A match clears flag 9533 at 0x5ab344 and then waits for playback to end. If playback has yet to start, 0x5ab36c still checks this flag. Input reaching 0x5ab40c alone cannot establish that the story can advance. **Observe the wait without changing its conditions.**

### Minimal regression test

The earlier runtime missed MTXADPCM's first expected interrupt when title music started. At begin, both Japanese channels were already looping at 0x12838 while the first interrupt address was still 0x2808. After slot, the IOP stop request remained at module offset +0x36e8. It never reached the +0x28bc branch that clears the request and enters 6000. The visible stall came later when the port event needed a key-item sound and dialogue could no longer finish. Older snapshots retain the problem.

1. Compare identical cold-boot input with `PS2_SPU2_KON_LATE=1` on supported runtimes. This option handles 32 samples per batch. The [upstream implementation](https://github.com/exoteric33/ps2-native-recomp/blob/041bc897304148e6a39578b00655781008d6cdef/runtime/src/iop/spu2.cpp#L878-L898) tests environment variable presence, so even 0 enables it. Unset it for the control. The [PCSX2 reference](https://github.com/PCSX2/pcsx2/blob/08745a627738cb0c0f5413d79284904042610970/pcsx2/SPU2/spu2sys.cpp#L341-L363) handles pending key events on the sample clock and its [mixer](https://github.com/PCSX2/pcsx2/blob/08745a627738cb0c0f5413d79284904042610970/pcsx2/SPU2/Mixer.cpp#L170-L185) checks IRQA on block fetch. The timing granularity differs.
2. Inspect `PS2_TRACK=818bd0,28` in main1/log first. For the original Japanese input expect track −1 and status 6000 at f2094, zero at f2096, track 1 at f5008 and status 5000 at f5014. The older scene still shows −1/5000. Positions and facing in main1 and cabin match at f8960, an independent check of the segment boundary.
3. Japanese main4 and the older map agree on position, facing and text fingerprint at f27020. In main5/log, track 33 appears at f27336 and status 5000 at f27342. Playback stops at f27540, clears at f27542 and returns to track 7 at f27546. In main5 at f28040 the message is gone and the mask returns to 00ffffff. Up in main6 changes Z from −310 to −243.75 facing +Z. The option affects every voice. Check voice stealing, sound onset and repetition on reload, in battle and during consecutive effects.

## First battle and return

```sh
python -B research/observe.py --audio crossing battle slime command round1 result reward drop field2b village
```

`view` identifies the currently bound scene. See the [display notes](display.md#scene-binding-in-the-japanese-build) for addresses and reciprocal pointers. Segment names describe the intended action before execution and can differ from the resulting state.

| Japanese segment | view | Observation |
|---|---|---|
| crossing 29270 | local | Port exit bridge, saout |
| battle 29760 | world | World map with a stale saout string |
| slime 30240, command 30330 | battle | Fight and Attack choices, message 0 |
| round1 30810 | battle | Turn text, message 2 |
| result 32940, reward 33200, drop 33520 | battle | Victory and rewards remain in battle view. The first two have message 3 and music has already returned to track 5. |
| field2b 38340 | world | Back on the world map with the battle camera slot retained |
| village 42390 | local | Village maout1, key [m,0,0], position (110,30,−30) |

The tool suppresses stale room coordinates for world, battle and unknown bindings. The world uses separate coordinates below. At village entry `near` returns null if the compact table's first entry disagrees with the player. Battle view includes results and transitions. It alone cannot identify who acts, whether input is pending or who won. Compare the endpoint image and preceding input for each segment.

## Vista Harbour and time of day

```sh
python -B research/observe.py port31 port49 port50 port52 port53 port55
python -B research/observe.py fake7 fake8 god99 fake13 fake14 fake22 fake30 fake31
```

**Check clock.phase and clock.tick first when waiting for daylight.** Moving around the port in port30, 31, 32, 35 and 44 left time at 1433, night. Outdoor movement from port45 through 49 reached 2099. At port50 it wrapped to dawn at 10, followed by 104 at port52 and 215 at port53. Returning to saout in port55 gave 227, day. At fake22 access in sdout was blocked at 1725. By fake30 it was dawn at 107 and fake31 ended in cbb1a at 159. These samples cannot pinpoint the exact frame access opened.

| phase | Code | Game ticks |
|---|---|---|
| dawn | 2 | 2100–2159 and 0–119 |
| day | 0 | 120–1139 |
| dusk | 3 | 1140–1319 |
| night | 1 | 1320–2099 |

Japanese gp is 0x70c070. At 0x540bd0 the game checks u32[0x7041c8], increments u32[0x704a70] and wraps at 2160. Additional conditions precede the call at 0x5fb4c8, so enabled reflects only the switch. Code from 0x54018c divides the clock into eight lighting intervals using 20-byte records at 0x6b6e70. At 0x5402c4 a jump table at 0x6deff0 maps them to four phases. Code at 0x5ef9f0 writes 0x70552c and 0x705530. The first is read at 0x5efa20 and the second has a separate writer at 0x5efa14. The observer uses the first and warns if the fields and table disagree. Inns and scripts can set time directly. In way84, 0x704a70 reset to zero while 0x704a74 remained 1986. Childhood segment headnorth has enabled=false, so there is no time estimate.

**ticks_to_day counts game ticks until the day interval.** Free movement takes roughly two directional input frames per tick. Count simultaneous diagonal directions once. The final 282 frames right in fake7→8 added 141 ticks. Right, up-right and right in god99→fake13 totaled 356 frames and added 178. Down-right and down in fake13→14 took 353 frames for 177. In port52→53 the same directions took 223 frames for 111. The 847 ticks at port31 imply roughly 1694 effective movement frames. Check the rate over a short world-map walk first. Towns, menus, collisions and encounters affect it. Battle time stayed at 1945 from fake26 through 28. Idle waiting remains unverified and daytime alone cannot establish quest access.

## World-map navigation

After verifying scene binding, `world` requires the four-component positions at 0x7b7b00, 0x7abd40 and 0x8e5750 to agree within 0.001. Disagreement during a transition gives null, as in apple15. The local map mirror at 0x7b77d0 misses the target by 1.63 in field2b. Navigate by x and angle_deg, where the angle is atan2(y, −z) in degrees. The radius hypot(y,z) is usually near 1006. Use the shorter arc across ±180°. Map tiles and geographic coordinates have yet to be calibrated.

- Right in fake7→8 increased x from 670.56 to 847.54. The up-right portion of god99→fake13 accompanied a rise from −52.368 to −46.891 degrees. Down-right then down in fake13→14 reduced it to −57.344.
- Between port50 and 52, including the port51 encounter, x stayed at 250.39 while the angle changed from −8.741 to −19.684. Down-right then down in port52→53 reached 326.54 and −30.798. Port entry port55 descends from port53. port54 branches from port52.
- facing_x_angle gives heading components. Right increases x and up increases angle. The tool checks the local facing vector against sin/cos of 0x7b7888 before reporting it. It omits god99 because the two disagree. Facing cannot predict actual motion when turning or blocked.

## Input and battle state

```sh
python -B research/observe.py --audio village orders guard wait fake22 fake23 way71 way72
python -B research/observe.py --stats slime round1 round2 victory result g14 g15 fake65 fake76
```

- For nonzero message, inspect text. At 0x632bf8–0x632c18 the game caps f32[0x745a78] at i16[0x745a74]. village is still printing at 24/29. orders remains in state 1 at 46/46. Extra conditions at 0x632ea8–0x632f54 govern entry to 2 or 3. guard shows 2 and result 3. Treat these as page states only. The older wait has finished printing but still awaits track 33, so the tool prioritizes audio pending. After successive inputs in fake22→23 the position holds while message goes 2→0 and mask 00fffffc→00ffffff. Complete text alone cannot establish a wait for confirmation.
- 00fdffff suggests an encounter transition. With no input in the second segment, apple15→16, way71→72 and sword6→7 reached battle after 411, 323 and 408 steps respectively. Check for an encounter first. 00ffffff and verified coordinates only suggest trying movement. The black frame in fake20 can also have that mask. Battle menus slime and command both have message 0. This does not identify the actor or command cursor.
- With --stats, party follows up to eight pointers at 0x799db0 to the first empty entry, including reserves. Records start at 0x788030 with stride 0x15c. Five i32 values at +0x148 give level, max HP, HP, max MP and MP. Slots identify records only. Hero HP went 24→20→18, then 6 in esc2, 3 in retesc2 and 32 in wakeup. In round2 the father leads the party with 409 HP and 65 MP. The first four in way84 have 98/87/106/73, member two in fake65 has HP 0 and the first three in fake76 have 108/110/68 after a departure. Another table at 0x799dd0 still retains the departed character in fake76.
- enemy_hp checks the first eight slots only under a battle binding. Starting at 0x7464e4 with stride 0x12c, require a nonzero +12 pointer aligned to the group table at 0x748580 with stride 0x1e0, then read i32 at +24. The first battle starts at 7/7/7. After 5 damage to A, round1 reads 2/7/7. round2 reads 0/7/7, victory still has 0/2/0 and result is all zero. The first slot goes 1→0 in g14→15. fake26 has seven slots. Escape, reinforcements, transitions and results can leave stale values or gaps. Confirm the outcome from game text and subsequent state.

See [short replay comparisons](replay.md) for segment boundaries.

## Independent check after boarding

Both enemy slots in port51 have 34 HP. Time stays at 227 through port55→58→59→60→62. On the automatic voyage in port59, enabled becomes false, world.x is −257.39, angle is −46.888, heading is west and mask is 00fffffd. By port62 the party is in meout with HP 108/103/64 for the first three. Exclude this voyage from walking estimates despite the available world coordinates.

## Two ways to reduce screenshot checks

These commands use the same Japanese segments and state validation. They decompress existing endpoints in memory without operating the game or card.

```sh
python -B research/trail.py den85
python -B research/trail.py den89 --depth 3
python -B research/pockets.py lura50 wing ribbon mirror
python -B research/pockets.py den122 hat ribbon
python -B research/pockets.py den124
```

### Compare attempts from one starting point

`trail.py` defaults to one level and the same letter prefix. Pass `--prefix ""` to include other prefixes. It follows parent links, checks frame, state and card continuity in proof records, and verifies actual endpoint and input hashes without rereading cards. Each level sorts by end frame. `+1:←↑×45` means holding left and up together for 45 frames starting at offset 1. A dash marks no input. Each segment has its own waits, so concatenating the button strings would lose timing.

- In the den cave series, den85 has the most direct branches, 17 totaling 2277 frames. Five end with height change −20 while ddb2 loads ddb3a, four show possible encounters and two turn in place. Eliminate repeated attempts before opening relevant frames. Endpoints cannot trace the pit edge or prove that the player stood still throughout.
- From den89, 40 frames left ends at the same point in den110. R1 for 47 frames changes only facing in den111. Up-left for 45 frames to den112 gives X −13.8 and Z +30.8. Left for 39 frames reaches height −8.03 at den114. Up-left for 40 more changes maps in den116. The alternative den90 has no verified binding. Continuing without input to den91 reveals ddb3a at X50 Z−5. Never subtract coordinates across maps.

### Find owners, bag counts and battle item slots

With no search terms `pockets.py` lists the party and bag. Multiple terms match any name fragment, English alias or quoted item ID such as `'#155'`. Names are romanized from Japanese. The tool also accepts Japanese search fragments. Slots start at 1. Battle brackets describe a two-column, three-row grid. An asterisk marks a possible cursor only. It cannot establish who can act, item availability or the current field inventory page.

- Use the party records above. The name is at +0x3a and 12 u16 IDs start at +0x108. Decode item names as CP932 at 0x7526e0 + 160 × item ID. Verify the zero item and bag label at 0x79adfc, then read u16 IDs from 0x79ae06 to the first zero and counts in parallel from 0x79b00e. In port96→97 hero slot 12 changes from mirror to ribbon. Bag slot 17 changes from ribbon to six wings and the mirror moves to slot 22. In lura50 the ribbon is in hero slot 11 and bag slot 17 contains four wings.
- In battle, u16 values at 0x747eb0 and 0x747eb4 are candidate cell c and page p. Report slot 1 + 6p + 2(c mod 3) + floor(c/3) only when exactly one character's six entries from +0xe8 match that page's IDs after masking their high bits. den120, 121, 122 and 124 yield 1, 5, 8 and 11 respectively. Confirming at den122 used the hat in den123. The other branch selected the ribbon in den124 on page two, row three, left. den119, 123 and 125 show no candidate. Menu caches can persist. Verify critical choices against the picture.
