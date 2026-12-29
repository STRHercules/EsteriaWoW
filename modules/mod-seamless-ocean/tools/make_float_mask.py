"""Sink mask for Zephras Isle (ISLANDS_HANDOFF.md): the island stands in the sea. Its cliffs already run from the
plateau down to a flat floor at about sea level (the Forever map has no water), so the ground cells below CUT that connect
to the edge of the place's tile box (that floor, flat filler plates, the cliffs' gentle foot) are lowered to FLOOR, the open
sea's own floor, instead of being cut out (user, 2026-12-14: it was floating over a 400 yd cut until then). Writes the
client's mask file (CascSource `places` 10th field; SinkAdt, then FloatAdt's ocean layer):
  sea;<z>
  floor;<z>
  lift;<yards>         the whole place moves up by this much first (negative: down; LiftAdt)
  <x>;<y>;<9728 hex>   per kept place tile: 256 chunks x 19 bytes, bit k = MCVT vertex k (file order), 1 = sink

A vertex is decided once for the whole place (outer: any of its cells sunk; inner: its own cell), so tiles and chunks
that share it agree and no seam opens.

  python make_float_mask.py <mask out> [--check]

shortcut: heights come from the ForeverServer repack's grids (build 1.60.1.70124), not the place's own ADTs (the client
now reads 1.60.1.71346); read MCVT from the packed originals instead if the terrain ever differs between the two.
"""
import glob
import os
import re
import struct
import sys
from collections import deque

import numpy as np

GRIDS = os.environ.get("ESTERIA_FOREVER_GRIDS", "C:/ForeverServer/data/maps/2991_*.map")  # TrinityCore grids <map>_<y>_<x>.map; rows y, columns x
X0, Y0, NX, NY = 25, 22, 9, 8                     # Zephras Isle's WDT tiles
# CUT 120: below it the box holds flat filler plates (20-110 yd) and a straight-edged slope on the west; the island's
# walls are near vertical, so its cliffs go straight into the sea (2026-12-14, picked from renders at 20 / 60 / 120).
CUT, SEA, FLOOR = 120.0, 0.0, -500.0              # FLOOR: the generated ocean tiles' ground (grids of map 1466)
LIFT = -600.0                                     # the whole island moves down this far (user: water near the cliff tops)
THIN = 3                                          # kept ground narrower than 2*THIN cells (tile-edge slivers) sinks
C = 128                                           # V8 cells per tile: chunk = 8x8 cells, each with an inner vertex


def heights() -> np.ndarray:
    h = np.full((NY * C, NX * C), -1e4, np.float32)
    for p in glob.glob(GRIDS):
        y, x = map(int, re.findall(r"_(\d+)_(\d+)", p)[0])
        d = open(p, "rb").read()
        at = d.find(b"MHGT")
        flags, lo, hi = struct.unpack_from("<Iff", d, at + 4)
        o = at + 16
        if flags & 1:
            a = np.full((C, C), lo)
        elif flags & 2:
            a = lo + np.frombuffer(d, np.uint16, C * C, o + 129 * 129 * 2).reshape(C, C) * ((hi - lo) / 65535)
        elif flags & 4:
            a = lo + np.frombuffer(d, np.uint8, C * C, o + 129 * 129).reshape(C, C) * ((hi - lo) / 255)
        else:
            a = np.frombuffer(d, np.float32, C * C, o + 129 * 129 * 4).reshape(C, C)
        h[(y - Y0) * C:(y - Y0 + 1) * C, (x - X0) * C:(x - X0 + 1) * C] = a
    return h


def flood(seed: np.ndarray, allowed: np.ndarray) -> np.ndarray:
    """Cells of `allowed` reachable from `seed` cells through `allowed` (4-connected)."""
    out = seed & allowed
    todo = deque(zip(*np.nonzero(out)))
    while todo:
        i, j = todo.popleft()
        for a, b in ((i + 1, j), (i - 1, j), (i, j + 1), (i, j - 1)):
            if 0 <= a < out.shape[0] and 0 <= b < out.shape[1] and allowed[a, b] and not out[a, b]:
                out[a, b] = True
                todo.append((a, b))
    return out


