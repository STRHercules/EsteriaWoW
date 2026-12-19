"""Retail landmasses in the seamless seas, loaded natively by the client (wowdecomp Engine/Source/Retail CascSource
`places` registry): writes places.csv, one row per sea frame that holds a place's tiles. No Retail file is converted;
the client reads each place's own split tiles from Retail and shifts them into the sea map (ShiftAdt).

Layout: ISLANDS_HANDOFF.md "Final mock-up" (approved 2026-12-12). gx, gy: top-left global tile of the place's footprint
(its land plus a ring of shore, offshore isles included); dx, dy: Retail tile + (dx, dy) = global tile.

  python make_places.py <places.csv>   # also checks every footprint tile is generated ocean in its sea's plan
  python make_places.py <places.csv> <forever.csv> <mask>   # also the Forever places (ForeverCasc.ini `places`);
                                        # <mask>: make_float_mask.py's file, as a path relative to ForeverCasc.ini
  python make_places.py wdts <out.MPQ>   # the garrison maps' WDTs with Draenor around them (GARRISON_PATCH)
"""
import json
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import make_ocean_maps as mo  # noqa: E402

#        name, Retail WDT FileDataID, gx, gy, w, h, dx, dy
PLACES = [
    ("Dragon Isles", 3694921, 105, -34, 33, 34, 93, -49),
    ("Pandaria", 805681, 68, 64, 27, 22, 50, 47),
    ("Broken Isles", 957721, 87, 9, 20, 23, 73, -9),
    ("Kul Tiras", 1433921, 87, 35, 21, 17, 69, 14),
    ("Zandalar", 1436413, 69, 36, 15, 18, 48, 13),
    ("Khaz Algar", 4540695, 44, 64, 14, 11, 14, 42),
    ("Jorundall", 1819921, 10, -7, 6, 7, 2, -9),
    ("Rotting Mire", 1832179, 6, 10, 4, 5, -5, -2),
    ("Whispering Reef", 1821844, 3, 21, 4, 5, -23, -10),
    ("Verdant Wilds", 1821204, 9, 28, 5, 5, 8, 27),
    ("Un'gol Ruins", 1702779, 3, 38, 4, 4, -29, 8),
    ("Dread Chain", 1838370, 12, 44, 4, 5, -18, 17),
    ("Molten Cay", 1841511, 4, 53, 5, 6, -23, 26),
    ("Skittering Hollow", 1845569, 13, 59, 5, 4, -26, 45),
]
# Round 2 (2026-12-12): every other Retail Azeroth landmass, from build/great-sea-measure/layout2.py. `tiles`, when
# given, are the only Retail tiles taken (Quel'Thalas: never our Plaguelands or Hinterlands tiles).
ROUND2 = json.loads((HERE / "places_round2.json").read_text(encoding="utf-8"))
ALL = [(*p, None) for p in PLACES] + [(r["name"], r["wdt"], r["gx"], r["gy"], r["w"], r["h"], r["dx"], r["dy"],
                                      r.get("tiles")) for r in ROUND2]
# Forever places (wowdecomp CascSource routes their host tiles to the Forever source, ForeverCasc.ini `places`). They
# float: only the tiles holding land are taken, each with its cut and an ocean layer (make_float_mask.py, FloatAdt).
# Zephras Isle: Forever map 2991, user-approved spot 2026-12-13 (ISLANDS_HANDOFF.md "Zephras Isle floating plan").
# Sunk into the sea since 2026-12-14 (make_float_mask.py): the tiles holding ground above its 120 yd cut.
ZEPHRAS_TILES = [(x, y) for y in range(23, 28) for x in range(27, 31 + (y > 23))] + \
    [(x, 28) for x in range(28, 32)] + [(28, 29), (29, 29)]
FOREVER = [("Zephras Isle", 7198644, 72, 15, 6, 7, 46, -8, ZEPHRAS_TILES)]
# Retail places added after the Forever ones: their index follows Zephras's, so no shipped object ID moves.
# Draenor: south of Kalimdor in the new southern rows, all in 1471 (user, 2026-12-14; land gx 12-39, gy 90-112).
LATER = [("Draenor", 842315, 11, 89, 30, 25, -2, 76, None)]
# Draenor's own tiles lack the garrisons (Retail puts them on separate tier maps over the same ground): tier 3 Frostwall
# (map 1153) and Lunarfall (map 1159) replace their one tile each. Their rows come after Draenor's: the client's later
# row wins a tile. Same index as Draenor, since the garrison tiles share Draenor's object IDs.
GARRISONS = [("Draenor", 876623, 0, 0, 1, 1, -2, 76, [(23, 21)]), ("Draenor", 879360, 0, 0, 1, 1, -2, 76, [(31, 28)])]
# The six garrison maps (mod-esteria-garrison) show the rest of Draenor around their tile, as on Retail (Map
# ParentMapID 1116). Their WDTs come from our MPQ (`wdts`), marking Draenor's tiles too; the registry serves those from
# Draenor, then the map's own tile from its own Retail WDT. Map -> (Retail WDT, its one Retail tile).
# They sit in Draenor's own frame in the South-West Sea (Retail tile + GARRISON_FRAME = sea tile, the server's garrison
# coordinates moved to match: mod-esteria-garrison sql/world/garrison_draenor_frame.sql), so a crossing changes no
# coordinates and the client keeps every tile the two maps share (the `.seamless` manifests in the same MPQ).
GARRISON_MAPS = {1152: (876612, (23, 21)), 1330: (1001652, (23, 21)), 1153: (876623, (23, 21)),
                 1158: (879512, (31, 28)), 1331: (1001653, (31, 28)), 1159: (879360, (31, 28))}
