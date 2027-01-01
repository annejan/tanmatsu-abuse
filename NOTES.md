# Notes

`SCOUT.md` has the sources, the licences and the numbers before the port.

## The human's answers

None yet.

## Decisions

- Engine: Xenoveritas/abuse be3f22e as a submodule, unchanged.
  `components/abuse/sources.cmake` changes copies of it in the build folder and
  stops when a text to change is not there.
- No SDL: `components/abuse/port` has our own video, input, sound, files and
  setup in place of `src/sdlport`. That is also what keeps the GPL out.
- Data folder `/sd/abuse`, saves in `/sd/abuse/saves`. The game's own folder is
  never written.
- 400x240 (since 0.1.0), or by F4 320x200 with pixels of 1.2 (4:3), as in 1996. 400x240 is
  exactly 2x on the panel, from the next start. `-view w h` in `args.txt` sets
  any size, for tests. The human should choose the default after seeing both.
- Game on core 0 (stack 128 KB in PSRAM), sound and picture on core 1. The
  engine's static data is in PSRAM. Blocks over 64 bytes go to PSRAM: a level
  has 9,000 to 17,000 blocks, and they must not eat the internal RAM.
- Aim with keys only: the arrows turn the aim around the player, W A S D walk.
  The cross is a mouse pointer to the engine, 72 pixels from the player. Turning
  round to walk mirrors the aim when no shot is fired.
- F2 saves into the engine's place 15 and F3 loads it. After a death the game
  goes on from there, as from a save console.
- Effects at a third of the full scale, and loud moments are bent, not cut.
  Equal effects that start in the same tick are one voice: 18 of them in level
  12 clipped for two seconds.

## Bugs of upstream, fixed in sources.cmake

1. `lisp.cpp`, `LObject::Eval()`: `PtrRef ref1(this)` keeps the address of a
   temporary. The collector then reads and writes a dead place on the stack.
2. `lisp.cpp`, `LSpace::Restore()`: a mark from before a collection points into
   freed memory after it. The collection of the temporary space in the middle
   of a call breaks the Lisp memory. The code of 1996 gave that space 0x94000
   bytes, the SDL port 0x1000. Now a stale mark is ignored, and the space has
   256 KB: it was never collected in our runs.
3. `image.cpp`, `PutPart()`: `+=` where the code of 1996 has `x += -x1`. With
   the pointer at the top edge the game read in front of the screen's memory.
4. `loadgame.cpp`: `name[20]` for a path with the save folder in it; `fclose(NULL)`.
5. `game.cpp`: a space in the name of `hardness.lsp`: the difficulty was not kept.

Upstream does not know of these yet. Nothing was sent.

## Tested on the PC

With pictures that were looked at: title, menus, difficulty, gamma window, start,
walking, jumping, aiming by keys, mouse and right stick, firing, F2 and F3, the
load menu, 400x240 and 800x480 with light, a save of 320x200 loaded at 400x240,
death and restart, statistics and the next level, the end of the game with the
credits, demos. The next level, the end and the death were forced with a changed
script, not played.

With address and undefined behaviour sanitizers: all 22 levels for 60 s with a
scripted player (one full pass with the final fixes, another with a second
seed), the demos for 240 s, the paths above, a run without `sfx` and `music`, a
quit in the title, the menu and a level. Clean but for calls on NULL and enum
values that the engine makes on purpose, and one `delete` through a base class
without a virtual destructor (`menu.cpp:277`, the volume window: a small leak).

Sound by level, in windows of some seconds: music rms 2,700 to 5,200, effects
1,800 to 10,000, together 3,000 to 10,500 of 32,768. In level 18 up to 133
samples of 9 s reach the limit. The pitch of 26 instruments was measured:
the note A4 has its lowest partial at 440 Hz where the instrument has a pitch.
Nobody has listened to it.

Gamepads: `host/test_pad.sh`, nine cases with raw USB reports through the badge's
own USB code; all pass (Stadia, DualShock 4, Xbox in HID mode; plugged early,
late, again, next to a mouse). XInput does nothing, as expected.

## Not tested

Play by a person on the badge: a real mouse, pad or USB keyboard, a whole level to
its end, the balance of music and effects by ear. The release build in a level.

## The badge slot

About ten minutes, with the data on the card before it starts (16 MB in 366
files, or 23 MB in 545 with everything of 0.8: a card reader or the USB disk app; `tools/upload_tree.py
<data> /sd/abuse` over badgelink took 7
minutes for 283 files). Folder to claim: `/sd/abuse`. The app is 17 pages of AppFS (debug),
14 (release).

