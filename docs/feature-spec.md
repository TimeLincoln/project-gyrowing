# Where the design touches the code

For each part of `design.md`: what has been located in `PRJ_030.rpx`, how sure it is, and
what is still missing. Addresses are of the USA disc. See `function-map.md` for the labels.

**Seen** means read in the code or its data. **Inferred** means taken from a name or from
position, and not yet checked.

## Input (design 3.2, 2.3)

The path from the hardware to the game. All seen in the decompiled code.

| step | function | does |
| :--- | :--- | :--- |
| 1 | `027aeba4` (from `027aee70`, five controllers) | `VPADRead` / `KPADReadEx` into 0xFC8-byte records at `1023fd50` |
| 2 | `027af204` | hardware bits to engine bits |
| 3 | `027afcc0` (from `02734828`) | dead zones, stick direction bits, gyro angles, `ZL`/`ZR` as buttons |
| 4 | `02734828` | publishes one 0x130-byte record per controller at `1017d8b0` |
| 5 | **`024ff500`** (from `025017a8`, `PlayerInputMgr`) | **engine bits to game actions; sticks; flick times** |

Step 5 is where remapping belongs. `PlayerInputMgr` is the object at `*10107284`: actions
held at `+0x40`, pressed at `+0x3c`; left stick `+0x24`, second left stick `+0x2c` (two
controller play), right stick `+0x34`; flick time stamps by direction at `+0x11c` (right
stick) and `+0x138` (left stick); gyro angles (three 16-bit) at `+0x1e8`.

| button (engine bit) | action bit | read by | meaning |
| :--- | :--- | :--- | :--- |
| `ZR` (`4000`) | `80c` | `02509e40`, transform exits | fire (inferred) |
| `ZL` (`800`) | `20` | camera and attention functions | target mode (inferred) |
| `L` (`400`) | `10` | `02509e40`, the mapper's own hold counter | not determined |
| `R`, right stick click (`2000`, `8000`) | `200` | player bullet update `02158704` | bomb (inferred) |
| `A` (`10`) | `40` | `02517fdc` | transform / lower Direct-i (Controls screen and tutorial text) |
| `B` (`20`) | `80` | Arwing `0252a788` | U-turn (seen: enters `StateID_UTurn`, record `101512b0`) |
| `X` (`40`) | `100` | Arwing `0252ab98` | somersault (seen: enters `StateID_Somersault`, record `101512d8`) |
| `Y`, left stick click (`80`, `1000`) | `1` | `025103c4` (`core_GyroReset`) | recenter (inferred) |
| `Minus` (`200`) | `1000` | not found | switch view (Controls screen) |

In two controller play, `A`, `B`, `X` and `Minus` are taken from the other controller.
Boost and brake are the right stick up and down, tilt is right stick left and right (Arwing
Controls screen). Game text is in `ui/*.dat` inside the `.cpk` archives (`tools/cpk.py`).

## Camera (design 2.4, 3.3)

The camera is one state machine in `CameraParamMgr` (`*10105410`); the current state is at
`+0x7d0`, switched by `026a4f8c(camera + 0x7d0, state record)`. State methods are listed in
`function-map.md` (method table `10027378`, matched by layout).

| function | does |
| :--- | :--- |
| `02195510` | per-frame selector (from `0271281c`): request bits at `+0xa40` pick Fail, SoftEvent, U-turn, Spin, or a new base state; consults `AttentionMgr` |
| `021952d8` | base state. `+0xaf0`: 1 Walker, 2 Arwing. `(*101062a4)+0xb4 == 1` gives the `Oneway` states (on rails, inferred); otherwise `Allrange`, or `Transform` |
| `02196f2c` | screen swap. Bit `8` of `(*101062a4)+0x248` enters `DrcTvSync`; clearing it enters `ArwingDrc` |

That swap bit is set by about 40 functions, among them boss and event code
(`02072a48`, `02086110`, `0209c308`). These are the scripted cuts to the GamePad view
(inferred from the state names). One hook in `02196f2c` covers all of them.

Missing: what exactly the camera does differently while `ZL` is held (`AttentionMgr`,
`0219ebc4`, `0219f888` read the action), the look-at math inside each `Allrange` update,
and any Landmaster-specific state (none found).

## Aiming and reticles (design 2.1, 2.2, 3.3, 3.4)

The gyro path is traced:

