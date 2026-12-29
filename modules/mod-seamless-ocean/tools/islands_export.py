"""Everything that lives on the ten sea maps, from the live world database to ../data/sql/db-world/updates/islands/.

  python islands_export.py copy          # live world tables -> <copy> in the scratch database (one read-only snapshot)
  python islands_export.py export        # finds what the islands need, writes the SQL, the undo and report.json
  python islands_export.py check         # the written files against each other: no row twice, undo covers apply

Starts from the spawns, graveyards, teleports and borders on the sea maps and follows every reference (REFS) until
nothing new turns up. A row is written only when a database built from this repository's other SQL lacks it, so nothing
that exists is replaced; what the repository has with other values is counted in report.json ("differs"), not written.
The copy only decides which rows are needed: MySQL prints FLOAT with six digits, so the values themselves are read from
the live database again, in full precision. The live database is only read, in READ ONLY transactions.

Environment (container and database names; both servers are reached with `docker exec`):
  ISLANDS_LIVE     live server's MySQL container and world database, "container/database"
  ISLANDS_SCRATCH  scratch MySQL container; ISLANDS_BASE a world database in it made from this repository's SQL without
                   the islands folder (default repo_world); ISLANDS_COPY where `copy` writes (default live_world)
Both containers must hold their root password in MYSQL_ROOT_PASSWORD, as the official image does.
"""
from __future__ import annotations

import json
import os
import subprocess
import sys
from collections import Counter, defaultdict
from pathlib import Path

HERE = Path(__file__).resolve().parent
SQL = HERE.parent / "data" / "sql"
OUT, UNDO, REPORT = SQL / "db-world" / "updates" / "islands", SQL / "islands-undo", HERE / "islands_report.json"
LIVE, _, LIVE_DB = os.environ.get("ISLANDS_LIVE", "").partition("/")
SCRATCH = os.environ.get("ISLANDS_SCRATCH", "")
BASE, COPY = os.environ.get("ISLANDS_BASE", "repo_world"), os.environ.get("ISLANDS_COPY", "live_world")
SEAS = "1461,1462,1463,1464,1465,1466,1467,1468,1470,1471"
BATCH, FILE_LIMIT = 400, 40_000_000  # bytes a file may reach before the next one starts (GitHub warns at 50 MB)
# The importer sorts by file name and runs `updates` folders with the core's pending files: this prefix makes ours the last.
PREFIX = "zzzz_20261229_islands_"
HEALER_GUIDS = 9_842_000  # nine graveyard healers whose live numbers belong to other creatures in this repository

# Kinds whose own record decides: an ID the repository already has is stock and is not followed.
MAIN = {"creature": "creature_template", "gameobject": "gameobject_template", "item": "item_template",
    "quest": "quest_template"}
LOOT = {"Item": "item", "Reference": "refloot"}


def span(name: str, n: int, kind: str) -> dict[str, str]:
    return {f"{name}{i}": kind for i in range(1, n + 1)}


