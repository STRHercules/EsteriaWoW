"""Minimaps, zone names and zone maps for the Great Sea places (client patch only, no client code).

  python make_place_maps.py plan      # checks and counts, writes nothing
  python make_place_maps.py install   # writes the patch (WoW closed), then rerun make_world_art.py install

Retail places (make_places.py) load natively, but their sea tiles still pointed at the generic ocean minimap image,
their Retail area IDs were dropped (the client keeps only area IDs its AreaTable knows: RetailTerrain SetAreaFilter)
and they had no zone maps. Built here, all from the local Retail install on T: (never downloaded) and Retail's own
tables (wago CSVs in G:/garrison-build/ref):
- Minimap: each place tile's own Retail minimap (WDT MAID), 256 px palettized, keyed by FileDataID; md5translate.trs
  lines for the sea tiles point at it. City of Karma (no images of its own) is rendered from its sea tiles.
- AreaTable: every Retail area ID in the places, at Retail ID + AREA_BASE (the client moves place chunks' area IDs
  there, wowdecomp RetailTerrain kPlaceAreaBase: many Retail IDs are our own IDs for other areas), as a copy of the
  Great Sea's row 214 (same flags, so flying etc. behave as on the surrounding sea) with Retail's name and parent.
- Zone maps: one WorldMapArea row per Retail zone UiMap (types 3 and 6) of each place, art from UiMapArtTile scaled
  to 1002 x 668, MapID = the sea that owns the zone's centre, listed under the continent the sea's transform blocks
  give the place. The client's zone view needs the player's transformed map to be that continent
  (CGWorldMap::GetWorldPosition), so each place gets WorldMapTransforms rows ahead of its sea's blocks, as
  make_islands.py does for the islands. shortcut: a zone shows the arrow only on its own sea; a zone across a sea
  seam (listed in the plan output) has none on the other side; one row per sea and zone would list it twice.

Zephras Isle (Forever, floating) adds its own minimaps and area rows the same way, from
G:/RetroportWork/great-sea/zephras/maps (python place_server.py forever-maps <work>); its areas come from Forever's
AreaTable and sit at Forever ID + AREA_BASE (checked: no Retail place uses those IDs). Its zone map is Forever's
own (UiMap rows and art saved there by forever-maps), built like a Retail one.

The patch sorts after the island patch and before WorldMapArt (which retargets the transforms rows written here).
It carries whole copies of AreaTable, WorldMapArea, WorldMapTransforms and md5translate.trs: rebuild it after any
patch that changes those, then rebuild make_world_art.py.
"""
from __future__ import annotations

import collections
import csv
import io
import gzip
import json
import os
import struct
import sys
import types
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import make_islands as mi  # noqa: E402
import make_ocean_maps as mo  # noqa: E402
import make_sea_map_ui as ui  # noqa: E402
import make_world_art as wa  # noqa: E402
import remaster_minimaps  # noqa: E402
from make_places import ALL, FOREVER, GARRISON_AREAS, GARRISON_FRAME, GARRISON_MAPS, GARRISONS, LATER, ROUND2, garrison_map_rows, rects, rows as place_rows  # noqa: E402
from make_test_map import CLIENT_DATA, lib  # noqa: E402

PATCH = CLIENT_DATA / ("Patch-" + "Z" * 40 + "WorldMapAreas.MPQ")  # sorts before ...WorldMapArt.MPQ
REF = Path(os.environ.get("ESTERIA_WAGO_TABLES", r"G:\garrison-build\ref"))  # wago_<table>.csv
RETAIL = os.environ.get("ESTERIA_RETAIL", r"T:\World of Warcraft")
CASC = str(HERE.parents[2] / "RaceGuide/sources/Converter")  # wotlkconv CascStorage
TRS = ui.TRS
TILE = mo.TILE
SEA_AREA = 214  # The Great Sea: template for new areas
AREA_BASE = 100000  # = wowdecomp Engine/Source/Retail/RetailTerrain.h kPlaceAreaBase; change both together
MAP_OF_WDT = {805681: 870, 957721: 1220, 1436413: 1642, 1433921: 1643, 3694921: 2444, 4540695: 2552,
              1819921: 1879, 1832179: 1892, 1821844: 1883, 1821204: 1882, 1702779: 1813, 1838370: 1893,
              1841511: 1897, 1845569: 1898, 842315: 1116, **{r["wdt"]: r["map"] for r in ROUND2}}