| step | function | does |
| :--- | :--- | :--- |
| integrate and recenter | `025103c4` | updates the angles at `PlayerInputMgr+0x1e8` |
| angles to aim | `024fe15c`, called by `02504b94` | writes the aim into the player manager (`*10107280`), `+0x380` to `+0x3c0` |
| per vehicle | slot `0xa8`: Arwing `0253b644`, Heli `02559cfc`, Landmaster `025680a0`, Walker `02577a60`, Buggy `0258028c` | each calls `02519034` |
| shared update | `02519034` | runs `0251515c`, `02504b94`, `02515d5c`, `02517fdc` and others |
| apply | `02504bf0` | reads the aim fields (from a restart and the cockpit update) |

So modes A to C can be built by replacing what `025103c4` leaves at `+0x1e8`: zero for A,
the right stick for B, both for C. That keeps the game's own weapon math. It is untested.

Still missing: the drawing of the cursor. `PlayerShotCursor` shares its method table with
the cockpit classes (`PlayerDrcCockpit*`, `PlayerDirectEyeDRC`), whose update is
`0250ccac`; slot names listed for that table as states are not reliable.
Lock-on: `LockonMgr`, `AttentionMgr` (`*1010540c`), `EnemyLockOnTarget`.

## Second screen (design 1.1, 3.4)

| item | where | status |
| :--- | :--- | :--- |
| Render targets for TV and GamePad | `02902e70`, `028fbd48` (`GX2SetTVBuffer`, `GX2SetDRCBuffer`) | seen |
| Copy to both screens | `029043d4` (`GX2CopyColorBufferToScanBuffer`) | seen |
| Cockpit and Direct-i objects | `PlayerDrcCockpit{AW,LL,Heli,Buggy}`, `PlayerDirectEyeDRC` | names seen |
| GamePad-only events and sounds | strings ending `_DRC` | seen as strings |

Missing: which scene passes draw to each target, and the 2D cursor's draw call.

## Vehicles (design 2.5)

Each vehicle class has the same method slots:

| slot | Arwing | Gyrowing | Landmaster | Walker | role |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `0xa7` | `025389a0` | `025586b4` | `02566e78` | `025767a8` | stick handling (calls `02511c1c`) |
| `0xa8` | `0253b644` | `02559cfc` | `025680a0` | `02577a60` | aim and fire (calls `02519034`) |
| `0xdd` | `0252b70c` | `02549008` | `02562718` | n/a | flight update |

The Walker's flight-state update is `02571270`. The Arwing's `Fly` update calls `0252a788`
(`B`), `0252ab98` (`X`) and `02525a80` (right stick, 17 KB: the main flight handling).
Flick detection for Walker and Landmaster is in `0251bcd0`. States `Rolling`, `UTurn` and
`Somersault` are named per vehicle; that `Rolling` is the barrel roll is inferred.
Missing: the Landmaster turret.

## Scripted gates (design 3.5)

`Tutorial*` area tags and `TITLE_TRAINING_*` strings mark the training code. No gyro check
has been located.

## Performance and visuals

Not in `design.md` yet.

- `02761734` chooses a frame scale of 1.0 or 2.0 (sixtieths per update) together with the
  swap interval 0 or 1, from bit `0x100000` of `101e5b14`.
- `027cc474` keeps that scale at `101b58ac` and clamps it to 1.0 to 2.0.
- So the engine can stretch a step to two sixtieths, but not shorten one. Rates above 60
  need the clamp changed and every user of the step checked.
- Not examined: how much gameplay code reads the scale rather than assuming one step.

## For the recompiler

The code uses the Espresso's paired-single instructions and their quantisation registers
(visible in `02194c00`), so the recompiler has to support them.

Recompilers tried on the game: `recompiler.md`.

## Not found, and how to find it

| item | design | why it is open |
| :--- | :--- | :--- |
| Drawing of the aim cursor and its on-screen position | 2.1, 3.4 | no name or string marks it |
| Scene passes drawn to each screen; Direct-i picture-in-picture | 2.5, 3.4 | only the final copy is located |
| Tutorial gyro checks | 3.5 | not identified among the readers of the gyro angles |
| Meaning of `L` | 2.3 | not on the Controls screen; read by `02509e40`, `0216c5cc` |
| `ZL` and boss framing inside the camera states | 2.4 | needs values seen while running |

These are quickest to settle with the game running: change a value and see what moves. That
means the recompiled port (or Cemu's debugger, which is not installed).
