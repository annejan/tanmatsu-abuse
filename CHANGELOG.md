# Changelog

## 0.1.2

- With a Stadia controller each trigger also did what the other one does:
  firing also used the special power, and the special power also fired. Now each
  trigger does its own. Other controllers did not have this fault.
- tanmatsu-port-kit 0.4.3.

Tested on a PC with the reports of a real Stadia controller. Not played by hand.

## 0.1.1

- The game starts at the volume that you set in the launcher, for the speaker
  or for headphones. Version 0.1.0 always started at the loudest. When you
  change the volume with the volume keys in the game, the game keeps yours for
  the next time; 0.1.0 forgot it. With the launcher at 70 the game is about
  27 dB softer than 0.1.0 was: turn it up if you hear too little.
- Quick presses are no longer lost in the menus: two fast taps of a gamepad's
  button counted as one, and an arrow key with Enter right behind it pressed
  the button before the one you wanted.
- A key or a button that you pressed while the game was still loading, or in the
  fade before the title's text, no longer ends that text. What you still hold
  down counts.
- When the game stands still for 30 seconds, the badge goes back to the
  launcher. The released 0.1.0 stayed as it was.
- After a crash or a standstill there is a report in `abuse/crash.txt` on the
  SD card.
- tanmatsu-port-kit 0.4.0.

Tested on a PC, and by script on the badge. Not played by hand.

## 0.1.0

The first release.

- Abuse with the files of abuse 0.8: all levels, the demos, music by an
  emulated OPL3 chip and the sound effects.
- The game's own 15 frames a second on the 800x480 panel. The view is 400x240;
  F4 changes it to the 320x200 of 1996, from the next start.
- Aim with the keyboard alone, with a USB mouse, or with the right stick of a
  USB gamepad.
- F2 saves anywhere in a level, F3 loads that saved game.
- The game's files are read into memory in the background, so that the first
  sight of an enemy does not wait for the SD card.
- Not in this version: the level editor and the network game.