def sunk_cells(h: np.ndarray) -> np.ndarray:
    """Ground below CUT reached from the box edge, thin slivers, and anything not joined to the island (spikes standing
    alone in the floor would stick out of the sea)."""
    edge = np.zeros(h.shape, bool)
    edge[0, :] = edge[-1, :] = edge[:, 0] = edge[:, -1] = True
    keep = ~flood(edge, h < CUT)
    opened = keep.copy()
    for grow in [False] * THIN + [True] * THIN:  # erode, then dilate: an opening
        n = opened.copy()
        for a, b in (((slice(1, None),), (slice(None, -1),)), ((slice(None, -1),), (slice(1, None),)),
                     ((slice(None), slice(1, None)), (slice(None), slice(None, -1))),
                     ((slice(None), slice(None, -1)), (slice(None), slice(1, None)))):
            if grow:
                n[a] |= opened[b]
            else:
                n[a] &= opened[b]
        opened = n
    keep &= opened
    peak = np.unravel_index(np.argmax(np.where(keep, h, -1e9)), h.shape)
    seed = np.zeros(h.shape, bool)
    seed[peak] = True
    return ~flood(seed, keep)


def vertex_bits(sunk: np.ndarray, tx: int, ty: int) -> bytes:
    """One tile's sink bits in SinkAdt's layout: chunk r*16+k, 19 bytes, bit = MCVT index (outer oy*17+ox, inner
    iy*17+9+ix)."""
    ny, nx = sunk.shape
    pad = np.zeros((ny + 2, nx + 2), bool)
    pad[1:-1, 1:-1] = sunk
    outer = pad[:-1, :-1] | pad[:-1, 1:] | pad[1:, :-1] | pad[1:, 1:]  # vertex (Y, X): cells (Y-1..Y, X-1..X)
    oy0, ox0 = (ty - Y0) * C, (tx - X0) * C
    out = bytearray()
    for r in range(16):
        for k in range(16):
            bits = 0
            for oy in range(9):
                for ox in range(9):
                    if outer[oy0 + r * 8 + oy, ox0 + k * 8 + ox]:
                        bits |= 1 << (oy * 17 + ox)
            for iy in range(8):
                for ix in range(8):
                    if sunk[oy0 + r * 8 + iy, ox0 + k * 8 + ix]:
                        bits |= 1 << (iy * 17 + 9 + ix)
            out += bits.to_bytes(19, "little")
    return bytes(out)


def kept_tiles(sunk: np.ndarray) -> list[tuple[int, int]]:
    return [(X0 + x, Y0 + y) for y in range(NY) for x in range(NX)
            if not sunk[y * C:(y + 1) * C, x * C:(x + 1) * C].all()]


def main() -> None:
    h = heights()
    assert (h > -1e4).all(), "a grid of the box is missing"
    sunk = sunk_cells(h)
    tiles = kept_tiles(sunk)
    rows = {t: vertex_bits(sunk, *t) for t in tiles}
    lines = ["# Zephras Isle sink mask (make_float_mask.py): sea level, sea floor, then per kept tile the sunk vertices",
             f"sea;{SEA:g}", f"floor;{FLOOR:g}", f"lift;{LIFT:g}"] + [f"{x};{y};{b.hex()}" for (x, y), b in rows.items()]
    open(sys.argv[1], "w", encoding="ascii", newline="\n").write("\n".join(lines) + "\n")
    cell = 533.333 / C
    print(f"{len(tiles)} tiles, {(~sunk).sum() * cell * cell / 1e6:.2f} km2 kept, lowest kept ground "
          f"{h[~sunk].min():.1f} yd")
    print("ZEPHRAS_TILES =", tiles)
    # A vertex shared by two kept tiles gets the same bit in both (outer column 8 of one = column 0 of the next).
    def bit(b, r, k, v):
        i = (r * 16 + k) * 19 + v // 8
        return b[i] >> (v % 8) & 1
    for (x, y), b in rows.items():
        right, down = rows.get((x + 1, y)), rows.get((x, y + 1))
        for j in range(16):
            for v in range(9):
                if right:
                    assert bit(b, j, 15, v * 17 + 8) == bit(right, j, 0, v * 17), ("seam", x, y, "east")
                if down:
                    assert bit(b, 15, j, 8 * 17 + v) == bit(down, 0, j, v), ("seam", x, y, "south")
    if "--check" in sys.argv:  # layout round trip: one sunk cell sinks its inner vertex and its four corners
        probe = np.zeros((NY * C, NX * C), bool)
        probe[(23 - Y0) * C + 8 * 3 + 2, (27 - X0) * C + 8 * 5 + 6] = True  # tile 27,23 chunk row 3 col 5, cell 2,6
        b = vertex_bits(probe, 27, 23)
        want = {2 * 17 + 9 + 6, 2 * 17 + 6, 2 * 17 + 7, 3 * 17 + 6, 3 * 17 + 7}
        got = {v for v in range(145) if bit(b, 3, 5, v)}
        at = (3 * 16 + 5) * 19
        assert got == want and not any(b[:at]) and not any(b[at + 19:]), (got, want)
        print("check ok")


if __name__ == "__main__":
    main()