# table -> (columns that make a row belong to something needed, columns that name something else it needs)
TABLES: dict[str, tuple[dict[str, str], dict[str, str]]] = {
    "creature": ({"guid": "guid"}, {"id": "npc"}),
    "creature_addon": ({"guid": "guid"}, {"path_id": "path", "mount": "display"}),
    "creature_formations": ({"leaderGUID": "guid", "memberGUID": "guid"}, {}),
    "creature_movement_override": ({"SpawnId": "guid"}, {}),
    "creature_multispawn": ({"spawnId": "guid"}, {"entry": "npc"}),
    "linked_respawn": ({"guid": "guid"}, {}),
    "pool_creature": ({"guid": "guid"}, {"pool_entry": "pool"}),
    "game_event_creature": ({"guid": "guid"}, {"eventEntry": "event"}),
    "gameobject": ({"guid": "goguid"}, {"id": "object"}),
    "gameobject_addon": ({"guid": "goguid"}, {}),
    "pool_gameobject": ({"guid": "goguid"}, {"pool_entry": "pool"}),
    "game_event_gameobject": ({"guid": "goguid"}, {"eventEntry": "event"}),
    "game_event": ({"eventEntry": "event"}, {}),
    "pool_template": ({"entry": "pool"}, {}),
    "pool_pool": ({"pool_id": "pool"}, {"mother_pool": "pool"}),
    "pool_quest": ({"entry": "quest"}, {"pool_entry": "pool"}),
    "waypoint_data": ({"id": "path"}, {}),
    "waypoints": ({"entry": "wp"}, {}),
    "creature_template": ({"entry": "creature"}, {
        **span("difficulty_entry_", 3, "creature"), **span("KillCredit", 2, "creature"), "gossip_menu_id": "gossip",
        "lootid": "loot", "pickpocketloot": "pickloot", "skinloot": "skinloot", "VehicleId": "vehicle",
        "CreatureImmunitiesId": "immunity", "faction": "factiontemplate"}),
    "creature_template_addon": ({"entry": "creature"}, {"path_id": "path", "mount": "display"}),
    "creature_template_model": ({"CreatureID": "creature"}, {"CreatureDisplayID": "display"}),
    "creature_template_movement": ({"CreatureId": "creature"}, {}),
    "creature_template_resistance": ({"CreatureID": "creature"}, {}),
    "creature_template_spell": ({"CreatureID": "creature"}, {"Spell": "spell"}),
    "creature_equip_template": ({"CreatureID": "creature"}, span("ItemID", 3, "item")),
    "creature_text": ({"CreatureID": "creature"}, {"BroadcastTextId": "text", "Sound": "sound"}),
    "creature_text_options": ({"CreatureID": "creature"}, {"OptionSetID": "textset"}),
    "creature_text_option_sets": ({"SetID": "textset"}, {}),
    "creature_onkill_reputation": ({"creature_id": "creature"}, {}),
    "creature_questitem": ({"CreatureEntry": "creature"}, {"ItemId": "item"}),
    "creature_summon_groups": ({"summonerId": "creature"}, {"entry": "creature"}),
    "creature_immunities": ({"ID": "immunity"}, {}),
    "vehicle_template_accessory": ({"entry": "creature"}, {"accessory_entry": "creature"}),
    "npc_spellclick_spells": ({"npc_entry": "creature"}, {"spell_id": "spell"}),
    "creature_model_info": ({"DisplayID": "display"}, {"DisplayID_Other_Gender": "display"}),
    "creaturedisplayinfo_dbc": ({"ID": "display"}, {"ModelID": "model", "ExtendedDisplayInfoID": "extra"}),
    "creaturedisplayinfoextra_dbc": ({"ID": "extra"}, {}),
    "creaturemodeldata_dbc": ({"ID": "model"}, {}),
    "vehicle_dbc": ({"ID": "vehicle"}, span("SeatID_", 8, "seat")),
    "vehicleseat_dbc": ({"ID": "seat"}, {}),
    "vehicle_seat_addon": ({"SeatEntry": "seat"}, {}),
    "gameobject_template": ({"entry": "gameobject"}, {"displayId": "godisplay"}),  # Data columns: OBJECT_DATA
    "gameobject_template_addon": ({"entry": "gameobject"}, {}),
    "gameobject_questitem": ({"GameObjectEntry": "gameobject"}, {"ItemId": "item"}),
    "gameobject_summon_groups": ({"summonerId": "gameobject"}, {"entry": "gameobject"}),
    "gameobjectdisplayinfo_dbc": ({"ID": "godisplay"}, {}),
    "lock_dbc": ({"ID": "lock"}, {}),
    "creature_loot_template": ({"Entry": "loot"}, LOOT), "pickpocketing_loot_template": ({"Entry": "pickloot"}, LOOT),
    "skinning_loot_template": ({"Entry": "skinloot"}, LOOT), "gameobject_loot_template": ({"Entry": "goloot"}, LOOT),
    "reference_loot_template": ({"Entry": "refloot"}, LOOT), "item_loot_template": ({"Entry": "item"}, LOOT),
    "disenchant_loot_template": ({"Entry": "deloot"}, LOOT), "mail_loot_template": ({"Entry": "mailloot"}, LOOT),
    "spell_loot_template": ({"Entry": "spell"}, LOOT),
    "item_template": ({"entry": "item"}, {
        "displayid": "itemdisplay", **span("spellid_", 5, "spell"), "startquest": "quest", "PageText": "page",
        "itemset": "itemset", "ScalingStatDistribution": "scaling", "DisenchantID": "deloot", "lockid": "lock",
        "RandomProperty": "ench", "RandomSuffix": "ench"}),
    "item_dbc": ({"ID": "item"}, {}), "itemdisplayinfo_dbc": ({"ID": "itemdisplay"}, {}),
    "itemset_dbc": ({"ID": "itemset"}, {**span("ItemID_", 17, "item"), **span("SetSpellID_", 8, "spell")}),
    "itemextendedcost_dbc": ({"ID": "cost"}, span("ItemID_", 5, "item")),
    "item_enchantment_template": ({"entry": "ench"}, {}), "scalingstatdistribution_dbc": ({"ID": "scaling"}, {}),
    "page_text": ({"ID": "page"}, {"NextPageID": "page"}),
    "gossip_menu": ({"MenuID": "gossip"}, {"TextID": "npctext"}),
    "gossip_menu_option": ({"MenuID": "gossip"}, {"ActionMenuID": "gossip", "ActionPoiID": "poi",
                                                  "OptionBroadcastTextID": "text", "BoxBroadcastTextID": "text"}),
    "npc_text": ({"ID": "npctext"}, {f"BroadcastTextID{i}": "text" for i in range(8)}),
    "broadcast_text": ({"ID": "text"}, {}), "points_of_interest": ({"ID": "poi"}, {}),
    "npc_vendor": ({"entry": "creature"}, {"item": "item", "ExtendedCost": "cost"}),
    "creature_default_trainer": ({"CreatureId": "creature"}, {"TrainerId": "trainer"}),
    "trainer": ({"Id": "trainer"}, {}), "trainer_spell": ({"TrainerId": "trainer"}, {"SpellId": "spell"}),
    "npc_trainer": ({"ID": "creature"}, {"SpellID": "spell"}),
    "quest_template": ({"ID": "quest"}, {
        "RewardNextQuest": "quest", "StartItem": "item", "RewardDisplaySpell": "spell", "RewardSpell": "spell",
        **span("RewardItem", 4, "item"), **span("ItemDrop", 4, "item"), **span("RewardChoiceItemID", 6, "item"),
        **span("RequiredItemId", 6, "item"), **span("RequiredNpcOrGo", 4, "npcorgo"), "QuestSortID": "area"}),
    "quest_template_addon": ({"ID": "quest"}, {"SourceSpellID": "spell", "PrevQuestID": "absquest",
    "NextQuestID": "absquest",
                                               "BreadcrumbForQuestId": "absquest", "RewardMailTemplateID": "mailloot"}),
    **{t: ({"ID": "quest"}, {}) for t in ("quest_offer_reward", "quest_request_items", "quest_details")},
    "quest_mail_sender": ({"QuestId": "quest"}, {"RewardMailSenderEntry": "creature"}),
    "quest_poi": ({"QuestID": "quest"}, {}), "quest_poi_points": ({"QuestID": "quest"}, {}),
    "creature_queststarter": ({"id": "npc", "quest": "quest"}, {"id": "creature", "quest": "quest"}),
    "creature_questender": ({"id": "npc", "quest": "quest"}, {"id": "creature", "quest": "quest"}),
    "gameobject_queststarter": ({"id": "object", "quest": "quest"}, {"id": "gameobject", "quest": "quest"}),
    "gameobject_questender": ({"id": "object", "quest": "quest"}, {"id": "gameobject", "quest": "quest"}),
    "smart_scripts": ({}, {}), "conditions": ({}, {}), "disables": ({}, {}), "quest_greeting": ({}, {}),  # special()
    "areatrigger": ({"entry": "trigger"}, {}), "areatrigger_scripts": ({"entry": "trigger"}, {}),
    "areatrigger_tavern": ({"id": "trigger"}, {}), "areatrigger_teleport": ({"ID": "trigger"}, {}),
    "areatrigger_involvedrelation": ({"id": "trigger", "quest": "quest"}, {"quest": "quest"}),
    "game_graveyard": ({"ID": "graveyard"}, {}), "graveyard_zone": ({"ID": "graveyard"}, {"GhostZone": "area"}),
    "game_tele": ({"id": "tele"}, {}), "spell_target_position": ({"ID": "spell"}, {}),
    "seamless_ocean_boundary": ({"map": "sea"}, {}),
    "map_dbc": ({"ID": "sea"}, {"AreaTableID": "area"}), "mapdifficulty_dbc": ({"MapID": "sea"}, {}),
    "areatable_dbc": ({"ID": "area", "ContinentID": "sea"}, {"ParentAreaID": "area"}),
    "worldmaparea_dbc": ({"MapID": "sea"}, {}),
    "spell_dbc": ({"ID": "spell"}, {**{f"EffectTriggerSpell_{i}": "spell" for i in (1, 2, 3)}}),
    "spell_script_names": ({"spell_id": "spell"}, {}), "spell_bonus_data": ({"entry": "spell"}, {}),
    "spell_custom_attr": ({"spell_id": "spell"}, {}), "spell_proc": ({"SpellId": "spell"}, {}),
    "factiontemplate_dbc": ({"ID": "factiontemplate"}, {"Faction": "faction"}), "faction_dbc": ({"ID": "faction"}, {}),
    "soundentries_dbc": ({"ID": "sound"}, {}), "roaming_boss": ({"entry": "creature"}, {}),
}
# gameobject type -> its Data columns that name something (GameObjectData.h)
OBJECT_DATA = {
    0: {1: "lock"}, 1: {1: "lock"}, 2: {0: "lock", 3: "gossip"}, 3: {0: "lock", 1: "goloot", 7: "gameobject",
        8: "quest"},
    5: {5: "quest"}, 6: {0: "lock", 3: "spell"}, 8: {2: "gameobject", 4: "quest"}, 9: {0: "page"},
    10: {0: "lock", 1: "quest", 7: "page", 10: "spell", 12: "gameobject", 19: "gossip"}, 13: {0: "lock"},
    18: {1: "spell"}, 22: {0: "spell"}, 25: {1: "goloot"}, 30: {2: "spell"}}
