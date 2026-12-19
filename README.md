# TreeWorld — Battlefield × Bodycam Tactical Demo (Unreal Engine 5.9)

A tactical **Battlefield × Bodycam** urban combat experience built on Unreal Engine 5.9 (`Small City — District Control`).

## Features (Demo Build)
- **Live-City Title Menu**: High-altitude orbiting camera watching live AI squads, police, and air traffic battling across Small City, with `DEMO` (Loadout & Map Briefing), `SETTINGS` (Graphics / Resolution Scale / FPS Cap), `F10` End Match, and zero-overhead `POST-MATCH RECORDINGS`.
- **Bodycam Tactical Gunplay (`Plugins/TreeCombat`)**:
  - Camera-center ballistic tracing (`LineTraceMultiByObjectType`), guaranteed **1-hit kill headshots**, clean tracer streaks, and material-matched small-arms wall impacts & bullet holes.
  - Full ammo management (`30/150` Assault Carbine, `15/90` Tactical DMR, `40/200` CQB SMG) with `R` reload, reload progress bar, and live `HIT` / `HEADSHOT` / `ELIMINATED` confirmation.
  - Full tactical movement: **Crouch** (`C` / `Left Ctrl`), **True Prone** (`Z` / `X`), **Lean Left/Right** (`Q` / `E` with wall-clip check), and **ADS** (`RMB`).
- **Live Air Traffic**: F-15E fighter jets and Ka-52 attack helicopters flying banked patrol circuits over the city.
- **DirectX 11 Prebaked Build**: Packaged standalone `TreeWorld.exe` (`-d3d11`) for fast startup and crash-free stability.

## Controls
| Key | Action |
|---|---|
| `W A S D` | Move / Drive |
| `Mouse` | Look / Aim |
| `LMB` | Fire |
| `RMB` | Aim Down Sights |
| `R` | Reload |
| `C` / `Left Ctrl` | Crouch (Toggle / Hold) |
| `Z` / `X` | Prone / Lay Down |
| `Q` / `E` | Lean Left / Right |
| `V` | Toggle 1st / 3rd Person Camera |
| `F10` / `End` | End Match → Return to Main Menu |
| `Esc` / `P` | Pause / Save Replay Clip |

## Building & Packaging
- **Play Uncooked (DX11 Smooth):** Run `Play-TreeWorld-Smooth.cmd`
- **Package Standalone Windows Build:** Run `Build-Windows.ps1` (requires Unreal Engine 5.9 at `C:\UE\UE_5.9`)