SEAS = {s.map_id: s for s in mo.SEAS}
FOREVER_MAPS = Path(os.environ.get("ESTERIA_SEA_WORK", r"G:\RetroportWork\great-sea"), "zephras/maps")  # place_server.py forever-maps
KARMA = next(i for i in mi.ISLANDS if i.map_id == 1412)


def locale_areas(at: lib.Dbc) -> int:
    """Adds the AreaTable rows only Data/enUS archives have (Cataclysm-era city areas such as 5390 The Canals).

    lib.ClientFiles ranks those archives below the root patches, so `at` came from a root patch without them and this
    patch, which the client reads last, dropped them: terrain on those areas then had no zone, so no zone text and no
    General/Trade/LFG channels. Rows this table already has win.
    """
    have, added = at.ids(), 0
    for mpq in sorted((CLIENT_DATA / "enUS").glob("*.[mM][pP][qQ]"), key=lambda p: p.name.lower()):
        handle = lib.open_ro(mpq)
        data = lib.read_member(handle, "DBFilesClient\\AreaTable.dbc")
        lib.storm().dll.SFileCloseArchive(handle)
        if not data:
            continue
        src = lib.Dbc(data)
        assert src.fields == at.fields, (mpq.name, src.fields)
        for row in src.rows:
            if row[0] not in have:
                row = list(row)
                row[11:27] = [at.add_str(src.text(v)) for v in row[11:27]]  # AreaName_lang, 16 locales
                at.rows.append(row)
                have.add(row[0])
                added += 1
    return added


def table(name: str) -> list[dict]:
    with open(REF / f"wago_{name}.csv", encoding="utf-8") as f:
        return list(csv.DictReader(f))


def maid(st, wdt: int) -> bytes:
    b = st.read_file_id(wdt)
    o = b.find(b"DIAM")
    return b[o + 8:o + 8 + struct.unpack_from("<I", b, o + 4)[0]]


def local(sea, g: tuple[int, int]) -> tuple[int, int]:
    return mo.target_tile(SEAS[1462], sea, g)  # 1462's frame is the atlas origin


def taken(place) -> set[tuple[int, int]]:
    name, wdt, gx, gy, w, h, dx, dy, tiles = place
    return {(x, y) for x0, y0, x1, y1 in rects(gx, gy, w, h, dx, dy, tiles)
            for x in range(x0, x1 + 1) for y in range(y0, y1 + 1)}


# ---------------------------------------------------------------- minimap

def minimap_lines(st) -> tuple[dict[str, str], dict[str, int]]:
    """Sea tile key -> our image, image -> Retail minimap FileDataID, for every frame tile a place shows in."""
    maids, want, images = {}, {}, {}
    # the garrison rows last: their own tile wins over Draenor's (open world and the six garrison maps)
    for line in place_rows() + place_rows(None, GARRISONS) + garrison_map_rows():
        d, wdt, sx, sy, _i, x0, y0, x1, y1 = (int(v) if k else v for k, v in enumerate(line.split("  #")[0].split(";")))
        m = maids.setdefault(wdt, maid(st, wdt))
        for x in range(x0, x1 + 1):
            for y in range(y0, y1 + 1):
                hx, hy = x + sx, y + sy
                if not (0 <= hx < 64 and 0 <= hy < 64):
                    continue
                root, fdid = struct.unpack_from("<I", m, (y * 64 + x) * 32)[0], struct.unpack_from("<I", m, (y * 64 + x) * 32 + 28)[0]
                if root and fdid:
                    image = f"{ui.OUT_DIR}\\Places\\{fdid}.blp"
                    want[ui.tile_key(d, hx, hy)] = image
                    images[image] = fdid
    return want, images


def karma_tiles() -> list[tuple[int, int]]:
    return [KARMA.to(t) for t in KARMA.tiles()] + mi.shore_tiles(KARMA)


def point_trs(trs: bytes, want: dict[str, str]) -> tuple[bytes, int, int]:
    """Rewrites the existing lines, as make_islands.minimap does, and adds the ones a sea lacks (the South-West
    Sea's lines stop at row 29, Draenor reaches 51) after the first line, ahead of the stock file's ending."""
    lines = trs.decode("latin-1").split("\r\n")
    want = {k.lower(): (k, v) for k, v in want.items()}
    seen = set()
    for i, ln in enumerate(lines):
        key = ln.partition("\t")[0]
        if key.lower() in want:
            lines[i] = key + "\t" + want[key.lower()][1]
            seen.add(key.lower())
    new = [f"{k}\t{v}" for low, (k, v) in want.items() if low not in seen]
    lines[1:1] = new
    return "\r\n".join(lines).encode("latin-1"), len(seen), len(new)


