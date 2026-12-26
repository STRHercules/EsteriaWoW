"""Staged packs -> <work>/esteria.sqlite: Esteria's own tables, Esteria's IDs and coordinates, one `_region` per row.

  python transform.py

Rules, in order: a record Live already has under the same ID and name is used, never written; an ID that means something
else on Live gets a new one from idmap.json; every reference follows; a reference to nothing is removed and written to
the `issue` table with its reason. Nothing here touches a server.
"""
import json
import re
import sqlite3
import struct
from collections import Counter, defaultdict
from functools import lru_cache

import floors
import repair
import terrain
from snapshot import HERE, WORK, region_file

SCHEMA = json.loads((HERE / "schema.json").read_text(encoding="utf-8"))
REGIONS = [r for r in json.loads((HERE / "regions.json").read_text(encoding="utf-8"))["regions"] if r.get("whe") or r.get("no_pack")]
DBC = WORK.parent / "dbc"  # a copy of the server's own dbc folder; continuations in cont/
FREE = {"creature": 15_800_000, "gameobject": 15_800_000, "item": 3_700_000, "quest": 3_700_000, "reference": 3_700_000}
DISPLAY = 4_000_000  # a Retail display or model N is Esteria's 4000000 + N; the block is empty on Live
TRIGGER = 15_999_001  # the invisible creature that stands for an exploration trigger
# Tables taken from a pack, with the column that holds each ID kind. `spawn` and `gospawn` are GUIDs.
TABLES = {
    "creature_template": {"entry": "creature", "KillCredit1": "creature", "KillCredit2": "creature"},
    "creature_template_model": {"CreatureID": "creature"}, "creature_template_movement": {"CreatureId": "creature"},
    "creature_model_info": {}, "creature_template_addon": {"entry": "creature"}, "creature_text": {"CreatureID": "creature"},
    "creature_equip_template": {"CreatureID": "creature", "ItemID1": "item", "ItemID2": "item", "ItemID3": "item"},
    "creature": {"id": "creature"}, "creature_addon": {}, "waypoint_data": {},
    "gameobject_template": {"entry": "gameobject"}, "gameobject_template_addon": {"entry": "gameobject"},
    "gameobject": {"id": "gameobject"}, "gameobject_addon": {},
    "gameobject_questitem": {"GameObjectEntry": "gameobject", "ItemId": "item"},
    "item_template": {"entry": "item", "startquest": "quest"}, "npc_text": {}, "gossip_menu": {}, "gossip_menu_option": {},
    "npc_vendor": {"entry": "creature", "item": "item"}, "trainer": {}, "trainer_spell": {},
    "creature_default_trainer": {"CreatureId": "creature"},
    "creature_loot_template": {"Item": "item", "Reference": "reference"},
    "skinning_loot_template": {"Item": "item", "Reference": "reference"},
    "gameobject_loot_template": {"Item": "item", "Reference": "reference"},
    "reference_loot_template": {"Entry": "reference", "Item": "item", "Reference": "reference"},
    "quest_template": {"ID": "quest", "RewardNextQuest": "quest", "StartItem": "item",
                       **{f"{c}{i}": "item" for c, n in (("ItemDrop", 4), ("RequiredItemId", 6), ("RewardItem", 4),
                                                         ("RewardChoiceItemID", 6)) for i in range(1, n + 1)}},
    "quest_template_addon": {"ID": "quest", "NextQuestID": "quest", "BreadcrumbForQuestId": "quest"},
    "quest_offer_reward": {"ID": "quest"}, "quest_request_items": {"ID": "quest"}, "quest_details": {"ID": "quest"},
    "quest_poi": {"QuestID": "quest"}, "quest_poi_points": {"QuestID": "quest"},
    "creature_queststarter": {"id": "creature", "quest": "quest"},
    "creature_questender": {"id": "creature", "quest": "quest"},
    "gameobject_queststarter": {"id": "gameobject", "quest": "quest"},
    "gameobject_questender": {"id": "gameobject", "quest": "quest"},
    "smart_scripts": {}, "conditions": {}, "game_event_gameobject": {}, "game_graveyard": {},
}
IDENTITY = {"creature_template": ("creature", "entry", "name"), "gameobject_template": ("gameobject", "entry", "name"),
            "quest_template": ("quest", "ID", "LogTitle"), "item_template": ("item", "entry", "name"),
            "reference_loot_template": ("reference", "Entry", "Entry")}
# The rest of each kind's record: rows that go when Live's own record is used.
SATELLITE = {t: next(c for c, k in cols.items() if k in ("creature", "gameobject", "quest", "item", "reference"))
             for t, cols in TABLES.items() if cols and t not in ("creature", "gameobject", "creature_loot_template",
             "skinning_loot_template", "gameobject_loot_template")}
ALLIANCE_HORDE = (469, 67)


SATELLITE |= {t: "quest" for t in TABLES if t.endswith(("queststarter", "questender"))}


def spawn_id(guid: int) -> int:
    """Donor spawn number -> Esteria's. The core stops above 16777215, and Live's own spawns end below 10000000."""
    new = guid - (3_000_000 if guid < 17_000_000 else 28_000_000)
    assert 10_400_000 <= new < 13_400_000, guid
    return new


def trigger_id(area: int) -> int:
    """Real trigger numbers and the packs' own (290000 on, 1266000 on) side by side, below the spawns."""
    new = 10_000_000 + (area if area < 400_000 else area - 1_100_000)
    assert 10_000_000 < new < 10_400_000 and not 100_000 <= area < 290_000 and not 400_000 <= area < 1_200_000, area
    return new