# SmartAI action -> parameter -> kind (SmartScriptMgr.h)
ACTION = {
    3: {1: "creature", 2: "display"}, 4: {1: "sound"}, 6: {1: "quest"}, 7: {1: "quest"}, 11: {1: "spell"},
    12: {1: "creature"}, 15: {1: "quest"}, 16: {1: "quest"}, 26: {1: "quest"}, 28: {1: "spell"}, 33: {1: "creature"},
    36: {1: "creature"}, 43: {1: "creature", 2: "display"}, 50: {1: "gameobject"}, 52: {1: "absquest"},
    53: {2: "wp", 4: "quest"}, 56: {1: "item"}, 57: {1: "item"}, 75: {1: "spell"}, 80: {1: "list"},
    85: {1: "spell"}, 86: {1: "spell"}, 87: {i: "list" for i in range(1, 7)}, 98: {1: "gossip", 2: "npctext"},
    113: {i: "path" for i in range(1, 7)},
    134: {1: "spell"}, 218: {1: "spell"}, 219: {1: "creature"}, 221: {1: "creature"}, 228: {1: "creature"},
        232: {1: "path"},
    233: {1: "path", 2: "path"}}
EVENT = {8: {1: "spell"}, 19: {1: "quest"}, 20: {1: "quest"}, 23: {1: "spell"}, 24: {1: "spell"}, 62: {1: "gossip"}}
# condition source -> (column, kind) that ties it to its owner; condition type -> kind of ConditionValue1
CONDITION_OWNER = {
    1: ("g", "loot"), 2: ("g", "deloot"), 4: ("g", "goloot"), 5: ("g", "item"), 6: ("g", "mailloot"), 8: ("g",
        "pickloot"),
    10: ("g", "refloot"), 11: ("g", "skinloot"), 13: ("e", "spell"), 14: ("g", "gossip"), 15: ("g", "gossip"),
    16: ("e", "creature"), 17: ("e", "spell"), 18: ("g", "creature"), 19: ("e", "quest"), 20: ("e", "quest"),
    21: ("g", "creature"), 23: ("g", "creature"), 24: ("e", "spell")}