# The tier areas on those tiles (Retail "$n's Garrison/Outpost/Fort", which 3.3.5 can't fill in): named and parented as
# mod-esteria-garrison build_world_map.py names them, for make_place_maps.py.
GARRISON_AREAS = {(23, 21): ("Frostwall", 7004, (7096, 7103, 7210)), (31, 28): ("Lunarfall", 7078, (7085, 7086, 7211))}
GARRISON_PATCH = "Patch-" + "Z" * 31 + "GarrisonDraenor.MPQ"
GARRISON_FRAME = ("SeamlessSouthWestSea", 11, 14)  # Draenor's row in the sea the server hands garrison players to (1471)
GARRISON_SAME = {1153, 1159}  # tier 3: the open world shows the same garrison tile (GARRISONS), so it is shared too
assert len(ALL) + len(FOREVER) + len(LATER) <= 31  # the client keeps a place's index in the top five bits of its object IDs
# A removed place keeps its index unused, so the others' object IDs don't move. Forever places number after them all,
# since both sources' objects share one ID space in the host map.
INDEX = {p[0]: i for i, p in enumerate(ALL + FOREVER + LATER, 1)}
ALL = [p for p, r in zip(ALL, [{}] * len(PLACES) + ROUND2) if not r.get("removed")] + LATER
# Frames that show a place: every sea. Places sit only on generated ocean, never on a continent's own tiles
# (user, 2026-12-12: leave the Eastern Kingdoms as they are).
FRAMES = [(s.directory, s.offset) for s in mo.SEAS]


def rects(gx, gy, w, h, dx, dy, tiles):
    """Retail tile rectangles (x0, y0, x1, y1) taken: the footprint, or one per run of `tiles` in a row."""
    if tiles is None:
        return [(gx - dx, gy - dy, gx - dx + w - 1, gy - dy + h - 1)]
    out, todo = [], sorted({(y, x) for x, y in tiles})
    while todo:
        y, x = todo.pop(0); x1 = x
        while todo and todo[0] == (y, x1 + 1):
            x1 += 1; todo.pop(0)
        out.append((x, y, x1, y))
    return out


def rows(plans=None, places=None, mask: str = "") -> list[str]:
    """Registry rows for `places` (default the Retail ones); `mask`, the float mask path as the ini sees it, is added as
    the tenth field (floating places)."""
    out = []
    for name, wdt, gx, gy, w, h, dx, dy, tiles in (ALL if places is None else places):
        index = INDEX[name]
        taken = rects(gx, gy, w, h, dx, dy, tiles)
        if plans is not None:  # every taken tile is the sea's own generated ocean
            seas = {s.map_id: s for s in mo.SEAS}
            for x0, y0, x1, y1 in taken:
                for x in range(x0 + dx, x1 + dx + 1):
                    for y in range(y0 + dy, y1 + dy + 1):
                        sea = seas[mo.owner(x, y)]
                        kind = plans[sea.map_id].get(mo.target_tile(seas[1462], sea, (x, y)))
                        assert kind == "ocean", (name, x, y, sea.map_id, kind)
        for directory, offset in FRAMES:
            for k in (0, mo.WRAP, -mo.WRAP):  # the place's tiles in this frame, across the wrap if it has them there
                for j in (0, mo.HEIGHT, -mo.HEIGHT):
                    sx, sy = dx + k - offset[0], dy + j - offset[1]  # Retail tile + (sx, sy) = this frame's tile
                    for x0, y0, x1, y1 in taken:
                        if x1 + sx < 0 or x0 + sx >= 64 or y1 + sy < 0 or y0 + sy >= 64:
                            continue
                        out.append(f"{directory};{wdt};{sx};{sy};{index};{x0};{y0};{x1};{y1}"
                                   + (f";{mask}" if mask else "") + f"  # {name}")
    return out


