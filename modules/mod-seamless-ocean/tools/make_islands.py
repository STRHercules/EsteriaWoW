"""Islands in the Western Sea: standalone island maps moved into sea map 1461 (Fading Island 907, Azzarfaire 909,
Risen Depths 1430, Experience Island 1405, The City of Karma 1412).

Every tile of the island map replaces a generated ocean tile of the sea map: terrain, water, doodads, buildings and
horizon silhouettes are the island map's own, shifted by whole tiles and raised so its sea lies at the sea maps' z 0.
The handoff rules stay valid, the tiles were the sea's before. The standalone maps are not touched.

Server files: Fading Island and Azzarfaire already had grids, collision (vmaps) and pathing (mmaps), which are shifted
the same way. The other three had none: theirs are extracted from the finished sea tiles (`extract`, needs docker).

The client patch sorts after every other Seamless patch and carries whole copies of Light, WorldMapArea,
WorldMapTransforms, md5translate.trs and Azeroth.wdl: rebuild it after make_test_map.py, make_sea_map_ui.py or
make_ocean_maps.py install.

  python make_islands.py client <stage dir>     # writes <stage>/client/<patch>.MPQ and <stage>/*.sql
  python make_islands.py extract <stage dir>    # <stage>/extract: server files of the maps without any
  python make_islands.py server <stage dir>     # writes <stage>/server
  python make_islands.py check <stage dir>      # verifies the staged files against the originals

<stage>/src must hold the server's maps/, vmaps/ and mmaps/ files of the shifted islands, <stage>/bin the server's
map_extractor, vmap4_extractor, vmap4_assembler and mmaps_generator.
"""
from __future__ import annotations

import math
import struct
import subprocess
import sys
from pathlib import Path
from typing import NamedTuple

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import make_ocean_maps as mo  # noqa: E402
from make_test_map import CLIENT_DATA, lib  # noqa: E402

TILE = mo.TILE
SEA = mo.SEAS[0]
PATCH_NAME = "Patch-" + "Z" * 31 + "SeamlessWestSeaIslands.MPQ"
TRS = "Textures\\Minimap\\md5translate.trs"
OCEAN = 2            # LiquidType of the generated sea
FLOOR = -515.0       # seabed of the generated ocean tiles
SEA_SNAP = 0.75      # island water within this of its sea level is sea
NO_WATER = -500.0    # the extractor's height for vertices without liquid
LIGHT_UNIT = 36.0    # Light.dbc stores yards * 36


class Island(NamedTuple):
    map_id: int
    directory: str
    src: tuple[int, int]     # first tile (x, y) on its own map
    size: tuple[int, int]
    dst: tuple[int, int]     # first tile on the sea map
    sea_level: float
    id_base: int             # added to doodad / building unique ids, clear of every continent's
    light: tuple[float, float, float, float] | None  # map-wide light: centre tile x, y (own map), falloff in tiles
    taper: float = 1.0       # width in tiles of the slope to the ocean floor; 0: the land runs up to the tile's edge
    shore: bool = False      # generate a ring of shore tiles around it
    extract: bool = False    # server files come from `extract`, not from <stage>/src

    @property
    def dt(self) -> tuple[int, int]:
        return self.dst[0] - self.src[0], self.dst[1] - self.src[1]

    @property
    def dz(self) -> float:
        return -self.sea_level

    def tiles(self):
        return [(self.src[0] + i, self.src[1] + j) for j in range(self.size[1]) for i in range(self.size[0])]

    def to(self, t):
        return t[0] + self.dt[0], t[1] + self.dt[1]

    def world(self, x: float, y: float) -> tuple[float, float]:
        return x - self.dt[1] * TILE, y - self.dt[0] * TILE

    def depth(self, z, tx, ty):
        """Height z (already raised) at sea-map tile coordinates, sloped to the ocean floor over the outer tile so
        the seabed meets the generated ocean without a gap."""
        if not self.taper:
            return z
        if self.extract:  # an abyss deeper than the ocean floor is cut off; nothing stands down there
            z = np.maximum(z, FLOOR)
        d = np.minimum(np.minimum(tx - self.dst[0], self.dst[0] + self.size[0] - tx),
                       np.minimum(ty - self.dst[1], self.dst[1] + self.size[1] - ty))
        s = np.clip(d / self.taper, 0.0, 1.0)
        return FLOOR + (z - FLOOR) * (s * s * (3 - 2 * s))


# In order of sea-map rows (merge_trees splits between them). Moved off EK's east coast 2026-12-12 (ISLANDS_HANDOFF.md
# "Final mock-up"); the first placement (west of EK, now the Central Sea's side) was x5 y8, x4 y24, x5 y38, x6 y48, x12 y50.
ISLANDS = [
    Island(907, "AzzarArchipelago", (33, 22), (13, 12), (49, 2), -8.6, 50_000_000, (39.5, 28.5, 4.3, 5.8)),
    Island(909, "Azzarfaire", (50, 31), (9, 8), (53, 29), -8.7, 51_000_000, (54.5, 35.0, 2.6, 3.9)),
    Island(1405, "expisland", (28, 19), (4, 3), (53, 38), 0.0, 53_000_000, None, taper=0.4, extract=True),
    Island(1430, "RisenDepths", (28, 28), (9, 9), (53, 46), 1.0, 52_000_000, None, extract=True),
    Island(1412, "TheCityofKarma", (10, 10), (1, 1), (47, 60), -0.45, 54_000_000, None, taper=0, shore=True, extract=True),
]
TELES = {907: [2340], 909: [2375, 2381, 2385], 1430: [2006], 1405: [2000], 1412: [2003]}  # game_tele ids


def folder(d: str) -> str:
    return f"World\\Maps\\{d}\\{d}"


def shore_tiles(isl: Island) -> list[tuple[int, int]]:
    x, y = isl.dst
    return [(x + i, y + j) for j in (-1, 0, 1) for i in (-1, 0, 1) if i or j] if isl.shore else []


# ---------------------------------------------------------------- client terrain

# Outer (9x9) and inner (8x8) vertex offsets inside a chunk, in MCVT order, as fractions of a chunk.
VX = np.array([(c + (0.5 if r % 2 else 0)) / 8 for r in range(17) for c in range(8 if r % 2 else 9)])
VY = np.array([(r / 2) / 8 for r in range(17) for c in range(8 if r % 2 else 9)])


class Sizes:
    """World size of a placed doodad, the client's measure for its fade class (CMapDoodadDef::UpdateBounds)."""

    def __init__(self, cf):
        self.cf, self.half, self.missing = cf, {}, set()

    def extent(self, name: str, rot, scale: float) -> float:
        key = name.lower()
        if key not in self.half:
            data = self.cf.read(key.rsplit(".", 1)[0] + ".m2")
            at = 8 if data and data[:4] == b"MD21" else 0
            if not data or data[at:at + 4] != b"MD20":
                self.missing.add(key)
                self.half[key] = None
            else:
                b = np.array(struct.unpack_from("<6f", data, at + 0xA0))
                self.half[key] = (b[3:] - b[:3])
        size = self.half[key]
        if size is None:
            return 0.0
        rx, ry, rz = (math.radians(v) for v in (rot[2], rot[0], rot[1]))
        cx, sx, cy, sy, cz, sz = (f(v) for v in (rx, ry, rz) for f in (math.cos, math.sin))
        m = (np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]]) @ np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]])
             @ np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]]))
        return float((np.abs(m) @ size).max() * scale)


def snap(isl: Island, h: float) -> float:
    return 0.0 if h == 0.0 or abs(h - isl.sea_level) < SEA_SNAP else h + isl.dz  # exactly 0: vertex not in use


