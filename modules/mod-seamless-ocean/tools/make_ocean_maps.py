"""Seamless Ocean: standalone sea maps in a continent's coordinate frame (plan phase 1: Western Sea, map 1461).

A sea map has its own directory (maps are standalone; nothing in the continent's folder is touched). Inside its
region, every tile the continent has is a byte copy of the continent's ADT (same index, so it can later be adopted
across the handoff); every other tile is a flat deep-ocean ADT re-indexed from a continent template tile. Run with
WoW closed. The Map.dbc row comes from make_test_map.py (it owns the Map.dbc patch).

  python -I make_ocean_maps.py plan        # print the tile plan
  python -I make_ocean_maps.py install     # client terrain patch + server grid copies
  python -I make_ocean_maps.py uninstall   # remove both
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
    """side 'west': sea runs from the continent's west edge (low ADT x) out to x = limit; 'east': from its east
    edge (high x) out to limit. The ocean template is a flat ADT + server grid of template_map/template_dir."""

    def __init__(self, map_id, directory, name, parent_id, parent_dir, rows, side, limit, band, template,
                 template_map=0, template_dir="Azeroth"):
        self.map_id, self.directory, self.name = map_id, directory, name
        self.parent_id, self.parent_dir = parent_id, parent_dir
        self.rows, self.side, self.limit, self.band, self.template = rows, side, limit, band, template
        self.template_map, self.template_dir = template_map, template_dir

    @property
    def patch(self) -> Path:
        # Sorts after the SeamlessOcean (DBC) patch; the two share no files.
        return base.CLIENT_DATA / ("Patch-" + "Z" * 31 + self.directory + ".MPQ")

    def folder(self, d: str) -> str:
        return f"World\\Maps\\{d}\\{d}"


# shortcut: test strips (West rows 48-56 out to x 10, East rows 46-55 out to x 63); widen to the whole oceans
# (West x 0, rows 22-61) once the crossings are settled. Both use EK's flat ocean tile 22,52 as the template.
SEAS = [
    Sea(1461, "SeamlessWestSea", "Western Sea", 0, "Azeroth", range(48, 57), "west", 10, 3, (22, 52)),
    Sea(1462, "SeamlessEastSea", "Eastern Sea", 1, "Kalimdor", range(46, 56), "east", 63, 3, (22, 52)),
]


# Sea-to-sea seams: a player on map a in ADT column ca hands off to map b in column cb (same row), shifted by
# (ca - cb) ADTs in world y. West column 10 <-> East column 59/60 overlap so each side has a margin.
SEAMS = [(1461, 10, 1462, 59), (1462, 60, 1461, 11)]
MARGIN = 50.0  # yards inside a foreign-owned tile before the handoff starts; twice this is the hysteresis gap
BOUNDARY_SQL = HERE.parent / "data" / "sql" / "db-world" / "seamless_ocean_boundaries.sql"
ADOPT, STREAM = 1, 0  # SwapMode values in SeamlessOcean.cpp


def boundary_rules(plans: dict[int, dict], parents: dict[int, set]) -> dict[tuple, tuple]:
    """(map, x, y) -> (to_map, mode, dx, dy): the map a player in that tile belongs on, when it is not `map`.

    Ownership per sea: generated tiles and the sea-side half of the copy band belong to the sea; the land-side half
    and every other continent tile belong to the continent. Seams hand a sea's outer column to the other sea."""
    rules: dict[tuple, tuple] = {}
    for sea in SEAS:
        plan, land = plans[sea.map_id], parents[sea.parent_id]
        edges = {}
        for y in sea.rows:
            copies = [x for (x, yy), k in plan.items() if yy == y and k == "copy" and (sea.side == "east" or x >= 16)]
            edges[y] = min(copies) if sea.side == "west" else max(copies)
        for (x, y), kind in plan.items():
            edge = edges.get(y)  # rows outside sea.rows only hold coast copies added for adjacency
            seaward = edge is not None and (x <= edge + 1 if sea.side == "west" else x >= edge - 1)
            if kind == "ocean" or seaward:
                rules[(sea.parent_id, x, y)] = (sea.map_id, ADOPT, 0.0, 0.0)
            else:
                rules[(sea.map_id, x, y)] = (sea.parent_id, ADOPT, 0.0, 0.0)
        # Continent tiles next to the plan that the sea map still lacks (none since plan_tiles copies neighbours).
        for (x, y) in plan:
            for nx in (x - 1, x, x + 1):
                for ny in (y - 1, y, y + 1):
                    if (nx, ny) in land and (nx, ny) not in plan:
                        rules[(sea.map_id, nx, ny)] = (sea.parent_id, ADOPT, 0.0, 0.0)
    for a, ca, b, cb in SEAMS:
        for (x, y) in plans[a]:
            if x == ca and (cb, y) in plans[b]:
                rules[(a, x, y)] = (b, STREAM, 0.0, (ca - cb) * TILE)
    for (m, x, y), (to, _mode, _dx, dy) in rules.items():  # every target tile exists on the target map
        tx = x - round(dy / TILE)
        assert (tx, y) in plans.get(to, parents.get(to, set())), (m, x, y, to)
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


