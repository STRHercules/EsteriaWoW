"""Add a Pokemon's Pixelmon flight clip to its converted M2 as FlyStand (229) and FlyRun (234).

The batch converter keeps idle and walk only, so a flying mount stood still in the air. The client's mount flight
picker (wowdecomp Unit_C.cpp kHoverLadder / kLevelLadder) plays 229 while hovering and 234 while flying. This
re-runs the converter's own preparation with the fly animation added, checks that its idle reproduces the M2's
existing Stand tracks (same bones, same keys), and appends the two sequences: bone tracks, sequence records, the id
hash and every other per-sequence track (repeating Stand for those). Geometry, skins and textures stay as they are.
"""
from pathlib import Path
import struct

import numpy as np

from m2 import compressed_quaternion, prepare

FLY_STAND, FLY_RUN = 229, 234
SEQUENCE_SIZE, BONE_SIZE = 64, 88


class Mismatch(ValueError):
    pass


def fly_mesh(appearance):
    if not appearance.get('fly_animation') or appearance.get('parts') or appearance.get('model_format') == 'glb':
        raise Mismatch('no separate single-part flight clip')
    animations = {k: Path(v) for k, v in appearance['animations'].items()}
    animations['fly'] = Path(appearance['fly_animation'])
    return prepare(Path(appearance['model']), animations, fps=appearance['fps'],
                   source_transform=appearance.get('source_transform'),
                   extra_sequences=[(FLY_STAND, 'fly', 0), (FLY_RUN, 'fly', 7.0)], checks=False)


def id_hash(ids):
    """The id hash table for these sequence ids, as the client probes it (M2Model.cpp ProbeSequenceIndex)."""
    for size in range(len(ids) + 1, 4 * len(ids) + 64):
        table = [0xFFFF] * size
        for index, sid in enumerate(ids):
            slot = sid % size
            for step in range(1, size + 1):
                if table[slot] == 0xFFFF:
                    table[slot] = index
                    break
                slot = (slot + step * step) % size
            else:
                break
        else:
            if 0xFFFF in table:
                return table
    raise ValueError('no hash size fits')


def _track_offsets(data, bones):
    """(offset of each M2Track header, its kind) for every per-sequence track we know how to extend."""
    count, offset = struct.unpack_from('<II', data, 0x2C)
    tracks = []
    for i in range(count):
        base = offset + BONE_SIZE * i
        tracks += [(base + 16, ('t', i)), (base + 36, ('r', i)), (base + 56, ('s', i))]
    weights, weight_ofs = struct.unpack_from('<II', data, 0x58)
    tracks += [(weight_ofs + 20 * i, None) for i in range(weights)]
    colors, color_ofs = struct.unpack_from('<II', data, 0x48)
    for i in range(colors):
        tracks += [(color_ofs + 40 * i, None), (color_ofs + 40 * i + 20, None)]
    transforms, transform_ofs = struct.unpack_from('<II', data, 0x60)
    for i in range(transforms):
        tracks += [(transform_ofs + 60 * i + 20 * k, None) for k in range(3)]
    attachments, attachment_ofs = struct.unpack_from('<II', data, 0xF0)
    tracks += [(attachment_ofs + 40 * i + 20, None) for i in range(attachments)]
    return tracks


def add_fly(data, mesh):
    """mesh=None: a "(Flying)" form, whose Stand already is the flight loop; 229 and 234 repeat it."""
    if data[:8] != b'MD20' + struct.pack('<I', 264):
        raise Mismatch('not a WotLK M2')
    nseq, seq_ofs = struct.unpack_from('<II', data, 0x1C)
    ids = [struct.unpack_from('<H', data, seq_ofs + SEQUENCE_SIZE * i)[0] for i in range(nseq)]
    if FLY_STAND in ids or FLY_RUN in ids:
        raise Mismatch('already has flight sequences')
    if ids != [0, 4, 5]:
        raise Mismatch(f'unexpected sequences {ids}')
    # Events, lights, cameras, ribbons and particles carry per-sequence tracks this does not extend.
    if any(struct.unpack_from('<I', data, o)[0] for o in (0x100, 0x108, 0x110, 0x120, 0x128)):
        raise Mismatch('has events, lights, cameras, ribbons or particles')
    nbones, bone_ofs = struct.unpack_from('<II', data, 0x2C)
    if mesh is None:
        return _repeat_stand(data, ids, nseq, seq_ofs, nbones)
    if nbones != len(mesh['bones']):
        raise Mismatch(f'{nbones} bones in the M2, {len(mesh["bones"])} in the source')
    idle = mesh['sequences'][0]
    # The M2's Stand must be exactly what the converter makes from this source, or the bones do not line up.
    for i in range(nbones):
        tofs = bone_ofs + BONE_SIZE * i + 16
        _, _, n, times_ofs, _, values_ofs = struct.unpack_from('<HhIIII', data, tofs)
        if n != nseq:
            raise Mismatch('bone translation track per sequence count')
        keys, key_ofs = struct.unpack_from('<II', data, values_ofs)
        if keys != len(idle['times']):
            raise Mismatch(f'bone {i}: {keys} Stand keys, source has {len(idle["times"])}')
        stored = np.frombuffer(data, '<f4', 3 * keys, key_ofs).reshape(keys, 3)
        if not np.allclose(stored, idle['translations'][:, i], atol=2e-4):
            raise Mismatch(f'bone {i}: Stand translations differ from the source')
    fly = [s for s in mesh['sequences'] if s['id'] in (FLY_STAND, FLY_RUN)]
    return _append(data, ids, nseq, seq_ofs, nbones, fly)


