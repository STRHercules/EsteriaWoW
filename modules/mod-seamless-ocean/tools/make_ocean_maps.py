"""Seamless Ocean: standalone sea maps in a continent's coordinate frame (Western Sea 1461, Eastern Sea 1462,
Northern Sea 1463, and the open-ocean corners 1464/1465).

A sea map has its own directory (maps are standalone; nothing in the continent's folder is touched). Its tiles are
the continent's open-sea tiles and coast tiles as byte copies (same index, so the client adopts them across the
handoff; listed in the .seamless manifest) plus flat deep-ocean ADTs re-indexed from a template tile everywhere
the continent has none. It also writes the handoff rules table. Run with WoW closed. The Map.dbc rows come from
make_test_map.py (it owns the Map.dbc patch).

  python -I make_ocean_maps.py plan        # print the tile plan
  python -I make_ocean_maps.py install     # client terrain patches (zlib) + server grids + rules SQL
  python -I make_ocean_maps.py rules       # rules SQL only
  python -I make_ocean_maps.py uninstall   # remove patches and grids
"""

from __future__ import annotations

import hashlib
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import make_test_map as base  # noqa: E402
from make_test_map import lib  # noqa: E402

TILE = 1600.0 / 3.0  # yards per ADT
CHUNK = TILE / 16.0


class Sea:
    """The sea is every tile its frame owns in the world atlas (see owner) reachable from the edge of that area
    through tiles the continent lacks or holds as pure open ocean. `offset` (columns, rows) places the frame in the
    atlas: global tile = ADT tile + offset. The ocean template is a flat ADT + server grid of
    template_map/template_dir. A sea without a continent (parent_id None) is all generated ocean; `row_from` is the
    map whose Map.dbc row (and default lights) it copies, the parent by default."""

    def __init__(self, map_id, directory, name, parent_id, parent_dir, offset, template,
                 template_map=0, template_dir="Azeroth", row_from=None):
        self.map_id, self.directory, self.name = map_id, directory, name
        self.parent_id, self.parent_dir = parent_id, parent_dir
        self.offset, self.template = offset, template
        self.row_from = parent_id if row_from is None else row_from
        self.template_map, self.template_dir = template_map, template_dir

    @property
    def patch(self) -> Path:
        # Sorts after the SeamlessOcean (DBC) patch; the two share no files.
        return base.CLIENT_DATA / ("Patch-" + "Z" * 31 + self.directory + ".MPQ")

    def folder(self, d: str) -> str:
        return f"World\\Maps\\{d}\\{d}"


# Layout constants (ISLANDS_HANDOFF.md "Final mock-up", approved 2026-12-12). CENTRE: columns EK's half (EK's frame
# and the corner north of it) moved east to open the Central Sea between Kalimdor and EK. SOUTH: first row of the
# southern band. The atlas wraps both ways (a torus): columns WEST..WEST + WRAP - 1 and rows TOP..TOP + HEIGHT - 1
# are canonical. TOP is -35, not Northrend's frame top -36, so that every frame keeps an overlap row at the wrap
# seam: Northrend's frame cannot reach row -37, so its row -36 is the southern band's row 115.
CENTRE, SOUTH = 46, 63
NORTH_SEAM = 4  # first global row south of the Northern Sea: 5-7 tiles from Kalimdor, EK and Northrend land
WRAP, WEST = 168, 2
# HEIGHT: 126 + 25 rows of new ocean at the south edge for Draenor (user, 2026-12-14); the southern frames (rows
# 62..125) hold them, so no new sea map.
HEIGHT, TOP = 151, -35