CONDITION_VALUE = {1: "spell", 2: "item", 3: "item", 8: "quest", 9: "quest", 14: "quest", 25: "spell", 28: "quest",
                   29: "creature", 30: "gameobject", 43: "quest", 47: "quest", 48: "quest"}
SMART_OWNER = {1: "gameobject", 2: "trigger", 9: "list"}
WHOLE = ("smart_scripts", "conditions", "disables", "quest_greeting",
    "gameobject_template")  # tables special() reads whole
# What the islands change in rows and columns that exist already: (file, apply, undo).
FOUNDATION = (
    "00_foundation",
    "-- Zone numbers of the Retail lands do not fit 16 bits (QuestDef.cpp reads 32).\n"
    "ALTER TABLE `quest_template` MODIFY `QuestSortID` INT NOT NULL DEFAULT 0;\n"
    "-- The seas belong to the zone The Great Sea, so that the nearest graveyard is found.\n"
    f"UPDATE `map_dbc` SET `AreaTableID` = 214 WHERE `ID` IN ({SEAS}) AND `AreaTableID` = 0;\n",
    f"UPDATE `map_dbc` SET `AreaTableID` = 0 WHERE `ID` IN ({SEAS}) AND `AreaTableID` = 214;\n"
    "-- Refused, and harmless, while other quests with such a zone number remain.\n"
    "ALTER TABLE `quest_template` MODIFY `QuestSortID` SMALLINT NOT NULL DEFAULT 0;\n")
# Files, in the order they load: what is referred to comes first.
FILES = [
    ("01_displays", "creaturemodeldata_dbc creaturedisplayinfoextra_dbc creaturedisplayinfo_dbc creature_model_info "
     "gameobjectdisplayinfo_dbc itemdisplayinfo_dbc soundentries_dbc vehicleseat_dbc vehicle_seat_addon vehicle_dbc"),
    ("02_rules",
        "faction_dbc factiontemplate_dbc areatable_dbc map_dbc mapdifficulty_dbc worldmaparea_dbc lock_dbc spell_dbc "
     "spell_script_names spell_bonus_data spell_custom_attr spell_proc spell_loot_template spell_target_position "
     "scalingstatdistribution_dbc itemset_dbc itemextendedcost_dbc item_enchantment_template creature_immunities "
     "seamless_ocean_boundary game_graveyard graveyard_zone game_tele areatrigger areatrigger_scripts areatrigger_tavern "
     "areatrigger_teleport game_event"),
    ("03_items", "item_dbc item_template page_text"),
    ("04_creatures", "creature_template creature_template_addon creature_template_model creature_template_movement "
     "creature_template_resistance creature_template_spell creature_equip_template creature_onkill_reputation creature_questitem "
     "creature_summon_groups vehicle_template_accessory npc_spellclick_spells roaming_boss"),
    ("05_objects", "gameobject_template gameobject_template_addon gameobject_questitem gameobject_summon_groups"),
    ("06_loot", "reference_loot_template creature_loot_template pickpocketing_loot_template skinning_loot_template "
     "gameobject_loot_template item_loot_template disenchant_loot_template mail_loot_template"),
    ("07_talk_and_trade", "broadcast_text npc_text points_of_interest gossip_menu gossip_menu_option creature_text "
     "creature_text_option_sets creature_text_options trainer trainer_spell creature_default_trainer npc_trainer npc_vendor"),
    ("08_quests",
        "quest_template quest_template_addon quest_offer_reward quest_request_items quest_details quest_mail_sender "
     "quest_greeting quest_poi quest_poi_points creature_queststarter creature_questender gameobject_queststarter "
     "gameobject_questender areatrigger_involvedrelation disables"),
    ("09_scripts", "waypoints waypoint_data smart_scripts conditions"),
    ("10_creature_spawns", "pool_template pool_pool pool_quest creature creature_addon creature_formations "
     "creature_movement_override creature_multispawn linked_respawn pool_creature game_event_creature"),
    ("11_object_spawns", "gameobject gameobject_addon pool_gameobject game_event_gameobject"),
]
assert sorted(t for _, ts in FILES for t in ts.split()) == sorted(TABLES), \
    sorted({t for _, ts in FILES for t in ts.split()} ^ set(TABLES))


