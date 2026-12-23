"""Minimap pictures for the remastered cities (Stormwind, Undercity), whose models have other pieces than stock's.

  python remaster_minimaps.py plan          # counts, writes nothing
  python remaster_minimaps.py stage <dir>   # copy of the live ...WorldMapAreas.MPQ with the corrected list

The client finds a building's pictures by piece number (<model>_<piece>_<x>_<y> in md5translate.trs), and a whole city's
picture (Stormwind's streets) by the number of pieces. patch-I's remasters changed both, so the streets went black and
rooms showed other rooms. Each piece gets the pictures of the stock piece in the same place. Rooms without one, and the
whole-city picture (the remaster changed the keep, walls and more), are drawn from the model by wmo_topdown.py.
make_place_maps.py runs this too, as it owns the live list.
"""
from __future__ import annotations

import math
import re
import shutil
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image

import make_sea_map_ui as ui
import wmo_topdown
from make_test_map import CLIENT_DATA, lib

CITIES = (r"WMO\Azeroth\Buildings\Stormwind\Stormwind", r"WMO\Lorderon\Undercity\Undercity")
STOCK = {"common.mpq", "common-2.mpq", "expansion.mpq", "lichking.mpq", "patch.mpq", "patch-2.mpq", "patch-3.mpq"}
QUAD = 128.0  # yards a 256 px picture covers (wowdecomp MapObj.cpp GetMinimapQuads)
SHIFT = 4.0  # yards a piece may have moved and still use its old picture


def stock_files() -> lib.ClientFiles:
    cf = lib.ClientFiles(CLIENT_DATA, Path(__file__).resolve().parent)
    cf.archives = [p for p in cf.archives if p.name.lower() in STOCK]
    cf.open()
    return cf


def pieces(cf, city: str) -> tuple[tuple, list[tuple], list[int]]:
    """The model's bounding box and each piece's, as (min x, y, z, max x, y, z), and which pieces are outdoors."""
    root = cf.read(f"World\\{city}.wmo")
    head = root.index(b"DHOM") + 8
    count = struct.unpack_from("<I", root, head + 4)[0]
    boxes, outdoors = [], []
    for i in range(count):
        group = cf.read(f"World\\{city}_{i:03d}.wmo")
        at = group.index(b"PGOM") + 8
        boxes.append(struct.unpack_from("<6f", group, at + 12))
        if struct.unpack_from("<I", group, at + 8)[0] & 0x48:
            outdoors.append(i)
    return struct.unpack_from("<6f", root, head + 36), boxes, outdoors


def grid(box: tuple) -> tuple:
    """How the client cuts a box into pictures: how many each way, and their pixel sizes."""
    out = []
    for axis in (0, 1):
        size = (box[axis + 3] - box[axis]) / QUAD
        out += [math.ceil(size), min(256, max(32, 1 << max(0, math.ceil(math.log2(size * 256)))))]
    return tuple(out)


def match(box: tuple, old: list[tuple]) -> int | None:
    """The stock piece in the same place whose pictures fit this one."""
    def moved(o):
        return max(abs(a - b) for a, b in zip(box, o))
    near = [i for i, o in enumerate(old) if grid(o) == grid(box) and moved(o) < SHIFT]
    return min(near, key=lambda i: moved(old[i]), default=None)


def drawn(model, city: str, number: int, groups: list[int], box: tuple, water=()) -> dict[str, tuple[str, bytes]]:
    """List name -> image name and image, for each picture of the box the client will ask for as `number`."""
    nx, px, ny, py = grid(box)
    x0, y0 = box[:2]
    whole = model.draw(groups, (x0, y0, x0 + nx * px / 2, y0 + ny * py / 2), water)
    out = {}
    for x in range(nx):
        for y in range(ny):
            part = whole[x * px:(x + 1) * px, y * py:(y + 1) * py]
            if part[..., 3].any():  # the picture's columns are x, its rows run from high y to low
                tile = f"{number:03d}_{x:02d}_{y:02d}.blp"
                image = f"{ui.OUT_DIR}\\{city.rpartition(chr(92))[2]}\\{tile}"
                assert len(image) < 40  # the client's MINIMAPMD5NAME
                out[f"{city}_{tile}"] = image, ui.encode_blp(Image.fromarray(np.rot90(part).copy()))
    return out