1. Install the debug build. For each of `tools/badge/1-...` to `3-...`: put its
   `args.txt` and `script.txt` in `/sd/abuse`, delete `/sd/abuse/test-record.txt`,
   start the app, wait 85 s; it goes back to the launcher by itself. Fetch
   `test-record.txt`, `log.txt` and `shot*.raw` (`port-kit/tools/shot2png.py`).
2. Install the release build, the same with `4-...` (70 s; ends by the quit).
3. Delete `args.txt` and `script.txt`. **An app with `script.txt` on the card
   plays that at every start.**
4. A person: two minutes of play, by ear and by hand.

What to look for:

| Question | Where | Expected |
|---|---|---|
| Does it start, how long does it load | time of the first picture; `busy at most` | some seconds; the first start longer (`light.tbl`) |
| Speed | `test-record.txt`: frames a second, `spare` ms/s | 15 a second in a level; spare over 500 at 320x200 |
| 400x240 good enough as the default | run 2 | 15 a second |
| 800x480 | run 3 | under 15 a second |
| Sound load | `sound` ms/s, `worst block` | under 380 ms/s; a block lasts 11.6 ms |
| Memory | free heap, internal and PSRAM; `Lisp:` | does not go down; `temporary` far below 262144 |
| Stack | `ab-game ... left` | over 80 KB |
| Pictures | shots | as `out` of the PC with the same script |
| Crash record | `log.txt` of the next start | none |

## First badge slot, 2026-12-26

Debug build c8898c5: runs 1 to 4. Release build: one start. No crash, no
restart; every run ended at the launcher. Files: `out/run1` to `out/run4`,
`out/release`, sheet `out/badge-sheet.png` (not in git).

Work a frame = (1000 - `spare`) / frames a second, in windows of 5 s in a level
without a picture being written. It includes the conversion for the panel.

| Run | Frames a second | Work a frame, of 66.7 ms | Conversion | PC estimate, mean |
|---|---|---|---|---|
| 1, level 2, 320x200 | 15 | 9 to 11 ms | 1.8 ms | 11 ms |
| 2, level 18, 400x240 | 15 to 23 | 13 to 17 ms | 2.9 ms | 16 ms |
| 3, level 12, 800x480 | 8 to 22, no reserve | 43 to 53 ms; 114 and 118 ms in two windows at 8 a second | 12.7 ms | 73 ms |

More than 15 a second: the engine shows extra pictures in fades and menus.

- Start: 10 s to the title with an empty `saves`, about 8 s after that.
- Lowest free: internal 64,651 bytes (release 139,487), PSRAM 25.9 MB at 800x480,
  26.5 MB at 400x240. Internal memory did not go down during a level. Stack:
  93,424 bytes left. Lisp: 2,040 of 262,144 bytes at most in run 2.
- Sound: 390 to 490 ms/s of core 1 at the two small sizes, worst block 9.3 of
  11.6 ms; up to 678 ms/s and 13.6 ms at 800x480 (14.9 ms in its menu). The
  estimate, 380, was too low. The microphone: silence -50 to -57 dB, game
  -32 to -35 dB.
- Hitches: card reads of 100 to 700 ms on a level load and on the first sight of
  an enemy (run 2), most of it opening files (`dir_find`). The pictures of the
  test itself take 380 to 800 ms.
- 800x480 is too heavy. 400x240 fits as a default.
- `char`: the engine is compiled with `-fsigned-char` in the badge build
  (`compile_commands.json`). `host/` now has `-funsigned-char` for the rest, as
  on RISC-V; pictures of levels 2 and 18 are the same as before. Level 12 is not
  the same in two runs of one build. With an unsigned engine
  (`-DUNSIGNED_ENGINE=ON`) levels 2 and 18 differ: the option is needed.
- A Stadia pad was plugged in and recognised; nobody touched it.

Not tested: the release build inside a level. The debug run 4 had left a saved
game, the menu then has one entry more, and script 4 went to the load window
instead of a new game. That window showed the saved game with its picture;
nothing was loaded. Delete `/sd/abuse/saves/save*.spe` before script 4. The
window's clock was one hour behind local time (UTC).

On the card now: the release build and the data (283 files, with sound and
music; without `netlevel`, `levels/mac` and the add-ons pong, bong and example),
no script, no saved game. Not on the card: the fRaBs add-ons of the full
package.

## After the first slot (PC only)

- 400x240 is the default. F4 changes it to 320x200 and back, in the main menu
  and in a level, from the next start; the menu shows the view and the key.