def plan_tiles(sea: Sea, tiles: set[tuple[int, int]]) -> dict[tuple[int, int], str]:
    """(x, y) -> 'copy' (continent tile) or 'ocean' (generated), per row from the continent's edge tiles (band
    wide) out to sea.limit."""
    plan = {}
    for y in sea.rows:
        if sea.side == "west":
            edge = min(x for x in range(16, 64) if (x, y) in tiles)  # EK x < 16 holds separate islands
            xs = range(sea.limit, edge + sea.band + 1)
        else:
            edge = max(x for x in range(64) if (x, y) in tiles)
            xs = range(edge - sea.band, sea.limit + 1)
        for x in xs:
            plan[(x, y)] = "copy" if (x, y) in tiles else "ocean"
    # Every continent tile touching the sea area is copied too, so wherever the two maps meet both have terrain
    # and the handoff margin (hysteresis) never leaves a ship over empty space.
    for (x, y) in list(plan):
        for n in ((x + dx, y + dy) for dx in (-1, 0, 1) for dy in (-1, 0, 1)):
            if n in tiles and n not in plan:
                plan[n] = "copy"
    return plan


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


def build(sea: Sea, cf: lib.ClientFiles) -> tuple[dict[str, bytes], dict[tuple[int, int], str], str]:
    pwdt = cf.read(sea.folder(sea.parent_dir) + ".wdt")
    tiles = parent_tiles(pwdt)
    plan = plan_tiles(sea, tiles)
    template = cf.read(f"{sea.folder(sea.template_dir)}_{sea.template[0]}_{sea.template[1]}.adt")
    sizes = {t: s for t, _o, s in chunks(template)}
    assert sizes.get("MDDF", 0) == 0 and sizes.get("MODF", 0) == 0, "template must have no doodads/WMOs"

    files: dict[str, bytes] = {}
    manifest = [f"parent {sea.parent_dir}"]
    for (x, y), kind in sorted(plan.items()):
        name = f"{sea.folder(sea.directory)}_{x}_{y}.adt"
        if kind == "copy":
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
    plans: dict[int, dict] = {}
    parents: dict[int, set] = {}
    if action == "install":  # all of them before any ClientFiles opens them (Windows keeps open archives)
        for sea in SEAS:
            if sea.patch.exists():
                sea.patch.unlink()
    for sea in SEAS:
        if action == "uninstall":
            if sea.patch.exists():
                sea.patch.unlink()
            base.in_data_volume(f"rm -f /data/maps/{sea.map_id}????.map")
            print(f"removed {sea.patch.name} and server grids of map {sea.map_id}")
            continue

        if action == "rules":  # handoff rules only: no tile reads, no patch
            cf = lib.ClientFiles(base.CLIENT_DATA, HERE).open()
            parents[sea.parent_id] = parent_tiles(cf.read(sea.folder(sea.parent_dir) + ".wdt"))
            plans[sea.map_id] = plan_tiles(sea, parents[sea.parent_id])
            continue

        cf = lib.ClientFiles(base.CLIENT_DATA, HERE).open()
        parents[sea.parent_id] = parent_tiles(cf.read(sea.folder(sea.parent_dir) + ".wdt"))
        files, plan, _parent = build(sea, cf)
        plans[sea.map_id] = plan
        copies = sum(1 for k in plan.values() if k == "copy")
        mb = sum(len(v) for v in files.values()) / 1e6
        print(f"map {sea.map_id} {sea.directory}: {len(plan)} tiles ({copies} copies, {len(plan) - copies} ocean), "
              f"{len(files)} files, {mb:.0f} MB uncompressed")
        for y in sea.rows:
            print(f"  y{y:02d} " + "".join("C" if plan.get((x, y)) == "copy" else "o" if (x, y) in plan else "."
                                           for x in range(64)))
        if action != "install":
            continue

        storm = lib.storm()
        storm.create_archive(sea.patch, files)
        handle = lib.open_ro(sea.patch)
        sample = next(n for n in files if n.endswith(".adt"))
        assert storm.read(handle, sample) == files[sample], "patch read-back failed"

        tx, ty = sea.template
        script = []
        for (x, y), kind in sorted(plan.items()):
            src = grid(sea.parent_id, x, y) if kind == "copy" else grid(sea.template_map, tx, ty)
            script.append(f"if [ -f {src} ]; then cp {src} {grid(sea.map_id, x, y)}; else echo missing {src}; fi")
        base.in_data_volume("; ".join(script) + f"; ls /data/maps | grep -c '^{sea.map_id}'")
        print(f"installed {sea.patch}")

    if plans:
        write_rules(plans, parents, action in ("install", "rules"))


if __name__ == "__main__":
    main()
