"""Rebuild the shared sea-floor mask from a tar of installed server maps.
Include 000, 001, 571 and every seamless frame. Pass both OceanShelf.inc paths.
Reads the configured world DB to protect spawns and named teleports.
After baking run restore_deep_water.py on the same original archive to stage
unclipped server grids. Deploy them with the matching client and server builds.
"""
import argparse
import subprocess
import tarfile
import struct
from pathlib import Path

import numpy as np
import make_ocean_maps as mo


# AreaTable 5146 and descendants in the merged Cataclysm Eastern Kingdoms.
VASHJIR = [
    4815, 4953, 4955, 4961, 4962, 4963, 4966, 4967, 4968, 4971, 4974, 4975, 4977,
    5007, 5008, 5030, 5047, 5051, 5052, 5053, 5054, 5055, 5059, 5070, 5071, 5089,
    5100, 5101, 5102, 5103, 5107, 5134, 5135, 5144, 5145, 5146, 5173, 5710, 5711,
]


# Only unnamed water and generic ocean AreaTable entries may be filled.
# Unknown/new areas default to preserving their authored underwater content.
OPEN_WATER = [
    0, 207, 214, 308, 332, 457, 2317, 2318, 2319, 2320, 2321, 2322, 2323, 2324,
    2325, 2326, 2338, 2339, 2364, 2365, 2397, 2398, 2399, 2400, 2401, 2402,
    2403, 2477, 3455, 3479, 3979, 4258, 4630, 4785, 4823, 5096, 5979,
]


def content_cells(frames):
    # Protect the entire interpolation footprint even for offshore content
    # whose area ID is a generic ocean. Never silently bake without the DB.
    maps = ",".join(map(str, frames))
    sql = " UNION ALL ".join(
        f"SELECT map,position_x,position_y FROM {table} WHERE map IN ({maps}) AND position_z < -22"
        for table in ("creature", "gameobject", "game_tele"))
    result = subprocess.run(
        ["docker", "exec", "-i", mo.base.DB_CONTAINER, "sh", "-c",
         f'MYSQL_PWD="$MYSQL_ROOT_PASSWORD" mysql -uroot -N {mo.base.WORLD_DB}'],
        input=sql, capture_output=True, text=True, check=True)
    for line in result.stdout.splitlines():
        frame, x, y = line.split()
        col, row = frames[int(frame)].offset
        yield (int(((32 - float(y)/mo.TILE + col) % mo.WRAP) * 8),
               int(((32 - float(x)/mo.TILE + row) % mo.HEIGHT) * 8))


