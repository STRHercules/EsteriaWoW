"""Read-only snapshot of Esteria's world database: schema.json (columns and keys) and live.sqlite (what IDs mean today).

  python snapshot.py            # reads housing_dev_world through the ac-database container; writes schema.json, live.sqlite

Every query runs in a READ ONLY transaction. Nothing is ever written to the database.
"""
import json
import os
import re
import sqlite3
import subprocess
from pathlib import Path

HERE = Path(__file__).resolve().parent
WORK = Path(os.environ.get("WORLD_POPULATION_WORK", r"D:\EsteriaWork\build"))
DATABASE = os.environ.get("WORLD_POPULATION_DB", "housing_dev_world")  # the live realm's world database
CONTAINER = "ac-database"
# table -> columns kept: enough to tell a free ID from a taken one, and the same record from a different one.
KEEP = {
    "creature_template": "entry,name,subname,minlevel,maxlevel,faction,npcflag,lootid,skinloot,pickpocketloot,gossip_menu_id,ScriptName",
    "creature_template_model": "CreatureID,Idx,CreatureDisplayID", "creature": "guid,id,map",
    "gameobject_template": "entry,type,displayId,name,Data1", "gameobject": "guid,id,map",
    "quest_template": "ID,LogTitle,QuestLevel,QuestSortID", "item_template": "entry,name,class,subclass,displayid,Quality,InventoryType,ItemLevel,RandomSuffix,RequiredLevel,armor,block,dmg_min1,dmg_max1,delay",
    "npc_text": "ID,text0_0", "gossip_menu": "MenuID,TextID", "gossip_menu_option": "MenuID,OptionID",
    "smart_scripts": "entryorguid,source_type,id", "waypoint_data": "id,point", "waypoints": "entry,pointid",
    "creature_loot_template": "Entry,Item", "gameobject_loot_template": "Entry,Item",
    "reference_loot_template": "Entry,Item", "skinning_loot_template": "Entry,Item",
    "pickpocketing_loot_template": "Entry,Item", "item_loot_template": "Entry,Item",
    "creature_queststarter": "id,quest", "creature_questender": "id,quest", "gameobject_queststarter": "id,quest",
    "gameobject_questender": "id,quest", "trainer": "Id", "game_graveyard": "ID,Map,x,y,z", "game_tele": "id,name",
    "creature_model_info": "DisplayID", "page_text": "ID", "pool_template": "entry", "seamless_ocean_boundary": "*",
    "areatrigger_scripts": "entry", "areatrigger_involvedrelation": "id,quest", "game_event": "eventEntry,description",
    "creaturedisplayinfo_dbc": "*", "creaturemodeldata_dbc": "*", "gameobjectdisplayinfo_dbc": "*",
    "factiontemplate_dbc": "*", "faction_dbc": "*", "item_dbc": "*", "spell_dbc": "ID,Name_Lang_enUS",
    "broadcast_text": "ID", "soundentries_dbc": "ID", "lock_dbc": "ID", "emotes_dbc": "ID", "vehicle_dbc": "ID",
    "itemextendedcost_dbc": "ID", "map_dbc": "ID,AreaTableID", "areatable_dbc": "ID", "questsort_dbc": "ID",
    "gameobject_questitem": "GameObjectEntry,Idx", "itemset_dbc": "ID", "chartitles_dbc": "ID", "spellfocusobject_dbc": "ID",
}


def region_file(stage: str, region: str) -> Path:
    return WORK / stage / (re.sub(r"\W+", "-", region.lower()) + ".sqlite")


def query(sql: str) -> list[list]:
    """Rows of one SELECT; values come back through JSON so that text, NULL and newlines survive."""
    run = subprocess.run(["docker", "exec", "-i", CONTAINER, "sh", "-c",
                          f'mysql -uroot -p"$MYSQL_ROOT_PASSWORD" --default-character-set=utf8mb4 -N -r --quick {DATABASE}'],
                         input=("SET SESSION TRANSACTION READ ONLY; START TRANSACTION; " + sql + "; ROLLBACK;").encode(),
                         capture_output=True)
    if run.returncode:
        raise RuntimeError(run.stderr.decode(errors="replace").replace("mysql: [Warning]", ""))
    return [json.loads(line) for line in run.stdout.decode("utf-8").split("\n") if line]


def main() -> None:
    schema: dict = {}
    for table, column, kind, key, default in query(
            "SELECT JSON_ARRAY(TABLE_NAME, COLUMN_NAME, COLUMN_TYPE, COLUMN_KEY, COLUMN_DEFAULT) FROM "
            f"information_schema.COLUMNS WHERE TABLE_SCHEMA='{DATABASE}' ORDER BY TABLE_NAME, ORDINAL_POSITION"):
        t = schema.setdefault(table, {"columns": {}, "key": []})
        t["columns"][column] = [kind, default]
        if key == "PRI":
            t["key"].append(column)
    (HERE / "schema.json").write_text(json.dumps(schema, indent=0, sort_keys=True) + "\n", encoding="utf-8")
    WORK.mkdir(parents=True, exist_ok=True)
    target = WORK / "live.sqlite"
    target.unlink(missing_ok=True)
    db = sqlite3.connect(target)
    for table, columns in KEEP.items():
        if table not in schema:
            print("not in Esteria:", table)
            continue
        names = list(schema[table]["columns"]) if columns == "*" else columns.split(",")
        rows = query(f"SELECT JSON_ARRAY({','.join(f'`{c}`' for c in names)}) FROM `{table}`")
        db.execute(f"CREATE TABLE `{table}` ({','.join(f'`{c}`' for c in names)})")
        db.executemany(f"INSERT INTO `{table}` VALUES ({','.join('?' * len(names))})", rows)
        db.execute(f"CREATE INDEX `i_{table}` ON `{table}` (`{names[0]}`)")
        print(f"{table}: {len(rows)}")
    db.commit()


if __name__ == "__main__":
    main()
