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
- 320x200 with pixels of 1.2 (4:3), as in 1996. F4 sets 400x240, which is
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

Anything on the badge. A real mouse, pad or USB keyboard. A whole level played
to its end by a person. The balance of music and effects by ear.
`tools/upload_tree.py` ran against a stand-in for badgelink only.

## The badge slot

About ten minutes, with the data on the card before it starts (16 MB in 366
files, or 23 MB in 545 with everything of 0.8: a card reader or the USB disk app; `tools/upload_tree.py
<data> /sd/abuse` over badgelink takes 4 to 6 minutes by the usual 60 to
78 KB/s). Folder to claim: `/sd/abuse`. The app is 17 pages of AppFS (debug),
14 (release).

1. Install the debug build. For each of `tools/badge/1-...` to `3-...`: put its
   `args.txt` and `script.txt` in `/sd/abuse`, delete `/sd/abuse/test-record.txt`,
   start the app, wait 85 s; it goes back to the launcher by itself. Fetch
   `test-record.txt`, `log.txt` and `shot*.raw` (`port-kit/tools/shot2png.py`).
2. Install the release build, the same with `4-...` (40 s; ends by the quit).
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

## Builds

| Date | What | Size |
|---|---|---|
| 2026-12-26 | first builds, debug and release, not run | 1,083,648 and 916,496 bytes |

## Lessons for the skill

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
