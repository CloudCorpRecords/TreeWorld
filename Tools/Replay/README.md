# TreeWorld highlights

Open `Small_City_LVL`, open a sequence under `/Game/TreeWorld/Replay/Edits` in Sequencer and enable **Lock Viewport to Camera Cuts**.

- `LS_TW_CityContact_Recut` is an eight-second match recording with an embedded take. It cuts from Street to Onboard at frame 72, to Shoulder at 157 and back to Street at 192. Try the recut instructions below without playing a new match.
- `LS_TW_CityOverview_Recut` is an alternate edit of that recording. It opens on Street, cuts to District at 48, Onboard at 88, Shoulder at 156 and District at 192. Look for Works at frame 0 and Freight at 79.
- `LS_TW_WorksPass` is a staged van pass. Scrub across frame 120 in both directions to inspect the breach.

## Save a replay without a score change

1. Right after the moment you want, pause Small City with **Esc**, **P** or **Menu** and choose **Save replay**. This keeps up to 96 samples (about eight seconds) ending just before pause. There is no countdown or additional footage after the click. If the match has just started, resume briefly and try again.
2. Wait for **Replay saved**. You can save once per pause. The six newest manual takes use `TW_CityTake_v1_0` through `TW_CityTake_v1_5`, separate from automatic highlights. Import favorites before the next six saves.
3. Stop Play with Small City still open. Choose **File → Execute Python Script → `Tools/Replay/ImportSavedReplay.py`**. The newest usable take opens as `LS_TW_Take_…` in Sequencer. The **Saved take** marker identifies the last sample. Events at that sample are kept on the same marker.

For an older manual take, use the Python console setup below and call `editor["import_highlight"](1, manual=True)` for the second newest. Add `manual=True` when choosing a raw manual clip, including with `angle` or a list of cuts. Omit it for `source=shots` or `cuts=shots`: the open edit already identifies the recording.

## Import a highlight

1. Play Small City. The recorder samples up to 96 frames at 12 Hz and queues a save 1.5 seconds after a change to your elimination or death count. Give it time to finish before stopping Play. Close events share a clip.
2. Stop Play, keep Small City loaded, and choose **File → Execute Python Script** in Unreal Editor. Select `Tools/Replay/ImportHighlight.py`.
3. The importer creates a new Level Sequence under `/Game/TreeWorld/Replay/Edits`. The game keeps the six newest raw clips in `TW_CityFilm_v1_0` through `TW_CityFilm_v1_5`. Importing does not overwrite a previous edit.

New imports keep a compressed copy of the sampled take in the sequence's editor metadata. Import a highlight before the game reuses its slot. You can then rename the sequence and recut it after the raw clip is gone. This stores the data used to rebuild the edit, not video or recorded sound. Keep Small City and the referenced assets available.

The importer skips unreadable or incomplete recordings and reports them in the Output Log. It does not change the raw saves. When two samples land on the same 30 fps frame, it moves the later sample and its event marker forward to the next available frame.

To import an older clip in the Unreal Python console, use the following, changing `1` to the desired index (`0` is the newest usable clip):

```python
import runpy
import unreal
editor = runpy.run_path(unreal.Paths.project_dir() + "Tools/Replay/ImportHighlight.py")
editor["import_highlight"](1)
```

Run `editor["location_index"]()` to list the usable raw clips by district in the Output Log without creating an edit. `take 1 @ frame 79` means `editor["import_highlight"](1, manual=True)` and then scrub to frame 79. Locations follow the player near the six objectives, not camera direction or capture ownership. A blank district means no footage in the current slots, not that older embedded edits are gone.

For a trailer take, use `editor["import_highlight"](0, angle="Street")` in the same console. Choose `"Street"`, `"Shoulder"`, `"District"` or `"Onboard"` to follow that angle for the whole clip. Each import creates a separate sequence with the angle in its name, player visibility and reconstructed audio matched to that camera. The other camera tracks remain editable. Seat changes, obstructions and redeploys can still cause jumps within an angle.

`District` adds a fourth camera only when requested in an angle or cut list. It pans from an elevated fixed position. If a building or vehicle blocks any sampled view, that stretch uses Street instead. Try a shorter District cut around a corner. Only loaded geometry is tested. Review the result with the intended city blocks loaded.

## Make a multi-angle edit with matching sound

For a clip longer than six seconds, this example opens on the street, moves onboard at two seconds, follows from behind, and returns to the street:

```python
editor["import_highlight"](0, cuts=[(0, "Street"), (60, "Onboard"), (125, "Shoulder"), (180, "Street")])
```

Each number is the **first frame** of the new shot at 30 fps. Start at zero and use increasing whole frames within the clip. The final shot continues to the end. The new `_Recut` sequence hides the player on every Onboard shot. Motor loops and district ambience get volume keys on both sides of a cut, even between recording samples. Impact sounds use the camera active when the impact starts.

To use cuts you already made in Sequencer:

1. Open the original highlight directly, stop Play and pause the timeline. Keep the original camera binding names and use frame-aligned hard cuts across the full playback range.
2. In the same Python console session, run `shots = editor["open_cuts"]()`. Close the original sequence so its parked-vehicle overrides and replay actors are cleared.
3. Run `editor["import_highlight"](cuts=shots)` in the same session. The new sequence keeps the source take. Omit the raw index for an embedded take.