# World atlas, Kalimdor's frame at the origin: EK's frame 61 columns east (the Great Sea seam), Northrend's over the
# Great Sea 36 rows north (PLAN "World ocean", placement approved 2026-12-01). Each sea fills every tile of its frame
# that the atlas gives it, around its continent. The two corners beside Northrend's frame are open-ocean maps in
# frames of their own (Kalimdor's and EK's shifted north), lit like the Northern Sea. All use EK's flat ocean tile
# 22,52 as the template. The atlas wraps east-west (WRAP): sailing west off Kalimdor's frame enters EK's from the
# east, the same 61-column frame shift as the Great Sea seam.
SEAS = [
    Sea(1461, "SeamlessWestSea", "Western Sea", 0, "Azeroth", (61 + CENTRE, 0), (22, 52)),
    Sea(1462, "SeamlessEastSea", "Eastern Sea", 1, "Kalimdor", (0, 0), (22, 52)),
    Sea(1463, "SeamlessNorthSea", "Northern Sea", 571, "Northrend", (31, -36), (22, 52)),
    Sea(1464, "SeamlessNorthWestSea", "Northwestern Sea", None, None, (0, -36), (22, 52), row_from=571),
    Sea(1465, "SeamlessNorthEastSea", "Northeastern Sea", None, None, (61 + CENTRE, -36), (22, 52), row_from=571),
    # Open-ocean seas added 2026-12-12 (ISLANDS_HANDOFF.md "Final mock-up"): the Great Sea's centre (Broken Isles,
    # Kul Tiras, Zandalar), the north centre (Dragon Isles) and the south band (Pandaria, Khaz Algar).
    Sea(1466, "SeamlessCentralSea", "Central Sea", None, None, (62, 0), (22, 52), row_from=0),
    Sea(1467, "SeamlessDragonSea", "Dragon Sea", None, None, (92, -36), (22, 52), row_from=571),
    Sea(1468, "SeamlessSouthSea", "Southern Sea", None, None, (40, SOUTH - 1), (22, 52), row_from=1),
    Sea(1470, "SeamlessSouthEastSea", "Southeastern Sea", None, None, (102, SOUTH - 1), (22, 52), row_from=0),
    Sea(1471, "SeamlessSouthWestSea", "Southwestern Sea", None, None, (155, SOUTH - 1), (22, 52), row_from=1),
]



def owner(gx: int, gy: int) -> int:
    """Sea map whose frame owns global tile (gx, gy). Every seam lies at least one tile inside both frames it joins,
    so each frame keeps a strip of its neighbour's tiles as overlap and there is terrain under the handoff margin:
    Kalimdor's frame (0..63) owns columns 2..62, the Central Sea's (62..125) 63..108, EK's (107..170) 109..169; the
    Northern Sea's (31..94) 33..92 down to row 3; the north corners and Dragon Sea take rows TOP..0 (frames from
    row -36), the southern band rows SOUTH..115 (frames from row 62)."""
    gx = (gx - WEST) % WRAP + WEST
    gy = (gy - TOP) % HEIGHT + TOP
    if gy >= SOUTH:
        return 1468 if 41 <= gx <= 102 else 1470 if 103 <= gx <= 155 else 1471
    if 33 <= gx <= 92 and gy < NORTH_SEAM:
        return 1463
    if gy <= 0:
        return 1464 if gx <= 32 else 1467 if gx <= 138 else 1465
    return 1462 if gx <= 62 else 1466 if gx <= 108 else 1461

# Continent tiles a sea replaces with generated ocean and never hands to the continent: map 0's Outland test area
# (removed from the world 2026-12-12). The continent keeps them server-side; the client shows the sea's ocean there.
REMOVED = {0: {(x, y) for x in range(3, 10) for y in range(54, 61)} | {(x, 60) for x in range(10, 28)}
           | {(26, 59), (27, 61)}}


def frame_owner(sea: Sea, t: tuple[int, int]) -> int | None:
    return owner(t[0] + sea.offset[0], t[1] + sea.offset[1])


def target_tile(a: Sea, b: Sea, t: tuple[int, int]) -> tuple[int, int]:
    """Tile t of a's frame in b's frame: the same global tile, across the wrap if that is where b's frame has it."""
    gx, gy = t[0] + a.offset[0], t[1] + a.offset[1]
    for k in (0, WRAP, -WRAP):
        for j in (0, HEIGHT, -HEIGHT):
            x, y = gx + k - b.offset[0], gy + j - b.offset[1]
            if 0 <= x < 64 and 0 <= y < 64:
                return x, y
    raise AssertionError((a.map_id, t, b.map_id))

PURE_OCEAN_MAX_Z = -20.0  # a continent tile is open sea if no terrain rises above this and water covers it all
MARGIN = 50.0  # yards inside a foreign-owned tile before the handoff starts; twice this is the hysteresis gap
BOUNDARY_SQL = HERE.parent / "data" / "sql" / "db-world" / "seamless_ocean_boundaries.sql"
ADOPT, STREAM = 1, 0  # SwapMode values in SeamlessOcean.cpp


