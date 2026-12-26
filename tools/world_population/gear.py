"""Weapon and armour numbers for the imported items: Retail's mix of stats at 3.3.5 sizes.

Retail stores each stat as a share of a budget and its levels were squashed several times; the packs' own numbers run to
twice the best 3.3.5 gear. So level, damage, armour and speed come from Esteria's stock items (entry < 56000) of the same
kind, quality and required level, and the stats are Retail's shares of 3.3.5's own budget (RandPropPoints.dbc).
"""
import statistics
import struct
from collections import defaultdict

from repair import retail_items

STOCK = 56_000
AGI, STR, INT, SPI, STA, HIT, CRIT, HASTE, SPELL = 3, 4, 5, 6, 7, 31, 32, 36, 45
SAME = {AGI: AGI, STR: STR, INT: INT, SPI: SPI, STA: STA, 32: CRIT, 36: HASTE, 13: 13, 14: 14, 31: HIT, 37: 37, 45: SPELL,
        49: HIT, 40: HASTE}  # mastery and versatility do not exist here
EITHER = {71: (STR, AGI, INT), 72: (STR, AGI), 73: (AGI, INT), 74: (STR, INT)}
BUDGET = {1: 0, 5: 0, 20: 0, 7: 0, 17: 0, 3: 1, 10: 1, 6: 1, 8: 1, 12: 1, 2: 2, 9: 2, 11: 2, 16: 2, 14: 2, 23: 2, 22: 3, 13: 3, 21: 3, 15: 4, 25: 4, 26: 4, 28: 4}
NUMBERS = ("armor", "block", "dmg_min1", "dmg_max1", "delay")


class Gear:
    def __init__(self, live_db, dbc):
        data = (dbc / "RandPropPoints.dbc").read_bytes()
        _m, count, fields, size, _s = struct.unpack_from("<4s4I", data)
        self.points = {r[0]: r[1:] for r in (struct.unpack_from(f"<{fields}I", data, 20 + i * size) for i in range(count))}
        self.like, levels = defaultdict(list), defaultdict(list)
        for r in live_db.execute(f"SELECT entry,class,subclass,InventoryType,Quality,ItemLevel,RequiredLevel,{','.join(NUMBERS)} FROM item_template "
                                 "WHERE entry<? AND class IN (2,4) AND InventoryType>0 AND RequiredLevel>0 AND ItemLevel<285 ORDER BY entry", (STOCK,)):
            slot = 5 if r[3] == 20 else r[3]
            if r[1] == 4 or r[9]:  # a weapon without damage is a prop
                self.like[r[1], r[2], slot].append(r)
            levels[r[4], r[6]].append(r[5])
        self.levels = {k: int(statistics.median(v)) for k, v in levels.items()}

    def level(self, quality: int, required: int) -> int:
        return self.levels[min((k for k in self.levels if k[0] == quality), key=lambda k: (abs(k[1] - required), k[1]))]

    def primary(self, stat: int, r: dict) -> int:
        """Items for several kinds of hero: the stat of the armour's usual wearer, else by turns."""
        options = EITHER[stat]
        usual = {1: INT, 2: AGI, 3: AGI, 4: STR}.get(r["subclass"]) if r["class"] == 4 and r["InventoryType"] != 16 else \
            {10: INT, 19: INT, 15: AGI, 2: AGI, 3: AGI, 18: AGI, 13: AGI}.get(r["subclass"], STR) if r["class"] == 2 else None
        return usual if usual in options else options[r["entry"] % len(options)]

    def fit(self, r: dict, required: int) -> bool:
        """Sets level, damage, armour and stats of one item row. False if 3.3.5 has nothing of its kind."""
        slot = 5 if r["InventoryType"] == 20 else r["InventoryType"]
        like = self.like.get((r["class"], r["subclass"], slot)) or (r["class"] == 4 and self.like.get((4, 0, slot)))
        quality = min(max(r["Quality"], 2), 4)
        if not like or r["Quality"] < 2:
            return False
        r["RequiredLevel"], r["ItemLevel"] = required, self.level(quality, required)
        near = min(like, key=lambda o: (abs(o[5] - r["ItemLevel"]) + 15 * abs(o[4] - quality), o[0]))
        r.update(zip(NUMBERS, near[7:]))
        r["dmg_min2"] = r["dmg_max2"] = r["ArmorDamageModifier"] = r["ScalingStatDistribution"] = r["ScalingStatValue"] = 0
        for i in range(1, 11):
            r[f"stat_type{i}"] = r[f"stat_value{i}"] = 0
        source = retail_items().get(r["_donor"])
        group = BUDGET.get(r["InventoryType"])
        if r["RandomSuffix"] or not source or group is None:
            return True
        points = self.points[r["ItemLevel"]][{4: 0, 3: 5, 2: 10}[quality] + group]
        stats: dict[int, float] = defaultdict(float)
        for i in range(10):
            stat, share = int(source[f"StatModifier_bonusStat_{i}"]), int(source[f"StatPercentEditor_{i}"])
            stat = self.primary(stat, r) if stat in EITHER else SAME.get(stat)
            if stat and share > 0:
                stats[stat] += points * share / 10_000
        if INT in stats and SPELL not in stats:
            stats[SPELL] = stats[INT] * 1.17  # Retail's intellect carries the spell power
        for i, (stat, value) in enumerate(((s, round(v)) for s, v in sorted(stats.items()) if round(v) > 0), 1):
            r[f"stat_type{i}"], r[f"stat_value{i}"] = stat, value
        return True
