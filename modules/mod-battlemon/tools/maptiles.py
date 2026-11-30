"""Read the server's extracted terrain tiles (data/maps/MMMXXYY.map, AzerothCore version 9): area ids, terrain heights,
liquid and holes, as numpy arrays on the 129 x 129 vertex grid. Mirrors src/server/game/Grids/GridTerrainData.cpp."""
import os
import struct

import numpy as np

GRID = 533.33333
RES = 128

NO_AREA, HEIGHT_NONE, HEIGHT_INT16, HEIGHT_INT8, FLIGHT_BOUNDS = 1, 1, 2, 4, 8
LIQ_NO_TYPE, LIQ_NO_HEIGHT = 1, 2
WATER, OCEAN, MAGMA, SLIME = 1, 2, 4, 8
HOLE_H = (0x1111, 0x2222, 0x4444, 0x8888)
HOLE_V = (0x000F, 0x00F0, 0x0F00, 0xF000)


class Tile:
    """One 533-yard grid. Index [i, j]: i follows world x, j world y, as the server's height lookup does."""

    def __init__(self, path, gx, gy):
        self.gx, self.gy = gx, gy
        data = open(path, 'rb').read()
        (magic, version, _build, area_off, _area_size, height_off, _height_size, liquid_off, _liquid_size,
         holes_off, holes_size) = struct.unpack_from('<4s10I', data)
        assert magic == b'MAPS' and version == 9, (path, magic, version)
        self.area = self._area(data, area_off)
        self.height = self._height(data, height_off)
        self.liquid_type, self.liquid_level = self._liquid(data, liquid_off)
        self.holes = np.frombuffer(data, '<u2', 256, holes_off).reshape(16, 16) if holes_size else None

    @staticmethod
    def _area(data, off):
        if not off:
            return np.zeros((16, 16), np.uint16)
        fourcc, flags, grid_area = struct.unpack_from('<4sHH', data, off)
        assert fourcc == b'AREA', fourcc
        if flags & NO_AREA:
            return np.full((16, 16), grid_area, np.uint16)
        return np.frombuffer(data, '<u2', 256, off + 8).reshape(16, 16).copy()

    @staticmethod
    def _height(data, off):
        if not off:
            return np.full((129, 129), -100000.0, np.float32)
        fourcc, flags, base, top = struct.unpack_from('<4sIff', data, off)
        assert fourcc == b'MHGT', fourcc
        p = off + 16
        if flags & HEIGHT_NONE:
            return np.full((129, 129), base, np.float32)
        if flags & HEIGHT_INT16:
            v9 = np.frombuffer(data, '<u2', 129 * 129, p).astype(np.float32) * ((top - base) / 65535) + base
        elif flags & HEIGHT_INT8:
            v9 = np.frombuffer(data, 'u1', 129 * 129, p).astype(np.float32) * ((top - base) / 255) + base
        else:
            v9 = np.frombuffer(data, '<f4', 129 * 129, p).astype(np.float32)
        return v9.reshape(129, 129)

    @staticmethod
    def _liquid(data, off):
        """Per-cell liquid flags (16 x 16) and the surface level per vertex (129 x 129, NaN where there is none)."""
        types = np.zeros((16, 16), np.uint8)
        level = np.full((129, 129), np.nan, np.float32)
        if not off:
            return types, level
        fourcc, flags, global_flags, _entry, off_x, off_y, width, height, global_level = struct.unpack_from(
            '<4sBBHBBBBf', data, off)
        assert fourcc == b'MLIQ', fourcc
        p = off + 16
        if flags & LIQ_NO_TYPE:
            types[:] = global_flags
        else:
            p += 512  # liquid entries (uint16 x 256): the type flags are enough here
            types = np.frombuffer(data, 'u1', 256, p).reshape(16, 16).copy()
            p += 256
        if flags & LIQ_NO_HEIGHT:
            level[:] = global_level
        else:
            grid = np.frombuffer(data, '<f4', width * height, p).reshape(height, width)
            # GridTerrainData::getLiquidLevel: row = x index - offsetY, column = y index - offsetX.
            level[off_y:off_y + height, off_x:off_x + width] = grid[:129 - off_y, :129 - off_x]
        return types, level

    def world(self, i, j):
        """World x, y of vertex (i, j)."""
        return (32 - self.gx - np.asarray(i) / RES) * GRID, (32 - self.gy - np.asarray(j) / RES) * GRID

    def hole(self, i, j):
        i, j = np.minimum(np.asarray(i), 127), np.minimum(np.asarray(j), 127)
        if self.holes is None:
            return np.zeros(np.shape(i), bool)
        cell = self.holes[i // 8, j // 8]
        return (cell & np.take(HOLE_H, (j % 8) // 2) & np.take(HOLE_V, (i % 8) // 2)) != 0


def tile_coords(x, y):
    """The (gx, gy) of the tile holding world x, y, and the fractional vertex index inside it."""
    fx, fy = RES * (32 - x / GRID), RES * (32 - y / GRID)
    gx, gy = int(fx // RES), int(fy // RES)
    return gx, gy, fx - gx * RES, fy - gy * RES


def tiles(maps_dir, map_id):
    """Every (gx, gy, path) of a map that has a tile file."""
    for name in sorted(os.listdir(maps_dir)):
        if name.endswith('.map') and len(name) == 11 and int(name[:3]) == map_id:
            yield int(name[3:5]), int(name[5:7]), os.path.join(maps_dir, name)
