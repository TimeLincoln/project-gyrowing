# Star Fox Zero

Goal: decompile Star Fox Zero (Wii U) and improve it, as a native PC port.
Improvements wanted: controls, performance/visuals, game design. Design: docs/design.md.

## State (2026-12-30)
- Disc image: `game/disc/Star Fox Zero (USA) (En,Fr,Es).wux` (WUP-P-AFXE).
- Keys in `game/keys/` (`game.key`, `common.key`).
- Extract: `python3 tools/extract.py game/disc/*.wux game/keys game/files` (5,038 files,
  5.2 GB; title `GM00050000101B0400`). `game/` is git-ignored.

## Executable: `game/files/code/PRJ_030.rpx`
- `.text` 12,563,764 bytes. Relocation tables kept (`.rela.text/rodata/data`).
- No function names: the symbol table's function entries are imports and section data only.
- Strings survive for some names: `::StateID_ArwingDrc`, `::StateID_DrcTvSync`,
  `CameraParamMgr`, `AreaTagCamera*`; one source path under `D:\home\PRJ_030\p1\framework`.
- Imports include gx2 (96), coreinit (124), snd_core (46), snd_user (57), padscore (20),
  vpad (10, including `VPADRead`).
- Data: CRI `.cpk` archives (4) and `.usm` movies; sound banks look like Wwise.

## Analysis (port route: static recompilation, chosen by the user 2026-12-30)
- Docs: `docs/feature-spec.md` (design to code, gaps, next steps), `docs/function-map.md`.
- Rebuild: Ghidra (`~/dc-tools/ghidra_12.1.4_PUBLIC`, GhidraRPXLoader 0.9.2 installed per
  user) imports into `generated/ghidra`, project `sfz`; then `tools/ghidra/SeedFunctions.java`
  with code pointers from the relocations, `ExportFunctions.java` to `generated/functions.tsv`,
  and `python3 tools/map.py game/files/code/PRJ_030.rpx generated/functions.tsv generated`.
- Seeds: `python3 tools/seeds.py game/files/code/PRJ_030.rpx generated/seeds.txt`.

## Open
- docs/design.md has no performance/visuals section yet.
- docs/design.md targets Wii U / Cemu patches; in the port, its hooks become changes in the
  ported code. Whether console/Cemu builds are also wanted: not decided.
- Recompiler: 3dWorldRecomp, of four tried (`docs/recompiler.md`).

## Existing work (from search results only, not inspected)
No Star Fox Zero port or decompilation found. Wii U recompilation toolkits:
- https://github.com/sunryze-git/rpxrecomp (Linux host, GX2 to Vulkan)
- https://github.com/BlackLineInteractive/nWiiURecomp
- https://github.com/BelmanteGu/3dWorldRecomp (one game, proof of concept)
- https://github.com/AH64-dll/DolRecomp (PowerPC to C, experimental Wii U)

## Port (`port/`, from 2026-12-30)

3dWorldRecomp's translator and host layer (`port/UPSTREAM.md`). State: boots, creates its save,
and plays well into the tutorial on the RX 9070 XT at 60 fps (headless gamescope, scripted A
presses), TV and GamePad pictures both drawn; audio output starts. Not tried: a desktop window,
a real controller, gyro aim, listening to the audio. Unchecked: the black screen with only the
volume indicator and subtitles after the logos (opening movie?). `tools/missing.py` lists
unhandled imports. Hidden GPU test runs: `gamescope --backend headless -- build/sfz/starfoxzero ...`
(Xvfb falls back to the CPU renderer).

```sh
tools/build.sh                                     # translate, configure (preset sfz), compile
build/sfz/starfoxzero --game game/files --save build/save
```

Fixed on the way (each would break a game the host layer had not met):
`mfspr UPIR` read 0; `OSMutex` owner and count not kept in game memory; locked cache missing,
and it must sit at `0xFFC00000`; coroutines; tiling apertures; `OSFastMutex`; a few `coreinit`,
`padscore`, `snd_core` and `GX2Init*Reg` calls; asynchronous save calls never answered; empty
texture slots that shaders still sample.

## Control layout (`port/runtime/src/sfz/sfz_controls.cpp`)

The user's layout, applied around the player input update (hook `025017A8`), menus untouched:
ZL bomb, ZR half rapid fire / full hold-release, L/R tilt (double tap rolls), Y boost, A brake,
X somersault, B U-turn, left stick click target view, D-pad up switch view. D-pad down =
transform (user agreed). `WWHD_SFZ_RETAIL=1` turns it off,
`WWHD_SFZ_PADLOG=1` logs it.

Boost, brake and tilt have no action in the game, only the right stick's axis, so the game's
stick read (hook `024FF1EC`) takes it from the buttons. The pad record's sticks run to +-1000.

