"""Seamless Ocean: low-detail horizon (WDL) tiles for the seas' land, so the client draws distant land past
terrainDetailDistance (wowdecomp, 2026-12-14). The open-ocean seas shipped empty WDLs and no sea's WDL had the Retail
places, which the client streams in at runtime: past the detail distance there was nothing to draw.

Each sea tile with land (as the client reads it: the sea patches and the SeamlessPlaces MPQs) is sampled into a WDL
tile: the 17x17 grid at chunk corners, the 16x16 at chunk centres. Tiles the sea's WDL already has (a continent's) are
kept. Writes one patch sorting after every sea patch. Run with WoW closed.

  python make_horizon.py check     # the sampler reproduces Azeroth.wdl from Azeroth's own tiles
  python make_horizon.py plan      # what each sea gets
  python make_horizon.py install
  python make_horizon.py uninstall
"""
from __future__ import annotations

import os
import shutil
import struct
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import make_ocean_maps as mo  # noqa: E402
from make_places import ALL, FOREVER, rects  # noqa: E402
import place_server  # noqa: E402

WORK = Path(os.environ.get("ESTERIA_SEA_WORK", r"G:\RetroportWork\great-sea"), "horizon")  # the probe's prepared tiles
PATCH = mo.base.CLIENT_DATA / ("Patch-" + "Z" * 32 + "SeamlessHorizon.MPQ")  # after every Z*31 sea patch


def sample(adt: bytes) -> np.ndarray | None:
    """The tile's 545 WDL heights (17x17 then 16x16), or None if it lacks a full set of chunks."""
    outer, inner = np.zeros((17, 17)), np.zeros((16, 16))
    seen = 0
    for tag, o, _s in mo.chunks(adt):
        if tag != "MCNK":
            continue
        ix, iy = struct.unpack_from("<II", adt, o + 12)
        base = struct.unpack_from("<f", adt, o + 8 + 0x68 + 8)[0]
        ofs = struct.unpack_from("<I", adt, o + 8 + 0x14)[0]
        v = np.frombuffer(adt, "<f4", 145, o + ofs + 8) + base
        grid = v.reshape(-1)[[r * 17 + c for r in range(9) for c in range(9)]].reshape(9, 9)
        outer[iy, ix] = grid[0, 0]
        if ix == 15:
            outer[iy, 16] = grid[0, 8]
        if iy == 15:
            outer[16, ix] = grid[8, 0]
        if ix == 15 and iy == 15:
            outer[16, 16] = grid[8, 8]
        inner[iy, ix] = grid[4, 4]
        seen += 1
    if seen != 256:
        return None
    return np.concatenate([outer.reshape(-1), inner.reshape(-1)])


def wdl_tiles(wdl: bytes) -> tuple[int, tuple[int, ...]]:
    maof = next(o for t, o, _s in mo.chunks(wdl) if t == "MAOF") + 8
    return maof, struct.unpack_from("<4096I", wdl, maof)


def check(cf) -> None:
    wdl = cf.read(r"World\Maps\Azeroth\Azeroth.wdl")
    _maof, offs = wdl_tiles(wdl)
    worst, done = 0.0, 0
    for i in range(0, 4096, 37):  # a spread of Azeroth's tiles that have both
        x, y = i % 64, i // 64
        adt = cf.read(rf"World\Maps\Azeroth\Azeroth_{x}_{y}.adt") if offs[i] else None
        if not adt or done == 5:
            continue
        done += 1
        mine = sample(adt)
        theirs = np.frombuffer(wdl, "<i2", 545, offs[y * 64 + x] + 8).astype(float)
        err = np.abs(np.rint(mine) - theirs)
        print(f"  Azeroth {x},{y}: outer max error {err[:289].max():.0f}, inner {err[289:].max():.0f} "
              f"(heights {theirs.min():.0f}..{theirs.max():.0f})")
        worst = max(worst, err[:289].max())
    assert done == 5 and worst <= 2, "the sampler does not match Blizzard's WDL"


def place_tiles(places=ALL) -> dict[int, set[tuple[int, int]]]:
    """Each sea's tiles that hold a place (the same mapping as make_places.rows)."""
    out: dict[int, set] = {}
    for _name, _wdt, gx, gy, w, h, dx, dy, tiles in places:
        for x0, y0, x1, y1 in rects(gx, gy, w, h, dx, dy, tiles):
            for sea in mo.SEAS:
                for k in (0, mo.WRAP, -mo.WRAP):
                    for j in (0, mo.HEIGHT, -mo.HEIGHT):
                        sx, sy = dx + k - sea.offset[0], dy + j - sea.offset[1]
                        out.setdefault(sea.map_id, set()).update(
                            (x + sx, y + sy) for x in range(x0, x1 + 1) for y in range(y0, y1 + 1)
                            if 0 <= x + sx < 64 and 0 <= y + sy < 64)
    return out