def move_water(isl: Island, adt: bytes, out: bytearray, base: int) -> None:
    """MH2O: sea becomes ocean at z 0, everything else is raised. Instances may share data: each is moved once."""
    done: set[int] = set()
    for k in range(256):
        inst, count, _attr = struct.unpack_from("<3I", adt, base + k * 12)
        for j in range(count):
            at = base + inst + j * 24
            if at in done:
                continue
            done.add(at)
            kind, fmt, lo, hi, _x, _y, w, h, _mask, verts = struct.unpack_from("<HHff4BII", adt, at)
            if kind in (1, 5) and abs(lo - isl.sea_level) < SEA_SNAP and abs(hi - isl.sea_level) < SEA_SNAP:
                kind = OCEAN
            struct.pack_into("<HHff", out, at, kind, fmt, snap(isl, lo), snap(isl, hi))
            if fmt in (0, 1) and verts and base + verts not in done:
                done.add(base + verts)
                n = (w + 1) * (h + 1)
                old = struct.unpack_from(f"<{n}f", adt, base + verts)
                struct.pack_into(f"<{n}f", out, base + verts, *(snap(isl, v) for v in old))


def placed_z(isl: Island, pos) -> float:
    """New height of an object at ADT position (x, height, z): seabed objects follow the sloped outer tile."""
    z = pos[1] + isl.dz
    if z > -60.0:
        return z
    return float(isl.depth(z, pos[0] / TILE + isl.dt[0], pos[2] / TILE + isl.dt[1]))


SUBCHUNKS = (0x14, 0x18, 0x1C, 0x20, 0x24, 0x2C, 0x58, 0x60, 0x74, 0x78)  # MCNK header fields holding offsets


def splice(chunk: bytes, field: int, content: bytes) -> bytes:
    """MCNK with the data of one subchunk replaced."""
    ofs = struct.unpack_from("<I", chunk, 8 + field)[0]
    old = struct.unpack_from("<I", chunk, ofs + 4)[0]
    out = bytearray(chunk[:ofs + 4] + struct.pack("<I", len(content)) + content + chunk[ofs + 8 + old:])
    for f in SUBCHUNKS:
        at = struct.unpack_from("<I", chunk, 8 + f)[0]
        if at > ofs:
            struct.pack_into("<I", out, 8 + f, at + len(content) - old)
    struct.pack_into("<I", out, 4, len(out) - 8)
    return bytes(out)


def assemble(adt: bytes, replace: dict[str, bytes], cells: list[bytes]) -> bytes:
    """The ADT with other top-level chunk data and MCNKs; MHDR and MCIN are brought up to date."""
    out, moved, index = bytearray(), {}, []
    for tag, o, s in mo.chunks(adt):
        moved[o] = len(out)
        if tag == "MCNK":
            cell = cells[len(index)]
            index.append((len(out), len(cell)))
            out += cell
        else:
            data = replace.get(tag, adt[o + 8:o + 8 + s])
            out += adt[o:o + 4] + struct.pack("<I", len(data)) + data
    assert len(index) == len(cells) == 256
    head = next(o for t, o, _s in mo.chunks(adt) if t == "MHDR") + 8
    for f in range(4, 48, 4):
        at = struct.unpack_from("<I", adt, head + f)[0]
        if at:
            struct.pack_into("<I", out, head + f, moved[head + at] - head)
    mcin = moved[next(o for t, o, _s in mo.chunks(adt) if t == "MCIN")] + 8
    for i, where in enumerate(index):
        struct.pack_into("<2I", out, mcin + i * 16, *where)
    return bytes(out)


def big_alpha(wdt: bytes) -> bool:
    return bool(next(struct.unpack_from("<I", wdt, o + 8)[0] for t, o, _s in mo.chunks(wdt) if t == "MPHD") & 4)


def widen_alpha(adt: bytes) -> bytes:
    """4-bit texture masks to 8 bits. The sea map's WDT sets MPHD 0x4 (big alpha), so the client reads 4096 bytes."""
    cells = []
    for tag, o, s in mo.chunks(adt):
        if tag != "MCNK":
            continue
        c = adt[o:o + 8 + s]
        assert struct.unpack_from("<I", c, 8)[0] & 0x8000  # 64x64 values; without it the last row and column are copies
        layers = struct.unpack_from("<I", c, 8 + 0xC)[0]
        if layers > 1:
            al, ly = (struct.unpack_from("<I", c, 8 + f)[0] for f in (0x24, 0x1C))
            assert c[al:al + 8] == b"LACM" + struct.pack("<I", 2048 * (layers - 1)), "not 4-bit masks"
            raw = np.frombuffer(c, "u1", 2048 * (layers - 1), al + 8)
            wide = np.stack([raw & 15, raw >> 4], 1).reshape(-1) * 17
            c = bytearray(splice(c, 0x24, wide.astype("u1").tobytes()))
            struct.pack_into("<I", c, 8 + 0x28, len(wide) + 8)
            for k in range(1, layers):
                flags, ofs = struct.unpack_from("<2I", c, ly + 8 + k * 16 + 4)
                assert flags & 0x300 == 0x100 and ofs == 2048 * (k - 1)
                struct.pack_into("<I", c, ly + 8 + k * 16 + 8, ofs * 2)
        cells.append(bytes(c))
    return assemble(adt, {}, cells)


# Seabed of a generated shore by distance from the land's edge, in tiles.
SHORE = np.array([(0, 3), (0.08, 3.5), (0.16, 2), (0.2, 0), (0.25, -4), (0.33, -13), (0.43, -34), (0.56, -90),
                  (0.7, -190), (0.85, -370), (0.95, -485), (1.0, FLOOR)])
SAND = b"tileset/expansion06/7xp_felsand02_512.blp"  # Karma's own ground along its edges


def smooth(t):
    t = np.clip(t, 0.0, 1.0)
    return t * t * (3 - 2 * t)


class Shore:
    """Ground around a one-tile island cut off at its edges: a beach and seabed profile, relaxed against the island's
    own edge so every slope and cliff rounds off into it. Heights on a 3x3-tile grid that has every terrain vertex."""

    STEPS = 256  # grid cells per tile: outer vertices are 2 apart, inner ones lie between

    def __init__(self, isl: Island, v9: np.ndarray):
        self.x, self.y, n = *isl.dst, self.STEPS
        at = np.arange(3 * n + 1) / n - 1
        x, y = np.meshgrid(at, at)
        self.d = np.hypot(x - np.clip(x, 0, 1), y - np.clip(y, 0, 1))
        rim = np.concatenate([v9[0, :-1], v9[:-1, 128], v9[128, :0:-1], v9[:0:-1, 0]])  # clockwise from north-west
        k = np.arange(512)
        w = np.exp(-0.5 * (np.minimum(k, 512 - k) / 24.0) ** 2)
        soft = np.real(np.fft.ifft(np.fft.fft(rim) * np.fft.fft(w / w.sum())))
        cx, cy = np.clip(x, 0, 1), np.clip(y, 0, 1)
        u = np.where(cy <= 0, cx, np.where(cx >= 1, 1 + cy, np.where(cy >= 1, 3 - cx, 4 - cy))) * 128
        angle = np.arctan2(y - 0.5, x - 0.5)
        bays = 0.5 * np.sin(5 * angle + 1) + 0.3 * np.sin(9 * angle + 4) + 0.2 * np.sin(16 * angle)
        coast = self.d * (1 + 0.8 * np.clip(6 * self.d * (1 - self.d), 0, 1) * bays)
        z = np.minimum(np.interp(coast, *SHORE.T), np.interp(u, np.arange(513), np.append(soft, soft[0])) + 3)
        fine = np.arange(n + 1) / 2
        rows = np.stack([np.interp(fine, np.arange(129), r) for r in v9])
        z[n:2 * n + 1, n:2 * n + 1] = np.stack([np.interp(fine, np.arange(129), c) for c in rows.T], 1)
        free = (self.d > 0) & (self.d < 1) & (np.abs(x - 0.5) < 1.5) & (np.abs(y - 0.5) < 1.5)
        for _ in range(500):
            z[1:-1, 1:-1] = np.where(free[1:-1, 1:-1], (z[:-2, 1:-1] + z[2:, 1:-1] + z[1:-1, :-2] + z[1:-1, 2:]) / 4,
                                     z[1:-1, 1:-1])
        self.z = z

    def height(self, tx, ty):
        """Height, and distance from the land in tiles, at sea-map tile coordinates."""
        n, top = self.STEPS, 3 * self.STEPS
        u, v = np.broadcast_arrays((np.asarray(tx, float) - self.x + 1) * n, (np.asarray(ty, float) - self.y + 1) * n)
        u, v = np.clip(u, 0, top), np.clip(v, 0, top)
        i, j = np.minimum(u.astype(int), top - 1), np.minimum(v.astype(int), top - 1)
        a, b, z = u - i, v - j, self.z
        low, high = z[j, i] * (1 - a) + z[j, i + 1] * a, z[j + 1, i] * (1 - a) + z[j + 1, i + 1] * a
        return low * (1 - b) + high * b, self.d[np.rint(v).astype(int), np.rint(u).astype(int)]