# ---------------------------------------------------------------- areas

def tile_areas() -> dict[tuple[int, int], list[int]]:
    """Global tile -> its 256 chunk area IDs, from the places' Retail root ADTs (MCNK area IDs, read once from
    Retail 12.1.5)."""
    areas = json.loads(gzip.decompress((HERE / "retail_areas.json.gz").read_bytes()))
    return {tuple(map(int, k.split(","))): v for k, v in areas.items()}


def place_areas(tiles: dict) -> dict[int, tuple[int, int]]:
    """Retail area ID -> a global tile it is on."""
    out = {}
    for g, v in tiles.items():
        for a in v:
            if a:
                out.setdefault(a, g)
    return out


def add_areas(at: lib.Dbc, retail: dict[str, dict], used: dict[int, tuple[int, int]]) -> tuple[list[int], list[int]]:
    have = {r[0]: r for r in at.rows}
    base = have[SEA_AREA]
    clashes = sorted(a for a in used if a + AREA_BASE in have)
    assert not clashes, ("place area range already used", clashes[:5])
    new = sorted(a for a in used if str(a) in retail)
    bit = max(r[3] for r in at.rows) + 1
    for a in new:
        r = list(base)
        rec = retail[str(a)]
        parent = int(rec["ParentAreaID"])
        r[0], r[1] = a + AREA_BASE, mo.owner(*used[a])
        r[2] = parent + AREA_BASE if parent in used else 0
        r[3] = bit
        bit += 1
        lib.set_loc(at, r, 11, rec["AreaName_lang"], base[27])
        at.rows.append(r)
    return new, clashes


# ---------------------------------------------------------------- zone maps

class Zone:
    def __init__(self, place, ui_map: dict, art: str, region: dict, area: int):
        self.place, self.ui_map, self.art, self.area = place, ui_map, art, area
        u0, v0, u1, v1 = (float(region[k]) for k in ("UiMin_0", "UiMin_1", "UiMax_0", "UiMax_1"))
        xmin, ymin, xmax, ymax = (float(region[k]) for k in ("Region_0", "Region_1", "Region_3", "Region_4"))
        w, h = (ymax - ymin) / (u1 - u0), (xmax - xmin) / (v1 - v0)
        self.left, self.top = ymax + u0 * w, xmax + v0 * h  # Retail world: Y at the art's left, X at its top
        self.right, self.bottom = self.left - w, self.top - h
        cx, cy = (xmin + xmax) / 2, (ymin + ymax) / 2
        self.tile = (int(32 - cy / TILE), int(32 - cx / TILE))  # Retail tile holding the region's centre
        _n, _w, _gx, _gy, _ww, _hh, dx, dy, _t = place
        g = (self.tile[0] + dx, self.tile[1] + dy)
        self.sea = SEAS[mo.owner(*g)]
        lx, ly = local(self.sea, g)
        self.shift = (lx - self.tile[0], ly - self.tile[1])  # Retail tile + shift = sea tile

    def rect(self) -> tuple[float, float, float, float]:
        """Sea-local left, right, top, bottom (WorldMapArea LocLeft..LocBottom)."""
        sx, sy = self.shift
        return self.left - sx * TILE, self.right - sx * TILE, self.top - sy * TILE, self.bottom - sy * TILE