def retarget(lines: list[str], city: str, want: dict[int, int], extra: dict[str, str]) -> list[str]:
    """Replaces the city's lines: piece `new` gets the pictures listed for piece want[new], then the extra lines."""
    line = re.compile(re.escape(city) + r"_(\d{3})_(\d+_\d+\.blp)\t(.+)", re.I)
    pictures, at = {}, None
    for i, text in enumerate(lines):
        if m := line.fullmatch(text):
            at = i if at is None else at
            pictures.setdefault(int(m[1]), []).append((m[2], m[3]))
    new = [f"{city}_{n:03d}_{tile}\t{image}" for n, o in sorted(want.items()) for tile, image in pictures.get(o, [])]
    new += [f"{name}\t{image}" for name, image in extra.items()]
    kept = [text for text in lines if not line.fullmatch(text)]
    return kept[:at] + new + kept[at:]


def fix(cf, trs: bytes) -> tuple[bytes, dict[str, bytes]]:
    """The corrected list and the drawn images. `trs` must have stock's city lines (never an already corrected list)."""
    stock, lines, images = stock_files(), trs.decode("latin-1").split("\r\n"), {}
    for city in CITIES:
        (old_box, old, _), (new_box, new, outdoors) = pieces(stock, city), pieces(cf, city)
        want = {i: o for i, box in enumerate(new) if (o := match(box, old)) is not None}
        model, new_images = wmo_topdown.Model(cf, f"World\\{city}"), {}
        rooms = [i for i in range(len(new)) if i not in want and i not in outdoors]
        for i in rooms:
            new_images |= drawn(model, city, i, [i], new[i])
        if any(text.lower().startswith(f"{city}_{len(old)}_".lower()) for text in lines):  # it has a city picture
            water = wmo_topdown.Model(stock, f"World\\{city}").water(len(old))  # the remaster's is terrain water
            new_images |= drawn(model, city, len(new), outdoors, new_box, water)
        lines = retarget(lines, city, want, {name: image for name, (image, _) in new_images.items()})
        images |= {f"Textures\\Minimap\\{image}": data for image, data in new_images.values()}
        print(f"{city.rpartition(chr(92))[2]}: {len(old)} -> {len(new)} pieces, {len(want)} matched to a stock piece, "
              f"{len(rooms)} rooms drawn, {len(new_images)} images")
    return "\r\n".join(lines).encode("latin-1"), images


def main() -> None:
    import make_place_maps as places
    live = lib.ClientFiles(CLIENT_DATA, Path(__file__).resolve().parent)
    live.open()
    trs = live.read(places.TRS)
    assert Path(live.provider(places.TRS)).name == places.PATCH.name, live.provider(places.TRS)
    stock_names = stock_files().read(places.TRS).decode("latin-1").split("\r\n")
    have = set(trs.decode("latin-1").split("\r\n"))
    for city in CITIES:
        assert all(s in have for s in stock_names if s.lower().startswith(city.lower() + "_")), "already corrected"
    fixed, images = fix(live, trs)
    if sys.argv[1:2] == ["stage"]:
        out = Path(sys.argv[2]) / places.PATCH.name
        out.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(places.PATCH, out)
        lib.storm().replace_archive_entries(out, {places.TRS: fixed, **images})
        handle = lib.open_ro(out)
        for name, data in {places.TRS: fixed, **images}.items():
            assert lib.storm().read(handle, name) == data, name
        print(f"staged {out}")


if __name__ == "__main__":
    main()
