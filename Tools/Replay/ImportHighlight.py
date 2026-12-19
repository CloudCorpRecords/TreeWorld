"""Run from Unreal's Execute Python Script menu with Small City open and Play stopped."""
import base64
import json
import math
import re
import zlib
from bisect import bisect_right
from contextlib import contextmanager
from itertools import groupby
import unreal as u


FPS = 30
PREFIX = 'TW_CityFilm_v1_'
TAKE_PREFIX = 'TW_CityTake_v1_'
MANUAL_TAKE = 3
EVENT_LABELS = {1: 'Elimination', 2: 'Down', MANUAL_TAKE: 'Saved take'}
SOURCE_TAG = 'TreeWorld.HighlightSourceV1'
SOURCE_LIMIT = 4 * 1024 * 1024
DESTINATION = '/Game/TreeWorld/Replay/Edits'
SEQUENCES = u.MovieSceneSequenceExtensions
V = u.Vector
KIT = '/Game/TreeWorld/Characters/FieldKit/'
DAMAGE = '/Game/TreeWorld/Destruction/'
EDIT_FX = '/Game/TreeWorld/Replay/Effects/'
TRANSPORT = '/Game/TreeWorld/City/BP_StreetTransport'
CAMERA_RADIUS = 13.
CAMERAS = {'Street': '03  Street', 'Onboard': '01  Onboard', 'Shoulder': '02  Shoulder', 'District': '04  District'}
# Pane order and actor-local centers from BP_StreetTransport.TW Fracture Pane.
PANES = {
    'Panel': [(124, 0, 46), (-207, 0, 51), (57, -78, 44), (57, 78, 44),
              (-57, -77, 46), (-57, 77, 46), (-155, -74, 51), (-155, 74, 51),
              (134, -80, 32), (134, 80, 32)],
    'Saloon': [(63, 0, 20), (-159, 0, 25), (18, -76, 19), (18, 76, 19),
               (-80, -76, 20), (-80, 76, 20)],
}
STARTER = '/Game/AIvsAISystem/DemoContent/AnimStarterPack/'
CHAIR = '/Game/HugeAnimBundle/UE4/LLSS/AnimPacks/Sit/Anims/MainLoops/Chair/A_chair_loop'
ANIMS = {
    'idle': STARTER + 'Idle_Rifle_Hip',
    'jog': STARTER + 'Jog_Fwd_Rifle',
    'jog right': STARTER + 'Jog_Rt_Rifle',
    'jog back': STARTER + 'Jog_Bwd_Rifle',
    'jog left': STARTER + 'Jog_Lt_Rifle',
    'duck': KIT + 'A_TW_LowHold',
    'low': KIT + 'A_TW_LowFwd',
    'low right': KIT + 'A_TW_LowRight',
    'low back': KIT + 'A_TW_LowBwd',
    'low left': KIT + 'A_TW_LowLeft',
    'crawl': '/Game/BSP_ZombieAnims/Animations/Crawl/AS_NAAT_Zombie_FastCrawl',
    'down': '/Game/BSP_ZombieAnims/Animations/GetUp/AS_NAAT_Zombie_LieProne_To_Idle_Stand',
    'fall': '/Game/BSP_ZombieAnims/Animations/Interactive/Human/AS_NAAT_Human_Grab_To_TakeDown',
    'drive van': KIT + 'A_TW_DriveVan',
    'drive saloon': KIT + 'A_TW_DriveSaloon',
    'seat 2': CHAIR + '06', 'seat 3': CHAIR + '02', 'seat 4': CHAIR + '01',
}
TEAMS = {0: 'Red', 1: 'Blue', 4: 'Green', 5: 'Gold', 6: 'Police'}
IMPACTS = '/Game/Audio/SoundWaves/Vehicle/Impacts/'
MOTOR = '/Game/TreeWorld/Audio/Transport/SW_TW_'
BODY = IMPACTS + 'VehToVeh/Metal_Body/sfx_Veh_Impact_Body_nl_'
# Same one-shots and near-field gains as BP_StreetTransport and BP_TW_YardWall.
# The source packages spell "Imapct" this way.
FOLEY = {
    'Dent': (BODY + '03', .17),
    'Crumple': (BODY + '08', .36),
    'Window': (IMPACTS + 'sfx_Imapct_Window_Break_nl_01', .18),
    'Windshield': (IMPACTS + 'sfx_Imapct_Windshield_Break_nl_02', .20),
    'Breach': (IMPACTS + 'sfx_Impact_Debris_Gen_nl_02', .29),
}


def library(*, manual=False):
    """Raw slots, newest first. Some may have incomplete frame data."""
    result = []
    clip_class = u.EditorAssetLibrary.load_blueprint_class('/Game/TreeWorld/Replay/BP_TW_Film')
    for i in range(6):
        name = (TAKE_PREFIX if manual else PREFIX) + str(i)
        if u.GameplayStatics.does_save_game_exist(name, 0):
            try:
                film = u.GameplayStatics.load_game_from_slot(name, 0)
            except RuntimeError as error:
                u.log_warning(f'Skipping {name}: {error}')
                continue
            if film and film.get_class() == clip_class and film.get_editor_property('FormatVersion') == 1:
                if manual and film.get_editor_property('HighlightKind') != MANUAL_TAKE:
                    u.log_warning(f'Skipping {name}: not a manual replay.')
                    continue
                result.append(film)
    return sorted(result, key=lambda clip: clip.get_editor_property('Serial'), reverse=True)


def unpack(film, *, warn_overflow=True):
    get = film.get_editor_property
    count, cursor = get('FrameCount'), get('NextFrame')
    if not (2 <= count <= 96 and 0 <= cursor < 96):
        raise ValueError('Incomplete highlight')
    times, sizes, scores = [get(k) for k in ('FrameTimes', 'FrameSizes', 'FrameScores')]
    ids, positions, rotations, states = [get(k) for k in ('SubjectIds', 'Locations', 'Angles', 'State')]
    highlight = get('HighlightTime')
    if not math.isfinite(highlight):
        raise ValueError('Invalid highlight time')
    frames = []
    previous_time = -math.inf
    mark = None
    for i in range(count):
        row = (cursor - count + i) % 96
        if row >= min(len(times), len(sizes), len(scores)) or not 2 <= sizes[row] <= 64:
            raise ValueError('Missing frame header')
        subjects = {}
        for j in range(row * 64, row * 64 + sizes[row]):
            if j >= min(len(ids), len(positions), len(rotations), len(states)):
                raise ValueError('Truncated subject data')
            subjects[ids[j]] = (positions[j], rotations[j], states[j])
        if not {'view', 'player'} <= subjects.keys() or not math.isfinite(times[row]):
            raise ValueError('No recorded viewpoint')
        stamp = times[row]
        if stamp <= previous_time:
            raise ValueError('Non-monotonic capture times')
        previous_time = stamp
        if not frames:
            origin = stamp
        at = round((stamp - origin) * FPS)
        # Two distinct samples can round to one Sequencer frame after a hitch.
        # Keep both state transitions and return to the original clock at the next gap.
        if frames:
            at = max(at, frames[-1][0] + 1)
        if stamp == highlight:
            mark = at
        frames.append((at, scores[row], subjects))
    if warn_overflow and get('Overflow'):
        u.log_warning('Some frames reached the 64-subject limit.')
    if mark is None:
        mark = round((highlight - origin) * FPS)
    return frames, max(0, min(mark, frames[-1][0]))


def select_highlight(index, *, serial=None, manual=False):
    """Count only decodable clips. Never retry after creating an edit."""
    if index is None and serial is None:
        index = 0
    if index is not None and index < 0:
        raise ValueError('Choose a highlight starting at 0.')
    count = 0
    for film in library(manual=manual):
        selected = count == index if index is not None else film.get_editor_property('Serial') == serial
        try:
            data = unpack(film, warn_overflow=selected)
        except ValueError as error:
            u.log_warning(f"Skipping highlight {film.get_editor_property('Serial')}: {error}")
            continue
        if selected:
            if serial is not None and film.get_editor_property('Serial') != serial:
                raise ValueError('The selected recording does not match the copied cuts. Omit the index to find the original.')
            return film, data
        count += 1
    if serial is not None and index is None:
        raise ValueError(f'Recording {serial} is no longer available in the six raw slots. The existing edit is unchanged.')
    label = 'manual takes' if manual else 'highlights'
    raise ValueError(f'{count} usable {label}. Select an existing clip, newest first, starting at 0.')


