# DQ5 replay guide

Run from the repository root with Python 3.11+, Pillow and zstd. Only text belongs in version control. Keep discs, logs, memory cards, snapshots and captures in `.local/test/{reference,pc}/<source-fingerprint>/`. Separate the sources by whole-disc SHA-256. A shared game serial does not establish a version match.

Run local Linux game checks through `bash qa/silent.sh`. This requires Bubblewrap and prevents access to host sound devices and session audio sockets. The wrapper selects dummy SDL drivers and a null ALSA configuration. `chain.py replay` uses it automatically. If isolation fails, stop the check. Keep sound checks offline with PCM files or logs. These settings apply only to test processes.

## Quick PC check

```sh
python3 -B qa/check.py lint qa/opening.txt 497
OUT=$(mktemp -d "$PWD/.local/test/check.XXXXXXXX")
bash qa/silent.sh .local/run/build/dq5 --language ja --headless --offset 900 --frames 497 \
  --replay qa/opening.txt --profile "$OUT/profile" --capture "$OUT/name.bmp" \
  >"$OUT/events.jsonl" 2>"$OUT/log"
python3 -B qa/check.py diff .local/test/pc/jp-d878416f/first/frame_01397.png "$OUT/name.bmp"
```

Each ASCII line has three fields. Give the zero-based relative frame, the action name and `down` or `up`. Use nondecreasing frame numbers. Events apply before the game simulates the indicated frame, so `up` releases the button for that frame. Start and finish with all buttons released. See `check.py` for action names.

The PC samples its first input at VBlank 1. With `--offset 900`, relative frame 0 takes effect at absolute frame 901. A run of N steps covers `[0,N)` and captures the result at `offset + N`. Check the stop reason and final frame in the JSONL log even on exit code 0. Headless captures show the raw game image. Test window effects separately.

`diff` compares same-size images pixel by pixel in RGB. It returns 0 for a match, 1 for a difference and 2 for invalid data. The right and bottom edges of the difference box are exclusive.

## Replay a local Japanese PC segment

```sh
python3 -B qa/chain.py replay cabin trial1
python3 -B qa/chain.py replay cabin trial2 --omit 35
```

Use a fresh trial name each time. This chain lives in `.local/test/pc/jp-d878416f/` and uses `.local/run/jp/build/ps2run`. Each segment gets its own copy of the card. Its `proof.json` records the source, executable, RTC and hashes of the start and end states, cards, input, log and RGB images. Restore the parent from `end.state` or from a full snapshot and its `*.delta.zst` patch. Check `[state] loaded` and `[ee] stopped` before comparing the card and the images at absolute frames. The runner executes through `end + 1` to capture the state at `end`. The next segment resumes there.

The first command closes the menu and moves. The second deliberately omits the left input. Expect frame 8890 to match and 8960 to differ. The game and a fixed RTC determine the initial random state. Internal snapshot bytes can vary across builds.

`jp-ship.txt` combines 41 recorded segments from a new game to the harbor. Use offset 0 and the Japanese disc SHA-256 hash in `chain.py`. Look for the Japanese name field at 1397, declining a card write at 1655, the throne at 2600, the birth at 5960, the cabin at 8140, movement left at 8960, a seed of defence at 9420, the captain at 11040, crew below deck at 12640 and 13064, and arrival at 14550. The combined file indexes inputs tested in segments. Continuous replay from boot may drift. For routine checks, replay only the affected section.

## PS2 reference evidence

The Chinese CHD reference starts at InputRecording frame 1272 in the credits on PCSX2 2.9.219. `first-input.txt` presses Start first, `confirm.txt` presses Circle first, `confirm-twice.txt` presses Circle twice and `neutral.txt` leaves the pad idle. Look for the fade at step 40 and the castle at 250. Reaching the main menu at 410 takes a second input. `opening.txt` also presses Down and Confirm to reach naming at 496. `name.txt` enters one character, presses Start to finish and confirms the default choices. Align the PS2 reference and Japanese PC run by event. Check language and aspect ratio separately. Neither emulator footage nor an opening sample proves a PC playthrough.

## First battle and audio regression

The Japanese PC route that continues beyond the harbor boots cold in `main1`. Set `PS2_SPU2_KON_LATE=1` for the older ps2run build. Snapshots from the audio failure cannot validate the fix. The combined inputs from `main1` and `main2` match `jp-ship.txt`. `jp-port.txt` continues after 14550 for 18970 steps to 33520. `jp-battle.txt` isolates its last 3280 steps after `slime` at 30240. Load the corresponding snapshot to replay a suffix. An offset inserts only neutral frames.

```sh
D=.local/test/pc/jp-d878416f
python3 -B qa/export.py main2 | cmp - qa/jp-ship.txt
python3 -B qa/export.py drop --after slime | cmp - qa/jp-battle.txt
python3 -B qa/chain.py replay command trial3
python3 -B qa/audio.py "$D/main1/log"
python3 -B qa/audio.py --item "$D/main5/log"
```

`audio.py` reads `PS2_TRACK=818bd0,28` logs and checks the track, stop and return to idle in order. Expect 1194 / 2094 / 2096 for the title and 27336 / 27540 / 27542 for the item. The old `cold/log` should return 1 because the title track never returned to idle. The PC run shows three enemies at 30240, 5 damage at 30464, the hero's father joining at 31370, victory at 32760, experience at 33006, gold at 33090 and a medicinal herb at 33520. The drop can vary.

## First church save

`jp-santa.txt` runs 18520 steps from `drop` at 33520 to `saved` at 52040. The party enters town at 42390, gets a leather hat at 46770, equips it at 47260, uses the seed at 47550 and selects slot one at 51240. The priest confirms the save at 52040. **Use a blank test card only. This sequence formats the card in game.** Each output directory owns its card and lock. For a cold load, use a copy in a fresh process without a snapshot. Set the RTC to 1000000000. The original ps2run settings are in `proof.json`.

```sh
python3 -B qa/export.py saved --after drop | cmp - qa/jp-santa.txt
python3 -B qa/check.py lint qa/jp-santa.txt 18520 >/dev/null
D="$PWD/.local/test/pc/jp-d878416f"
O=$(mktemp -d "$D/reload.XXXXXXXX")
cp "$D/saved/card.ps2" "$O/card.ps2" &&
PS2_EE_LIVE=1 PS2_SPU2_KON_LATE=1 PS2_VU_LIVE="$D/work/vu1-live" PS2_TRACK=818bd0,28 \
bash qa/silent.sh .local/run/jp/build/ps2run --disc .local/invest/jp/disc.iso --game-dir "$D/work" \
  --memcard "$O/card.ps2" --rtc 1000000000 --frames 2691 --frames-dir "$O" \
  --frame-every 0 --frame-at 1900 --frame-at 2690 --press 901:start:8 --press 1151:start:8 \
  --press 1327:circle:6 --press 1510:circle:6 --press 1940:circle:6 --press 2130:circle:6 >"$O/log" 2>&1 &&
cmp "$D/saved/card.ps2" "$O/card.ps2" &&
python3 -B qa/check.py diff "$D/coldread/frame_01900.png" "$O/frame_01900.ppm" &&
python3 -B qa/check.py diff "$D/coldread2/frame_02690.png" "$O/frame_02690.ppm"
```

Expect slot one to show Santa Rosa at level 2 at 1900 and the church greeting at 2690. The log should show a normal stop after 2691 frames, 253 page reads, 0 writes and 0 erases.

## Rescue and return on low HP