def zones(have_areas: set[int], clashes: set[int], tile_areas: dict) -> tuple[list[Zone], list[str]]:
    """One map per Retail zone, dungeon (Dalaran), micro (caves, Shrine of Two Moons) or orphan (garrisons,
    Stormshield) UiMap of each place that has an area of its own: the main (largest) assignment's area, so a city
    keeps its own area and the client, which picks the map of the player's top-level area, shows it there once main()
    makes that area top-level. Maps placed only by a building (WMO-only micro maps, no area) cannot be picked by a
    3.3.5 client and are left out. Per area only the largest map stays."""
    ui_maps = {r["ID"]: r for r in table("UiMap")}
    arts = {}
    for r in table("UiMapXMapArt"):
        if r["PhaseID"] == "0" or r["UiMapID"] not in arts:
            arts[r["UiMapID"]] = r["UiMapArtID"]
    parent = {int(r["ID"]): int(r["ParentAreaID"]) for r in table("AreaTable")}

    def top(a: int) -> int:
        while parent.get(a):
            a = parent[a]
        return a

    by_map = collections.defaultdict(lambda: collections.defaultdict(list))
    for r in table("UiMapAssignment"):
        by_map[int(r["MapID"])][r["UiMapID"]].append(r)
    out, skipped = [], []
    for place in ALL:
        m = MAP_OF_WDT[place[1]]
        tiles, names = taken(place), set()
        for uid in sorted(by_map[m], key=int):
            u = ui_maps.get(uid)
            if not u or u["Type"] not in ("3", "4", "5", "6") or uid not in arts or u["Name_lang"] in names:
                continue
            plain = [r for r in by_map[m][uid] if r["WMOGroupID"] in ("0", "-1") and r["WMODoodadPlacementID"] == "0"]
            rows = plain or by_map[m][uid]
            region = max(rows, key=lambda r: (float(r["Region_3"]) - float(r["Region_0"])) * (float(r["Region_4"]) - float(r["Region_1"])))
            areas = collections.Counter([int(region["AreaID"])] if int(region["AreaID"]) else
                                        [int(r["AreaID"]) for r in rows if int(r["AreaID"]) and r in plain])
            if not areas and u["Type"] in ("4", "5"):
                continue  # placed only by a building: a 3.3.5 client cannot pick it
            if not areas:  # Exile's Reach: no area in its assignments; take the place's own chunks
                dx, dy = place[6], place[7]
                areas = collections.Counter(top(a) for x, y in tiles for a in tile_areas.get((x + dx, y + dy), ()) if a)
            if not areas:
                skipped.append(f"{place[0]}: {u['Name_lang']} (UiMap {uid}) has no area")
                continue
            area = areas.most_common(1)[0][0] + AREA_BASE
            z = Zone(place, u, arts[uid], region, area)
            if z.tile not in tiles:
                skipped.append(f"{place[0]}: {u['Name_lang']} (UiMap {uid}) is outside the place")
            elif area in clashes:
                skipped.append(f"{place[0]}: {u['Name_lang']} (UiMap {uid}) area {area} is another place's ID here")
            elif area not in have_areas:
                skipped.append(f"{place[0]}: {u['Name_lang']} (UiMap {uid}) area {area} has no Retail AreaTable row")
            else:
                names.add(u["Name_lang"])
                out.append(z)
    best = {}
    for z in out:
        size = abs((z.left - z.right) * (z.top - z.bottom))
        if z.area not in best or size > best[z.area][0]:
            best[z.area] = (size, z)
    for z in out:
        if best[z.area][1] is not z:
            skipped.append(f"{z.place[0]}: {z.ui_map['Name_lang']} (UiMap {z.ui_map['ID']}) shares area {z.area} with "
                           f"{best[z.area][1].ui_map['Name_lang']}")
    return [z for z in out if best[z.area][1] is z], skipped


def art_image(st, art_id: str, tiles: dict, styles: dict, art_style: dict, overlays=()) -> Image.Image:
    """The art's base layer with its exploration overlays (offset x, y, [(row, col, FileDataID)]) drawn over it:
    the zone ships fully explored (a 3.3.5 client reveals only WorldMapOverlay rows, which these maps have none of)."""
    layer = styles[art_style[art_id]]
    tw, th = int(layer["TileWidth"]), int(layer["TileHeight"])
    canvas = Image.new("RGBA", (int(layer["LayerWidth"]), int(layer["LayerHeight"])))
    for r in tiles[art_id]:
        canvas.paste(Image.open(io.BytesIO(st.read_file_id(int(r["FileDataID"])))).convert("RGBA"),
                     (int(r["ColIndex"]) * tw, int(r["RowIndex"]) * th))
    for ox, oy, parts in overlays:
        for row, col, fdid in parts:
            img = Image.open(io.BytesIO(st.read_file_id(fdid))).convert("RGBA")
            at = (ox + col * 256, oy + row * 256)
            box = Image.new("RGBA", canvas.size)
            box.paste(img, at)
            canvas = Image.alpha_composite(canvas, box)
    return canvas