def encode_source(serial, kind, decoded):
    """Store only the occupied samples, not the unused slots of the recorder's ring buffer."""
    frames, mark = decoded
    rows = []
    for at, score, subjects in frames:
        cast = {key: [pos.x, pos.y, pos.z, rot.roll, rot.pitch, rot.yaw, state.x, state.y, state.z]
                for key, (pos, rot, state) in subjects.items()}
        rows.append([at, [score.x, score.y, score.z], cast])
    raw = json.dumps([serial, kind, mark, rows], allow_nan=False, separators=(',', ':')).encode('utf8')
    if len(raw) > SOURCE_LIMIT:
        raise ValueError('Highlight exceeds the supported recording size.')
    return base64.b64encode(zlib.compress(raw)).decode('ascii')


def decode_source(payload):
    """Validate editor metadata before allocating tracks or creating any assets."""
    def numbers(values, size):
        return (isinstance(values, list) and len(values) == size
                and all(type(n) in (float, int) and math.isfinite(n) for n in values))

    try:
        if not isinstance(payload, str) or len(payload) > SOURCE_LIMIT * 2:
            raise ValueError('size')
        decoder = zlib.decompressobj()
        raw = decoder.decompress(base64.b64decode(payload, validate=True), SOURCE_LIMIT + 1)
        if not decoder.eof or decoder.unused_data or len(raw) > SOURCE_LIMIT:
            raise ValueError('incomplete or oversized data')
        serial, kind, mark, rows = json.loads(raw)
        if (any(type(n) is not int for n in (serial, kind, mark))
                or not isinstance(rows, list) or not 2 <= len(rows) <= 96):
            raise ValueError('header')
        frames = []
        for at, score, cast in rows:
            if (type(at) is not int or not 0 <= at < 2**31 - FPS
                    or (at <= frames[-1][0] if frames else at != 0)
                    or not numbers(score, 3) or not 0 < score[2] < 180
                    or not isinstance(cast, dict) or not {'view', 'player'} <= cast.keys() or len(cast) > 64):
                raise ValueError('frame')
            subjects = {}
            for key, values in cast.items():
                if not numbers(values, 9):
                    raise ValueError('subject')
                x, y, z, roll, pitch, yaw, a, b, c = values
                # The Unreal Python constructor rounds angles; assign the double properties directly.
                rotation = u.Rotator()
                rotation.roll, rotation.pitch, rotation.yaw = roll, pitch, yaw
                subjects[key] = (V(x, y, z), rotation, V(a, b, c))
            frames.append((at, V(*score), subjects))
        if not 0 <= mark <= frames[-1][0]:
            raise ValueError('event marker')
        return serial, kind, (frames, mark)
    except (ValueError, TypeError, OverflowError, RecursionError, zlib.error) as error:
        raise ValueError('Invalid embedded TreeWorld recording. The source sequence is unchanged.') from error


def source_for_edit(index, source, *, manual=False):
    if source is not None and not isinstance(source, CutPlan):
        raise ValueError('Use open_cuts() to obtain a source recording.')
    if source is not None and source.recording:
        if index is not None:
            raise ValueError('Omit the raw index when using a sequence with an embedded recording.')
        return decode_source(source.recording)
    serial = source.serial if source is not None else None
    if source is not None and serial is None and index is None:
        raise ValueError('The source sequence has no recording number. Specify its raw clip index.')
    film, decoded = select_highlight(index, serial=serial, manual=source.manual if source else manual)
    return film.get_editor_property('Serial'), film.get_editor_property('HighlightKind'), decoded


def ride(subjects):
    for key, (_, _, state) in subjects.items():
        if key.startswith('car:') and 1 <= int(state.z) % 10 <= 4:
            return key, int(state.z) % 10
    return None, 0


def camera_clearance(world, origin, desired, ignore):
    hit = u.SystemLibrary.sphere_trace_single_for_objects(
        world, origin, desired, CAMERA_RADIUS, [u.ObjectTypeQuery.ECC_WORLD_STATIC, u.ObjectTypeQuery.ECC_WORLD_DYNAMIC],
        False, ignore, u.DrawDebugTrace.NONE)
    return hit.to_tuple()[4] if hit else desired


def recorded_fleet(placed, frames):
    """The recorder samples all transports before the population-limited cast."""
    if not placed or not any(k.startswith('car:') for _, _, subjects in frames for k in subjects):
        return {}
    cls = u.EditorAssetLibrary.load_blueprint_class(TRANSPORT)
    return {'car:' + name: actor for name, actor in placed.items() if actor.get_class() == cls}


def box_entry(start, finish, minimum, maximum):
    """First fraction along a local-space segment touching the camera-padded box."""
    enter, leave = 0., 1.
    for a, b, lo, hi in zip(start.to_tuple(), finish.to_tuple(), minimum.to_tuple(), maximum.to_tuple()):
        lo -= CAMERA_RADIUS
        hi += CAMERA_RADIUS
        if max(a, b) < lo or min(a, b) > hi:
            return 1.
        if a != b:
            t0, t1 = (lo - a) / (b - a), (hi - a) / (b - a)
            enter, leave = max(enter, min(t0, t1)), min(leave, max(t0, t1))
            if enter > leave:
                return 1.
    return enter


def traffic_sweep(world, fleet, subjects, placed=None, previous=None):
    # The editor has parked originals. The edit has cars at their recorded poses.
    ignore = list(fleet.values())
    own, _ = ride(subjects)
    obstacles = []
    for key, actor in fleet.items():
        if key == own or key not in subjects:
            continue
        pos, rot, state = subjects[key]
        model = 'Saloon' if state.x >= 10 else 'Panel'
        mesh = actor.get_editor_property(model + 'Body').static_mesh
        transform = u.Transform(location=pos - V(0, 0, 100), rotation=rot)
        bounds = mesh.get_bounding_box()
        obstacles.append((transform, bounds.min, bounds.max))

    # The editor still has the solid wall. Between samples, only allow an
    # opening that already existed on the outgoing key and remains open.
    for key, (pos, rot, state) in subjects.items():
        if not placed or not key.startswith('wall:') or not state.y:
            continue
        if previous is not None and (key not in previous or not previous[key][2].y):
            continue
        wall = placed[key[5:]]
        ignore.append(wall)
        transform = u.Transform(location=pos, rotation=rot)
        for name in ('LeftPier', 'RightPier'):
            pier = wall.get_editor_property(name)
            center = pier.get_relative_transform().translation
            extent = pier.get_unscaled_box_extent()
            obstacles.append((transform, center - extent, center + extent))

    def sweep(origin, desired):
        end = camera_clearance(world, origin, desired, ignore)
        for transform, minimum, maximum in obstacles:
            local = transform.inverse_transform_location
            fraction = box_entry(local(origin), local(end), minimum, maximum)
            if fraction < 1.:
                end = origin + (end - origin) * fraction
        return end
    return sweep


def clear_angle(sweep, origin, offset, lateral, above, side, minimum):
    """Stay on the previous side if possible. In tight spaces use the longest clear arm."""
    best = None
    for direction in (side, -side, 0):
        arm = offset + lateral * direction if direction else above
        view = sweep(origin, origin + arm)
        gap = (view - origin).length()
        if not best or gap > best[0]:
            best = gap, view, direction, arm.length()
        if gap >= minimum:
            break
    return best


def vehicle_angle(sweep, car, street, side):
    """Keep the chassis in frame when the player changes seats or looks sideways."""
    pos, rot, data = car
    forward = u.MathLibrary.get_forward_vector(u.Rotator(yaw=rot.yaw))
    right = V(-forward.y, forward.x, 0)
    compact = data.x >= 10
    origin = pos + V(0, 0, 22 if compact else 45)
    back, across, rise = (530, -895, 180) if street else (650, 150, 155)
    if not compact:
        back += 90
        rise += 35
    gap, eye, direction, reach = clear_angle(
        sweep, origin, V(0, 0, rise) - forward * back, right * across, V(0, 0, 840),
        side, 570 if street else 460)
    target = origin + forward * (55 if street else 135)
    facing = u.MathLibrary.find_look_at_rotation(eye, target)
    fov = (49 if street else 64) + min(22., max(0., (reach - gap) * .05))
    return eye, facing, fov, direction


def foot_angle(sweep, eye, forward, look, street, side):
    """Keep the current side while it has room, then try the other side and above."""
    right = V(-forward.y, forward.x, 0)
    back, across, rise, aim, fov = (510, -780, 290, 220, 49) if street else (255, 108, 39, 530, 64)
    gap, view, direction, reach = clear_angle(
        sweep, eye, V(0, 0, rise) - forward * back, right * across,
        V(0, 0, 590 if street else 240) - forward * 50, side, 410 if street else 165)
    target = eye + look * (aim if direction else 70)
    facing = u.MathLibrary.find_look_at_rotation(view, target)
    return view, facing, fov + min(22., (1 - min(1., gap / reach)) * 35), direction