def bake(path):
    frames = {s.map_id: s for s in mo.SEAS}
    frames.update({s.parent_id: s for s in mo.SEAS if s.parent_id is not None})
    shape = (mo.HEIGHT * 8, mo.WRAP * 8)
    water = np.zeros(shape, bool)
    coast = np.zeros(shape, bool)
    protected = np.zeros(shape, bool)
    points = list(content_cells(frames))
    if not points:
        raise ValueError("No underwater world content returned. Check world database.")
    for col, row in points:
        protected[row, col] = True
    seen = set()
    with tarfile.open(path, "r|*") as archive:
        for member in archive:
            name = Path(member.name)
            if name.suffix != ".map":
                continue
            frame = int(name.stem[:-4])
            if frame not in frames:
                continue
            sea = frames[frame]
            x = int(name.stem[-2:]) + sea.offset[0]
            y = int(name.stem[-4:-2]) + sea.offset[1]
            if mo.owner(x, y) != sea.map_id:
                continue
            data = archive.extractfile(member).read()
            assert data[:4] == b"MAPS" and data[4] == 9
            at, _, liquid = struct.unpack_from("<3I", data, 20)
            # Include dry caves and both copies of the continent at the seam.
            area = struct.unpack_from("<I", data, 12)[0]
            if area:
                ids = (np.full((16, 16), struct.unpack_from("<H", data, area+6)[0])
                       if data[area+4] & 1 else np.frombuffer(data, "<u2", 256, area+8).reshape(16, 16))
                px, py = x % mo.WRAP * 8, y % mo.HEIGHT * 8
                protected[py:py+8, px:px+8] |= (~np.isin(ids, OPEN_WATER)).reshape(8, 2, 8, 2).any((1, 3))
            if not liquid or not at:
                continue
            seen.add(frame)
            x, y = x % mo.WRAP * 8, y % mo.HEIGHT * 8
            flags, kind = data[liquid+4:liquid+6]
            wet = np.full((16, 16), kind, np.uint8) if flags & 1 else np.frombuffer(
                data, np.uint8, 256, liquid+16+512).reshape(16, 16)
            # Only ocean chunks and their immediate submerged margins.
            mask = ((wet & 2) != 0).reshape(8, 2, 8, 2).any((1, 3))
            if not mask.any():
                continue
            water[y:y+8, x:x+8] |= mask
            mode, low, high = struct.unpack_from("<Iff", data, at+4)
            if high < -28:
                continue
            if mode & 1:
                heights = np.full((128, 128), low)
            else:
                dtype = "<u2" if mode & 2 else "u1" if mode & 4 else "<f4"
                heights = np.frombuffer(data, dtype, 129**2, at+16).reshape(129, 129)[:128, :128]
                if mode & 6:
                    heights = low + heights * ((high-low) / (65535 if mode & 2 else 255))
            coast[y:y+8, x:x+8] |= heights.reshape(8, 16, 8, 16).max((1, 3)) >= -28
    assert set(s.map_id for s in mo.SEAS) <= seen and water.sum() > 1000000
    # Toroidal chamfer distance, 66 2/3 yards per sample. Ease the shelf
    # down over ~600 yards instead of dropping to the extraction limit.
    dist = np.where(coast | ~water, 0., 10.).astype(np.float32)
    for _ in range(10):
        prev = dist
        for dx, dy in ((1, 0), (0, 1), (1, 1), (-1, 1)):
            for sign in (1, -1):
                dist = np.minimum(dist, np.roll(prev, (dx*sign, dy*sign), (0, 1)) + np.hypot(dx, dy))
    for axis in (0, 1):
        dist = (np.roll(dist, 1, axis) + 2*dist + np.roll(dist, -1, axis)) / 4
        water |= np.roll(water, 1, axis) | np.roll(water, -1, axis)
    samples = np.where(water, 65 + np.rint(dist*2.5), 46).astype(np.uint8)
    # Lowercase samples encode a separate transition from original terrain
    # (a) to full shelf (uppercase). Pad by two cells for interpolated edges.
    assert set(frames) <= seen, "missing continent or ocean map data"
    distance = np.where(protected, 0, 12).astype(np.uint8)
    for _ in range(12):
        for axis in (0, 1):
            distance = np.minimum(distance, 1 + np.minimum(np.roll(distance, 1, axis), np.roll(distance, -1, axis)))
    margin = (distance < 12) & water
    samples[margin] = ord("a") + np.maximum(distance[margin], 2) - 2
    # Any nonzero contribution from the four surrounding samples could
    # bury content. Check all nine for rounding at chunk boundaries.
    for col, row in points:
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                if samples[(row+dy) % shape[0], (col+dx) % shape[1]] not in (46, 97):
                    raise ValueError(f"Unsafe shelf near world content at atlas cell {col},{row}")
    print(len(points), "underwater locations checked,", margin.sum(), "protected or blending cells")
    print(len(seen), "frames,", water.sum(), "wet samples")
    return "".join('"' + row.tobytes().decode("ascii") + '",\n' for row in samples)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("maps", type=Path)
    parser.add_argument("targets", type=Path, nargs="+")
    args = parser.parse_args()
    text = bake(args.maps)
    for target in args.targets:
        target.write_bytes(text.encode("ascii"))