def mysql(container: str, database: str, sql: str):
    """Lines of one read-only query. The password stays inside the container."""
    run = subprocess.Popen(["docker", "exec", "-i", container, "sh", "-c",
                            f'MYSQL_PWD="$MYSQL_ROOT_PASSWORD" mysql -uroot --default-character-set=utf8mb4 -N -r --quick {database}'],
                           stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    run.stdin.write(("SET SESSION group_concat_max_len=1000000; START TRANSACTION READ ONLY; " + sql + "; ROLLBACK;").encode())
    run.stdin.close()
    for line in run.stdout:
        yield line.decode("utf-8").rstrip("\n")
    if run.wait():
        raise SystemExit(run.stderr.read().decode(errors="replace")[:1000])


def rows(container: str, database: str, sql: str):
    return map(json.loads, mysql(container, database, sql))


def schema(container: str, database: str) -> tuple[dict, dict]:
    columns, keys = defaultdict(dict), defaultdict(list)
    for t, c, kind in rows(container, database,
        "SELECT JSON_ARRAY(TABLE_NAME,COLUMN_NAME,COLUMN_TYPE) FROM information_schema.COLUMNS "
                           f"WHERE TABLE_SCHEMA='{database}' ORDER BY TABLE_NAME,ORDINAL_POSITION"):
        columns[t][c] = kind
    for t, c in rows(container, database,
        "SELECT JSON_ARRAY(TABLE_NAME,COLUMN_NAME) FROM information_schema.STATISTICS "
                     f"WHERE TABLE_SCHEMA='{database}' AND INDEX_NAME='PRIMARY' ORDER BY TABLE_NAME,SEQ_IN_INDEX"):
        keys[t].append(c)
    return columns, {t: keys.get(t) or list(columns[t]) for t in columns}


def copy() -> None:
    """Six-digit floats are fine here: this copy only decides which rows are needed."""
    tables = " ".join(TABLES)
    quoted = 'MYSQL_PWD="$MYSQL_ROOT_PASSWORD"'
    subprocess.run(["docker", "exec", SCRATCH, "sh", "-c",
        f"{quoted} mysql -uroot -e 'DROP DATABASE IF EXISTS {COPY}; CREATE DATABASE "
                    f"{COPY} DEFAULT CHARACTER SET utf8mb4 COLLATE utf8mb4_unicode_ci'"], check=True)
    dump = subprocess.Popen(["docker", "exec", LIVE, "sh", "-c",
        f"{quoted} mysqldump -uroot --single-transaction --quick --skip-lock-tables "
                             f"--no-tablespaces --set-gtid-purged=OFF --skip-triggers {LIVE_DB} {tables}"],
                                 stdout=subprocess.PIPE)
    subprocess.run(["docker", "exec", "-i", SCRATCH, "sh", "-c",
        f"{quoted} mysql -uroot --max-allowed-packet=1G {COPY}"],
                   stdin=dump.stdout, check=True)
    if dump.wait():
        raise SystemExit("mysqldump failed")


class Closure:
    def __init__(self):
        self.columns, self.keys = schema(SCRATCH, COPY)
        self.base_columns, base_keys = schema(SCRATCH, BASE)
        self.want: dict[str, set] = defaultdict(set)      # kind -> IDs to carry
        self.todo: list[tuple[str, int]] = []
        self.new: dict[str, list[dict]] = {}              # table -> rows the repository lacks (needed columns only)
        self.owned: dict[tuple, list] = defaultdict(list)  # (kind, ID) -> its rows
        self.picked: dict[str, set[int]] = defaultdict(set)
        self.missing: dict[str, set] = defaultdict(set)
        self.stock = {k: {r[0] for r in rows(SCRATCH, BASE, f"SELECT JSON_ARRAY(`{self.keys[t][0]}`) FROM `{t}`")}
            for k, t in MAIN.items()}
        for table in TABLES:
            self.load(table)
        self.have = {k: {r[self.keys[t][0]] for r in self.new[t]} for k, t in MAIN.items()}

    def load(self, table: str) -> None:
        own, refs = TABLES[table]
        key = self.keys[table]
        need = list(self.columns[table]) if table in WHOLE else list(dict.fromkeys([*key, *own, *refs]))
        if table in self.base_columns:
            join = " AND ".join(f"b.`{c}` <=> a.`{c}`" for c in key)
            sql = (f"FROM {COPY}.`{table}` a WHERE NOT EXISTS (SELECT 1 FROM {BASE}.`{table}` b WHERE {join})")
        else:
            sql = f"FROM {COPY}.`{table}` a"
        self.new[table] = [dict(zip(need, r)) for r in rows(SCRATCH, COPY, f"SELECT JSON_ARRAY({','.join(f'a.`{c}`'
            for c in need)}) {sql}")]
        for i, r in enumerate(self.new[table]):
            for column, kind in own.items():
                self.owned[kind, r[column]].append((table, i))
            for kind, ident in self.special_owner(table, r):
                self.owned[kind, ident].append((table, i))

    @staticmethod
    def special_owner(table: str, r: dict):
        if table == "smart_scripts":
            e, s = r["entryorguid"], r["source_type"]
            if s in (0, 1) and e < 0:
                yield ("guid" if s == 0 else "goguid"), -e
            elif s == 0:
                yield "creature", e
            elif s in SMART_OWNER:
                yield SMART_OWNER[s], e
        elif table == "conditions":
            s = r["SourceTypeOrReferenceId"]
            if s < 0:
                yield "conditionref", s
            elif s == 22:  # a SmartAI row: SourceEntry owner, SourceId its source type
                yield from Closure.special_owner("smart_scripts", {"entryorguid": r["SourceEntry"],
                    "source_type": r["SourceId"]})
            elif s in CONDITION_OWNER:
                column, kind = CONDITION_OWNER[s]
                yield kind, r["SourceGroup" if column == "g" else "SourceEntry"]
        elif table == "disables":
            kind = {0: "spell", 1: "quest", 2: "sea"}.get(r["sourceType"])
            if kind:
                yield kind, r["entry"]
        elif table == "quest_greeting":
            yield ("gameobject" if r["type"] else "creature"), r["ID"]

    @staticmethod
    def special_refs(table: str, r: dict):
        if table == "gameobject_template":
            for i, kind in OBJECT_DATA.get(r["type"], {}).items():
                yield kind, r[f"Data{i}"]
        elif table == "smart_scripts":
            for i, kind in ACTION.get(r["action_type"], {}).items():
                yield kind, r[f"action_param{i}"]
            for i, kind in EVENT.get(r["event_type"], {}).items():
                yield kind, r[f"event_param{i}"]
            if r["action_type"] == 88:
                for ident in range(r["action_param1"], r["action_param2"] + 1):
                    yield "list", ident
        elif table == "conditions":
            c = r["ConditionTypeOrReference"]
            if c < 0:
                yield "conditionref", c
            elif c in CONDITION_VALUE:
                yield CONDITION_VALUE[c], r["ConditionValue1"]

    def add(self, kind: str, ident, by: str) -> None:
        if not ident:
            return
        if kind == "npcorgo":
            return self.add("creature" if ident > 0 else "gameobject", abs(ident), by)
        if kind == "absquest":
            return self.add("quest", abs(ident), by)
        if kind == "npc":
            self.add("creature", ident, by)
        if kind == "object":
            self.add("gameobject", ident, by)
        if kind in MAIN and ident not in self.have[kind]:
            if ident not in self.stock[kind]:
                self.missing[kind].add((ident, by))
            return
        if kind == "event":
            ident = abs(ident)
        if ident not in self.want[kind]:
            self.want[kind].add(ident)
            self.todo.append((kind, ident))

    def walk(self) -> None:
        while self.todo:
            for table, i in self.owned.get(self.todo.pop(), ()):
                if i in self.picked[table]:
                    continue
                self.picked[table].add(i)
                r = self.new[table][i]
                for column, kind in TABLES[table][1].items():
                    self.add(kind, r[column], table)
                for kind, ident in self.special_refs(table, r):
                    self.add(kind, ident, table)

    def seed(self) -> None:
        def ids(sql):
            return [r[0] for r in rows(SCRATCH, COPY, sql)]
        for sea in SEAS.split(","):
            self.add("sea", int(sea), "seed")
        for kind, sql in {
            "guid": f"SELECT JSON_ARRAY(guid) FROM creature WHERE map IN ({SEAS})",
            "goguid": f"SELECT JSON_ARRAY(guid) FROM gameobject WHERE map IN ({SEAS})",
            "npc": f"SELECT DISTINCT JSON_ARRAY(id) FROM creature WHERE map IN ({SEAS})",
            "object": f"SELECT DISTINCT JSON_ARRAY(id) FROM gameobject WHERE map IN ({SEAS})",
            "graveyard": f"SELECT JSON_ARRAY(ID) FROM game_graveyard WHERE Map IN ({SEAS})",
            "tele": f"SELECT JSON_ARRAY(id) FROM game_tele WHERE map IN ({SEAS})",
            "trigger": f"SELECT JSON_ARRAY(entry) FROM areatrigger WHERE map IN ({SEAS}) UNION "
                       f"SELECT JSON_ARRAY(ID) FROM areatrigger_teleport WHERE target_map IN ({SEAS})",
            "spell": f"SELECT DISTINCT JSON_ARRAY(ID) FROM spell_target_position WHERE MapID IN ({SEAS})",
        }.items():
            for ident in ids(sql):
                self.add(kind, ident, "seed")

    def differs(self) -> dict[str, list]:
        """Needed rows the repository has under the same key with other values. Never written."""
        out = {}
        for table, (own, _refs) in TABLES.items():
            if not own or table not in self.base_columns:
                continue
            shared = [c for c in self.columns[table] if c in self.base_columns[table] and c != "VerifiedBuild"]
            key = self.keys[table]
            line = lambda a: "CONCAT_WS('|'," + ",".join(f"IFNULL({a}.`{c}`,'~')" for c in shared) + ")"  # noqa: E731
            cols = list(dict.fromkeys([*key, *own]))
            found = [dict(zip(cols, r)) for r in rows(
                SCRATCH, COPY, f"SELECT JSON_ARRAY({','.join(f'a.`{c}`'
                    for c in cols)}) FROM {COPY}.`{table}` a JOIN {BASE}.`{table}` b "
                f"ON {' AND '.join(f'a.`{c}`=b.`{c}`' for c in key)} WHERE BINARY {line('a')} <> BINARY {line('b')}")]
            hit = [[r[c] for c in key] for r in found if any(r[c] in self.want[k] for c, k in own.items())]
            if hit:
                out[table] = sorted(hit)
        return out


