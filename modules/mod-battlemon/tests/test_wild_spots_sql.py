"""Check the generated wild spots (tools/gen_wild_spawns.py): one critter template, guids in range, spaced out, water
spots (surface, deep, beside underwater creatures) standing still and land spots wandering.

    python tests/test_wild_spots_sql.py
"""
import importlib.util
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
spec = importlib.util.spec_from_file_location('gen', os.path.join(ROOT, 'tools', 'gen_wild_spawns.py'))
gen = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gen)
sql = open(gen.OUT, encoding='utf-8').read()

# The template is a critter (BattlemonOverworld::TryMorphCritter only morphs critters) with an id the server knows.
header = open(os.path.join(ROOT, 'src', 'BattlemonOverworld.h'), encoding='utf-8').read()
assert f'WildSpotEntry = {gen.ENTRY};' in header
template = re.search(r"INSERT INTO `creature_template` \([^)]*\) VALUES \((\d+), '[^']*', '', 1, 1, \d+, 0, [\d.]+, "
                     r"[\d.]+, 1, (\d+), 0, ''\);", sql)
assert template and int(template.group(1)) == gen.ENTRY and template.group(2) == '8', 'the spot template must be a critter'
assert f'DELETE FROM `creature` WHERE `guid` BETWEEN {gen.GUID_BASE} AND {gen.GUID_LAST};' in sql
assert ';;' not in sql and '\n\n\n' not in sql

rows = re.findall(r"\((\d+), (\d+), (\d+), 1, 1, (-?[\d.]+), (-?[\d.]+), (-?[\d.]+), [\d.]+, 300, (\d+), (\d), "
                  r"'mod-battlemon wild (\w+)'\)", sql)
assert rows, 'no spots'
guids = [int(r[0]) for r in rows]
assert len(guids) == len(set(guids)) and min(guids) >= gen.GUID_BASE and max(guids) <= gen.GUID_LAST
no_ground = set(re.findall(r"\((\d+), 0, 1\)", sql))
assert f'DELETE FROM `creature_movement_override` WHERE `SpawnId` BETWEEN {gen.GUID_BASE} AND {gen.GUID_LAST};' in sql
counts = dict.fromkeys(gen.SPACING, 0)
grid = gen.Grid(30.0)
for guid, entry, m, x, y, z, wander, movement, kind in rows:
    assert int(entry) == gen.ENTRY and int(m) in gen.MAPS and kind in gen.SPACING, (guid, kind)
    # Every spot wanders; a water spot cannot walk, so it never leaves the water.
    assert int(wander) == gen.WANDER[kind] and movement == '1', (guid, kind, wander, movement)
    assert (kind != 'land') == (guid in no_ground), (guid, kind)
    counts[kind] += 1
    # No two spots of any kind closer than the smallest spacing.
    assert grid.clear_of(int(m), float(x), float(y), min(gen.SPACING.values()) - 0.01), ('spots too close', guid)
    grid.add(int(m), float(x), float(y))
assert all(counts.values()), counts

# The shore search reaches into the next tile: a dry cell at a block edge marks its neighbour's cells too.
import numpy as np  # noqa: E402
mask = np.zeros((9, 9), bool)
mask[4, 4] = True
grown = gen.dilate(mask, 2)
assert grown[2:7, 2:7].all() and grown.sum() == 25
tile = np.zeros((gen.N, gen.N), bool)
tile[0, 5] = True  # first row of the tile one step along x
assert gen.near_dry({(0, 1, 1): tile}, (0, 0, 1), 2)[-1, 5] and not gen.near_dry({(0, 1, 1): tile}, (0, 0, 1), 2)[-4, 5]
print('ok wild spots: ' + ', '.join(f'{n} {k}' for k, n in counts.items()))