def touches_land(plan: dict, land: set, x: int, y: int) -> bool:
    """A neighbour (8-way) is a coast copy or a continent tile the sea map does not carry."""
    return any(plan.get(n) == "coast" or (n in land and n not in plan)
               for n in ((x + i, y + j) for i in (-1, 0, 1) for j in (-1, 0, 1)) if n != (x, y))


def boundary_rules(plans: dict[int, dict], parents: dict[int, set]) -> dict[tuple, tuple]:
    """(map, x, y) -> (to_map, mode, dx, dy): the map a player in that tile belongs on, when it is not `map`.

    Ownership per sea: generated tiles and the continent's open-sea tiles ('ocean', 'sea') belong to the sea; coast
    copies and every other continent tile belong to the continent, so no one on land is ever moved. Overlap tiles
    hand over to the sea whose frame owns them, shifted into its frame."""
    rules: dict[tuple, tuple] = {}
    seas = {s.map_id: s for s in SEAS}
    for sea in SEAS:
        plan, land = plans[sea.map_id], parents.get(sea.parent_id, set())
        for (x, y), kind in plan.items():
            if kind == "overlap":
                to = seas[frame_owner(sea, (x, y))]
                t = target_tile(sea, to, (x, y))
                dx, dy = (y - t[1]) * TILE, (x - t[0]) * TILE  # ADT row = 32 - x / TILE, column = 32 - y / TILE
                # A coast tile there (Kalimdor's GM island) belongs to that frame's continent: hand straight to it.
                dest = to.parent_id if plans[to.map_id].get(t) == "coast" else to.map_id
                rules[(sea.map_id, x, y)] = (dest, STREAM, dx, dy)
            elif kind == "coast":
                rules[(sea.map_id, x, y)] = (sea.parent_id, ADOPT, 0.0, 0.0)
            elif kind == "sea" and touches_land(plan, land, x, y):
                # Neutral band: whoever is here stays on their map, so sailing along a jagged coast does not flip
                # sea <-> continent at every tile edge (hysteresis of a tile instead of 2 * MARGIN).
                continue
            elif sea.parent_id is not None and (x, y) not in REMOVED.get(sea.parent_id, ()):
                rules[(sea.parent_id, x, y)] = (sea.map_id, ADOPT, 0.0, 0.0)
        # Continent tiles next to the plan that the sea map still lacks (none since plan_tiles copies neighbours).
        for (x, y), kind in plan.items():
            if kind == "overlap":
                continue
            for nx in (x - 1, x, x + 1):
                for ny in (y - 1, y, y + 1):
                    if (nx, ny) in land and (nx, ny) not in plan:
                        rules[(sea.map_id, nx, ny)] = (sea.parent_id, ADOPT, 0.0, 0.0)
    for (m, x, y), (to, _mode, dx, dy) in rules.items():  # every target tile exists on the target map
        t = (x - round(dy / TILE), y - round(dx / TILE))
        if to in plans:  # a sea: the target must be its own water, or the player would be handed on at once
            assert plans[to].get(t) in ("sea", "ocean"), (m, x, y, to, t, plans[to].get(t))
        else:
            assert t in parents[to], (m, x, y, to)
    return rules


def rule_rect(rules: dict[tuple, tuple], terrain: dict[int, set], m: int, x: int,
              y: int) -> tuple[float, float, float, float]:
    """World (minX, maxX, minY, maxY) of the tile, pulled in by MARGIN on sides whose neighbour leads elsewhere.
    No margin where map m has no terrain in the tile: a ship there would sink before the handoff started."""
    to = rules[(m, x, y)][0]
    min_x, max_x = (32 - y - 1) * TILE, (32 - y) * TILE
    min_y, max_y = (32 - x - 1) * TILE, (32 - x) * TILE
    if (x, y) not in terrain[m]:
        return min_x, max_x, min_y, max_y
    same = lambda nx, ny: rules.get((m, nx, ny), (None,))[0] == to  # noqa: E731
    max_y -= 0 if same(x - 1, y) else MARGIN  # ADT x - 1 lies west (+y)
    min_y += 0 if same(x + 1, y) else MARGIN
    max_x -= 0 if same(x, y - 1) else MARGIN  # ADT y - 1 lies north (+x)
    min_x += 0 if same(x, y + 1) else MARGIN
    return min_x, max_x, min_y, max_y