def shade_sea(adt: bytes) -> bytes:
    """Sets the sea's stored depths, which pick its colour, from the ground below: 255, the generated ocean's value,
    from 15 yards down, fading towards the beach. Karma's own depths made its deep water pale up to the tile's edge."""
    v9 = outer_heights(adt)
    water = bytearray(next(adt[o + 8:o + 8 + s] for t, o, s in mo.chunks(adt) if t == "MH2O"))
    for k in range(256):
        first, count, _attr = struct.unpack_from("<3I", water, k * 12)
        for at in range(first, first + count * 24, 24):
            kind, _fmt, lo, hi, x, y, w, h = struct.unpack_from("<HHff4B", water, at)
            if kind != OCEAN or lo != 0 or hi != 0:
                continue
            x, y = k % 16 * 8 + x, k // 16 * 8 + y
            depth = np.clip(-v9[y:y + h + 1, x:x + w + 1] / 15.0, 0, 1) * 255
            struct.pack_into("<H", water, at + 2, 2)  # flat at sea level: depths only
            struct.pack_into("<I", water, at + 20, len(water))
            water += np.rint(depth).astype("u1").tobytes()
    cells = [adt[o:o + 8 + s] for t, o, s in mo.chunks(adt) if t == "MCNK"]
    return assemble(adt, {"MH2O": bytes(water) + bytes(-len(water) % 4)}, cells)


def shore_adt(shore: Shore, template: bytes, land: bytes, at: tuple[int, int]) -> bytes:
    """A generated ocean tile with the shore's ground and normals, the land's sand and, close by, the land's area."""
    areas = {struct.unpack_from("<2I", land, o + 12): struct.unpack_from("<I", land, o + 8 + 0x34)[0]
             for t, o, _s in mo.chunks(land) if t == "MCNK"}
    cells = []
    for tag, o, s in mo.chunks(template):
        if tag != "MCNK":
            continue
        c = template[o:o + 8 + s]
        ix, iy, layers = struct.unpack_from("<3I", c, 12)
        assert layers == 1
        px, py = at[0] + (ix + VX) / 16, at[1] + (iy + VY) / 16
        z, d = shore.height(px, py)
        e = 1 / 256
        slope = [(shore.height(px + i * e, py + j * e)[0] - shore.height(px - i * e, py - j * e)[0]) / (2 * e * TILE)
                 for i, j in ((0, 1), (1, 0))]  # world x falls with tile y, world y with tile x
        normal = np.stack([*slope, np.ones(145)], 1)
        normal = np.rint(127 * normal / np.linalg.norm(normal, axis=1)[:, None]).astype("i1")
        grid = (np.arange(64) + 0.5) / 1024
        deep = shore.height(at[0] + ix / 16 + grid[None, :], at[1] + iy / 16 + grid[:, None])[0]
        sand = np.rint(255 * smooth((deep + 220) / 160)).astype("u1").tobytes()
        ly = struct.unpack_from("<I", c, 8 + 0x1C)[0]
        c = splice(c, 0x24, sand)
        c = bytearray(splice(c, 0x1C, c[ly + 8:ly + 24] + struct.pack("<4I", 1, 0x100, 0, 0xFFFFFFFF)))
        vt, nr = (struct.unpack_from("<I", c, 8 + f)[0] + 8 for f in (0x14, 0x18))
        struct.pack_into("<145f", c, vt, *(z - z[0]))
        c[nr:nr + 435] = normal.tobytes()
        struct.pack_into("<I", c, 8 + 0xC, 2)
        struct.pack_into("<I", c, 8 + 0x28, 4096 + 8)
        if d.min() < 0.35:
            near = [min(max((a - b) * 16 + k, 0), 15) for a, b, k in ((at[0], shore.x, ix), (at[1], shore.y, iy))]
            struct.pack_into("<I", c, 8 + 0x34, areas[tuple(near)])
        struct.pack_into("<3f", c, 8 + 0x68, *mo.chunk_position(*at, ix, iy), z[0])
        cells.append(bytes(c))
    dirt = next(template[o + 8:o + 8 + s] for t, o, s in mo.chunks(template) if t == "MTEX").split(b"\0")[0]
    return assemble(template, {"MTEX": dirt + b"\0" + SAND + b"\0"}, cells)


