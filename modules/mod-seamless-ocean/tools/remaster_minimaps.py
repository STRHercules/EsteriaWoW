"""Minimap pictures for the remastered cities (Stormwind, Undercity), whose models have other pieces than stock's.

  python remaster_minimaps.py plan          # counts, writes nothing
  python remaster_minimaps.py stage <dir> [<MPQ>]   # corrected copy of ...WorldMapAreas.MPQ, the live one or <MPQ>

The client finds a building's pictures by piece number (<model>_<piece>_<x>_<y> in md5translate.trs). patch-I's
remasters changed the numbers, so rooms showed other rooms. Each piece gets the pictures of the stock piece in the
same place, and rooms without one are drawn from the model by wmo_topdown.py.

Stormwind's streets had a picture of the whole city, used on the model only: on terrain, which the remaster mixes in,
the client shows the outdoor map at another zoom. So the streets now always use the outdoor map (WMOAreaTable), and the
remastered city is drawn onto it. make_place_maps.py runs this too, as it owns the live list.
"""
from __future__ import annotations

import io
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
AREAS = "DBFilesClient\\WMOAreaTable.dbc"
CITY_PICTURE = 0x18  # WMOAreaTable flags of a model that uses a whole-city picture
OUTDOOR_MAP = 0x20  # WMOAreaTable flag of a piece that always uses the outdoor map
# Cities drawn onto the outdoor map: the map, and the model's x, z and turn in its ADTs (MODF).
OUTDOOR = {CITIES[0]: ("Azeroth", 16527.4, 25998.3, 38.5)}
ADT = 1600 / 3  # yards an outdoor map square covers
ADT_PIXELS = 1024  # stock has 256, too coarse to read streets on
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


def drawn(model, city: str, number: int, groups: list[int], box: tuple) -> dict[str, tuple[str, bytes]]:
    """List name -> image name and image, for each picture of the box the client will ask for as `number`."""
    nx, px, ny, py = grid(box)
    x0, y0 = box[:2]
    whole = model.draw(groups, (x0, y0, x0 + nx * px / 2, y0 + ny * py / 2))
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


def to_model(city: str, x: float, z: float) -> tuple[float, float]:
    """The model's x and y at a place in the ADTs' coordinates."""
    _, x0, z0, turn = OUTDOOR[city]
    c, s = math.cos(math.radians(90 - turn)), math.sin(math.radians(90 - turn))
    return (x - x0) * c + (z - z0) * s, (x - x0) * s - (z - z0) * c


def outdoors_drawn(cf, city: str, lines: list[str], whole: np.ndarray, box: tuple) -> dict[str, tuple[str, bytes]]:
    """List name -> image name and image, for each outdoor map square with the city drawn on it."""
    name = OUTDOOR[city][0]
    square = re.compile(name + r"\\map(\d+)_(\d+)\.blp\t(.+)", re.I)
    alpha = whole[..., 3:].astype(np.float32) / 255
    layer = [Image.fromarray(band) for band in np.moveaxis(np.dstack([whole[..., :3] * alpha, alpha]), 2, 0)]
    step, out = ADT / ADT_PIXELS, {}
    for text in lines:
        if not (m := square.fullmatch(text)):
            continue
        x, z = int(m[1]) * ADT, int(m[2]) * ADT
        at, right, down = (to_model(city, *p) for p in ((x, z), (x + step, z), (x, z + step)))
        # An image column is the model's y, a row its x, both 2 pixels a yard.
        affine = [v for a in (1, 0) for v in (2 * (right[a] - at[a]), 2 * (down[a] - at[a]), 2 * (at[a] - box[a]))]
        size = (ADT_PIXELS, ADT_PIXELS)
        *color, cover = (np.asarray(b.transform(size, Image.AFFINE, affine, Image.BILINEAR)) for b in layer)
        if cover.max() < 0.5:
            continue
        old = Image.open(io.BytesIO(cf.read(f"Textures\\Minimap\\{m[3]}"))).convert("RGB").resize(size, Image.BICUBIC)
        new = np.dstack(color) + np.asarray(old) * (1 - cover[..., None])
        image = f"{ui.OUT_DIR}\\{city.rpartition(chr(92))[2]}\\map{m[1]}_{m[2]}.blp"
        assert len(image) < 40  # the client's MINIMAPMD5NAME
        out[text.partition("\t")[0]] = image, ui.encode_blp(Image.fromarray(np.clip(new, 0, 255).astype(np.uint8)))
    return out