- The files stay in memory (`ab_files.cpp`): after the start a task on the
  sound's core, below it, reads `art`, `sfx` and `levels` whole, into buffers on
  128 bytes: 252 files, 13 MB with `levels/mac` (about 12 MB without). It stops
  when less than 6 MB would be left. Until a file is there the engine reads the
  card as before. On a PC, levels 2 and 18, 60 s: 82 and 114 opens after the
  start, all from memory; only two names that do not exist (`.cpf`, `.hmi`) are
  still looked up on the card at a load. The pictures are the same with and
  without it. **Not measured on the badge**: the time it takes, and whether the
  stalls of 100 to 700 ms are gone.
- The heartbeat has `files: card N, memory N` for each 5 s, and the record has
  a line when the reading is done and one for each level that starts.
- Script 4 starts a new game from any menu: down to the last button, then five
  up. Three runs in a row on a PC, with the saved game of the run before, all
  went to level 0.

## Second badge slot, 2026-12-26: 0.1.0, 1adf13d

No crash; every run ended at the launcher. Files: `out/v010-release`,
`out/v010-level18` (both the release build), `out/v010-debug`, sheet
`out/badge-sheet-0.1.0.png` (not in git).

- Release build, script 4: a new game in level 0, then play, F2, F3, the menu.
- Stalls: release build, script 2, level 18, after the files were in memory. The
  longest `busy` in the windows without a picture written was 20 to 22 ms, and
  89 ms in the two where the level loaded again. It was 967 and 155 ms before.
  The card was opened 0 times in most windows, twice at a load. F2 took up to
  352 ms and F3 up to 171 ms; both use the card.
- Work a frame in level 18, as in the first slot: 13 to 15 ms of 66.7.
- Reading 223 files, 11.6 MB, takes 13 to 14.5 s beside the game, 0.8 to 0.9
  MB/s. Until then the engine still opens files on the card: 2.0 s at most in
  the release run, with the title and the level load in it.
- Lowest free: PSRAM 15.2 MB (level 18), internal 64,659 bytes.
- Sound: 398 to 483 ms/s of core 1 in level 18, worst block 9.5 of 11.6 ms, in
  the title while the files were read.
- One start took 14.4 s to the end of `abuse.lsp`, the two after it 9.7 and 9.8 s.
  Why is not known; it was the first after an install.
- The debug run says nothing about level 18: Enter in the menu loaded the saved
  game that script 4 had left. Delete `saves/save*.spe` before every script.
- Script 4 pressed F4 before the menu was there on that slow start, so only the
  second press counted and `settings.txt` had 320x200. It was deleted. The
  script now presses 5 s later. That version ran on a PC only.

On the card now: the release build 0.1.0 and the data; no script, no saved
game, no settings, so the first start is in 400x240.

## 0.1.1: port kit 0.4.0

### The volume at the start

`START_VOLUME` (100) is gone. `app_main()` makes the first call of
`tpk_audio_launcher_volume()`; the game's task may not, its stack is in PSRAM.
`saves/settings.txt` gets a line `volume=` only after a volume key in the game,
one second later or at the quit. The file of 0.1.0 never had a volume, so there
is no old default to take out. With no volume of its own the game follows the
headphone plug.

How loud the game's own mix is, on the PC, with `make_script.py`, 52 s of each of
the levels 0, 1, 2, 5, 8, 12, 15 and 18 (RMS of each second):

| | Median | Softest tenth | Loudest tenth | Peak |
|---|---|---|---|---|
| Music and effects | -15.9 dBFS | -17.8 | -12.4 | 0.0 |
| Music alone (levels 0, 5) | -16 and -20 dBFS | -24.1 | -15.7 | -2.0 |

The peaks reach the full scale, so the mix cannot be made louder without
distortion. One percent of volume is about 0.9 dB: at 70 it comes out about
27 dB below what 0.1.0 played at. In the first badge slot a microphone heard the
game at 100 at -32 to -35 dB, and silence at -50 to -57 dB. 27 dB less is -59 to
-62 dB, under that silence. So by these numbers the game at 70 is soft: to be
heard near the badge in a quiet room, not across it. That is a calculation; it
was not measured at 70. The mix is as loud as that of other ports at the same
volume (Duke Nukem II -15.9 to -20.5, Hocus Pocus -16 to -21 dBFS). The
launcher's volume decides, without a floor or a boost.

### Quick presses