`jp-cave.txt` runs 34581 steps from `saved` at 52040 to `caveout` at 86621. Enter `daf1` from the west bank at 53752. Select a herb in battle at 62034 and check HP rising from 11 to 28 at 62285. Speak to the apothecary at 67542, inspect the rock just east of north at 69661 and check the push prompt at 69741. The apothecary stands at 69897, hands over medicine at 70016 and walks away at 70135. Recovery follows at 70339. Get traveller's clothes at 72566 and equip them at 73096. At 74710 the hero is level 3 with HP 6/32 and MP 0/8. The party is surrounded at 77272, escapes at 80070 and has 3 HP at 84141. Return to `maout1` at 86621. Encounters and drops reflect this run.

```sh
python3 -B qa/export.py caveout --after saved | cmp - qa/jp-cave.txt
python3 -B qa/check.py lint qa/jp-cave.txt 34581 >/dev/null
python3 -B qa/chain.py replay rescue trial4
```

The parent of `rescue` is the compressed delta `stone`. Restoring it and replaying 678 steps matched five RGB frames and the card. Keep lossless PNGs for comparison. A PPM can be reconstructed with a P6 header, decimal width and height, maximum value 255 and row-major RGB bytes. Verify the result byte for byte before removing any redundant file.

## Alcapa and the night departure

`jp-alcapa.txt` runs 28065 steps from `caveout` at 86621 to `headnorth` at 114686. Accept rest at 88910 and check level 3, HP 32 and MP 8 at 91548. Depart at 92946. Bianca follows at 98012. Look for the cub at 99916 and the Lenule Castle quest at 101728. Buying herbs leaves 11G at 105254. Speak to the hero's father at 107026. Check the room at night at 110866, the doorway at 114113 and the world map at 114686.

```sh
python3 -B qa/export.py headnorth --after caveout | cmp - qa/jp-alcapa.txt
python3 -B qa/check.py lint qa/jp-alcapa.txt 28065 >/dev/null
D=.local/test/pc/jp-d878416f
python3 -B qa/check.py diff "$D/night/frame_107637.png" "$D/restockednight/frame_110866.png"
```

The `night` trial skipped shopping. The main route adds a daytime purchase after `eastroad`. Both `supplied` and `visitinn` enter `mbyf1` at (0,0,-68) facing north. Shifting 16 trial segments by +3229 frames from there yields `restockednight` and `stockexit`. The night images at `mbyf3` (-30,0,-27) match exactly in RGB. Check money and inventory separately.

## Lenule Castle and the torch

The rest of this guide follows the same new game on Japanese PC. Frame numbers are absolute. Each input file starts counting from its own starting point. Use the events to find images and keep failed scouting branches separate.

| File | Segment and frame range | Steps | Landmarks |
| --- | --- | ---: | --- |
| jp-lenule.txt | headnorth 114686 to real3 154269 | 39583 | 126605 Bianca reaches level 2, 135741 castle, 138851 gate closes, 142288 Bianca disappears, 145787 grave opens, 146416 reunion, 147962 secret passage opens, 150494 silver tray, 153703 dark fourth floor, 154269 third floor |
| jp-torch.txt | real3 154269 to kitheal3 185431 | 31162 | 159321 king's request, 162701 torch clue, 168952 silver teacup, 172586 strength +3, 175551 front gate, 177019 lodging choice, 178246 full HP, 183508 torch in the right kitchen jar, 184074 torch in inventory and both characters at 6 HP, 184585 herb in the left jar, 185431 HP 32/21 |

```sh
python3 -B qa/export.py real3 --after headnorth | cmp - qa/jp-lenule.txt
python3 -B qa/check.py lint qa/jp-lenule.txt 39583 >/dev/null
python3 -B qa/export.py kitheal3 --after real3 | cmp - qa/jp-torch.txt
python3 -B qa/check.py lint qa/jp-torch.txt 31162 >/dev/null
```

