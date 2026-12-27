"""What the worldserver would refuse, skip or fix by itself at start, settled here instead; each loss goes to `issue`.

Called by transform.py on the finished rows of all regions, so that a reference into another region still counts.
"""
import csv
import math
import sqlite3
from collections import Counter, defaultdict
from functools import lru_cache

from snapshot import WORK

PAGES = ("tdb_1210", "draconic", "legion", "forever", "bfa", "ashamane", "dynasty", "skyfire")
POOL = 3_700_000  # first number of the pools made here; the block is empty on Live
SEASONS = {"Candy Bucket": 12, " - Hallow": 12, "Midsummer Bonfire": 1, " - MFF": 1, " - Xmas": 2, " - Winter Veil": 2, " - Val": 8, " - Brewfest": 24}
VISITORS = {109854: 12, 109825: 12, 109734: 12}  # people the donor has here during Hallow's End only
LOWEST = 10  # from this level on the continents are open
MONEY = (7400, 19000, 37000, 58000, 74000, 148000, 222000, 296000)  # quest_money_reward at level 80, difficulty 1 to 8
DONOR_PANDARIA = (54000, 78278)  # creature numbers whose drop chances the packs got wrong
MAX_LEVEL = 83  # creature_classlevelstats ends here; the donor levels stay in the packs for the scaling work
GOSSIP, QUESTGIVER, VENDOR, SPELLCLICK = 0x1, 0x2, 0x80, 0x1000000
NO_INVOKER = {0, 1, 2, 52, 60, 108, 109}  # events in these scripts that nobody causes
PROFESSION_SORTS = {24, 101, 121, 181, 182, 201, 264, 304, 324, 371, 373}
UNSUPPORTED = {128, 129, 130, 131, 132}  # SmartAI actions that need a newer client
# Parameters each action or event really has; the server skips a row with a value in one it does not know.
ACTION_PARAMS = {5: 1, 8: 1, 33: 1, 44: 1, 51: 0}
EVENT_PARAMS = {11: 0, 19: 1, 20: 1, 61: 0, 54: 0, 4: 0, 6: 0, 25: 0, 64: 1, 62: 2, 38: 4}


@lru_cache(maxsize=None)
def retail_items() -> dict[int, dict]:
    with (WORK / "db2" / "wago_Item.csv").open(encoding="utf-8") as handle:
        kinds = {int(r["ID"]): r for r in csv.DictReader(handle)}
    with (WORK / "db2" / "wago_ItemSparse.csv").open(encoding="utf-8") as handle:
        return {i: r | {"_kind": kinds[i]} for r in csv.DictReader(handle) if (i := int(r["ID"])) in kinds}


@lru_cache(maxsize=None)
def retail_creatures() -> dict[int, tuple]:
    db = sqlite3.connect(WORK / "dumps" / "tdb_1210.sqlite")
    return {r[0]: r[1:] for r in db.execute("SELECT entry,name,subname,type,unit_class FROM creature_template")}


def item_row(donor: int, entry: int, region: str) -> dict | None:
    """A Retail item without its numbers: enough for quest items, reagents and junk. Gear needs its stats added."""
    from transform import DISPLAY, defaults
    r = retail_items().get(donor)
    if not r:
        return None
    kind = r["_kind"]
    clamp = lambda v, low, high: max(low, min(high, int(v)))  # noqa: E731
    return defaults("item_template") | dict(
        entry=entry, name=r["Display_lang"], description=r["Description_lang"], **{"class": int(kind["ClassID"]) if int(kind["ClassID"]) < 17 else 15},
        subclass=int(kind["SubclassID"]) if int(kind["ClassID"]) < 17 else 0, SoundOverrideSubclass=-1, Quality=clamp(r["OverallQualityID"], 0, 7),
        BuyCount=1, BuyPrice=clamp(r["BuyPrice"], 0, 2**31 - 1), SellPrice=clamp(r["SellPrice"], 0, 2**31 - 1),
        InventoryType=clamp(r["InventoryType"], 0, 28), AllowableClass=-1, AllowableRace=-1, ItemLevel=clamp(r["ItemLevel"], 1, 300),
        RequiredLevel=0, maxcount=clamp(r["MaxCount"], 0, 32767), stackable=clamp(r["Stackable"], 1, 1000), bonding=clamp(r["Bonding"], 0, 5),
        Material=int(kind["Material"]), PageText=int(r["PageID"]), PageMaterial=clamp(r["PageMaterialID"], 0, 7), delay=1000, displayid=DISPLAY + donor, _donor=donor, _region=region)