- The input task is now the only reader of the kit's USB state, with
  `badge_hid_look()`, for the gamepad and the mouse. The task that writes
  `usb.txt` read the state too, each half second: that throws away what waits.
  The test found it.
- `ab_pad.c` keeps each change of the gamepad, 64 of them. A menu takes one at a
  look; play takes all at once, so it does not lag. What is older than a second
  is forgotten; on a page without a button (title, end) 250 ms, and everything
  when play begins or ends.
- An arrow key in a menu is a move of the pointer, and the engine's menus skip a
  move with another event behind it. Down and Enter in one look started a new
  game. `IsPending()` now says "nothing" once after an arrow.
- The badge's keys and the mouse go by the same rule as the gamepad: over and too
  old is forgotten, still down counts. Without that a mouse button that went down
  in a stall of more than a second did not shoot until it was pressed again, and
  a key from the start's 10 s ended the title. `abhost_stall` (`host/test_stall.c`)
  tests both.
- `host/test_taps.sh`: 18 checks. The input code of 0.1.0 in the same simulator
  fails the four of quick presses.

### The stall detector

It works in the release now (`CONFIG_FREERTOS_USE_TRACE_FACILITY`). Every wait of
the engine is `abp_delay_ms()` or a poll, and both report progress, as does each
file it opens: in menus, films, the pause and loading. The longest time without
a sign on the PC is 0.4 s (0.2 s in the 22 levels with the sanitizers). On the
badge the start works for up to 12 s without a wait, and opens some 190 files in
it.

`hang` in a script stops the game on purpose (`tools/badge/8-hang`).

### Tested on the PC

`host/test_taps.sh` three times, and once with the sanitizers;
`host/test_pad.sh`, nine cases; all 22 levels for 60 s with the sanitizers, new
seeds: no address error, nothing in the port's files. A walk through the menus
with the keys alone and with a gamepad alone (difficulty, volume window, quit
question, new game, back to the menu, back to the game): the same pictures in
21 of 23 shots. The two others are of the level after "Return to Game", where a
gamepad's A, still down from the menu, is a jump.

### For the badge

`tools/badge/5-...` to `9-...` and `2-...`, with the release build, on a card with a
`settings.txt` of 0.1.0. Runs 2 and 9 start a new game from any menu now: with the
saved game that run 5 leaves, they played that one and not their level. Not tested at all: a real gamepad and
mouse with 0.1.1, headphones, the launcher at 0.

On the badge, 2026-12-31, release build of 12dd49f, all six as expected, no `crash.txt` but after run 8:

- 5: "volume 70, the launcher's"; two quick taps moved the difficulty from medium to extreme; F2 and F3; seven right pictures.
- 6 and 7: the volume key gives 65, `settings.txt` has it, and the next start takes it.
- 8: back in the launcher by itself, `crash.txt` with "The previous run stalled for 30 s".
- 9: 45 s of pause and 45 s of menu and demos, no restart.
- 2: level 18 at 400x240, 15 to 22 pictures a second, busy at most 20 to 25 ms in the windows without a picture written.

Least internal RAM free in a level: 64,651 bytes.

## 0.1.2: the triggers of a Stadia controller

The pad sends a trigger as an axis and as a button, the left one 20 and the right
one 19. The port kit before 0.4.3 had the two names swapped, and `ab_input.c` takes
"button or axis": each trigger was both. `host/usb_sim.c` had them swapped too, so
`host/test_pad.sh` could not find it. It sends the bytes of a real pad now, and
`abhost_stall` has the three cases.

## Builds

| Date | What | Size |
|---|---|---|
| 2026-12-26 | first builds, debug and release, c8898c5; the ones of the first slot | 1,083,648 and 916,496 bytes |
| 2026-12-26 | 0.1.0, 1adf13d, debug and release, second slot | 1,085,792 and 918,640 bytes |
| 2026-12-31 | 0.1.1, debug and release; the release ran on the badge | about 1,091 and 926 KB, 17 and 15 pages |

0.1.1 against 0.1.0, release: 7 KB more in the file; 3 KB more of internal RAM in
use from the start. After the DMA pool of 64 KB about 181 KB are left at the start.

## Lessons for the skill

- `badge_hid_look()` has to be the only reader of the USB state in an app. A
  second task that calls `badge_hid_get_state()`, such as one that writes what is
  in the port to a file, throws away the presses and clicks that wait. Give it a
  copy from the task that looks. Source: `usb_mouse.c`, `host/test_taps.sh`.
  Badge: no. Belongs: input.md.
