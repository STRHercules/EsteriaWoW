"""Build the Lionheart Limousine mount M2 (WotLK v264) at full detail from the Meshy GLBs.

  python build_limousine.py <textured.glb> <part-segmentation split.glb> <icon.png> <out dir>

Writes <out>/Creature/EsteriaLimousine/ (LionheartLimousine.m2, 00.skin, BLPs) and <out>/Interface/Icons/.
icon.png comes from render_icon.py.

- Meshy's own mesh, UVs and 4096 texture go in untouched (1.3M triangles), so there are no decimation cracks. The
  skin is "wide" (wowdecomp Engine/Source/Model2/M2Data.h M2SkinIsWide, as Tools/ArcadeProp/build.py): sections of
  at most 21845 triangles, vertices back to back, indices relative to their section.
- Wheels: the segmentation GLB's wheel parts locate each tyre; a circle fitted to the tread gives its hub and radius,
  and only triangles inside that cylinder spin (the wheel arch above it stays on the body). Each wheel is a bone
  pivoted on its hub; Walk, Run and WalkBackwards turn it about the axle, and each sequence's move speed is the
  distance the tyre rolls per loop, so the client's speed scaling keeps it matched to the ground.
- No attachment 0: the client draws a rider only there, so the driver is hidden (the car "is" the player).
- Headlights: additive glow on the lamp glass, a halo, a light cone and a light pool on the ground.
- Tail lights: soft red glow on the glass and a red halo.
- Roof lanterns: glass glow and halo use replaceable textures 11/12, so a display picks them: the day display
  points both at a black texture (additive black draws nothing), the night display at the glow textures.
Halos are billboarded bones, so they face the camera from every side.
"""
import json
import math
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
GITHUB = HERE.parents[2]
sys.path.insert(0, str(HERE.parents[1] / 'modules/mod-battlemon/tools/pixelmon'))
sys.path.insert(0, str(GITHUB / 'wowdecomp/Tools/ArcadeProp'))
from build import read_glb  # noqa: E402  (ArcadeProp: Meshy GLB -> Blender-axis arrays)
from convert import write_blp  # noqa: E402
from convert_backpacks import texture_bytes  # noqa: E402  (4096 DXT1, on ArcadeProp's path)
from m2 import Blob, box, compressed_quaternion, pack  # noqa: E402

NAME = 'LionheartLimousine'
FOLDER = 'Creature\\EsteriaLimousine\\'
LENGTH = 6.0           # yards, bumper to bumper
REVOLUTIONS = 4        # wheel turns per animation loop
KEYS_PER_TURN = 8
SPEEDS = {4: 3.0, 5: 14.0, 13: 4.5}   # Walk, Run, WalkBackwards move speeds (yd/s); Run = 100% ground mount
WHEEL_PARTS = ['model_part0', 'model_part3', 'model_part6', 'model_part7']
RIM = 0.78  # fraction of the tyre radius: hub and gold rim inside, black sidewall and tread outside
SECTION_TRIS = 65535 // 3  # a section's index count is 16-bit
# Blender-space seeds (front is -X there).
HEADLIGHTS = [(-0.853, 0.29, -0.09), (-0.853, -0.27, -0.09)]
TAILLIGHTS = [(0.84, 0.32, -0.06), (0.85, -0.32, -0.06)]
ROOF_PEAKS = [(-0.068, -0.167), (-0.13, 0.218), (0.472, -0.219), (0.477, 0.221)]

# textures: (type, flags, file stem or '' for a replaceable one)
TEXTURES = [(0, 3, NAME), (0, 0, NAME + '_GlowWarm'), (0, 0, NAME + '_GlowRed'), (0, 0, NAME + '_Beam'),
            (0, 0, NAME + '_HaloWarm'), (0, 0, NAME + '_HaloRed'), (11, 0, ''), (12, 0, '')]
BODY, GLOW_WARM, GLOW_RED, BEAM, HALO_WARM, HALO_RED, ROOF_HALO, ROOF_GLASS = range(8)
OPAQUE, ADDITIVE = 0, 1
MATERIALS = [(0, 0), (0x1 | 0x4 | 0x10, 4)]  # (flags, blend): unlit, two-sided, no depth write, additive


