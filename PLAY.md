DQ5 PC   /   Linux x64   /   v0.1.0-preview local candidate

Use a PC with a Vulkan driver. The offline build kit targets Ubuntu 22.04 or newer.
In RecompLauncher choose your Japanese, Chinese or English v1.2 DQ PS2 disc.
A matching ISO or DVD CHD is required. One prepared edition is active at a time.
Setup keeps a private ISO and builds native code. Allow 5 GB plus space for mods.
Play opens the game. Use the game page for rendering, aspect, CRT, full screen,
R3 speed and mods. Select another disc in setup to switch languages. Saves are
separate for each edition. No internet, shell scripts or compiler install needed.

Outside RecompLauncher, run these in the extracted directory
  ./dq5 --prepare --game="/path with spaces/disc.iso"
  ./dq5 --mode hd --wide
  ./dq5 --mode 240i --crt --r3-speed
Use the AppImage instead of ./dq5 for the single file build. For the unpacked
AppImage, ./AppRun also works. Set RECOMPLAUNCHER_DATA or pass --data=DIR on
every call to use a portable folder. The environment takes precedence. Otherwise
the default is $XDG_DATA_HOME/dq5-pc or ~/.local/share/dq5-pc.
Updates can rebuild from the retained copy with ./dq5 --prepare.

Move with WASD, arrows or the left stick. Confirm with Enter, E, Space, left mouse
or Circle/B. Cancel with Esc, Backspace, right mouse or Cross/A. Tab is Start.
R examines. F1 opens the runtime menu. In this menu use Enter or Cross/A to select
and Esc or Circle/B to go back. F11 toggles full screen. F3 toggles CRT-Hyllian.
Hold F4 for faster battles with higher audio pitch. With --r3-speed R3 is reserved
for this too. A Vulkan presentation surface is required for Retro or CRT. Look
for "presenting through WebGPU" in logs/run0.log. 240i simulates alternating
fields on your current display. Some camera views intentionally remain 4:3.

Keep normal progress in the game's own save menu. Back up saves/ before moving or
deleting data. Each launch backs up the previous memory card. Once the game exits
  ./dq5 --list-backups
  ./dq5 --restore-card FULL_SHA256
Restoring replaces the entire active card and backs up the current one first.
F5/F8 snapshots are temporary, per build, in cache/. If a card differs or cannot
be verified, a second F8 within six seconds loads the snapshot keeping today's card.
Use --resume to load the latest snapshot. Add --keep-current-card to acknowledge
a mismatch. Quick saves are not a substitute for an adventure log.

Use --keys FILE with a copy of keys.ini. F1 edits the private profile copy.
Use --crt-template FILE with a trusted copy of display.wgsl and keep all five
placeholders. --scan 0.72 and --mask 0.5 control CRT strengths from 0 to 1.
Open Mods Folder on the game page, put exact-size replacements at their original
paths under DATA/, then enable local replacements. On the command line use --mods
for that directory or --mod DIR for a different parent of DATA/. Mod sets use
separate cards. Use the same mod options for card operations. Switch mods off or
omit the flag to recover the original game and card. The original ISO is never
patched. Mod images can each require a full extra copy in cache/mods.
See NOTICE and licenses/ for component credits and source information.
