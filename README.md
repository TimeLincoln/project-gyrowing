# Project Gyrowing

A native PC port of Star Fox Zero (Wii U, USA) by static recompilation, with a new control scheme
(dual stick, optional gyro, mouse and keyboard) and everything on one screen.

No game files are included. You need your own copy.

## Play

Download the Linux AppImage or the Windows zip (untested on real Windows) from
[Releases](../../releases). Put your copy of Star Fox Zero (USA) beside the AppImage or `StarFoxZero.exe`: a `.wux` or `.wud` disc image with its keys, a `.wua`, or the unpacked folder (`code`, `content`,
`meta`). The game is built on your machine the first time. `--portable` keeps everything beside the
AppImage.

### Keys (disc images only)

Two files **in the same folder as the image**, one key each. No keys are included; they come from your
own console. The disc key file is named like the image, with `.wux` or `.wud` **replaced** by `.key`; the
other is named exactly `common.key`. For example, `gyrowing.wux` requires `gyrowing.key`:

```
gyrowing.wux    your disc image, under any name
gyrowing.key    that disc's key (not gyrowing.wux.key)
common.key      the Wii U common key
```

Each is a plain text file with the key as 32 hex characters (spaces and line breaks are ignored), or
the raw 16 bytes. The name must end in `.key`, not `.txt`; Windows can hide that second extension.

A copy of Cemu's `keys.txt` in the image's folder works in place of the disc key file: every key in it is
tried. Cemu has the common key built in, so its `keys.txt` normally lacks it: supply `common.key` too, or
add the common key to `keys.txt` as another line.

## Controls

| In flight | Xbox | PlayStation | Nintendo / Wii U layout | Keyboard and mouse |
| :--- | :--- | :--- | :--- | :--- |
| Move | Left stick | Left stick | Left stick | W A S D |
| Aim | Right stick | Right stick | Right stick | Mouse (or arrow keys) |
| Fire: rapid | RT part way | R2 part way | ZR part way* | |
| Fire: single shot; hold and release to lock on | RT all the way | R2 all the way | ZR | Left click |
| Bomb | LT | L2 | ZL | F |
| Tilt left / right; tap twice to barrel roll | LB / RB | L1 / R1 | L / R | Q / E |
| Boost | X | Square | Y | Shift |
| Brake | B | Circle | A | Ctrl |
| Somersault | Y | Triangle | X | Space |
| U-turn | A | Cross | B | R |
| Target view (hold) | Click left stick | L3 | Click left stick | Right click |
| Chase / cockpit view | D-pad up | D-pad up | D-pad up | V |
| Transform | D-pad down | D-pad down | D-pad down | T |
| Re-centre aim | Click right stick | R3 | Click right stick | Middle click |
| Gyro aim on / off | D-pad left | D-pad left | D-pad left | G |

\* Rapid fire needs an analog trigger. ZR on Nintendo controllers is a switch, so it only fires and locks on.

### Aiming

- The right stick and mouse turn your aim, which stays where you leave it until you click the right
  stick (middle click) to re-centre.
- **Chase view:** the reticle stops at the screen edges.
- **Cockpit view:** the view turns with your aim, all the way round.
- **Gyro** is off at first. It adds to stick or mouse aim and needs a controller with a motion sensor
  the port can read, such as a DualShock 4, DualSense or Switch Pro controller. Xbox controllers have
  none. Re-centre also recalibrates it.

### Button prompts

The game's on-screen prompts match the new controls: its button pictures, flight hints, pause-menu
control list and tutorial subtitles. The voice lines still describe the original controls.

Pictures for Wii U, Xbox, PlayStation, and keyboard and mouse are included. They follow the device you
are using, and follow your bindings if you change the face buttons. To keep one style, set "Button
prompts" in the port's menu.

### Menus

The game's menus keep its own buttons, by position on the pad: confirm is the right face button (Xbox B,
PlayStation Circle) and back is the bottom one (Xbox A, PlayStation Cross). On the keyboard, confirm is
Ctrl, back is R, Start is Enter and Select is Tab.

The port's own menu (settings, key bindings, cheats): **Start + Back** together, or **F1**.

## Build

- Linux: put the unpacked game (`code`, `content`, `meta`) in `game/files`, run `tools/build.sh`,
  then `build/sfz/starfoxzero --game game/files --save build/save`.
- AppImage (builds the game on the player's machine from their copy): `port/packaging/build-appimage.sh`.
- Windows package (builds the game on the player's machine too): `port/packaging/build-windows.sh`, run by
  `.github/workflows/windows.yml`. Tested under Wine only.

See [NOTES.md](NOTES.md). The host layer comes from another project: [port/UPSTREAM.md](port/UPSTREAM.md).

GPL-3.0. The code taken from upstream keeps its MPL-2.0 (`port/LICENSE`); other licences are listed in
`port/packaging/NOTICES.md` (the launcher's drawing code is AGPL-3.0).