def boundary_sql(rules: dict[tuple, tuple], terrain: dict[int, set]) -> str:
    rows = []
    for (m, x, y), (to, mode, dx, dy) in sorted(rules.items()):
        r = rule_rect(rules, terrain, m, x, y)
        rect = ", ".join(f"{v:.2f}" for v in r)
        rows.append(f"({m}, {x}, {y}, {to}, {mode}, {rect}, {dx:.3f}, {dy:.3f})")
    return ("-- Seamless Ocean handoff rules (generated by tools/make_ocean_maps.py): a player on `map` inside the\n"
            "-- tile's rect is handed to `to_map` at its position + (dx, dy); mode 1 = adopt, 0 = stream.\n"
            "CREATE TABLE IF NOT EXISTS `seamless_ocean_boundary` (\n"
            "  `map` INT UNSIGNED NOT NULL, `tile_x` TINYINT UNSIGNED NOT NULL, `tile_y` TINYINT UNSIGNED NOT NULL,\n"
            "  `to_map` INT UNSIGNED NOT NULL, `mode` TINYINT UNSIGNED NOT NULL,\n"
            "  `min_x` FLOAT NOT NULL, `max_x` FLOAT NOT NULL, `min_y` FLOAT NOT NULL, `max_y` FLOAT NOT NULL,\n"
            "  `dx` FLOAT NOT NULL, `dy` FLOAT NOT NULL,\n"
            "  PRIMARY KEY (`map`, `tile_x`, `tile_y`)\n"
            ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;\n"
            "DELETE FROM `seamless_ocean_boundary`;\n"
            "INSERT INTO `seamless_ocean_boundary` (`map`, `tile_x`, `tile_y`, `to_map`, `mode`, `min_x`, `max_x`, "
            "`min_y`, `max_y`, `dx`, `dy`) VALUES\n" + ",\n".join(rows) + ";\n")


def chunks(b: bytes):
    i = 0
    while i + 8 <= len(b):
        tag = b[i:i + 4][::-1].decode("latin-1")
        size = struct.unpack_from("<I", b, i + 4)[0]
        yield tag, i, size
        i += 8 + size


def main_offset(wdt: bytes) -> int:
    return next(o for t, o, _s in chunks(wdt) if t == "MAIN") + 8


def parent_tiles(wdt: bytes) -> set[tuple[int, int]]:
    mo = main_offset(wdt)
    return {(x, y) for y in range(64) for x in range(64) if struct.unpack_from("<I", wdt, mo + (y * 64 + x) * 8)[0] & 1}


def is_open_sea(adt: bytes) -> bool:
    """No doodads/WMOs, liquid on all 256 chunks and no terrain above PURE_OCEAN_MAX_Z (MCNK base z + its MCVT)."""
    sizes, mcnk, mh2o = {}, [], None
    for tag, o, s in chunks(adt):
        sizes[tag] = s
        if tag == "MCNK":
            mcnk.append(o)
        elif tag == "MH2O":
            mh2o = o + 8
    if sizes.get("MDDF", 0) or sizes.get("MODF", 0) or mh2o is None or len(mcnk) != 256:
        return False
    if any(struct.unpack_from("<I", adt, mh2o + k * 12 + 4)[0] == 0 for k in range(256)):
        return False
    for o in mcnk:
        base = struct.unpack_from("<f", adt, o + 8 + 0x70)[0]
        vt = o + struct.unpack_from("<I", adt, o + 8 + 0x14)[0]  # MCVT offset, from the MCNK chunk start
        if adt[vt:vt + 4] != b"TVCM":
            return False  # unexpected layout: treat as land
        if base + max(struct.unpack_from("<145f", adt, vt + 8)) > PURE_OCEAN_MAX_Z:
            return False
    return True


def spawn_tiles(map_id: int) -> set[tuple[int, int]]:
    """ADT tiles of `map_id` holding creature or gameobject spawns in the world DB."""
    import subprocess

    sql = " UNION ".join(f"SELECT DISTINCT FLOOR(32 - position_y / {TILE}), FLOOR(32 - position_x / {TILE}) FROM {t} "
                         f"WHERE map = {map_id}" for t in ("creature", "gameobject"))
    out = subprocess.run(["docker", "exec", base.DB_CONTAINER, "sh", "-c",
                          f'mysql -uroot -p"$MYSQL_ROOT_PASSWORD" -N {base.WORLD_DB} -e "{sql}"'],
                         capture_output=True, text=True, check=True).stdout
    return {tuple(int(v) for v in line.split()) for line in out.splitlines()}