def garrison_map_rows() -> list[str]:
    name, _wdt, gx, gy, w, h, dx, dy, tiles = LATER[0]
    (x0, y0, x1, y1), = rects(gx, gy, w, h, dx, dy, tiles)
    _sea, fx, fy = GARRISON_FRAME
    assert any(r.startswith(f"{_sea};{LATER[0][1]};{fx};{fy};") for r in rows(None, LATER)), "Draenor moved: fix GARRISON_FRAME"
    return [row for m, (wdt, (x, y)) in GARRISON_MAPS.items() for row in (
        f"{m};{LATER[0][1]};{fx};{fy};{INDEX[name]};{x0};{y0};{x1};{y1}  # Draenor around garrison map {m}",
        f"{m};{wdt};{fx};{fy};{INDEX[name]};{x};{y};{x};{y}  # garrison map {m}'s own tile")]


def garrison_wdts(out: Path) -> None:
    """The garrison maps' WDTs as an MPQ: the client's prepared form of their Retail WDT (MVER 18, MPHD flags 0x0E,
    MAIN 1 = tile, 2 = none) with Draenor's tiles marked too, at Draenor's place in the South-West Sea, and per map a
    `.seamless` manifest (wowdecomp Client.cpp ReadSeamlessManifest) naming the tiles identical to that sea's, which a
    crossing keeps loaded. Install it with the six WDT aliases removed."""
    import struct
    lib = mo.lib
    cf = lib.ClientFiles(mo.base.CLIENT_DATA, HERE).open()
    raw = cf.read("EsteriaRetail\\wow-88d5e8ef05ec5a8446cdec93d142d7c6\\2\\842315.bin")  # Draenor, SeamlessPlaces MPQ
    at = next(o for t, o, _s in mo.chunks(raw) if t == "MAID") + 8
    name, _wdt, gx, gy, w, h, dx, dy, tiles = LATER[0]
    (x0, y0, x1, y1), = rects(gx, gy, w, h, dx, dy, tiles)  # only the tiles garrison_map_rows serves
    draenor = {(i % 64, i // 64) for i in range(4096) if any(struct.unpack_from("<8I", raw, at + i * 32)[:2])
               and x0 <= i % 64 <= x1 and y0 <= i // 64 <= y1}
    assert len(draenor) > 400, len(draenor)
    sea, fx, fy = GARRISON_FRAME
    files = {}
    for m, (_wdt, tile) in GARRISON_MAPS.items():
        own = {(x + fx, y + fy) for x, y in draenor | {tile}}
        shared = sorted((x + fx, y + fy) for x, y in draenor if (x, y) != tile or m in GARRISON_SAME)
        files[f"World\\Maps\\{m}\\{m}.seamless"] = (f"parent {sea}\n" + "".join(f"{x} {y} -\n" for x, y in shared)).encode()
        main = b"".join(struct.pack("<2I", 1 if (i % 64, i // 64) in own else 2, 0) for i in range(4096))
        files[f"World\\Maps\\{m}\\{m}.wdt"] = (b"REVM" + struct.pack("<2I", 4, 18) + b"DHPM" + struct.pack("<I", 32)
                                               + struct.pack("<8I", 0x0E, *[0] * 7) + b"NIAM" + struct.pack("<I", 32768)
                                               + main)
    out.unlink(missing_ok=True)
    lib.storm().create_archive(out, files, compress=True)
    print(f"{out}: {len(files)} WDTs, {len(draenor)} Draenor tiles each")


def main() -> None:
    if sys.argv[1:2] == ["wdts"]:
        return garrison_wdts(Path(sys.argv[2]))
    plans = {}
    cf = mo.lib.ClientFiles(mo.base.CLIENT_DATA, HERE).open()
    for sea in mo.SEAS:
        tiles = mo.parent_tiles(cf.read(sea.folder(sea.parent_dir) + ".wdt")) if sea.parent_id is not None else set()
        plans[sea.map_id] = mo.plan_tiles(sea, tiles, mo.tile_classifier(sea, cf))
    text = "# Retail places in the seamless seas (generated by mod-seamless-ocean/tools/make_places.py)\n" \
           "# host;Retail WDT FileDataID;dx;dy;place;x0;y0;x1;y1 (Retail tiles taken, inclusive)\n"
    lines = rows(plans) + rows(plans, GARRISONS) + garrison_map_rows()
    Path(sys.argv[1]).write_text(text + "".join(line.split("  #")[0] + "\n" for line in lines), encoding="utf-8")
    print("\n".join(lines))
    if len(sys.argv) == 4:
        forever = rows(plans, FOREVER, sys.argv[3])
        Path(sys.argv[2]).write_text("# Forever places in the seamless seas (make_places.py): floating, with a float mask\n"
                                     "# host;Forever WDT FileDataID;dx;dy;place;x0;y0;x1;y1;mask\n"
                                     + "".join(line.split("  #")[0] + "\n" for line in forever), encoding="utf-8")
        print("\n".join(forever))


if __name__ == "__main__":
    main()
