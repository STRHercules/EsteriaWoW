#!/usr/bin/env python3
"""Generate extra wild Pokemon spots across Eastern Kingdoms, Kalimdor, Outland and Northrend: land spots that bring
every zone up to a target density, and water spots on the surface near the shore, under the surface further out and
beside the creatures that already live underwater, where only swimmers and amphibians appear.

    python tools/gen_wild_spawns.py --maps <dir>            write data/sql/db-world/base/2026_11_28_00_battlemon_wild_spots.sql
    python tools/gen_wild_spawns.py --maps <dir> --report   also print the numbers per zone

<dir> holds the server's extracted terrain tiles of maps 0, 1, 530 and 571 (MMMXXYY.map), copied out of Housing Dev:
    docker exec housing-stage sh -c "cd /azerothcore/env/dist/data/maps && tar cf - 000*.map 001*.map 530*.map 571*.map" | tar xf - -C <dir>

Densities are spots per million square yards (Elwynn Forest, a lively zone, has about 110 critters per million square
yards of dry ground; the median zone 26). In every zone with a Battlemon spawn rule:
  land    dry, walkable ground (no cliff steeper than MAX_RISE per sample) up to --land, counting the critters there;
  water   2 yards under the surface (the core keeps swimmers that far down), water at least MIN_DEPTH deep within SHORE_STEPS samples (about 30 yards) of dry ground;
  deep    under the surface (half the depth, at most 4 yards down), water at least DEEP_DEPTH deep within
          OFFSHORE_STEPS samples (about 125 yards) of dry ground;
  anchor  next to every creature that stands underwater (murlocs, naga, sharks, sea turtles...).
Spots keep their spacing from each other and from critters and trainers, and TOWN_RADIUS yards from innkeepers, vendors
and flight masters. They use creature template WildSpotEntry (60002), a critter, so the server morphs them like any
critter and picks a swimmer for one in water (BattlemonOverworld). The SQL is self-contained and idempotent: it deletes
its own template and spawn guids (9810000-9899999) first.
"""
import argparse
import math
import os
import random
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import maptiles  # noqa: E402
from gen_trainers import dbc, query, zones  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'data', 'sql', 'db-world', 'base', '2026_11_28_00_battlemon_wild_spots.sql')
MAPS = (0, 1, 530, 571)
ENTRY = 60002
GUID_BASE, GUID_LAST = 9810000, 9899999
INVISIBLE = 11686       # the template's own model, never seen: the spot is a Pokemon before anyone sees it
STEP = 2                # every other vertex: 8.33 yards between samples
N = maptiles.RES // STEP
CELL_AREA = (maptiles.GRID / maptiles.RES * STEP) ** 2
MIN_DEPTH = 2.0         # yards of water over the bed for a swimmer on the surface
DEEP_DEPTH = 4.0        # ... and for one under it
SHORE_STEPS = 4         # samples (about 33 yards) from dry ground
OFFSHORE_STEPS = 15     # about 125 yards
MAX_RISE = 4.5          # yards up or down to a neighbouring sample (about 28 degrees): steeper is a cliff
SPACING = {'land': 25.0, 'water': 30.0, 'deep': 35.0, 'anchor': 20.0}
# Water spots wander too, but cannot walk (creature_movement_override Ground 0), so they never swim out onto land.
WANDER = {'land': 5, 'water': 6, 'deep': 6, 'anchor': 6}
TOWN_RADIUS = 80.0
LAND_KEEP = 0.2         # share of acceptable land samples kept as candidates (memory); water keeps all
DEFAULTS = {'land': 150.0, 'water': 150.0, 'deep': 40.0}


def zone_lut():
    """area id -> its top-level zone id (AreaTable.dbc: field 2 is the parent)."""
    parent = {r[0]: r[2] for r in dbc('AreaTable.dbc')}
    lut = np.zeros(65536, np.int32)
    for area in parent:
        zone, hops = area, 0
        while parent.get(zone) and hops < 8:
            zone, hops = parent[zone], hops + 1
        lut[area] = zone
    return lut


def dilate(mask, steps):
    """Cells within `steps` (Chebyshev) of a true cell: a row pass, then a column pass."""
    rows = mask.copy()
    for d in range(1, steps + 1):
        rows[d:] |= mask[:-d]
        rows[:-d] |= mask[d:]
    out = rows.copy()
    for d in range(1, steps + 1):
        out[:, d:] |= rows[:, :-d]
        out[:, :-d] |= rows[:, d:]
    return out


