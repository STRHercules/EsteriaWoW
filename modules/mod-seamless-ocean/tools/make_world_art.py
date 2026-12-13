"""The Azeroth world map view drawn as the whole Great Sea atlas (client patch only).

  python -I make_world_art.py plan <art>      # checks and counts, writes nothing
  python -I make_world_art.py install <art>   # writes the patch (WoW closed)

<art> is a painting of the whole atlas, edge to edge (WEST..WEST+WRAP columns, TOP..TOP+HEIGHT rows), 4:3.

The Azeroth view (CGWorldMap with no continent picked) draws a continent's world (X, Y) at
x = (31.3125 - 32 s + off0 + tile_x * s) / 62.625 and y = (20.875 - 32 s + off1 + tile_y * s) / 41.75 of its
1002 x 668 frame (WorldMapContinent offset off0/off1, scale s; CGWorldMap::GetWorldPosition). Every continent gets
the same scale and the offset of its frame in the atlas, so the view is one linear picture of the atlas. Sea maps
reach it through WorldMapTransforms (sea map -> a continent + offset): their rows keep their regions and target
continents (the continents' own maps still pick them up near their coasts), and get the exact atlas offset instead
of the old blended one. Regions crossing the atlas wrap are split, each piece offset to the side it is drawn on.

The frame is 3:2, the atlas 4:3: the atlas fills the height, centred, over a blurred, darkened copy of the art.
Tiles are uncompressed BGRA BLP2 with mips (DXT blurs parchment text).

This patch sorts after every other patch and carries whole copies of WorldMapContinent and WorldMapTransforms, built
from what is underneath: rebuild it after make_sea_map_ui.py or make_islands.py.
"""
from __future__ import annotations

import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import make_ocean_maps as mo  # noqa: E402
from make_test_map import CLIENT_DATA, lib  # noqa: E402

PATCH = CLIENT_DATA / ("Patch-" + "Z" * 40 + "WorldMapArt.MPQ")
TILE = mo.TILE
FRAMES = {mid: next(s.offset for s in mo.SEAS if s.parent_id == mid) for mid in (0, 1, 571)}
SEA_IDS = {s.map_id: s for s in mo.SEAS}
UNITS_W, UNITS_H = 62.625, 41.75  # the frame in WorldMapContinent units (1002 x 668 / 16)
SCALE = UNITS_H / mo.HEIGHT  # units per tile
MARGIN = (UNITS_W - mo.WRAP * SCALE) / 2
PX = 64  # texture pixels per unit: 4 x 3 tiles of 1024 px cover 1024 x 768 frame pixels


def continent_offsets(fx: int, fy: int) -> tuple[float, float]:
    """WorldMapContinent offsets drawing local tile (0, 0) of a continent framed at (fx, fy) where the atlas has it."""
    x = MARGIN + (fx - mo.WEST) * SCALE
    y = (fy - mo.TOP) * SCALE
    return x - 31.3125 + 32 * SCALE, y - 20.875 + 32 * SCALE


def project(mid: int, wx: float, wy: float, wmc: dict) -> tuple[float, float]:
    """The client's own formula (GetWorldPosition, Azeroth view): continent world (X, Y) -> 0..1 of the frame."""
    off0, off1, s = wmc[mid]
    return off0 * 0.015968064 + 0.5 - wy * 0.00002994012 * s, off1 * 0.023952097 + 0.5 - wx * 0.000044910183 * s


def wrap_shift(g: float, lo: int, size: int) -> int:
    """Whole atlas widths to add to global g so it lands in lo..lo+size."""
    return int(np.floor((lo - g) / size)) + 1 if g < lo else -int(np.floor((g - lo) / size))