def sea_heights(sea, todo) -> dict[tuple[int, int], np.ndarray]:
    """The WDL heights of the sea's place tiles as the client prepares them, kept as one small file per sea: a prepared
    tile is a full ADT (~5 MB), so they are sampled and removed sea by sea (all of them filled G: on 2026-12-14)."""
    cache = WORK / f"{sea.map_id}.npz"
    if cache.exists():
        return {tuple(map(int, k.split("_"))): v for k, v in np.load(cache).items()}
    into = WORK / str(sea.map_id) / "files"
    folder = into / "world/maps" / sea.directory.lower()
    out = {}
    for i in range(0, len(todo), 100):  # a batch at a time: G: has room for a few hundred prepared tiles
        part = todo[i:i + 100]
        if not folder.exists() or not all((folder / f"{sea.directory.lower()}_{x}_{y}.adt").exists() for x, y in part):
            WORK.mkdir(parents=True, exist_ok=True)
            place_server.probe(WORK, [f"World\\Maps\\{sea.directory}\\{sea.directory}_{x}_{y}.adt" for x, y in part], into)
        for x, y in part:
            f = folder / f"{sea.directory.lower()}_{x}_{y}.adt"
            z = sample(f.read_bytes()) if f.exists() else None
            if z is not None:
                out[(x, y)] = z
            f.unlink(missing_ok=True)
    failed = len(todo) - len(out)
    np.savez(cache, **{f"{x}_{y}": v for (x, y), v in out.items()})
    shutil.rmtree(WORK / str(sea.map_id), ignore_errors=True)
    print(f"  {len(out)} sampled, {failed} not prepared (outside the sea's plan or failed)")
    return out


def forever_heights(sea, todo):
    """Forever terrain has a separate source and sea-level mask. Never use the Retail height cache for it."""
    if not todo:
        return {}
    WORK.mkdir(parents=True, exist_ok=True)
    into = WORK / f"forever-{sea.map_id}"
    names = [rf"World\Maps\{sea.directory}\{sea.directory}_{x}_{y}.adt" for x, y in todo]
    place_server.probe(WORK, names, into, forever=True)
    out = {}
    for tile, name in zip(todo, names):
        z = sample((into / name.lower()).read_bytes())
        if z is None:
            raise ValueError(f"Incomplete Forever horizon tile: {name}")
        out[tile] = z
    return out


def build(cf) -> dict[str, bytes]:
    files = {}
    retail = place_tiles()
    forever = place_tiles(FOREVER)
    for sea in mo.SEAS:
        extra = forever.get(sea.map_id, set())
        tiles = retail.get(sea.map_id, set()) | extra
        name = sea.folder(sea.directory) + ".wdl"
        wdl = bytearray(cf.read(name))
        maof, offs = wdl_tiles(bytes(wdl))
        added = 0
        todo = sorted(t for t in tiles if not offs[t[1] * 64 + t[0]])  # not the continent's own
        heights = sea_heights(sea, [t for t in todo if t not in extra])
        heights.update(forever_heights(sea, [t for t in todo if t in extra]))
        for x, y in todo:
            z = heights.get((x, y))
            if z is None or z.max() <= 0.5:
                continue
            struct.pack_into("<I", wdl, maof + (y * 64 + x) * 4, len(wdl))
            wdl += b"ERAM" + struct.pack("<I", 1090) + np.clip(np.rint(z), -32768, 32767).astype("<i2").tobytes()
            wdl += b"OHAM" + struct.pack("<I", 32) + bytes(32)  # the client reads the chunk after MARE
            added += 1
        print(f"map {sea.map_id} {sea.directory}: {len(tiles)} place tiles, {added} horizon tiles added")
        if added:
            files[name] = bytes(wdl)
    return files


def main() -> None:
    action = sys.argv[1] if len(sys.argv) > 1 else "plan"
    if action in ("install", "uninstall") and PATCH.exists():
        PATCH.unlink()
    if action == "uninstall":
        print(f"removed {PATCH.name}")
        return
    cf = mo.lib.ClientFiles(mo.base.CLIENT_DATA, HERE).open()
    check(cf)
    if action == "check":
        return
    files = build(cf)
    if action != "install":
        return
    storm = mo.lib.storm()
    storm.create_archive(PATCH, files, compress=True)
    handle = mo.lib.open_ro(PATCH)
    for n, data in files.items():
        assert storm.read(handle, n) == data, f"patch read-back failed: {n}"
    print(f"installed {PATCH} ({len(files)} WDLs)")


if __name__ == "__main__":
    main()