def redeployed(before, after):
    """Death to alive is a cut even when the new spawn is only a few metres away."""
    if 'player' not in before or 'player' not in after:
        return False
    return bool(int(before['player'][2].z) & 1) and not (int(after['player'][2].z) & 1)


def street_tripod(sweeps, frames, street, start, stop):
    """Pan from one clear street corner instead of orbiting with every head turn."""
    if stop - start < 4 or frames[stop - 1][0] - frames[start][0] < FPS:
        return
    centers = [subjects['player'][0] for _, _, subjects in frames[start:stop]]
    # Prefer a moderate working distance over a wide shot in which the cast disappears.
    # Test a bounded number of existing camera positions, not every pair of frames.
    candidates = []
    for fraction in (.5, .25, .75, 0., 1.):
        eye = street[start + round((len(centers) - 1) * fraction)][1]
        if any((eye - other).length() < 40 for _, other in candidates):
            continue
        distances = [(p - eye).length() for p in centers]
        if min(distances) < 650 or max(distances) > 1950:
            continue
        error = max(abs(d - 1050) for d in distances)
        candidates.append((error, eye))
    for _, eye in sorted(candidates, key=lambda item: item[0]):
        if any((sweeps[start + i](center, eye) - eye).length() > 1 for i, center in enumerate(centers)):
            continue
        # Smooth small capsule changes and leave a little space in the direction
        # of travel. Neither the lens nor the tripod depends on the recorded yaw.
        for i, center in enumerate(centers):
            before = centers[max(0, i - 1)]
            after = centers[min(i + 1, len(centers) - 1)]
            focus = center * .5 + before * .25 + after * .25
            lead = centers[min(i + 3, len(centers) - 1)] - center
            focus += lead * min(.5, 75 / max(1., lead.length()))
            facing = u.MathLibrary.find_look_at_rotation(eye, focus)
            street[start + i] = (frames[start + i][0], eye, facing, 46.)
        break