def sampled_chances(rows: list[dict], seen: dict[tuple, float]) -> dict[tuple, float]:
    """(Entry, Item) -> chance for creatures whose plain drops add up to 3+ items a kill: the rates players sampled,
    where those are lower.

    The packs give every item such a creature was ever seen with its share of a page, not of a kill, so one kill
    dropped up to 140 items. Items without a sampled rate, quest items, groups and references stay as they are.
    """
    plain = defaultdict(list)
    for r in rows:
        if DONOR_PANDARIA[0] <= r["Entry"] < DONOR_PANDARIA[1] and not (r["QuestRequired"] or r["GroupId"] or r["Reference"]):
            plain[r["Entry"]].append(r)
    return {key: min(seen[key], r["Chance"]) for drops in plain.values() if sum(r["Chance"] for r in drops) >= 300
            for r in drops if (key := (r["Entry"], r["Item"])) in seen}


class Repair:
    def __init__(self, out, live, ids):
        self.out, self.live, self.ids, self.rows = out, live, ids, out.rows
        self.talkers: set[int] = set()
        self.back = {kind: {b: a for a, b in m.items()} for kind, m in ids.map.items()}

    def donor(self, kind, entry):
        return self.back.get(kind, {}).get(entry, entry)

    def have(self, kind: str) -> set[int]:
        table, column = {"creature": ("creature_template", "entry"), "gameobject": ("gameobject_template", "entry"),
                         "quest": ("quest_template", "ID"), "item": ("item_template", "entry")}[kind]
        return self.live.ids(kind) | {r[column] for r in self.rows[table].values()}

    def drop(self, table, test, kind=None, reason=None, ident=None, detail=None):
        for key, r in list(self.rows[table].items()):
            if test(r):
                del self.rows[table][key]
                if reason:
                    self.out.issue(r["_region"], kind or table, r[ident] if ident else key[0], reason, r[detail] if detail else "")

    def items(self) -> None:
        """Items something asks for that no pack defined, made from Retail's own tables."""
        have, wanted = self.have("item"), {}
        need = [("quest_template", f"{c}{i}") for c, n in (("RequiredItemId", 6), ("ItemDrop", 4), ("RewardItem", 4), ("RewardChoiceItemID", 6))
                for i in range(1, n + 1)] + [("quest_template", "StartItem"), ("gameobject_questitem", "ItemId"), ("creature_equip_template", "ItemID1"),
                                             ("creature_equip_template", "ItemID2"), ("creature_equip_template", "ItemID3")]
        for table, column in need:
            for r in self.rows[table].values():
                if r[column] and r[column] not in have:
                    wanted.setdefault(r[column], r["_region"])
        for table, column in (("creature_loot_template", "Item"), ("skinning_loot_template", "Item"), ("gameobject_loot_template", "Item"),
                              ("reference_loot_template", "Item"), ("npc_vendor", "item")):
            for r in self.rows[table].values():
                if not r.get("Reference") and r[column] not in have:
                    wanted.setdefault(r[column], r["_region"])
        for r in self.rows["smart_scripts"].values():
            if r["action_type"] in (56, 57) and r["action_param1"] not in have:
                wanted.setdefault(r["action_param1"], r["_region"])
        for r in self.rows["conditions"].values():
            if r["ConditionTypeOrReference"] in (2, 3) and r["ConditionValue1"] not in have:
                wanted.setdefault(r["ConditionValue1"], r["_region"])
        for entry, region in sorted(wanted.items()):
            row = item_row(self.donor("item", entry), entry, region)
            if row:
                self.out.add("item_template", row)
            else:
                self.out.issue(region, "item", entry, "Retail 12.1.5 has no such item")
        have = self.have("item")
        self.drop("gameobject_questitem", lambda r: r["ItemId"] not in have)
        self.drop("conditions", lambda r: r["ConditionTypeOrReference"] in (2, 3) and r["ConditionValue1"] not in have)
        self.drop("smart_scripts", lambda r: r["action_type"] in (56, 57) and r["action_param1"] not in have, "script",
                  "gives an item that does not exist", "entryorguid", "action_param1")
        for r in self.rows["creature_equip_template"].values():
            for c in ("ItemID1", "ItemID2", "ItemID3"):
                r[c] = r[c] if r[c] in have else 0
        for r in self.rows["quest_template"].values():
            for item, count, n in (("ItemDrop", "ItemDropQuantity", 4), ("RewardItem", "RewardAmount", 4), ("RewardChoiceItemID", "RewardChoiceItemQuantity", 6)):
                left = [(r[f"{item}{i}"], r[f"{count}{i}"]) for i in range(1, n + 1) if r[f"{item}{i}"] in have]
                for i in range(1, n + 1):  # no gaps: the client stops at the first empty one
                    r[f"{item}{i}"], r[f"{count}{i}"] = left[i - 1] if i <= len(left) else (0, 0)
            r["StartItem"] = r["StartItem"] if r["StartItem"] in have else 0

    def pages(self) -> None:
        """The writing in books, plaques and readable items, from the first donor that has it. Live's own pages end at 3622."""
        from transform import defaults
        live, texts = {r[0] for r in self.live.db.execute("SELECT ID FROM page_text")}, {}
        for donor in PAGES:
            db = sqlite3.connect(WORK / "dumps" / f"{donor}.sqlite")
            names = {r[1].lower(): r[1] for r in db.execute("PRAGMA table_info(page_text)")}
            pick = [names.get(a) or names[b] for a, b in (("id", "entry"), ("text", "text"), ("nextpageid", "next_page"))]
            for page, text, after in db.execute(f"SELECT {','.join(f'`{c}`' for c in pick)} FROM page_text"):
                if text and page not in live:
                    texts.setdefault(page, (text, after))
        readers = [(r, "Data0" if r["type"] == 9 else "Data7", "gameobject") for r in self.rows["gameobject_template"].values() if r["type"] in (9, 10)] \
            + [(r, "PageText", "item") for r in self.rows["item_template"].values()]
        for r, column, kind in readers:
            page = r[column]
            if page and page not in live and page not in texts:
                self.out.issue(r["_region"], kind, r["entry"], "its text is in no donor", page)
                r[column] = 0
            while page in texts:
                text, after = texts.pop(page)
                live.add(page)
                self.out.add("page_text", defaults("page_text") | dict(ID=page, Text=text, NextPageID=after if after in texts or after in live else 0, _region=r["_region"]))
                page = after

    def credits(self) -> None:
        """Creatures a quest counts but nobody spawned: usually invisible credits, so a bare record is enough."""
        from transform import DISPLAY, defaults, retail_looks, stock_displays
        have, wanted = self.have("creature"), {}
        for r in self.rows["quest_template"].values():
            for i in range(1, 5):
                if r[f"RequiredNpcOrGo{i}"] > 0:
                    wanted.setdefault(r[f"RequiredNpcOrGo{i}"], r["_region"])
        for r in self.rows["smart_scripts"].values():
            if r["action_type"] in (12, 33, 36):
                wanted.setdefault(r["action_param1"], r["_region"])
        for r in self.rows["creature_template"].values():
            for c in ("KillCredit1", "KillCredit2"):
                if r[c]:
                    wanted.setdefault(r[c], r["_region"])
        for entry, region in sorted(wanted.items()):
            if entry in have:
                continue
            donor = self.donor("creature", entry)
            known, looks = retail_creatures().get(donor), retail_looks().get(donor)
            if not known or not looks:
                self.out.issue(region, "creature", entry, "no donor knows this creature")
                continue
            self.out.add("creature_template", defaults("creature_template") | dict(
                entry=entry, name=known[0], subname=known[1] or "", minlevel=70, maxlevel=70, faction=35, type=known[2] or 10,
                unit_class=known[3] if known[3] in (1, 2, 4, 8) else 1, speed_walk=1, speed_run=1.14286, HealthModifier=1, ManaModifier=1,
                ArmorModifier=1, DamageModifier=1, ExperienceModifier=1, BaseAttackTime=2000, RangeAttackTime=2000, RegenHealth=1, _region=region))
            d, scale, chance = looks[0]
            self.out.add("creature_template_model", defaults("creature_template_model") | dict(
                CreatureID=entry, Idx=0, CreatureDisplayID=d if d in stock_displays() else DISPLAY + d, DisplayScale=scale or 1, Probability=1, _region=region))

    def creatures(self) -> None:
        rows = self.rows
        self.drop("creature_template", lambda r: r["entry"] == 0)
        have = self.have("creature")
        modelled = {r["CreatureID"] for r in rows["creature_template_model"].values()}
        self.drop("creature_template", lambda r: r["entry"] not in modelled, "creature", "has no look in any donor", "entry", "name")
        mine = {r["entry"]: r for r in rows["creature_template"].values()}
        scripted = {r["entryorguid"] for r in rows["smart_scripts"].values() if r["source_type"] == 0}
        guid_scripted = {r["id"] for r in rows["creature"].values() if -r["guid"] in scripted}
        sells = {r["entry"] for r in rows["npc_vendor"].values()}
        for entry, r in mine.items():
            for c in ("KillCredit1", "KillCredit2"):
                r[c] = r[c] if r[c] in have else 0
            r["difficulty_entry_1"] = r["difficulty_entry_2"] = r["difficulty_entry_3"] = 0
            r["type"] = {14: 8}.get(r["type"], r["type"] if r["type"] < 14 else 10)  # wild pets are critters
            r["minlevel"], r["maxlevel"] = sorted(max(1, min(MAX_LEVEL, v)) for v in (r["minlevel"], r["maxlevel"]))
            r["unit_class"] = r["unit_class"] if r["unit_class"] in (1, 2, 4, 8) else 1
            r["speed_walk"], r["speed_run"] = r["speed_walk"] or 1, r["speed_run"] or 1.14286
            r["flags_extra"] &= ~0x10000000
            if r["AIName"] == "SmartAI" and entry not in scripted | guid_scripted:
                r["AIName"] = ""
            elif not r["AIName"] and entry in scripted:
                r["AIName"] = "SmartAI"
            if r["gossip_menu_id"] or entry in self.talkers:
                r["npcflag"] |= GOSSIP
            if r["npcflag"] & VENDOR and entry not in sells:
                r["npcflag"] &= ~0x1F80
            r["npcflag"] &= ~SPELLCLICK  # its spells and vehicles are not on Esteria's client
        for table, column in (("creature", "id"), ("creature_equip_template", "CreatureID"), ("creature_text", "CreatureID"), ("npc_vendor", "entry"),
                              ("creature_default_trainer", "CreatureId"), ("creature_template_addon", "entry"),
                              ("creature_template_movement", "CreatureId"), ("creature_template_model", "CreatureID")):
            self.drop(table, lambda r: r[column] not in have)
        arms = {(r["CreatureID"], r["ID"]) for r in rows["creature_equip_template"].values()}
        for r in rows["creature"].values():
            r["ScriptName"] = ""
            if r["equipment_id"] and (r["id"], abs(r["equipment_id"])) not in arms:
                r["equipment_id"] = 0
        spawned = {r["guid"] for r in rows["creature"].values()}
        self.drop("creature_addon", lambda r: r["guid"] not in spawned)

    def objects(self) -> None:
        rows, focus = self.rows, self.live.ids("SpellFocusObject")
        self.drop("gameobject_template", lambda r: r["type"] in (11, 15), "gameobject", "a lift or ship: needs its own route", "entry", "name")
        self.drop("gameobject_template", lambda r: r["displayId"] == 4_145_030, "gameobject", "has no look in any donor", "entry", "name")
        for r in rows["gameobject_template"].values():
            r["AIName"] = "SmartGameObjectAI" if r["AIName"] else ""
            if (r["type"] == 22 and not r["Data0"]) or (r["type"] == 8 and r["Data0"] not in focus):
                self.out.issue(r["_region"], "gameobject", r["entry"], "a spell or crafting focus Esteria's client does not have: decoration only", r["name"])
                r["type"] = 5
                for i in range(24):
                    r[f"Data{i}"] = 0
        from transform import dbc_ids
        looks = dbc_ids("GameObjectDisplayInfo")
        self.drop("gameobject_template", lambda r: 0 < r["displayId"] < 4_000_000 and r["displayId"] not in looks, "gameobject", "has no look in Esteria's client", "entry", "name")
        loot = {r["Entry"] for r in rows["gameobject_loot_template"].values()} | {r[0] for r in self.live.db.execute("SELECT DISTINCT Entry FROM gameobject_loot_template")}
        for r in rows["gameobject_template"].values():
            if r["type"] in (3, 25) and r["Data1"] and r["Data1"] not in loot:
                self.out.issue(r["_region"], "gameobject", r["entry"], "no donor says what is inside", r["name"])
                r["Data1"] = 0
            if r["type"] == 3 and not r["Data0"]:
                r["Data0"] = 43  # the client opens a chest by its lock's spell; without one a click does nothing
        for r in rows["gameobject"].values():
            turn = [r[f"rotation{i}"] if abs(r[f"rotation{i}"]) > 1e-6 else 0 for i in range(4)]
            if abs(sum(v * v for v in turn) - 1) > 1e-3:
                turn = [0, 0, math.sin(r["orientation"] / 2), math.cos(r["orientation"] / 2)]
            r.update({f"rotation{i}": v for i, v in enumerate(turn)})
        have = self.have("gameobject")
        self.drop("gameobject", lambda r: r["id"] not in have, "gameobject", "its record is missing", "guid", "id")
        spawned = {r["guid"] for r in rows["gameobject"].values()}
        for table in ("gameobject_addon", "game_event_gameobject"):
            self.drop(table, lambda r: r["guid"] not in spawned)
        for table, column in (("gameobject_template_addon", "entry"), ("gameobject_questitem", "GameObjectEntry")):
            self.drop(table, lambda r: r[column] not in have)
        for r in rows["gameobject_addon"].values():
            if not 0 < r["invisibilityType"] < 12:  # the core knows 12 kinds
                r["invisibilityType"] = r["invisibilityValue"] = 0

    def item_rules(self) -> None:
        """No races, classes or factions; random stats from Esteria's own groups for the same slot and level."""
        db, used = self.live.db, defaultdict(Counter)
        for c, sub, slot, level, suffix in db.execute("SELECT class,subclass,InventoryType,ItemLevel,RandomSuffix FROM item_template WHERE RandomSuffix>0 AND entry<56000"):
            used[c, sub, slot][level // 20, suffix] += 1
            used[c, None, slot][level // 20, suffix] += 1
        from transform import dbc_ids
        skills = dbc_ids("SkillLine")
        for r in self.rows["item_template"].values():
            r["AllowableRace"] = r["AllowableClass"] = -1
            r["FlagsExtra"] &= ~3
            r["area"] = 0  # Retail zone numbers mean other places here
            if r["RequiredSkill"] and r["RequiredSkill"] not in skills:
                r["RequiredSkill"] = r["RequiredSkillRank"] = 0
            if r["RandomSuffix"] or r["RandomProperty"]:
                r["RandomProperty"] = 0
                groups = used.get((r["class"], r["subclass"], r["InventoryType"])) or used.get((r["class"], None, r["InventoryType"]))
                if not groups:
                    self.out.issue(r["_region"], "item", r["entry"], "had random stats; Esteria has none for this slot", r["name"])
                    r["RandomSuffix"] = 0
                    continue
                band = r["ItemLevel"] // 20
                r["RandomSuffix"] = min(groups, key=lambda g: (abs(g[0] - band), -groups[g], g[1]))[1]

    def gear(self) -> None:
        """Every imported weapon and armour piece at 3.3.5 size; a reward needs the level of the quest that gives it."""
        from gear import Gear
        from transform import DBC
        names, by_name, maker = retail_items(), {}, Gear(self.live.db, DBC)
        for i, r in names.items():
            by_name.setdefault(r["Display_lang"], i)
        level = {}
        for q in self.rows["quest_template"].values():
            for c in [f"RewardItem{i}" for i in range(1, 5)] + [f"RewardChoiceItemID{i}" for i in range(1, 7)]:
                if q[c]:
                    level[q[c]] = min(level.get(q[c], 80), max(q["MinLevel"], 1))
        for r in self.rows["item_template"].values():
            if r["class"] not in (2, 4) or not r["InventoryType"] or r["Quality"] < 2 or r["name"].startswith("Monster - "):
                continue
            d = self.donor("item", r["entry"])
            r["_donor"] = d if names.get(d, {}).get("Display_lang") == r["name"] else by_name.get(r["name"], 0)
            if not maker.fit(r, level.get(r["entry"]) or min(r["RequiredLevel"], 80) or 80):
                self.out.issue(r["_region"], "item", r["entry"], "3.3.5 has no gear of this kind to size it by", r["name"])

    def turns(self) -> None:
        """A rare creature has several places but stands at one of them; seasonal things stand in their season."""
        from transform import defaults
        names = {r[0]: r[1] for r in self.live.db.execute("SELECT entry,name FROM gameobject_template")} | {r["entry"]: r["name"] for r in self.rows["gameobject_template"].values()}
        for kind, column, season in (("gameobject", "id", lambda i: next((e for end, e in SEASONS.items() if end in names.get(i, "")), 0)), ("creature", "id", lambda i: VISITORS.get(i, 0))):
            bound = {r["guid"] for r in self.rows[f"game_event_{kind}"].values()}
            for r in self.rows[kind].values():
                if r["guid"] not in bound and (event := season(r[column])):
                    self.out.add(f"game_event_{kind}", dict(eventEntry=event, guid=r["guid"], _region=r["_region"]))
        several = {r[f"RequiredNpcOrGo{i}"] for r in self.rows["quest_template"].values() for i in range(1, 5) if r[f"RequiredNpcOrGoCount{i}"] > 1}
        rare = {r["entry"]: r["name"] for r in self.rows["creature_template"].values()
                if (r["rank"] in (2, 4) or r["name"].startswith("Elusive")) and not several & {r["entry"], r["KillCredit1"], r["KillCredit2"]}}
        places = defaultdict(list)
        for r in self.rows["creature"].values():
            if r["id"] in rare:
                places[r["id"], r["map"]].append(r)
        pool = POOL
        for (entry, _map), rows in sorted(places.items()):
            if len(rows) > 1:
                self.out.add("pool_template", defaults("pool_template") | dict(entry=pool, max_limit=1 + len(rows) // 20, description=rare[entry], _region=rows[0]["_region"]))
                for r in rows:
                    self.out.add("pool_creature", defaults("pool_creature") | dict(guid=r["guid"], pool_entry=pool, description=rare[entry], _region=r["_region"]))
                pool += 1

    def loot(self) -> None:
        seen = {(e, i): c for e, i, c in sqlite3.connect(WORK / "dumps" / "draconic.sqlite").execute(
            "SELECT Entry,Item,Chance FROM creature_loot_template WHERE QuestRequired=0 AND IFNULL(Reference,0)=0 AND Chance>0")}
        drops = list(self.rows["creature_loot_template"].values())
        rates = sampled_chances(drops, seen)
        for r in drops:
            if not (r["QuestRequired"] or r["GroupId"] or r["Reference"]):
                r["Chance"] = rates.get((r["Entry"], r["Item"]), r["Chance"])
        for table in ("creature_loot_template", "skinning_loot_template", "gameobject_loot_template", "reference_loot_template"):
            groups = defaultdict(list)
            for r in self.rows[table].values():
                if r["GroupId"]:
                    groups[r["Entry"], r["GroupId"]].append(r)
            for rows in groups.values():
                total = sum(r["Chance"] for r in rows)
                if total > 100:
                    for r in rows:
                        r["Chance"] = int(r["Chance"] * 100 / total * 1e4) / 1e4
        for column, table in (("lootid", "creature_loot_template"), ("skinloot", "skinning_loot_template")):
            filled = {r["Entry"] for r in self.rows[table].values()}
            for r in self.rows["creature_template"].values():
                r[column] = r[column] if r[column] in filled else 0

    def scripts(self) -> None:
        rows, have, spells = self.rows, self.have("creature"), self.live.ids("Spell")
        texts = {(r["CreatureID"], r["GroupID"]) for r in rows["creature_text"].values()}
        owner = {-r["guid"]: r["id"] for r in rows["creature"].values()}
        lists = {r["entryorguid"] for r in rows["smart_scripts"].values() if r["source_type"] == 9}
        reason = {}
        for key, r in rows["smart_scripts"].items():
            a, e, t = r["action_type"], r["event_type"], r["target_type"]
            who = owner.get(r["entryorguid"], r["entryorguid"])
            for kind, known in (("action", ACTION_PARAMS.get(a)), ("event", EVENT_PARAMS.get(e))):
                for i in range((known if known is not None else 6) + 1, 7):
                    r[f"{kind}_param{i}"] = 0
            if t in (0, 1, 2, 7, 16, 21, 23):
                for i in range(1, 5):
                    r[f"target_param{i}"] = r[f"target_param{i}"] if t == 21 and i < 3 else 0
            if a == 92 and r["action_param1"] > 1:
                r["action_param1"] = 1
            if e == 10 and r["event_param1"] > 2:  # distance in the place of "who"
                r["event_param1"], r["event_param2"] = 2, r["event_param2"] or r["event_param1"]
            if e == 64 and r["source_type"] == 0:
                self.talkers.add(who)
            if e == 73:  # mounting the thing needs a vehicle; talking to it can still give the credit
                r["event_type"] = e = 64
                for i in range(1, 7):
                    r[f"event_param{i}"] = 1 if i == 1 else 0
                self.talkers.add(who)
            if a == 29 and r["action_param1"] > r["action_param2"]:
                r["action_param2"] = r["action_param1"]
            if a == 0:
                reason[key] = None  # its own issue is already recorded
            elif a in UNSUPPORTED:
                reason[key] = "an effect only a newer client has"
            elif a in (12, 33, 36) and r["action_param1"] not in have:
                reason[key] = "names a creature no donor knows"
            elif e in (8, 31) and r["event_param1"] and r["event_param1"] not in spells:
                reason[key] = "waits for a spell Esteria's client does not have"
            elif a == 80 and r["action_param1"] not in lists:
                reason[key] = "its step list is missing"
            elif a == 1 and r["source_type"] == 0 and t in (0, 1) and (who, r["action_param1"]) not in texts:
                reason[key] = "its line of speech is missing"
            elif a in (52, 62):
                reason[key] = "a flight or teleport to a place Esteria has elsewhere"
            elif r["source_type"] == 0 and e in NO_INVOKER and t in (7, 16):
                r["target_type"] = 1 if a == 1 else 21  # nobody caused the event: itself, or the closest player
                r["target_param1"] = 0 if a == 1 else 30
            elif a in (85, 134) and e in NO_INVOKER | {54, 61}:
                reason[key] = "casts as a player nobody named"
        link = {(k[0], k[1], k[2]): r["link"] for k, r in rows["smart_scripts"].items()}
        for r in rows["smart_scripts"].values():
            seen = set()
            while r["link"] and r["link"] not in seen and next((reason.get(k, 0) for k in reason if k[:3] == (r["entryorguid"], r["source_type"], r["link"])), 0) != 0:
                seen.add(r["link"])
                r["link"] = link.get((r["entryorguid"], r["source_type"], r["link"]), 0)
        for key, why in reason.items():
            r = rows["smart_scripts"].pop(key)
            if why:
                self.out.issue(r["_region"], "script", r["entryorguid"], why, r["comment"])

    def quests(self) -> None:
        rows, spells, lids = self.rows, self.live.ids("Spell"), self.live.ids
        addon = {r["ID"]: r for r in rows["quest_template_addon"].values()}
        quests = self.have("quest")
        from transform import dbc_ids
        sorts = dbc_ids("QuestSort")
        for r in rows["quest_template"].values():
            a = addon[r["ID"]]
            if r["QuestSortID"] < 0 and (-r["QuestSortID"] not in sorts or (-r["QuestSortID"] in PROFESSION_SORTS and not a["RequiredSkillID"])):
                r["QuestSortID"] = 0
            for column in ("RewardSpell", "RewardDisplaySpell"):
                if r[column] and r[column] not in spells:
                    self.out.issue(r["_region"], "quest", r["ID"], "rewards a spell Esteria's client does not have", r[column])
                    r[column] = 0
            if a["SourceSpellID"] and a["SourceSpellID"] not in spells:
                self.out.issue(r["_region"], "quest", r["ID"], "starts with a spell Esteria's client does not have", a["SourceSpellID"])
                a["SourceSpellID"] = 0
            a["ProvidedItemCount"] = max(1, a["ProvidedItemCount"]) if r["StartItem"] else 0
            a["AllowableClasses"] = r["AllowableRaces"] = 0  # no classes, no factions
            r["QuestLevel"], r["MinLevel"] = -1, LOWEST  # the player's own level, see SCALING.md
            if r["RewardMoney"] > 0:
                r["RewardMoneyDifficulty"] = 1 + min(range(8), key=lambda i: abs(MONEY[i] - r["RewardMoney"]))
            if r["Flags"] & (0x1000 | 0x8000):
                a["SpecialFlags"] |= 1
            for i in range(1, 7):
                if not r[f"RequiredItemId{i}"]:
                    r[f"RequiredItemCount{i}"] = 0
            for i in range(1, 6):
                if r[f"RewardFactionID{i}"] not in lids("Faction"):
                    r[f"RewardFactionID{i}"] = r[f"RewardFactionValue{i}"] = r[f"RewardFactionOverride{i}"] = 0
            if r["RewardTitle"] and r["RewardTitle"] not in lids("CharTitles"):
                r["RewardTitle"] = 0
            r["RewardNextQuest"] = r["RewardNextQuest"] if r["RewardNextQuest"] in quests else 0
        givers = {k: {r["entry"]: r for r in rows[f"{k}_template"].values()} for k in ("creature", "gameobject")}
        for table in ("creature_queststarter", "creature_questender", "gameobject_queststarter", "gameobject_questender"):
            kind = table.split("_")[0]
            self.drop(table, lambda r: r["quest"] not in quests or r["id"] not in givers[kind], "quest",
                      "given or ended by one of Live's own creatures or objects, which stays as it is", "quest", "id")
            if kind == "gameobject":
                for key, r in list(rows[table].items()):
                    if givers[kind][r["id"]]["type"] not in (2, 3, 10):
                        givers[kind][r["id"]]["type"] = 2
                    elif givers[kind][r["id"]]["type"] != 2:
                        self.out.issue(r["_region"], "quest", r["quest"], "given or ended by an object that is no quest giver", r["id"])
                        del rows[table][key]
            for r in rows[table].values() if kind == "creature" else ():
                givers[kind][r["id"]]["npcflag"] |= QUESTGIVER

    def rules(self) -> None:
        rows, spells = self.rows, self.live.ids("Spell")
        quests, options = self.have("quest"), {(r["MenuID"], r["OptionID"]) for r in rows["gossip_menu_option"].values()}
        menus = {r["MenuID"] for r in rows["gossip_menu"].values()}
        scripts = {(r["id"] + 1, r["entryorguid"], r["source_type"]) for r in rows["smart_scripts"].values()}
        for r in rows["gossip_menu_option"].values():
            r["OptionIcon"] = r["OptionIcon"] if r["OptionIcon"] < 21 else 0
        texts = self.live.ids("npc_text") | {r["ID"] for r in rows["npc_text"].values()}
        self.drop("gossip_menu", lambda r: r["TextID"] not in texts)

        def dead(r) -> bool:
            s, c, v = r["SourceTypeOrReferenceId"], r["ConditionTypeOrReference"], r["ConditionValue1"]
            return (c in (8, 9, 14, 28, 43, 47, 48, 101) and v not in quests) or (c == 1 and v not in spells) or \
                (s == 15 and (r["SourceGroup"], r["SourceEntry"]) not in options) or (s == 14 and r["SourceGroup"] not in menus) or \
                (s == 22 and (r["SourceGroup"], r["SourceEntry"], r["SourceId"]) not in scripts)
        self.drop("conditions", dead)

    def run(self) -> None:
        for step in (self.items, self.pages, self.credits, self.scripts, self.creatures, self.objects, self.gear, self.item_rules, self.turns, self.loot, self.quests, self.rules):
            step()
