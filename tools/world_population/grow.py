"""Quest rewards grow with their owner: 3.3.5's own heirloom mechanism, one ScalingStatDistribution row per item.

  python grow.py      # after quests.py; changes esteria.sqlite, writes <work>/client/ScalingStatDistribution.dbc

The continents are open from level 10, and a level 10 cannot wear a level 80 reward. At 80 such an item has the statistics
gear.py gave it; below, 3.3.5's ScalingStatValues sets the pace. Armour comes from its shoulder, chest and cloak columns,
the only ones it has. Shields and what has no statistics keep their level: there is nothing to size them by.
"""
import math
import sqlite3
import struct

from gear import INT, SPELL
from repair import LOWEST
from snapshot import WORK
from transform import DBC, SCHEMA

FIRST, TOP = 5000, 80
PRIMARY, SHOULDER, TRINKET, ONE_HAND, RANGED, TERTIARY = 0x8, 0x1, 0x2, 0x4, 0x10, 0x40000
BUDGET = {1: PRIMARY, 5: PRIMARY, 20: PRIMARY, 7: PRIMARY, 17: PRIMARY, 3: SHOULDER, 6: SHOULDER, 8: SHOULDER, 10: SHOULDER, 12: TRINKET,
          13: ONE_HAND, 21: ONE_HAND, 22: ONE_HAND, 15: RANGED, 26: RANGED, 2: TERTIARY, 9: TERTIARY, 11: TERTIARY, 16: TERTIARY, 23: TERTIARY}
COLUMN = {SHOULDER: 2, TRINKET: 3, ONE_HAND: 4, RANGED: 5, PRIMARY: 17, TERTIARY: 18}  # of ScalingStatValues.dbc
REWARDS = [f"RewardItem{i}" for i in range(1, 5)] + [f"RewardChoiceItemID{i}" for i in range(1, 7)]


def table(name: str) -> dict[int, tuple]:
    """The realm's own rows: the client table and Esteria's additions to it."""
    out = {}
    for path in [DBC / f"{name}.dbc", *sorted((DBC / "cont").glob(f"{name}.dbc1*"))]:
        data = path.read_bytes()
        _m, count, fields, size, _s = struct.unpack_from("<4s4I", data)
        out |= {r[0]: r for r in (struct.unpack_from(f"<{fields}i", data, 20 + i * size) for i in range(count))}
    return out


def mask(r: dict) -> int:
    """What of the item grows and by which column; 0 if 3.3.5 cannot grow it."""
    slot, kind, caster = r["InventoryType"], r["subclass"], any(r[f"stat_type{i}"] in (INT, SPELL) and r[f"stat_value{i}"] for i in range(1, 11))
    bits = BUDGET.get(slot, 0)
    if r["class"] == 2 and bits:
        return bits | (0x4000 if kind == 19 else 0x2000 if bits == RANGED else (0x1000 if caster else 0x400) if slot == 17 else 0x800 if caster else 0x200)
    if slot == 16:
        return bits | 0x80000
    if bits and 1 <= kind <= 4:
        return bits | (0x100000 if slot in (5, 7, 20) else 0x20) << kind - 1
    return bits if slot in (2, 11, 12, 23) else 0


# Most a vendor pays, in copper by quality: stock averages for the levels at which these items can first be had. Retail's
# own prices would hand every character some 90,000 gold.
SELL = {0: 1000, 1: 1500, 2: 3000, 3: 5000, 4: 15000}


def prices(db: sqlite3.Connection) -> None:
    for quality, most in SELL.items():
        db.execute("UPDATE item_template SET SellPrice=? WHERE Quality=? AND SellPrice>?", (most, quality, most))
    db.execute("UPDATE item_template SET SellPrice=? WHERE Quality>? AND SellPrice>?", (SELL[4], max(SELL), SELL[4]))
    # Without a price in any donor (Retail asks a currency) a vendor would hand them out free, for resale without end.
    wanted = {r[0] for i in range(1, 7) for r in db.execute(f"SELECT RequiredItemId{i} FROM quest_template")}
    free = [r[0] for r in db.execute("SELECT entry FROM item_template WHERE BuyPrice<=1 AND class<>12") if r[0] not in wanted]
    db.executemany("DELETE FROM npc_vendor WHERE item=? AND ExtendedCost=0", ((i,) for i in free))


def main() -> None:
    db = sqlite3.connect(WORK / "esteria.sqlite")
    db.row_factory = sqlite3.Row
    values, stock = next(r for r in table("ScalingStatValues").values() if r[1] == TOP), table("ScalingStatDistribution")
    assert max(stock) < FIRST, max(stock)
    paid = {r[c] for r in db.execute(f"SELECT {','.join(REWARDS)} FROM quest_template") for c in REWARDS}
    made, fixed = [], 0
    for r in map(dict, db.execute("SELECT * FROM item_template WHERE class IN (2,4) AND InventoryType>0 AND RequiredLevel>? ORDER BY entry", (LOWEST,)).fetchall()):
        if r["entry"] not in paid:
            continue
        bits = mask(r)
        stats = [(r[f"stat_type{i}"], r[f"stat_value{i}"]) for i in range(1, 11) if r[f"stat_value{i}"]]
        if not bits or not (stats or r["class"] == 2):
            fixed += 1
            continue
        budget = values[COLUMN[bits & 0x4001F]]
        stats += [(-1, 0)] * (10 - len(stats))
        number = FIRST + len(made)
        made.append({"ID": number, "Maxlevel": TOP, "_region": r["_region"]} | {f"StatID_{i}": s for i, (s, _v) in enumerate(stats, 1)}
                    | {f"Bonus_{i}": math.ceil(v * 10_000 / budget) for i, (_s, v) in enumerate(stats, 1)})
        db.execute(f"UPDATE item_template SET RequiredLevel=?,ScalingStatDistribution=?,ScalingStatValue=?,{','.join(f'stat_type{i}=0,stat_value{i}=0' for i in range(1, 11))} "
                   "WHERE entry=?", (LOWEST, number, bits, r["entry"]))
    columns = [*SCHEMA["scalingstatdistribution_dbc"]["columns"], "_region"]
    db.execute("DROP TABLE IF EXISTS scalingstatdistribution_dbc")
    db.execute(f"CREATE TABLE scalingstatdistribution_dbc ({','.join(f'`{c}`' for c in columns)}, PRIMARY KEY (`ID`))")
    db.executemany(f"INSERT INTO scalingstatdistribution_dbc VALUES ({','.join('?' * len(columns))})", ([r[c] for c in columns] for r in made))
    prices(db)
    db.commit()
    order = ["ID", *(f"StatID_{i}" for i in range(1, 11)), *(f"Bonus_{i}" for i in range(1, 11)), "Maxlevel"]
    rows = [*stock.values(), *(tuple(r[c] for c in order) for r in made)]
    (WORK / "client" / "ScalingStatDistribution.dbc").write_bytes(
        struct.pack("<4s4I", b"WDBC", len(rows), 22, 88, 1) + b"".join(struct.pack("<22i", *r) for r in rows) + b"\0")
    print({"rewards that grow": len(made), "rewards of one level": fixed})


if __name__ == "__main__":
    main()
