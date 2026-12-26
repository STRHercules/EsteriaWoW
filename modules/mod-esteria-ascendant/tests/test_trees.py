"""Checks every tree in esteria_ascendant.sql: the nine places, known effects, wording, message length and the damage
budget of the weapon trees. python tests/test_trees.py"""
import re
from pathlib import Path

HERE = Path(__file__).resolve().parents[1]
SQL = (HERE / 'data/sql/db-world/esteria_ascendant.sql').read_text(encoding='utf-8')
RULES = (HERE / 'src/AscendantRules.h').read_text(encoding='utf-8')
SPELLS = (HERE / 'data/sql/db-world/esteria_ascendant_spells.sql').read_text(encoding='utf-8')
HEADER = (HERE / 'src/AscendantMgr.h').read_text(encoding='utf-8')
EFFECTS = set(re.findall(r'"(\w+)"', RULES[RULES.index('EFFECT_NAMES ='):RULES.index('inline Effect EffectByName')]))
# slot: level, required slot, ranks, cost, group
SHAPE = {1: (3, 0, 3, 3, 0), 2: (3, 0, 5, 1, 0), 3: (5, 0, 5, 1, 0), 4: (10, 0, 3, 2, 0), 5: (10, 0, 3, 1, 0),
         6: (20, 0, 3, 2, 0), 7: (20, 0, 3, 2, 0), 8: (75, 6, 1, 8, 1), 9: (75, 7, 1, 8, 1)}
SHIELD = 433
BUDGET = 6.0        # percent, plan section 7.1
# effects that hand out a row of ascendant_bonus_item
BONUS = {'bonus_item', 'second_item', 'rare_item', 'trophy', 'salvage_rare', 'box_item', 'box_rare', 'chest_item',
         'chest_rare', 'craft_rare', 'transmute_rare'}
# item class * 100 + subclass that made_* may name: potion, flask, scroll, food, enhancement, bandage, other
# consumable, bag, gem, parts, devices, cloth, glyph
MADE = {1, 3, 4, 5, 6, 7, 8, 100, 300, 701, 703, 705, 1600}


def trees():
    kinds = {int(i): int(kind) for i, kind in re.findall(r"^\((\d+), ([0-3]), \d+, \d+, '", SQL, re.M)}
    rows = re.findall(r"^\((\d+), (\d+), (\d), (\d+), (\d+), (\d), (\d), (\d), '(\w+)', ([\d.]+), ([\d.]+), ([\d.]+), "
                      r"'(.*)',\n    '(.*)',\n    '(\w+)'\)", SQL, re.M)
    assert len(rows) == 9 * len(kinds), (len(rows), len(kinds))
    out = {}
    for row in rows:
        node, skill, slot, level, req, ranks, cost, group = map(int, row[:8])
        per, base, param = map(float, row[9:12])
        where = f'node {node}'
        assert node == skill * 10 + slot and kinds.get(skill) is not None, where
        assert (level, req % 10, ranks, cost, group) == SHAPE[slot] and req in (0, node - 2), where
        assert row[8] in EFFECTS, (where, row[8])
        text, name = row[13].replace("''", "'"), row[12].replace("''", "'")
        assert len(text) <= 230 and len('\t'.join(row)) - len(row[13]) < 200, where    # one addon message each
        assert ('{p}' not in text) or param > 0, (where, 'names a value it does not have')
        assert name and set(re.findall(r'{(\w+)}', text)) <= {'a', 'p'}, where
        if row[8].startswith('made_'):
            assert param in MADE or (param == 0 and per and slot in (6, 7)), (where, param)
        out.setdefault(skill, []).append((slot, row[8], per * ranks + base, param))
    return kinds, out