def literal(value) -> str:
    if value is None:
        return "NULL"
    if isinstance(value, float):
        return format(value, ".9g")
    if isinstance(value, int):
        return str(value)
    return "'" + str(value).translate({0: "\\0", 10: "\\n", 13: "\\r", 26: "\\Z", 39: "\\'", 92: "\\\\"}) + "'"


def exact(table: str, columns: list[str], key: list[str], wanted: set[tuple]) -> list[list]:
    """The picked rows from the live database, in full precision."""
    first = sorted({k[0] for k in wanted})
    at, out = [columns.index(c) for c in key], []
    for part in (first[i:i + 20000] for i in range(0, len(first), 20000)):
        for r in rows(LIVE, LIVE_DB, f"SELECT JSON_ARRAY({','.join(f'`{c}`'
            for c in columns)}) FROM `{table}` WHERE `{key[0]}` IN "
                      f"({','.join(map(literal, part))})"):
            if tuple(r[i] for i in at) in wanted:
                out.append(r)
    if len(out) != len(wanted):
        raise SystemExit(f"{table}: {len(wanted)} rows needed, {len(out)} on live now: it changed, run copy again")
    return sorted(out, key=lambda r: [(isinstance(r[i], str), r[i]) for i in at])


def runs(ids: list[int]) -> list[tuple[int, int]]:
    out = []
    for i in ids:
        if out and i == out[-1][1] + 1:
            out[-1][1] = i
        else:
            out.append([i, i])
    return [tuple(x) for x in out]


