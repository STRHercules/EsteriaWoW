"""What the packs lack and the other donors have: missing quests, and the people, objects, loot and texts quests need.

  python fill.py      # after the adapters, before transform.py; writes <work>/fill/<region>.sqlite in the packs' shape

Retail's own objective list (TrinityCore TDB 1210; ForeverCore for Zephras Isle) decides what a quest asks. A quest is
added when somebody in the region gives it and ends it and Esteria can express every objective; the others are listed in
fill_issue. Only what quests need is taken, and only for entries the pack does not already place.
An objective whose credit no donor scripts becomes a visit to Retail's own marker for it, as the packs do; it is
reported as simplified.
"""
import csv
import re
import sqlite3
from collections import Counter, defaultdict
from functools import lru_cache

from quests import friendly_factions
from repair import retail_items
from snapshot import WORK, region_file
from transform import REGIONS, SCHEMA, defaults

KILL, ITEM, OBJECT, TALK, MONEY, AREA, AREA_ENTER = 0, 1, 2, 3, 8, 10, 19
NAMES = {4: "currency", 5: "learning a spell", 6: "reputation", 7: "reputation", 9: "player kills", 11: "a pet battle", 12: "a pet battle",
         13: "a pet battle", 14: "a scenario or hidden criteria", 15: "a progress bar", 16: "a pet battle", 17: "currency", 20: "leaving an area",
         21: "currency", 22: "a criteria"}
OPTIONAL = 0x4
ORDER = ("tdb_1210", "tdb_1127", "legion", "ashamane", "dynasty", "skyfire", "bfa", "draconic")
CROWD = ("draconic", "bfa")  # donors whose whole population is added where the pack lacks a kind
HELPER = re.compile(r"bunny|trigger|dnt|invisible|stalker|dummy|credit|\btest\b|controller|marker|spawner|generic|\[|focus", re.I)
SCENERY = {2, 3, 5, 7, 8, 9, 19, 25, 50}  # kinds of object that mean something without a script
MINING, HERBS = 1800, 1789  # locks of 3.3.5 for the ore and herb nodes of these continents
MAPS = {"The Wandering Isle": 860, "Siren Isle": 2127}  # where the donors have what Retail moved
REWARDS = [f"{c}{i}" for c, n in (("RewardItem", 4), ("RewardAmount", 4), ("RewardChoiceItemID", 6), ("RewardChoiceItemQuantity", 6)) for i in range(1, n + 1)]
MOST = 50  # a marker hands out no more than this
GUID, GUIDS, AREA_ID, AREAS = 14_900_000, 40_000, 340_000, 800  # first number and room per region
SHARED_FLAGS = 0x8 | 0x1000 | 0x8000  # sharable, daily, weekly


def within(p: tuple, area: list[tuple], reach: float = 25) -> bool:
    """Is p in the area, or close to it? A single point counts as a circle of 60 yards."""
    x, y = p
    if not area:
        return False
    if len(area) < 3 or any((x - a) ** 2 + (y - b) ** 2 < reach ** 2 for a, b in area):
        return any((x - a) ** 2 + (y - b) ** 2 < 60 ** 2 for a, b in area)
    odd = False
    for (ax, ay), (bx, by) in zip(area, area[1:] + area[:1]):
        if (ay > y) != (by > y) and x < (bx - ax) * (y - ay) / (by - ay) + ax:
            odd = not odd
    return odd


def stems(text: str) -> set[str]:
    return {re.sub(r"(ies|es|s|y)$", "", w) for w in re.findall(r"[a-z]{4,}", re.sub(r"'s?\b", "", text.lower()))} - COMMON


COMMON = {"collect", "from", "with", "gather", "kill", "slay", "take", "that", "them", "their", "find", "near", "around", "retriev", "obtain", "quest", "return", "speak"}


@lru_cache(maxsize=None)
def packages() -> dict[int, list[tuple[int, int]]]:
    """Reward package -> its items and their number, different kinds first: a quest of this client offers six at most."""
    out, items = defaultdict(list), retail_items()
    with (WORK / "db2" / "QuestPackageItem.csv").open(encoding="utf-8") as handle:  # packages.py
        for _id, package, item, amount, _who in list(csv.reader(handle))[1:]:
            if int(item) in items:
                out[int(package)].append((int(item), int(amount)))
    for rows in out.values():
        seen: Counter = Counter()
        order = {}
        for item, _n in sorted(rows):
            k = items[item]["_kind"]
            kind = (k["ClassID"], k["SubclassID"], items[item]["InventoryType"])
            order[item] = (seen[kind], item)
            seen[kind] += 1
        rows.sort(key=lambda r: order[r[0]])
    return dict(out)


class Donor:
    """One dump, asked by its own column names."""

    def __init__(self, name: str):
        self.db = sqlite3.connect(WORK / "dumps" / f"{name}.sqlite")
        self.db.row_factory = sqlite3.Row
        self.name = name
        self.columns = {t: {c[1].lower(): c[1] for c in self.db.execute(f"PRAGMA table_info(`{t}`)")}
                        for t, in self.db.execute("SELECT name FROM sqlite_master WHERE type='table'").fetchall()}

    def rows(self, table: str, where: str = "", args=()) -> list[dict]:
        if table not in self.columns:
            return []
        return [{k.lower(): r[k] for k in r.keys()} for r in self.db.execute(f"SELECT * FROM `{table}` {where}", args)]

    def unphased(self, r: dict) -> bool:
        return str(r.get("phaseid", 0) or 0) in ("0", "169") and not r.get("phasegroup") and r.get("phasemask", 1) in (1, 0xFFFFFFFF, None)