def near_dry(dry, key, steps):
    """`dilate` over the tile and its eight neighbours, so a shore in the next tile counts."""
    m, gx, gy = key
    mosaic = np.zeros((3 * N, 3 * N), bool)
    for di in (-1, 0, 1):
        for dj in (-1, 0, 1):
            block = dry.get((m, gx + di, gy + dj))
            if block is not None:
                mosaic[(di + 1) * N:(di + 2) * N, (dj + 1) * N:(dj + 2) * N] = block
    return dilate(mosaic, steps)[N:2 * N, N:2 * N]


def rise(h):
    """Largest height difference to the four neighbouring samples."""
    p = np.pad(h, 1, mode='edge')
    return np.max(np.abs(np.stack([p[:-2, 1:-1], p[2:, 1:-1], p[1:-1, :-2], p[1:-1, 2:]]) - h), axis=0)


class Grid:
    """Points per map in square cells, for spacing checks."""

    def __init__(self, cell):
        self.cell, self.cells = cell, {}

    def add(self, m, x, y):
        self.cells.setdefault((m, int(x // self.cell), int(y // self.cell)), []).append((x, y))

    def clear_of(self, m, x, y, radius):
        cx, cy, reach = int(x // self.cell), int(y // self.cell), int(math.ceil(radius / self.cell))
        for i in range(cx - reach, cx + reach + 1):
            for j in range(cy - reach, cy + reach + 1):
                for px, py in self.cells.get((m, i, j), ()):
                    if (px - x) ** 2 + (py - y) ** 2 < radius * radius:
                        return False
        return True


def samples(tile):
    """Heights, liquid and dry ground on the sample grid of one tile."""
    idx = np.arange(0, maptiles.RES, STEP)
    I, J = np.meshgrid(idx, idx, indexing='ij')
    h = tile.height[I, J]
    kind = tile.liquid_type[I // 8, J // 8]
    level = tile.liquid_level[I, J]
    has_level = ~np.isnan(level)
    level0 = np.nan_to_num(level, nan=-1e9)
    wet = (kind & 15 != 0) & has_level & (level0 > h + 0.1)
    dry = ~wet & (h > -5000)
    swim = (kind & (maptiles.WATER | maptiles.OCEAN) != 0) & (kind & (maptiles.MAGMA | maptiles.SLIME) == 0) & has_level
    return I, J, h, level0, dry, swim


def scan(maps_dir, wanted, lut, critters_by_tile, underwater_by_tile, rng):
    """Two passes over the tiles: dry ground first (for shores across tile edges), then areas and candidates."""
    keys = [(m, gx, gy, path) for m in MAPS for gx, gy, path in maptiles.tiles(maps_dir, m)]
    dry_by_tile = {}
    for m, gx, gy, path in keys:
        dry_by_tile[(m, gx, gy)] = samples(maptiles.Tile(path, gx, gy))[4]

    area = {k: {} for k in ('land', 'water', 'deep')}
    candidates = {k: [] for k in ('land', 'water', 'deep', 'anchor')}
    critters = {}
    wanted_arr = np.array(sorted(wanted))
    for m, gx, gy, path in keys:
        tile = maptiles.Tile(path, gx, gy)
        I, J, h, level, dry, swim = samples(tile)
        zone = lut[tile.area[I // 8, J // 8]]

        def zone_at(fi, fj):
            return int(lut[tile.area[min(int(fi), 127) // 8, min(int(fj), 127) // 8]])

        for fi, fj in critters_by_tile.get((m, gx, gy), ()):
            z = zone_at(fi, fj)
            critters[z] = critters.get(z, 0) + 1
        inside = np.isin(zone, wanted_arr)
        # Beside a creature that lives underwater: same depth, a few yards off, if the water there is deep enough.
        for fi, fj, x, y, z in underwater_by_tile.get((m, gx, gy), ()):
            i, j = min(int(round(fi)), 128), min(int(round(fj)), 128)
            lv, bed = tile.liquid_level[i, j], tile.height[i, j]
            if not np.isnan(lv) and lv - z >= 1.5 and lv - bed >= MIN_DEPTH + 1 and zone_at(fi, fj) in wanted:
                a = rng.uniform(0, 2 * math.pi)
                candidates['anchor'].append((m, x + 6 * math.cos(a), y + 6 * math.sin(a),
                                             float(max(bed + 1.0, min(z, lv - 1.0))), zone_at(fi, fj)))
        if not inside.any():
            continue
        depth = level - h
        land_ok = inside & dry & ~tile.hole(I, J) & (rise(h) <= MAX_RISE)
        water_ok = inside & swim & (depth >= MIN_DEPTH) & near_dry(dry_by_tile, (m, gx, gy), SHORE_STEPS)
        deep_ok = (inside & swim & (depth >= DEEP_DEPTH) & ~water_ok
                   & near_dry(dry_by_tile, (m, gx, gy), OFFSHORE_STEPS))
        x, y = tile.world(I, J)
        heights = {'land': h, 'water': np.maximum(level - 2.0, h + 0.3), 'deep': level - np.minimum(depth * 0.5, 4.0)}
        for kind, mask in (('land', land_ok), ('water', water_ok), ('deep', deep_ok)):
            ids, counts = np.unique(zone[mask], return_counts=True)
            for z, c in zip(ids.tolist(), counts.tolist()):
                area[kind][z] = area[kind].get(z, 0) + c * CELL_AREA
            keep = mask & (rng.random(mask.shape) < LAND_KEEP) if kind == 'land' else mask
            hz = heights[kind]
            candidates[kind] += [(m, a, b, float(c), int(z)) for a, b, c, z in zip(x[keep], y[keep], hz[keep],
                                                                                    zone[keep])]
    return area, critters, candidates


def pick(candidates, target, spacing, taken, towns, rng):
    """Up to `target` spots from the candidates, spaced out, away from towns and from everything already placed."""
    rng.shuffle(candidates)
    out = []
    for m, x, y, z, _zone in candidates:
        if len(out) >= target:
            break
        if not towns.clear_of(m, x, y, TOWN_RADIUS) or not taken.clear_of(m, x, y, spacing):
            continue
        taken.add(m, x, y)
        out.append((m, x, y, z))
    return out


def sql_lines(spots):
    lines = [
        '-- mod-battlemon: extra wild Pokemon spots (tools/gen_wild_spawns.py). Generated; do not edit by hand.',
        f'DELETE FROM `creature` WHERE `guid` BETWEEN {GUID_BASE} AND {GUID_LAST};',
        f'DELETE FROM `creature_movement_override` WHERE `SpawnId` BETWEEN {GUID_BASE} AND {GUID_LAST};',
        f'DELETE FROM `creature_template` WHERE `entry` = {ENTRY};',
        'INSERT INTO `creature_template` (`entry`, `name`, `subname`, `minlevel`, `maxlevel`, `faction`, `npcflag`, '
        '`speed_walk`, `speed_run`, `unit_class`, `type`, `flags_extra`, `ScriptName`) VALUES '
        f"({ENTRY}, 'Wild Pokemon', '', 1, 1, 188, 0, 1, 1.14286, 1, 8, 0, '');",
        f'DELETE FROM `creature_template_model` WHERE `CreatureID` = {ENTRY};',
        'INSERT INTO `creature_template_model` (`CreatureID`, `Idx`, `CreatureDisplayID`, `DisplayScale`, '
        f'`Probability`) VALUES ({ENTRY}, 0, {INVISIBLE}, 1, 1);',
    ]
    rows, swimmers, guid, rng = [], [], GUID_BASE, random.Random(1)
    for kind in ('land', 'water', 'deep', 'anchor'):
        wander = WANDER[kind]
        for m, x, y, z in spots[kind]:
            rows.append(f"({guid}, {ENTRY}, {m}, 1, 1, {x:.3f}, {y:.3f}, {z:.3f}, {rng.uniform(0, 6.283):.3f}, 300, "
                        f"{wander}, {1 if wander else 0}, 'mod-battlemon wild {kind}')")
            if kind != 'land':
                swimmers.append(f'({guid}, 0, 1)')
            guid += 1
    assert guid - 1 <= GUID_LAST, 'more spots than the guid range holds'
    for i in range(0, len(rows), 500):
        lines.append('INSERT INTO `creature` (`guid`, `id`, `map`, `spawnMask`, `phaseMask`, `position_x`, '
                     '`position_y`, `position_z`, `orientation`, `spawntimesecs`, `wander_distance`, `MovementType`, '
                     '`Comment`) VALUES\n' + ',\n'.join(rows[i:i + 500]) + ';')
    for i in range(0, len(swimmers), 1000):
        lines.append('INSERT INTO `creature_movement_override` (`SpawnId`, `Ground`, `Swim`) VALUES\n'
                     + ',\n'.join(swimmers[i:i + 1000]) + ';')
    return lines


def build(maps_dir, density, report):
    rng = np.random.default_rng(20261128)
    prng = random.Random(20261128)
    rules = {z: name for z, _lo, _hi, _types, name in zones()}
    lut = zone_lut()
    maps = ','.join(map(str, MAPS))
    taken = Grid(30.0)
    critters_by_tile, underwater_by_tile = {}, {}
    # Every creature but ours: critters count towards the density and keep the spacing; the rest may stand underwater.
    for m, x, y, z, critter in query(
            'SELECT c.map, c.position_x, c.position_y, c.position_z, t.type = 8 FROM creature c JOIN creature_template t '
            f'ON t.entry = c.id WHERE c.id <> {ENTRY} AND c.guid NOT BETWEEN {GUID_BASE} AND {GUID_LAST} '
            f'AND c.map IN ({maps});'):
        m, x, y, z = int(m), float(x), float(y), float(z)
        gx, gy, fi, fj = maptiles.tile_coords(x, y)
        if critter == '1':
            critters_by_tile.setdefault((m, gx, gy), []).append((fi, fj))
            taken.add(m, x, y)
        else:
            underwater_by_tile.setdefault((m, gx, gy), []).append((fi, fj, x, y, z))
    for m, x, y in query('SELECT map, position_x, position_y FROM creature WHERE guid BETWEEN 9800000 AND 9809999;'):
        taken.add(int(m), float(x), float(y))
    towns = Grid(TOWN_RADIUS)
    for m, x, y in query('SELECT c.map, c.position_x, c.position_y FROM creature c JOIN creature_template t '
                         f'ON t.entry = c.id WHERE t.npcflag & (65536 | 128 | 8192) AND c.map IN ({maps});'):
        towns.add(int(m), float(x), float(y))

    area, critters, candidates = scan(maps_dir, set(rules), lut, critters_by_tile, underwater_by_tile, rng)
    by_zone = {k: {} for k in candidates}
    for kind, items in candidates.items():
        for c in items:
            by_zone[kind].setdefault(c[4], []).append(c)
    spots = {k: [] for k in candidates}
    lines = []
    for z in sorted(rules):
        have = critters.get(z, 0)
        wants = {'land': max(0, round(density['land'] * area['land'].get(z, 0) / 1e6) - have),
                 'water': round(density['water'] * area['water'].get(z, 0) / 1e6),
                 'deep': round(density['deep'] * area['deep'].get(z, 0) / 1e6),
                 'anchor': len(by_zone['anchor'].get(z, []))}
        got = {}
        # Water first: shores are scarce, ground is not.
        for kind in ('anchor', 'water', 'deep', 'land'):
            got[kind] = pick(by_zone[kind].get(z, []), wants[kind], SPACING[kind], taken, towns, prng)
            spots[kind] += got[kind]
        lines.append(f"{rules[z][:24]:24} {z:5}  ground {area['land'].get(z, 0) / 1e6:5.2f}  critters {have:4}  "
                     + '  '.join(f'+{k} {len(got[k]):4}/{wants[k]:<4}' for k in ('land', 'water', 'deep', 'anchor')))
    with open(OUT, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(sql_lines(spots)) + '\n')
    total = sum(len(v) for v in spots.values())
    print(f'{total} spots: ' + ', '.join(f'{len(spots[k])} {k}' for k in spots) + f' -> {os.path.relpath(OUT, ROOT)}')
    if report:
        print('\n'.join(lines))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('--maps', required=True, help='directory with the extracted .map tiles')
    for kind, value in DEFAULTS.items():
        parser.add_argument(f'--{kind}', type=float, default=value, help=f'{kind} spots per million square yards')
    parser.add_argument('--report', action='store_true')
    args = parser.parse_args()
    build(args.maps, {k: getattr(args, k) for k in DEFAULTS}, args.report)