To try a different camera or cut list from the same take, use `editor["import_highlight"](source=shots, angle="Shoulder")` or `editor["import_highlight"](source=shots, cuts=[(0, "Street"), (60, "Onboard")])` for a clip longer than two seconds.

Older edits without embedded data still need the raw clip. The importer looks up the recording number in `LS_TW_Highlight_…` even if the clip index has shifted. If you removed that number when renaming an older edit, specify the matching raw index, for example `editor["import_highlight"](1, cuts=shots)`. If the raw clip is gone, the old sequence is still editable directly in Sequencer.

This copies only the **cut timing and camera choices** into a new sequence. It regenerates camera paths, cast and sound from the recording. It doesn't copy custom lens edits, moved cameras or hand-mixed tracks. To keep those edits in place, use the visibility-only script below.

## Edit the cut

The **Onboard** track uses recorded camera position, rotation and lens. **Shoulder** and **Street** are alternate camera paths generated against the loaded level. Scrub them for obstructions.

After changing camera cuts, use **File → Execute Python Script → `Tools/Replay/SyncPlayerVisibility.py`** with the highlight open directly in Sequencer, paused and outside Play. It hides the player on every **Onboard** cut and restores the correct body on exterior cuts, including after a seat change or redeploy. Keep the original binding names, use frame-aligned hard cuts without gaps or overlaps, and leave the full playback range intact.

The script replaces the **Player / player** spawn keys, including any custom keys inside a segment. Duplicate the sequence first if you have hand-edited those keys. It leaves camera, animation and audio tracks alone. Scrub the cuts, then save or use **Undo**. Nothing is saved automatically.

On foot, **Street** tries a fixed camera position for each continuous stretch of at least a second. It pans with the player’s movement, so a sudden head turn doesn’t swing the camera around the block. If no position keeps the player in view at every sample, it uses a moving shot. Both moving cameras try the opposite side when crowded and a higher angle when both sides are blocked.

**Redeploy** markers identify where the player returns; all three cameras cut there, and the new body starts a separate track. Short clips may omit the opening or closing cut to avoid a flash of another angle. All three camera tracks remain editable.

When riding, **Onboard** cuts directly between seats. **Shoulder** follows behind the vehicle and **Street** tracks it from the side. Both follow the chassis rather than the rider's head. If a wall crowds the shot, the camera tries the other side and then overhead.

For clips with vehicle data, new edits hide the parked fleet, including vehicles added to Small City after recording. The alternate cameras check other vehicles at their recorded positions using padded body bounds. City geometry still comes from the loaded editor level. Scrub tight turns and moving objects to check for obstructions between samples.

**Street** and **Shoulder** can look through a recorded yard-wall opening once the center breaks away. The side pillars still block the camera. When a camera move would cross the wall before it opens, the edit holds the previous shot until the opening frame. The level itself stays intact.

The **Impact** audio tracks reconstruct nearby dents, crumples, broken windows, broken windshields and wall breaches from recorded state changes. They are not a recording of the full game mix. In `LS_TW_WorksPass`, play from before frame 60 for the dent, then listen at 120 for the crumple, windshield and breach. The partial crack at 60 is intentionally silent.

Each section is a separate non-looping sound. Its volume is based on the initial camera cut at the impact, fading to silence at 60 m. Adjust **Volume** if you move the camera or change the cut. Simultaneous copies of the same sound use the nearest one. Damage already present at the start of the clip and repairs do not trigger effects.

New imports can also create **Motor** tracks from the vehicle's position and seat history. **Start** plays on entry, not when changing seats or opening a clip mid-drive. **Idle**, **Low** and **Road** expose **Volume** and **Pitch** keys based on speed and the original cuts. These are reconstructed sounds, not microphone recordings. If a sound is missing from `/Game/TreeWorld/Audio/Transport`, the importer skips that layer and lists it in the Output Log. Existing sequences are unchanged.

**District** tracks use the `TW_Sound_` actors near the camera. The importer temporarily loads missing sound actors, then releases only those it requested. You don't need to open every district for the audio, but the camera still needs the street geometry loaded for collision checks. Each stereo loop stays at its local level within 12.5 m and fades out at 88 m. The importer bakes the initial cuts into **Volume** keys. Adjust these after moving the camera. Mute the District tracks if mixing the edit with a separate live game recording that already includes ambience.

The **FX** bindings reconstruct the instant a pane breaks, a wall opens or a bumper detaches. Glass and masonry reuse the gameplay geometry with a **Debris clock** channel driven by sequence time. Move the spawn, transform and clock sections together if retiming them. The bumper's movement is baked onto its transform track. In `LS_TW_WorksPass`, the three events start at frame 120. Glass leaves at 141, masonry at 154, and the bumper remains until the cut ends.

The importer reconstructs character animation from movement and stance, not recorded bones. It selects forward, backward or sideways steps relative to the character's facing direction. The `A_TW_Low` sections use recorded horizontal speed to pace crouch steps and a separate idle loop for holding still. A change in capsule height alone does not start a step. These changes apply to new imports; existing edits keep their animation tracks.

Vehicle body stages, intact/cracked/missing pane states, seat positions and wall openings are replayed. Ragdoll physics, dust particles and complete first-person equipment animation are not captured. The **Original** visibility tracks temporarily hide placed props; closing the sequence restores them. Do not delete those tracks unless you also remove their replay replacements.