class Fill:
    def __init__(self, index: int, spec: dict, donors: dict[str, Donor], live: set[int], triggers: dict[int, dict]):
        self.name, self.map, self.shift = spec["name"], spec["whe_map"], spec.get("shift", [0, 0, 0])
        self.donor_map = MAPS.get(self.name, spec["retail_map"])
        self.open_world = "38" if spec.get("no_pack") else "0"  # an expedition island only exists at that difficulty
        self.retail = donors["forever" if self.name == "Zephras Isle" else "tdb_1210"]
        self.donors = [donors["forever"]] if self.name == "Zephras Isle" else [donors[n] for n in ORDER]
        self.guid, self.last_guid = GUID + index * GUIDS, GUID + (index + 1) * GUIDS
        self.area, self.last_area = AREA_ID + index * AREAS, AREA_ID + (index + 1) * AREAS
        self.live_quests, self.triggers = live, triggers
        self.pack = sqlite3.connect(region_file("packs", self.name))
        self.pack.row_factory = sqlite3.Row
        self.out: dict[str, list[dict]] = defaultdict(list)
        self.issues: list[tuple] = []
        ask = lambda sql: {r[0] for r in self.pack.execute(sql)}  # noqa: E731
        tables = ask("SELECT name FROM sqlite_master WHERE type='table'")
        self.has = tables.__contains__
        self.placed = {k: ask(f"SELECT DISTINCT id FROM {k} WHERE map={self.map} AND phaseMask IN (1,4294967295)") if k in tables else set() for k in ("creature", "gameobject")}
        self.known = {k: ask(f"SELECT entry FROM {k}_template") if f"{k}_template" in tables else set() for k in ("creature", "gameobject")}
        self.quests = {r["ID"]: dict(r) for r in self.pack.execute("SELECT * FROM quest_template")}
        self.lootid = {r["entry"]: r["lootid"] for r in self.pack.execute("SELECT entry,lootid FROM creature_template")}
        self.relations = {(k, e): {(r["id"], r["quest"]) for r in self.pack.execute(f"SELECT id,quest FROM {k}_quest{e}")} if f"{k}_quest{e}" in tables else set()
                          for k in ("creature", "gameobject") for e in ("starter", "ender")}
        self.credited = {r["action_param1"] for r in self.pack.execute("SELECT * FROM smart_scripts WHERE action_type=33")
                         if self.acts(r["source_type"], r["entryorguid"])} if "smart_scripts" in tables else set()
        self.kill_credit = {c for r in self.pack.execute("SELECT entry,KillCredit1,KillCredit2 FROM creature_template") if r[0] in self.placed["creature"] for c in r[1:]}
        self.spawns = {k: self.donor_spawns(k) for k in ("creature", "gameobject")}
        self.dropped = self.pack_items(tables)
        self.level = self.levels()
        friends = friendly_factions(sqlite3.connect(WORK / "live.sqlite"))
        self.beasts = {r["entry"]: dict(r) for r in self.pack.execute("SELECT entry,name,faction,npcflag,type,unit_flags,lootid FROM creature_template")
                       if r["faction"] not in friends and not r["npcflag"] and r["type"] not in (8, 11, 12) and not r["unit_flags"] & 0x2000082}
        self.stand = [tuple(r) for r in self.pack.execute(f"SELECT id,position_x,position_y FROM creature WHERE map={self.map} AND phaseMask IN (1,4294967295)") if r[0] in self.beasts]
        self.stock: Counter = Counter()
        self.item_names = {i: r["Display_lang"] for i, r in retail_items().items()}
        self.given = defaultdict(list)  # item -> the donor's scripts that hand it out at a map marker
        if "smart_scripts" in tables:
            for r in self.pack.execute("SELECT entryorguid,source_type,id,action_param1 FROM smart_scripts WHERE action_type=56 AND comment LIKE 'Stand-in%'"):
                self.given[r["action_param1"]].append(dict(entryorguid=r["entryorguid"], source_type=r["source_type"], id=r["id"]))
        self.took: Counter = Counter()

    def donor_spawns(self, kind: str) -> dict[int, tuple]:
        """entry -> (donor, its spawns here): unphased ones of the first donor that has any, else the phased ones."""
        out: dict[int, tuple] = {}
        for need_plain in (True, False):
            for d in self.donors:
                found = defaultdict(list)
                for r in d.rows(kind, "WHERE map=? ORDER BY guid", (self.donor_map,)):
                    if d.unphased(r) == need_plain:
                        found[r["id"]].append(r)
                for entry, rows in found.items():
                    out.setdefault(entry, (d, rows))
        return out

    def acts(self, kind: int, owner: int) -> bool:
        """Does the owner of a script stand in the world? Step lists belong to entry * 100 and more."""
        entry = owner // 100 if kind == 9 else owner
        return kind == 2 or owner < 0 or entry in self.placed["gameobject" if kind == 1 else "creature"] or (kind == 9 and entry in self.placed["gameobject"])

    def pack_items(self, tables: set[str]) -> set[int]:
        out = set()
        for t in ("creature_loot_template", "gameobject_loot_template", "reference_loot_template"):
            if t in tables:
                out |= {r[0] for r in self.pack.execute(f"SELECT Item FROM {t}")}
        if "npc_vendor" in tables:
            out |= {r[0] for r in self.pack.execute("SELECT item FROM npc_vendor")}
        if "smart_scripts" in tables:
            out |= {r[0] for r in self.pack.execute("SELECT action_param1 FROM smart_scripts WHERE action_type=56 AND comment NOT LIKE 'Stand-in%'")}
        return out

    def levels(self) -> dict[int, tuple]:
        """Quest zone -> (quest level, lowest level, money, experience index) the pack uses most there; 0 is the region."""
        seen = defaultdict(Counter)
        for q in self.quests.values():
            for zone in (q["QuestSortID"], 0):
                seen[zone][q["QuestLevel"], q["MinLevel"], q["RewardMoney"], q["RewardXPDifficulty"]] += 1
        return {0: (80, 10, 74000, 5)} | {z: max(c, key=lambda k: (c[k], k)) for z, c in seen.items()}

    # ---- the world ------------------------------------------------------------------------------------------------
    def here(self, kind: str, entry: int) -> bool:
        return entry in self.placed[kind] or entry in self.spawns[kind]

    def bring(self, kind: str, entry: int, single: bool) -> bool:
        """Places a donor's creature or object with its record. True if it now stands in the region."""
        if entry in self.placed[kind]:
            return True
        if entry not in self.spawns[kind]:
            return False
        donor, rows = self.spawns[kind][entry]
        if kind == "creature" and entry not in self.known[kind] and not self.creature(entry):
            return False
        if kind == "gameobject" and entry not in self.known[kind] and not self.object(entry):
            return False
        kept: list[tuple] = []
        for r in rows:
            at = (r["position_x"], r["position_y"], r["position_z"])
            if any(sum((a - b) ** 2 for a, b in zip(at, o)) < 9 for o in kept):
                continue
            kept.append(at)
            self.guid += 1
            assert self.guid < self.last_guid, self.name
            row = defaults(kind) | dict(guid=self.guid, id=entry, map=self.map, spawnMask=1, phaseMask=1, orientation=r["orientation"],
                                        spawntimesecs=min(max(int(r["spawntimesecs"] or 0), 30), 600), Comment=f"{donor.name} {r['guid']}")
            row |= {f"position_{c}": v - s for c, v, s in zip("xyz", at, self.donor_shift())}
            if kind == "creature":
                row |= dict(curhealth=1, equipment_id=1 if entry in self.armed else 0, MovementType=1 if r["movementtype"] == 1 else 0,
                            wander_distance=r.get("wander_distance") or r.get("spawndist") or 0)
            else:
                row |= {f"rotation{i}": r.get(f"rotation{i}") or 0 for i in range(4)} | dict(animprogress=100, state=1)
            self.out[kind].append(row)
            if kind == "creature" and r["movementtype"] == 2 and donor.name == CROWD[0]:
                self.walk(row, r["guid"], donor)
            if single:
                break
        self.placed[kind].add(entry)
        self.took[kind] += len(kept)
        return True

    def walk(self, row: dict, guid: int, donor: Donor) -> None:
        nodes = [n for a in donor.rows("creature_addon", "WHERE guid=? AND PathId>0", (guid,))
                 for n in donor.rows("waypoint_path_node", "WHERE PathId=? ORDER BY NodeId", (a["pathid"],))]
        if len(nodes) < 2:
            return
        path, row["MovementType"] = row["guid"] * 10, 2
        self.out["creature_addon"].append(defaults("creature_addon") | dict(guid=row["guid"], path_id=path))
        for n, r in enumerate(nodes, 1):
            self.out["waypoint_data"].append(defaults("waypoint_data") | dict(
                id=path, point=n, **{f"position_{c}": r[f"position{c}"] - s for c, s in zip("xyz", self.donor_shift())}, delay=r["delay"] or 0))

    # ---- everyone the pack does not know ----------------------------------------------------------------------------
    def populate(self, d: Donor) -> None:
        """The kinds of creature and object that stand here in a CROWD donor, unphased and outside events, and nowhere yet."""
        gold = {rank: sorted((r["mingold"], r["maxgold"]) for r in self.pack.execute(
            "SELECT mingold,maxgold FROM creature_template WHERE maxgold>0 AND `rank`=?", (rank,))) for rank in (0, 1)}
        gold = {rank: rows[len(rows) // 2] if len(rows) > 20 else (5000, 9000) if not rank else (20000, 30000) for rank, rows in gold.items()}
        gone = {k: {abs(r["guid"]) for r in d.rows(f"game_event_{k}")} | {r["spawnid"] for r in d.rows(
            "spawn_group", "JOIN spawn_group_template USING (groupId) WHERE SpawnType=? AND groupFlags & 4", (n,)) if "spawn_group_template" in d.columns} for n, k in enumerate(("creature", "gameobject"))}
        named = defaultdict(list)  # the same person under another number is the same person
        for name, x, y in self.pack.execute(f"SELECT t.name,c.position_x,c.position_y FROM creature c JOIN creature_template t ON t.entry=c.id WHERE c.map={self.map}"):
            named[name].append((x, y))
        for kind in ("creature", "gameobject"):
            crowd = defaultdict(list)
            for r in d.rows(kind, "WHERE map=? ORDER BY guid", (self.donor_map,)):
                if r["id"] not in self.placed[kind] and r["guid"] not in gone[kind] and d.unphased(r) and self.open_world in str(r["spawndifficulties"]).split(","):
                    crowd[r["id"]].append(r)
            for entry, rows in sorted(crowd.items()):
                t = next(iter(self.retail.rows(f"{kind}_template", "WHERE entry=?", (entry,))), None)
                if not t or HELPER.search(t["name"] or "[") or (int(t["unit_flags"] or 0) & 0x2000000 or t["type"] == 11 if kind == "creature" else t["type"] not in SCENERY):
                    continue
                if kind == "creature":
                    dx, dy, _dz = self.donor_shift()
                    rows = [r for r in rows if all((r["position_x"] - dx - x) ** 2 + (r["position_y"] - dy - y) ** 2 > 1600 for x, y in named.get(t["name"], ()))]
                elif t["type"] in (3, 50) and entry not in self.known[kind]:
                    if not self.chest_loot(d, t):
                        continue  # nothing in it: a chest nobody can use
                new = entry not in self.known[kind]
                self.spawns[kind][entry] = (d, rows)
                if rows and self.bring(kind, entry, False):
                    self.took[f"crowd {kind}"] += len(rows)
                    if kind == "creature":
                        named[t["name"]] += [(r["position_x"] - dx, r["position_y"] - dy) for r in rows]
                    if new and kind == "creature":
                        self.belongings(d, entry, gold)

    def plain_loot(self, d: Donor, table: str, entry: int) -> list[dict]:
        plain = "itemtype=0" if "itemtype" in d.columns[table] else "reference=0"
        return [r for r in d.rows(table, f"WHERE entry=? AND {plain} AND questrequired=0 AND chance>=1", (entry,)) if r["item"] in self.item_names]

    def chest_loot(self, d: Donor, t: dict) -> bool:
        rows = self.plain_loot(d, "gameobject_loot_template", t["data1"] or t["entry"])
        for r in rows:
            self.out["gameobject_loot_template"].append(defaults("gameobject_loot_template") | dict(
                Entry=t["data1"] or t["entry"], Item=r["item"], Chance=r["chance"], GroupId=r["groupid"], LootMode=1, MinCount=r["mincount"], MaxCount=r["maxcount"], Comment="crowd"))
        return bool(rows)

    def belongings(self, d: Donor, entry: int, gold: dict) -> None:
        """What a creature new to the pack drops, carries and sells."""
        row = next(r for r in reversed(self.out["creature_template"]) if r["entry"] == entry)
        if not row["npcflag"] and row["type"] not in (1, 8, 12):
            row["mingold"], row["maxgold"] = gold[1 if row["rank"] else 0]
        table, order = ("creature_template_difficulty", " ORDER BY DifficultyID") if "creature_template_difficulty" in d.columns else ("creature_template", "")
        for h in d.rows(table, f"WHERE Entry=? AND LootID>0{order}", (entry,))[:1]:
            for r in self.plain_loot(d, "creature_loot_template", h["lootid"]):
                row["lootid"] = self.lootid[entry] = entry
                self.out["creature_loot_template"].append(defaults("creature_loot_template") | dict(
                    Entry=entry, Item=r["item"], Chance=r["chance"], GroupId=r["groupid"], LootMode=1, MinCount=r["mincount"], MaxCount=r["maxcount"], Comment="crowd"))
        if row["npcflag"] & 0x80:  # goods for gold; Retail's currencies do not exist here
            for n, r in enumerate(d.rows("npc_vendor", "WHERE entry=? AND type=1 AND ExtendedCost=0 ORDER BY slot", (entry,))[:140]):
                if r["item"] in self.item_names:
                    self.out["npc_vendor"].append(defaults("npc_vendor") | dict(entry=entry, slot=n, item=r["item"], maxcount=r["maxcount"], incrtime=r["incrtime"]))

    def donor_shift(self) -> tuple:
        return tuple(self.shift) if self.name == "Siren Isle" else (0, 0, 0)

    armed: set[int] = set()

    def creature(self, entry: int) -> bool:
        r = next(iter(self.retail.rows("creature_template", "WHERE entry=?", (entry,))), None)
        if not r:
            return False
        hard = next(iter(self.retail.rows("creature_template_difficulty", "WHERE Entry=? ORDER BY DifficultyID", (entry,))), {})
        level = min(80, max(1, self.level[0][0]))
        self.out["creature_template"].append(defaults("creature_template") | dict(
            entry=entry, name=r["name"], subname=r["subname"] or "", KillCredit1=r["killcredit1"], KillCredit2=r["killcredit2"], minlevel=level, maxlevel=level,
            faction=r["faction"], npcflag=int(r["npcflag"] or 0) & 0x3FFFFFF, speed_walk=r["speed_walk"] or 1, speed_run=r["speed_run"] or 1.14286,
            rank={0: 0, 1: 1, 2: 2, 3: 3, 4: 4}.get(r["classification"], 0), BaseAttackTime=r["baseattacktime"] or 2000, RangeAttackTime=2000,
            unit_class=r["unit_class"] or 1, unit_flags=int(r["unit_flags"] or 0) & 0x7FFFFFFF, family=r["family"] if 0 < (r["family"] or 0) < 47 else 0, type=r["type"] or 10,
            HealthModifier=min(hard.get("healthmodifier") or 1, 20), ManaModifier=1, ArmorModifier=1, DamageModifier=min(hard.get("damagemodifier") or 1, 5),
            ExperienceModifier=1, RegenHealth=1, MovementType=0))
        self.out["creature_template_model"].append(defaults("creature_template_model") | dict(CreatureID=entry, Idx=0, CreatureDisplayID=11686, DisplayScale=1, Probability=1))
        for a in self.retail.rows("creature_equip_template", "WHERE CreatureID=? AND ID=1", (entry,)):
            self.out["creature_equip_template"].append(defaults("creature_equip_template") | dict(CreatureID=entry, ID=1, **{f"ItemID{i}": a[f"itemid{i}"] for i in (1, 2, 3)}))
            self.armed = self.armed | {entry}
        self.known["creature"].add(entry)
        self.lootid[entry] = 0
        return True

    def object(self, entry: int) -> bool:
        r = next(iter(self.retail.rows("gameobject_template", "WHERE entry=?", (entry,))), None)
        if not r or r["type"] in (11, 15, 43, 45, 48):
            return False
        self.out["gameobject_template"].append(defaults("gameobject_template") | dict(
            entry=entry, type=3 if r["type"] == 50 else r["type"] if r["type"] < 36 else 5, displayId=r["displayid"], name=r["name"], IconName=r["iconname"] or "", castBarCaption=r["castbarcaption"] or "",
            size=r["size"] or 1, **{f"Data{i}": r[f"data{i}"] if r["type"] < 36 and abs(r[f"data{i}"] or 0) < 2**31 else 0 for i in range(24)}))
        if r["type"] == 50:  # Retail's own kind for nodes: a chest with the lock of its profession
            loot = r["data1"] or entry
            kinds = [retail_items()[x["Item"]]["_kind"] for x in self.out["gameobject_loot_template"] if x["Entry"] == loot and x["Item"] in self.item_names]
            herb = any(k["ClassID"] == "7" and k["SubclassID"] == "9" for k in kinds)
            self.out["gameobject_template"][-1] |= dict(Data0=HERBS if herb else MINING, Data1=loot, Data3=1)
        self.known["gameobject"].add(entry)
        return True

    # ---- objectives -----------------------------------------------------------------------------------------------
    def visit(self, quest: int, objective: dict, credit: int | None, amount: int = 1, item: int = 0) -> bool:
        """An invisible place at Retail's marker that gives the credit, the items or the exploration to who comes near."""
        at = None
        if amount > MOST:
            return False
        if objective["type"] == AREA and (t := self.triggers.get(objective["objectid"])) and t["map"] == self.donor_map:
            at = (t["x"], t["y"], t["z"], max(t["radius"], t["box"] / 2, 15))
        if not at:
            for blob in self.retail.rows("quest_poi", "WHERE QuestID=? AND QuestObjectiveID=? AND MapID=?", (quest, objective["id"], self.donor_map)):
                p = self.retail.rows("quest_poi_points", "WHERE QuestID=? AND Idx1=?", (quest, blob["idx1"]))
                if p:
                    x, y, z = (sum(r[c] or 0 for r in p) / len(p) for c in "xyz")
                    at = (x, y, z, 25)
                    break
        if not at:
            return False
        self.area += 1
        assert self.area < self.last_area, self.name
        dx, dy, dz = self.donor_shift()
        self.out["dbc_areatrigger"].append(dict(id=self.area, map_id=self.map, x=at[0] - dx, y=at[1] - dy, z=at[2] - dz, radius=0,
                                                box_length=2 * at[3], box_width=2 * at[3], box_height=120, box_yaw=0))
        what = dict(action_type=33, action_param1=credit) if credit else dict(action_type=56, action_param1=item, action_param2=amount) if item else dict(action_type=15, action_param1=quest)
        times = amount if credit else 1
        for n in range(times):
            self.out["smart_scripts"].append(defaults("smart_scripts") | dict(
                entryorguid=self.area, source_type=2, id=n, link=n + 1 if n + 1 < times else 0, event_type=61 if n else 46, event_chance=100, target_type=7, **what,
                comment=f"Stand-in at Retail's map marker: quest {quest}" + (f", credit {credit}" if credit else f", item {item}" if item else "")))
        if item:  # only for who has the quest and not yet the items
            for kind, value, count, no in ((9, quest, 0, 0), (2, item, amount, 1)):
                self.out["conditions"].append(defaults("conditions") | dict(
                    SourceTypeOrReferenceId=22, SourceGroup=1, SourceEntry=self.area, SourceId=2, ConditionTypeOrReference=kind, ConditionValue1=value, ConditionValue2=count,
                    NegativeCondition=no, Comment="world_population: marker of a quest"))
        if credit:
            self.credited.add(credit)
        self.took["visits"] += 1
        return True

    def drops(self, item: int, quest: int) -> bool:
        """Finds who carries a quest item: the pack, else a donor's loot on something that stands here."""
        if item in self.dropped:
            if self.thin(item, quest):
                for c in self.hunted(item, quest):
                    self.took["more carriers"] += self.carry(c, item, 60.0, {})
            return True
        found = False
        for d in self.donors:
            for r in d.rows("gameobject_loot_template", "WHERE item=?", (item,)):
                for g in d.rows("gameobject_template", "WHERE type=3 AND (Data1=? OR (Data1=0 AND entry=?))", (r["entry"], r["entry"])):
                    if self.here("gameobject", g["entry"]) and self.bring("gameobject", g["entry"], False):
                        found |= self.chest(g["entry"], item)
            if found:
                break
            for r in d.rows("creature_loot_template", "WHERE item=?", (item,)):
                if "lootid" in d.columns.get("creature_template_difficulty", {}):
                    who = [c["entry"] for c in d.rows("creature_template_difficulty", "WHERE LootID=?", (r["entry"],))]
                elif "lootid" in d.columns["creature_template"]:
                    who = [c["entry"] for c in d.rows("creature_template", "WHERE lootid=?", (r["entry"],))]
                else:
                    who = [r["entry"]]
                chance = abs(r.get("chance", r.get("chanceorquestchance")) or 0) or 100
                for c in who:
                    if self.here("creature", c) and self.bring("creature", c, False):
                        found |= self.carry(c, item, max(chance, 25.0), r)
            if found:
                break
        if not found:
            for c in self.hunted(item, quest):
                found |= self.carry(c, item, 60.0, {})
            self.took["drops by area"] += found
        if found:
            self.dropped.add(item)
        return found

    def thin(self, item: int, quest: int) -> bool:
        """Do fewer than half as many stand here as the quest wants of the item? One creature for ten ears means an hour of waiting."""
        row = self.quests.get(quest)
        want = next((row[f"RequiredItemCount{i}"] for i in range(1, 7) if row[f"RequiredItemId{i}"] == item), 0) if row else 0
        if want < 2:
            return False
        if not self.stock:
            count = {t: dict(self.pack.execute(f"SELECT id,COUNT(*) FROM {t} WHERE map={self.map} GROUP BY id").fetchall()) if self.has(t) else {} for t in ("creature", "gameobject")}
            for i, n in () if not self.has("creature_loot_template") else self.pack.execute("SELECT l.Item,t.entry FROM creature_loot_template l JOIN creature_template t ON t.lootid=l.Entry WHERE l.Reference=0"):
                self.stock[i] += count["creature"].get(n, 0)
            for i, n in () if not self.has("gameobject_loot_template") else self.pack.execute("SELECT l.Item,t.entry FROM gameobject_loot_template l JOIN gameobject_template t ON t.Data1=l.Entry AND t.type=3 WHERE l.Reference=0"):
                self.stock[i] += count["gameobject"].get(n, 0)
        return 0 < self.stock[item] < want / 2 and want <= 50  # more than 50 is Retail's own long-term collecting

    def hunted(self, item: int, quest: int) -> list[int]:
        """Who could carry an item no donor places: the creature it is named after, else the enemies inside Retail's own
        map area for the objective, those the quest names first."""
        names = self.item_names
        name, need = names.get(item, ""), self.retail.rows("quest_objectives", "WHERE QuestID=? AND Type=1 AND ObjectID=?", (quest, item))
        text = self.retail.db.execute("SELECT LogDescription FROM quest_template WHERE ID=?", (quest,)).fetchone()
        for owner in {name.rsplit("'s ", 1)[0], name.rsplit("' ", 1)[0]} - {name}:
            if found := [e for e, c in self.beasts.items() if c["name"] == owner]:
                return found
        areas = []
        for o in need:
            for blob in self.retail.rows("quest_poi", "WHERE QuestID=? AND QuestObjectiveID=? AND MapID=?", (quest, o["id"], self.donor_map)):
                areas.append([(p["x"], p["y"]) for p in self.retail.rows("quest_poi_points", "WHERE QuestID=? AND Idx1=? ORDER BY Idx2", (quest, blob["idx1"]))])
        dx, dy, _dz = self.donor_shift()
        inside = Counter(e for e, x, y in self.stand if any(within((x + dx, y + dy), a) for a in areas))
        words = stems(f"{name} {text[0] if text else ''} {' '.join(o['description'] or '' for o in need)}")
        fits = {e: len(stems(self.beasts[e]["name"]) & words) for e in inside}
        best = max(fits.values(), default=0)
        return sorted((e for e in inside if fits[e] == best), key=lambda e: (-inside[e], e))[:6 if best else 3]

    def chest(self, entry: int, item: int) -> bool:
        row = next((r for r in self.out["gameobject_template"] if r["entry"] == entry), None)
        loot = (row or dict(self.pack.execute("SELECT * FROM gameobject_template WHERE entry=?", (entry,)).fetchone()))["Data1"]
        if row and not loot:
            loot = row["Data1"] = entry
        if not loot:
            return False
        self.out["gameobject_loot_template"].append(defaults("gameobject_loot_template") | dict(
            Entry=loot, Item=item, Chance=100, QuestRequired=1, LootMode=1, MinCount=1, MaxCount=1, Comment="fill"))
        self.out["gameobject_questitem"].append(dict(GameObjectEntry=entry, ItemId=item))
        return True

    def carry(self, entry: int, item: int, chance: float, r: dict) -> bool:
        loot = self.lootid.get(entry)
        if loot is None:
            return False
        if not loot:
            loot = self.lootid[entry] = entry
            row = next((c for c in self.out["creature_template"] if c["entry"] == entry), None)
            if row:
                row["lootid"] = entry
            else:
                self.out["_patch"].append(dict(tab="creature_template", entry=entry, col="lootid", value=entry))
        self.out["creature_loot_template"].append(defaults("creature_loot_template") | dict(
            Entry=loot, Item=item, Chance=min(chance, 100), QuestRequired=1, LootMode=1, MinCount=1, MaxCount=1, Comment="fill"))
        return True

    def objectives(self, quest: int) -> tuple[dict, list[str]] | None:
        """The 3.3.5 columns for Retail's objectives, or None with the reason recorded."""
        columns, people, items, notes = {}, [], [], []
        todo = [o for o in self.retail.rows("quest_objectives", "WHERE QuestID=? ORDER BY `Order`,StorageIndex,ID", (quest,)) if not (o["flags"] or 0) & OPTIONAL]
        bad = sorted({NAMES.get(o["type"], f"objective type {o['type']}") for o in todo if o["type"] not in (KILL, ITEM, OBJECT, TALK, MONEY, AREA, AREA_ENTER)})
        if bad:
            return self.refuse(quest, "asks for " + " and ".join(bad))
        for o in todo:
            what, amount = o["objectid"], max(1, o["amount"] or 1)
            text = (o["description"] or "")[:255]
            if o["type"] == ITEM:
                if not self.drops(what, quest) and what != self.start_item(quest):
                    if not self.visit(quest, o, None, amount, what):
                        return self.refuse(quest, f"item {what} drops nowhere in any donor")
                    notes.append("items at Retail's marker")
                items.append((what, amount))
            elif o["type"] == MONEY:
                columns["RewardMoney"] = -amount
            elif o["type"] in (AREA, AREA_ENTER):
                if not self.visit(quest, o, None):
                    return self.refuse(quest, f"place {what} to reach is not known")
                columns["_explore"] = True
                columns["AreaDescription"] = text
                if o["type"] == AREA_ENTER:
                    notes.append("visit at Retail's marker")
            elif o["type"] == OBJECT:
                if not self.bring("gameobject", what, False):
                    if amount > 1 or not self.visit(quest, o, None):
                        return self.refuse(quest, f"object {what} stands nowhere in any donor")
                    columns["_explore"] = True
                    notes.append("visit at Retail's marker")
                else:
                    people.append((-what, amount, text))
            else:
                scripted = what in self.credited or what in self.kill_credit
                stands = scripted or self.bring("creature", what, o["type"] == TALK)
                if not stands:
                    others = [c["entry"] for c in self.retail.rows("creature_template", "WHERE KillCredit1=? OR KillCredit2=?", (what, what))]
                    stands = any([self.here("creature", c) and self.bring("creature", c, False) for c in others])
                if not stands:
                    if not self.visit(quest, o, what, amount):
                        return self.refuse(quest, f"creature {what} stands nowhere in any donor")
                    notes.append("visit at Retail's marker")
                elif o["type"] == TALK and not scripted:
                    self.talk(what)
                people.append((what, amount, text))
        if len(people) > 4 or len(items) > 6:
            return self.refuse(quest, f"has {len(people)} targets and {len(items)} items; 3.3.5 shows 4 and 6")
        for i, (what, amount, text) in enumerate(people, 1):
            columns |= {f"RequiredNpcOrGo{i}": what, f"RequiredNpcOrGoCount{i}": amount, f"ObjectiveText{i}": text}
        for i, (what, amount) in enumerate(items, 1):
            columns |= {f"RequiredItemId{i}": what, f"RequiredItemCount{i}": amount}
        self.index = {o["id"]: n for n, o in enumerate(o for o in todo if o["type"] in (KILL, OBJECT, TALK))} | {
            o["id"]: 4 + n for n, o in enumerate(o for o in todo if o["type"] == ITEM)}
        return columns, notes

    def talk(self, entry: int) -> None:
        """Speaking to them is the objective."""
        self.credited.add(entry)
        have = [r["id"] for r in self.pack.execute("SELECT id FROM smart_scripts WHERE entryorguid=? AND source_type=0", (entry,))] if self.has("smart_scripts") else []
        self.out["smart_scripts"].append(defaults("smart_scripts") | dict(entryorguid=entry, source_type=0, id=max([899, *have]) + 1, event_type=64, event_param1=1, event_chance=100,
                                                                          action_type=33, action_param1=entry, target_type=7, comment="Talking to them is the objective"))

    def start_item(self, quest: int) -> int:
        return self.retail.db.execute("SELECT StartItem FROM quest_template WHERE ID=?", (quest,)).fetchone()[0]

    def refuse(self, quest: int, why: str) -> None:
        r = self.retail.db.execute("SELECT LogTitle FROM quest_template WHERE ID=?", (quest,)).fetchone()
        self.issues.append((self.name, quest, r[0] if r else "", why))

    # ---- quests ---------------------------------------------------------------------------------------------------
    def people_of(self) -> dict[str, dict[int, set]]:
        """end -> quest -> {(kind, entry)} of everybody any donor names who can stand in the region."""
        out = {"starter": defaultdict(set), "ender": defaultdict(set)}
        for (kind, end), pairs in self.relations.items():
            for entry, quest in pairs:
                if entry in self.placed[kind]:
                    out[end][quest].add((kind, entry))
        for d in self.donors:
            for kind in ("creature", "gameobject"):
                for end in out:
                    for r in d.rows(f"{kind}_quest{end}"):
                        if self.here(kind, r["id"]):
                            out[end][r["quest"]].add((kind, r["id"]))
        return out

    def relate(self, quest: int, ends: dict) -> None:
        for end, table in ends.items():
            for kind, entry in sorted(table[quest]):
                if (entry, quest) not in self.relations[kind, end] and self.bring(kind, entry, True):
                    self.relations[kind, end].add((entry, quest))
                    self.out[f"{kind}_quest{end}"].append(dict(id=entry, quest=quest))

    def before(self, quest: int) -> dict:
        """Chain columns: the first donor that knows any."""
        out = {"PrevQuestID": 0, "NextQuestID": 0, "ExclusiveGroup": 0}
        for d in self.donors:
            for table in ("quest_template_addon", "quest_template"):
                key = "id"
                if key not in d.columns.get(table, {}) or "prevquestid" not in d.columns[table]:
                    continue
                for r in d.rows(table, f"WHERE {d.columns[table][key]}=?", (quest,)):
                    if r["prevquestid"] or r.get("nextquestid"):
                        return out | {"PrevQuestID": r["prevquestid"], "NextQuestID": r.get("nextquestid") or 0, "ExclusiveGroup": r.get("exclusivegroup") or 0}
        return out

    def texts(self, quest: int) -> None:
        for table, need in (("quest_offer_reward", "rewardtext"), ("quest_request_items", "completiontext")):
            if self.has(table) and self.pack.execute(f"SELECT 1 FROM {table} WHERE ID=?", (quest,)).fetchone():
                continue
            for d in self.donors:
                r = next(iter(d.rows(table, "WHERE ID=?", (quest,))), None)
                if r and r.get(need):
                    self.out[table].append(defaults(table) | {c: r[c.lower()] for c in SCHEMA[table]["columns"] if r.get(c.lower()) is not None and c != "VerifiedBuild"})
                    break

    def add(self, quest: int) -> bool:
        r = next(iter(self.retail.rows("quest_template", "WHERE ID=?", (quest,))), None)
        if not r:
            return False
        if int(r["flags"]) & 0x400 or not (r["logtitle"] or "").strip() or "DNT" in r["logtitle"] or "DEPRECATED" in r["logtitle"].upper():
            return False  # hidden bookkeeping, not a quest anybody sees
        made = self.objectives(quest)
        if not made:
            return False
        columns, notes = made
        explore = columns.pop("_explore", False)
        level, least, money, xp = self.level.get(r["questsortid"], self.level[0])
        row = defaults("quest_template") | {c: r[c.lower()] for c in SCHEMA["quest_template"]["columns"]
                                            if c.lower() in r and r[c.lower()] is not None and c not in ("VerifiedBuild", "Flags", "AllowableRaces")}
        daily = int(r["flags"]) & 0x9000
        row |= dict(QuestType=2, QuestLevel=level, MinLevel=least, RewardMoney=money, RewardXPDifficulty=xp, Flags=int(r["flags"]) & SHARED_FLAGS,
                    QuestInfoID=r["questinfoid"] if r["questinfoid"] in (1, 41, 62, 81, 82, 83, 84, 85) else 0, RewardTitle=0, RewardSpell=0, RewardMoneyDifficulty=0,
                    RewardDisplaySpell=0, RewardArenaPoints=0, POIContinent=0, POIx=0, POIy=0, POIPriority=0, TimeAllowed=0)
        self.out["quest_template"].append(row | columns | self.rewards(quest, row))
        self.out["quest_template_addon"].append(defaults("quest_template_addon") | self.before(quest) | dict(
            ID=quest, SpecialFlags=(1 if daily else 0) | (2 if explore else 0), ProvidedItemCount=1 if row["StartItem"] else 0))
        self.markers(quest)
        self.took["quests"] += 1
        if notes:
            self.took["simplified"] += 1
        return True

    def markers(self, quest: int) -> None:
        for p in self.retail.rows("quest_poi", "WHERE QuestID=? AND MapID=? ORDER BY Idx1", (quest, self.donor_map)):
            index = -1 if p["objectiveindex"] == -1 else self.index.get(p["questobjectiveid"])
            points = self.retail.rows("quest_poi_points", "WHERE QuestID=? AND Idx1=? ORDER BY Idx2", (quest, p["idx1"]))
            if index is None or not points:
                continue
            self.out["quest_poi"].append(defaults("quest_poi") | dict(QuestID=quest, id=p["idx1"], ObjectiveIndex=index, MapID=self.map, Flags=p["flags"] & 7))
            for n, r in enumerate(points[:12]):
                self.out["quest_poi_points"].append(defaults("quest_poi_points") | dict(QuestID=quest, Idx1=p["idx1"], Idx2=n, X=r["x"] - self.donor_shift()[0], Y=r["y"] - self.donor_shift()[1]))

    def mend(self, quest: int, r: dict) -> None:
        """A pack's quest: its missing targets and items."""
        objectives = {o["objectid"]: o for o in self.retail.rows("quest_objectives", "WHERE QuestID=?", (quest,))}
        for i in range(1, 5):
            what = r[f"RequiredNpcOrGo{i}"]
            if what > 0 and what not in self.credited and what not in self.kill_credit and not self.bring("creature", what, False):
                o = objectives.get(what)
                if o:
                    self.visit(quest, o, what, r[f"RequiredNpcOrGoCount{i}"])
            elif what < 0:
                self.bring("gameobject", -what, False)
        for i in range(1, 7):
            if r[f"RequiredItemId{i}"] and r[f"RequiredItemId{i}"] != r["StartItem"]:
                item = r[f"RequiredItemId{i}"]
                if self.drops(item, quest):  # a real source replaces the donor's hand-out at the map marker
                    self.out["_unscript"] += self.given.pop(item, [])
                elif item in objectives and item not in self.given:
                    self.visit(quest, objectives[item], None, r[f"RequiredItemCount{i}"], item)

    def rewards(self, quest: int, r: dict) -> dict:
        """The items a quest pays where the pack left them out: named by a donor, else a choice from Retail's package."""
        items = [c for c in REWARDS if c.startswith(("RewardItem", "RewardChoiceItemID"))]
        if any(r[c] for c in items):
            return {}
        package = 0
        for d in self.donors:
            if not {c.lower() for c in REWARDS} <= d.columns.get("quest_template", {}).keys():
                continue
            got = next(iter(d.rows("quest_template", "WHERE ID=?", (quest,))), {})
            if any(int(got.get(c.lower()) or 0) for c in items):
                self.took["rewards"] += 1
                pay = {c: int(got[c.lower()] or 0) for c in REWARDS}
                many = {"RewardItem": "RewardAmount", "RewardChoiceItemID": "RewardChoiceItemQuantity"}
                return pay | {many[c[:-1]] + c[-1]: pay[many[c[:-1]] + c[-1]] or 1 for c in items if pay[c]}  # some donors forgot the count
            package = package or int(got.get("questpackageid") or 0)
        choice = [] if self.name == "Zephras Isle" else packages().get(package, [])  # the Forever client numbers its packages itself
        if not choice:
            return {}
        self.took["rewards from packages"] += 1
        self.took["choices beyond six"] += max(0, len(choice) - 6)
        return {f"RewardChoiceItemID{i}": item for i, (item, _n) in enumerate(choice[:6], 1)} | {f"RewardChoiceItemQuantity{i}": n for i, (_item, n) in enumerate(choice[:6], 1)}

    def run(self) -> None:
        ends = self.people_of()
        for quest, r in sorted(self.quests.items()):
            self.mend(quest, r)
            if pay := self.rewards(quest, r):
                self.out["_reward"].append({"ID": quest} | {c: pay.get(c, 0) for c in REWARDS})
            self.relate(quest, ends)
            self.texts(quest)
        for quest in sorted((ends["starter"].keys() & ends["ender"].keys()) - self.quests.keys() - self.live_quests):
            if self.add(quest):
                self.relate(quest, ends)
                self.texts(quest)
        for d in self.donors:
            if d.name in CROWD:
                self.populate(d)
        path = region_file("fill", self.name)
        path.parent.mkdir(exist_ok=True)
        path.unlink(missing_ok=True)
        db = sqlite3.connect(path)
        for table, rows in sorted(self.out.items()):
            if rows:
                names = list(rows[0])
                db.execute(f"CREATE TABLE `{table}` ({','.join(f'`{c}`' for c in names)})")
                db.executemany(f"INSERT INTO `{table}` VALUES ({','.join('?' * len(names))})", ([r.get(c) for c in names] for r in rows))
        db.execute("CREATE TABLE fill_issue (region,quest,title,reason)")
        db.executemany("INSERT INTO fill_issue VALUES (?,?,?,?)", self.issues)
        db.commit()
        print(self.name, dict(self.took), "not possible", len(self.issues), flush=True)


def main() -> None:
    donors = {n: Donor(n) for n in (*ORDER, "forever")}
    for d in donors.values():
        for table, column in (("creature", "map"), ("gameobject", "map"), ("creature_loot_template", "item"), ("gameobject_loot_template", "item"),
                              ("quest_objectives", "questid"), ("quest_template", "id"), ("quest_template_addon", "id"), ("quest_poi", "questid"),
                              ("quest_poi_points", "questid"), ("creature_template", "entry"), ("creature_template", "lootid"), ("creature_template", "killcredit1"),
                              ("creature_template", "killcredit2"), ("creature_template_difficulty", "lootid"), ("creature_template_difficulty", "entry"),
                              ("gameobject_template", "entry"), ("gameobject_template", "data1"), ("quest_offer_reward", "id"), ("quest_request_items", "id"),
                              ("creature_equip_template", "creatureid"), ("creature_loot_template", "entry"), ("gameobject_loot_template", "entry"),
                              ("creature_addon", "guid"), ("waypoint_path_node", "pathid"), ("npc_vendor", "entry")):
            if column in d.columns.get(table, {}):
                d.db.execute(f"CREATE INDEX IF NOT EXISTS `f_{table}_{column}` ON `{table}` (`{d.columns[table][column]}`)")
        d.db.commit()
    live = {r[0] for r in sqlite3.connect(WORK / "live.sqlite").execute("SELECT ID FROM quest_template")}
    with (WORK / "db2" / "wago_AreaTrigger.csv").open(encoding="utf-8") as handle:
        triggers = {int(r["ID"]): dict(map=int(r["ContinentID"]), x=float(r["Pos_0"]), y=float(r["Pos_1"]), z=float(r["Pos_2"]), radius=float(r["Radius"]),
                                       box=max(float(r["Box_length"]), float(r["Box_width"]))) for r in csv.DictReader(handle)}
    for index, spec in enumerate(REGIONS):
        if spec.get("no_pack"):  # no main donor: start from nothing
            path = region_file("packs", spec["name"])
            path.unlink(missing_ok=True)
            like = sqlite3.connect(region_file("packs", REGIONS[0]["name"]))
            with sqlite3.connect(path) as empty:
                for (made,) in like.execute("SELECT sql FROM sqlite_master WHERE type='table' AND name NOT LIKE 'sqlite_%'"):
                    empty.execute(made)
        Fill(index, spec, donors, live, triggers).run()


if __name__ == "__main__":
    main()