def blocks(ids: list[int], gap: int = 20_000) -> list[list[int]]:
    """ID ranges for people: [first, last, how many], split where more than `gap` numbers are unused."""
    out = []
    for i in ids:
        if out and i - out[-1][1] <= gap:
            out[-1][1], out[-1][2] = i, out[-1][2] + 1
        else:
            out.append([i, i, 1])
    return out


def undo_sql(table: str, key: list[str], data: list[tuple]) -> str:
    """Deletes exactly these keys. Neighbouring numbers become ranges: every number inside a range is ours."""
    if len(key) == 1 and all(isinstance(k[0], int) for k in data):
        parts = [f"`{key[0]}` BETWEEN {a} AND {b}" if b > a else f"`{key[0]}` = {a}" for a, b in runs(sorted(k[0]
            for k in data))]
        return "".join(f"DELETE FROM `{table}` WHERE " + " OR ".join(parts[i:i + 200]) + ";\n" for i in range(0,
            len(parts), 200))
    out, order = [], "(" + ",".join(f"`{c}`" for c in key) + ")"
    flat = sorted(data, key=lambda k: [(isinstance(v, str), v) for v in k])
    for i in range(0, len(flat), BATCH):
        out.append(f"DELETE FROM `{table}` WHERE {order} IN (" + ",".join("(" + ",".join(map(literal, k)) + ")"
            for k in flat[i:i + BATCH]) + ");\n")
    return "".join(out)


