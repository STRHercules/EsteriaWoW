"""The generated Poke Ball item SQL must match the constants and rules in src/BattlemonBall.h."""
import os
import re

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
header = open(os.path.join(ROOT, 'src', 'BattlemonBall.h'), encoding='utf-8').read()
base = int(re.search(r'LEGACY_BASE = (\d+)', header).group(1))
shiny = int(re.search(r'LEGACY_SHINY_OFFSET = (\d+)', header).group(1))

sql = open(os.path.join(ROOT, 'data', 'sql', 'db-world', 'base', '2026_11_05_05_battlemon_ball_items.sql'),
           encoding='utf-8').read()
rows = re.findall(r"^\((\d+), 15, 0, '((?:[^']|'')*)', \d+, (\d+), (\d+), 1, 0, 0, 0, 1, \d+, 0, 0, -1, '(?:[^']|'')*', "
                  r"'(\w+)', \d+\)", sql, re.M)
assert len(rows) == len(re.findall(r'^\(\d+,', sql, re.M)) > 2000, 'unparsed rows'
seen = set()
for entry, name, quality, flags, script in rows:
    entry = int(entry)
    assert entry not in seen, entry
    seen.add(entry)
    is_shiny = entry - base >= shiny
    species = entry - base - (shiny if is_shiny else 0)
    assert 0 < species < shiny, entry
    assert name.startswith('Shiny ') == is_shiny, name        # the name is what the auction house searches
    assert int(quality) == (3 if is_shiny else 1), name
    assert int(flags) & 0x20, name                              # ITEM_FLAG_NO_USER_DESTROY
    assert script == 'item_battlemon_ball', name                # must match the ItemScript in BattlemonBall.cpp
cpp = open(os.path.join(ROOT, 'src', 'BattlemonBall.cpp'), encoding='utf-8').read()
assert 'item_battlemon_ball' in cpp and 'item_battlemon_bag' in cpp

# The 2026-11-26 templates are built in SQL from the catalog; the entry formulas there must match the header.
new = open(os.path.join(ROOT, 'data', 'sql', 'db-world', 'base', '2026_11_26_04_battlemon_wow_items.sql'),
           encoding='utf-8').read()
bag = int(re.search(r'BAG_ITEM_BASE = (\d+)', header).group(1))
mon = int(re.search(r'POKEMON_BASE = (\d+)', header).group(1))
first = int(re.search(r'FIRST_BALL_ID = (\d+)', header).group(1))
slots = int(re.search(r'BALL_SLOTS = (\d+)', header).group(1))
species_slots = int(re.search(r'SPECIES_SLOTS = (\d+)', header).group(1))
last = mon + 2 * slots * species_slots - 1
assert f'SELECT {bag} + i.`id`' in new and f'BETWEEN {bag} AND {bag + 999}' in new
assert f'SELECT {mon} + ((b.`id` - {first}) * 2 + sh.`v`) * {species_slots} + s.`id`' in new
assert f'b.`id` BETWEEN {first} AND {first + slots - 1}' in new and f's.`id` < {species_slots}' in new
assert f'BETWEEN {mon} AND {last}' in new
assert last <= 5000000, 'the dev client refuses added item rows above 5000000'
lua = open(os.path.join(ROOT, 'addon', 'Battlemon', 'UI', 'BagFrame.lua'), encoding='utf-8').read()
assert f'(entry >= {mon} and entry <= {last})' in lua, 'the ball tooltip must know the range'
tag = int(re.search(r'TAG_ENCHANT_BASE = (\d+)', header).group(1))
# Above every real enchant (Battlemon custom ones end at 700033) and still a positive int32 in item links.
assert f'local TAG_BASE = {tag}' in lua and tag > 700033 and tag + 100000000 < 2 ** 31, 'tag enchant range'
assert "'item_battlemon_bag'" in new and "'item_battlemon_ball'" in new
assert all(ord(c) < 128 for c in new), 'deploy SQL goes through mysql without a charset: keep it ASCII'
print('ok', len(seen))