def one_map(dbc: bytes, wmo: int, streets: set[int]) -> bytes:
    """WMOAreaTable with these pieces (group ids) of the model on the outdoor map. Rooms use their own pictures."""
    count, _, size = struct.unpack_from("<3I", dbc, 4)
    out, rows = bytearray(dbc), 0
    for at in range(20, 20 + count * size, size):
        model, _, group = struct.unpack_from("<3i", dbc, at + 4)
        flags = struct.unpack_from("<I", dbc, at + 36)[0]
        if model == wmo and group == -1:
            struct.pack_into("<I", out, at + 36, flags & ~CITY_PICTURE)
            rows += 1
        elif model == wmo and group in streets:  # arches count as rooms otherwise, and have no picture
            struct.pack_into("<I", out, at + 36, flags | OUTDOOR_MAP)
    assert rows, f"no WMOAreaTable row for model {wmo}"
    return bytes(out)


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
    """The corrected list, and the drawn images and WMOAreaTable.

    `trs` must have stock's city lines (never an already corrected list)."""
    stock, lines, files = stock_files(), trs.decode("latin-1").split("\r\n"), {}
    for city in CITIES:
        (old_box, old, _), (new_box, new, outdoors) = pieces(stock, city), pieces(cf, city)
        want = {i: o for i, box in enumerate(new) if (o := match(box, old)) is not None}
        model, new_images = wmo_topdown.Model(cf, f"World\\{city}"), {}
        rooms = [i for i in range(len(new)) if i not in want and i not in outdoors]
        for i in rooms:
            new_images |= drawn(model, city, i, [i], new[i])
        if city in OUTDOOR:
            water = wmo_topdown.Model(stock, f"World\\{city}").water(len(old))  # the remaster's is terrain water
            box = (*new_box[:2], *(a + math.ceil(b - a) for a, b in zip(new_box[:2], new_box[3:5])))
            squares = outdoors_drawn(cf, city, lines, model.draw(outdoors, box, water), box)
            lines = [f"{n}\t{squares[n][0]}" if (n := text.partition("\t")[0]) in squares else text for text in lines]
            files |= {f"Textures\\Minimap\\{image}": data for image, data in squares.values()}
            root = cf.read(f"World\\{city}.wmo")
            groups = (cf.read(f"World\\{city}_{i:03d}.wmo") for i in outdoors)
            streets = {struct.unpack_from("<I", g, g.index(b"PGOM") + 8 + 56)[0] for g in groups}
            wmo = struct.unpack_from("<I", root, root.index(b"DHOM") + 8 + 32)[0]
            files[AREAS] = one_map(files.get(AREAS) or cf.read(AREAS), wmo, streets)
            print(f"{len(squares)} outdoor map squares drawn")
        lines = retarget(lines, city, want, {name: image for name, (image, _) in new_images.items()})
        files |= {f"Textures\\Minimap\\{image}": data for image, data in new_images.values()}
        print(f"{city.rpartition(chr(92))[2]}: {len(old)} -> {len(new)} pieces, {len(want)} matched to a stock piece, "
              f"{len(rooms)} rooms drawn, {len(new_images)} images")
    return "\r\n".join(lines).encode("latin-1"), files


def main() -> None:
    import make_place_maps as places
    live = lib.ClientFiles(CLIENT_DATA, Path(__file__).resolve().parent)
    live.open()
    base = Path(sys.argv[3]) if len(sys.argv) > 3 else places.PATCH
    trs = lib.storm().read(lib.open_ro(base), places.TRS)
    assert Path(live.provider(places.TRS)).name == places.PATCH.name, live.provider(places.TRS)
    stock_names = stock_files().read(places.TRS).decode("latin-1").split("\r\n")
    have = set(trs.decode("latin-1").split("\r\n"))
    for city in CITIES:
        assert all(s in have for s in stock_names if s.lower().startswith(city.lower() + "_")), "already corrected"
    fixed, files = fix(live, trs)
    if sys.argv[1:2] == ["stage"]:
        out = Path(sys.argv[2]) / places.PATCH.name
        out.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(base, out)
        lib.storm().replace_archive_entries(out, {places.TRS: fixed, **files})
        handle = lib.open_ro(out)
        for name, data in {places.TRS: fixed, **files}.items():
            assert lib.storm().read(handle, name) == data, name
        print(f"staged {out}")


if __name__ == "__main__":
    main()
