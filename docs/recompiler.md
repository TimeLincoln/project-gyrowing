# Recompiler trial

2026-12-30, on `PRJ_030.rpx` (3,140,941 instruction words, 435 imported system functions).
Nothing was linked into a program or run: this measures translation and compilation only.

The tools are cloned in `external/` and their output is in `generated/recomp/`, both
git-ignored.

| tool | commit | license | what happened on this game |
| :--- | :--- | :--- | :--- |
| [DolRecomp](https://github.com/AH64-dll/DolRecomp) | `71c3122` | GPL-3.0 | translated all of it in 0.5 s; all 769 C files compile |
| [3dWorldRecomp](https://github.com/BelmanteGu/3dWorldRecomp) | `4e9a4f9` | MPL-2.0 | refuses the executable (known game builds only); its instruction translator covers all of it |
| [rpxrecomp](https://github.com/sunryze-git/rpxrecomp) | `e231200` | GPL-2.0 or later | builds; stops: needs `gx2.rpl` from the console's system software |
| [nWiiURecomp](https://github.com/BlackLineInteractive/nWiiURecomp) | `d911856` | none: `LICENSE` holds only `404: Not Found` | analyzes (54,135 functions, 3,890 unresolved); translation stops on unsupported instructions |

## DolRecomp

- Decode: 6 words not known, reported as embedded data.
- Output: 795 MB of C. With `gcc -O1`, 4 jobs: 6 minutes, 329 MB peak for the largest
  process, 516 MB of objects.
- The objects need only `external/DolRecomp/src/cpu/cpu.c` and the C library.
- It is a CPU translator only. Graphics, audio, input, files and threads would all be ours.
- Not checked: how it treats calls to imported functions.

## 3dWorldRecomp

- `tools/recomp/ppc2c.py` translates all but the same 6 words.
- The driver is tied to *Super Mario 3D World* and *Wind Waker HD* builds by file hash,
  with per-game hooks and address maps. A third game needs those separated out.
- Its host layer (`runtime/`, 14 MB) has handlers, matched by name only, for 278 of the 435
  imports: `coreinit` 100 of 131, `gx2` 78 of 96, `snd_core` 38 of 46, `vpad` 4 of 10.
  Whether they behave correctly for this game is unknown.

## rpxrecomp

It recompiles the console's system libraries along with the game, so it needs files from a
Wii U: `otp.bin` to download them, or a system dump. None were supplied, so its handling of
this game is untested.

## nWiiURecomp

Run with `--any-title` (analyzer) and a minimal profile with `verify_hash = false`. The
instructions it rejected include `fdivs`, `mfspr`, `ps_mr` and `ps_abs`: at least 19 kinds,
in 7,049 blocks.

## Rebuild

```sh
cap() { systemd-run --user --scope -q -p MemoryMax=8G -p MemorySwapMax=0 choom -n 1000 -- "$@"; }
cap cmake -S external/DolRecomp -B external/DolRecomp/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cap cmake --build external/DolRecomp/build -j4 --target dolrecomp
cap external/DolRecomp/build/dolrecomp --cpu espresso -j4 game/files/code/PRJ_030.rpx generated/recomp/dol
```

## Can the 3dWorldRecomp handlers be taken alone?

2026-12-30. All 112 Linux source files of `runtime/` and its bundled Cemu code were
compiled, and the references between the objects followed from each group of handlers.

- Any one group (`coreinit`, `gx2`, `snd_core`, `vpad`, ...) reaches 88 to 90 files,
  about 48,000 lines. All 278 handlers together reach 94 files, 49,032 of 53,180 lines.
- This is counted by whole files, so one reference pulls in a file. Cutting references and
  stubbing them would make the set smaller; how much smaller is not measured.
- From the recompiled game code, those files need four symbols: the function table and the
  import table with their counts.
- 25 places in 13 files refer to one of the two other games (searched: `GC()`/`GD()`
  addresses, game id checks and names). Unmarked hard-coded addresses would not show.
- Handlers take a `Cpu*`. DolRecomp's code uses `CPUState`, so it needs a conversion at
  every crossing; 3dWorldRecomp's translator emits `Cpu` code.
- `gfx/vulkan/backend.cpp` does not compile against this machine's Vulkan headers (macOS
  portability names are gone). A patched copy was used for the measurement.
