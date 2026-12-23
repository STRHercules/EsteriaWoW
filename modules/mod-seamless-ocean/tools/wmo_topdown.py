"""Draws pieces of a building model (WMO) from straight above, as Blizzard's indoor minimap pictures are: textured, with
faces seen from behind left out (so a room shows its floor, not its ceiling). Used by remaster_minimaps.py."""
from __future__ import annotations

import io
import struct

import numpy as np
from PIL import Image

BRIGHT = 1.4  # brings the remasters' darker textures to the original pictures' brightness
WATER = np.array((141, 169, 246), np.float32)  # over 40% of the ground, as in the original city picture
WATER_TILE = 4.1666625
SCALE = 4  # samples per yard and axis; the pictures have 2 pixels per yard


def chunks(data: bytes, at: int = 0) -> dict[bytes, bytes]:
    out = {}
    while at + 8 <= len(data):
        size = struct.unpack_from("<I", data, at + 4)[0]
        out.setdefault(data[at:at + 4][::-1], data[at + 8:at + 8 + size])
        at += 8 + size
    return out


class Model:
    def __init__(self, cf, name: str):
        """name: the root file without .wmo."""
        self.cf, self.name, self.levels = cf, name, {}
        root = chunks(cf.read(name + ".wmo"))
        self.names = root[b"MOTX"]
        self.materials = np.frombuffer(root[b"MOMT"], "<u4").reshape(-1, 16)

    def texture(self, material: int, level: int) -> np.ndarray:
        """RGBA, halved `level` times."""
        start = int(self.materials[material][3])
        name = self.names[start:self.names.index(b"\0", start)].decode("latin-1")
        if (name, level) not in self.levels:
            if level:
                a = self.texture(material, level - 1)
                if min(a.shape[:2]) > 1:
                    a = (a[::2, ::2] + a[1::2, ::2] + a[::2, 1::2] + a[1::2, 1::2]) / 4
            else:
                a = np.asarray(Image.open(io.BytesIO(self.cf.read(name))).convert("RGBA"), np.float32)
            self.levels[name, level] = a
        return self.levels[name, level]

    def water(self, pieces: int) -> list[tuple[float, float, float]]:
        """Corner and height of every water square in the first `pieces` pieces."""
        out = []
        for i in range(pieces):
            q = chunks(self.cf.read(f"{self.name}_{i:03d}.wmo"), 12 + 8 + 68).get(b"MLIQ")
            if q:
                xv, yv, xt, yt, x0, y0, z0 = struct.unpack_from("<4I3f", q)
                flags = np.frombuffer(q, "u1", xt * yt, 30 + xv * yv * 8).reshape(yt, xt)
                out += [(x0 + x * WATER_TILE, y0 + y * WATER_TILE, z0) for y, x in np.argwhere(flags & 15 != 15)]
        return out

    def draw(self, groups: list[int], box: tuple, water: list[tuple] = ()) -> np.ndarray:
        """RGBA picture of the pieces over box (min x, y, max x, y), 2 pixels a yard, indexed [x][y]."""
        w, h = (round((box[i + 2] - box[i]) * SCALE) for i in (0, 1))
        depth = np.full(w * h, -np.inf, np.float32)
        color = np.zeros((w * h, 3), np.float32)
        for i in groups:
            self._group(chunks(self.cf.read(f"{self.name}_{i:03d}.wmo"), 12 + 8 + 68), box, w, h, depth, color)
        solid = np.isfinite(depth).reshape(w, h).astype(np.float32)
        color, depth = color.reshape(w, h, 3) * BRIGHT, depth.reshape(w, h)
        wet = np.zeros((w, h), bool)
        for x, y, z in water:
            at = tuple(slice(max(0, round(c * SCALE)), max(0, round((c + WATER_TILE) * SCALE)))
                       for c in (x - box[0], y - box[1]))
            wet[at] |= (depth[at] < z) & (solid[at] > 0)
        color[wet] = color[wet] * 0.4 + WATER * 0.6
        n = SCALE // 2
        cover = solid.reshape(w // n, n, h // n, n).sum((1, 3))
        color = color.reshape(w // n, n, h // n, n, 3).sum((1, 3)) / np.maximum(cover, 1)[..., None]
        return np.dstack([color.clip(0, 255), np.where(cover * 2 >= n * n, 255, 0)]).astype(np.uint8)

    def _group(self, g: dict, box: tuple, w: int, h: int, depth: np.ndarray, color: np.ndarray) -> None:
        if not {b"MOPY", b"MOVI", b"MOVT", b"MONR", b"MOTV"} <= set(g):
            return
        v, nr = (np.frombuffer(g[t], "<f4").reshape(-1, 3) for t in (b"MOVT", b"MONR"))
        uv = np.frombuffer(g[b"MOTV"], "<f4").reshape(-1, 2)
        tri = np.frombuffer(g[b"MOVI"], "<u2").reshape(-1, 3)
        mat = np.frombuffer(g[b"MOPY"], "u1").reshape(-1, 2)[:, 1]
        p = v[tri]
        n = np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
        n *= np.sign((n * nr[tri].sum(1)).sum(1))[:, None]
        area = np.linalg.norm(n, axis=1)
        keep = (mat < len(self.materials)) & (area > 1e-6) & (n[:, 2] > 0.02 * area)
        keep &= np.abs(n[:, 2]) > 1e-6
        keep[keep] &= self.materials[mat[keep], 2] < 2  # opaque or cut out; no glows
        for m in np.unique(mat[keep]):
            k = keep & (mat == m)
            q, t, up = p[k], uv[tri[k]], (n[k, 2] / area[k])
            xy = (q[:, :, :2] - np.array(box[:2], np.float32)) * SCALE - 0.5
            lo = np.maximum(np.ceil(xy.min(1)), 0).astype(int)
            hi = np.minimum(np.floor(xy.max(1)), (w - 1, h - 1)).astype(int)
            size = (hi - lo + 1).clip(0)
            count = size[:, 0] * size[:, 1]
            top = self.texture(int(m), 0)
            e1, e2 = xy[:, 1] - xy[:, 0], xy[:, 2] - xy[:, 0]
            det = e1[:, 0] * e2[:, 1] - e1[:, 1] * e2[:, 0]
            count[det == 0] = 0
            det[det == 0] = 1
            f1, f2 = (t[:, i] - t[:, 0] for i in (1, 2))
            texels = np.abs(f1[:, 0] * f2[:, 1] - f1[:, 1] * f2[:, 0]) * top.shape[0] * top.shape[1]
            level = np.clip(np.round(np.log2((texels + 1e-9) / np.abs(det)) / 2), 0, 8).astype(int)
            for lv in np.unique(level[count > 0]):
                tex = self.texture(int(m), int(lv))
                todo = np.flatnonzero((level == lv) & (count > 0))
                ends = np.cumsum(count[todo])
                for part in np.split(todo, np.searchsorted(ends, np.arange(4_000_000, ends[-1], 4_000_000))):
                    if not len(part):
                        continue
                    c = count[part]
                    f = np.repeat(part, c)
                    j = np.arange(c.sum()) - np.repeat(np.cumsum(c) - c, c)
                    x, y = lo[f, 0] + j // size[f, 1], lo[f, 1] + j % size[f, 1]
                    dx, dy = x - xy[f, 0, 0], y - xy[f, 0, 1]
                    b = (dx * e2[f, 1] - dy * e2[f, 0]) / det[f]
                    a = (dy * e1[f, 0] - dx * e1[f, 1]) / det[f]
                    s = (a >= -1e-4) & (b >= -1e-4) & (a + b <= 1.0001)
                    f, x, y, a, b = f[s], x[s], y[s], a[s, None], b[s, None]
                    z = (q[f, 0] + b * (q[f, 1] - q[f, 0]) + a * (q[f, 2] - q[f, 0]))[:, 2]
                    u = t[f, 0] + b * f1[f] + a * f2[f]
                    u -= np.floor(u)
                    rgba = tex[(u[:, 1] * tex.shape[0]).astype(int) % tex.shape[0],
                               (u[:, 0] * tex.shape[1]).astype(int) % tex.shape[1]]
                    at = x * h + y
                    s = z > depth[at]
                    if self.materials[m, 2] == 1:
                        s &= rgba[:, 3] >= 128
                    order = np.flatnonzero(s)[np.argsort(z[s], kind="stable")]
                    at = at[order]
                    depth[at] = z[order]
                    color[at] = rgba[order, :3] * (0.55 + 0.45 * up[f[order], None])
