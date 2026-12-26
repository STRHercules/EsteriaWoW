"""Where a donor spawn goes on Esteria (route) and what the ground is there (Grids).

route: a place's Retail tile + (dx, dy) is a tile of the wrapped world atlas; the sea that owns the tile holds the spawn,
in that sea's own frame. The registry and the ownership rule are mod-seamless-ocean's, imported, never copied.
Grids: the server's own .map files (heights, holes, areas, water), a copy taken from the deployed data volume.
"""
import math
import os
import struct
import sys
from functools import lru_cache
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / "modules" / "mod-seamless-ocean" / "tools"))
import make_ocean_maps as mo  # noqa: E402
import make_places as mp  # noqa: E402

TILE = mo.TILE
GRIDS = Path(os.environ.get("WORLD_POPULATION_GRIDS", r"D:\EsteriaWork\terrain"))
PLACES = {p[0]: p for p in mp.ALL + mp.FOREVER}
SEAS = {s.map_id: s for s in mo.SEAS}
GARRISON = {tile for _x, tiles in mp.GARRISON_MAPS.values() for tile in [tiles]}  # Draenor tiles owned by that module


def tile_of(x: float, y: float) -> tuple[int, int]:
    """ADT tile (column, row) of a world position: Y falls along columns, X along rows."""
    return math.floor(32 - y / TILE), math.floor(32 - x / TILE)


@lru_cache(maxsize=None)
def tile_shift(place: str, column: int, row: int):
    """(sea map, x shift, y shift) for one Retail tile of a place, or None where Esteria shows no such tile."""
    _name, _wdt, gx, gy, w, h, dx, dy, tiles = PLACES[place]
    if tiles is not None and (column, row) not in {tuple(t) for t in tiles}:
        return None
    if not (gx - dx <= column < gx - dx + w and gy - dy <= row < gy - dy + h):
        return None
    sea = SEAS[mo.owner(column + dx, row + dy)]
    to = mo.target_tile(SEAS[1462], sea, (column + dx, row + dy))  # 1462's frame is the atlas itself (offset 0, 0)
    return sea.map_id, (row - to[1]) * TILE, (column - to[0]) * TILE


def route(place: str, x: float, y: float):
    """(map, x, y) on Esteria, or None outside the place's terrain. Z and orientation never change."""
    shift = tile_shift(place, *tile_of(x, y))
    return shift and (shift[0], x + shift[1], y + shift[2])


class Grid:
    def __init__(self, data: bytes):
        head = struct.unpack_from("<4s10I", data)
        if head[0] != b"MAPS" or head[1] != 9:
            raise ValueError("not a version 9 grid")
        _m, _v, _b, area, _as, height, _hs, liquid, _ls, holes, holes_size = head
        _f, flags, self.area = struct.unpack_from("<4sHH", data, area)
        self.areas = None if flags & 1 else np.frombuffer(data, "<u2", 256, area + 8).reshape(16, 16)
        _f, flags, self.base, top = struct.unpack_from("<4sIff", data, height)
        self.v9 = self.v8 = None
        if not flags & 1:
            kind, scale = ("<u2", 65535) if flags & 2 else ("u1", 255) if flags & 4 else ("<f4", 0)
            size = np.dtype(kind).itemsize
            v9 = np.frombuffer(data, kind, 129 * 129, height + 16).reshape(129, 129)
            v8 = np.frombuffer(data, kind, 128 * 128, height + 16 + 129 * 129 * size).reshape(128, 128)
            k = (top - self.base) / scale if scale else 1
            self.v9, self.v8 = (v9 * k + self.base, v8 * k + self.base) if scale else (v9, v8)
        self.holes = np.frombuffer(data, "<u2", 256, holes).reshape(16, 16) if holes_size else None
        self.water = None
        if liquid:
            _f, lf, _ll, self.liquid_type, ox, oy, w, h, level = struct.unpack_from("<4sBBHBBBBf", data, liquid)
            at = liquid + 16 + (0 if lf & 1 else 256 * 3)
            surface = np.full((129, 129), np.nan, "f4")
            surface[oy:oy + h, ox:ox + w] = level if lf & 2 else np.frombuffer(data, "<f4", w * h, at).reshape(h, w)
            self.water = surface


@lru_cache(maxsize=600)
def grid(map_id: int, row: int, column: int) -> Grid | None:
    path = GRIDS / f"{map_id:03}{row:02}{column:02}.map"
    return Grid(path.read_bytes()) if path.is_file() else None


def ground(map_id: int, x: float, y: float) -> tuple[float | None, float | None, int]:
    """(terrain height, water height, area) as GridTerrainData reads them; None where there is a hole or no data."""
    column, row = tile_of(x, y)
    g = grid(map_id, row, column)
    if g is None:
        return None, None, 0
    fx, fy = (128 * (32 - x / TILE)) % 128, (128 * (32 - y / TILE)) % 128
    i, j = int(fx), int(fy)
    area = g.area if g.areas is None else int(g.areas[i // 8, j // 8])
    water = None if g.water is None or math.isnan(g.water[i, j]) else float(g.water[i, j])
    if g.v9 is None:
        return float(g.base), water, area
    if g.holes is not None and g.holes[i // 8, j // 8] & 0x1111 << j % 8 // 2 & 0xF << i % 8 // 2 * 4:
        return None, water, area
    u, v = fx - i, fy - j
    a, b, c, d = (float(g.v9[i, j]), float(g.v9[i + 1, j]), float(g.v9[i, j + 1]), float(g.v9[i + 1, j + 1]))
    e = 2 * float(g.v8[i, j])
    if u + v < 1:
        z = (b - a) * u + (e - a - b) * v + a if u > v else (e - a - c) * u + (c - a) * v + a
    else:
        z = (b + d - e) * u + (d - b) * v + e - d if u > v else (d - c) * u + (c + d - e) * v + e - d
    return z, water, area