def to_m2(p):
    """Blender (front -X, Z up) -> M2 (front +X, Z up), before scaling."""
    return np.c_[-p[:, 0], -p[:, 1], p[:, 2]]


def split_parts(path):
    """Positions of each part of the segmentation GLB, in Blender axes."""
    raw = path.read_bytes()
    size = struct.unpack_from('<I', raw, 12)[0]
    doc = json.loads(raw[20:20 + size])
    blob = raw[20 + size + 8:]
    parts = {}
    for node in doc['nodes']:
        a = doc['accessors'][doc['meshes'][node['mesh']]['primitives'][0]['attributes']['POSITION']]
        view = doc['bufferViews'][a['bufferView']]
        p = np.frombuffer(blob, np.float32, a['count'] * 3, view.get('byteOffset', 0) + a.get('byteOffset', 0))
        p = p.reshape(-1, 3).astype(float)
        parts[node['name']] = np.stack([p[:, 0], -p[:, 2], p[:, 1]], 1)
    return parts


def circle_fit(x, z):
    """Least-squares circle (Kasa): centre and radius."""
    a = np.c_[2 * x, 2 * z, np.ones(len(x))]
    cx, cz, c = np.linalg.lstsq(a, x * x + z * z, rcond=None)[0]
    return cx, cz, math.sqrt(c + cx * cx + cz * cz)