def export() -> None:
    c = Closure()
    c.seed()
    c.walk()
    # Healers whose numbers another creature has in this repository: same creatures, new numbers.
    base_guids = {g: i for g, i in rows(SCRATCH, BASE, "SELECT JSON_ARRAY(guid,id) FROM creature")}
    moved = [r for r in rows(SCRATCH, COPY, f"SELECT JSON_ARRAY(guid,id) FROM creature WHERE map IN ({SEAS})")
             if r[0] in base_guids and base_guids[r[0]] != r[1]]
    taken = set(base_guids) | {r[0] for r in rows(SCRATCH, COPY, "SELECT JSON_ARRAY(guid) FROM creature")}
    renumber = {g: HEALER_GUIDS + n for n, (g, _i) in enumerate(sorted(moved))}
    assert not set(renumber.values()) & taken, "HEALER_GUIDS is in use"
    assert not any(r["guid"] in renumber for r in c.new["creature_addon"]), "a renumbered spawn has an addon"

    for folder in (OUT, UNDO):
        folder.mkdir(parents=True, exist_ok=True)
        for old in folder.glob(PREFIX + "*.sql"):
            old.unlink()
    counts, ranges, written = {}, {}, []
    schema_differs = {f"{t}.{x}": [kind, c.base_columns[t].get(x)] for t in TABLES if t in c.base_columns
                      for x, kind in c.columns[t].items() if kind != c.base_columns[t].get(x)}

    def save(name: str, text: str, undo: str) -> None:
        for path, note, body in ((OUT / f"{name}.sql", "adds", text), (UNDO / f"{name}_undo.sql", "takes out again",
            undo)):
            path.write_text(f"-- Generated by tools/islands_export.py: {note} what the sea maps' islands need. Do not edit; see "
                            f"ISLANDS_DATA.md.\nSTART TRANSACTION;\n{body}COMMIT;\n", encoding="utf-8", newline="\n")
        written.append(name)

    save(PREFIX + FOUNDATION[0], *FOUNDATION[1:])
    for stem, tables in FILES:
        text, undo, size, part = [], [], 0, 0

        def flush():
            nonlocal text, undo, size, part
            if not text:
                return
            save(PREFIX + stem + (f"_{part + 1}" if part or size > FILE_LIMIT else ""), "".join(text),
                "".join(undo[::-1]))
            text, undo, size, part = [], [], 0, part + 1

        for table in tables.split():
            key, columns = c.keys[table], list(c.columns[table])
            wanted = {tuple(c.new[table][i][k] for k in key) for i in c.picked[table]}
            if table == "creature":
                wanted |= {(g,) for g in renumber}
            if not wanted:
                continue
            data = exact(table, columns, key, wanted)
            if table == "creature":
                for r in data:
                    r[0] = renumber.get(r[0], r[0])
                data.sort(key=lambda r: r[0])
            counts[table] = len(data)
            ident = next((i for i, k in enumerate(columns) if k == key[0]), 0)
            if isinstance(data[0][ident], int):
                ranges[table] = blocks(sorted({r[ident] for r in data}))
            at = [columns.index(k) for k in key]
            head = f"INSERT INTO `{table}` ({','.join(f'`{k}`' for k in columns)}) VALUES\n"
            for i in range(0, len(data), 10_000):  # a step small enough to end a file between two
                step = data[i:i + 10_000]
                body = "".join(head + ",\n".join("(" + ",".join(map(literal, r)) + ")"
                    for r in step[j:j + BATCH]) + ";\n"
                               for j in range(0, len(step), BATCH))
                if size + len(body) > FILE_LIMIT and text:
                    size = FILE_LIMIT + 1
                    flush()
                text.append(body)
                undo.append(undo_sql(table, key, [tuple(r[k] for k in at) for r in step]))
                size += len(body)
        flush()
    differs = c.differs()
    REPORT.write_text(json.dumps({
        "rows": counts, "id_ranges": ranges, "files": written, "renumbered_creature_guids": renumber,
        "schema_differs_live_repository": schema_differs,
        "differs": {t: {"rows": len(v), "first": v[:20]} for t, v in differs.items()},
        "missing": {k: {"ids": len({i for i, _ in v}), "by": dict(Counter(b for _i, b in v)), "first": sorted({i for i,
        _ in v})[:40]}
                    for k, v in c.missing.items()},
        "new_but_not_needed": {t: len(c.new[t]) - len(c.picked[t]) for t in TABLES if len(c.new[t]) > len(c.picked[t])},
    }, indent=1) + "\n", encoding="utf-8", newline="\n")
    print(json.dumps(counts, indent=1))
    print(sum(counts.values()), "rows in", len(written), "files; missing", {k: len(v) for k, v in c.missing.items()})


def check() -> None:
    """Self-check of helpers and of the written folder."""
    assert runs([1, 2, 3, 7, 9, 10]) == [(1, 3), (7, 7), (9, 10)]
    assert undo_sql("t", ["a"], [(1,), (2,), (5,)]) == "DELETE FROM `t` WHERE `a` BETWEEN 1 AND 2 OR `a` = 5;\n"
    assert literal("a'\\\n") == "'a\\'\\\\\\n'" and literal(None) == "NULL" and literal(1.2000000476837158) == "1.20000005"
    names = sorted(p.stem for p in OUT.glob("*.sql"))
    assert names and names == sorted(json.loads(REPORT.read_text())["files"]), "files and report disagree"
    assert names == sorted(p.stem.removesuffix("_undo") for p in UNDO.glob("*.sql")), "an apply file without its undo"
    for p in [*OUT.glob("*.sql"), *UNDO.glob("*.sql")]:
        assert p.stat().st_size < 50_000_000, f"{p.name} is too big for GitHub"
        if FOUNDATION[0] in p.name:
            continue
        verbs = {line.split()[0] for line in p.open(encoding="utf-8") if line[:1].isupper()}
        assert verbs <= ({"INSERT", "START", "COMMIT;"} if p.parent == OUT else {"DELETE", "START",
            "COMMIT;"}), (p.name, verbs)
    print("ok:", len(names), "files")


if __name__ == "__main__":
    if len(sys.argv) != 2 or sys.argv[1] not in ("copy", "export", "check"):
        raise SystemExit(__doc__)
    if sys.argv[1] != "check" and not (LIVE and LIVE_DB and SCRATCH):
        raise SystemExit("Set ISLANDS_LIVE and ISLANDS_SCRATCH")
    globals()[sys.argv[1]]()