def dbc_ids(name: str) -> set[int]:
    out = set()
    for path in [DBC / f"{name}.dbc", *sorted((DBC / "cont").glob(f"{name}.dbc1*"))]:
        if path.is_file():
            data = path.read_bytes()
            _m, count, _f, size, _s = struct.unpack_from("<4s4I", data)
            out |= {struct.unpack_from("<I", data, 20 + i * size)[0] for i in range(count)}
    return out


class Live:
    """What exists on the realm today (live.sqlite and the server's DBC files)."""

    def __init__(self):
        self.db = sqlite3.connect(WORK / "live.sqlite")

    @lru_cache(maxsize=None)
    def ids(self, what: str) -> set[int]:
        table, column = {"Spell": ("spell_dbc", "ID"), "SoundEntries": ("soundentries_dbc", "ID"),
                         "Vehicle": ("vehicle_dbc", "ID"), "Lock": ("lock_dbc", "ID"), "Emotes": ("emotes_dbc", "ID"),
                         "FactionTemplate": ("factiontemplate_dbc", "ID"), "Faction": ("faction_dbc", "ID"),
                         "CharTitles": ("chartitles_dbc", "ID"), "ItemSet": ("itemset_dbc", "ID"),
                         "SpellFocusObject": ("spellfocusobject_dbc", "ID"),
                         "ItemExtendedCost": ("itemextendedcost_dbc", "ID"), "broadcast_text": ("broadcast_text", "ID"),
                         "npc_text": ("npc_text", "ID"), "item": ("item_template", "entry"), "creature": ("creature_template", "entry"),
                         "gameobject": ("gameobject_template", "entry"), "quest": ("quest_template", "ID"),
                         "reference": ("reference_loot_template", "Entry")}[what]
        return dbc_ids(what) | {r[0] for r in self.db.execute(f"SELECT DISTINCT `{column}` FROM `{table}`")}


class IdMap:
    """Donor ID -> Esteria ID where the two differ. Append-only: an ID once given is never given again."""

    def __init__(self, live: Live, path=HERE / "idmap.json"):
        self.live, self.path = live, path
        self.map = {k: {int(a): b for a, b in v.items()} for k, v in json.loads(path.read_text()).items()} \
            if path.is_file() else {}
        self.used: dict[str, set[int]] = defaultdict(set)  # donor IDs that keep their number

    def settle(self, table: str, rows: dict[int, str]) -> set[int]:
        """Decides every donor ID of a kind; returns those whose record Live already has."""
        kind, column, name = IDENTITY[table]
        have = dict(self.live.db.execute(f"SELECT `{column}`,`{name}` FROM `{table}`"))
        same, mapped = set(), self.map.setdefault(kind, {})
        for donor in sorted(rows):
            if donor in mapped:
                continue
            if donor in have and kind != "reference" and have[donor].strip().lower() == rows[donor].strip().lower():
                same.add(donor)
            elif donor in have or (kind in ("creature", "gameobject") and donor >= 1 << 24):  # a GUID has 24 entry bits
                new = max([FREE[kind] - 1, *mapped.values()]) + 1
                if new in have:
                    raise ValueError(f"{kind}: the block at {FREE[kind]} is no longer free on Live ({new})")
                mapped[donor] = new
        return same

    def get(self, kind: str, donor):
        return self.map.get(kind, {}).get(donor, donor)

    def save(self) -> None:
        self.path.write_text(json.dumps({k: {str(a): b for a, b in sorted(v.items())} for k, v in sorted(self.map.items()) if v},
                                        indent=1) + "\n", encoding="utf-8", newline="\n")


class Out:
    def __init__(self):
        self.rows: dict[str, dict[tuple, dict]] = defaultdict(dict)
        self.issues: list[tuple] = []

    def issue(self, region, kind, ident, reason, detail=""):
        self.issues.append((region, kind, ident, reason, str(detail)))

    def add(self, table: str, row: dict) -> None:
        """First writer wins: packs share some records, and the audit found those identical."""
        for c, (kind, _default) in SCHEMA[table]["columns"].items():
            if isinstance(row.get(c), float) and "int" in kind:
                row[c] = int(row[c])  # SQL arithmetic in the donors left some whole numbers as 0.0
        self.rows[table].setdefault(tuple(row[c] for c in SCHEMA[table]["key"]), row)

    def save(self) -> None:
        target = WORK / "esteria.sqlite"
        target.unlink(missing_ok=True)
        db = sqlite3.connect(target)
        db.execute("CREATE TABLE issue (region, kind, id, reason, detail)")
        db.executemany("INSERT INTO issue VALUES (?,?,?,?,?)", self.issues)
        for table, rows in self.rows.items():
            columns = [*SCHEMA[table]["columns"], "_region"]
            db.execute(f"CREATE TABLE `{table}` ({','.join(f'`{c}`' for c in columns)}, "
                       f"PRIMARY KEY ({','.join(f'`{c}`' for c in SCHEMA[table]['key'])}))")
            db.executemany(f"INSERT INTO `{table}` VALUES ({','.join('?' * len(columns))})",
                           ([r[c] for c in columns] for r in rows.values()))
        db.commit()


