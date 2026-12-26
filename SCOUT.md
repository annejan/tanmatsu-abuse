# Scouting Abuse for the Tanmatsu

Verdict: **go**. The game asks for about a quarter of the time that a frame has,
2 to 3 MB of heap and 0.9 MB of flash. "Measured" below is on a PC, on
2026-12-26, written before the first badge run. Estimates are marked.

## The deciding numbers

| | Measured on a PC | Estimate for the badge | Limit |
|---|---|---|---|
| A frame at 320x200 | mean 1.5 M instructions, p95 2.3 M, p99 3.7 M | 11 ms, 17 ms, 28 ms | 66.7 ms |
| A frame at 400x240 | mean 2.1 M, p95 3.1 M, p99 5.0 M | 16 ms, 24 ms, 38 ms | 66.7 ms |
| A frame at 640x400 (level 12) | mean 6.5 M, p95 8.2 M | 49 ms, 62 ms | 66.7 ms |
| A frame at 800x480 (level 12) | mean 9.6 M, p95 11.4 M | 73 ms, 86 ms | 66.7 ms |
| Heap at its peak, 32 bit | 1.8 to 2.6 MB; 2.7 MB at 400x240; 3.0 MB with the fRaBs files of 0.8 | the same, and 2.3 MB for three pictures | 21 to 25 MB |
| Stack of the game | 36 KB (32 bit), 42 KB (64 bit) | the same | free to choose |
| App | 916,496 bytes (release), 1,083,648 (debug) | - | 3,276,800 |
| Start: work of the CPU | 140 M, the first time 242 M | 1.1 s, 1.8 s, and the card | - |
| Start: files | 180 files, 3.5 MB in 530 reads | some seconds | - |

How: 32 bit build, `memcpy` and `memset` in 32 bit words
(`host/words.c`), instructions counted with `perf_event_open` for the game's
thread, sound left out; all 22 levels, 60 s each with a scripted player,
16,742 frames for each of the first two sizes. The rate for the estimate is
7.6 ms for a million PC instructions: X-Wing (OpenXW) on the badge, also plain C
that draws in 8 bit into PSRAM (`choosing.md`). The largest frames (13 to 28 M)
are those that load something.

The game runs its logic and its picture at a fixed 15 a second. That is the
original speed, and there is nothing to win from a faster machine.

Measured on the badge later, on 2026-12-26: 9 to 11 ms a frame at 320x200, 13 to
17 ms at 400x240, 43 to 53 ms with drops to 8 frames a second at 800x480 (`NOTES.md`, "First
badge slot").

## Which source

| Tree | What it is | |
|---|---|---|
| Xenoveritas/abuse, be3f22e | zoy.org's 0.8 on SDL 2, CMake, fixes until now | **taken** |
| abuse.zoy.org, 0.8 | Sam Hocevar's cleaned tree on SDL 1.2, last of 2011 | the source of the data |
| metinc/abuse | a newer fork: high resolution art, sound fonts, network | more than the badge needs |
| videogamepreservation/abuse | the release of 1996 as it was | for reading: it settled two bugs |

Xenoveritas' tree is the newest one that still is the game of 1996, and all that
touches the machine is in one folder of 9 files (`src/sdlport`) and
`imlib/event.cpp`.

## Licences

**Code.** The engine is in the public domain (header of each file, `COPYING`).
`src/lol`, `sdlport/hmi.*` and `errorui.h` are under the WTFPL. The GPL files are
`sdlport/` {setup, sound, errorui.cpp, jdir, timing, joystick, event, video}
and `imlib/event.cpp`; `COPYING` does not name the last one. The port has its
own code in their place, so the app is MIT with BSD parts. Checked: no source or
header of the build (`ninja -t deps`) has a GPL header.

**Data.**

| Part | Status | Source |
|---|---|---|
| Graphics, Lisp scripts | public domain | `COPYING` of 0.8 and Xenoveritas |
| Levels 00 to 03 (shareware) | public domain | Dave Taylor, 23 July 1997, in Debian's abuse-lib 2.00 |
| Levels 04 to 21 (registered) | free to distribute with Abuse-SDL; `COPYING` says public domain | in 1997 Dave Taylor still said that they "shouldn't be out there"; abuse-data 2.00 says that Jonathan Clark and Dave Taylor made them free; abuse.zoy.org: "still unclear" |
| Sound effects, music | (c) 1995 Bobby Prince. May be distributed, not changed | `COPYING`; abuse.zoy.org; Debian has them in non-free |

What an app repository entry may have: the app, and if wanted the graphics,
scripts and levels 00 to 03. The registered levels are in upstream's own "free"
package (`abuse-free-0.8`), which leaves out only `sfx` and `music`; whether we
follow that is the owner's decision. The effects and the music are for the
player to bring. The port now takes the simple way: the player brings
everything from `abuse-0.8.tar.gz`, which has all of it. The game runs without
`sfx` and `music` (tested).

## Traps

- **64 bit:** the tree is clean. The only misaligned structure (`spec_entry` in
  `imlib/specs.cpp`) is so on 64 bit only; with 4 byte pointers it is aligned.
- **RV32:** `int32_t` is `long`, so `Min` and `Max` of `common.h` are ambiguous
  in one place (four overloads in `port/ab_prefix.h`). `char` must be signed. The
  engine calls methods on NULL: `-fno-delete-null-pointer-checks`.
- **Lisp:** two spaces with a copying collector. Upstream starts both at 4 KB
  and grows by half: some thirty copies at the start. The permanent one ends at
  232 KB on 32 bit (430 KB with the fRaBs files); the temporary one, emptied at
  each step, never had more than 2.2 KB. The recursion of the collector is in
  the 36 KB of stack. Two real bugs were in it, see `NOTES.md`.
- **Light:** upstream leaves out the light above 320x200 (`xres * yres <=
  64000`), a limit of 1996. With it raised, light is about a fifth of the
  game's instructions at 800x480. The conversion of the picture to RGB565 costs
  more (about two fifths).

## Music

HMI files, which the engine itself turns into MIDI. Played on an emulated OPL3
(ymfm) with Freedoom's instruments. Measured on a PC: music and effects 4 to 5 ms
for a second of sound. Estimate: 37 to 38 % of core 1, what tanmatsu-themehospital
measured on the badge for the same OPL code; there the code ran from flash
(`NOTES.md`), here it is in internal RAM.

## Left out

The editor (its code is linked, nothing opens it) and the network game.
