# Abuse for Tanmatsu

[Abuse](https://github.com/Xenoveritas/abuse), the dark run and gun game of
Crack dot Com (1996), on the [Tanmatsu](https://tanmatsu.cloud) badge
(ESP32-P4, 800x480, no GPU).

**Status:** version 0.1.2. The game runs on the badge at its own 15 frames a
second, with sound. Version 0.1.0 was played by hand there with a USB game
controller. 0.1.1 changed the volume at the start and quick presses in the
menus, and 0.1.2 repairs the triggers of a Stadia controller; these two were
tried by script on the badge and not played by hand.
`NOTES.md` has what was tested and measured.

You need the files of the game. The app and this repository contain none.

## Game data

1. Download `abuse-0.8.tar.gz` from http://abuse.zoy.org/wiki/download and
   unpack it.
2. Copy what is **in** its folder `data` to the folder `/abuse` on the SD card:
   `abuse.lsp`, `art`, `addon`, `levels`, `lisp`, `music`, `sfx` and the others
   (23 MB).

So `/abuse/abuse.lsp` must be on the card, not `/abuse/data/abuse.lsp`. A card
reader is the fastest way. When a file is missing, the app says which one and
goes back to the launcher. Without `music` or `sfx` the game is silent.

The sound effects and the music are by Bobby Prince, who let them be
distributed with Abuse, unchanged. The rest was released into the public domain
(`SCOUT.md` has the sources).

## Keys

| Key | Does |
|---|---|
| A, D | walk |
| W | jump, climb |
| S | climb down, use (doors, switches, consoles) |
| Arrows | turn the aim |
| Space, Enter | fire |
| Shift, Ctrl, Alt | special power |
| Q, E | previous, next weapon |
| Tab | swap the arrows and W A S D |
| F1 or H | show the keys |
| F2 | save |
| F3 | load what F2 saved |
| F4 | the view: 400x240, or 320x200 as in 1996, from the next start |
| P | pause; Space or Enter goes on |
| Esc | menu; back |
| Volume keys | volume: the game keeps it. Until then it plays at the launcher's volume |
| Power button | leave the game |

The main menu shows the view and its key in the lower left corner.

In menus the arrows go from button to button and Enter presses. After you died,
press Space.

A USB mouse aims with its cross: left button fire, right button special, wheel
weapons. The arrows then walk too.

| USB gamepad | Does |
|---|---|
| Left stick or D-pad | walk, climb, choose in a menu |
| Right stick | aim |
| Right trigger | fire; go on after you died |
| Left trigger, X | special power |
| A | jump; press in a menu |
| B | down, use; back in a menu |
| Y or right shoulder, left shoulder | next, previous weapon |
| Start | menu |
| Back | pause; the right trigger goes on |

The gamepad must be a standard USB HID gamepad, such as a Stadia Controller or a
DualShock 4. Xbox controllers, and others in XInput mode, are not. If a gamepad
does nothing, look in `/abuse/saves/usb.txt`: it says what the badge saw.

## Saving

F2 saves at once, anywhere in a level; F3 loads. The save consoles in the
levels work as in the original, with their own list. F2 uses the last of its 15
places. Saved games and settings are in `/abuse/saves`. After a crash, or when
the game stood still for 30 seconds, `/abuse/crash.txt` has a report.

## Build

```
git clone https://github.com/annejan/tanmatsu-abuse
cd tanmatsu-abuse
git submodule update --init
make badgelink                 # once: the upload tool
make build DEVICE=tanmatsu
make install DEVICE=tanmatsu   # over badgelink, with the launcher running
```

ESP-IDF v6.0.2. `RELEASE=1` builds without log and console. The engine is an
unchanged submodule; `components/abuse/sources.cmake` says what is built of it
and which lines the build changes in a copy.

`host/` builds the same engine and port for a PC without a window: input comes
from a script, pictures and sound go to files. `host/test_pad.sh` tests gamepads
with raw USB reports through the badge's own USB code, and `host/test_taps.sh`
quick presses in the menu and the volume in the settings. `abhost_stall` tests
presses from a time in which the game did not look.

## Licence

The port is under the MIT licence, the engine is in the public domain, and the
app has no GPL code. `LICENSE` lists the parts.