Aim: in cockpit view the right stick and mouse work like the gyro (goes where pushed and
stays); in the chase view the reticle is where the stick is held and springs back after 150 ms at rest, while the mouse
leaves it where it is. Cockpit view (views
swapped, no chase camera running, or "sight your teammates" showing): the view turns, all the way round (stick 90 degrees a second across, 60 up, at full tilt). Chase
view: the reticle moves, edges at 26 degrees up and 44 across. Stick dead zone 0.08 and curve 2
(`WWHD_SFZ_STICK=deadzone,curve`). Right stick click re-centres and recalibrates; D-pad left turns
gyro aim on and off (off by default). No heading reticle (the user's choice).

One window: the GamePad window starts off; D-pad up brings the GamePad's view to it.

Seen in a flight run: boost, brake, tilt, double-tap roll change what the ship does. Seen in
scripted runs: X, ZL translate; D-pad up swaps views; gyro toggle with a simulated turn. Not
tried: B, left stick click, D-pad down, analog ZR, a real stick's feel, real gyro, vehicles other
than the Arwing.

GamePad speaker sounds (`runtime/src/sfz/sfz_sound.cpp`): each event's output mask comes from
`WwiseInfo.wai` (2 TV, 4 GamePad), read by `027C4414`. GamePad-only events are moved to the TV,
except `NAME_DRC` copies of a TV event. 1318 events are GamePad-only in the table, 52 of them
copies. `WWHD_SFZ_SNDLOG=1` logs the moves. Not yet listened to.
The cockpit hum (`02515088`) runs only while the views are swapped (`101E5B30` bit `0x1000`, the
cockpit on the TV). Voice lines (1199 of the moved events, hints and level and boss dialogue) play
in either view; the `-96 dB` switch on some boss sounds is headphone mode, not the view.

GamePad-only content still to handle: Direct-i's view (design: picture in picture); HUD elements
drawn only to the GamePad and the scripted GamePad cuts with the window off (not yet traced).

Test runs must pass `WWHD_NO_HOST_INPUT=1 WWHD_RUMBLE=0` and hide controllers
(`SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT=0x0000/0x0000`), or they rumble the user's pad.

On-screen prompts (`sfz_prompts.cpp`, hook `028E5CE4`, message-file binder): HUD guides, pause
Controls labels and the subtitles that name a control, matched by message name. `[8003:n]` picture
numbers: 0/2 B, 1/3 A, 4 Y, 5 X, 6 L, 7 R, 8 ZL, 9 ZR, 10 +, 11 -, 20 L click, 21 R stick, 29 R
click, 30/31/32 D-pad rest/up/down. Voice audio still names the old controls. Seen on screen:
boost guide, one tutorial subtitle, Arwing Controls; other vehicles' screens not seen.
`WWHD_SFZ_PROMPTLOG=1` logs each.

Prompt styles (`sfz_glyphs.cpp`, hook `028FD738`): F1 > Controls > Button prompts, Automatic /
Wii U / Xbox / PlayStation. Replaces the button pictures with Kenney Input Prompts art (CC0, `port/assets/glyphs`, `tools/glyphs.py` makes `glyph_art.h`) in the game's atlas (ui_core 79C096FA), by
bound position; subtitles follow at the next message load. `WWHD_SFZ_STYLE` presets it (tests).
Seen on screen: Arwing Controls in both styles.

Keyboard and mouse (user's layout): LMB fire/lock, RMB target view, WASD move, mouse aim, Shift
boost, Ctrl brake, Space somersault, R U-turn, Q/E tilt, F bomb, T transform, V view, Enter pause,
middle click
re-centres, G gyro. Mouse is captured while the player's vehicle reads the pad; `WWHD_SFZ_MOUSE` = pixels from
centre to edge (500). Outside flight Enter confirms, Backspace goes back. Prompt style "Keyboard and
mouse" (Automatic picks it when keys were used last); its pictures follow the default keys only.
Checked headless: keys reach the game in the tutorial, Arwing Controls icons. Not checked: mouse.

## Cheats and menu
F1, or Start + Back held half a second (Home also opens it). Cheats tab (`sfz_cheats.cpp`): infinite
health (024f6934), laser level (024f65e8), Retro / Black Arwing (024eca24), unlock all (stage clear
and complete bits, medals, save flags 0..29, then savesystem.sav). Switches last for the session.
Checked headless: unlock writes the save; tutorial flight runs with the switches on. Not checked in
play: damage, laser and ship effects, the map after unlocking.

## Release package (`port/launcher`, `port/packaging`)

AppImage with a launcher after the Cubello port's: it makes the program on the player's machine from
their `.wux`/`.wud` (+ `<name>.key`, `common.key`), `.wua` or unpacked folder; nothing from the game is
packed. `--portable` / `--no-portable` (data in `StarFoxZeroData` beside the AppImage), `--make
IMAGE|FOLDER|-` without a window. Build (podman, Ubuntu 22.04, needs `generated/port-gen`):
`LLVM_MINGW=<llvm-mingw for Linux> port/packaging/build-appimage.sh VERSION builds/linux`.
Tested: portable from the disc image, normal from a folder, the built game booting, the first
launcher screen. Not tested: the launcher's buttons and file pickers, other distros, SteamOS.
