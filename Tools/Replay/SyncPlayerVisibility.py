"""Run in Unreal after editing the Camera Cuts track of an imported TreeWorld highlight."""
import re

import unreal as u


ONBOARD = '01  Onboard'
PLAYER = re.compile(r'Player / player / (\d+)')


def visibility_keys(start, stop, end, cuts):
    """A player segment can exist only during its recorded lifetime and outside Onboard."""
    if not 0 <= start < stop <= end:
        raise ValueError('Player segment falls outside the original timeline.')
    next_frame = 0
    hidden = []
    for a, b, onboard in sorted(cuts):
        if a != next_frame or b <= a:
            raise ValueError('Use contiguous hard cuts without gaps, blends or overlaps.')
        if onboard:
            hidden.append((a, b))
        next_frame = b
    if next_frame != end:
        raise ValueError('Camera Cuts must cover the whole playback range.')
    times = {0, start, stop}
    for a, b in hidden:
        times.update((a, b))
    return [(t, start <= t < stop and not any(a <= t < b for a, b in hidden)) for t in sorted(times)]


def one(items, label):
    if len(items) != 1:
        raise ValueError('Expected one ' + label + '. No changes made.')
    return items[0]


def read_keys(channel):
    keys = []
    for key in channel.get_keys():
        at = key.get_time()
        if abs(at.sub_frame) > 1e-5:
            raise ValueError('Cannot replace subframe player keys.')
        keys.append((at.frame_number.value, key.get_value()))
    return sorted(keys)


def plan(sequence):
    if sequence.is_read_only() or sequence.get_playback_start() != 0:
        raise ValueError('Use an editable highlight starting at frame zero.')
    end = sequence.get_playback_end()
    spawnables = sequence.get_spawnables()
    camera = one([b for b in spawnables if str(b.get_display_name()) == ONBOARD
                  and isinstance(b.get_object_template(), u.CameraActor)], 'original Onboard camera')
    track = one(sequence.find_tracks_by_type(u.MovieSceneCameraCutTrack), 'Camera Cuts track')
    cuts = []
    for section in track.get_sections():
        if not section.is_active():
            continue
        binding = sequence.resolve_binding_id(section.get_camera_binding_id())
        if not binding.is_valid() or not isinstance(binding.get_object_template(), u.CameraActor):
            raise ValueError('Each active cut must use a camera spawned by this sequence.')
        cuts.append((section.get_start_frame(), section.get_end_frame(), binding.get_id() == camera.get_id()))

    changes = []
    spans = []
    for binding in spawnables:
        label = str(binding.get_display_name())
        if not label.startswith('Player / '):
            continue
        match = PLAYER.fullmatch(label)
        if not match or not isinstance(binding.get_object_template(), u.SkeletalMeshActor):
            raise ValueError('Unrecognized player binding: ' + label)
        transform = one(binding.find_tracks_by_type(u.MovieScene3DTransformTrack), label + ' transform track')
        motion = one(transform.get_sections(), label + ' transform section')
        start, stop = motion.get_start_frame(), motion.get_end_frame()
        if start != int(match.group(1)) or not motion.is_active():
            raise ValueError('Player motion was moved or muted: ' + label)
        spans.append((start, stop))
        spawn = one(binding.find_tracks_by_type(u.MovieSceneSpawnTrack), label + ' spawn track')
        section = one(spawn.get_sections(), label + ' spawn section')
        if section.is_locked() or not section.is_active() or (section.get_start_frame(), section.get_end_frame()) != (0, end):
            raise ValueError('Player spawn section is locked, muted or trimmed: ' + label)
        channel = one(section.get_all_channels(), label + ' spawn channel')
        old = read_keys(channel)
        times = {t for t, _ in old}
        if (not {0, start, stop} <= times
                or any(t < 0 or t > end or (v and not start <= t < stop) for t, v in old)):
            raise ValueError('Player spawn keys do not match the recorded lifetime: ' + label)
        new = visibility_keys(start, stop, end, cuts)
        if old != new:
            changes.append((section, channel, old, new))
    if not spans:
        raise ValueError('No imported TreeWorld player tracks found.')
    spans.sort()
    if any(a[1] > b[0] for a, b in zip(spans, spans[1:])):
        raise ValueError('Player segments overlap. No changes made.')
    return changes


def replace(channel, values):
    for key in list(channel.get_keys()):
        channel.remove_key(key)
    for frame, visible in values:
        channel.add_key(u.FrameNumber(frame), visible)
    if read_keys(channel) != values:
        raise RuntimeError('Sequencer did not retain the requested player keys.')


def sync(sequence):
    changes = plan(sequence)
    if not changes:
        return 0
    with u.ScopedEditorTransaction('Sync TreeWorld player to camera cuts'):
        attempted = []
        try:
            for section, channel, old, new in changes:
                section.modify()
                attempted.append((channel, old))
                replace(channel, new)
        except Exception:
            for channel, old in reversed(attempted):
                replace(channel, old)
            raise
    return len(changes)


def sync_open_highlight():
    editor = u.LevelSequenceEditorBlueprintLibrary
    sequence = editor.get_focused_level_sequence()
    if not sequence or sequence != editor.get_current_level_sequence():
        raise ValueError('Open the highlight directly in Sequencer, not inside a master sequence.')
    if editor.is_playing() or u.get_editor_subsystem(u.LevelEditorSubsystem).is_in_play_in_editor():
        raise ValueError('Stop Play and pause Sequencer first.')
    count = sync(sequence)
    if count:
        editor.refresh_current_level_sequence()
    u.log(f'TreeWorld: updated {count} player spawn sections. Review before saving.')


if __name__ == '__main__':
    sync_open_highlight()