def _repeat_stand(data, ids, nseq, seq_ofs, nbones):
    duration = struct.unpack_from('<I', data, seq_ofs + 4)[0]
    box = struct.unpack_from('<6f', data, seq_ofs + 32)
    fly = [dict(id=FLY_STAND, duration=duration, speed=0.0, bounds=(box[:3], box[3:6]), stand=True),
           dict(id=FLY_RUN, duration=duration, speed=7.0, bounds=(box[:3], box[3:6]), stand=True)]
    return _append(data, ids, nseq, seq_ofs, nbones, fly)


def _append(data, ids, nseq, seq_ofs, nbones, fly):
    out = bytearray(data)

    def add(blob):
        out.extend(b'\0' * (-len(out) % 16))
        start = len(out)
        out.extend(blob)
        return start

    # Sequence records: Stand's record with the flight id, duration, speed and bounds.
    stand = data[seq_ofs:seq_ofs + SEQUENCE_SIZE]
    records = [data[seq_ofs:seq_ofs + SEQUENCE_SIZE * nseq]]
    for s in fly:
        record = bytearray(stand)
        struct.pack_into('<HHIf', record, 0, s['id'], 0, s['duration'], s['speed'])
        mn, mx = (np.asarray(v, dtype=float) for v in s['bounds'])
        radius = float(np.linalg.norm((mx - mn) / 2))
        struct.pack_into('<7f', record, 32, *mn, *mx, radius)
        struct.pack_into('<hH', record, 60, -1, 0)
        records.append(bytes(record))
    struct.pack_into('<II', out, 0x1C, nseq + len(fly), add(b''.join(records)))
    table = id_hash(ids + [s['id'] for s in fly])
    struct.pack_into('<II', out, 0x24, len(table), add(struct.pack(f'<{len(table)}H', *table)))
    for header, kind in _track_offsets(data, nbones):
        interp, gseq, n, times_ofs, n2, values_ofs = struct.unpack_from('<HhIIII', data, header)
        if n == 0 or gseq >= 0:
            continue  # unanimated, or on a global sequence: no per-sequence entries
        if n != nseq or n2 != nseq:
            raise Mismatch('per-sequence track of unexpected length')
        times = [data[times_ofs:times_ofs + 8 * n]]
        values = [data[values_ofs:values_ofs + 8 * n]]
        for s in fly:
            if kind and kind[0] in 'tr' and not s.get('stand'):
                bone = kind[1]
                key_times = struct.pack(f'<{len(s["times"])}I', *s['times'])
                if kind[0] == 't':
                    raw = s['translations'][:, bone].astype('<f4').tobytes()
                else:
                    raw = b''.join(compressed_quaternion(q) for q in s['rotations'][:, bone])
                times.append(struct.pack('<II', len(s['times']), add(key_times)))
                values.append(struct.pack('<II', len(s['times']), add(raw)))
            else:
                # Anything else animated per sequence (scales, texture weights...) holds its Stand keys.
                times.append(data[times_ofs:times_ofs + 8])
                values.append(data[values_ofs:values_ofs + 8])
        struct.pack_into('<IIII', out, header + 4, n + len(fly), add(b''.join(times)), n + len(fly),
                         add(b''.join(values)))
    return bytes(out)


def _test_model():
    """Two bones with Stand/Walk/Run translation and rotation tracks, as m2.build_model lays them out."""
    from m2 import Blob, track, empty_track, pack
    b = Blob(304)
    b.data[:8] = b'MD20' + pack('I', 264)
    seqs = [pack('HHIfIhHIII', sid, 0, 1000, 0.0, 0x20, 32767, 0, 0, 0, 150) + pack('7f', *[0] * 7) + pack('hH', -1, 0)
            for sid in (0, 4, 5)]
    b.array(0x1c, 3, b''.join(seqs))
    bones = [pack('iIhHI', -1, 0x200, -1, 0, 0)
             + track(b, [([0, 1000], [(i, 0, 0), (i, 0, 1)]) for _ in range(3)], '3f')
             + track(b, [([0], [np.array([0, 0, 0, 1.0])]) for _ in range(3)], 'quat') + empty_track()
             + pack('3f', 0, 0, 0) for i in range(2)]
    b.array(0x2c, 2, b''.join(bones))
    return bytes(b.data)


def selftest():
    assert id_hash([0, 4, 5, FLY_STAND, FLY_RUN])
    model = _test_model()
    out = _repeat_stand(model, [0, 4, 5], 3, *struct.unpack_from('<I', model, 0x20), 2)
    n, ofs = struct.unpack_from('<II', out, 0x1C)
    assert [struct.unpack_from('<H', out, ofs + 64 * i)[0] for i in range(n)] == [0, 4, 5, FLY_STAND, FLY_RUN]
    _, bone_ofs = struct.unpack_from('<II', out, 0x2C)
    _, _, count, times, _, values = struct.unpack_from('<HhIIII', out, bone_ofs + BONE_SIZE + 16)
    entries = [struct.unpack_from('<II', out, values + 8 * k) for k in range(count)]
    assert count == 5 and entries[3] == entries[0] == entries[4]
    assert id_hash([0, 4, 5]) == id_hash([0, 4, 5])
    table = id_hash([0, 4, 5, FLY_STAND, FLY_RUN])
    for index, sid in enumerate([0, 4, 5, FLY_STAND, FLY_RUN]):
        slot, step = sid % len(table), 1
        while table[slot] != index:
            assert table[slot] != 0xFFFF
            slot, step = (slot + step * step) % len(table), step + 1


if __name__ == '__main__':
    selftest()
    print('ok')