def has_unfixed_alpha(adt: bytes) -> bool:
    """A chunk without MCNK flag 0x8000 (do-not-fix-alpha): under MPHD flag 0x4 (big alpha) the client unpacks every
    chunk's alpha/shadow texture, untextured ones included, and stops with "CMapChunk::UnpackAlphaShadowBits(): Bad
    genformat" when that flag is missing."""
    return any(tag == "MCNK" and not struct.unpack_from("<I", adt, o + 8)[0] & 0x8000 for tag, o, _s in chunks(adt))


def tile_classifier(sea: Sea, cf: lib.ClientFiles):
    """classify(t) for a continent tile: 'open' (open ocean, nothing spawned: spawned tiles stay with the continent
    or their creatures would be unreachable), 'broken' (the client cannot load it, see has_unfixed_alpha: treated
    as if the continent lacked it) or 'land'."""
    if sea.parent_id is None:
        return None  # no continent tiles to classify
    cache: dict[tuple[int, int], str] = {}
    spawned = spawn_tiles(sea.parent_id)
    wdt = cf.read(sea.folder(sea.parent_dir) + ".wdt")
    big_alpha = next(struct.unpack_from("<I", wdt, o + 8)[0] for t, o, _s in chunks(wdt) if t == "MPHD") & 0x4

    def classify(t: tuple[int, int]) -> str:
        if t in REMOVED.get(sea.parent_id, ()):
            return "removed"
        if t not in cache:
            adt = cf.read(f"{sea.folder(sea.parent_dir)}_{t[0]}_{t[1]}.adt")
            if big_alpha and has_unfixed_alpha(adt):
                cache[t] = "broken"
            else:
                cache[t] = "open" if t not in spawned and is_open_sea(adt) else "land"
        return cache[t]

    return classify


def plan_tiles(sea: Sea, tiles: set[tuple[int, int]], classify) -> dict[tuple[int, int], str]:
    """(x, y) -> 'ocean' (generated), 'sea' (continent open-sea tile, copied, owned by the sea) or 'coast'
    (continent tile touching the sea, copied, owned by the continent).

    The sea is a 4-connected flood fill over the tiles its frame owns (owner), from the edge of that area (frame
    edge or another frame's tiles), through tiles the continent lacks or holds as open sea or cannot load
    (classify(t) reads the continent ADT), so islands and inland gaps stay with the continent; broken tiles become
    generated ocean. 'overlap' tiles (generated) are another frame's tiles next to the sea."""
    own = lambda t: 0 <= t[0] < 64 and 0 <= t[1] < 64 and frame_owner(sea, t) == sea.map_id  # noqa: E731
    passable = lambda t: own(t) and (t not in tiles or classify(t) != "land")  # noqa: E731
    near4 = lambda x, y: ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1))  # noqa: E731
    todo = [(x, y) for x in range(64) for y in range(64)
            if passable((x, y)) and any(not own(n) for n in near4(x, y))]
    found = set(todo)
    while todo:
        for n in near4(*todo.pop()):
            if n not in found and passable(n):
                found.add(n)
                todo.append(n)
    plan = {t: "sea" if t in tiles and classify(t) == "open" else "ocean" for t in found}
    # Every continent tile touching the sea is copied too, so wherever the two maps meet both have terrain and the
    # handoff margin (hysteresis) never leaves a ship over empty space.
    for (x, y) in found:
        for n in ((x + dx, y + dy) for dx in (-1, 0, 1) for dy in (-1, 0, 1)):
            if n in tiles and n not in plan and classify(n) == "land":
                plan[n] = "coast"
    # The continent crashes the client next to its broken tiles, so the sea keeps whoever is there.
    unsafe = near_broken(tiles, classify)
    for t, kind in plan.items():
        if kind == "coast" and t in unsafe:
            plan[t] = "sea"
    for (x, y) in found:
        for n in ((x + dx, y + dy) for dx in (-1, 0, 1) for dy in (-1, 0, 1)):
            if 0 <= n[0] < 64 and 0 <= n[1] < 64 and n not in plan and frame_owner(sea, n) not in (None, sea.map_id):
                plan[n] = "overlap"
    return plan