def retarget(rows: list[list[int]]) -> tuple[list[list[int]], int]:
    """Sea rows get exact offsets; a region crossing a wrap line splits there."""
    out, split = [], 0
    for r in rows:
        sea = SEA_IDS.get(r[1])
        if sea is None or r[6] not in FRAMES:
            out.append(r)
            continue
        x0, y0, x1, y1 = (lib.u2f(v) for v in r[2:6])
        fx, fy = FRAMES[r[6]]
        # Cut lines: world X where global gy crosses TOP + k*HEIGHT, world Y where gx crosses WEST + k*WRAP.
        xs, ys = [x0, x1], [y0, y1]
        for k in range(-3, 4):
            cx = (32 - (mo.TOP + k * mo.HEIGHT) + sea.offset[1]) * TILE
            cy = (32 - (mo.WEST + k * mo.WRAP) + sea.offset[0]) * TILE
            if x0 < cx < x1:
                xs.append(cx)
            if y0 < cy < y1:
                ys.append(cy)
        xs, ys = sorted(xs), sorted(ys)
        split += (len(xs) - 1) * (len(ys) - 1) - 1
        for a, b in zip(xs, xs[1:]):
            for c, d in zip(ys, ys[1:]):
                gy = 32 - (a + b) / 2 / TILE + sea.offset[1]
                gx = 32 - (c + d) / 2 / TILE + sea.offset[0]
                m, n = wrap_shift(gy, mo.TOP, mo.HEIGHT), wrap_shift(gx, mo.WEST, mo.WRAP)
                off_x = (fy - sea.offset[1] - m * mo.HEIGHT) * TILE
                off_y = (fx - sea.offset[0] - n * mo.WRAP) * TILE
                out.append([0, r[1], *(lib.f2u(v) for v in (a, c, b, d)), r[6], lib.f2u(off_x), lib.f2u(off_y), r[9]])
    for i, r in enumerate(out):  # ids ascending; nothing refers to them
        r[0] = i + 1
    return out, split


def transform(rows, mid: int, x: float, y: float) -> tuple[int, float, float]:
    """CGWorldMap::TransformPosition: the first row whose region holds the point."""
    for r in rows:
        if r[1] == mid and lib.u2f(r[2]) <= x <= lib.u2f(r[4]) and lib.u2f(r[3]) <= y <= lib.u2f(r[5]):
            return r[6], x + lib.u2f(r[7]), y + lib.u2f(r[8])
    return mid, x, y


def self_check(rows, wmc: dict) -> float:
    """Worst error, in frame pixels (1002 wide), over random points of every sea and continent."""
    rng, worst, n = np.random.default_rng(1), 0.0, 0
    maps = {**{mid: f for mid, f in FRAMES.items()}, **{s.map_id: s.offset for s in mo.SEAS}}
    for mid, (ox, oy) in maps.items():
        for _ in range(400):
            tx, ty = rng.uniform(0.01, 63.99, 2)
            gx, gy = tx + ox, ty + oy
            if mid in FRAMES and not (mo.WEST <= gx < mo.WEST + mo.WRAP and mo.TOP <= gy < mo.TOP + mo.HEIGHT):
                continue  # a continent's own tiles past the atlas edge: the client draws them unwrapped
            gx += wrap_shift(gx, mo.WEST, mo.WRAP) * mo.WRAP
            gy += wrap_shift(gy, mo.TOP, mo.HEIGHT) * mo.HEIGHT
            want = ((MARGIN + (gx - mo.WEST) * SCALE) / UNITS_W, (gy - mo.TOP) * SCALE / UNITS_H)
            cid, wx, wy = transform(rows, mid, (32 - ty) * TILE, (32 - tx) * TILE)
            if cid not in wmc:
                continue  # sea point outside every row: the view has no arrow there (as before)
            got = project(cid, wx, wy, wmc)
            worst = max(worst, abs(got[0] - want[0]) * 1002, abs(got[1] - want[1]) * 668); n += 1
    assert n > 3000, n
    print(f"self-check: {n} points")
    return worst


def texture(art: Image.Image) -> Image.Image:
    """4096 x 3072: the art over a blurred backdrop, placed as the units say."""
    w, h = round(mo.WRAP * SCALE * PX), round(UNITS_H * PX)
    vis = (round(UNITS_W * PX), h)
    cover = art.resize((vis[0], round(vis[0] * art.height / art.width)), Image.LANCZOS)
    top = (cover.height - vis[1]) // 2
    back = cover.crop((0, top, vis[0], top + vis[1])).filter(ImageFilter.GaussianBlur(40))
    back = Image.eval(back, lambda v: int(v * 0.45))
    canvas = Image.new("RGB", (4096, 3072), (0, 0, 0))
    canvas.paste(back, (0, 0))
    shadow = Image.new("L", vis, 0)
    x = round(MARGIN * PX)
    shadow.paste(255, (x, 0, x + w, h))
    canvas.paste((0, 0, 0), (0, 0), shadow.filter(ImageFilter.GaussianBlur(24)).point(lambda v: v * 0.6))
    canvas.paste(art.resize((w, h), Image.LANCZOS), (x, 0))
    # The client draws all 4 x 3 tiles; past the frame (1002 x 668 of 1024 x 768) they must be clear, as the stock
    # tiles are, or they show under frames that don't cover that strip.
    canvas = canvas.convert("RGBA")
    alpha = Image.new("L", canvas.size, 0)
    alpha.paste(255, (0, 0, *vis))
    canvas.putalpha(alpha)
    return canvas