def district_view(frames, sweeps, street, plan=None):
    """Elevated establishing shot. A blocked stretch keeps its original Street shot."""
    result = list(street)
    runs = []
    targets = []
    start = 0
    previous = None
    # Cover both interpolation keys around an edit between recorded samples.
    times = [row[0] for row in frames]
    active = set()
    if plan:
        for first, last, name in plan.sections:
            if name == CAMERAS['District']:
                active.update(range(bisect_right(times, first)-1, bisect_right(times, last-1)+1))
    for i, (at, _, subjects) in enumerate(frames):
        vehicle, _ = ride(subjects)
        focus = subjects[vehicle][0] + V(0, 0, 38) if vehicle else subjects['player'][0]
        # Fit each visible shot separately; a corner passed while onboard
        # shouldn't rule out a clear vantage for either exterior shot.
        cut = (i in active) != (i-1 in active)
        if i and (cut or vehicle != previous or redeployed(frames[i-1][2], subjects)
                  or (focus - targets[-1]).length() > 1000):
            runs.append((start, i))
            start = i
        previous = vehicle
        targets.append(focus)
    runs.append((start, len(frames)))
    for start, stop in runs:
        center = targets[(start + stop) // 2]
        travel = targets[stop - 1] - targets[start]
        # Favor a broadside composition on long drives. The street grid, not the
        # player's head, sets the available vantage points.
        candidates = []
        for height, radius in ((1220, 2550), (1870, 1680), (760, 1760)):
            for degrees in range(0, 360, 45):
                yaw = math.radians(degrees)
                offset = V(math.cos(yaw)*radius, math.sin(yaw)*radius, height)
                eye = center + offset
                distances = [(eye - p).length() for p in targets[start:stop]]
                if min(distances) < 1550 or max(distances) > 4900:
                    continue
                along = abs(travel.x * offset.x + travel.y * offset.y) / radius
                cost = max(abs(d - 2820) for d in distances) + along * .5
                candidates.append((cost, eye))
        for _, eye in sorted(candidates, key=lambda item: item[0]):
            if any((sweeps[i](targets[i], eye) - eye).length() > 1 for i in range(start, stop)):
                continue
            for i in range(start, stop):
                focus = targets[i] * .5 + (targets[max(start, i-1)] + targets[min(stop-1, i+1)]) * .25
                result[i] = (frames[i][0], eye, u.MathLibrary.find_look_at_rotation(eye, focus), 51.)
            break
    return result


def angles(world, frames, placed=None, *, district=False, plan=None):
    """Design continuous alternate takes; only trace long shots when requested."""
    takes = {'01  Onboard': [], '02  Shoulder': [], '03  Street': []}
    previous_car = None
    foot_start = 0
    sides = {}
    fleet = recorded_fleet(placed, frames)
    sweeps = [traffic_sweep(world, fleet, subjects, placed) for _, _, subjects in frames]
    for i, (at, score, subjects) in enumerate(frames):
        eye, rot, _ = subjects['view']
        takes['01  Onboard'].append((at, eye, rot, score.z))
        vehicle, _ = ride(subjects)
        if vehicle != previous_car or (i and (redeployed(frames[i-1][2], subjects) or
                                             (eye - frames[i-1][2]['view'][0]).length() > 1000)):
            if not previous_car:
                street_tripod(sweeps, frames, takes['03  Street'], foot_start, i)
            foot_start = i
            sides.clear()
            previous_car = vehicle
        street_takes = ('02  Shoulder', '03  Street')
        if not vehicle:
            forward = u.MathLibrary.get_forward_vector(u.Rotator(yaw=rot.yaw))
            look = u.MathLibrary.get_forward_vector(rot)
        for name in street_takes:
            street = name == '03  Street'
            side = sides.get(name, 1)
            if vehicle:
                view, facing, fov, side = vehicle_angle(sweeps[i], subjects[vehicle], street, side)
            else:
                view, facing, fov, side = foot_angle(sweeps[i], eye, forward, look, street, side)
            if side:
                sides[name] = side
            takes[name].append((at, view, facing, fov))
    if not previous_car:
        street_tripod(sweeps, frames, takes['03  Street'], foot_start, len(frames))
    if district:
        takes[CAMERAS['District']] = district_view(frames, sweeps, takes['03  Street'], plan)
    return takes


def spawn(sequence, actor_class, title):
    # The newer editor subsystem requires a focused Sequencer tab; the sequence
    # extension works offline and does not change the user's selection or viewport.
    binding = SEQUENCES.add_spawnable_from_class(sequence, actor_class)
    binding.set_display_name(title)
    template = binding.get_object_template()
    if not template:
        raise RuntimeError('No spawnable template for ' + title)
    return binding, template


def motion(binding, samples, end, scale=1., cuts=()):
    track = binding.add_track(u.MovieScene3DTransformTrack)
    section = track.add_section()
    section.set_range(samples[0][0], end)
    channels = section.get_all_channels()
    previous = None
    for index, (at, pos, rot, *_) in enumerate(samples):
        values = [pos.x, pos.y, pos.z, rot.roll, rot.pitch, rot.yaw]
        if previous is not None:
            for axis in range(3, 6):
                values[axis] += 360 * round((previous[axis] - values[axis]) / 360)
        interpolation = u.MovieSceneKeyInterpolation.LINEAR
        if at in cuts or (index + 1 < len(samples) and (samples[index + 1][1] - pos).length() > 1000):
            interpolation = u.MovieSceneKeyInterpolation.CONSTANT
        for channel, value in zip(channels, values):
            channel.add_key(u.FrameNumber(at), value, interpolation=interpolation)
        previous = values
    for channel in channels[6:9]:
        channel.set_default(scale)
    return section


def bind_components(sequence, requests):
    """Resolve real components together while their spawnables exist at frame zero."""
    children = []
    world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
    settings = u.MovieSceneSequencePlaybackSettings()
    settings.set_editor_properties(dict(disable_camera_cuts=True,
        finish_completion_state_override=u.MovieSceneCompletionModeOverride.FORCE_RESTORE_STATE))
    player, holder = u.LevelSequencePlayer.create_level_sequence_player(world, sequence, settings)
    try:
        player.play()
        player.pause()
        step = u.MovieSceneSequencePlaybackParams()
        step.set_editor_properties(dict(position_type=u.MovieScenePositionType.FRAME,
            frame=u.FrameTime(u.FrameNumber(0)), update_method=u.UpdatePositionMethod.JUMP))
        player.set_playback_position(step)
        for binding, field, label in requests:
            actor, = player.get_bound_objects(sequence.get_binding_id(binding))
            child = sequence.add_possessable(actor.get_editor_property(field))
            if child.get_parent().get_id() != binding.get_id():
                raise RuntimeError('Incorrect parent for ' + label)
            child.set_display_name(label)
            children.append(child)
    finally:
        player.stop()
        player.restore_state()
        holder.destroy_actor()
    return children


def lens_track(sequence, binding, samples, end, label='Onboard', cuts=()):
    child, = bind_components(sequence, [(binding, 'camera_component', label + ' lens')])
    track = child.add_track(u.MovieSceneFloatTrack)
    track.set_property_name_and_path('FieldOfView', 'FieldOfView')
    section = track.add_section()
    section.set_range(0, end)
    channel = section.get_all_channels()[0]
    for at, _, _, fov in samples:
        mode = u.MovieSceneKeyInterpolation.CONSTANT if at in cuts else u.MovieSceneKeyInterpolation.LINEAR
        channel.add_key(u.FrameNumber(at), fov, interpolation=mode)


def camera(sequence, name, samples, end, cuts=()):
    binding, template = spawn(sequence, u.CameraActor, name)
    lens = template.get_editor_property('camera_component')
    lens.set_field_of_view(samples[0][3])
    lens.set_editor_property('constrain_aspect_ratio', False)
    motion(binding, samples, end, cuts=cuts)
    if any(abs(sample[3] - samples[0][3]) > .01 for sample in samples):
        lens_track(sequence, binding, samples, end, name.split('  ')[-1], cuts)
    return binding


def asset(path):
    obj = u.EditorAssetLibrary.load_asset(path)
    if not obj:
        raise ValueError('Missing replay asset: ' + path)
    return obj


def lifetime(binding, start, stop, end, hide=None):
    """Explicit false keys prevent pre-roll and a one-frame overlap at swaps."""
    track, = binding.find_tracks_by_type(u.MovieSceneSpawnTrack)
    section, = track.get_sections()
    section.set_range(0, end)
    channel, = section.get_all_channels()
    times = {0, start, stop}
    windows = hide.onboard if isinstance(hide, CutPlan) else ([hide] if hide and hide[0] < hide[1] else [])
    for window in windows:
        times.update(window)
    for at in sorted(times):
        visible = start <= at < stop and not any(a <= at < b for a, b in windows)
        channel.add_key(u.FrameNumber(at), visible)


def hide_original(sequence, actor, end):
    binding = sequence.add_possessable(actor)
    binding.set_display_name('Original / ' + actor.get_actor_label(False))
    track = binding.add_track(u.MovieSceneVisibilityTrack)
    track.set_property_name_and_path('bHidden', 'bHidden')
    section = track.add_section()
    section.set_range(0, end)
    section.set_completion_mode(u.MovieSceneCompletionMode.RESTORE_STATE)
    channel, = section.get_all_channels()
    channel.set_default(False)
    channel.add_key(u.FrameNumber(0), False)


def intervals(samples, stop, state):
    """Coalesce identical states into half-open intervals."""
    offset = 0
    for key, group in groupby(samples, key=state):
        chunk = list(group)
        offset += len(chunk)
        until = samples[offset][0] if offset < len(samples) else stop
        yield key, chunk, until


def mesh_actor(sequence, label, mesh):
    binding, actor = spawn(sequence, u.StaticMeshActor, label)
    component = actor.get_editor_property('static_mesh_component')
    component.set_mobility(u.ComponentMobility.MOVABLE)
    component.set_static_mesh(mesh)
    # Spawnable reconstruction reapplies the profile, including its collision mode.
    component.set_collision_profile_name('NoCollision')
    return binding, component


def scene_mesh(sequence, label, mesh, samples, stop, end):
    binding, component = mesh_actor(sequence, label, mesh)
    lifetime(binding, samples[0][0], stop, end)
    motion(binding, samples, stop)
    return component


def masonry(sequence, label, samples, end):
    for (broken, stress), chunk, stop in intervals(samples, end, lambda s: (bool(s[3].y), s[3].x)):
        shape = 'Open' if broken else 'Spall' if stress >= 50 else 'Solid'
        mesh = asset(DAMAGE + 'Masonry/SM_TW_Yard' + shape)
        component = scene_mesh(sequence, label + ' / ' + shape, mesh, chunk[:1], stop, end)
        component.set_default_custom_primitive_data_float(0, min(.97, stress / 62.))


def transport(sequence, label, original, samples, end):
    model = 'Saloon' if samples[0][3].x >= 10 else 'Panel'
    path = [(at, pos - V(0, 0, 100), rot, meta) for at, pos, rot, meta in samples]
    for part in ('Body', 'Glass'):
        def state(sample):
            data = sample[3]
            return int(data.x) % 10, int(data.y) if part == 'Glass' else 0
        for (stage, panes), chunk, stop in intervals(path, end, state):
            if stage:
                mesh = asset(f'{DAMAGE}SM_TW_{model}{part}{stage}')
            else:
                mesh = original.get_editor_property(model + part).static_mesh
            if stop < end:
                chunk.append(next(sample for sample in path if sample[0] == stop))
            component = scene_mesh(sequence, f'{label} / {part} {stage}', mesh, chunk, stop, end)
            if panes:
                for slot, material in [('veh_window', 'Windows'), ('veh_windshield', 'Screen')]:
                    index = component.get_material_index(slot)
                    if index < 0:
                        raise ValueError(f'No {slot} on {mesh.get_name()}')
                    component.set_material(index, asset(DAMAGE + 'M_TW_' + model + material))
                for i in range(10):
                    component.set_default_custom_primitive_data_float(i, (panes // 3**i % 3) * .5)


def seat(pos, subjects):
    """Mounted pawn locations are seat anchors in the recorded car's local space."""
    cars = [value for name, value in subjects.items() if name.startswith('car:') and value[2].z >= 10]
    if not cars:
        return None
    center, rotation, data = min(cars, key=lambda car: (pos - car[0]).length())
    if (center - pos).length() > 200:
        return None
    transform = u.Transform(location=center, rotation=rotation)
    local = transform.inverse_transform_location(pos)
    rear = local.x < (-46 if data.x >= 10 else 5)
    n = 1 + int(local.y > 0) + 2 * int(rear)
    pose = ('drive saloon' if data.x >= 10 else 'drive van') if n == 1 else f'seat {n}'
    shift = 9 if pose == 'drive van' else 21
    return transform.transform_location(local + V(shift, 0, -121)), rotation, pose


def gait(flags, delta, speed, yaw, previous):
    """Match horizontal motion in actor space. Capsule height changes aren't footsteps."""
    if flags & 2:
        if speed <= 12:
            return 'duck'
        if flags & 4:
            return 'crawl'
        prefix = 'low'
    else:
        if speed <= 10:
            return 'idle'
        prefix = 'jog'
    angle = (math.degrees(math.atan2(delta.y, delta.x)) - yaw) % 360
    names = [prefix + suffix for suffix in ('', ' right', ' back', ' left')]
    # Hold the last direction around diagonals instead of cutting on every noisy sample.
    if previous in names:
        error = (angle - 90 * names.index(previous) + 180) % 360 - 180
        if abs(error) <= 54:
            return previous
    return names[int((angle + 45) // 90) % 4]


def animation(track, sequence, kind, start, stop, previous, speed_cm=0.):
    clip = asset(ANIMS[kind])
    rate = sequence.get_tick_resolution()
    ticks = rate.numerator / rate.denominator

    def section(a, b, speed, offset):
        part = track.add_section()
        params = part.get_editor_property('params')
        warp = u.MovieSceneTimeWarpVariant()
        warp.set_fixed_play_rate(speed)
        params.set_editor_properties(dict(animation=clip, play_rate=warp, skip_anim_notifiers=True,
                                          start_frame_offset=u.FrameNumber(round(offset * ticks))))
        part.set_editor_property('params', params)
        part.set_range(a, b)

    if kind == 'down':
        section(start, stop, .0001, 0.)
    elif kind == 'fall':
        # Hold the final pose rather than repeating the transition on a loop.
        duration = clip.get_play_length()
        offset = 1.36 if previous == 'duck' or (previous or '').startswith('low') else .5
        speed = 1.9
        finish = min(stop, start + max(1, math.floor((duration - offset) * FPS / speed)))
        section(start, finish, speed, offset)
        if finish < stop:
            section(finish, stop, .0001, duration - .035)
    elif kind.startswith('low'):
        # Each in-place low stride was baked from 250 cm of root travel.
        section(start, stop, max(.1, min(2.5, speed_cm * clip.get_play_length() / 250)), 0.)
    else:
        section(start, stop, 1., 0.)


def performer(sequence, label, team, samples, stop, end, hide):
    binding, actor = spawn(sequence, u.SkeletalMeshActor, label)
    body = actor.get_editor_property('skeletal_mesh_component')
    body.set_collision_profile_name('NoCollision')
    body.set_skeletal_mesh_asset(asset(KIT + 'SK_FieldOperator'))
    body.set_material(0, asset(KIT + 'M_OperatorGloves'))
    body.set_material(1, asset(KIT + 'MI_Field_' + team))
    lifetime(binding, samples[0][0], stop, end, hide)
    seated = samples[0][3].startswith(('drive', 'seat'))
    motion(binding, samples, stop, .87 if seated else 1.)
    track = binding.add_track(u.MovieSceneSkeletalAnimationTrack)
    previous = None
    for pose, chunk, until in intervals(samples, stop, lambda sample: sample[3]):
        speed = 0.
        if pose.startswith('low'):
            # Integrate the distance, not frame count: capture timestamps have variable spacing.
            speed = sum(s[4] * s[5] for s in chunk) / sum(s[5] for s in chunk)
        animation(track, sequence, pose, chunk[0][0], until, previous, speed)
        previous = pose


def cast_tracks(sequence, frames, key, end, onboard):
    samples = []
    team = None
    previous = None
    for i, (at, _, subjects) in enumerate(frames):
        current = subjects.get(key)
        if current:
            pos, rot, state = current
            flags = int(state.z)
            riding = bool(flags & 8)
            anchor = seat(pos, subjects) if riding else None
            if riding and not anchor:
                current = None
        if samples and (not current or riding != previous[2] or
                        (key == 'player' and redeployed(frames[i-1][2], subjects)) or
                        (pos - previous[1]).length() > 1000 or
                        (riding and anchor[2] != samples[-1][3])):
            performer(sequence, label, team, samples, at, end, onboard if key == 'player' else None)
            samples = []
        if not current:
            continue
        if not samples:
            team = 'Player' if key == 'player' else TEAMS.get(int(state.x), 'Rogue')
            label = f'{team} / {key.rsplit("_", 1)[-1]} / {at}'
        speed, elapsed = 0., 1
        if riding:
            origin, rot, pose = anchor
        else:
            delta = V()
            if samples:
                delta, elapsed = pos - previous[1], at - previous[0]
            elif i + 1 < len(frames) and key in frames[i + 1][2]:
                future, _, status = frames[i + 1][2][key]
                if not (flags & 1 or int(status.z) & 8) and (future - pos).length() <= 1000:
                    delta, elapsed = future - pos, frames[i + 1][0] - at
            speed = math.hypot(delta.x, delta.y) * FPS / elapsed
            origin = pos - V(0, 0, 40 if flags & 2 else 88)
            if flags & 1:
                # A ragdoll can release its capsule. Keep the last grounded pose
                # and avoid standing up to play a fall when already prone.
                if samples:
                    origin = samples[-1][1]
                pose = 'down' if not samples or samples[-1][3] in ('crawl', 'down') else 'fall'
            else:
                pose = gait(flags, delta, speed, rot.yaw, samples[-1][3] if samples else None)
        samples.append((at, origin, u.Rotator(yaw=rot.yaw - 90), pose, speed, elapsed))
        previous = (at, pos, riding)
    if samples:
        performer(sequence, label, team, samples, end, end, onboard if key == 'player' else None)


def placed_actors(world, frames):
    placed = {}
    for path in (TRANSPORT, DAMAGE + 'Masonry/BP_TW_YardWall'):
        cls = u.EditorAssetLibrary.load_blueprint_class(path)
        for actor in u.GameplayStatics.get_all_actors_of_class(world, cls):
            placed[actor.get_name()] = actor
    required = {k.split(':', 1)[1] for _, _, subjects in frames for k in subjects
                if k.startswith(('car:', 'wall:'))}
    if required - placed.keys():
        raise ValueError('Load these Small City actors before importing: ' + ', '.join(sorted(required - placed.keys())))
    return placed


def reconstruct(placed, sequence, frames, onboard):
    end = sequence.get_playback_end()
    # Older matches predate some bays. Hide those parked cars for this edit only.
    for actor in recorded_fleet(placed, frames).values():
        hide_original(sequence, actor, end)
    for key in sorted({k for _, _, subjects in frames for k in subjects}):
        if key == 'player' or key.startswith('cast:'):
            cast_tracks(sequence, frames, key, end, onboard)
        elif key.startswith(('car:', 'wall:')):
            samples = [(at, *subjects[key]) for at, _, subjects in frames if key in subjects]
            actor = placed[key.split(':', 1)[1]]
            label = actor.get_actor_label(False)
            if key.startswith('wall:'):
                if not any(meta.x or meta.y for _, _, _, meta in samples):
                    continue
                hide_original(sequence, actor, end)
                masonry(sequence, label, samples, end)
            else:
                transport(sequence, label, actor, samples, end)


def broken_panes(prior, current):
    # The recorder packs each pane into one base-three digit.
    before, after = int(prior.y), int(current.y)
    for pane in range(6 if current.x >= 10 else 10):
        if after % 3 == 2 and before % 3 != 2:
            yield pane
        before //= 3
        after //= 3


def bumper_motion(at, stop, transform, model):
    """Bake the two gameplay bounces once. The loose panel stays in world space."""
    anchor, drop = ((183, 0, -54), 20) if model == 'Panel' else ((190, 0, -64), 16)
    samples = []
    for frame in range(at, min(stop, at + math.ceil(FPS / 1.9) + 1)):
        t = min(1., (frame - at) * 1.9 / FPS)
        travel = t * (2 - t)
        swing = math.sin(math.pi * t)
        bounce = abs(math.sin(math.tau * t))
        offset = V(*anchor) + V(18 * travel, -47 * travel, 10 * bounce - drop * travel)
        tilt = u.Rotator(roll=-7 * swing, pitch=21 * swing, yaw=12 * travel)
        samples.append((frame, transform.transform_location(offset), transform.transform_rotation(tilt), None))
    return samples


def debris_tracks(sequence, frames):
    """Use one mesh per burst and drive its shader clock from the timeline."""
    end = sequence.get_playback_end()
    bursts = []
    for index in range(1, len(frames)):
        at, _, subjects = frames[index]
        old = frames[index - 1][2]
        for key in sorted(subjects.keys() & old.keys()):
            if not key.startswith(('car:', 'wall:')):
                continue
            pos, rot, state = subjects[key]
            prior = old[key][2]
            label = f'FX / {at} / {key.split(":")[1]}'
            if key.startswith('wall:'):
                if state.y and not prior.y:
                    bursts.append((label + ' / Masonry', at, pos, rot, 'Brickfall'))
                continue
            model = 'Saloon' if state.x >= 10 else 'Panel'
            transform = u.Transform(location=pos, rotation=rot)
            if int(state.x) % 10 == 2 and int(prior.x) % 10 < 2:
                stop = min(end, at + 4 * FPS)
                for later, _, cast in frames[index + 1:]:
                    if key not in cast or int(cast[key][2].x) % 10 != 2:
                        stop = min(stop, later)
                        break
                mesh = asset(DAMAGE + f'SM_TW_{model}Bumper2')
                scene_mesh(sequence, label + ' / Bumper', mesh, bumper_motion(at, stop, transform, model), stop, end)
            for pane in broken_panes(prior, state):
                center = V(*PANES[model][pane])
                normal = u.MathLibrary.make_rot_from_z(transform.transform_direction(center))
                bursts.append((label + f' / Pane {pane}', at, transform.transform_location(center), normal, 'GlassBurst'))
    if not bursts:
        return
    requests = []
    timings = []
    for label, start, pos, rot, effect in bursts:
        if effect == 'Brickfall':
            mesh, duration, bounds = 'Masonry/SM_TW_YardFall', 1.12, 3.5
        else:
            mesh, duration, bounds = 'SM_TW_GlassBurst', .67, 6.
        stop = min(end, start + math.ceil(duration * FPS))
        binding, component = mesh_actor(sequence, label, asset(DAMAGE + mesh))
        component.set_material(0, asset(EDIT_FX + 'M_TW_' + effect + '_Edit'))
        component.set_editor_properties(dict(cast_shadow=False, bounds_scale=bounds))
        motion(binding, [(start, pos, rot, None)], stop)
        requests.append((binding, 'static_mesh_component', 'Debris clock'))
        timings.append((binding, start, stop))
    children = bind_components(sequence, requests)
    rate = sequence.get_tick_resolution()
    for child, (binding, start, stop) in zip(children, timings):
        lifetime(binding, start, stop, end)
        section = child.add_track(u.MovieSceneCustomPrimitiveDataTrack).add_section()
        for frame in (start, stop):
            tick = round(frame * rate.numerator / (rate.denominator * FPS))
            section.add_scalar_parameter_key('0', u.FrameNumber(tick), (frame - start) / FPS,
                                             u.MovieSceneKeyInterpolation.LINEAR)
        section.set_range(start, stop)


def impact_edges(key, prior, current):
    """Only newly broken parts make noise. The first sample is a baseline."""
    if key.startswith('wall:'):
        if current.y and not prior.y:
            yield 'Breach'
    elif key.startswith('car:'):
        stage = int(current.x) % 10
        if stage > int(prior.x) % 10:
            yield 'Crumple' if stage == 2 else 'Dent'
        for pane in broken_panes(prior, current):
            yield 'Window' if pane else 'Windshield'


class CutPlan:
    """One display-frame timeline for camera bindings, player visibility and sound."""

    def __init__(self, cuts, end):
        if not isinstance(cuts, (list, tuple)) or not cuts:
            raise ValueError('Provide a list of (start frame, angle) cuts starting at frame 0.')
        self.starts = []
        names = []
        for item in cuts:
            if not isinstance(item, (tuple, list)) or len(item) != 2:
                raise ValueError('Each cut needs a start frame and a camera angle.')
            at, angle = item
            if type(at) is not int or not 0 <= at < end:
                raise ValueError(f'Each cut needs a whole frame between 0 and {end - 1}.')
            if (not self.starts and at != 0) or (self.starts and at <= self.starts[-1]):
                raise ValueError(f'Cuts must start at 0 and increase in whole frames through {end - 1}.')
            if not isinstance(angle, str) or angle not in CAMERAS:
                raise ValueError('Choose Street, Onboard, Shoulder or District for each cut.')
            self.starts.append(at)
            names.append(CAMERAS[angle])
        self.sections = list(zip(self.starts, self.starts[1:] + [end], names))
        self.onboard = [(a, b) for a, b, name in self.sections if name == CAMERAS['Onboard']]
        self.holds = {}
        self.edges = sorted({frame for at in self.starts[1:] for frame in (at - 1, at)})
        self.end = end
        self.serial = None
        self.manual = False
        self.recording = None

    def camera_at(self, at):
        return self.sections[bisect_right(self.starts, at) - 1][2]


def mix_frames(frames, plan, index):
    """Key both sides of a cut, including cuts between the 12 Hz recording samples."""
    start = frames[index][0]
    yield start, 0.
    if not isinstance(plan, CutPlan):
        return
    final = index + 1 == len(frames)
    stop = plan.end if final else frames[index + 1][0]
    for at in plan.edges[bisect_right(plan.edges, start):]:
        if at >= stop:
            break
        yield at, 0. if final else (at - start) / (stop - start)


def listener(takes, onboard, index, at):
    if isinstance(onboard, CutPlan):
        name = onboard.camera_at(at)
        samples = takes[name]
        start, eye = samples[index][:2]
        if at == start or index + 1 == len(samples) or start in onboard.holds.get(name, ()):
            return eye
        stop, target = samples[index + 1][:2]
        return eye + (target - eye) * ((at - start) / (stop - start))
    first, last = onboard
    name = '03  Street' if at < first else '01  Onboard' if at < last else '02  Shoulder'
    return takes[name][index][1]


@contextmanager
def district_beds(world):
    """Read streamed-out sound sources without loading their entire city blocks."""
    def loaded():
        return {actor.get_actor_label(False): actor
                for actor in u.GameplayStatics.get_all_actors_of_class(world, u.AmbientSound)
                if actor.get_actor_label(False).startswith('TW_Sound_')}

    sources = loaded()
    if world.get_name() != 'Small_City_LVL' or world != u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world():
        yield sources
        return
    partition = u.WorldPartitionBlueprintLibrary
    missing = {str(d.label): d.guid for d in partition.get_actor_descs()
               if str(d.label).startswith('TW_Sound_') and str(d.label) not in sources}
    if not missing:
        yield sources
        return
    requested = list(missing.values())
    try:
        partition.load_actors(requested)
        sources = loaded()
        for label in sorted(missing.keys() - sources.keys()):
            u.log_warning('Could not load district ambience: ' + label)
        yield sources
    finally:
        partition.unload_actors(requested)


def district_tracks(world, sequence, frames, takes, onboard):
    """Reconstruct only audible district beds, using the placed actors' linear falloff."""
    with district_beds(world) as sources:
        write_district_tracks(sequence, frames, takes, onboard, sources)


def write_district_tracks(sequence, frames, takes, onboard, sources):
    for label, actor in sorted(sources.items()):
        audio = actor.audio_component
        wave = audio.get_editor_property('sound')
        attenuation = audio.get_editor_property('attenuation_settings')
        if not wave or not attenuation:
            u.log_warning('Skipped incomplete ambience: ' + label)
            continue
        source = audio.get_world_location()
        level = audio.get_editor_property('volume_multiplier')
        settings = attenuation.get_editor_property('attenuation')
        radius = settings.get_editor_property('attenuation_shape_extents').x
        fade = max(1., settings.get_editor_property('falloff_distance'))
        keys = []
        for i in range(len(frames)):
            for at, _ in mix_frames(frames, onboard, i):
                distance = (listener(takes, onboard, i, at) - source).length()
                keys.append((at, level * min(1., max(0., (radius + fade - distance) / fade))))
        if not any(value > .0001 for _, value in keys):
            continue
        track = sequence.add_track(u.MovieSceneAudioTrack)
        track.set_display_name('District / ' + label.removeprefix('TW_Sound_'))
        section = track.add_section()
        section.set_sound(wave)
        section.set_looping(True)
        section.set_play_until_finished(False)
        section.set_range(0, sequence.get_playback_end())
        volume = section.get_all_channels()[0]
        for at, value in keys:
            volume.add_key(u.FrameNumber(at), value, interpolation=u.MovieSceneKeyInterpolation.LINEAR)


def motor_levels(speed, compact):
    """Crossfade idle and drive, with two pitch drops as the transport accelerates."""
    ratio = min(1., abs(speed) / (1680 if compact else 1230))
    load = min(1., ratio * 3.5)
    rev = 1.18 * ratio - .26 * min(1., max(0., (ratio - .41) * 16))
    rev -= .24 * min(1., max(0., (ratio - .74) * 16))
    return {
        'Idle': (.22 - .19 * load, .97 + .28 * load),
        'Low': (load * (.21 + .10 * ratio), .82 + rev),
        'Road': (.17 * ratio, .78 + .42 * ratio),
    }


def motor_runs(frames, key):
    """A seat change isn't a restart. Ignore crew waiting to disembark in a parked van."""
    run = []
    for i, (at, _, subjects) in enumerate(frames):
        car = subjects.get(key)
        prev = frames[i-1][2].get(key) if i else None
        start = False
        speed = 0.
        if car and prev:
            delta = car[0] - prev[0]
            travel = math.hypot(delta.x, delta.y)
            speed = travel * FPS / (at - frames[i-1][0])
            if travel > 1000 or speed > 2500:
                speed = 0.
            start = int(prev[2].z) % 10 == 0 and bool(int(car[2].z) % 10)
        if car and int(car[2].z) >= 10 and (int(car[2].z) % 10 or speed > 12):
            run.append((i, at, car, speed, start))
        elif run:
            yield run, at
            run = []
    if run:
        yield run, None


def motor_tracks(sequence, frames, takes, onboard):
    """Derive editable volume and pitch curves from v1 recordings, including older saves."""
    end = sequence.get_playback_end()
    missing = set()
    for key in sorted({k for _, _, subjects in frames for k in subjects if k.startswith('car:')}):
        tracks = {}
        for run, stop in motor_runs(frames, key):
            first, begin, car, _, ignition = run[0]
            compact = car[2].x >= 10
            model = 'Saloon' if compact else 'Panel'
            curves = {'Idle': [], 'Low': [], 'Road': []}
            speed = run[1][3] if not first and len(run) > 1 else run[0][3]
            previous = begin
            for j, (i, at, (pos, _, _), measured, _) in enumerate(run):
                # A short envelope suppresses the 2/3-frame alternation of 12 Hz capture at 30 fps.
                speed += (min(measured, 1680) - speed) * (1 - math.exp(-(at - previous) / 4.5))
                previous = at
                for frame, alpha in mix_frames(frames, onboard, i):
                    source, rpm = pos, speed
                    if alpha and j + 1 < len(run):
                        next_car, next_speed = run[j + 1][2:4]
                        delta = next_car[0] - pos
                        if delta.length() <= 1000:
                            source = pos + delta * alpha
                        rpm += (min(next_speed, 1680) - speed) * (1 - math.exp(-(frame - at) / 4.5))
                    distance = (listener(takes, onboard, i, frame) - source).length()
                    gain = min(1., max(0., (6000 - distance) / 5650))
                    if ignition and frame == begin:
                        curves['Start'] = [(frame, .32 * gain, 1.)]
                    fade = min(1., (frame - begin) / 6) if ignition else 1.
                    for layer, (volume, pitch) in motor_levels(rpm, compact).items():
                        curves[layer].append((frame, volume * gain * fade, pitch))
            for layer, keys in curves.items():
                if not any(v > .0001 for _, v, _ in keys):
                    continue
                path = MOTOR + ('Road' if layer == 'Road' else model + layer)
                if not u.EditorAssetLibrary.does_asset_exist(path):
                    missing.add(path)
                    continue
                wave = asset(path)
                if layer not in tracks:
                    tracks[layer] = sequence.add_track(u.MovieSceneAudioTrack)
                    tracks[layer].set_display_name(f'Motor / {key[4:]} / {layer}')
                section = tracks[layer].add_section()
                section.set_sound(wave)
                loop = layer != 'Start'
                section.set_looping(loop)
                section.set_play_until_finished(False)
                until = stop or end
                if not loop:
                    until = min(until, begin + math.ceil(wave.get_editor_property('duration') * FPS))
                elif stop is not None:
                    keys = [(at, v * min(1., (stop - at) / 5), pitch) for at, v, pitch in keys]
                    keys.append((stop, 0., keys[-1][2]))
                section.set_range(begin, until)
                volume, pitch = section.get_all_channels()[:2]
                for at, v, p in keys:
                    volume.add_key(u.FrameNumber(at), v, interpolation=u.MovieSceneKeyInterpolation.LINEAR)
                    pitch.add_key(u.FrameNumber(at), p, interpolation=u.MovieSceneKeyInterpolation.LINEAR)
    if missing:
        u.log_warning('Skipped missing vehicle audio: ' + ', '.join(sorted(missing)))


def impact_mix(frames, takes, onboard):
    """Bake the initial camera cut into editable gains, not the editor listener."""
    for index in range(1, len(frames)):
        at, _, subjects = frames[index]
        old = frames[index - 1][2]
        eye = listener(takes, onboard, index, at)
        gains = {}
        for key in subjects.keys() & old.keys():
            pos, rotation, state = subjects[key]
            for name in impact_edges(key, old[key][2], state):
                source = pos
                if name in ('Dent', 'Crumple'):
                    source = pos + u.MathLibrary.get_forward_vector(rotation) * 188 - V(0, 0, 49)
                elif name == 'Breach':
                    source = pos + V(0, 0, 85)
                distance = (source - eye).length()
                if distance < 6000:
                    gain = FOLEY[name][1] * min(1., (6000 - distance) / 5650)
                    # Simultaneous identical waveforms would sum in phase.
                    gains[name] = max(gain, gains.get(name, 0.))
        for name, gain in sorted(gains.items()):
            yield at, name, gain


def impact_tracks(sequence, frames, takes, onboard):
    tracks = {}
    end = sequence.get_playback_end()
    for at, name, gain in impact_mix(frames, takes, onboard):
        if name not in tracks:
            track = sequence.add_track(u.MovieSceneAudioTrack)
            track.set_display_name('Impact / ' + name)
            tracks[name] = track
        track = tracks[name]
        wave = asset(FOLEY[name][0])
        stop = min(end, at + math.ceil(wave.get_editor_property('duration') * FPS))
        # Preserve tails when the same effect occurs again a few frames later.
        busy = {s.get_row_index() for s in track.get_sections() if s.get_end_frame() > at}
        section = track.add_section()
        section.set_row_index(next(i for i in range(len(busy) + 1) if i not in busy))
        section.set_sound(wave)
        section.set_looping(False)
        section.set_play_until_finished(False)
        section.set_range(at, stop)
        volume = section.get_all_channels()[0]
        volume.set_default(gain)


def district_markers(frames, centers):
    """Follow the recorded player, not the camera. Avoid flicker on district boundaries."""
    current = None
    for i, (at, _, subjects) in enumerate(frames):
        if not centers:
            return
        pos = subjects['player'][0]
        distances = {name: math.hypot(pos.x - p.x, pos.y - p.y) for name, p in centers.items()}
        nearest = min(distances, key=distances.get)
        if i and redeployed(frames[i-1][2], subjects):
            current = None
        if current and distances[current] <= 6000 and distances[current] <= distances[nearest] + 500:
            continue
        if distances[nearest] <= 5500:
            current = nearest
            yield at, current
        else:
            current = None


def district_centers(world):
    if not world or world.get_name() != 'Small_City_LVL':
        return {}
    cls = u.EditorAssetLibrary.load_blueprint_class('/Game/TreeWorld/City/BP_StreetSector')
    return {f"{a.get_editor_property('SectorID')} · {a.get_editor_property('LocalName').title()}":
            a.get_actor_location() for a in u.GameplayStatics.get_all_actors_of_class(world, cls)}


def load_districts(*names):
    """Load just the selected TreeWorld dressing for editing. Return a release callback."""
    world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
    if u.get_editor_subsystem(u.LevelEditorSubsystem).is_in_play_in_editor():
        raise RuntimeError('Stop Play before loading district props.')
    districts = {key.split(' · ')[1] for key in district_centers(world)}
    requested = {name.strip().title() for name in names}
    if len(districts) != 6 or not requested or not requested <= districts:
        raise ValueError('Open Small_City_LVL and choose one or more district names: ' + ', '.join(sorted(districts)))
    tools = u.get_editor_subsystem(u.EditorActorSubsystem)
    partition = u.WorldPartitionBlueprintLibrary
    present = {actor.get_package().get_name() for actor in tools.get_all_level_actors()}
    prefixes = tuple('TW_' + name + '_' for name in requested)
    beds = {'TW_Sound_' + name for name in requested}
    pending = []
    for desc in partition.get_actor_descs():
        label = str(desc.label)
        if str(desc.actor_package) in present:
            continue
        if (label.startswith(prefixes) or label in beds or
                (label.startswith('TW_Banner_') and label.split('_')[3] in requested)):
            pending.append(desc.guid)

    def release():
        if pending:
            if u.get_editor_subsystem(u.LevelEditorSubsystem).is_in_play_in_editor():
                raise RuntimeError('Stop Play before releasing district props.')
            partition.unload_actors(pending)
            pending.clear()

    if pending:
        partition.load_actors(pending)
    u.log(f"Loaded {len(pending)} district actors for {', '.join(sorted(requested))}.")
    return release


def location_index():
    """Find usable recordings by district without importing or overwriting any takes."""
    world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
    if u.get_editor_subsystem(u.LevelEditorSubsystem).is_in_play_in_editor():
        raise RuntimeError('Stop Play before indexing replays.')
    centers = district_centers(world)
    if len(centers) != 6:
        raise RuntimeError('Open Small_City_LVL with all six objectives loaded.')
    locations = {name: [] for name in sorted(centers)}
    for manual in (False, True):
        index = 0
        for film in library(manual=manual):
            try:
                frames, _ = unpack(film, warn_overflow=False)
            except ValueError as error:
                u.log_warning(f"Skipping recording {film.get_editor_property('Serial')}: {error}")
                continue
            for at, name in district_markers(frames, centers):
                locations[name].append((index, manual, at))
            index += 1
    for name, entries in locations.items():
        choices = [f"{'take' if manual else 'highlight'} {index} @ frame {at}" for index, manual, at in entries]
        u.log(f"{name}: {', '.join(choices) or 'no raw footage'}")
    return locations


def mark_events(sequence, frames, highlight, label, *, centers=None):
    """Use recorded edges so a damaged prop at clip start isn't a new impact."""
    marks = {highlight: [label]}
    for (_, old_score, old), (at, score, subjects) in zip(frames, frames[1:]):
        cues = []
        if redeployed(old, subjects):
            cues.append('Redeploy')
        if score.x > old_score.x and (at != highlight or label != 'Elimination'):
            cues.append('Elimination')
        if score.y > old_score.y and (at != highlight or label != 'Down'):
            cues.append('Down')
        for key in subjects.keys() & old.keys():
            current, prior = subjects[key][2], old[key][2]
            if key.startswith('car:'):
                if int(current.x) % 10 > int(prior.x) % 10:
                    cues.append('Impact')
                if current.y > prior.y:
                    cues.append('Glass')
                if int(current.z) % 10 != int(prior.z) % 10:
                    cues.append('Seat change')
            if key.startswith('wall:') and not prior.y:
                if current.y:
                    cues.append('Breach')
                elif prior.x < 50 <= current.x:
                    cues.append('Brick damage')
        if cues:
            marks.setdefault(at, []).extend(sorted(set(cues)))
    for at, name in district_markers(frames, centers):
        marks.setdefault(at, []).append(name)
    for at, cues in sorted(marks.items()):
        frame = u.FrameNumber(at)
        SEQUENCES.add_marked_frame_range_to_sequence(sequence, frame, frame, label=' / '.join(cues))


def make_edit(world, film, title, *, decoded=None, angle=None, cuts=None, kind=None):
    frames, mark = unpack(film) if decoded is None else decoded
    plan = edit_plan(frames, mark, angle, cuts)
    if kind is None:
        kind = film.get_editor_property('HighlightKind')
    if angle is not None:
        title += '_' + angle
    elif cuts is not None:
        title += '_Recut'
    placed = placed_actors(world, frames)
    wide = any(name == CAMERAS['District'] for _, _, name in plan.sections)
    takes = angles(world, frames, placed, district=wide, plan=plan)
    tools = u.AssetToolsHelpers.get_asset_tools()
    _, name = tools.create_unique_asset_name(DESTINATION + '/' + title, '')
    sequence = tools.create_asset(name, DESTINATION, u.LevelSequence, u.LevelSequenceFactoryNew())
    if not sequence:
        raise RuntimeError('Cannot create a new Level Sequence')
    populate(sequence, frames, mark, takes, world=world, placed=placed, plan=plan)
    debris_tracks(sequence, frames)
    reconstruct(placed, sequence, frames, plan)
    mark_events(sequence, frames, mark, EVENT_LABELS.get(kind, 'Highlight'), centers=district_centers(world))
    impact_tracks(sequence, frames, takes, plan)
    motor_tracks(sequence, frames, takes, plan)
    district_tracks(world, sequence, frames, takes, plan)
    return sequence


def camera_holds(frames, takes, *, world=None, placed=None):
    """Hold the outgoing key for hard camera changes instead of crossing the cabin."""
    holds = {name: set() for name in takes}
    previous = ride(frames[0][2])
    fleet = recorded_fleet(placed, frames)
    for i in range(1, len(frames)):
        current = ride(frames[i][2])
        before = frames[i-1][0]
        reset = redeployed(frames[i-1][2], frames[i][2])
        if previous != current or reset or (takes['01  Onboard'][i][1] - takes['01  Onboard'][i-1][1]).length() > 1000:
            holds['01  Onboard'].add(before)
        sweep = None
        for name in takes:
            if name == CAMERAS['Onboard']:
                continue
            start, finish = takes[name][i-1][1], takes[name][i][1]
            jump = (finish - start).length()
            limit = 165 if not current[0] and name == '02  Shoulder' else 275
            if reset or previous[0] != current[0] or jump > limit:
                holds[name].add(before)
            elif world is not None and jump > 1:
                # Both endpoint views can be clear while linear interpolation
                # between them clips through a corner or a passing car.
                if sweep is None:
                    sweep = traffic_sweep(world, fleet, frames[i][2], placed, frames[i-1][2])
                if (sweep(start, finish) - finish).length() > 1:
                    holds[name].add(before)
        previous = current
    return holds


def cut_window(end, mark, angle):
    """Street before the window, Onboard inside it, Shoulder after it. Shared by picture and sound."""
    if angle == 'Street':
        return end, end
    if angle == 'Onboard':
        return 0, end
    if angle == 'Shoulder':
        return 0, 0
    # Don't flash a one-frame establishing shot on short or early highlights.
    first = max(0, mark - FPS)
    last = min(end, mark + FPS // 3)
    if first < FPS // 3:
        first = 0
    if end - last < FPS // 3:
        last = end
    return first, last


def edit_plan(frames, mark, angle=None, cuts=None):
    end = frames[-1][0] + max(1, round(FPS / 12))
    if cuts is not None:
        if angle is not None:
            raise ValueError('Choose either angle or cuts, not both.')
        if isinstance(cuts, CutPlan):
            if end != cuts.end:
                raise ValueError('The selected clip length does not match the cut timeline.')
            cuts = [(at, name.split('  ')[1]) for at, _, name in cuts.sections]
        return CutPlan(cuts, end)
    if angle is not None:
        return CutPlan([(0, angle)], end)
    first, last = cut_window(end, mark, None)
    return CutPlan([(a, name) for a, b, name in
                    [(0, first, 'Street'), (first, last, 'Onboard'), (last, end, 'Shoulder')] if a < b], end)


def populate(sequence, frames, mark, takes, *, world=None, placed=None, angle=None, plan=None):
    timeline = plan or edit_plan(frames, mark, angle)
    end = timeline.end
    sequence.set_display_rate(u.FrameRate(FPS, 1))
    sequence.set_playback_start(0)
    sequence.set_playback_end(end)
    holds = camera_holds(frames, takes, world=world, placed=placed)
    timeline.holds = holds
    bindings = {label: camera(sequence, label, samples, end, holds[label]) for label, samples in takes.items()}
    cuts = sequence.add_track(u.MovieSceneCameraCutTrack)
    for start, stop, name in timeline.sections:
        cut = cuts.add_section()
        cut.set_range(start, stop)
        cut.set_camera_binding_id(sequence.get_binding_id(bindings[name]))
    return timeline if plan is not None or angle == 'District' else cut_window(end, mark, angle)


def sequence_cuts(sequence):
    """Copy only the active hard cuts. Never change the source sequence or its audio."""
    rate = sequence.get_display_rate()
    tracks = sequence.find_tracks_by_type(u.MovieSceneCameraCutTrack)
    if (rate.numerator != FPS * rate.denominator or sequence.get_playback_start() != 0
            or len(tracks) != 1):
        raise ValueError('Use a 30 fps TreeWorld highlight starting at zero with one Camera Cuts track.')
    labels = {label: angle for angle, label in CAMERAS.items()}
    ranges = []
    for section in tracks[0].get_sections():
        if not section.is_active():
            continue
        binding = sequence.resolve_binding_id(section.get_camera_binding_id())
        if not binding.is_valid() or not isinstance(binding.get_object_template(), u.CameraActor):
            raise ValueError('Each cut must use an original TreeWorld camera.')
        angle = labels.get(str(binding.get_display_name()))
        if not angle:
            raise ValueError('Keep the original TreeWorld camera binding names: Street, Onboard, Shoulder or District.')
        ranges.append((section.get_start_frame(), section.get_end_frame(), angle))
    expected = 0
    cuts = []
    for start, stop, angle in sorted(ranges):
        if start != expected or stop <= start:
            raise ValueError('Use contiguous hard cuts without gaps or overlaps.')
        cuts.append((start, angle))
        expected = stop
    if expected != sequence.get_playback_end():
        raise ValueError('Camera Cuts must cover the whole playback range.')
    plan = CutPlan(cuts, expected)
    recording = u.EditorAssetLibrary.get_metadata_tag(sequence, SOURCE_TAG)
    if recording:
        plan.recording = recording
    match = re.match(r'^LS_TW_(Highlight|Take)_(\d+)(?:_|$)', sequence.get_name())
    if match:
        plan.manual = match.group(1) == 'Take'
        plan.serial = int(match.group(2))
    return plan


def open_cuts():
    editor = u.LevelSequenceEditorBlueprintLibrary
    sequence = editor.get_focused_level_sequence()
    if not sequence or sequence != editor.get_current_level_sequence() or editor.is_playing():
        raise ValueError('Open the highlight directly in Sequencer and pause it before copying cuts.')
    return sequence_cuts(sequence)


def attach_source(sequence, payload):
    u.EditorAssetLibrary.set_metadata_tag(sequence, SOURCE_TAG, payload)
    if u.EditorAssetLibrary.get_metadata_tag(sequence, SOURCE_TAG) != payload:
        raise RuntimeError('Sequence created but source data was not attached. The sequence was not saved.')


def import_highlight(index=None, *, angle=None, cuts=None, source=None, manual=False):
    """Use the default edit, one angle or a list of (start frame, angle) hard cuts."""
    world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
    if world.get_name() != 'Small_City_LVL' or u.get_editor_subsystem(u.LevelEditorSubsystem).is_in_play_in_editor():
        raise RuntimeError('Stop Play and open Small_City_LVL before importing.')
    if isinstance(cuts, CutPlan):
        if source is not None:
            raise ValueError('Copied cuts already identify their source. Omit source or use a list of cuts.')
        source = cuts
    if manual and source is not None:
        raise ValueError('Copied edits identify their own take. Omit manual when reusing an edit.')
    serial, kind, decoded = source_for_edit(index, source, manual=manual)
    if source is not None and source.recording:
        payload = source.recording
    else:
        payload = encode_source(serial, kind, decoded)
        decode_source(payload)
    title = ('LS_TW_Take_%04d' if kind == MANUAL_TAKE else 'LS_TW_Highlight_%04d') % serial
    sequence = make_edit(world, None, title, decoded=decoded, angle=angle, cuts=cuts, kind=kind)
    attach_source(sequence, payload)
    if not u.EditorAssetLibrary.save_loaded_asset(sequence, False):
        raise RuntimeError('Sequence created but not saved')
    u.get_editor_subsystem(u.AssetEditorSubsystem).open_editor_for_assets([sequence])
    return sequence


if __name__ == '__main__':
    import_highlight()