def near_broken(tiles: set, classify, radius: int = 2) -> set[tuple[int, int]]:
    """Continent tiles within `radius` tiles of a broken one (reads every continent tile once). The client loads
    and textures the tiles around the player, so standing here on the continent loads a broken tile and crashes.
    shortcut: radius 2 is from one crash one tile away; repairing the broken tiles in the continent patch removes
    the need for this."""
    broken = [t for t in tiles if classify(t) == "broken"]
    return {t for t in tiles if any(abs(t[0] - b[0]) <= radius and abs(t[1] - b[1]) <= radius for b in broken)}


def chunk_position(x: int, y: int, ix: int, iy: int) -> tuple[float, float]:
    """MCNK header position (world X, world Y) of chunk (ix, iy) in tile (x, y)."""
    return (32 - y) * TILE - iy * CHUNK, (32 - x) * TILE - ix * CHUNK


def reindex(adt: bytes, x: int, y: int, from_xy: tuple[int, int]) -> bytes:
    """Moves a terrain-only ADT to tile (x, y): MCNK positions are the only absolute x/y in an ADT without
    doodads/WMOs (MH2O, MCVT and MFBO hold heights only)."""
    out = bytearray(adt)
    count = 0
    for tag, o, _s in chunks(adt):
        if tag != "MCNK":
            continue
        h = o + 8
        ix, iy = struct.unpack_from("<II", adt, h + 4)
        old = struct.unpack_from("<2f", adt, h + 0x68)
        expect = chunk_position(*from_xy, ix, iy)
        assert all(abs(a - b) < 0.05 for a, b in zip(old, expect)), (from_xy, ix, iy, old, expect)
        struct.pack_into("<2f", out, h + 0x68, *chunk_position(x, y, ix, iy))
        count += 1
    assert count == 256, count
    return bytes(out)


def empty_wdl(wdl: bytes) -> bytes:
    """The WDL with no low-res tiles (MAOF offsets zeroed): an open-ocean map has no distant land to draw."""
    out = bytearray(wdl)
    maof = next(o for t, o, _s in chunks(wdl) if t == "MAOF") + 8
    out[maof:maof + 4096 * 4] = bytes(4096 * 4)
    return bytes(out)


def build(sea: Sea, cf: lib.ClientFiles, classify) -> tuple[dict[str, bytes], dict[tuple[int, int], str], str]:
    pwdt = cf.read(sea.folder(sea.parent_dir or sea.template_dir) + ".wdt")
    tiles = parent_tiles(pwdt) if sea.parent_id is not None else set()
    plan = plan_tiles(sea, tiles, classify)
    template = cf.read(f"{sea.folder(sea.template_dir)}_{sea.template[0]}_{sea.template[1]}.adt")
    sizes = {t: s for t, _o, s in chunks(template)}
    assert sizes.get("MDDF", 0) == 0 and sizes.get("MODF", 0) == 0, "template must have no doodads/WMOs"

    files: dict[str, bytes] = {}
    manifest = [f"parent {sea.parent_dir}"]
    for (x, y), kind in sorted(plan.items()):
        name = f"{sea.folder(sea.directory)}_{x}_{y}.adt"
        if kind in ("sea", "coast"):
            data = cf.read(f"{sea.folder(sea.parent_dir)}_{x}_{y}.adt")
            manifest.append(f"{x} {y} {hashlib.sha1(data).hexdigest()}")
        else:
            data = reindex(template, x, y, sea.template)
        files[name] = data

    wdt = bytearray(pwdt)
    mo = main_offset(pwdt)
    for y in range(64):
        for x in range(64):
            struct.pack_into("<II", wdt, mo + (y * 64 + x) * 8, 1 if (x, y) in plan else 0, 0)
    files[sea.folder(sea.directory) + ".wdt"] = bytes(wdt)
    if sea.parent_id is None:
        files[sea.folder(sea.directory) + ".wdl"] = empty_wdl(cf.read(sea.folder(sea.template_dir) + ".wdl"))
        return files, plan, None  # no manifest: nothing is shared with a continent
    # Same frame as the continent, so its low-res terrain (distant coast silhouettes) is correct as is.
    files[sea.folder(sea.directory) + ".wdl"] = cf.read(sea.folder(sea.parent_dir) + ".wdl")
    # Phase 2 (client per-tile adopt) reads this: tiles byte-identical to the parent at the same index.
    files[sea.folder(sea.directory) + ".seamless"] = ("\n".join(manifest) + "\n").encode("ascii")
    return files, plan, sea.folder(sea.parent_dir)


