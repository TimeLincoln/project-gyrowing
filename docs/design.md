# Star Fox Zero: single-screen unified overhaul

Supplied by the user on 2026-12-30. Written for Wii U (Aroma/WUPS) and Cemu patching;
the chosen end result is a native PC port (see NOTES.md). Nothing in section 3 has been
checked against the game yet.

## 1. Summary

### 1.1 Problem
Retail splits play across two displays: third-person view on the TV, first-person
gyro-aimed cockpit view on the GamePad. Target Mode (`ZL`) and boss encounters move the TV
camera to wide cinematic angles, so off-axis weak points are hard to hit without the GamePad.

### 1.2 Objectives
1. **Single screen:** the whole campaign playable from one third-person display without
   losing aiming precision.
2. **Heading-tethered dual reticle:** separate ship trajectory from weapon aim, with an
   optional second cursor tethered within a fixed radius of the heading reticle.
3. **Aim modes:** Classic (nose-locked), Right-Stick Tethered, Hybrid (right stick + gyro).

## 2. Game design

### 2.1 Reticles
- **Primary (flight heading):** fixed along the ship's nose vector (local `+Z`); shows
  trajectory and collision clearance; moves on screen as the ship pitches and yaws.
- **Secondary (weapon aim):**
  - `aim_pos = heading_pos + offset_xy`, so it moves with the ship.
  - `length(offset_xy) <= R_max`, plus a clamp at 92% of the viewport edges.
  - Raycast from the chase camera through `aim_pos` gives the nose-turret target point.
  - Auto-centering: `offset_xy` decays to `(0, 0)` when the right stick is in the deadzone
    and gyro angular velocity is near zero. No manual `Y` reset needed.

### 2.2 Aim modes (selectable in the pause/config menu)
- **A, Classic:** no secondary cursor; right stick aim and gyro ignored; fire locks to the
  primary reticle.
- **B, Right-Stick Tethered (default):** `offset_xy = clamp_radius(stick_xy * R_max, R_max)`;
  springs back to centre on release.
- **C, Hybrid:** right stick sets the baseline; gyro angular velocity deltas add to it,
  within the same `R_max`.

### 2.3 Controls (modes B and C)
Mode A may optionally keep the retail right-stick flight maneuvers.

| Action | Retail | Unified |
| :--- | :--- | :--- |
| Steer | Left Stick | Left Stick |
| Aim cursor | GamePad gyro | Right Stick (+ gyro in C) |
| Laser / charge | `ZR` | `ZR` or `A` |
| Smart bomb | `R` / `B` | `Y` or `R3` |
| Boost | Right Stick Up | `X` |
| Brake | Right Stick Down | `B` |
| Bank | Right Stick Left / Right | `L` / `R` |
| Barrel roll | Double-flick Right Stick | Double-tap `L` or `R` |
| Somersault / U-turn | Left + Right Stick + `A` | Left Stick down/up + `X` / `B` |
| Target lock camera | `ZL` hold | `ZL` hold |
| Recenter aim | `Y` | Automatic (manual snap on `-`) |

Aim assist: slightly wider charged-shot lock-on cone and subtle projectile magnetism in
modes A and B.

### 2.4 Camera
- Standard flight: consistent over-the-shoulder chase camera.
- `ZL` and bosses: replace the detached cinematic camera with a target-biased chase camera
  that stays behind the ship and pans its look-at partway toward the target, keeping ship,
  reticles and weak point in view.

### 2.5 Vehicles

| Vehicle | Camera | Primary reticle | Secondary cursor | Special |
| :--- | :--- | :--- | :--- | :--- |
| Arwing (rails / all-range) | Chase, target-biased on `ZL` | Nose heading | Tethered (`R_max`) | Full reticle and auto-center rules |
| Walker | Grounded chase | Walk direction | Tethered (`R_max`) | Holding cursor at the horizontal edge turns the legs |
| Landmaster / Gravmaster | Tank chase | Hull heading | Extended horizontal `R_max` | Cursor at horizontal edge slews the turret 360°; hover on `X`/`B` |
| Gyrowing + Direct-i | Exterior Gyrowing | Gyrowing heading | Winch / Direct-i aim | Direct-i feed as a toggleable picture-in-picture window |

## 3. Modding and reverse engineering (as written for Wii U patching)

### 3.1 Target and tooling
PlatinumGames Wii U engine (`.cpk` / `.dat` archives), no public decompilation. PowerPC
patching of the main executable (`code.rpx`).
- Static analysis: Ghidra with a Wii U RPX loader.
- Dynamic debugging: Cemu debugger.
- Deployment: Cemu graphics pack `patches.txt`; Aroma WUPS plugin on console.

### 3.2 Input hook (`vpad.rpl`, `VPADRead`)
- Modes A and B: zero `VPADStatus.gyro`; set `angle` / `dir` to identity.
- Mode C: take gyro deltas into `offset_xy` with the right stick, then zero the raw gyro.
- Compute `offset_xy` from `rStick`, clamp to `R_max`, decay toward centre in the deadzone,
  then zero `rStick` in the struct passed on.
- Translate `X`, `B`, `L`, `R` into virtual right-stick pulses/holds
  (`VPAD_STICK_R_EMULATION_*`) so the game's boost, brake and roll state machines trigger.

### 3.3 Camera and weapon gimbal
- Keep the TV viewport on the primary chase camera during `ZL` and boss focus, with an
  interpolated look-at offset.
- Project the ship's nose vector through the TV view-projection to get `heading_pos`;
  `aim_pos = clamp_viewport(heading_pos + offset_xy, 0.92)`; unproject it to a world ray and
  overwrite the weapon aim quaternion.

### 3.4 HUD (GX2)
Retail draws the 2D aim cursor only to the GamePad buffer. In modes B and C, also draw it in
the TV UI pass at `aim_pos`, scaled to the TV resolution, optionally with a faint `R_max`
ring around `heading_pos`.

### 3.5 Scripted gates
Find tutorial checks that poll raw gyro deltas (e.g. Corneria training) and remove the stall
so analog or Classic input satisfies them.