The [PS2 route guide](https://github.com/Maru0137/DQRTA-chart/blob/master/PS2DQ5RTA_flora_hagure6_chart.txt) helped locate objectives. Local PC inputs and captures establish these events. Frame 178624 in `cookesc2` shows a return to town after defeat on a different branch. Frame numbers alone do not identify a route.

## Throne, trapdoor and second save

`jp-throne.txt` runs 37684 steps from `kitheal3` at 185431 to `litdoor4` at 223115. Bianca casts Mera at 199526. The hero reaches level 4 at 201618 and Bianca reaches level 4 at 211864. Check HP 36/28 after casting at 213920. Look for the torch prompt at 220770, ignition at 221382, the lit fourth floor at 221986 and the throne conversation at 223115.

`jp-trap.txt` runs 9724 steps from `litdoor4` to `churchsave5` at 232839. Confirm to fall through the trapdoor at 223373. Look for the kitchen platter at 224320, the hall lift at 226519 and three candles at 227087. The party falls at 229583 and revives in Alcapa church at 231128. Slot two receives the save at 232149 and the priest confirms it at 232839. This defeat and revival remain in the main chain. **Use a test card copy only.** Slot one survives.

```sh
python3 -B qa/export.py litdoor4 --after kitheal3 | cmp - qa/jp-throne.txt
python3 -B qa/export.py churchsave5 --after litdoor4 | cmp - qa/jp-trap.txt
python3 -B qa/check.py lint qa/jp-throne.txt 37684 >/dev/null
python3 -B qa/check.py lint qa/jp-trap.txt 9724 >/dev/null
```

Copy the `churchsave5` card as in the cold-load example. Replace the press arguments with `901:start:8`, `1151:start:8`, `1327:circle:6`, `1510:circle:6`, `1910:down:6`, `1950:circle:6`, `2140:circle:6` and `2720:circle:6`. Boot for 2811 frames without a snapshot. At frame 1935, `churchcold` shows level 2 in slot one and level 4 in slot two. Frame 2810 shows Alcapa church. The card hash did not change.

## Rematch on the platter

`jp-candles.txt` runs 54427 steps from `churchsave5` at 232839 to `bossrest` at 287266. Both characters reach level 5 by 244503. Return to the castle at 251949, defeat six bats at 257402, give the hero four herbs at 258994 and rest at 263215. Take the rear tower around the east hall. Reach the fourth floor at 266868, talk at the throne at 269201 and fight the candles again at 273620. The hero heals Bianca at 276177. Check the victory dialogue at 279747, HP 29/12 at 281208 and HP 40/32 with MP 15/21 after resting at 287266. To target the second character, press Right in battle or Down in the field menu.

```sh
python3 -B qa/export.py bossrest --after churchsave5 | cmp - qa/jp-candles.txt
python3 -B qa/check.py lint qa/jp-candles.txt 54427 >/dev/null
```

## Ghost boss and Gold Orb

`jp-hall.txt` runs 45310 steps from `bossrest` at 287266 to `traininn4` at 332576. Bianca reaches level 6 at 300379 and the hero reaches level 6 at 315195. At 332576 check HP 48/37 and MP 18/26. The `boss1` through `boss6` trials used lower levels.

`jp-ghost.txt` runs 26749 steps from `traininn4` to `wing` at 359325. Track rear tower height 146.35 at 335349 and gallery height 110 at 335446. Use the torch at 338273. The balcony battle begins at 341181. After round fourteen, MP is 0/0 at 352322. Check victory at 352748, 300 XP each at 353124, the Gold Orb in the bag at 356902, both at level 7 at 358529 and the return narration at 359325. Camera position and battle randomness can change even with matching maps and menus. An earlier climb reached only height 72.52 at 265988, so its remaining movement inputs were unsuitable here.

```sh
python3 -B qa/export.py traininn4 --after bossrest | cmp - qa/jp-hall.txt
python3 -B qa/export.py wing --after traininn4 | cmp - qa/jp-ghost.txt
python3 -B qa/check.py lint qa/jp-hall.txt 45310 >/dev/null
python3 -B qa/check.py lint qa/jp-ghost.txt 26749 >/dev/null
python3 -B qa/chain.py replay g15 finishRepeat
python3 -B qa/chain.py replay g15 finishOmit --omit 1
```

Expect the last command to exit 1. Replaying all 709 steps matched both RGB images and the card. Omitting Confirm at relative frame 1 left the attack on screen at 352748. The comparison found 31543 changed pixels in [40,130,386,384] with a peak difference of 254. Choose unused names for new trials.

## The cub and the fairy village

`jp-fairy.txt` runs 33719 steps from `wing` at 359325 to `fairyoutside` at 393044. Pick the first name on the bridge at 362340. Borongo joins at 362590. Equipping the boomerang raises attack from 33 to 46 at 364945. Three wings leave 16G at 368973. Borongo defeats a plant at 374118 and the party returns home at 377021. Find the translucent figure in the inn's basement bar `mayb1` at 380296. Check the cellar clue at 380519, the introduction in `ma1b1` at 383893, the golden stairs at 386141, the snowfield at 387268, the spring flute clue at 388902 and Bella joining at 389394. Equip the cub with the handwoven cape at 391744. Check the three wings and Gold Orb in the bag at 392430. Use one wing to reach the fairy world field at 393044.

```sh
python3 -B qa/export.py fairyoutside --after wing | cmp - qa/jp-fairy.txt
python3 -B qa/check.py lint qa/jp-fairy.txt 33719 >/dev/null
```

## Dwarf cave

`jp-dwarf.txt` runs 46283 steps from `fairyoutside` at 393044 to `keylearn` at 439327. The cub has 1 HP at 400735 and heals to 35 at 401337. Find the snowy map at 407196, `dbb1` at 408146, a boomerang attack at 411053 and the dwarf's chest clue at 425372. Enter `dbb2` at 428690, escape at 430491 and take the east stairs at 432637 to `dbb3a` at 432860. Reach `dbb4` at 438570, open the chest at 439138, find the book at 439200 and learn to unlock doors at 439327. The west stairs lead to `dbb3b` on a separate branch. Keep the original waits. The failed escape at 432339 and successful escape at 432368 were 29 frames apart.

```sh
python3 -B qa/export.py keylearn --after fairyoutside | cmp - qa/jp-dwarf.txt
python3 -B qa/check.py lint qa/jp-dwarf.txt 46283 >/dev/null
```

## Return to the village and the ice palace

`jp-ice.txt` runs 41376 steps from `keylearn` at 439327 to `iceitems6` at 480703. Check the blue door at 440449 and passage at 440709. Get a seed of life at 441869. The party has 461G and two wings outside at 451545. Return to the village at 452565. Resting changes the map. Two characters are at home at 455512. Climb from the cellar again at 457564 with HP 55/44/38. Stone fangs raise the cub's displayed attack from 24 to 36 at 459386. Confirm at 459552 and check 209G at 460017. The cub reaches level 3 at 468862. Reach the palace at 470402, unlock the door at 471035, fall to B1 at 471580 and reach the second floor at 473298. Defeat Almiraj C at 477270. Slide to the center at 479120 and face Zair at 479235. Hold Left for just 7 frames from the right, then wait 80 frames to avoid overshooting. The hero has maximum HP 61 at 479922. After two herbs, check HP 61/41/38 and MP 21/0/41 at 480703.

```sh
python3 -B qa/export.py iceitems6 --after keylearn | cmp - qa/jp-ice.txt
python3 -B qa/check.py lint qa/jp-ice.txt 41376 >/dev/null
```

## Snow Queen and third save

`jp-queen.txt` runs 27190 steps from `iceitems6` at 480703 to `qchest2` at 507893. Fight Zair at 481326 and defeat him at 485977. The Snow Queen appears at 486320. Check HP 30/25/25 at 487018. The failed `qiq9` branch shows the hero taking 47 damage and falling at 499853. The main route selects healing at 499468 and restores the hero to 67 HP at 500200. The cub finishes the queen for 10 damage at 504188. Check victory at 504258, 650 XP each at 504452, the spring flute at 506977 and the boomerang at 507594. Replaying 1905 steps of `qfinal` from 502438 matched 4 RGB images and the card.

`jp-spring.txt` runs 21588 more steps to `springbook5` at 529481. Return to the first floor at 509414, use a wing outside at 512067 and enter the village at 513121. Take the blue stairs east of the library at 514754. Pass the second-floor church at 515685 and reach the treetop at 516320. Check the flute at 516600, blossoms at 519489, the cellar at 520739 and the disappearing stairs at 521250. Find the hero's father at church at 526257. Select empty slot three at 528297, write at 528461 and check confirmation at 529085.

```sh
python3 -B qa/export.py qchest2 --after iceitems6 | cmp - qa/jp-queen.txt
python3 -B qa/export.py springbook5 --after qchest2 | cmp - qa/jp-spring.txt
python3 -B qa/check.py lint qa/jp-queen.txt 27190 >/dev/null
python3 -B qa/check.py lint qa/jp-spring.txt 21588 >/dev/null
python3 -B qa/chain.py replay qfinal queenRepeat2
```

## Reinhart Castle

`jp-henry.txt` runs 38635 steps from `springbook5` at 529481 to `chase18` at 568116. A separate cold load showed slot three at level 8 in Santa Rosa at 2:23. The main route continues from the original saved state. The hero's father names the destination at 530605. Check the gate at 536212 and the audience at 538193. A roof obscures the first conversation outside the prince's room at 541146. Check his reply at 541419, the queen at 544626, the barracks soldier at 547670 and the king at 550648. The prince asks his question in full view at 553764. Check the empty chest at 554936, his disappearance at 555432, the passage under the chair at 555994, the kidnapping at 556720, the raft at 558906 and the decision to pursue at 562522. Leave along the east wall at 564110. Check HP 67/62 at the inn at 566743 and the map at 567975.

```sh
python3 -B qa/export.py chase18 --after springbook5 | cmp - qa/jp-henry.txt
python3 -B qa/check.py lint qa/jp-henry.txt 38635 >/dev/null
```

`jp-ruins.txt` runs 40137 steps from `chase18` at 568116 to `ruin95` at 608253. The hero reaches level 9 at 586661. Reach the ruins at 588869 and see his father fighting across the water at 589694. Pass the east room, north door of the upper bridge and lower exit south of the channel. Trigger the fight at 604528. The hero's father defeats a wizard at 605013 and a slime knight at 605393. He asks the hero to lead at 607597 and follows onto the switch at 608253. The chain passes through `ruin91`, `ruin92alt`, `ruin94` and `ruin95`.

```sh
python3 -B qa/export.py ruin95 --after chase18 | cmp - qa/jp-ruins.txt
python3 -B qa/check.py lint qa/jp-ruins.txt 40137 >/dev/null
```

`jp-raft.txt` runs 32073 steps from `ruin95` at 608253 to `raft69` at 640326. Board the raft at 609106. Check the father's critical hit at 610767, the jail at 626016, Henry waking at 627226 and joining at 629753. The hero, cub and Henry have HP 74/70/50 at 637511. Store the cub's items, stone fangs and cape at 638245, 638814 and 639203 respectively. Gema appears at 639979.

`jp-gema.txt` runs 22143 more steps to `youth6` at 662469. The hero takes 55 damage at 644444 and falls at 644552. His father arrives at 645018 and fights alone at 646022. Check the mention of the hero's mother at 653697, his father's final moments at 654297, the Gold Orb at 656537 and the ten-year transition at 659925. Select empty slot four at 661870, write at 662031 and reach the Great Temple at 662469. A cold boot of `youthcold2` with a card copy showed level 9 at the Great Temple at 2:59 in slot four at frame 2026. Frame 4480 shows stone hauling. The first three slots survived. Continue from `youth6`.

```sh
python3 -B qa/export.py raft69 --after ruin95 | cmp - qa/jp-raft.txt
python3 -B qa/check.py lint qa/jp-raft.txt 32073 >/dev/null
python3 -B qa/export.py youth6 --after raft69 | cmp - qa/jp-gema.txt
python3 -B qa/check.py lint qa/jp-gema.txt 22143 >/dev/null
```

## Escape and the wagon

`jp-temple.txt` runs 33030 steps from `youth6` at 662469 to `whip10` at 695499. Find Henry in the southeast hall at 666925. Descend the west stairs and return at dusk at 668911. Check the dormitory at 669732, the work call at 679887 and Maria being whipped at 683153. Challenge the right guard at 685727. The fight begins at 686278 with the hero at HP 74 and MP 27 and Henry at HP 50 and MP 14. The hero casts Bagi for six rounds. Guard B falls at 688457. Check victory over both guards at 691210, 100 XP each at 691722, 120G at 692961 and jail at 695499. Restoring compressed `whip7` and replaying `whip8` matched 904 steps, 14 input edges, three RGB frames and the card.

```sh
python3 -B qa/export.py whip10 --after youth6 | cmp - qa/jp-temple.txt
python3 -B qa/check.py lint qa/jp-temple.txt 33030 >/dev/null
```

`jp-wagon.txt` runs 42199 steps from `whip10` at 695499 to `apple1` at 737698. Escape in the barrel at 701040. Check the sea at night at 703135, the abbey shore at 705196, baptism at 711389, Maria's gift of 1000G at 714387 and Henry joining at 718585. Leave at levels 9/3 at 719651. Enter town by day at 720423. Henry's attack preview rises from 39 to 55 at 721687. Equip the chain whip at 722381 and visit the monster trainer below ground at 725534. Check nightfall by the river at 732716 and enter town at 732969. Agree to 300G for the wagon at 735105 and buy it at 735471. Check 588G at 736008, use a wing at 736866 and see the wagon follow at 737566.

```sh
python3 -B qa/export.py apple1 --after whip10 | cmp - qa/jp-wagon.txt
python3 -B qa/check.py lint qa/jp-wagon.txt 42199 >/dev/null
```

## Recruits and the Zenithian Sword

`jp-apul.txt` runs 33364 steps from `apple1` at 737698 to `apple74` at 771062. Check the world map at 741727. The hero and Henry have HP 3/1 at 745801 and heal to 42/38 at 746421. Reach ruined Santa Rosa at 747582 and Alcapa at 750393. The mountain encounter begins at 751508. The first Confirm in `apple26` comes 266 frames after the start. The evil apple stands up at 753960. Apul is third at level 1 with 90 HP at 755145. Equip stone fangs at 755592. The `apple25` trial started pressing 264 frames earlier and failed to recruit. The number of presses also differed. `apple26verify` matched all four RGB images and the card over 3398 steps and 260 input edges. Check the night conversation at 759632, HP 74/55/90 at 761705 and Henry at level 4 at 765841. Get a seed of wisdom at 769596. Apul's wisdom rises from 2 to 3 at 770424. Take the raft to the cave at 771062.

```sh
python3 -B qa/export.py apple74 --after apple1 | cmp - qa/jp-apul.txt
python3 -B qa/check.py lint qa/jp-apul.txt 33364 >/dev/null
```

`jp-zenithian.txt` runs 62224 steps from `apple74` at 771062 to `tile57` at 833286. Encounter four skeletons at 771801. The main route continues from `sword3` to `sword5d225`. The party wipe in `sword4` stays separate. The hero reaches level 10 with 8 HP at 788277. Surarin joins at 793005. At 796334 a metal slime appears with a brownie. Confirm 56 frames after `metalw94` and check 1371 XP at 799305. The `metal8` trial started 54 frames earlier, used a different press count and got only 21 XP at 799034. `metal9repro` matched three RGB images and the card over 1072 steps.

The waterway is blocked at 794421. The floor tiles on the second level open it by 815152. Get the night lamp at 815333. Surarin defeats the second metal slime at 822278. Check levels 11/10/7/9 at 828098. Enter the fifth level at 829968, read the father's letter at 830581, raise the sword at 832470 and receive the Zenithian Sword at 832714. The inventory at 833286 shows both letter and sword. `tile56proof` matched 5 RGB images and the card over 1837 steps.

```sh
python3 -B qa/export.py tile57 --after apple74 | cmp - qa/jp-zenithian.txt
python3 -B qa/check.py lint qa/jp-zenithian.txt 62224 >/dev/null
```

## Return to Reinhart

`jp-rhein.txt` runs 40514 steps from `tile57` at 833286 to `way84` at 873800. To capture more of `tile16`, `brown1` replayed the same inputs from `tile15`. The brownie stands at 812485 and Brown joins the wagon at 812585. The final RGB image, state and card at 813414 matched the main route.

On the way back, meet four corpses at 837199. Henry casts Io at 838804. Check no HP loss at 840980, two metal slimes at 845373, 1350 XP at 849015, levels 12/11/9/11 at 852942, a herb restoring HP to 50 at 853425 and 850G from a chest at 853858. Leave at 861221. Check 2239G at 861379 and the world map at 862354. Use the lamp at 863025. The guards stop the party at 865892 and let them through at 867152. Exit east at 868171. Outside the castle at 870465, wait 46 frames before encountering six knights and escaping. Enter town at 871874 and pay 40G at 872512. At 873800 check morning HP 98/87/106/73 and MP 39/48/66/12.

```sh
python3 -B qa/export.py way84 --after tile57 | cmp - qa/jp-rhein.txt
python3 -B qa/check.py lint qa/jp-rhein.txt 40514 >/dev/null
```

`jp-pierrot.txt` runs 41903 steps from `way84` at 873800 to `rh97` at 915703. Check 46 herbs in `way97` at 876826 and the fur hood equipped in `way100` at 878365. Board the raft at 879988, pass under the bridge at 881303, press the floor switch at 881625 and check the open north gate at 882109. Meet three knights at 883985. In `rh25`, start 220 frames in and press Confirm 91 times for 6 frames every 24 frames. Check recruitment at 886397. `rh25check` matched three RGB frames and the card over 2412 steps.

Get steel fangs at 889491. Check Pierre in the item menu at 893091. Give Apul the fangs at 893327 to raise attack from 70 to 93. Equip Pierre with a leather hat at 894517. Check 221 XP from the corpse fight at 906279, levels 12/11/10/11 after healing at 908723 and the courtyard at 911013. Speak to Dale at 913763 and receive the Reinhart key at 914950. `rh97check` matched four RGB images and the card over 2080 steps and 172 input edges.

```sh
python3 -B qa/export.py rh97 --after way84 | cmp - qa/jp-pierrot.txt
python3 -B qa/check.py lint qa/jp-pierrot.txt 41903 >/dev/null
```

## Maria and the mirror

`jp-maria.txt` runs 35938 steps from `rh97` at 915703 to `rh176` at 951641. Open the blue door at 918442 and reach the treasury at 919110. The middle chest gives 1200G at 919548, the left gives iron armor at 919861 and the right gives a seed of life at 920212. The knight's defence rises from 47 to 72 at 920727. Pierre is third in field order at 922638 and fourth in the shop at 923451. A steel sword raises attack from 44 to 77 at 923614. Check the travel gate at 926945 and the shrine at 927363. At 928342 the front line again shows the hero, Henry, Apul and Pierre.

Check 144 XP from the bandit wolves at 932149 and Henry at level 12 at 937415. Reach the coastal abbey at 940230. Maria volunteers at 941393, the nun speaks at 941616 and Maria follows to the altar at 942972. Choose empty slot 5 at 944868 and save at 945503. A cold boot of `mariacold` showed the abbey at level 12 and 4:16 at frame 2066, then the altar at 3190. The copied card was unchanged. Check HP 98/90/108/40 after resting at 947796, holy water at 948808 and Maria behind the wagon after battle at 951641.

```sh
python3 -B qa/export.py rh176 --after rh97 | cmp - qa/jp-maria.txt
python3 -B qa/check.py lint qa/jp-maria.txt 35938 >/dev/null
```

`jp-ra.txt` runs 39929 steps from `rh176` at 951641 to `god99` at 991570. Approach the tower gate at 961803. Maria opens it at 962312. Find 650G at 968789. The hero reaches level 13 at 978020. Check the third floor at 982903, west rim of the pit at 984315 and northwest stairs at 985896. Reach the fifth floor at 989698. Cross the gap on the right from 989928 to 989965, take Ra's Mirror at 990409 and leave with a wing at 990983.

```sh
python3 -B qa/export.py god99 --after rh176 | cmp - qa/jp-ra.txt
python3 -B qa/check.py lint qa/jp-ra.txt 39929 >/dev/null
```

`jp-impostor.txt` runs 37529 steps from `god99` at 991570 to `fake76` at 1029099. Return from the forest shrine by day. Check the courtyard encounter at 1005566 and victory over the baby dragon at 1006863. Reach the throne through the kitchen at 1010966. Select the mirror at 1016628 and face the false dowager at 1017500. Apul lowers enemy defence by 100 at 1018883. Check victory at 1024657, 820 XP at 1024827, Henry handing back equipment at 1027806 and HP 108/110/68 at 1029099.

```sh
python3 -B qa/export.py fake76 --after god99 | cmp - qa/jp-impostor.txt
python3 -B qa/check.py lint qa/jp-impostor.txt 37529 >/dev/null
```

## Western continent

`jp-vista.txt` runs 37872 steps from `fake76` at 1029099 to `port62` at 1066971. Pass the checkpoint and head to Vista Harbor. Check the northern approach at 1044745, sunrise at 1057516, gangway at 1061592 and captain at 1061853. Board at 1061970. Check departure at 1063316, sailing at 1064407, disembarking at 1066006 and the western port at 1066971.

```sh
python3 -B qa/export.py port62 --after fake76 | cmp - qa/jp-vista.txt
python3 -B qa/check.py lint qa/jp-vista.txt 37872 >/dev/null
```

`jp-selmi.txt` runs 15323 steps from `port62` at 1066971 to `port98` at 1082294. Fight the bandit wolves in the tavern. Receive 1500G at 1071715, reach attack 71 with the edged boomerang at 1075029 and equip iron armor at 1076036. Choose empty slot six at 1079212 and save at 1079852. Booting `selmicold` with a card copy shows Port Selmi at level 13 and 4:52 at frame 2106, then the church at 3190. The hero holds Bianca's ribbon at 1081513. Check the map outside the port at 1082294.

```sh
python3 -B qa/export.py port98 --after port62 | cmp - qa/jp-selmi.txt
python3 -B qa/check.py lint qa/jp-selmi.txt 15323 >/dev/null
```

`jp-borongo.txt` runs 44725 steps from `port98` at 1082294 to `den128` at 1127019. The metal slime battle in the monster lair yields 1605 XP at 1109313. Behind the entrance, move diagonally up and left along the wall at 1121357. Reach the center of the third level at 1121813 and see the cat guarding the sword at 1122342. Select Bianca's ribbon at 1123226 and show it at 1123702. Check recognition of Borongo at 1123971, Papas's sword at 1124619, Borongo rejoining at 1124914 and slot four at level 15 with 115 HP at 1126265. Exit at 1126668. `den125check` matched seven images and the card. Using the shell hat in `den123` did not trigger the reunion.

```sh
python3 -B qa/export.py den128 --after port98 | cmp - qa/jp-borongo.txt
python3 -B qa/check.py lint qa/jp-borongo.txt 44725 >/dev/null
```

`jp-luraphen.txt` runs 21181 steps from `den128` at 1127019 to `lura50` at 1148200. Return to the outskirts of Kabochi and go north along the east side of the village. Check Borongo fighting at night at 1137526 and the map at 1141187. Enter Luraphen at dawn at 1141804 and recover at the inn at 1143851. Select empty slot 7 at 1146889 and save at 1147532. A cold boot of `luracold` shows level 14 at 5:11 in slot seven at frame 2146 and the church at 3190. The card hashes match.

```sh
python3 -B qa/export.py lura50 --after den128 | cmp - qa/jp-luraphen.txt
python3 -B qa/check.py lint qa/jp-luraphen.txt 21181 >/dev/null
```

`jp-zoom.txt` runs 50750 steps from `lura50` at 1148200 to `wed22` at 1198950. Reach Bennett at 1150315. Cross the waterfall bridge at 1157523 and use the night lamp at 1168986. Find the glowing herb at 1178264 and bring it back at 1181679. Check the cauldron at 1185130, the party on the floor at 1186454 and Zoom in the spell list at 1187887. Pick Reinhart at 1187970 and arrive at 1188560. The 753-step luracheck replay matched four images and the card. At 1196101 Henry notices the party. At 1196489 he announces his marriage. Return to Luraphen at 1198950.

```sh
python3 -B qa/export.py wed22 --after lura50 | cmp - qa/jp-zoom.txt
python3 -B qa/check.py lint qa/jp-zoom.txt 50750 >/dev/null
```

`jp-salabona.txt` runs 27472 steps from `wed22` at 1198950 to `wed92` at 1226422. The southern tunnel opens onto the world at 1212072. Flora and the dog meet the party at 1213567. The maid asks about marriage at 1218604. After accepting, talk to Andy again. The meeting starts at 1220190 and Rudman names both rings at 1220877. Sell Pierre's steel sword and buy the Haja sword. His attack preview rises from 55 to 100 at 1225711. Check the equipment message at 1225914 and the south exit at 1226422.

```sh
python3 -B qa/export.py wed92 --after wed22 | cmp - qa/jp-salabona.txt
python3 -B qa/check.py lint qa/jp-salabona.txt 27472 >/dev/null
```

`jp-volcano.txt` runs 34524 steps from `wed92` at 1226422 to `vol85` at 1260946. Cross the western bridges, defeat two groups of three Metal Hunters (last blows at 1232188 and 1241906), and approach the volcano at 1244116. Take the west path on B1 at 1245827, loop south and east to the stairs at 1257126. On B2 take the raised path around the south side at 1259460. Turn north and descend at 1260732. Replay vol85 from vol81 to check the transition into B3.

```sh
python3 -B qa/export.py vol85 --after wed92 | cmp - qa/jp-volcano.txt
python3 -B qa/check.py lint qa/jp-volcano.txt 34524 >/dev/null
```

`jp-fire-ring.txt` runs 34145 steps from `vol85` at 1260946 to `vol156` at 1295091. Take the lower stairs to the recovery circle at 1272664. Cross back to the upper stairs. Give Papas's sword to the hero at 1275050. The three lava monsters have 420 HP each at 1278501. The selected route includes input timing retries. At 1283494 the hero has 3 HP. Use Midheal on the hero and Pierre. The second defeat is visible at 1285638. Heal Apul and Borongo at 1287160 before the final attack. Check victory at 1289930 with all four alive, the Ring of Fire in Apul's third slot at 1290742, and the transfer to the hero at 1291049. Use Evac and Zoom, hand the ring to Rudman and check his ship offer at 1294616.

```sh
python3 -B qa/export.py vol156 --after vol85 | cmp - qa/jp-fire-ring.txt
python3 -B qa/check.py lint qa/jp-fire-ring.txt 34145 >/dev/null
```

`jp-mountain-village.txt` runs 23020 steps from `vol156` at 1295091 to `ship43` at 1318111. At Salabona church go right from page one, then down to empty slot eight at 1298181. The save completes at 1298850. A separate cold start with its copied card shows Salabona, level 15, 5:52 at local frame 2110 and the priest at 2854. Use the inn, board the ship at 1302282 and fight three Sea Dogs. Dock east of the gate at 1307081. Visit Duncan at 1310227. Bianca recognizes Borongo at 1311391 and joins at 1316117 after breakfast. She occupies the fourth party slot at 1317751.

```sh
python3 -B qa/export.py ship43 --after vol156 | cmp - qa/jp-mountain-village.txt
python3 -B qa/check.py lint qa/jp-mountain-village.txt 23020 >/dev/null
```

`jp-water-ring.txt` runs 45681 steps from `ship43` at 1318111 to `ship158` at 1363792. Board the ship again. Bianca offers to open the gate at 1319665. The bow passes through at 1321430 and the world view is visible at 1322789. Enter Waterfall Cave at 1325666. Bianca casts a spell against the red slimes at 1334069 and pauses on the ledge at 1341616. Cross the northern shallows, drop through two holes to reach B6 at 1346880 and take the northeast stairs. Defeat the two Mermen at 1351114. Follow the lower shallows around the west side of the pool and collect 1200 gold at 1357782. The door at 1358135 is below the upper path. At the pedestal, face north and use Triangle. The hero receives the Ring of Water at 1359091. Return to Salabona, let the maid move away from the door and approach Rudman at 1363498.

```sh
python3 -B qa/export.py ship158 --after ship43 | cmp - qa/jp-water-ring.txt
python3 -B qa/check.py lint qa/jp-water-ring.txt 45681 >/dev/null
```

`jp-silk-veil.txt` runs 27870 steps from `ship158` at 1363792 to `ship230` at 1391662. Rudman repeats the instructions when the answer is No. Move up to Yes at 1366657. Speak to Bianca upstairs in the villa at 1369745 and to Rudman upstairs in his mansion at 1373143. Rest at the inn. Walk north before turning right at the chairs to reach Bianca at 1377654. She accepts at 1378015. Sail north, land south of the mountain village and enter the church east of the inn. Write slot nine at 1386677 and check completion at 1387116. An independent cold boot from a card copy shows both slots at local frame 2110, including the village save at level 15, 6:16. The priest greets the hero at 2854. Return to the southwest tunnel, collect the Silk Veil at 1390290 and cast Zoom to Salabona.

```sh
python3 -B qa/export.py ship230 --after ship158 | cmp - qa/jp-silk-veil.txt
python3 -B qa/check.py lint qa/jp-silk-veil.txt 27870 >/dev/null
```

`jp-wedding.txt` runs 26784 steps from `ship230` at 1391662 to `ship273` at 1418446. Talk to the maid outside the villa at 1392891. Follow her up the stairs and give Bianca the veil at 1395155. Walk down together. The procession crosses the bridge at 1399051 and enters the church at 1399939. Check the vows at 1401101, ring exchange at 1401545 and departure at 1403245. Bianca joins at 1405083 with the Ring of Water. The hero carries the Ring of Fire. Replay ship247 from ship246 to check four frames and the card. Rudman greets the couple at 1409062. Collect the Zenithian Shield at 1410536 and 2000 gold at 1411029. Zoom to Port Selmi, enter the dock, speak to the sailor and meet the captain at 1416110. The ship leaves at 1417645. Steering east moves the ship away from the pier at 1418300.

```sh
python3 -B qa/export.py ship273 --after ship230 | cmp - qa/jp-wedding.txt
python3 -B qa/check.py lint qa/jp-wedding.txt 26784 >/dev/null
```

`jp-chizot.txt` runs 44904 steps from `ship273` at 1418446 to `climb125` at 1463350. The voyage reaches Ned's Inn at 1431122. Cross the marsh at 1431939, follow the mountain trail past the side cave at 1438172 and enter the upper cave at 1443455. On the second floor, take the southern ramp at 1448695 and loop clockwise to the upper path. Cross both bridges at 1456417 and 1457878. Bianca collapses outside the inn at 1459374. Check her bedside at 1460696 and her recovery at 1462075. The party regains control inside the inn with full HP and MP.

```sh
python3 -B qa/export.py climb125 --after ship273 | cmp - qa/jp-chizot.txt
python3 -B qa/check.py lint qa/jp-chizot.txt 44904 >/dev/null
```

`jp-chizot-save.txt` runs 8388 steps from `climb125` at 1463350 to `climb156` at 1471738. Select the empty tenth entry at 1466329. The priest confirms the save at 1466972. A separate cold boot from a copied card shows Chizot, level 15 and 6h37 in that entry, then returns to the priest without writes. Sell the spare shell hat, equip the Magic Shield at 1470082 and cross the suspension bridge overlooking Granvania at 1471174. End on floor 11 of the descent.

```sh
python3 -B qa/export.py climb156 --after climb125 | cmp - qa/jp-chizot-save.txt
python3 -B qa/check.py lint qa/jp-chizot-save.txt 8388 >/dev/null
```

`jp-granvania-cave.txt` runs 26797 steps from `climb156` at 1471738 to `climb253` at 1498535. Lead with Pierre at 1472366 and descend to the ninth floor at 1473886. Follow the two exterior drops. Collect the Restless Armour at 1478678 and the Yggdrasil leaf at 1479841. The old man offers his reward at 1490728 and Pierre receives the flowing dress at 1491050. Take the far right staircase to climb back to floor six. Collect 1600 gold at 1495443, drop through the pit, pass the four pillars at 1496039 and descend to the grass at 1496683. The party exits between the statues at 1498150 and returns to the world map.

```sh
python3 -B qa/export.py climb253 --after climb156 | cmp - qa/jp-granvania-cave.txt
python3 -B qa/check.py lint qa/jp-granvania-cave.txt 26797 >/dev/null
```

`jp-granvania.txt` runs 21578 steps from `climb253` at 1498535 to `climb318` at 1520113. Enter Granvania at 1499228 and visit Sancho in the east cottage. He recognizes the hero at 1500538. Check the royal audience at 1504077 and the pregnancy announcement at 1506088. Collect the lace bustier at 1508400. The king points to the Cave of Trials at 1510927. Zoom to Granvania, sell spare gear and buy dragon mail for the hero and a tempest shield for Pierre. Check their defense values at 1516345 and 1516673. Pierre keeps the leaf and carries five attack boosters in slots 6 to 10 on departure.

```sh
python3 -B qa/export.py climb318 --after climb253 | cmp - qa/jp-granvania.txt
python3 -B qa/check.py lint qa/jp-granvania.txt 21578 >/dev/null
```

`jp-trials.txt` runs 17416 steps from `climb318` at 1520113 to `climb409` at 1537529. Restore the four active members at 1520494 and cross the bridge at 1520940. Check both pairs of birds at 1524200 and 1525519. Collect the mini medal at 1527400 and brace against the flood with the rock at 1528670. Open the chest for spiked armour at 1529129 and check the defense preview for Pierre at 1529861. Move the statue at 1533101 and slip between the first torch and the pillar on the right. Find the royal insignia at 1535043. Pierre takes it at 1535121. Return to the bridge and check the first command menu against Kandata and the shield hippo at 1537529.

```sh
python3 -B qa/export.py climb409 --after climb318 | cmp - qa/jp-trials.txt
python3 -B qa/check.py lint qa/jp-trials.txt 17416 >/dev/null
```

`jp-kandata.txt` runs 16463 steps from `climb409` at 1537529 to `climb444` at 1553992. Apul lowers the defense of Kandata by 80 at 1538229. Pierre boosts Borongo and uses Midheal in later rounds. Defeat the shield hippo first. At 1540266 only Kandata remains. Check the last hit by Borongo at 1548218, victory at 1548378, 1352 experience points at 1548483 and hero level 16 at 1548767. All four fighters survive. Heal the party, take the stairs to B2 and cast Evac. Check Granvania in the Zoom menu at 1552914 and reenter the castle.

```sh
python3 -B qa/export.py climb444 --after climb409 | cmp - qa/jp-kandata.txt
python3 -B qa/check.py lint qa/jp-kandata.txt 16463 >/dev/null
```

`jp-twins.txt` runs 25471 steps from `climb444` at 1553992 to `climb502` at 1579463. Save in the empty eleventh entry at 1556609 and check the record confirmation at 1557346. A cold boot with the copied card shows Granvania, level 16 and 7:01. Return to the throne at 1560897 and visit Bianca. Talk to the king, Sancho and both guards. See the twins at 1569055. Keep Rex at 1569780 and Tabatha at 1570002. Check both names at 1570227 and the coronation at 1574618. After the banquet, the hero wakes alone at night. This is the last section before enabling reward boosts.

```sh
python3 -B qa/export.py climb502 --after climb444 | cmp - qa/jp-twins.txt
python3 -B qa/check.py lint qa/jp-twins.txt 25471 >/dev/null
```

## Assisted PC route

The original route ends at `climb502`, frame 1579463. Keep the original snapshot and card. The assisted continuation starts in `crown1` from that exact state with a cloned card and separate work directory. Use the local boost build at `.local/test/boost/boost-run` and its private `.local/test/boost/work`. Use the same exported variables for capture and for `qa/chain.py link --boosts PARENT CHILD`.

```sh
export DQ5_EXP_MULTIPLIER=8 DQ5_GOLD_MULTIPLIER=6 DQ5_GAME_SPEED=4
python3 -B qa/chain.py replay crown1 assistedCheck
```

Each multiplier is an integer from 1 to 8. The proof stores all three along with the runner hash. Replay takes the values from the proof and forces 1 for older recordings. The speed setting controls window pacing. Frame-limited captures already run uncapped. Verify speed in a live window using the frame log and F1. Keep the audio sandbox active.

For a short independent control, load a copy of `climb436` and replay the inputs through `climb438`. At 1x the victory gives 1352 EXP per active member and 560 gold. At 8x EXP and 6x gold expect 10816 EXP and 3360 gold. Allow extra Cancel presses for level-up pages. Compare reward text, hero EXP and the wallet after leaving battle. This control does not feed into the main route.

`jp-assisted-flight.txt` runs 18191 steps from `climb502` at 1579463 to `crown37` at 1597654. First assisted segment. Use 8x EXP, 6x gold and the 4x speed setting from crown1. At 1584688 the nurse reports the abduction of Bianca. Check the council at 1587463 and the Zenithian sword at 1590404. Find a mini medal at 1592160 and the flying shoes at 1594964. Use the shoes to reach the northern church at 1596198. Regroup all four fighters at 1596569 and approach the tower at 1597452. No battles pay out in this section.

```sh
python3 -B qa/export.py crown37 --after climb502 | cmp - qa/jp-assisted-flight.txt
python3 -B qa/check.py lint qa/jp-assisted-flight.txt 18191 >/dev/null
```

`jp-assisted-guards.txt` runs 16145 steps from `crown37` at 1597654 to `crown88` at 1613799. On floor two the guards appear at 1599433. From crown51 at 1602099, use the same 29 Cross presses through 1602806 for the side control towerBaseExp at 1x and the main segment crown52 at 8x EXP, 6x gold and 4x speed. Match the final blow at 1602375 against towerBase. Compare the 445 EXP and 135 gold control with 3560 EXP at 1602618 and 810 gold at 1603300 in crown54. Extra level messages delay the sampled gold screen by 682 steps. The hero starts at 21989 EXP and finishes at 25549. The party wallet increases from 659 to 1469. Pass the spikes at 1605552 and cross the fourth floor to the western stairs.

```sh
python3 -B qa/export.py crown88 --after crown37 | cmp - qa/jp-assisted-guards.txt
python3 -B qa/check.py lint qa/jp-assisted-guards.txt 16145 >/dev/null
```

`jp-assisted-bridge.txt` runs 31479 steps from `crown88` at 1613799 to `crown146` at 1645278. Keep 8x EXP, 6x gold and 4x speed. Cross the sixth floor at 1623261. Pass the flames at 1623995 and 1624875, then use ten herbs before moving up. Pull the first lever at 1630286, see the half bridge at 1630777, warp at 1639122 and lower the other side at 1639810. Cross at 1642379 and listen to the minister at 1644510. Stop on the rooftop before the first boss.

```sh
python3 -B qa/export.py crown146 --after crown88 | cmp - qa/jp-assisted-bridge.txt
python3 -B qa/check.py lint qa/jp-assisted-bridge.txt 31479 >/dev/null
```

`jp-assisted-jami.txt` runs 51898 steps from `crown146` at 1645278 to `crown199` at 1697176. Use 8x EXP, 6x gold and 4x speed. See the Orc at 1646440, 2800 EXP at 1650469, the Chimaera at 1659483 and the last hit at 1665824. Approach Bianca at 1671901. After the hero falls, Bianca intervenes at 1676182 and restores him to 154 HP. At 1686320 Jami has 71 HP left. All four survive and gain 24000 EXP each at 1687097. The hero reaches 67653 EXP and the wallet stays at 7739. Check the petrification at 1694623. Replay crown197 for the finishing turn and reward.

```sh
python3 -B qa/export.py crown199 --after crown146 | cmp - qa/jp-assisted-jami.txt
python3 -B qa/check.py lint qa/jp-assisted-jami.txt 51898 >/dev/null
```

`jp-assisted-reunion.txt` runs 44610 steps from `crown199` at 1697176 to `crown227` at 1741786. Use 8x EXP, 6x gold and 4x speed. Witness the auction at 1700447, autumn at 1717146, winter at 1718485, the family at 1724260 and restoration at 1726145. Receive the locket at 1730825 and reunite with Rex and Tabatha at 1732586. The map at 1734638 shows the next destination. Save into empty slot twelve at 1741038. On a cold start with a copy of the card, choose the second page and row five for Granvania, level 21 at 7h52m. Slot eleven still shows level 16 at 7h01m.

```sh
python3 -B qa/export.py crown227 --after crown199 | cmp - qa/jp-assisted-reunion.txt
python3 -B qa/check.py lint qa/jp-assisted-reunion.txt 44610 >/dev/null
```

`jp-assisted-voyage.txt` runs 21335 steps from `crown227` at 1741786 to `crown265` at 1763121. Keep 8x EXP, 6x gold and 4x speed. Use the flying shoes at 1742501 and approach the ship at 1743294. Sail north with the twins, earn 3080 EXP at 1749033 and learn Fullheal at 1749871. Both children advance from level 5 to level 7. Round the cape and locate the cave mouth at 1761523. Enter the sea temple at 1762689 and turn west.

```sh
python3 -B qa/export.py crown265 --after crown227 | cmp - qa/jp-assisted-voyage.txt
python3 -B qa/check.py lint qa/jp-assisted-voyage.txt 21335 >/dev/null
```

`jp-assisted-temple.txt` runs 18477 steps from `crown265` at 1763121 to `crown315` at 1781598. Keep 8x EXP, 6x gold and 4x speed. Pass the chest island at 1769939, escape four necromancers and sail west. Turn south at 1776504. Leave the sea temple at 1779544, land at 1779974 and turn back toward the blue roof at 1781162. Enter Elheaven at 1781598.

```sh
python3 -B qa/export.py crown315 --after crown265 | cmp - qa/jp-assisted-temple.txt
python3 -B qa/check.py lint qa/jp-assisted-temple.txt 18477 >/dev/null
```

`jp-assisted-elheaven.txt` runs 6909 steps from `crown315` at 1781598 to `crown426` at 1788507. Use 8x EXP, 6x gold and 4x speed. Take the weapon shop stairs and exit at 1783473. At 1784060 steer up-right, up, then up-right with the original camera to descend the narrow stairs. Turn the camera at 1784408. Rex gets the magic carpet at 1786197. Cross the footbridge, then climb to the magic key at 1788313.

```sh
python3 -B qa/export.py crown426 --after crown315 | cmp - qa/jp-assisted-elheaven.txt
python3 -B qa/check.py lint qa/jp-assisted-elheaven.txt 6909 >/dev/null
```

`jp-assisted-carpet.txt` runs 9069 steps from `crown426` at 1788507 to `crown464` at 1797576. Keep 8x EXP, 6x gold and 4x speed. Equip the Zenithian sword at 1788845 and shield at 1789902. Zoom to Port Selmi at 1790944. Move away from town before using the carpet. Take off at 1792359, cross the southern swamp and land beside the western forest at 1796997. Enter the tower at 1797576.

```sh
python3 -B qa/export.py crown464 --after crown426 | cmp - qa/jp-assisted-carpet.txt
python3 -B qa/check.py lint qa/jp-assisted-carpet.txt 9069 >/dev/null
```

`jp-assisted-zenith.txt` runs 26178 steps from `crown464` at 1797576 to `crown561` at 1823754. Keep 8x EXP, 6x gold and 4x speed. Fight on the first floor at 1798655. Rex attacks at 1800009. After both twins reach level 9, heal the party and follow the red path at 1806849 to the west stairs at 1808363. Collect the mini medal at 1813743 and turn the camera to see the next doorway at 1815995. Reach the roof at 1822344. Talk to the Zenithian at 1822523, then investigate the staff at the foot of the broken stairs. Rex gets the Magma Staff at 1823480.

```sh
python3 -B qa/export.py crown561 --after crown464 | cmp - qa/jp-assisted-zenith.txt
python3 -B qa/check.py lint qa/jp-assisted-zenith.txt 26178 >/dev/null
```

`jp-assisted-magma.txt` runs 6995 steps from `crown561` at 1823754 to `crown579` at 1830749. Keep 8x EXP, 6x gold and 4x speed. Fly to the northern church, then cross the channel by carpet. The underwater castle is visible from the landing at 1827824. Face the mountain and select the Magma Staff from Rex at 1828286. See the eruption at 1829003 and the open cave at 1829592. Return to the field at 1830424 and enter the mine at 1830749.

```sh
python3 -B qa/export.py crown579 --after crown561 | cmp - qa/jp-assisted-magma.txt
python3 -B qa/check.py lint qa/jp-assisted-magma.txt 6995 >/dev/null
```

`jp-assisted-mine.txt` runs 27888 steps from `crown579` at 1830749 to `crown655` at 1858637. Follow the carts across B2. Throw the lower eastern switch at 1836569 and land by the stairs at 1837441. Cross the falls at 1843107. Defeat three dragon warriors for 9120 EXP each at 1848370 and 1458 gold at 1854827. The spring restores the party at 1855881. Select empty record 13 at 1857889 and finish the church save at 1858637. Keep the prior card and records 11 and 12.

```sh
python3 -B qa/export.py crown655 --after crown579 | cmp - qa/jp-assisted-mine.txt
python3 -B qa/check.py lint qa/jp-assisted-mine.txt 27888 >/dev/null
```

`jp-assisted-rails.txt` runs 28040 steps from `crown655` at 1858637 to `crown719` at 1886677. Free the looping passenger at 1862313 and speak to Pusan at 1864565. He follows the family at 1868147. Ride the pivot track at 1878085, restore the lower switch at 1879237 and reach the ladder at 1881142. Take the tall cart at 1881610, couple with the engine at 1883922 and descend through the water at 1885711. Arrive in submerged Zenithia at 1886677.

```sh
python3 -B qa/export.py crown719 --after crown655 | cmp - qa/jp-assisted-rails.txt
python3 -B qa/check.py lint qa/jp-assisted-rails.txt 28040 >/dev/null
```

`jp-assisted-vision.txt` runs 21955 steps from `crown719` at 1886677 to `crown762` at 1908632. Search the carpet behind the throne at 1890017. Enter the stairs at 1890553 and descend the ladder at 1890795. Pusan finds the empty pedestal at 1891497. The vision begins with Zenithia in the sky at 1893907. Follow the falling orb at 1896130 and 1897716, Bianca at 1899019, Pankraz at 1901361 and Gema at 1905013. These are flashbacks. The orb shatters at 1905465. Return to the empty altar at 1907125 and Zoom to Port Selmi at 1908243.

```sh
python3 -B qa/export.py crown762 --after crown719 | cmp - qa/jp-assisted-vision.txt
python3 -B qa/check.py lint qa/jp-assisted-vision.txt 21955 >/dev/null
```

`jp-assisted-lost-woods.txt` runs 9225 steps from `crown762` at 1908632 to `crown787b` at 1917857. Keep 8x EXP, 6x gold and 4x speed. The initial detour from Port Selmi reaches the paired towers. Select Salabona at 1912861 and check the tower and town at 1913263. Cross the swamp by carpet and land on the second bridge at 1915838. Walk south past the ridge and escape from the two bombs. Enter the woods at 1917857.

```sh
python3 -B qa/export.py crown787b --after crown762 | cmp - qa/jp-assisted-lost-woods.txt
python3 -B qa/check.py lint qa/jp-assisted-lost-woods.txt 9225 >/dev/null
```

`jp-assisted-horn.txt` runs 21865 steps from `crown787b` at 1917857 to `crown825` at 1939722. Pass the cabin and turn east above the pond. Defeat four dancing jewels at 1926490 for 2560 EXP at 1926704 and 4800 gold at 1927913. Rex spots someone by the fire at 1932166. Cross the lily pads at 1934490 and enter the village at 1935667. Reuse the childhood spiral staircase inputs on the adult party from 1937104 to 1938670. Speak with Powan and check Rex receiving the Fairy Horn at 1939411 in item slot 11.

```sh
python3 -B qa/export.py crown825 --after crown787b | cmp - qa/jp-assisted-horn.txt
python3 -B qa/check.py lint qa/jp-assisted-horn.txt 21865 >/dev/null
```