def grid(map_id: int, x: int, y: int) -> str:
    return f"/data/maps/{map_id:03d}{y:02d}{x:02d}.map"  # server grids are named <map><y><x>


def write_rules(plans: dict[int, dict], parents: dict[int, set], write: bool) -> None:
    rules = boundary_rules(plans, parents)
    counts: dict[tuple, int] = {}
    for (m, _x, _y), (to, *_rest) in rules.items():
        counts[(m, to)] = counts.get((m, to), 0) + 1
    print("handoff rules (map -> to_map: tiles):", ", ".join(f"{m}->{t}: {n}" for (m, t), n in sorted(counts.items())))
    if write:
        terrain = {**{m: set(p) for m, p in plans.items()}, **parents}
        BOUNDARY_SQL.write_text(boundary_sql(rules, terrain), encoding="utf-8", newline="\n")
        print(f"wrote {BOUNDARY_SQL}")


def main() -> None:
    action = sys.argv[1] if len(sys.argv) > 1 else "plan"  # plan | install | rules | uninstall
    # install [map ids]: only those seas' patches and grids (the others keep theirs, and their place grids with them)
    only = {int(a) for a in sys.argv[2:]} or {s.map_id for s in SEAS}
    plans: dict[int, dict] = {}
    parents: dict[int, set] = {}
    if action == "install":  # all of them before any ClientFiles opens them (Windows keeps open archives)
        for sea in SEAS:
            if sea.map_id in only and sea.patch.exists():
                sea.patch.unlink()
    for sea in SEAS:
        if action == "uninstall":
            if sea.patch.exists():
                sea.patch.unlink()
            base.in_data_volume(f"rm -f /data/maps/{sea.map_id}????.map")
            print(f"removed {sea.patch.name} and server grids of map {sea.map_id}")
            continue

        cf = lib.ClientFiles(base.CLIENT_DATA, HERE).open()
        classify = tile_classifier(sea, cf)
        tiles = set()
        if sea.parent_id is not None:
            tiles = parent_tiles(cf.read(sea.folder(sea.parent_dir) + ".wdt"))
            # Rules never hand anyone to the continent next to its broken tiles.
            parents[sea.parent_id] = tiles - near_broken(tiles, classify) - REMOVED.get(sea.parent_id, set())

        if action == "rules":  # handoff rules only: no patch
            plans[sea.map_id] = plan_tiles(sea, tiles, classify)
            continue

        files, plan, _parent = build(sea, cf, classify)
        plans[sea.map_id] = plan
        copies = sum(1 for k in plan.values() if k in ("sea", "coast"))
        mb = sum(len(v) for v in files.values()) / 1e6
        print(f"map {sea.map_id} {sea.directory}: {len(plan)} tiles ({copies} copies, {len(plan) - copies} ocean), "
              f"{len(files)} files, {mb:.0f} MB uncompressed")
        for y in range(64):
            print(f"  y{y:02d} " + "".join({"ocean": "o", "sea": "s", "coast": "C", "overlap": "+"}
                                           .get(plan.get((x, y)), ".") for x in range(64)))
        if action != "install" or sea.map_id not in only:
            continue

        storm = lib.storm()
        storm.create_archive(sea.patch, files, compress=True)
        handle = lib.open_ro(sea.patch)
        sample = next(n for n in files if n.endswith(".adt"))
        assert storm.read(handle, sample) == files[sample], "patch read-back failed"

        tx, ty = sea.template
        script = [f"rm -f /data/maps/{sea.map_id}????.map"]  # drop grids of tiles an earlier plan had
        for (x, y), kind in sorted(plan.items()):
            src = grid(sea.parent_id, x, y) if kind in ("sea", "coast") else grid(sea.template_map, tx, ty)
            script.append(f"if [ -f {src} ]; then cp {src} {grid(sea.map_id, x, y)}; else echo missing {src}; fi")
        base.in_data_volume("; ".join(script) + f"; ls /data/maps | grep -c '^{sea.map_id}'")
        print(f"installed {sea.patch}")

    if plans:
        write_rules(plans, parents, action in ("install", "rules"))


if __name__ == "__main__":
    main()