def overlays_of(rows: list[dict], tiles: list[dict]) -> dict[str, list]:
    """UiMapArtID -> its unconditional overlays as art_image takes them."""
    parts = collections.defaultdict(list)
    for t in tiles:
        if int(t["LayerIndex"]) == 0 and int(t["FileDataID"]):  # some overlays leave a cell blank (FDID 0)
            parts[int(t["WorldMapOverlayID"])].append((int(t["RowIndex"]), int(t["ColIndex"]), int(t["FileDataID"])))
    out = collections.defaultdict(list)
    for r in rows:
        if int(r["PlayerConditionID"]) == 0 and parts.get(int(r["ID"])):
            out[str(r["UiMapArtID"])].append((int(r["OffsetX"]), int(r["OffsetY"]), parts[int(r["ID"])]))
    return out


def frame_tiles(img: Image.Image) -> list[bytes]:
    """1002 x 668 art as the 4 x 3 tiles of 256 the zone view draws, clear past the frame (as make_world_art)."""
    canvas = Image.new("RGBA", (1024, 768), (0, 0, 0, 0))
    canvas.paste(img.convert("RGBA").resize((1002, 668), Image.LANCZOS), (0, 0))
    return [wa.blp_bgra(canvas.crop((x * 256, y * 256, x * 256 + 256, y * 256 + 256))) for y in range(3) for x in range(4)]


def dir_name(name: str, taken_names: set[str]) -> str:
    base = "".join(c for w in name.split() for c in w[:1].upper() + w[1:] if c.isalnum())
    d = base if base.lower() not in taken_names else "GreatSea" + base
    taken_names.add(d.lower())
    return d


def place_transforms(wmt: lib.Dbc, display: dict[str, int]) -> int:
    """Per place and sea, a row over the place's tiles in that sea, to the place's display continent, ahead of the
    sea's blocks. Offsets come from make_world_art.retarget (exact atlas offsets)."""
    new = []
    for place in ALL + FOREVER:
        name, _w, _gx, _gy, _ww, _hh, dx, dy, _t = place
        per = collections.defaultdict(list)
        for x, y in taken(place):
            g = (x + dx, y + dy)
            sea = SEAS[mo.owner(*g)]
            per[sea.map_id].append(local(sea, g))
        for mid, ts in per.items():
            x0, x1 = min(t[0] for t in ts), max(t[0] for t in ts)
            y0, y1 = min(t[1] for t in ts), max(t[1] for t in ts)
            region = ((32 - y1 - 1) * TILE, (32 - x1 - 1) * TILE, (32 - y0) * TILE, (32 - x0) * TILE)
            new.append([0, mid, *(lib.f2u(v) for v in region), display[name], 0, 0, 0])
    new, _split = wa.retarget(new)
    for row in new:
        first = next(i for i, r in enumerate(wmt.rows) if r[1] == row[1])
        wmt.rows.insert(first, row)
    for i, r in enumerate(wmt.rows):  # ids ascending; nothing refers to them
        r[0] = i + 1
    return len(new)


# ---------------------------------------------------------------- main

