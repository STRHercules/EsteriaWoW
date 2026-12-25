"""No vendor loop worth walking: with every yield node of a crafting tree learned and the best reputation discount,
a recipe made only of things a vendor sells may gain at most WORTH copper a day, because extra items have a daily
limit. Vendors with limited stock are left out. Reads the realm's tables from
ac-database; needs the server's DBC files like tools/stage_ascendant.py.

  python tests/check_economy.py
"""
import re
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(HERE / 'tools'))
import stage_ascendant as stage  # noqa: E402
from test_trees import trees  # noqa: E402

CREATE = (24, 157, 53)      # create item, create item 2, enchant (a vellum becomes a scroll)
INFINITE = float('inf')
DISCOUNT = 0.8              # exalted
WORTH = 50000               # 5 gold, less than one level 80 daily quest pays
# shortcut: disenchanting what was crafted is not followed, add it when a tree touches vendor-only gear


def query(sql):
    out = subprocess.run(['docker', 'exec', '-i', 'ac-database', 'sh', '-c', 'mysql -N -uroot -p"$MYSQL_ROOT_PASSWORD" '
                          + stage.m.WORLD_DB], input=sql.encode(), capture_output=True, check=True).stdout
    return [line.split('\t') for line in out.decode('utf-8', 'replace').splitlines()]


def recipes(skills):
    spells = stage.m.server_dbc('Spell')
    by_id = {r[0]: r for r in spells.rows}
    out = []
    for row in stage.m.server_dbc('SkillLineAbility').rows:
        spell = by_id.get(row[2])
        if row[1] not in skills or not spell:
            continue
        needs = [(spell[52 + i], spell[60 + i]) for i in range(8) if 0 < spell[52 + i] < 2 ** 31]
        for i in range(3):
            if spell[71 + i] in CREATE and spell[107 + i] and needs:
                base = spell[80 + i] - 2 ** 32 if spell[80 + i] >= 2 ** 31 else spell[80 + i]
                out.append((row[1], spells.text(spell[136]), spell[107 + i], max(1, base + spell[74 + i]), needs))
    return out


def main():
    kinds, all_trees = trees()
    crafts = [s for s, kind in kinds.items() if kind == 2]
    items = {int(r[0]): (int(r[1]), int(r[2]), int(r[3]), int(r[4]), int(r[5])) for r in query(
        'SELECT entry, class, subclass, Quality, SellPrice, CEIL(BuyPrice / GREATEST(BuyCount, 1)) FROM item_template')}
    sold = {int(r[0]) for r in query('SELECT DISTINCT item FROM npc_vendor WHERE ExtendedCost = 0 AND maxcount = 0')}
    perfect = {int(a): int(b) for a, b in query('SELECT spellId, perfectItemType FROM skill_perfect_item_template')}
    assert perfect
    # every node at once, both capstones too: more than any player can own
    fx = {s: {} for s in crafts}
    for skill in crafts:
        for _, effect, amount, param in all_trees[skill]:
            have = fx[skill].get(effect, (0, 0))
            fx[skill][effect] = (have[0] + amount, max(have[1], param))

    def yields(skill, item):
        """extra copies per craft, and the share of one common reagent that is kept"""
        kind, sub, quality = items[item][:3]
        group = kind * 100 + (0 if kind in (3, 16) else sub)
        extra = 0.0
        if quality <= (2 if kind == 3 else 3):
            extra = sum(fx[skill][e][0] * n for e, n in (('made_a', 1), ('made_b', 1), ('made_c', 1), ('made_twice', 2))
                        if e in fx[skill] and fx[skill][e][1] == group)
        for effect in ('transmute_pct', 'gem_rare', 'perfect_pct'):     # counted for everything the skill makes
            extra += fx[skill].get(effect, (0, 0))[0]
        return extra / 100, fx[skill].get('reagent_pct', (0, 0))[0] / 100

    limit = int(re.search(r'^Ascendant\.BonusItemsPerDay = (\d+)', (HERE / 'conf/mod_esteria_ascendant.conf.dist')
                          .read_text(encoding='utf-8'), re.M)[1])
    cost = {i: items[i][4] * DISCOUNT for i in sold if i in items and items[i][4]}
    known = [r for r in recipes(crafts) if r[2] in items and all(i in items for i, _ in r[4])]

    def price(recipe):
        skill, _, item, count, needs = recipe
        total = sum(cost.get(i, INFINITE) * n for i, n in needs)
        if total == INFINITE:
            return INFINITE, count
        extra, kept = yields(skill, item)
        common = [cost[i] for i, _ in needs if items[i][0] in (3, 7) and items[i][2] <= 1]
        return total - kept * max(common, default=0), count + extra

    for _ in range(12):                                         # what a craft makes may be another one's reagent
        for recipe in known:
            total, count = price(recipe)
            if total / count < cost.get(recipe[2], INFINITE):
                cost[recipe[2]] = total / count
    loops, checked, before = [], 0, []
    for recipe in known:
        total, count = price(recipe)
        if total == INFINITE:
            continue
        checked += 1
        sale = items[recipe[2]][3]
        if sale * count > total:
            plain = sum(cost[i] * n for i, n in recipe[4])
            (before if sale * recipe[3] > plain else loops).append(
                (recipe[1], recipe[0], round(total), round(sale * count), sale * limit))
    print(f'{len(known)} recipes, {checked} from vendor goods alone, {len(before)} already profitable without a tree')
    for title, rows in (('already', before), ('with the tree', loops)):
        for row in rows:
            print(f'  {title}: {row[0]} ({row[1]}) costs {row[2]}, sells for {row[3]}; '
                  f'extra items at most {row[4]} a day')
    assert checked and all(row[4] <= WORTH for row in before + loops)


if __name__ == '__main__':
    main()
