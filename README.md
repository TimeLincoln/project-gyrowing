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

Two files beside the image, one key each. No keys are included; they come from your own console.

| File | Key |
| :--- | :--- |
| `<image name>.key` (`MyGame.key` for `MyGame.wux`) | that disc's key |
| `common.key` | the Wii U common key |

Each is a plain text file with the key as 32 hex characters (spaces and line breaks are ignored), or
the raw 16 bytes. The name must end in `.key`, not `.txt`; Windows can hide that second extension.

## Build

- Linux: put the unpacked game (`code`, `content`, `meta`) in `game/files`, run `tools/build.sh`,
  then `build/sfz/starfoxzero --game game/files --save build/save`.
- AppImage (builds the game on the player's machine from their copy): `port/packaging/build-appimage.sh`.
- Windows package (builds the game on the player's machine too): `port/packaging/build-windows.sh`, run by
  `.github/workflows/windows.yml`. Tested under Wine only.

See [NOTES.md](NOTES.md). The host layer comes from another project: [port/UPSTREAM.md](port/UPSTREAM.md).

GPL-3.0. The code taken from upstream keeps its MPL-2.0 (`port/LICENSE`); other licences are listed in
`port/packaging/NOTICES.md` (the launcher's drawing code is AGPL-3.0).