def blp_bgra(img: Image.Image) -> bytes:
    """BLP2, colour encoding 3 (BGRA, no palette), full mip chain."""
    levels, mip = [], img.convert("RGBA")
    while True:
        r, g, b, a = mip.split()
        levels.append(Image.merge("RGBA", (b, g, r, a)).tobytes())
        if mip.size == (1, 1):
            break
        mip = mip.resize((max(1, mip.width // 2), max(1, mip.height // 2)), Image.BOX)
    offsets, sizes, at = [], [], 20 + 64 + 64 + 1024
    for lv in levels:
        offsets.append(at)
        sizes.append(len(lv))
        at += len(lv)
    pad = [0] * (16 - len(levels))
    return (b"BLP2" + struct.pack("<I", 1) + bytes((3, 8, 8, 1)) + struct.pack("<II", *img.size)
            + struct.pack("<16I", *offsets, *pad) + struct.pack("<16I", *sizes, *pad) + bytes(1024) + b"".join(levels))


def main() -> None:
    action, art_path = sys.argv[1], Path(sys.argv[2])
    art = Image.open(art_path).convert("RGB")
    assert abs(art.width / art.height - mo.WRAP / mo.HEIGHT) < 0.01, ("art must be the atlas' 4:3", art.size)
    others = sorted(p.name.lower() for p in CLIENT_DATA.glob("[pP]atch-*.[mM][pP][qQ]"))  # patch.MPQ etc. load first
    assert others[-1] == PATCH.name.lower() or PATCH.name.lower() > others[-1], ("not last", others[-1])

    cf = lib.ClientFiles(CLIENT_DATA, HERE)
    cf.archives = [p for p in cf.archives if p.name.lower() != PATCH.name.lower()]
    cf.open()
    wmc_db = lib.Dbc(cf.read("DBFilesClient\\WorldMapContinent.dbc"))
    wmt_db = lib.Dbc(cf.read("DBFilesClient\\WorldMapTransforms.dbc"))
    print(f"underneath: WorldMapContinent {cf.provider('DBFilesClient/WorldMapContinent.dbc')}, "
          f"WorldMapTransforms {cf.provider('DBFilesClient/WorldMapTransforms.dbc')}")

    wmc = {}
    for r in wmc_db.rows:
        if r[1] in FRAMES:
            off0, off1 = continent_offsets(*FRAMES[r[1]])
            r[6:9] = [lib.f2u(off0), lib.f2u(off1), lib.f2u(SCALE)]
            wmc[r[1]] = (off0, off1, SCALE)
    assert set(wmc) == set(FRAMES), wmc
    rows, split = retarget(wmt_db.rows)
    sea_rows = sum(1 for r in rows if r[1] in SEA_IDS)
    print(f"scale {SCALE:.4f} units/tile, margin {MARGIN:.3f} units; continents {wmc}")
    print(f"WorldMapTransforms: {len(wmt_db.rows)} -> {len(rows)} rows ({sea_rows} sea rows, {split} added by wrap splits)")
    worst = self_check(rows, wmc)
    print(f"self-check: worst arrow error {worst:.3f} frame px")
    assert worst < 0.5, worst

    tex = texture(art)
    tex.save(HERE / "world-art-preview.png")
    if action != "install":
        return
    wmt_db.rows = rows
    files = {"DBFilesClient\\WorldMapContinent.dbc": wmc_db.to_bytes(),
             "DBFilesClient\\WorldMapTransforms.dbc": wmt_db.to_bytes()}
    for i in range(12):
        x, y = i % 4 * 1024, i // 4 * 1024
        files[f"Interface\\WorldMap\\World\\World{i + 1}.blp"] = blp_bgra(tex.crop((x, y, x + 1024, y + 1024)))
    PATCH.unlink(missing_ok=True)
    storm = lib.storm()
    storm.create_archive(PATCH, files, compress=True)
    handle = lib.open_ro(PATCH)
    for name, data in files.items():
        assert storm.read(handle, name) == data, f"read-back failed: {name}"
    print(f"installed {PATCH} ({PATCH.stat().st_size / 1e6:.0f} MB)")


if __name__ == "__main__":
    main()
