"""Check the generated trainer world (tools/gen_trainers.py) against the progression rules and the real catalog.

    python tests/test_trainers_sql.py
"""
import importlib.util
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from catalog import load_species

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
spec = importlib.util.spec_from_file_location('gen', os.path.join(ROOT, 'tools', 'gen_trainers.py'))
gen = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gen)
sql = open(gen.OUT, encoding='utf-8').read()
species = load_species()

caps = {g: cap for g, _, _, cap in gen.BADGES}
assert caps[0] == 20 and caps[8] == 100, caps
assert all(caps[g] < caps[g + 1] for g in range(8)), 'caps must rise with every badge'

by_gym = {}
for entry, gym, faction, name, sub, display, anchor, team in gen.GYMS:
    by_gym.setdefault(gym, set()).add(faction)
    members = [m.split(':')[0].split('@') for m in team.split(',')]
    levels = [int(lv) for _, lv in members]
    for sp, _ in members:
        assert int(sp) in species, f'{name}: species {sp} is not in the catalog'
    assert 1 <= len(members) <= 6, name
    # The ace is the strongest, and a challenger at the cap allowed before this gym can match it.
    assert max(levels) == levels[-1], f'{name}: the ace should be last'
    assert levels[-1] <= caps[gym - 1], f'{name}: ace {levels[-1]} above cap {caps[gym - 1]}'
    assert ':' in team.split(',')[-1], f'{name}: the ace holds an item'
    assert 951000 <= entry < 951100 and display > 0
assert by_gym == {g: {'A', 'H'} for g in range(1, 9)}, 'every gym needs an Alliance and a Horde leader'

# Every template the SQL creates has a WoW model, and INSERTs are idempotent.
entries = set(int(e) for e in re.findall(r"INSERT INTO `creature_template` \([^)]*\) VALUES \((\d+),", sql))
models = set(int(e) for e in re.findall(r"INSERT INTO `creature_template_model` \([^)]*\) VALUES \((\d+),", sql))
assert entries and entries == models, 'every trainer template needs a model row'
roamers = {e for e in entries if gen.ROAMER_BASE <= e <= gen.ROAMER_LAST}
assert len(entries) == len(gen.GYMS) + len(roamers) + len(gen.STEWARDS) + len(gen.LEAGUE) + len(gen.RIVALS)

# No two trainers share a name or a model, and no two stand within MIN_SPACING yards of each other.
names = re.findall(r"INSERT INTO `creature_template` \([^)]*\) VALUES \(\d+, ('(?:[^']|'')*'),", sql)
assert len(names) == len(set(names)), [n for n in names if names.count(n) > 1][:5]
displays = re.findall(r"INSERT INTO `creature_template_model` \([^)]*\) VALUES \(9\d+, \d+, (\d+),", sql)
assert len(displays) == len(set(displays)), 'a model is reused'
spots = [(int(m), float(x), float(y)) for e, m, x, y in re.findall(
    r"INSERT INTO `creature` \([^)]*\) VALUES \(\d+, (\d+), (\d+), 1, 1, (-?[\d.]+), (-?[\d.]+),", sql)
    if gen.ROAMER_BASE <= int(e) <= gen.ROAMER_LAST]
for i, (m, x, y) in enumerate(spots):
    for m2, x2, y2 in spots[i + 1:]:
        assert m != m2 or ((x - x2) ** 2 + (y - y2) ** 2) ** 0.5 >= gen.MIN_SPACING, ('trainers too close', m, x, y)

# The League: five stages in order, each stronger than the last, the Champion strongest; all above the last gym.
aces = []
for entry, stage, name, sub, display, anchor, team in gen.LEAGUE:
    members = [m.split(':')[0].split('@') for m in team.split(',')]
    for sp, _ in members:
        assert int(sp) in species, f'{name}: species {sp} is not in the catalog'
    assert len(members) == 6, f'{name} brings a full team'
    aces.append(max(int(lv) for _, lv in members))
assert [s for _, s, *_ in gen.LEAGUE] == [1, 2, 3, 4, 5]
assert aces == sorted(aces) and aces[-1] > aces[-2] and aces[0] > 72, aces

# Rivals: one per faction, a team for every badge count, never above what the player may use at that point.
assert {r[1] for r in gen.RIVALS} == {'A', 'H'}
for entry, faction, name, display, rosters in gen.RIVALS:
    tiers = gen.rival_team(rosters).split('|')
    assert len(tiers) == 8, name
    for badges, tier in enumerate(tiers, start=1):
        levels = [int(m.split(':')[0].split('@')[1]) for m in tier.split(',')]
        for m in tier.split(','):
            assert int(m.split('@')[0]) in species, f'{name}: species {m}'
        assert max(levels) <= caps[badges], f'{name} after badge {badges}: {max(levels)} above cap {caps[badges]}'
        assert len(levels) == min(len(rosters[min(badges, len(rosters)) - 1]), 6)
for entry in entries:
    assert f'DELETE FROM `creature_template` WHERE `entry` = {entry};' in sql, entry
guids = [int(g) for g in re.findall(r"INSERT INTO `creature` \([^)]*\) VALUES \((\d+),", sql)]
assert len(guids) == len(set(guids)) and all(gen.GUID_BASE <= g <= gen.GUID_LAST for g in guids)
assert f'DELETE FROM `creature` WHERE `guid` BETWEEN {gen.GUID_BASE} AND {gen.GUID_LAST};' in sql
roaming = len(guids) - 2 * len(gen.GYMS) - len(gen.LEAGUE) - 2  # gyms + stewards, League, its two stewards
assert roaming >= 100, f'only {roaming} roaming trainers placed'
assert 'Brock' not in sql and 'Misty' not in sql
print(f'PASS: 8 gyms x 2 factions, League of 5 in order, rivals within the cap, models for {len(entries)} templates, '
      f'{roaming} roaming trainers.')