def main() -> None:
    action = sys.argv[1] if len(sys.argv) > 1 else "plan"
    sys.path.insert(0, CASC)
    from wotlkconv.casc import CascStorage
    st = CascStorage.open(RETAIL, product="wow")
    cf = lib.ClientFiles(CLIENT_DATA, HERE)
    cf.archives = [p for p in cf.archives if p.name.lower() not in (PATCH.name.lower(), wa.PATCH.name.lower())]
    cf.open()
    files: dict[str, bytes] = {}
    for n in ("AreaTable", "WorldMapArea", "WorldMapTransforms"):
        print(f"{n} underneath: {cf.provider(f'DBFilesClient/{n}.dbc')}")
    print(f"md5translate.trs underneath: {cf.provider(TRS)}")

    # Minimap
    want, images = minimap_lines(st)
    r = ui.Renderer(cf)
    big = ui.mphd_big(cf, mi.SEA.directory)
    karma = {}
    for x, y in karma_tiles():
        image = f"{ui.OUT_DIR}\\Karma\\map{x}_{y:02d}.blp"
        want[ui.tile_key(mi.SEA.directory, x, y)] = image
        karma[image] = (x, y)
    zephras = json.loads((FOREVER_MAPS / "zephras.json").read_text(encoding="utf-8"))
    forever_images = {}
    for line in place_rows(None, FOREVER):  # the Forever place's tiles under each host sea's names
        d, _wdt, sx, sy, _i, x0, y0, x1, y1 = (int(v) if k else v for k, v in enumerate(line.split("  #")[0].split(";")))
        for x in range(x0, x1 + 1):
            for y in range(y0, y1 + 1):
                g = zephras["minimaps"].get(f"{x + FOREVER[0][6]},{y + FOREVER[0][7]}")
                if g and 0 <= x + sx < 64 and 0 <= y + sy < 64:
                    image = f"{ui.OUT_DIR}\\Places\\forever{g}.blp"
                    want[ui.tile_key(d, x + sx, y + sy)] = image
                    forever_images[image] = g
    print(f"minimap: {len(forever_images)} Zephras Isle images")
    trs, seen, added = point_trs(cf.read(TRS), want)
    print(f"minimap: {seen} sea tile lines repointed, {added} added, {len(images)} Retail images, {len(karma)} Karma images")
    files[TRS], city_files = remaster_minimaps.fix(cf, trs)
    files.update(city_files)
    if action == "install":
        for image, fdid in images.items():
            img = Image.open(io.BytesIO(st.read_file_id(fdid))).convert("RGB").resize((256, 256), Image.LANCZOS)
            files["Textures\\Minimap\\" + image] = ui.encode_blp(img)
        for image, g in forever_images.items():
            img = Image.open(FOREVER_MAPS / f"{g}.blp").convert("RGB").resize((256, 256), Image.LANCZOS)
            files["Textures\\Minimap\\" + image] = ui.encode_blp(img)
    karma_img = {}
    for image, (x, y) in karma.items():
        karma_img[(x, y)] = r.render(cf.read(f"{mi.folder(mi.SEA.directory)}_{x}_{y}.adt"), big)
        files["Textures\\Minimap\\" + image] = ui.encode_blp(karma_img[(x, y)])

    # Areas
    at = lib.Dbc(cf.read("DBFilesClient\\AreaTable.dbc"))
    print(f"areas: {locale_areas(at)} locale-only AreaTable rows kept")
    retail_areas = {r["ID"]: r for r in table("AreaTable")}
    areas_of_tile = tile_areas()
    zephras_tiles = {tuple(map(int, k.split(","))): v for k, v in zephras["tiles"].items()}
    assert not set(zephras_tiles) & set(areas_of_tile), "Zephras Isle overlaps a Retail place"
    forever_used = place_areas(zephras_tiles)
    assert not set(forever_used) & set(place_areas(areas_of_tile)), "a Forever area ID is a Retail place's too"
    retail_areas.update(zephras["areas"])  # Forever's names for its IDs (none of them is on a Retail place)
    areas_of_tile.update(zephras_tiles)
    used = place_areas(areas_of_tile)
    draenor = LATER[0]
    for (x, y), (title, parent, ids) in GARRISON_AREAS.items():  # tier areas: the garrison tiles, open world and maps
        for a in ids:
            used.setdefault(a, (x + draenor[6], y + draenor[7]))
            retail_areas[str(a)] = {**retail_areas[str(a)], "AreaName_lang": title, "ParentAreaID": str(parent)}
    for a, g in list(used.items()):  # zones: a zone's own area may sit on no chunk
        p = int(retail_areas.get(str(a), {}).get("ParentAreaID", 0))
        while p and p not in used:
            used[p] = g
            p = int(retail_areas.get(str(p), {}).get("ParentAreaID", 0))
    new, clashes = add_areas(at, retail_areas, used)
    print(f"areas: {len(used)} Retail IDs in the places, {len(new)} added at ID + {AREA_BASE}")
    have = {r[0]: r for r in at.rows}
    files["DBFilesClient\\AreaTable.dbc"] = at.to_bytes()

    # Zone maps
    wma = lib.Dbc(cf.read("DBFilesClient\\WorldMapArea.dbc"))
    _sea, fx, fy = GARRISON_FRAME
    for row in wma.rows:  # the garrison maps' own maps (mod-esteria-garrison build_world_map.py) follow their frame
        if row[1] in GARRISON_MAPS and lib.u2f(row[6]) > 0:  # LocTop still in Retail's frame (Draenor's is negative)
            row[4:8] = [lib.f2u(lib.u2f(v) - d) for v, d in zip(row[4:8], (fx * TILE, fx * TILE, fy * TILE, fy * TILE))]
    wmt = lib.Dbc(cf.read("DBFilesClient\\WorldMapTransforms.dbc"))
    names = {wma.text(r[3]).lower() for r in wma.rows}
    zs, skipped = zones(set(have), set(clashes), areas_of_tile)
    for fz in zephras["zones"]:
        z = Zone(FOREVER[0], fz["ui_map"], fz["art"], fz["assignment"], int(fz["assignment"]["AreaID"]) + AREA_BASE)
        assert z.tile in taken(FOREVER[0]) and z.area in have and z.area not in clashes, fz["ui_map"]["Name_lang"]
        z.forever = fz
        zs.append(z)
    # The client shows the map of the player's top-level area: a city's area (Valdrakken under Thaldraszus) becomes
    # top-level, as Northrend's Dalaran is, so its own map shows there; its sub-areas follow it.
    cities = [z for z in zs if have[z.area][2]]
    for z in cities:
        have[z.area][2] = 0
    files["DBFilesClient\\AreaTable.dbc"] = at.to_bytes()
    print(f"cities: {len(cities)} areas made top-level: " + ", ".join(z.ui_map["Name_lang"] for z in cities))
    from wotlkconv.db import db2, dbd
    idx = dbd.DbdIndex(Path.home() / ".cache/wotlkconv/definitions")
    overlays = overlays_of(*(list(r for _i, r in db2.parse_db2(st.read_file_id(f), n, idx, n))
                             for n, f in (("WorldMapOverlay", 1134579), ("WorldMapOverlayTile", 1957212))))
    print(f"overlays: {sum(len(overlays.get(z.art, ())) for z in zs)} drawn into {len(zs)} maps (fully explored)")
    display = {}
    for place in ALL + FOREVER:  # the continent the place's sea blocks (underneath) point at, at its centre
        name, _w, gx, gy, w, h, _dx, _dy, _t = place
        g = (gx + w // 2, gy + h // 2)
        sea = SEAS[mo.owner(*g)]
        lx, ly = local(sea, g)
        cid = wa.transform(wmt.rows, sea.map_id, (32 - ly - 0.5) * TILE, (32 - lx - 0.5) * TILE)[0]
        display[name] = cid if cid in wa.FRAMES else 0
    print(f"zone maps: {len(zs)}; skipped {len(skipped)}:")
    for s in skipped:
        print("  " + s)
    template = wma.get(2065)
    next_id = max(wma.ids()) + 1
    art_tiles = collections.defaultdict(list)
    for t in table("UiMapArtTile"):
        if t["LayerIndex"] == "0":
            art_tiles[t["UiMapArtID"]].append(t)
    styles = {r["UiMapArtStyleID"]: r for r in table("UiMapArtStyleLayer") if r["LayerIndex"] == "0"}
    art_style = {r["ID"]: r["UiMapArtStyleID"] for r in table("UiMapArt")}
    seam = []
    for z in zs:
        d = dir_name(z.ui_map["Name_lang"], names)
        left, right, top, bottom = z.rect()
        row = list(template)
        row[0], row[1], row[2], row[3] = next_id, z.sea.map_id, z.area, wma.add_str(d)
        row[4:8] = [lib.f2u(v) for v in (left, right, top, bottom)]
        row[8], row[9], row[10] = display[z.place[0]], 0, 0
        wma.rows.append(row)
        next_id += 1
        corners = {mo.owner(int(32 - yy / TILE) + z.place[6], int(32 - xx / TILE) + z.place[7])
                   for xx in (z.top - 1, z.bottom + 1) for yy in (z.left - 1, z.right + 1)}
        if len(corners) > 1:
            seam.append(f"{z.ui_map['Name_lang']} (seas {sorted(corners)})")
        print(f"  {z.place[0]:18s} {z.ui_map['Name_lang']:28s} UiMap {z.ui_map['ID']:>5} area {z.area:>5} -> "
              f"map {z.sea.map_id} dir {d}, on continent {display[z.place[0]]}")
        if action == "install":
            if hasattr(z, "forever"):  # Forever's art, saved as BLPs by place_server.py forever-maps
                f = z.forever
                img = art_image(types.SimpleNamespace(read_file_id=lambda i: (FOREVER_MAPS / f"{i}.blp").read_bytes()),
                                z.art, {z.art: f["tiles"]}, {"s": f["style"]}, {z.art: "s"}, f.get("overlays", ()))
            else:
                img = art_image(st, z.art, art_tiles, styles, art_style, overlays.get(z.art, ()))
            for i, blp in enumerate(frame_tiles(img), 1):
                files[f"Interface\\WorldMap\\{d}\\{d}{i}.blp"] = blp
    if seam:
        print("zone art crossing a sea seam (arrow only on its own sea): " + ", ".join(seam))

    # City of Karma: its rendered tiles as a zone map, 3 tiles tall, centred in a 3:2 frame of sea
    adt = cf.read(f"{mi.folder(mi.SEA.directory)}_{KARMA.dst[0]}_{KARMA.dst[1]}.adt")
    karma_area = next((a for a in {struct.unpack_from("<I", adt, o + 8 + 0x34)[0] for t, o, _s in mo.chunks(adt) if t == "MCNK"}
                       if at.get(a) and lib.best_loc(at, at.get(a), 11) == "City of Karma"), 0)  # not its ocean areas
    print(f"City of Karma: area {karma_area} {karma_area and lib.best_loc(at, at.get(karma_area), 11)!r}")
    if karma_area:
        xs, ys = [t[0] for t in karma_tiles()], [t[1] for t in karma_tiles()]
        x0, x1, y0, y1 = min(xs), max(xs) + 1, min(ys), max(ys) + 1
        cy = (32 - (x0 + x1) / 2) * TILE  # world Y at the centre column
        half = (y1 - y0) * TILE * 1.5 / 2
        row = list(template)
        d = dir_name("City of Karma", names)
        row[0], row[1], row[2], row[3] = next_id, mi.SEA.map_id, karma_area, wma.add_str(d)
        row[4:8] = [lib.f2u(v) for v in (cy + half, cy - half, (32 - y0) * TILE, (32 - y1) * TILE)]
        block = next(rr for rr in wmt.rows if rr[1] == mi.SEA.map_id and lib.u2f(rr[2]) <= (32 - (y0 + y1) / 2) * TILE <= lib.u2f(rr[4])
                     and lib.u2f(rr[3]) <= cy <= lib.u2f(rr[5]))
        row[8], row[9], row[10] = block[6], 0, 0
        wma.rows.append(row)
        art = Image.new("RGB", (1002, 668), tuple(int(v) for v in r.water))
        side = 668 // (y1 - y0)
        for (x, y), img in karma_img.items():
            art.paste(img.resize((side, side), Image.LANCZOS), (501 - side * (x1 - x0) // 2 + (x - x0) * side, (y - y0) * side))
        for i, blp in enumerate(frame_tiles(art), 1):
            files[f"Interface\\WorldMap\\{d}\\{d}{i}.blp"] = blp
        print(f"  City of Karma -> map {mi.SEA.map_id} dir {d}, on continent {block[6]}")
    files["DBFilesClient\\WorldMapArea.dbc"] = wma.to_bytes()
    n = place_transforms(wmt, display)
    files["DBFilesClient\\WorldMapTransforms.dbc"] = wmt.to_bytes()
    print(f"WorldMapTransforms: {n} place rows ahead of their seas' blocks")

    # Self-check: a zone's centre goes to its display continent and lands inside its zone map
    for z in zs:
        left, right, top, bottom = z.rect()
        px, py = (top + bottom) / 2, (left + right) / 2
        cid = wa.transform(wmt.rows, z.sea.map_id, px, py)[0]
        assert cid == display[z.place[0]], (z.ui_map["Name_lang"], cid)
        assert 0 < (left - py) / (left - right) < 1 and 0 < (top - px) / (top - bottom) < 1
    print(f"self-check: {len(zs)} zone centres transform to their continent")
    print(f"{len(files)} files, {sum(len(v) for v in files.values()) / 1e6:.0f} MB uncompressed")
    if action != "install":
        return

    PATCH.unlink(missing_ok=True)
    storm = lib.storm()
    storm.create_archive(PATCH, files, compress=True)
    handle = lib.open_ro(PATCH)
    for name, data in files.items():
        assert storm.read(handle, name) == data, f"read-back failed: {name}"
    print(f"installed {PATCH} ({PATCH.stat().st_size / 1e6:.0f} MB); now run: python make_world_art.py install <art>")


if __name__ == "__main__":
    main()
