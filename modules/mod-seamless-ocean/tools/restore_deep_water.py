"""Rebuild clipped ocean MAPS height sections using matching installed client ADTs.
Run after make_seabed.py with the same MAPS tar and matching Dev client.
The output directory must be new. Back up matching originals before replacing
only the emitted .map files on the stopped server. All non-height sections
and flight planes are preserved.
"""
import argparse
import struct
import tarfile
from pathlib import Path

import numpy as np

import make_ocean_maps as mo


def terrain(adt):
    outer = np.full((129, 129), np.nan, '<f4')
    inner = np.full((128, 128), np.nan, '<f4')
    for tag, offset, _ in mo.chunks(adt):
        if tag != 'MCNK':
            continue
        x, y = struct.unpack_from('<II', adt, offset + 12)
        base = struct.unpack_from('<f', adt, offset + 8 + 0x70)[0]
        vt = offset + struct.unpack_from('<I', adt, offset + 8 + 0x14)[0]
        if adt[vt:vt+4] != b'TVCM':
            raise ValueError('missing MCVT')
        z = base + np.frombuffer(adt, '<f4', 145, vt+8)
        rows = z[:136].reshape(8, 17)
        outer[y*8:y*8+8, x*8:x*8+9] = rows[:, :9]
        outer[y*8+8, x*8:x*8+9] = z[136:]
        inner[y*8:y*8+8, x*8:x*8+8] = rows[:, 9:]
    values = np.concatenate((outer.ravel(), inner.ravel()))
    if not np.isfinite(values).all() or values.min() < -10000:
        raise ValueError('invalid height grid')
    return values


def rebuild(path, output):
    cf = mo.lib.ClientFiles(mo.base.CLIENT_DATA, mo.HERE).open()
    frames = {s.map_id: s for s in mo.SEAS}
    frames.update({s.parent_id: s for s in mo.SEAS if s.parent_id is not None})
    mask = Path(__file__).resolve().parents[3] / 'src/server/game/Grids/OceanShelf.inc'
    shelf = np.array([list(line[1:-2].encode()) for line in mask.read_text().splitlines()])
    assert shelf.shape == (mo.HEIGHT * 8, mo.WRAP * 8)
    output.mkdir(exist_ok=False)
    with tarfile.open(path, 'r|*') as archive:
        for member in archive:
            name = Path(member.name)
            if name.suffix != '.map' or int(name.stem[:-4]) not in frames:
                continue
            mid = int(name.stem[:-4])
            sea = frames[mid]
            x, y = int(name.stem[-2:]), int(name.stem[-4:-2])
            col, row = (x + sea.offset[0])*8, (y + sea.offset[1])*8
            cells = shelf[np.ix_(np.arange(row-1, row+9) % shelf.shape[0], np.arange(col-1, col+9) % shelf.shape[1])]
            # Uppercase open-sea cells fully replace clipped depths. Native
            # and tapered cells need the same uncut floor on both peers.
            if not (cells >= ord('a')).any():
                continue
            data = bytearray(archive.extractfile(member).read())
            area, _, at, size = struct.unpack_from('<4I', data, 12)
            if not area or not at or struct.unpack_from('<f', data, at+8)[0] > -499.9:
                continue
            if not struct.unpack_from('<I', data, 28)[0]:
                continue
            folder = sea.directory if mid == sea.map_id else sea.parent_dir
            values = terrain(cf.read(f'{sea.folder(folder)}_{x}_{y}.adt'))
            flags, low, high = struct.unpack_from('<Iff', data, at+4)
            if values.min() >= -500:
                continue
            if flags & 1:
                old = np.full(values.size, low)
            else:
                old = np.frombuffer(data, '<u2' if flags & 2 else 'u1' if flags & 4 else '<f4',
                                    values.size, at+16).astype(float)
                if flags & 6:
                    old = low + old * ((high-low)/(65535 if flags & 2 else 255))
            if np.max(np.abs(np.maximum(values, -500)-np.maximum(old, -500))) > max(1, (high-low)/250):
                raise ValueError(f'client and server disagree on unclipped terrain in {name}')
            section = struct.pack('<4sIff', b'MHGT', flags & 8, values.min(), values.max()) + values.tobytes()
            if flags & 8:
                section += data[at+size-36:at+size]
            for field in (28, 36):
                offset = struct.unpack_from('<I', data, field)[0]
                if offset > at:
                    struct.pack_into('<I', data, field, offset + len(section) - size)
            struct.pack_into('<I', data, 24, len(section))
            (output/name.name).write_bytes(data[:at] + section + data[at+size:])


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('maps', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    rebuild(args.maps, args.output)