def wheels(V, tris, parts, gold):
    """[(keep, copy, remove, hub, radius)] per wheel, in Blender units (triangle masks). The segmentation part's box
    (fitted onto the car) seeds the hub; a circle through the lower tread refines it. Meshy fused the top of the tyre
    into the wheel arch, so the wheel is its hub and rim plus the clean lower half of the tyre (keep), and that half
    again turned 180 degrees for the top (copy); everything of the old tyre inside the cylinder leaves the body
    (remove). Gold-textured triangles past the rim belong to the arch and stay on the body."""
    every = np.concatenate(list(parts.values()))
    lo, hi = every.min(0), every.max(0)
    clo, chi = V.min(0), V.max(0)
    taken = np.zeros(len(tris), bool)
    result = []
    for name in WHEEL_PARTS:
        p = (parts[name] - lo) * (chi - clo) / (hi - lo) + clo
        b0, b1 = p.min(0), p.max(0)
        cx, cz, r = (b0[0] + b1[0]) / 2, (b0[2] + b1[2]) / 2, (b1[2] - b0[2]) / 2
        side = (V[:, 1] > b0[1] - 0.01) & (V[:, 1] < b1[1] + 0.01)
        for _ in range(4):
            # The outermost point per angle under the hub is the tread: the arch and body only reach the upper half.
            dx, dz = V[:, 0] - cx, V[:, 2] - cz
            d, angle = np.hypot(dx, dz), np.degrees(np.arctan2(dz, dx)) % 360
            near = side & (d < 1.1 * r) & (angle > 235) & (angle < 305) & (V[:, 0] > b0[0] - 0.01) & (V[:, 0] < b1[0] + 0.01)
            bins = ((angle[near] - 235) // 3).astype(int)
            index = np.flatnonzero(near)
            outer = [index[bins == k][np.argmax(d[index[bins == k]])] for k in np.unique(bins)]
            cx, cz, r = circle_fit(V[outer, 0], V[outer, 2])
        c = V[tris].mean(1)
        d = np.hypot(c[:, 0] - cx, c[:, 2] - cz) / r
        angle = np.degrees(np.arctan2(c[:, 2] - cz, c[:, 0] - cx)) % 360
        band = np.all(side[tris], axis=1) & ~taken & ~((d >= RIM) & gold)
        lower = band & (d >= RIM) & (d < 1.05) & ((angle >= 178) | (angle < 2))  # 2 degree overlap at each seam
        keep = band & (d < RIM) | lower
        remove = band & (d < 1.06)
        taken |= remove
        hub = np.array([cx, V[np.unique(tris[keep]), 1].mean(), cz])
        result.append((keep, lower, remove, hub, r))
    return result


class Model:
    def __init__(self):
        self.groups = []   # dict(pos, nor, uv, tri, bone, texture, material)
        self.bones = []    # dict(flags, pivot, rotations: {sequence index: (times, quats)})

    def bone(self, pivot=(0, 0, 0), flags=0x200, rotations=None):
        self.bones.append(dict(pivot=np.asarray(pivot, float), flags=flags, rotations=rotations or {}))
        return len(self.bones) - 1

    def group(self, pos, nor, uv, tri, bone, texture, material):
        self.groups.append(dict(pos=np.asarray(pos, np.float32), nor=np.asarray(nor, np.float32),
                                uv=np.asarray(uv, np.float32), tri=np.asarray(tri, np.int64).reshape(-1, 3),
                                bone=bone, texture=texture, material=material))


def quad(center, half_y, half_z):
    """Quad in the YZ plane around center (a billboard bone turns +X to the camera)."""
    c = np.asarray(center, float)
    pos = [c + (0, -half_y, -half_z), c + (0, half_y, -half_z), c + (0, half_y, half_z), c + (0, -half_y, half_z)]
    return pos, [(1, 0, 0)] * 4, [(0, 1), (1, 1), (1, 0), (0, 0)], [0, 1, 2, 0, 2, 3]


def cone(apex, direction, length, r0, r1, segments=14):
    d = np.asarray(direction, float)
    d /= np.linalg.norm(d)
    side = np.cross(d, (0, 0, 1))
    side /= np.linalg.norm(side)
    up = np.cross(side, d)
    pos, nor, uv, tri = [], [], [], []
    for i in range(segments + 1):
        a = 2 * math.pi * i / segments
        ring = math.cos(a) * side + math.sin(a) * up
        pos += [apex + ring * r0, apex + d * length + ring * r1]
        nor += [ring, ring]
        uv += [(0.0, i / segments), (1.0, i / segments)]
    for i in range(segments):
        a, b, c, e = 2 * i, 2 * i + 1, 2 * i + 2, 2 * i + 3
        tri += [a, b, e, a, e, c]
    return pos, nor, uv, tri


def spin(radius, sequences):
    """Wheel rotation tracks and each sequence's duration (rolling REVOLUTIONS turns at its move speed)."""
    tracks, durations = {}, {}
    for index, (anim, speed) in enumerate(sequences):
        if not speed:
            tracks[index] = ([0], [np.array([0, 0, 0, 1.0])])
            durations[index] = 3000
            continue
        duration = round(REVOLUTIONS * 2 * math.pi * radius / speed * 1000)
        sign = -1 if anim == 13 else 1
        keys = REVOLUTIONS * KEYS_PER_TURN
        times = [round(duration * k / keys) for k in range(keys + 1)]
        # Rolling forward (+X) with Z up turns the wheel positively about +Y.
        quats = [np.array([0, math.sin(sign * math.pi * k / KEYS_PER_TURN), 0,
                           math.cos(sign * math.pi * k / KEYS_PER_TURN)]) for k in range(keys + 1)]
        tracks[index] = (times, quats)
        durations[index] = duration
    return tracks, durations


def morton(V, tris):
    """Triangles along a Z curve, so each section's block shares most of its vertices."""
    c = V[tris].mean(1)
    q = ((c - c.min(0)) / max((c.max(0) - c.min(0)).max(), 1e-9) * 1023).astype(np.uint64)

    def spread(x):
        x = (x | (x << 16)) & 0x030000FF
        x = (x | (x << 8)) & 0x0300F00F
        x = (x | (x << 4)) & 0x030C30C3
        return (x | (x << 2)) & 0x09249249

    return tris[np.argsort(spread(q[:, 0]) | (spread(q[:, 1]) << 1) | (spread(q[:, 2]) << 2), kind='stable')]


def build(textured, split, icon, out):
    Vb, Nb, UVs, tris, image = read_glb(textured)
    parts = split_parts(split)
    raw = to_m2(Vb)
    lo, hi = raw.min(0), raw.max(0)
    scale = LENGTH / (hi[0] - lo[0])
    offset = np.array([(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, lo[2]])

    def place(p):
        return (to_m2(np.atleast_2d(p)) - offset) * scale

    V = place(Vb)
    N = to_m2(Nb)
    N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)
    model = Model()
    sequences = [(0, 0.0)] + [(anim, speed) for anim, speed in SPEEDS.items()]
    model.bone()  # 0: body
    texels = np.asarray(image.resize((1024, 1024)), float) / 255
    px = texels[np.clip((UVs[:, 1] * 1023).astype(int), 0, 1023), np.clip((UVs[:, 0] * 1023).astype(int), 0, 1023)]
    gold = (px[:, 0] > 0.35) & (px[:, 0] > px[:, 2] * 1.6)
    wheel_list = wheels(Vb, tris, parts, gold[tris].sum(1) >= 2)
    body = np.ones(len(tris), bool)
    durations, radii = None, []
    for keep, copy, remove, hub, r in wheel_list:
        body &= ~remove
        hub_m2, radius = place(hub)[0], r * scale
        tracks, durations = spin(radius, sequences)
        k_used, k_tri = np.unique(tris[keep], return_inverse=True)
        c_used, c_tri = np.unique(tris[copy], return_inverse=True)
        turned = Vb[c_used] * (-1, 1, -1) + (2 * hub[0], 0, 2 * hub[2])  # 180 degrees about the axle
        pos = place(np.r_[Vb[k_used], turned])
        nor = np.r_[N[k_used], N[c_used] * (-1, 1, -1)]
        tri = np.r_[k_tri.reshape(-1, 3), c_tri.reshape(-1, 3) + len(k_used)]
        model.group(pos, nor, np.r_[UVs[k_used], UVs[c_used]], morton(pos, tri), model.bone(hub_m2, rotations=tracks),
                    BODY, OPAQUE)
        radii.append(radius)
        print(f'wheel: hub {np.round(hub_m2, 3)}, radius {radius:.3f} yd, {len(tri)} triangles')
    model.group(V, N, UVs, morton(V, tris[body]), 0, BODY, OPAQUE)

    face_normal = N[tris].mean(1)
    # Lamp glass is pale yellow in the texture (the frames around it are saturated gold).
    with np.errstate(divide='ignore', invalid='ignore'):
        pale = (px[:, 0] > 0.55) & (px[:, 1] / px[:, 0] > 0.8) & (px[:, 2] / px[:, 0] > 0.4)
    pale_tri = pale[tris].sum(1) >= 2

    def lamp(seed, reach, facing):
        """Lamp centre (M2 space) and the body triangles near it facing outward (+1 front, -1 rear)."""
        near = np.linalg.norm(Vb - seed, axis=1) < reach
        center = place(Vb[near].mean(0) if near.sum() >= 3 else np.asarray(seed, float))[0]
        return center, np.all(near[tris], axis=1) & (face_normal[:, 0] * facing > 0.6) & pale_tri & body

    def glass(mask, texture_index):
        if not mask.any():
            return
        sub = tris[mask]
        used, inverse = np.unique(sub, return_inverse=True)
        model.group(V[used] + N[used] * 0.01, N[used], UVs[used], inverse.reshape(-1, 3), 0, texture_index, ADDITIVE)

    def halo(center, size, texture_index):
        model.group(*quad(center, size, size), model.bone(center, 0x8 | 0x200), texture_index, ADDITIVE)

    body_pos = V[np.unique(tris[body])]
    front_x = body_pos[:, 0].max()
    for seed in HEADLIGHTS:
        center, mask = lamp(seed, 0.06, 1)
        glass(mask, GLOW_WARM)
        halo(center + (0.15, 0, 0), 0.3, HALO_WARM)
        model.group(*cone(center + (0.02, 0, 0), (1, 0, -0.14), 9.0, 0.1, 1.6), 0, BEAM, ADDITIVE)
        print(f'headlight at {np.round(center, 3)}, {mask.sum()} glass triangles')
    pool = np.array([front_x + 4.4, 0, 0.06])  # from the bumper out
    model.group([pool + (-4.5, -2.4, 0), pool + (4.5, -2.4, 0), pool + (4.5, 2.4, 0), pool + (-4.5, 2.4, 0)],
                [(0, 0, 1)] * 4, [(0, 1), (1, 1), (1, 0), (0, 0)], [0, 1, 2, 0, 2, 3], 0, HALO_WARM, ADDITIVE)
    for seed in TAILLIGHTS:
        center, mask = lamp(seed, 0.06, -1)
        glass(mask, GLOW_RED)
        halo(center - (0.15, 0, 0), 0.2, HALO_RED)
        print(f'tail light at {np.round(center, 3)}, {mask.sum()} glass triangles')
    for x, y in ROOF_PEAKS:
        column = (np.hypot(Vb[:, 0] - x, Vb[:, 1] - y) < 0.04) & (Vb[:, 2] > 0.25)
        peak = Vb[column][:, 2].max()
        # The lantern's glass band, under its pyramid roof.
        band = column & (Vb[:, 2] > peak - 0.085) & (Vb[:, 2] < peak - 0.025)
        center = place(Vb[band].mean(0))[0]
        mask = np.all(band[tris], axis=1) & pale_tri & body
        glass(mask, ROOF_GLASS)
        halo(center, 0.4, ROOF_HALO)
        print(f'roof lantern at {np.round(center, 3)}, {mask.sum()} glass triangles')

    folder = out / FOLDER.replace('\\', '/')
    folder.mkdir(parents=True, exist_ok=True)
    m2, skin, stats = write_m2(model, sequences, durations)
    (folder / (NAME + '.m2')).write_bytes(m2)
    (folder / (NAME + '00.skin')).write_bytes(skin)
    write_textures(image, icon, folder, out / 'Interface/Icons', out / 'scratch')
    return dict(scale=float(scale), wheel_radius=[round(float(r), 3) for r in radii], durations=durations,
                body_bounds=[body_pos.min(0).tolist(), body_pos.max(0).tolist()], **stats)


def track(blob, per_sequence, fmt):
    """M2Track over every sequence; per_sequence[i] = (times, values) or None for no keys."""
    times, values = [], []
    for entry in per_sequence:
        if entry is None:
            times.append(pack('II', 0, 0))
            values.append(pack('II', 0, 0))
            continue
        t, v = entry
        times.append(pack('II', len(t), blob.add(pack(f'{len(t)}I', *t))))
        raw = b''.join(compressed_quaternion(k) if fmt == 'quat' else pack(fmt, *k) for k in v)
        values.append(pack('II', len(v), blob.add(raw)))
    return pack('HhIIII', 1, -1, len(per_sequence), blob.add(b''.join(times)),
                len(per_sequence), blob.add(b''.join(values)))


def empty_track():
    return pack('HhIIII', 0, -1, 0, 0, 0, 0)


VERTEX = np.dtype([('pos', '<f4', 3), ('weights', 'u1', 4), ('bones', 'u1', 4), ('normal', '<f4', 3),
                   ('uv', '<f4', 2), ('uv2', '<f4', 2)])


def sections_of(model):
    """Each group cut into blocks of at most SECTION_TRIS triangles: (group, vertex ids, local indices)."""
    for group in model.groups:
        for at in range(0, len(group['tri']), SECTION_TRIS):
            ids, local = np.unique(group['tri'][at:at + SECTION_TRIS].ravel(), return_inverse=True)
            yield group, ids, local.astype('<u2')


def write_m2(model, sequences, durations):
    sections = list(sections_of(model))
    total = sum(len(ids) for _, ids, _ in sections)
    wide = total > 0xFFFF
    buf = np.zeros(total, VERTEX)
    at = 0
    for group, ids, _ in sections:
        part = buf[at:at + len(ids)]
        part['pos'], part['normal'] = group['pos'][ids], group['nor'][ids]
        part['uv'] = part['uv2'] = group['uv'][ids]
        part['weights'][:, 0] = 255
        part['bones'][:, 0] = group['bone']
        at += len(ids)
    mn, mx = buf['pos'].min(0), buf['pos'].max(0)
    solid = np.concatenate([buf['pos'][s:s + len(ids)] for (g, ids, _), s in
                            zip(sections, np.cumsum([0] + [len(i) for _, i, _ in sections[:-1]])) if g['material'] == OPAQUE])

    b = Blob(304)
    b.data[:8] = b'MD20' + pack('I', 264)
    name = NAME.encode('ascii') + b'\0'
    b.array(0x08, len(name), name)
    seq = []
    for index, (anim, speed) in enumerate(sequences):
        seq.append(pack('HHIfIhHIII', anim, 0, durations[index], speed, 0x20, 32767, 0, 0, 0, 150)
                   + box(mn, mx) + pack('hH', -1, index))
    b.array(0x1c, len(seq), b''.join(seq))
    lookup = [-1] * 14
    for index, (anim, _) in enumerate(sequences):
        lookup[anim] = index
    b.array(0x24, len(lookup), pack(f'{len(lookup)}h', *lookup))
    bones = []
    for bone in model.bones:
        rotation = empty_track()
        if bone['rotations']:
            rotation = track(b, [bone['rotations'].get(i) for i in range(len(sequences))], 'quat')
        bones.append(pack('iIhHI', -1, bone['flags'], -1, 0, 0) + empty_track() + rotation + empty_track()
                     + pack('3f', *bone['pivot']))
    b.array(0x2c, len(bones), b''.join(bones))
    b.array(0x34, 27, pack('27h', *([-1] * 27)))
    b.array(0x3c, total, buf.tobytes())
    struct.pack_into('<I', b.data, 0x44, 1)
    textures = []
    for kind, flags, stem in TEXTURES:
        path = (FOLDER + stem + '.blp').encode('ascii') + b'\0' if stem else b'\0'
        textures.append(pack('IIII', kind, flags, len(path), b.add(path)))
    b.array(0x50, len(textures), b''.join(textures))
    b.array(0x58, 1, track(b, [([0], [(32767,)]) for _ in sequences], 'H'))
    replaceable = [-1] * 14
    for index, (kind, _, _) in enumerate(TEXTURES):
        if kind:
            replaceable[kind] = index
    b.array(0x68, len(replaceable), pack(f'{len(replaceable)}h', *replaceable))
    b.array(0x70, len(MATERIALS), b''.join(pack('HH', *m) for m in MATERIALS))
    b.array(0x78, len(sections), pack(f'{len(sections)}H', *[g['bone'] for g, _, _ in sections]))
    b.array(0x80, len(TEXTURES), pack(f'{len(TEXTURES)}h', *range(len(TEXTURES))))
    b.array(0x88, 1, pack('h', 0))
    b.array(0x90, 1, pack('h', 0))
    b.array(0x98, 1, pack('h', -1))
    b.data[0xa0:0xbc] = box(mn, mx)
    b.data[0xbc:0xd8] = box(solid.min(0), solid.max(0))  # the car itself, without its light cones
    # No collision mesh, attachments, lights or cameras. No attachment 0 = no rider drawn.

    skin = Blob(48)
    skin.data[:4] = b'SKIN'
    skin.array(4, total, (np.arange(total) & 0xFFFF).astype('<u2').tobytes())  # identity (ignored when wide)
    starts = np.cumsum([0] + [len(ids) for _, ids, _ in sections[:-1]])
    indices = np.concatenate([local + (0 if wide else first) for (_, _, local), first in zip(sections, starts)])
    assert indices.max() <= 0xFFFF
    skin.array(12, len(indices), indices.astype('<u2').tobytes())
    skin.array(20, total, bytes(4 * total))
    records, batches, first_index = [], [], 0
    for index, ((group, ids, local), first) in enumerate(zip(sections, starts)):
        pts = group['pos'][ids]
        center = (pts.min(0) + pts.max(0)) / 2
        radius = float(np.linalg.norm(pts - center, axis=1).max())
        # Level word: the index start's high 16 bits (M2WideIndexStart); vertex start keeps its low 16 bits.
        records.append(pack('10H7f', 0, first_index >> 16, int(first) & 0xFFFF if wide else int(first), len(ids),
                            first_index & 0xFFFF, len(local), 1, index, 1, 0, *center, *center, radius))
        batches.append(pack('BbH10H', 0, 0, 0, index, index, 65535, group['material'], 0, 1, group['texture'],
                            0, 0, 0))
        first_index += len(local)
    skin.array(28, len(records), b''.join(records))
    skin.array(36, len(batches), b''.join(batches))
    struct.pack_into('<I', skin.data, 44, 21)
    stats = dict(vertices=total, triangles=first_index // 3, sections=len(sections), wide=wide,
                 m2_mb=round(len(b.data) / 2**20, 1), skin_mb=round(len(skin.data) / 2**20, 1))
    return bytes(b.data), bytes(skin.data), stats


def radial(size, colour, power):
    y, x = np.mgrid[0:size, 0:size] / (size - 1) * 2 - 1
    falloff = np.clip(1 - np.hypot(x, y), 0, 1) ** power
    rgb = np.asarray(colour, float)[None, None, :] * falloff[..., None]
    return Image.fromarray(np.dstack([rgb, falloff * 255]).astype(np.uint8), 'RGBA')


ICON = 'Esteria_LionheartLimousine'


def write_icon(render, icons, scratch):
    """64x64 spell icon: the 3/4 render over a dark royal-blue glow (the client draws the border)."""
    car = Image.open(render).convert('RGBA')
    car = car.crop(car.getbbox())
    car.thumbnail((60, 60), Image.Resampling.LANCZOS)
    y, x = np.mgrid[0:64, 0:64] / 63 * 2 - 1
    glow = np.clip(1 - np.hypot(x, y + 0.2) / 1.4, 0, 1)[..., None]
    back = np.asarray([8, 10, 28], float) + glow * np.asarray([40, 60, 150], float)
    icon = Image.fromarray(np.dstack([back, np.full((64, 64), 255)]).astype(np.uint8), 'RGBA')
    icon.alpha_composite(car, ((64 - car.width) // 2, (64 - car.height) // 2 + 2))
    icons.mkdir(parents=True, exist_ok=True)
    icon.save(scratch / (ICON + '.png'))
    write_blp(icons / (ICON + '.blp'), scratch / (ICON + '.png'))


def write_textures(image, icon, folder, icons, scratch):
    scratch.mkdir(parents=True, exist_ok=True)
    body = scratch / 'body.png'
    image.save(body)  # Meshy's 4096 texture as is
    (folder / (NAME + '.blp')).write_bytes(texture_bytes(body))
    images = {
        NAME + '_GlowWarm': Image.new('RGBA', (16, 16), (200, 170, 90, 255)),
        NAME + '_GlowRed': Image.new('RGBA', (16, 16), (200, 25, 10, 255)),
        NAME + '_HaloWarm': radial(128, (255, 214, 140), 2.2),
        NAME + '_HaloRed': radial(128, (255, 40, 20), 2.0),
        NAME + '_Off': Image.new('RGBA', (16, 16), (0, 0, 0, 0)),
    }
    u = np.linspace(0, 1, 128)[None, :].repeat(64, 0)
    fade = (1 - u) ** 1.6 * 0.28
    images[NAME + '_Beam'] = Image.fromarray(np.dstack([fade * 255, fade * 225, fade * 160, fade * 255])
                                             .astype(np.uint8), 'RGBA')
    for stem, picture in images.items():
        picture.save(scratch / (stem + '.png'))
        write_blp(folder / (stem + '.blp'), scratch / (stem + '.png'))
    write_icon(icon, icons, scratch)


def selftest():
    tracks, durations = spin(0.5, [(0, 0.0), (5, 14.0), (13, 4.5)])
    assert durations[0] == 3000 and durations[1] == round(4 * 2 * math.pi * 0.5 / 14 * 1000)
    times, quats = tracks[1]
    assert times[0] == 0 and times[-1] == durations[1] and np.allclose(quats[-1], [0, 0, 0, 1])
    assert all(np.dot(a, b) > 0.9 for a, b in zip(quats, quats[1:]))  # no hemisphere flips between keys
    assert tracks[2][1][1][1] < 0  # backwards spins the other way
    assert np.allclose(to_m2(np.array([[-1.0, 2, 3]])), [[1, -2, 3]])
    angles = np.linspace(0, 2 * math.pi, 50)
    cx, cz, r = circle_fit(0.3 + 2 * np.cos(angles), -1 + 2 * np.sin(angles))
    assert abs(cx - 0.3) < 1e-6 and abs(cz + 1) < 1e-6 and abs(r - 2) < 1e-6


if __name__ == '__main__':
    selftest()
    if len(sys.argv) != 5:
        raise SystemExit(__doc__)
    print(json.dumps(build(*map(Path, sys.argv[1:])), indent=1))