- A menu that skips mouse moves with another event behind them loses an arrow
  key that is translated to a move, when Enter comes in the same look. Test
  "down, Enter" in one moment, not only two equal taps. Source: `ab_event.cpp`,
  `arrow_out`. Badge: no. Belongs: input.md.

- The list of OPL3 functions for internal RAM in `components/opl/linker.lf` of
  tanmatsu-themehospital (and the same list in tanmatsu-OpenDUNE) names `opl_registers_base<4>`
  (the YMF278B). ymfm's YMF262 at 7c14828 is `<3>`: no name matches, ldgen says
  nothing, and the OPL runs from flash. In Theme Hospital's ELF
  `fm_engine_base<...3>::clock` is at 0x4008c0ae. After each build look with
  `nm`: it must be at 0x4ff..... Names that end in `.isra.0` need a `+` in the
  list. Source: `components/opl/linker.lf` here. Badge: no. Belongs: audio.md.
- Freedoom's GENMIDI (the Doom format) counts notes an octave below MIDI: note 0
  sounds as MIDI 12. A player that computes the frequency from the MIDI note
  must add 12 to the note offset and to the fixed notes of drums. Without it all
  music is an octave low, and no level check shows it. tanmatsu-openttd's
  `ottd_midi.c` reads the bank without a 12 too; not measured there. Source: a
  Fourier test of note 69 for 128 programs, `ab_sound.cpp` `load_bank()`. Badge:
  no. Belongs: audio.md.
- Run the address sanitizer on every level before the first badge build, also for
  an engine that many people play: Abuse had a dangling reference in its garbage
  collector, a stale mark into freed memory and a read in front of the screen.
  The runs took 75 s for 22 levels. Source: "Bugs of upstream" above. Badge: no.
  Belongs: diagnostics.md.
- When an upstream was modernised, compare a suspect line with the original
  source: 1996 had `x += -x1` and a Lisp space of 0x94000 bytes where the SDL
  port had `+=` and 0x1000. Source: videogamepreservation/abuse
  `imlib/image.c:482`, `abuse/src/game.c:2584`. Badge: no. Belongs: choosing.md.
- Replacing the platform files of an engine can also change the app's licence:
  only Abuse's SDL files are GPL, and the badge needs its own in their place
  anyway. Prove it with the files the build really read: `ninja -t deps` and a
  search for the licence text. Source: `SCOUT.md`. Badge: no. Belongs:
  choosing.md.
- The fixed 15 frames a second of a 1990s engine set the budget: 66.7 ms a frame.
  Look for the engine's own clock before estimating. Source: `game.cpp`,
  `calc_speed()`. Badge: no. Belongs: choosing.md.
- A count of PC instructions is too low when the C library copies with vectors:
  replace `memcpy` and `memset` by word loops with `--wrap`. Here it was 4 to
  17 % of a frame. Source: `host/words.c`. Badge: no. Belongs: choosing.md.
- A menu that draws only on a change shows no picture for a script's "shot", and
  a pad test in it proves nothing. Start a level first and compare the scrolled
  picture. Source: `host/test_pad.sh`. Badge: no. Belongs: diagnostics.md.
- Death, the next level and the end of a game with scripts in its data can be
  forced with a changed copy of one script, without playing. Source: "Tested on
  the PC". Badge: no. Belongs: playtest.md.
- Many equal effects in one tick (18 at once in Abuse's level 12) clip any mixer: start one
  voice, as loud as the loudest. Source: `ab_sound.cpp`, `sound_effect::play`.
  Badge: no. Belongs: audio.md.
- A scripted menu walk must start from the same saved files each time: a saved
  game adds a menu entry and moves every step after it. Clean the saves between
  runs. Source: "First badge slot" above, `out/release`. Badge: yes. Belongs:
  playtest.md.
- Many small files upload at 17 to 20 KB/s over badgelink, not 60 to 78, and one
  lost answer to a stat stopped the tool: ask again on a timeout. Source:
  `tools/upload_tree.py`, 283 files. Badge: yes. Belongs: badgelink.
- The OPL3 with effects took 390 to 490 ms/s of a core on the badge, where the
  count of PC instructions gave at most 380. Source: "First badge slot". Badge:
  yes. Belongs: choosing.md.
- Many small files on the card: read them whole into PSRAM with a background
  task after the start, and answer `open()` from there. Longest frame in play
  967 to 22 ms (89 ms at a level load), 12 MB of PSRAM, no change to the engine
  but the names of four calls. Source: `ab_files.cpp`, "Second badge slot".
  Badge: yes. Belongs: storage-memory.md.