def move_adt(isl: Island, adt: bytes, tile: tuple[int, int], sizes: Sizes) -> bytes:
    out = bytearray(adt)
    (dx, dy), (tx, ty) = isl.dt, isl.to(tile)
    top = {t: (o + 8, s) for t, o, s in mo.chunks(adt) if t != "MCNK"}
    if "MFBO" in top:  # the generated ocean's flight bounds, which allow any height
        struct.pack_into("<18h", out, top["MFBO"][0], *[3000] * 9, *[-3000] * 9)

    names, o = {}, top["MMDX"][0]
    for i in range(top["MMID"][1] // 4):
        at = o + struct.unpack_from("<I", adt, top["MMID"][0] + i * 4)[0]
        names[i] = adt[at:adt.index(b"\0", at)].decode("latin-1")
    extent = []
    for k in range(top["MDDF"][1] // 36):
        at = top["MDDF"][0] + k * 36
        name, uid, *pr, scale, _f = struct.unpack_from("<II6fHH", adt, at)
        extent.append(sizes.extent(names[name], pr[3:], scale / 1024.0))
        struct.pack_into("<I3f", out, at + 4, uid + isl.id_base, pr[0] + dx * TILE, placed_z(isl, pr), pr[2] + dy * TILE)
    for k in range(top["MODF"][1] // 64):
        at = top["MODF"][0] + k * 64
        uid, *v = struct.unpack_from("<I12f", adt, at + 4)
        z = placed_z(isl, v)
        shift = (dx * TILE, z - v[1], dy * TILE)
        v[0:3] = [a + b for a, b in zip(v[0:3], shift)]
        v[6:12] = [a + b for a, b in zip(v[6:12], shift * 2)]
        struct.pack_into("<I12f", out, at + 4, uid + isl.id_base, *v)
    if "MH2O" in top:
        move_water(isl, adt, out, top["MH2O"][0])

    count = 0
    for tag, o, _s in mo.chunks(adt):
        if tag != "MCNK":
            continue
        h = o + 8
        flags, ix, iy = struct.unpack_from("<3I", adt, h)
        wx, wy, wz = struct.unpack_from("<3f", adt, h + 0x68)
        expect = mo.chunk_position(*tile, ix, iy)
        assert abs(wx - expect[0]) < 0.1 and abs(wy - expect[1]) < 0.1, (tile, ix, iy, wx, wy, expect)
        assert struct.unpack_from("<I", adt, h + 0x5C)[0] == 0, "sound emitters are not handled"
        vt = o + struct.unpack_from("<I", adt, h + 0x14)[0]
        assert adt[vt:vt + 4] == b"TVCM"
        z = np.frombuffer(adt, "<f4", 145, vt + 8).astype(np.float64) + wz + isl.dz
        z = isl.depth(z, tx + (ix + VX) / 16, ty + (iy + VY) / 16)
        base = wz + isl.dz
        struct.pack_into("<3f", out, h + 0x68, *mo.chunk_position(tx, ty, ix, iy), base)
        struct.pack_into("<145f", out, vt + 8, *(z - base))
        if flags & 2 and z.max() < -20.0:  # impassable wall around the old map, now open sea
            struct.pack_into("<I", out, h, flags & ~2)
        # The sea map's WDT says doodad references are sorted by size (MPHD 0x8); the island maps' are not.
        n, ofs = struct.unpack_from("<I", adt, h + 0x10)[0], o + struct.unpack_from("<I", adt, h + 0x20)[0]
        if n:
            assert adt[ofs:ofs + 4] == b"FRCM"
            refs = sorted(struct.unpack_from(f"<{n}I", adt, ofs + 8), key=lambda r: -extent[r])
            struct.pack_into(f"<{n}I", out, ofs + 8, *refs)
        count += 1
    assert count == 256, count
    return bytes(out)


def add_horizon(isl: Island, wdl: bytearray, own: bytes) -> int:
    """Copies the island's low-detail tiles (those with land) into the sea's frame. Returns their number."""
    maof = lambda b: next(o for t, o, _s in mo.chunks(bytes(b)) if t == "MAOF") + 8  # noqa: E731
    src, dst, n = maof(own), maof(wdl), 0
    for (x, y) in isl.tiles():
        at = struct.unpack_from("<I", own, src + (y * 64 + x) * 4)[0]
        if not at:
            continue
        assert own[at:at + 4] == b"ERAM", (x, y)
        heights = np.frombuffer(own, "<i2", 545, at + 8) + round(isl.dz)
        if heights.max() <= 0:
            continue
        tx, ty = isl.to((x, y))
        struct.pack_into("<I", wdl, dst + (ty * 64 + tx) * 4, len(wdl))
        size = struct.unpack_from("<I", own, at + 4)[0]
        wdl += own[at:at + 8] + heights.astype("<i2").tobytes() + own[at + 8 + 1090:at + 8 + size]
        nxt = at + 8 + size
        # The client reads the next chunk header after MARE, so always write one.
        wdl += own[nxt:nxt + 40] if own[nxt:nxt + 4] == b"OHAM" else b"OHAM" + struct.pack("<I", 32) + bytes(32)
        n += 1
    return n


def add_shore_horizon(isl: Island, wdl: bytearray, shore: Shore) -> int:
    """Low-detail tiles of the shore that rise above the sea."""
    dst, n = next(o for t, o, _s in mo.chunks(bytes(wdl)) if t == "MAOF") + 8, 0
    for (tx, ty) in shore_tiles(isl):
        grids = (np.arange(17) / 16, (np.arange(16) + 0.5) / 16)
        z = np.concatenate([shore.height(tx + g[None, :], ty + g[:, None])[0].reshape(-1) for g in grids])
        if z.max() <= 0.5:
            continue
        struct.pack_into("<I", wdl, dst + (ty * 64 + tx) * 4, len(wdl))
        wdl += b"ERAM" + struct.pack("<I", 1090) + np.rint(z).astype("<i2").tobytes()
        wdl += b"OHAM" + struct.pack("<I", 32) + bytes(32)
        n += 1
    return n


def move_lights(db: lib.Dbc) -> list[list[int]]:
    """The sea is lit with Eastern Kingdoms' lights, so the islands' lights become positional lights of map 0. The
    map-wide light turns into one around the island; lights placed off the island's tiles (leftovers) are dropped."""
    rows, next_id = [], max(r[0] for r in db.rows) + 1
    for isl in ISLANDS:
        for r in [r for r in db.rows if r[1] == isl.map_id]:
            x, y, z, start, end = (lib.u2f(v) for v in r[2:7])
            if x == y == z == 0:
                if not isl.light:  # Risen Depths: its light 10002 covers the whole island already
                    continue
                cx, cy, r0, r1 = isl.light
                x, y, z, start, end = (v * TILE * LIGHT_UNIT for v in (cx, 0.0, cy, r0, r1))
            elif (math.floor(x / LIGHT_UNIT / TILE), math.floor(z / LIGHT_UNIT / TILE)) not in isl.tiles():
                continue
            pos = (x + isl.dt[0] * TILE * LIGHT_UNIT, y + isl.dz * LIGHT_UNIT, z + isl.dt[1] * TILE * LIGHT_UNIT)
            rows.append([next_id, SEA.parent_id] + [lib.f2u(v) for v in (*pos, start, end)] + list(r[7:]))
            next_id += 1
    db.rows.extend(rows)
    return rows


def move_zone_maps(areas: lib.Dbc, transforms: lib.Dbc) -> None:
    """Zone maps follow the island. The sea places its tiles on the continents' drawings in small blocks with their
    own offsets; a zone map needs one offset for all of it, so its region gets a row ahead of the blocks."""
    new = []
    for isl in ISLANDS:
        rects = []
        centre = (isl.dst[0] + isl.size[0] / 2, isl.dst[1] + isl.size[1] / 2)
        cx, cy = (32 - centre[1]) * TILE, (32 - centre[0]) * TILE
        block = next(r for r in transforms.rows if r[1] == SEA.map_id and lib.u2f(r[2]) <= cx <= lib.u2f(r[4])
                     and lib.u2f(r[3]) <= cy <= lib.u2f(r[5]))
        for r in (r for r in areas.rows if r[1] == isl.map_id):
            left, right, top, bottom = (lib.u2f(v) for v in r[4:8])
            (top, left), (bottom, right) = isl.world(top, left), isl.world(bottom, right)
            r[1] = SEA.map_id
            r[4:8] = [lib.f2u(v) for v in (left, right, top, bottom)]
            r[8] = block[6]  # displayed on the continent the sea block belongs to
            rects.append((bottom, right, top, left))
        x1, y1 = (32 - isl.dst[1]) * TILE, (32 - isl.dst[0]) * TILE
        rects.append((x1 - isl.size[1] * TILE, y1 - isl.size[0] * TILE, x1, y1))
        lo = [min(r[i] for r in rects) for i in (0, 1)]
        hi = [max(r[i] for r in rects) for i in (2, 3)]
        new.append([0, SEA.map_id] + [lib.f2u(v) for v in (*lo, *hi)] + list(block[6:]))
    first = next(i for i, r in enumerate(transforms.rows) if r[1] == SEA.map_id)
    start = transforms.rows[first][0]
    transforms.rows[first:first] = new
    for i, r in enumerate(transforms.rows[first:]):  # ids stay ascending; nothing refers to them
        r[0] = start + i


def minimap(trs: bytes) -> tuple[bytes, int]:
    """Points the sea's minimap entries under the islands at the island maps' own images."""
    lines = trs.decode("latin-1").split("\r\n")
    names = {k.lower(): v for k, _t, v in (ln.partition("\t") for ln in lines) if v}
    want = {}
    for isl in ISLANDS:
        for t in isl.tiles():
            image = names.get(f"{isl.directory}\\map{t[0]}_{t[1]:02d}.blp".lower())
            if image:
                x, y = isl.to(t)
                want[f"{SEA.directory}\\map{x}_{y:02d}.blp".lower()] = image
    seen = 0
    for i, ln in enumerate(lines):
        key = ln.partition("\t")[0].lower()
        if key in want:
            lines[i] = ln.partition("\t")[0] + "\t" + want[key]
            seen += 1
    assert seen == len(want), (seen, len(want))
    return "\r\n".join(lines).encode("latin-1"), seen


def client_files() -> lib.ClientFiles:
    cf = lib.ClientFiles(CLIENT_DATA, HERE)
    cf.archives = [a for a in cf.archives if a.name.lower() != PATCH_NAME.lower()]
    return cf.open()


def build_client(stage: Path) -> None:
    cf = client_files()
    sizes = Sizes(cf)
    files: dict[str, bytes] = {}
    plan = mo.plan_tiles(SEA, mo.parent_tiles(cf.read(folder(SEA.parent_dir) + ".wdt")), mo.tile_classifier(SEA, cf))
    template = cf.read(f"{folder(SEA.template_dir)}_{SEA.template[0]}_{SEA.template[1]}.adt")
    used, shores = set(), {}
    for isl in ISLANDS:
        wdt = cf.read(folder(isl.directory) + ".wdt")
        assert mo.parent_tiles(wdt) == set(isl.tiles()), isl.map_id
        for t in isl.tiles():
            x, y = isl.to(t)
            assert plan.get((x, y)) == "ocean" and (x, y) not in used, ("tile is not free ocean", isl.map_id, x, y)
            used.add((x, y))
            adt = cf.read(f"{folder(isl.directory)}_{t[0]}_{t[1]}.adt")
            files[f"{folder(SEA.directory)}_{x}_{y}.adt"] = move_adt(
                isl, adt if big_alpha(wdt) else widen_alpha(adt), t, sizes)
        for x, y in shore_tiles(isl):
            assert plan.get((x, y)) == "ocean" and (x, y) not in used, ("shore is not free ocean", isl.map_id, x, y)
            used.add((x, y))
            land = files[f"{folder(SEA.directory)}_{isl.dst[0]}_{isl.dst[1]}.adt"]
            shores[isl] = shores.get(isl) or Shore(isl, outer_heights(land))
            files[f"{folder(SEA.directory)}_{x}_{y}.adt"] = shade_sea(shore_adt(shores[isl], template, land, (x, y)))
        if isl.shore:
            name = f"{folder(SEA.directory)}_{isl.dst[0]}_{isl.dst[1]}.adt"
            files[name] = shade_sea(files[name])
    print(f"{len(used)} tiles moved; doodad models without readable bounds (sorted last): {len(sizes.missing)}")

    for d in (SEA.parent_dir, SEA.directory):  # whichever of the pair loads first draws the horizon
        wdl = bytearray(cf.read(folder(d) + ".wdl"))
        n = [add_horizon(isl, wdl, cf.read(folder(isl.directory) + ".wdl")) for isl in ISLANDS]
        n += [add_shore_horizon(isl, wdl, s) for isl, s in shores.items()]
        files[folder(d) + ".wdl"] = bytes(wdl)
    print(f"horizon tiles: {n}")

    dbc = lambda n: lib.Dbc(cf.read(f"DBFilesClient\\{n}.dbc"))  # noqa: E731
    light, areas, transforms = dbc("Light"), dbc("WorldMapArea"), dbc("WorldMapTransforms")
    print(f"lights: {[(r[0], [round(lib.u2f(v) / LIGHT_UNIT / TILE, 2) for v in r[2:7]]) for r in move_lights(light)]}")
    move_zone_maps(areas, transforms)
    for n, db in (("Light", light), ("WorldMapArea", areas), ("WorldMapTransforms", transforms)):
        files[f"DBFilesClient\\{n}.dbc"] = db.to_bytes()
    files[TRS], images = minimap(cf.read(TRS))
    print(f"minimap images: {images}")

    out = stage / "client" / PATCH_NAME
    out.parent.mkdir(parents=True, exist_ok=True)
    out.unlink(missing_ok=True)
    storm = lib.storm()
    storm.create_archive(out, files, compress=True)
    handle = lib.open_ro(out)
    for name, data in files.items():
        assert storm.read(handle, name) == data, f"read-back failed: {name}"
    print(f"{out}: {len(files)} files, {out.stat().st_size / 1e6:.0f} MB")


# ---------------------------------------------------------------- server

def move_grid(isl: Island, data: bytes, tile: tuple[int, int]) -> bytes:
    """Server .map grid: area, heights, liquid and holes sections; the heights are written as plain floats."""
    magic, version, build, *ofs = struct.unpack_from("<3I8I", data)
    assert magic == 0x5350414D and version == 9, (hex(magic), version)
    area, height, liquid, holes = (data[ofs[i]:ofs[i] + ofs[i + 1]] for i in (0, 2, 4, 6))
    tx, ty = isl.to(tile)

    _cc, flags, lo, hi = struct.unpack_from("<2I2f", height)
    assert not flags & 0x8, "flight bounds are not handled"
    if flags & 1:
        v9, v8 = np.full((129, 129), lo), np.full((128, 128), lo)
    else:
        kind = "<u2" if flags & 2 else "u1" if flags & 4 else "<f4"
        raw = np.frombuffer(height, kind, 129 * 129 + 128 * 128, 16).astype(np.float64)
        if flags & 6:
            raw = raw * ((hi - lo) / (65535 if flags & 2 else 255)) + lo
        v9, v8 = raw[:129 * 129].reshape(129, 129), raw[129 * 129:].reshape(128, 128)
    at9, at8 = np.arange(129) / 128, (np.arange(128) + 0.5) / 128
    v9 = isl.depth(v9 + isl.dz, tx + at9[None, :], ty + at9[:, None])
    v8 = isl.depth(v8 + isl.dz, tx + at8[None, :], ty + at8[:, None])
    height = (struct.pack("<2I2f", 0x5447484D, 0, min(v9.min(), v8.min()), max(v9.max(), v8.max()))
              + v9.astype("<f4").tobytes() + v8.astype("<f4").tobytes())

    if liquid:
        cc, lf, kind_flags, kind, ox, oy, w, h, level = struct.unpack_from("<IBBH4Bf", liquid)
        at, parts = 16, b""
        sea = abs(level - isl.sea_level) < SEA_SNAP
        if not lf & 1:
            entries = np.frombuffer(liquid, "<u2", 256, at).copy()
            kinds = np.frombuffer(liquid, "u1", 256, at + 512).copy()
            at += 768
        if not lf & 2:
            lv = np.frombuffer(liquid, "<f4", w * h, at).astype(np.float64)
            at += w * h * 4
            near = np.abs(lv - isl.sea_level) < SEA_SNAP
            moved = np.where(near, 0.0, np.where(lv <= NO_WATER, lv, lv + isl.dz))
        assert at == len(liquid), (isl.map_id, tile, at, len(liquid))
        if not lf & 1:
            for c in np.flatnonzero(entries == 5):
                if not lf & 2:  # the chunk's own water decides whether it is sea or a lake
                    cy, cx = (c // 16) * 8 - oy, (c % 16) * 8 - ox
                    part = lv.reshape(h, w)[max(cy, 0):cy + 9, max(cx, 0):cx + 9]
                    is_sea = part.size and np.any(np.abs(part - isl.sea_level) < SEA_SNAP)
                else:
                    is_sea = sea
                if is_sea:
                    entries[c], kinds[c] = OCEAN, (kinds[c] & 0xFE) | 2
            parts += entries.tobytes() + kinds.tobytes()
        elif kind == 5 and (sea or (not lf & 2 and near.any())):
            kind, kind_flags = OCEAN, (kind_flags & 0xFE) | 2
        if not lf & 2:
            parts += moved.astype("<f4").tobytes()
        liquid = struct.pack("<IBBH4Bf", cc, lf, kind_flags, kind, ox, oy, w, h,
                             0.0 if sea else level if level <= NO_WATER else level + isl.dz) + parts

    at, head, body = 44, [], b""
    for part in (area, height, liquid, holes):
        head += [at if part else 0, len(part)]
        at += len(part)
        body += part
    return struct.pack("<3I8I", magic, version, build, *head) + body


def relocate(tree: np.ndarray, base: int, obj_base: int, shift) -> np.ndarray:
    """BIH nodes (BoundingIntervalHierarchy.h) moved by shift, for use at index `base` of a larger tree."""
    out, floats = tree.copy(), tree.copy().view("<f4")
    todo = [0]
    while todo:
        n = todo.pop()
        word = int(tree[n])
        axis, one_child, ofs = word >> 30, word >> 29 & 1, word & 0x1FFFFFFF
        if axis == 3:
            out[n] = 3 << 30 | (ofs + obj_base)
            continue
        out[n] = (word & 0xE0000000) | (ofs + base)
        out[n + 1:n + 3] = (floats[n + 1:n + 3] + np.float32(shift[axis])).astype("<f4").view("<u4")
        todo += children(one_child, ofs, floats[n + 1], floats[n + 2])
    return out


def children(one_child: int, ofs: int, left_max: float, right_min: float) -> list[int]:
    """A side without objects has an infinite clip plane, and its index is not a node of its own."""
    if one_child:
        return [ofs]
    return ([ofs] if left_max != -math.inf else []) + ([ofs + 3] if right_min != math.inf else [])


class Tree(NamedTuple):
    lo: np.ndarray
    hi: np.ndarray
    nodes: np.ndarray
    objects: np.ndarray


def read_tree(data: bytes) -> Tree:
    assert data[:8] == b"VMAP_4.8" and data[8] == 1 and data[9:13] == b"NODE"
    lo, hi = np.frombuffer(data, "<f4", 3, 13), np.frombuffer(data, "<f4", 3, 25)
    n = struct.unpack_from("<I", data, 37)[0]
    nodes = np.frombuffer(data, "<u4", n, 41)
    at = 41 + n * 4
    m = struct.unpack_from("<I", data, at)[0]
    objects = np.frombuffer(data, "<u4", m, at + 4)
    assert data[at + 4 + m * 4:] == b"GOBJ"
    return Tree(lo, hi, nodes, objects)


def collision_shift(isl: Island) -> tuple[float, float, float]:
    return isl.dt[1] * TILE, isl.dt[0] * TILE, isl.dz  # collision space: 32 * TILE - world x, - world y, z


def merge_trees(a: Tree, b: Tree) -> Tree:
    """One tree over both: a new root split on the first axis (they lie apart in world x)."""
    assert a.hi[0] < b.lo[0], "islands overlap along the split axis"
    na = relocate(a.nodes, 9, 0, (0, 0, 0))
    nb = relocate(b.nodes, 9 + len(na), len(a.objects), (0, 0, 0))
    root = np.array([3, 0, 0], "<u4")
    root[1:] = np.array([a.hi[0], b.lo[0]], "<f4").view("<u4")
    pad = np.float32(1.0)
    return Tree(np.minimum(a.lo, b.lo) - pad, np.maximum(a.hi, b.hi) + pad,
                np.concatenate([root, na[:3], nb[:3], na, nb]),
                np.concatenate([a.objects, b.objects + len(a.objects)]).astype("<u4"))


def tree_parts(stage: Path) -> list[tuple[Tree, tuple, list[Island]]]:
    """(tree, shift, islands in it) along the split axis: each shifted island has its own; the extracted ones, which are
    neighbours in ISLANDS, share one that is in place already."""
    parts = [(read_tree((stage / f"src/vmaps/{i.map_id}.vmtree").read_bytes()), collision_shift(i), [i])
             for i in ISLANDS if not i.extract]
    fresh = [i for i in ISLANDS if i.extract]
    parts.insert(ISLANDS.index(fresh[0]), (read_tree((stage / f"extract/out/vmaps/{SEA.map_id}.vmtree").read_bytes()),
                                           (0.0, 0.0, 0.0), fresh))
    return parts


def write_tree(t: Tree) -> bytes:
    return (b"VMAP_4.8\x01NODE" + t.lo.astype("<f4").tobytes() + t.hi.astype("<f4").tobytes()
            + struct.pack("<I", len(t.nodes)) + t.nodes.tobytes() + struct.pack("<I", len(t.objects))
            + t.objects.tobytes() + b"GOBJ")


def move_spawns(shift, data: bytes, node_base: int) -> bytes:
    """vmtile: placed models, each followed by its node index."""
    assert data[:8] == b"VMAP_4.8"
    out, at = bytearray(data), 12
    for _ in range(struct.unpack_from("<I", data, 8)[0]):
        flags = struct.unpack_from("<I", data, at)[0]
        pos = struct.unpack_from("<3f", data, at + 10)
        struct.pack_into("<3f", out, at + 10, *(a + b for a, b in zip(pos, shift)))
        at += 4 + 2 + 4 + 12 + 12 + 4
        if flags & 4:  # MOD_HAS_BOUND
            box = struct.unpack_from("<6f", data, at)
            struct.pack_into("<6f", out, at, *(a + b for a, b in zip(box, shift * 2)))
            at += 24
        at += 4 + struct.unpack_from("<I", data, at)[0]
        struct.pack_into("<I", out, at, struct.unpack_from("<I", data, at)[0] + node_base)
        at += 4
    assert at == len(data), (at, len(data))
    return bytes(out)


def move_navmesh(isl: Island | None, data: bytes, orig: tuple[float, float]) -> bytes:
    """mmtile: a 56-byte header and one Detour tile in (world y, z, world x). Its bounding tree is relative to the
    tile's corner and stays valid."""
    out, h = bytearray(data), 56
    assert struct.unpack_from("<I", data)[0] == 0x4D4D4150 and struct.unpack_from("<I", data, 12)[0] == len(data) - h
    head = list(struct.unpack_from("<5iI9i3f3f3ff", data, h))
    (polys, verts, links, details, dverts) = head[6:11]
    assert head[13] == 0, "off-mesh connections are not handled"
    shift = np.array([-isl.dt[0] * TILE, isl.dz, -isl.dt[1] * TILE]) if isl else np.zeros(3)  # None: in place already
    head[18:21] = [a + b for a, b in zip(head[18:21], shift)]
    head[21:24] = [a + b for a, b in zip(head[21:24], shift)]
    head[2] = int(((head[18] + head[21]) / 2 - orig[0]) // TILE)
    head[3] = int(((head[20] + head[23]) / 2 - orig[1]) // TILE)
    struct.pack_into("<5iI9i3f3f3ff", out, h, *head)
    for at, n in ((h + 100, verts), (h + 100 + verts * 12 + polys * 32 + links * 16 + details * 12, dverts)):
        v = np.frombuffer(data, "<f4", n * 3, at).reshape(-1, 3) + shift
        out[at:at + n * 12] = v.astype("<f4").tobytes()
    return bytes(out)


def nav_origin() -> tuple[float, float]:
    """Corner of the smallest (world y, world x) over all islands."""
    return (min((32 - i.dst[0] - i.size[0]) * TILE for i in ISLANDS),
            min((32 - i.dst[1] - i.size[1]) * TILE for i in ISLANDS))


def build_extract(stage: Path) -> None:
    """Runs the server's extractors over the finished sea tiles of the islands that have no server files. Their input
    is a small client made here: a Map.dbc and WDT with only those tiles, and the models the tiles use."""
    cf, storm = client_files(), lib.storm()
    patch = lib.open_ro(stage / "client" / PATCH_NAME)
    cells = [c for isl in ISLANDS if isl.extract for c in [isl.to(t) for t in isl.tiles()] + shore_tiles(isl)]
    terrain, models, missing = {}, {}, set()

    def model(name: str) -> bytes | None:
        path = (name[:-4] + ".m2" if name.lower().endswith((".mdx", ".mdl")) else name).lower()
        if path not in models and path not in missing:
            data = cf.read(path)
            if data:
                models[path] = data
            else:
                missing.add(path)
        return models.get(path)

    def strings(b: bytes) -> set[str]:
        return {v.decode("latin-1") for v in b.split(b"\0") if v}

    buildings = set()
    for x, y in cells:
        name = f"{folder(SEA.directory)}_{x}_{y}.adt"
        adt = terrain[name] = storm.read(patch, name)
        for tag, o, s in mo.chunks(adt):
            if tag == "MMDX":
                for n in strings(adt[o + 8:o + 8 + s]):
                    model(n)
            elif tag == "MWMO":
                buildings |= strings(adt[o + 8:o + 8 + s])
    for n in buildings:
        for t, p, size in mo.chunks(model(n) or b""):
            if t == "MOHD":
                for g in range(struct.unpack_from("<I", model(n), p + 12)[0]):
                    model(f"{n[:-4]}_{g:03d}.wmo")
            elif t == "MODN":
                for d in strings(model(n)[p + 8:p + 8 + size]):
                    model(d)
    print(f"extractor input: {len(cells)} tiles, {len(buildings)} buildings, {len(models)} model files; "
          f"{len(missing)} not in the client:", sorted(missing)[:8])

    wdt = bytearray(cf.read(folder(SEA.directory) + ".wdt"))
    main_at = mo.main_offset(bytes(wdt))
    for y in range(64):
        for x in range(64):
            struct.pack_into("<I", wdt, main_at + (y * 64 + x) * 8, int((x, y) in cells))
    terrain[folder(SEA.directory) + ".wdt"] = bytes(wdt)
    dbcs = {}
    for n in ("Map", "GameObjectDisplayInfo", "LiquidType", "AreaTable"):
        db = lib.Dbc(cf.read(f"DBFilesClient\\{n}.dbc"))
        if n == "Map":
            db.rows = [r for r in db.rows if r[0] == SEA.map_id]
        elif n == "GameObjectDisplayInfo":
            db.rows = db.rows[:1]
        dbcs[f"DBFilesClient\\{n}.dbc"] = db.to_bytes()
    dbcs["component.wow-enUS.txt"] = b'<componentinfo version="12340"/>'

    work = stage / "extract"
    data = work / "in/Data"
    (data / "enUS").mkdir(parents=True, exist_ok=True)
    for path, content in ((data / "enUS/locale-enUS.MPQ", dbcs), (data / "enUS/patch-enUS.MPQ", dbcs),
                          (data / "patch-4.MPQ", terrain), (data / "patch-6.MPQ", models)):
        path.unlink(missing_ok=True)
        storm.create_archive(path, content, compress=True)
    # Risen Depths' densest tile (its own tile 31,31) overflows the pathing format's 65535 points at the usual detail.
    config = (HERE.parents[2] / "src/tools/mmaps_generator/mmaps-config.yaml").read_text(encoding="utf-8")
    assert config.count("    mapsOverrides:\n") == 1
    rx, ry = next(i for i in ISLANDS if i.map_id == 1430).to((31, 31))
    coarse = "".join(f'          "{t}":\n            maxSimplificationError: 1.4\n'
                     for t in (f"{rx},{ry}", f"{ry},{rx}"))  # either order
    (work / "mmaps-config.yaml").write_text(config.replace("    mapsOverrides:\n", "    mapsOverrides:\n"
        f'      "{SEA.map_id}":\n        tilesOverrides:\n{coarse}'), encoding="utf-8", newline="\n")
    script = f"""set -e
cd /w/extract; rm -rf out; mkdir -p out/vmaps out/mmaps; cd out
/w/bin/map_extractor -i /w/extract/in -o . -e 1
/w/bin/vmap4_extractor -d /w/extract/in/Data
/w/bin/vmap4_assembler Buildings vmaps
/w/bin/mmaps_generator {SEA.map_id} --threads 12 --silent --config /w/extract/mmaps-config.yaml
"""
    with open(work / "extract.log", "w", encoding="utf-8") as log:
        subprocess.run(["docker", "run", "--rm", "-i", "-v", f"{stage.resolve().as_posix()}:/w", "--entrypoint", "bash",
                        "housing-build:base"], input=script.encode(), stdout=log, stderr=subprocess.STDOUT, check=True)
    errors = [ln for ln in (work / "extract.log").read_text(encoding="utf-8", errors="replace").splitlines()
              if "Too many" in ln or "rror:" in ln or "ERROR" in ln]
    assert not errors, errors[:5]
    print({d: len(list((work / "out" / d).iterdir())) for d in ("maps", "vmaps", "mmaps")})


def build_server(stage: Path) -> None:
    src, out, fresh = stage / "src", stage / "server", stage / "extract/out"
    for d in ("maps", "vmaps", "mmaps"):
        (out / d).mkdir(parents=True, exist_ok=True)
        for f in (out / d).iterdir():
            f.unlink()
    m, counts, merged, base = SEA.map_id, {"maps": 0, "vmaps": 0, "mmaps": 0}, None, {}
    for tree, shift, islands in tree_parts(stage):
        moved = Tree(tree.lo + np.float32(shift), tree.hi + np.float32(shift), relocate(tree.nodes, 0, 0, shift),
                     tree.objects)
        base |= {i: len(merged.objects) if merged else 0 for i in islands}
        merged = merge_trees(merged, moved) if merged else moved
    (out / f"vmaps/{m}.vmtree").write_bytes(write_tree(merged))
    orig, max_polys = nav_origin(), 0
    for isl in ISLANDS:
        own, at = (m, fresh) if isl.extract else (isl.map_id, src)
        max_polys = max(max_polys, struct.unpack_from("<I", (at / f"mmaps/{own}.mmap").read_bytes(), 24)[0])
        pairs = [(isl.to(t) if isl.extract else t, isl.to(t)) for t in isl.tiles()] + [(t, t) for t in shore_tiles(isl)]
        for (x, y), (nx, ny) in pairs:
            for d, old, new, move in (
                    ("maps", f"{own}{y:02d}{x:02d}.map", f"{m}{ny:02d}{nx:02d}.map",
                     lambda b: b if isl.extract else move_grid(isl, b, (x, y))),
                    ("vmaps", f"{own}_{x:02d}_{y:02d}.vmtile", f"{m}_{nx:02d}_{ny:02d}.vmtile",
                     lambda b: move_spawns((0, 0, 0) if isl.extract else collision_shift(isl), b, base[isl])),
                    ("mmaps", f"{own}{y:02d}{x:02d}.mmtile", f"{m}{ny:02d}{nx:02d}.mmtile",
                     lambda b: move_navmesh(None if isl.extract else isl, b, orig))):
                f = at / d / old
                if f.exists():
                    (out / d / new).write_bytes(move(f.read_bytes()))
                    counts[d] += 1
                else:
                    assert d != "maps", f
    (out / f"mmaps/{m}.mmap").write_bytes(
        struct.pack("<5f2I", orig[0], 1.17549435e-38, orig[1], TILE, TILE, counts["mmaps"], max_polys))
    models = list(fresh.glob("vmaps/*.vmo"))
    for f in models:
        (out / "vmaps" / f.name).write_bytes(f.read_bytes())
    print(f"server tiles: {counts}, collision models: {len(models)}")


def write_sql(stage: Path) -> None:
    """Teleports follow the islands; the rollback puts them back on the standalone maps."""
    up, down = ["-- Teleports to the islands now in the Western Sea (tools/make_islands.py).\n"], []
    for isl in ISLANDS:
        (ax, ay), ids = isl.world(0.0, 0.0), ", ".join(map(str, TELES[isl.map_id]))
        step = "UPDATE `game_tele` SET `map` = {}, `position_x` = `position_x` + {:.4f}, `position_y` = " \
               "`position_y` + {:.4f}, `position_z` = `position_z` + {:.2f} WHERE `id` IN ({}) AND `map` = {};\n"
        up.append(step.format(SEA.map_id, ax, ay, isl.dz, ids, isl.map_id))
        down.append(step.format(isl.map_id, -ax, -ay, -isl.dz, ids, SEA.map_id))
    (stage / "seamless_islands_tele.sql").write_text("".join(up), encoding="utf-8", newline="\n")
    (stage / "seamless_islands_tele_rollback.sql").write_text("".join(down), encoding="utf-8", newline="\n")


# ---------------------------------------------------------------- checks

def hits(t: Tree, p) -> set[int]:
    """Objects whose leaves a vertical line at p = (x, y) reaches."""
    found, todo, f = set(), [0], t.nodes.view("<f4")
    if not (t.lo[0] <= p[0] <= t.hi[0] and t.lo[1] <= p[1] <= t.hi[1]):
        return found
    while todo:
        n = todo.pop()
        word = int(t.nodes[n])
        axis, one_child, ofs = word >> 30, word >> 29 & 1, word & 0x1FFFFFFF
        if axis == 3:
            found.update(t.objects[ofs:ofs + int(t.nodes[n + 1])].tolist())
        elif axis == 2:
            todo += children(one_child, ofs, f[n + 1], f[n + 2])
        elif one_child:
            if f[n + 1] <= p[axis] <= f[n + 2]:
                todo.append(ofs)
        else:
            if p[axis] <= f[n + 1]:
                todo.append(ofs)
            if p[axis] >= f[n + 2]:
                todo.append(ofs + 3)
    return found


def outer_heights(adt: bytes) -> np.ndarray:
    v9 = np.zeros((129, 129))
    for tag, o, _s in mo.chunks(adt):
        if tag == "MCNK":
            ix, iy = struct.unpack_from("<2I", adt, o + 12)
            vt = o + struct.unpack_from("<I", adt, o + 8 + 0x14)[0]
            v = np.frombuffer(adt, "<f4", 145, vt + 8) + struct.unpack_from("<f", adt, o + 8 + 0x70)[0]
            v9[iy * 8:iy * 8 + 9, ix * 8:ix * 8 + 9] = [v[r * 17:r * 17 + 9] for r in range(9)]
    return v9


def check_layout(adt: bytes) -> None:
    """Every offset leads to its chunk, and the texture masks are as long as the sea map's WDT promises."""
    head = next(o for t, o, _s in mo.chunks(adt) if t == "MHDR") + 8
    for k, tag in enumerate(("MCIN", "MTEX", "MMDX", "MMID", "MWMO", "MWID", "MDDF", "MODF", "MFBO", "MH2O", "MTXF")):
        at = struct.unpack_from("<I", adt, head + 4 + k * 4)[0]
        assert not at or adt[head + at:head + at + 4][::-1].decode("latin-1") == tag, tag
    cells = [o for t, o, _s in mo.chunks(adt) if t == "MCNK"]
    mcin = next(o for t, o, _s in mo.chunks(adt) if t == "MCIN") + 8
    assert [struct.unpack_from("<I", adt, mcin + k * 16)[0] for k in range(256)] == cells
    for o in cells:
        flags, _x, _y, layers = struct.unpack_from("<4I", adt, o + 8)
        for f, tag in ((0x14, b"TVCM"), (0x18, b"RNCM"), (0x1C, b"YLCM"), (0x20, b"FRCM"), (0x24, b"LACM")):
            at = o + struct.unpack_from("<I", adt, o + 8 + f)[0]
            assert adt[at:at + 4] == tag, (hex(f), adt[at:at + 4])
        ly, al = (o + struct.unpack_from("<I", adt, o + 8 + f)[0] + 8 for f in (0x1C, 0x24))
        assert flags & 0x8000 and struct.unpack_from("<I", adt, ly - 4)[0] == layers * 16
        size = struct.unpack_from("<I", adt, al - 4)[0]
        for k in range(1, layers):
            packed, ofs = struct.unpack_from("<2I", adt, ly + k * 16 + 4)
            assert packed & 0x200 or ofs + 4096 <= size, (k, ofs, size)


def check(stage: Path) -> None:
    out, m = stage / "server", SEA.map_id
    merged = read_tree((out / f"vmaps/{m}.vmtree").read_bytes())
    rng, base = np.random.default_rng(1), 0
    for own, s, islands in tree_parts(stage):
        bad, some = 0, 0
        for p in rng.uniform(own.lo[:2], own.hi[:2], (3000, 2)):
            a = {v + base for v in hits(own, p)}
            bad += a != hits(merged, (p[0] + s[0], p[1] + s[1]))
            some += bool(a)
        print(f"{[i.map_id for i in islands]}: collision tree lookups differing after the move: {bad} of 3000 ({some} hit something)")
        assert bad <= 3 and some > 100  # a line within float rounding of a split plane may differ
        base += len(own.objects)

    cf = client_files()
    storm, patch = lib.storm(), lib.open_ro(stage / "client" / PATCH_NAME)
    template = cf.read(f"{folder(SEA.template_dir)}_{SEA.template[0]}_{SEA.template[1]}.adt")
    floor = {struct.unpack_from("<f", template, o + 0x78)[0] for t, o, _s in mo.chunks(template) if t == "MCNK"}
    assert floor == {FLOOR}, floor
    edges, source, worst, uids = {}, {}, 0.0, {}
    for isl in ISLANDS:
        for (x, y), t in [(isl.to(t), t) for t in isl.tiles()] + [(t, None) for t in shore_tiles(isl)]:
            adt = storm.read(patch, f"{folder(SEA.directory)}_{x}_{y}.adt")
            check_layout(adt)
            v9 = outer_heights(adt)
            if t:
                source[(x, y)] = outer_heights(cf.read(f"{folder(isl.directory)}_{t[0]}_{t[1]}.adt"))
            for tag, o, s in mo.chunks(adt):
                if tag == "MCNK":
                    ix, iy = struct.unpack_from("<2I", adt, o + 12)
                    px, py = struct.unpack_from("<2f", adt, o + 8 + 0x68)
                    ex = mo.chunk_position(x, y, ix, iy)
                    assert abs(px - ex[0]) < 0.01 and abs(py - ex[1]) < 0.01
                elif tag == "MDDF":
                    for k in range(s // 36):
                        uid, *pos = struct.unpack_from("<I3f", adt, o + 8 + k * 36 + 4)
                        assert uids.setdefault(uid, pos) == pos, ("doodad id used twice", uid)
            server = (out / f"maps/{m}{y:02d}{x:02d}.map").read_bytes()
            at = struct.unpack_from("<I", server, 20)[0]
            _t, flags, lo, hi = struct.unpack_from("<2I2f", server, at)
            ground = np.full((129, 129), lo)
            if not flags & 1:
                ground = np.frombuffer(server, "<u2" if flags & 2 else "u1" if flags & 4 else "<f4", 129 * 129, at + 16)
                ground = ground.reshape(129, 129).astype(float)
                if flags & 6:
                    ground = ground * ((hi - lo) / (65535 if flags & 2 else 255)) + lo
            cut = -500.0 if isl.extract else -1e9  # the extractor cuts depths there
            worst = max(worst, float(np.abs(np.maximum(ground, cut) - np.maximum(v9, cut)).max()))
            edges[(x, y)] = v9
    steps = 0
    for (x, y), v in edges.items():
        for n, mine, theirs in (((x + 1, y), np.s_[:, 128], np.s_[:, 0]), ((x, y + 1), np.s_[128], np.s_[0]),
                                ((x - 1, y), np.s_[:, 0], np.s_[:, 128]), ((x, y - 1), np.s_[0], np.s_[128])):
            gap = np.abs(v[mine] - (edges[n][theirs] if n in edges else FLOOR)).max()
            own = np.abs(source[(x, y)][mine] - source[n][theirs]).max() if n in source and (x, y) in source else 0.0
            assert gap <= own + 0.05, ("gap between tiles", (x, y), n, gap, own)
            steps += gap > 0.6
    print(f"terrain: no gaps to the open sea, {steps // 2} tile edges with steps, all in the original map; server and client heights differ by at most {worst:.3f} yd")
    print(f"{len(uids)} doodads, ids unique")

    orig, seen = nav_origin(), set()
    for f in sorted((out / "mmaps").glob("*.mmtile")):
        d = f.read_bytes()
        ty, tx = int(f.stem[-4:-2]), int(f.stem[-2:])
        gx, gy = struct.unpack_from("<2i", d, 56 + 8)
        lo = struct.unpack_from("<3f", d, 56 + 72)
        assert abs(lo[0] - (31 - tx) * TILE) < 1.5 and abs(lo[2] - (31 - ty) * TILE) < 1.5, (f.name, lo)
        assert abs(orig[0] + gx * TILE - (31 - tx) * TILE) < 1 and abs(orig[1] + gy * TILE - (31 - ty) * TILE) < 1
        assert (gx, gy) not in seen
        seen.add((gx, gy))
    print(f"pathing: {len(seen)} tiles on their grid cells")


def main() -> None:
    steps = {"client": (write_sql, build_client), "extract": (build_extract,), "server": (build_server,),
             "check": (check,)}
    if len(sys.argv) != 3 or sys.argv[1] not in steps:
        raise SystemExit(__doc__)
    for step in steps[sys.argv[1]]:
        step(Path(sys.argv[2]))


if __name__ == "__main__":
    main()
