# Project Gyrowing

A native PC port of Star Fox Zero (Wii U, USA) by static recompilation, with a new control scheme
(dual stick, optional gyro, mouse and keyboard) and everything on one screen.

No game files are included. You need your own copy.

## Build

- Linux: put the unpacked game (`code`, `content`, `meta`) in `game/files`, run `tools/build.sh`,
  then `build/sfz/starfoxzero --game game/files --save build/save`.
- AppImage (builds the game on the player's machine from their copy): `port/packaging/build-appimage.sh`.
- Windows (test build): `port/packaging/build-windows.sh`. `play.bat` unpacks a disc image (with its keys)
  or `.wua` on first run. The program holds the game's translated code, so it is not for distribution.
  Tested under Wine only.

See [NOTES.md](NOTES.md). The host layer comes from another project: [port/UPSTREAM.md](port/UPSTREAM.md).

GPL-3.0. The code taken from upstream keeps its MPL-2.0 (`port/LICENSE`); other licences are listed in
`port/packaging/NOTICES.md` (the launcher's drawing code is AGPL-3.0).