def damage(nodes, skip):
    """Long-run damage of the nodes against one target, in percent. Shares of a hit count as they are; a buff counts by
    its uptime with a hit every 1.5 seconds. Openers and kill effects depend on how long creatures live: not counted."""
    fx = {}
    for slot, effect, amount, param in nodes:
        if slot != skip:
            have = fx.get(effect, (0.0, 0.0))
            fx[effect] = (have[0] + amount, max(have[1], param))

    def get(effect):
        return fx.get(effect, (0.0, 0.0))

    def uptime(effect, seconds):
        return seconds / (45 + 1.5 * 100 / get(effect)[1]) if get(effect)[1] else 0.0
    total = get('damage_pct')[0] + get('crit_pct')[0]                       # a critical hit does double damage
    total += sum(get(e)[0] for e in ('distance_pct', 'behind_pct', 'still_pct', 'momentum'))
    total += sum(get(e)[0] * get(e)[1] / 100 for e in ('strike', 'stagger', 'bleed'))
    longer = get('longer')[0]
    total += get('venom')[0] * get('venom')[1] / 100 * (6 + longer) / 6
    if 'combo' in fx:
        total += get('combo')[0] / (get('combo_count')[0] or get('combo')[1])
    total += get('tempo')[0] * uptime('tempo', 8 + longer) + get('focus')[0] * uptime('focus', 8)
    if 'sunder' in fx:      # 1% less armor is about 0.3% more physical damage
        total += get('sunder')[0] * 0.3 * (1 - (1 - get('sunder')[1] / 100) ** (10 / 1.5))
    if 'execute' in fx:     # one strike of 150% weapon damage per cooldown during the last quarter of a fight
        total += 150 / (20 / 1.5) * 0.25 * 0.5
    return total


def main():
    kinds, all_trees = trees()
    worst = {}
    for skill, nodes in all_trees.items():
        if kinds[skill] == 0 and skill != SHIELD:
            worst[skill] = max(damage(nodes, 8), damage(nodes, 9))
            assert worst[skill] <= BUDGET, (skill, round(worst[skill], 2))
    assert len(kinds) == 33
    for table in ('ascendant_skill', 'ascendant_node'):         # or the file fails when it is applied again
        listed = re.search(rf'^DELETE FROM `{table}` WHERE `skill_id` IN \(([\d, ]+)\);', SQL, re.M)[1]
        assert {int(i) for i in listed.split(',')} == set(kinds), table
    needed = {(s, n[1]) for s, nodes in all_trees.items() for n in nodes if n[1] in BONUS}
    given = {(int(s), key) for s, key in re.findall(r"^\((\d+), '(\w+)', \d+, [01], '", SQL, re.M)}
    assert needed == given, needed ^ given
    recognition = (HERE / 'data/sql/db-world/esteria_ascendant_recognition.sql').read_text(encoding='utf-8')
    skills = {int(a) for a in re.findall(r"^\(\d+, [0-3], \d+, \d+, '.*?', '\w+', (\d+)\)", SQL, re.M)}
    made = {int(i) for i in re.findall(r'DELETE FROM `achievement_dbc` WHERE `ID` = (\d+);', recognition)}
    fixed = {int(i) for i in re.findall(r'ACHIEVEMENT_\w+ += (9\d+)', HEADER)}
    rewards = re.findall(r"^\((9\d+), (\d+), (\d+), 0, 0, '', '', 0\)", recognition, re.M)
    shared = (HERE.parent / 'mod-account-achievements/conf/mod_achievements.conf.dist').read_text(encoding='utf-8')
    excluded = re.search(r'^Account\.Achievements\.Excluded = ([\d,]+)$', shared, re.M)[1]
    assert made <= {int(i) for i in excluded.split(',')}, 'they stay on the character that earned them'
    assert len(skills) == 33 and len(fixed) == 2 and made == skills | fixed, 'every achievement exists'
    assert {int(r[0]) for r in rewards} == skills and len({r[1] for r in rewards}) == 33, 'one title per skill'
    caches = {int(i) for i in re.findall(r"^\((93\d+), 15, 0, -1, '", recognition, re.M)}
    milestones = SQL[SQL.index('INSERT INTO `ascendant_milestone`'):SQL.index('DELETE FROM `ascendant_bonus_item`')]
    given = {int(i) for i in re.findall(r', (93\d+)\)', milestones)}
    assert caches == given and f'ITEM_CACHE           = {min(caches)},' in HEADER, 'the caches exist'
    ids = {int(i) for i in re.findall(r'SPELL_\w+\s*= (9300\d\d)', HEADER)} - {930099}
    assert ids == {int(i) for i in re.findall(r'VALUES \((9300\d\d),', SPELLS)}, \
        'AscendantMgr.h and the spell SQL differ'
    print(f'{len(all_trees)} trees in order; highest single-target damage gain '
          + ', '.join(f'{s}: {d:.1f}%' for s, d in sorted(worst.items(), key=lambda x: -x[1])[:5]))


if __name__ == '__main__':
    main()
