# TreeWorld — Battlefield × Bodycam Tactical Demo (Unreal Engine 5.9)

A tactical **Battlefield × Bodycam** urban combat experience built on Unreal Engine 5.9 (`Small City — District Control`).

## What's New in `v0.2-battlefield-bodycam`
- **Universal Drivable Ground Vehicles (`F` Enter / Exit)**:
  - Drive any city vehicle (`BP_StreetTransport`, `BP_DamageCar`, `vehCar`, `vehTruck`, `vehVan`) with `W A S D` steering/throttle, `Space` handbrake, and `V` Chase / Bodycam Cockpit camera toggle.
  - High-speed ramming breaches `BP_TW_YardWall` yard walls, wrecks `BP_DamageCar` chassis, shatters glass, and roadkills enemy combatants, with a live Vehicle Speedometer (KM/H) & Hull Integrity HUD.
- **Full Battlefield Urban Destruction**:
  - **M67 Frag Grenades (`G`)**: Physics-bouncing grenades with 2.3s fuse, radial Chaos/Actor blast damage, shockwave VFX, and killfeed attribution (3 per life, refilled on respawn).
  - **Destructible Environment**: Gunfire, grenades, and vehicle ramming dynamically trigger `BP_TW_YardWall` breaches, `BP_DamageCar` doors/wheels/wreckage, `BP_StreetTransport` glass/front-impact fracture, and `BP_ExplosiveBarrel` chain explosions.
- **Shootable & Destructible Air Combat (`UTreeAirTrafficSubsystem`)**:
  - F-15E fighter jets and Ka-52 attack helicopters flying banked patrol circuits over Small City can be shot down with small arms or blasts — triggering flaming spiral crashes, mid-air explosions, killfeed confirmation, and 25s reinforcement respawns.
- **AAA Bodycam Tactical Gunplay & HUD (`Plugins/TreeCombat`)**:
  - **3-Slot Weapon Switching (`1` / `2` / `3`)**: `M4A1 CARBINE` (30/150), `MK14 EBR DMR` (15/90), and `MP7 CQB SMG` (40/200), plus **`AUTO` / `SEMI` Fire Mode Toggle (`Middle Mouse` / `K`)**.
  - **Bodycam Tactical Flashlight (`L`)**: Helmet/camera-mounted `USpotLightComponent` for dark alleys and interiors.
  - **Camera-Center Ballistics**: Guaranteed **1-hit kill headshots** on every weapon, clean tracer streaks, material-matched small-arms impacts, and `HIT` / `HEADSHOT` / `ELIMINATED` hitmarkers.
  - **Authentic Bodycam HUD**: Top-right `REC ●` live timestamp, tactical killfeed, red damage vignette flash, reload bar, and zero-clutter single crosshair.
  - **Full Tactical Movement**: **Crouch** (`C` / `Left Ctrl`), **True Prone** (`Z` / `X`), **Lean Left/Right** (`Q` / `E` with wall-clip check), and **ADS** (`RMB`).
- **Live-City Title Menu**: High-altitude orbiting camera watching live AI squads, police, and air traffic battling across Small City, with `DEMO` (Loadout & Map Briefing), `SETTINGS` (Graphics / Resolution Scale / FPS Cap), `F10` End Match, and zero-overhead `POST-MATCH RECORDINGS`.
- **DirectX 11 Prebaked Build**: Packaged standalone `TreeWorld.exe` (`-d3d11`) booting directly into `Small_City_LVL` in ~12 seconds with zero GPU hangs.

## Controls
| Key | Action |
|---|---|
| `W A S D` | Move / Drive Vehicle |
| `Mouse` | Look / Aim |
| `LMB` | Fire |
| `RMB` | Aim Down Sights |
| `1` / `2` / `3` | Switch Weapon (`M4A1` / `MK14 DMR` / `MP7 SMG`) |
| `Middle Mouse` / `K` | Toggle `AUTO` / `SEMI` Fire Mode |
| `R` | Reload |
| `G` | Throw M67 Frag Grenade |
| `F` | Enter / Exit Nearby Vehicle |
| `Space` | Jump / Vehicle Handbrake |
| `L` | Toggle Bodycam Tactical Flashlight |
| `C` / `Left Ctrl` | Crouch (Toggle / Hold) |
| `Z` / `X` | Prone / Lay Down |
| `Q` / `E` | Lean Left / Right |
| `V` | Toggle 1st / 3rd Person (or Cockpit / Chase Cam in Vehicle) |
| `F10` / `End` | End Match → Return to Main Menu |
| `Esc` / `P` | Pause / Save Replay Clip |

## Building & Packaging
- **Play Prebaked Standalone (Recommended):** Launch `TreeWorld.exe -d3d11 -windowed -ResX=1600 -ResY=900` from the prebaked Windows build (`D:\TreeWorldBuild\Windows\TreeWorld.exe` or Desktop shortcut `TreeWorld`).
- **Play Uncooked (DX11 Smooth):** Run `Play-TreeWorld-Smooth.cmd`
- **Package Standalone Windows Build:** Run `Build-Windows.ps1` (requires Unreal Engine 5.9 at `C:\UE\UE_5.9`)