def defaults(table: str) -> dict:
    """A new row of a table with the schema's defaults."""
    out = {}
    for column, (kind, default) in SCHEMA[table]["columns"].items():
        number = not re.match(r"(var)?char|\w*text", kind)
        out[column] = (0 if number else "") if default is None else (float(default) if number else default)
    return out


class Region:
    def __init__(self, spec: dict, live: Live, ids: IdMap, out: Out):
        self.name, self.map, self.live, self.ids, self.out = spec["name"], spec["whe_map"], live, ids, out
        self.shift = spec.get("shift", [0, 0, 0])
        self.db = sqlite3.connect(region_file("packs", self.name))
        self.db.row_factory = sqlite3.Row
        self.tables = {r[0] for r in self.db.execute("SELECT name FROM sqlite_master WHERE type='table'")}
        self.data = {t: [{c: r[c] for c in SCHEMA[t]["columns"]} | {"_region": self.name}
                         for r in self.db.execute(f"SELECT * FROM `{t}`")] for t in TABLES if t in self.tables}
        self.areas = [dict(r) for r in self.db.execute("SELECT * FROM dbc_areatrigger")] if "dbc_areatrigger" in self.tables else []
        self.filled()
        for table in ("creature", "gameobject", "creature_addon", "gameobject_addon", "game_event_gameobject"):
            for r in self.each(table):
                r["guid"] = spawn_id(r["guid"])
        for r in self.each("smart_scripts"):
            if r["entryorguid"] < 0 and r["source_type"] < 2:
                r["entryorguid"] = -spawn_id(-r["entryorguid"])
            if r["target_type"] in (10, 14):
                r["target_param1"] = spawn_id(r["target_param1"]) if r["target_param1"] > 13_000_000 else 0
        for r in self.each("conditions"):
            if r["SourceTypeOrReferenceId"] == 30 and r["SourceId"]:
                r["SourceId"] = spawn_id(r["SourceId"])
            elif r["SourceTypeOrReferenceId"] == 22 and r["SourceEntry"] < 0:
                r["SourceEntry"] = -spawn_id(-r["SourceEntry"])
        self.mine = {kind: {r[column] for r in self.each(table)} for table, (kind, column, _name) in IDENTITY.items()}
        self.mine["menu"] = {r["MenuID"] for r in self.each("gossip_menu")}

    def filled(self) -> None:
        """Adds what fill.py took from the other donors."""
        path = region_file("fill", self.name)
        if not path.is_file():
            return
        db = sqlite3.connect(path)
        db.row_factory = sqlite3.Row
        for table, in db.execute("SELECT name FROM sqlite_master WHERE type='table'").fetchall():
            rows = [dict(r) for r in db.execute(f"SELECT * FROM `{table}`")]
            if table == "dbc_areatrigger":
                self.areas += rows
            elif table == "_patch":
                change = {r["entry"]: r for r in rows}
                for r in self.each("creature_template"):
                    if r["entry"] in change:
                        r[change[r["entry"]]["col"]] = change[r["entry"]]["value"]
            elif table == "_reward":
                pays = {r["ID"]: r for r in rows}
                for r in self.each("quest_template"):
                    r |= pays.get(r["ID"], {})
            elif table == "_unscript":
                gone = {(r["entryorguid"], r["source_type"], r["id"]) for r in rows}
                self.data["smart_scripts"] = [r for r in self.each("smart_scripts") if (r["entryorguid"], r["source_type"], r["id"]) not in gone]
            elif table == "fill_issue":
                for r in rows:
                    self.out.issue(self.name, "missing quest", r["quest"], r["reason"], r["title"])
            else:
                key = SCHEMA[table]["key"]
                if table == "gameobject_questitem":
                    used = Counter(r["GameObjectEntry"] for r in self.each(table))
                    for r in rows:
                        r["Idx"] = used[r["GameObjectEntry"]]
                        used[r["GameObjectEntry"]] += 1
                have = {tuple(r[c] for c in key) for r in self.each(table)}
                into = self.data.setdefault(table, [])
                for r in rows:
                    r = defaults(table) | r | {"_region": self.name}
                    if (k := tuple(r[c] for c in key)) not in have:
                        have.add(k)
                        into.append(r)

    def issue(self, kind, ident, reason, detail=""):
        self.out.issue(self.name, kind, ident, reason, detail)

    def each(self, table):
        return self.data.get(table, [])

    def keep(self, table, test):
        if table in self.data:
            self.data[table] = [r for r in self.data[table] if test(r)]

    def place(self, x, y):
        return terrain.route(self.name, x + self.shift[0], y + self.shift[1])

    # ---- positions ------------------------------------------------------------------------------------------------
    def spawns(self) -> None:
        """Routes every spawn, checks it against ground, buildings and water, and removes what has no place."""
        points = []
        for table in ("creature", "gameobject"):
            kept = []
            for r in self.each(table):
                why = to = None
                if r["map"] != self.map:
                    why = "on another map than the region's"
                elif r["phaseMask"] not in (1, 0xFFFFFFFF):
                    why = "in a phase no player is in"
                elif not (to := self.place(r["position_x"], r["position_y"])):
                    why = "outside the terrain Esteria shows"
                elif self.name == "Draenor" and terrain.tile_of(r["position_x"], r["position_y"]) in GARRISON:
                    why = "on the garrison plots, which belong to mod-esteria-garrison"
                if why:
                    self.issue(table, r["guid"], why, r["id"])
                    continue
                r["_shift"] = (to[0], to[1] - r["position_x"], to[2] - r["position_y"], self.shift[2])
                r["map"], r["position_x"], r["position_y"] = to
                r["position_z"] += self.shift[2]
                r["phaseMask"], r["zoneId"], r["areaId"] = 1, 0, 0
                points.append((r["map"], r["position_x"], r["position_y"], r["position_z"]))
                kept.append(r)
            if table in self.data:
                self.data[table] = kept
        flying = {r["CreatureId"] for r in self.each("creature_template_movement") if r["Flight"]}
        swims = {r["CreatureId"] for r in self.each("creature_template_movement") if r["Swim"]}
        found, at = floors.probe(points), 0
        for table in ("creature", "gameobject"):
            kept = []
            for r in self.each(table):
                (floor, mesh), at = found[at], at + 1
                z = r["position_z"]
                land, water, _area = terrain.ground(r["map"], r["position_x"], r["position_y"])
                support = [s for s in (land, floor) if s is not None]
                gap = min((abs(z - s) for s in support), default=None)
                wet = water is not None and (land is None or land - 2 < z) and z < water + 3
                r["_mesh"] = mesh is not None
                if gap is None:
                    self.issue(table, r["guid"], "no ground here (a hole in the terrain)", r["id"])
                    continue
                if gap >= 1.5 and not wet:
                    if floor is None and land is not None and z < land:
                        if land - z > 5:
                            self.issue(table, r["guid"], "under the ground", f"{r['id']}, {land - z:.1f} yd")
                            continue
                        r["position_z"] = land  # a small error in the donor's height
                    elif table == "creature" and r["id"] not in flying:
                        if r["MovementType"] or gap < 5:
                            r["position_z"] = min(support, key=lambda s: abs(z - s))
                        else:
                            r["_air"] = gap  # stands on something without collision (a doodad, a ship)
                if table == "creature" and r["MovementType"] == 1 and not (r["_mesh"] or wet or r["id"] in flying | swims):
                    r["MovementType"], r["wander_distance"] = 0, 0
                    self.issue(table, r["guid"], "wanders where there is no walkable mesh: stands still", r["id"])
                kept.append(r)
            if table in self.data:
                self.data[table] = kept
        assert at == len(points)

    def paths(self) -> None:
        """Waypoint paths move with the spawn that walks them; a path that leaves the spawn's sea is dropped."""
        points = defaultdict(list)
        for r in self.each("waypoint_data"):
            points[r["id"]].append(r)
        spawn = {r["guid"]: r for r in self.each("creature")}
        for path, nodes in points.items():
            to = [self.place(r["position_x"], r["position_y"]) for r in nodes]
            moves = {(p[0], round(p[1] - r["position_x"]), round(p[2] - r["position_y"])) if p else None for p, r in zip(to, nodes)}
            if len(moves) != 1 or None in moves:
                self.issue("path", path, "the path leaves its sea or the terrain")
                points[path] = []
                continue
            for r, p in zip(nodes, to):
                r["position_x"], r["position_y"], r["position_z"], r["_map"] = p[1], p[2], r["position_z"] + self.shift[2], p[0]
        self.keep("waypoint_data", lambda r: points[r["id"]])
        walks = {}
        for r in self.each("creature_addon"):
            s = spawn.get(r["guid"])
            if r["path_id"]:
                nodes = points.get(r["path_id"])
                if s and nodes and nodes[0]["_map"] == s["map"]:
                    walks[r["guid"]] = r["path_id"]
                else:
                    if s:
                        self.issue("creature", r["guid"], "its patrol path is missing or on another sea", r["path_id"])
                    r["path_id"] = 0
        for r in self.each("creature"):
            if r["MovementType"] not in (0, 1, 2) or (r["MovementType"] == 2 and r["guid"] not in walks):
                r["MovementType"] = 0
            if r["MovementType"] != 1:
                r["wander_distance"] = 0
            elif not r["wander_distance"]:
                r["wander_distance"] = 5

    # ---- identities -----------------------------------------------------------------------------------------------
    def rename(self, same: dict[str, set[int]]) -> None:
        self.own = {kind: {r[column] for r in self.each(table)} for table, (kind, column, _name) in IDENTITY.items()}
        for table, columns in TABLES.items():
            main = SATELLITE.get(table)
            if main and columns[main] in self.own:  # details of a record that is Live's, or stock, stay Live's
                self.keep(table, lambda r: r[main] in self.own[columns[main]] and r[main] not in same[columns[main]])
            for column, kind in columns.items():
                moved = self.ids.map.get(kind, {})
                if moved:
                    for r in self.each(table):
                        if r[column] in moved:
                            r[column] = moved[r[column]]
        for r in self.each("quest_template"):
            for i in range(1, 5):
                v = r[f"RequiredNpcOrGo{i}"]
                r[f"RequiredNpcOrGo{i}"] = self.ids.get("creature", v) if v > 0 else -self.ids.get("gameobject", -v)
        for r in self.each("quest_template_addon"):
            for c in ("PrevQuestID", "ExclusiveGroup"):
                r[c] = self.ids.get("quest", abs(r[c])) * (-1 if r[c] < 0 else 1)

    def scripts(self) -> None:
        get, spells = self.ids.get, self.live.ids("Spell")
        spawned = {"creature": {r["guid"] for r in self.each("creature")}, "gameobject": {r["guid"] for r in self.each("gameobject")}}
        triggers = self.triggers()
        kept = []
        for r in self.each("smart_scripts"):
            source, who = r["source_type"], r["entryorguid"]
            if source == 2:
                if who not in triggers:
                    continue
                if r["event_type"] == 46:  # entering a client area -> a player comes into sight of the trigger
                    r |= dict(event_type=10, event_param1=2, event_param2=triggers[who], event_param3=1000,
                              event_param4=1000, event_param5=1)
                r["source_type"], r["entryorguid"] = 0, -trigger_id(who)
            elif source in (0, 1):
                kind = ("creature", "gameobject")[source]
                if (who < 0 and -who not in spawned[kind]) or (who > 0 and who not in self.mine[kind] - self.same[kind]):
                    continue
                r["entryorguid"] = get(kind, who) if who > 0 else who
            elif source == 9 and who >= 100:  # by convention entry * 100 + n
                r["entryorguid"] = get("creature", who // 100) * 100 + who % 100 if who // 100 in self.ids.map.get("creature", {}) else who
            a, t = r["action_type"], r["target_type"]
            if a in (12, 33, 36):
                r["action_param1"] = get("creature", r["action_param1"])
            elif a in (56, 57):
                r["action_param1"] = get("item", r["action_param1"])
            elif a in (50,):
                r["action_param1"] = get("gameobject", r["action_param1"])
            elif a in (11, 28, 75, 85, 86, 134) and r["action_param1"] and r["action_param1"] not in spells:
                self.issue("script", who, "a spell Esteria's client does not have", r["action_param1"])
                r["action_type"] = 0  # the row stays so that links to it hold
            if t in (9, 11, 19):
                r["target_param1"] = get("creature", r["target_param1"])
            elif t in (13, 15, 20):
                r["target_param1"] = get("gameobject", r["target_param1"])
            elif (t == 10 and r["target_param1"] not in spawned["creature"]) or \
                    (t == 14 and r["target_param1"] not in spawned["gameobject"]):
                self.issue("script", who, "acts on a spawn that was not placed", r["target_param1"])
                r["action_type"] = 0
            if abs(r["target_x"]) > 100 or abs(r["target_y"]) > 100:  # smaller numbers are offsets, not places
                to = self.place(r["target_x"], r["target_y"])
                if to:
                    r["target_x"], r["target_y"], r["target_z"] = to[1], to[2], r["target_z"] + self.shift[2]
                else:
                    self.issue("script", who, "acts at a place outside the terrain", f"{r['target_x']:.0f} {r['target_y']:.0f}")
                    r["action_type"] = 0
            kept.append(r)
        if "smart_scripts" in self.data:
            self.data["smart_scripts"] = kept
        self.conditions(spawned, triggers)

    def triggers(self) -> dict[int, int]:
        """Exploration triggers with a script, as invisible creatures: the client has no areas on these seas to report."""
        wanted = {r["entryorguid"] for r in self.each("smart_scripts") if r["source_type"] == 2}
        out = {}
        for a in self.areas:
            if a["id"] not in wanted:
                continue
            to = self.place(a["x"], a["y"]) if a["map_id"] == self.map else None
            if not to:
                self.issue("trigger", a["id"], "an exploration trigger outside the terrain")
                continue
            z = a["z"] + self.shift[2]
            land = terrain.ground(*to)[0]
            if land is not None and z < land:
                z = land
            out[a["id"]] = max(20, round(a["radius"] or max(a["box_length"], a["box_width"]) / 2 * 1.42))
            guid = trigger_id(a["id"])
            self.data["creature"].append(defaults("creature") | dict(
                guid=guid, id=TRIGGER, map=to[0], position_x=to[1], position_y=to[2], position_z=z + 2, spawnMask=1,
                phaseMask=1, spawntimesecs=300, curhealth=1, Comment=f"{self.name}: exploration trigger {a['id']}",
                _region=self.name))
        return out

    def conditions(self, spawned, triggers) -> None:
        get, groups = self.ids.get, defaultdict(list)
        for r in self.each("conditions"):
            s, entry, sid = r["SourceTypeOrReferenceId"], r["SourceEntry"], r["SourceId"]
            if s in (13, 17) or (s == 19 and entry not in self.mine["quest"] - self.same["quest"]) or \
                    (s in (14, 15) and r["SourceGroup"] not in self.mine["menu"]):
                continue  # rules for Live's own spells, quests and menus stay Live's
            if s == 26 or r["ConditionTypeOrReference"] in (4, 23):
                self.issue("condition", entry, "a phase or zone rule: the sea has no zones", r["Comment"])
                continue
            if s in (1, 4, 10, 11):
                r["SourceEntry"] = get("item", entry)
                if s == 10:
                    r["SourceGroup"] = get("reference", r["SourceGroup"])
            elif s in (16, 20):
                r["SourceEntry"] = get("creature", entry)
            elif s in (18, 23):
                r["SourceGroup"] = get("creature", r["SourceGroup"])
                r["SourceEntry"] = get("item", entry) if s == 23 else entry
            elif s == 19:
                r["SourceEntry"] = get("quest", entry)
            elif s == 22:
                if sid == 2:
                    if entry not in triggers:
                        continue
                    r["SourceEntry"], r["SourceId"] = -trigger_id(entry), 0
                elif sid in (0, 1) and entry > 0:
                    r["SourceEntry"] = get(("creature", "gameobject")[sid], entry)
                elif sid in (0, 1) and -entry not in spawned[("creature", "gameobject")[sid]]:
                    continue
            elif s == 30:
                kind = ("creature", "gameobject")[r["SourceGroup"]]
                if sid and sid not in spawned[kind]:
                    continue
                r["SourceEntry"] = get(kind, entry)
            c = r["ConditionTypeOrReference"]
            if c in (2, 3):
                r["ConditionValue1"] = get("item", r["ConditionValue1"])
            elif c in (8, 9, 14, 28, 43, 47, 48, 101):
                r["ConditionValue1"] = get("quest", r["ConditionValue1"])
            elif c in (29, 30):
                r["ConditionValue1"] = get(("creature", "gameobject")[c - 29], r["ConditionValue1"])
            elif c == 31 and r["ConditionValue1"] in (3, 5):
                r["ConditionValue2"] = get("creature" if r["ConditionValue1"] == 3 else "gameobject", r["ConditionValue2"])
            groups[(r["SourceTypeOrReferenceId"], r["SourceGroup"], r["SourceEntry"], r["SourceId"], r["ElseGroup"])].append(r)
        kept = []
        for key, rows in groups.items():  # the realm has no factions: a side alone never closes a quest, a spawn or a talk
            others = [r for r in rows if r["ConditionTypeOrReference"] != 6]
            kept += others if others or key[0] in (19, 30) else rows
        if "conditions" in self.data:
            self.data["conditions"] = kept

    # ---- references -----------------------------------------------------------------------------------------------
    def references(self) -> None:
        live = self.live
        spells, sounds, vehicles = live.ids("Spell"), live.ids("SoundEntries"), live.ids("Vehicle")
        texts, emotes, locks = live.ids("broadcast_text"), live.ids("Emotes"), live.ids("Lock")
        own = {self.ids.get("item", r[0]) for r in self.db.execute("SELECT entry FROM item_template")}
        items = live.ids("item") | own | {self.ids.get("item", i) for i in repair.retail_items()}  # repair.py makes those no pack defines
        guids = {r["guid"] for r in self.each("creature")}
        self.keep("creature_addon", lambda r: r["guid"] in guids)
        gos = {r["guid"] for r in self.each("gameobject")}
        self.keep("gameobject_addon", lambda r: r["guid"] in gos)
        self.keep("game_event_gameobject", lambda r: r["guid"] in gos)
        defined = {r[0] for r in self.db.execute("SELECT id FROM dbc_creaturedisplayinfo")}
        self.original_looks()
        godefined = {r[0] for r in self.db.execute("SELECT id FROM dbc_gameobjectdisplayinfo")}
        for r in self.each("creature_template_model"):
            if not r.get("_look") and r["CreatureDisplayID"] in defined and r["CreatureDisplayID"] < 1_000_000:
                r["CreatureDisplayID"] += DISPLAY
        objects = retail_objects()
        for r in self.each("gameobject_template"):
            if (d := objects.get(r["entry"])) or (r["displayId"] in godefined and r["displayId"] < 1_000_000):
                d = d or r["displayId"]
                r["displayId"] = d if d in stock_objects() else DISPLAY + d
            r["ScriptName"] = ""
            lock = {0: "Data1", 1: "Data1", 2: "Data0", 3: "Data0", 6: "Data0", 10: "Data0", 13: "Data0", 24: "Data0", 26: "Data0"}.get(r["type"])
            if lock and r[lock] and r[lock] not in locks:
                self.issue("gameobject", r["entry"], "a lock Esteria's client does not have", r[lock])
                r[lock] = 0
            spell = {10: "Data10", 22: "Data0", 18: "Data1", 6: "Data3"}.get(r["type"])
            if spell and r[spell] and r[spell] not in spells:
                self.issue("gameobject", r["entry"], "a spell Esteria's client does not have", r[spell])
                r[spell] = 0
        for r in self.each("creature_template"):
            if r["ScriptName"]:
                self.issue("creature", r["entry"], "a donor server script", r["ScriptName"])
                r["ScriptName"] = ""
            if r["VehicleId"] and r["VehicleId"] not in vehicles:
                self.issue("creature", r["entry"], "a vehicle Esteria's client does not have", r["VehicleId"])
                r["VehicleId"] = 0
            r["faction"] = faction(r["faction"], live)
        for table in ("creature_template_addon", "creature_addon"):
            for r in self.each(table):
                auras = [a for a in str(r["auras"] or "").split() if a.isdigit()]
                r["auras"] = " ".join(a for a in auras if int(a) in spells)
                if r["mount"] in defined and r["mount"] < 1_000_000:
                    r["mount"] += DISPLAY
                if r["emote"] and r["emote"] not in emotes:
                    r["emote"] = 0
        for table, column in (("creature_loot_template", "lootid"), ("skinning_loot_template", "skinloot")):
            used = {r[column] for r in self.each("creature_template")}
            self.keep(table, lambda r: r["Entry"] in used)
        used = {r["Data1"] for r in self.each("gameobject_template") if r["type"] == 3}
        self.keep("gameobject_loot_template", lambda r: r["Entry"] in used)
        paths = {r["id"] for r in self.each("waypoint_data")}
        for r in self.each("creature_template_addon"):
            if r["path_id"] not in paths:
                r["path_id"] = 0
        for r in self.each("creature_text"):
            if r["BroadcastTextId"] not in texts:
                r["BroadcastTextId"] = 0
            if r["Sound"] not in sounds:
                r["Sound"] = 0
            if r["Emote"] not in emotes:
                r["Emote"] = 0
        for r in self.each("npc_text"):
            for i in range(8):
                if r[f"BroadcastTextID{i}"] not in texts:
                    r[f"BroadcastTextID{i}"] = 0
        for r in self.each("gossip_menu_option"):
            for c in ("OptionBroadcastTextID", "BoxBroadcastTextID"):
                if r[c] not in texts:
                    r[c] = 0
        for r in self.each("creature_equip_template"):
            for c in ("ItemID1", "ItemID2", "ItemID3"):
                if r[c] and r[c] not in items:
                    self.issue("creature", r["CreatureID"], "holds an item that is not on Esteria yet", r[c])
                    r[c] = 0
        costs = live.ids("ItemExtendedCost")
        for table, column in (("npc_vendor", "item"), ("creature_loot_template", "Item"), ("skinning_loot_template", "Item"),
                              ("gameobject_loot_template", "Item"), ("reference_loot_template", "Item"), ("gameobject_questitem", "ItemId")):
            for r in self.each(table):
                if r[column] not in items and not r.get("Reference"):
                    self.issue(table, r.get("entry", r.get("Entry", r.get("GameObjectEntry"))), "an item Retail does not know either", r[column])
                    r["_drop"] = True
                elif table == "npc_vendor" and r["ExtendedCost"] and r["ExtendedCost"] not in costs:
                    self.issue(table, r["entry"], "a currency cost Esteria's client does not have", r["ExtendedCost"])
                    r["_drop"] = True
            self.keep(table, lambda r: not r.get("_drop"))
        self.keep("trainer_spell", lambda r: r["SpellId"] in spells)
        for r in self.each("item_template"):
            r["ScriptName"] = ""
            for i in range(1, 6):
                if r[f"spellid_{i}"] > 0 and r[f"spellid_{i}"] not in spells:
                    self.issue("item", r["entry"], "an item spell Esteria's client does not have", r[f"spellid_{i}"])
                    r[f"spellid_{i}"] = r[f"spelltrigger_{i}"] = r[f"spellcharges_{i}"] = 0
            if r["itemset"] not in live.ids("ItemSet"):
                r["itemset"] = 0
            if r["lockid"] not in locks:
                r["lockid"] = 0

    def original_looks(self) -> None:
        """Retail's own displays for every creature TrinityCore knows: WHE put stock models where its client had none."""
        back = {b: a for a, b in self.ids.map.get("creature", {}).items()}
        rows = defaultdict(list)
        for r in self.each("creature_template_model"):
            rows[r["CreatureID"]].append(r)
        looks, stock_ids = retail_looks(), stock_displays()
        names = {r["entry"]: r["name"] for r in self.each("creature_template")}
        for entry, old in rows.items():
            found = looks.get(back.get(entry, entry)) or looks.get(names.get(entry))
            if found:
                rows[entry] = [defaults("creature_template_model") | dict(
                    CreatureID=entry, Idx=n, CreatureDisplayID=d if d in stock_ids else DISPLAY + d, DisplayScale=scale,
                    Probability=chance, _look=True, _region=self.name)
                    for n, (d, scale, chance) in enumerate(sorted(found, key=lambda f: -f[2])[:4])]  # the core allows four
        if rows:
            self.data["creature_template_model"] = [r for group in rows.values() for r in group]

    def graveyards(self) -> None:
        kept = []
        for r in self.each("game_graveyard"):
            to = self.place(r["x"], r["y"]) if r["Map"] == self.map else None
            if to:
                r["Map"], r["x"], r["y"], r["z"] = *to, r["z"] + self.shift[2]
                r["ID"] += DISPLAY  # Live gave some of Retail's numbers to its own graveyards
                r["Comment"] = f"{self.name} - {r['Comment'] or r['ID']}"
                kept.append(r)
        self.data["game_graveyard"] = kept

    def points_of_interest(self) -> None:
        """Quest map markers: each point follows its tile; a blob with a point outside the terrain is dropped."""
        blob = {}
        for r in self.each("quest_poi_points"):
            to = self.place(r["X"], r["Y"])
            key = (r["QuestID"], r["Idx1"])
            if not to or blob.setdefault(key, to[0]) != to[0]:
                blob[key] = None
                continue
            r["X"], r["Y"] = round(to[1]), round(to[2])
        self.keep("quest_poi", lambda r: r["MapID"] == self.map and blob.get((r["QuestID"], r["id"])))
        alive = {(r["QuestID"], r["id"]) for r in self.each("quest_poi")}
        self.keep("quest_poi_points", lambda r: (r["QuestID"], r["Idx1"]) in alive)
        for r in self.each("quest_poi"):
            r["MapID"], r["WorldMapAreaId"], r["Floor"] = blob[(r["QuestID"], r["id"])], 0, 0

    def run(self, same) -> None:
        self.same = same
        self.spawns()
        self.paths()
        self.graveyards()
        self.points_of_interest()
        self.scripts()
        self.rename(same)
        self.references()
        for table, rows in self.data.items():
            for r in rows:
                self.out.add(table, r)


@lru_cache(maxsize=None)
def stock_displays() -> set[int]:
    """Displays of the original 3.3.5 game: the same number is the same look in Retail."""
    added = set()
    for spec in REGIONS:
        db = sqlite3.connect(region_file("packs", spec["name"]))
        added |= {r[0] for r in db.execute("SELECT id FROM dbc_creaturedisplayinfo")}
    return {i for i in dbc_ids("CreatureDisplayInfo") if i < 33_000} - added


@lru_cache(maxsize=None)
def retail_looks() -> dict[int, list[tuple]]:
    import csv
    with (WORK / "db2" / "wago_CreatureDisplayInfo.csv").open(encoding="utf-8") as handle:
        known = {int(r["ID"]) for r in csv.DictReader(handle)}
    out = defaultdict(list)
    db = sqlite3.connect(WORK / "dumps" / "tdb_1210.sqlite")
    for entry, display, scale, chance in db.execute(
            "SELECT CreatureID,CreatureDisplayID,DisplayScale,Probability FROM creature_template_model ORDER BY CreatureID,Idx"):
        if display in known or display in stock_displays():
            out[entry].append((display, scale, chance))
    for entry, name in db.execute("SELECT entry,name FROM creature_template ORDER BY entry"):
        if entry in out:
            out.setdefault(name, out[entry])  # for creatures the donor gave a number of its own
    return dict(out)


@lru_cache(maxsize=None)
def stock_objects() -> set[int]:
    return {i for i in dbc_ids("GameObjectDisplayInfo") if i < 10_000}


@lru_cache(maxsize=None)
def retail_objects() -> dict[int, int]:
    import csv
    with (WORK / "db2" / "wago_GameObjectDisplayInfo.csv").open(encoding="utf-8") as handle:
        known = {int(r["ID"]) for r in csv.DictReader(handle) if int(r["FileDataID"])}
    db = sqlite3.connect(WORK / "dumps" / "tdb_1210.sqlite")
    return {entry: d for entry, d in db.execute("SELECT entry,displayId FROM gameobject_template") if d in known}


@lru_cache(maxsize=None)
def retail_factions() -> dict[int, tuple[int, int]]:
    import csv
    with (WORK / "db2" / "wago_FactionTemplate.csv").open(encoding="utf-8") as handle:
        return {int(r["ID"]): (int(r["FriendGroup"]), int(r["EnemyGroup"])) for r in csv.DictReader(handle)}


def faction(template: int, live: Live) -> int:
    """A newer expansion's faction as the plain one with the same stance: 14 hostile, 35 friendly, 7 neutral."""
    if template in live.ids("FactionTemplate"):
        return template
    friend, enemy = retail_factions().get(template, (0, 0))
    return 14 if enemy & 1 else 35 if friend & 7 else 7


def trigger_template() -> list[tuple[str, dict]]:
    base = defaults("creature_template") | dict(
        entry=TRIGGER, name="World Trigger", minlevel=80, maxlevel=80, faction=35, unit_class=1, type=10, AIName="SmartAI",
        unit_flags=0x2000000 | 0x200 | 0x100, flags_extra=0x80 | 0x2, speed_walk=1, speed_run=1.14286,
        HealthModifier=1, ManaModifier=1, ArmorModifier=1, DamageModifier=1, ExperienceModifier=1, BaseAttackTime=2000,
        RangeAttackTime=2000, _region="shared")
    model = defaults("creature_template_model") | dict(CreatureID=TRIGGER, Idx=0, CreatureDisplayID=11686, DisplayScale=1,
                                                       Probability=1, _region="shared")
    move = defaults("creature_template_movement") | dict(CreatureId=TRIGGER, Ground=0, Swim=0, Flight=1, Rooted=1, _region="shared")
    return [("creature_template", base), ("creature_template_model", model), ("creature_template_movement", move)]


GARRISON = {(23, 21), (31, 28)}


def main() -> None:
    live, out = Live(), Out()
    ids = IdMap(live)
    if TRIGGER in live.ids("creature"):
        raise SystemExit(f"creature {TRIGGER} is taken on Live")
    regions = [Region(spec, live, ids, out) for spec in REGIONS]
    same = {}
    for table, (kind, column, name) in IDENTITY.items():
        known = {}
        for region in regions:
            for r in region.each(table):
                if known.setdefault(r[column], r[name]) != r[name]:
                    raise SystemExit(f"{kind} {r[column]} is {known[r[column]]!r} and {r[name]!r}")
        # What is only referred to needs its number settled too, or it would mean some other record of Esteria's. Below 56000 both
        # games number alike; a different name there is a renamed record, not another one.
        named = {"item": {i: r["Display_lang"] for i, r in repair.retail_items().items()},
                 "creature": {i: r[0] for i, r in repair.retail_creatures().items()}}.get(kind, {})
        for region in regions:
            for other, columns in TABLES.items():
                refer = [c for c, k in columns.items() if k == kind] + ([f"RequiredNpcOrGo{i}" for i in range(1, 5)] if kind == "creature" and other == "quest_template" else [])
                for r in region.each(other) if named and refer else ():
                    for c in refer:
                        if r[c] >= 56_000 and r[c] in named and not (r.get("Reference") and c == "Item"):
                            known.setdefault(r[c], named[r[c]])
        same[kind] = ids.settle(table, {k: str(v) for k, v in known.items()})
    ids.save()
    for table, row in trigger_template():
        out.add(table, row)
    for region in regions:
        region.run(same)
        print(region.name, {t: len(region.each(t)) for t in ("creature", "gameobject", "quest_template", "waypoint_data")}, flush=True)
    repair.Repair(out, live, ids).run()
    out.save()
    print("remapped", {k: len(v) for k, v in ids.map.items()}, "used from Live", {k: len(v) for k, v in same.items()})
    for (kind, reason), n in Counter((i[1], i[3]) for i in out.issues).most_common():
        print(f"{n:>6} {kind}: {reason}")


if __name__ == "__main__":
    main()
