"""Where the imported content belongs: quest markers on Esteria's own zone maps, quest zones and graveyards.

  python zones.py      # after transform.py; also writes <work>/sql_approval/

The client already has every place's zones as Retail area + 100000 with their maps (mod-seamless-ocean make_place_maps.py;
copies of its tables are in <work>/client_ref). Two things need changes outside the import and are written apart:
sea_zone.sql gives the ten sea maps a zone, without which the core cannot choose a graveyard there; quest_zones.sql names
each quest's zone, which needs a wider quest_template.QuestSortID and QuestDef.cpp reading it as int32.
"""
import csv
import sqlite3
import struct
from collections import defaultdict

from snapshot import WORK
from transform import SCHEMA, defaults

AREA_BASE, GREAT_SEA, SEAS = 100_000, 214, (*range(1461, 1469), 1470, 1471)
HEALER, HEALER_GUID, NEAR = 6491, 10_350_000, 40.0
OUT = WORK / "sql_approval"


def dbc_rows(name: str) -> list[tuple]:
    data = (WORK / "client_ref" / f"{name}.dbc").read_bytes()
    _m, count, fields, size, _s = struct.unpack_from("<4s4I", data)
    return [struct.unpack_from(f"<{fields}I", data, 20 + i * size) for i in range(count)]


def zone_maps() -> dict[int, list[tuple]]:
    """Sea map -> (WorldMapArea ID, area, left, right, top, bottom); left/right are Y, top/bottom are X."""
    out = defaultdict(list)
    for r in dbc_rows("WorldMapArea"):
        if r[1] in SEAS and r[2] >= AREA_BASE:
            out[r[1]].append((r[0], r[2], *struct.unpack("<4f", struct.pack("<4I", *r[4:8]))))
    return out


def zone_at(maps: dict, sea: int, points: list[tuple]) -> tuple | None:
    """The zone map that shows most of the points, nearest its middle: rectangles of neighbours overlap."""
    best = None
    for z in maps.get(sea, ()):
        _i, _a, left, right, top, bottom = z
        inside = sum(right <= y <= left and bottom <= x <= top for x, y in points)
        cx, cy = (sum(p[k] for p in points) / len(points) for k in (0, 1))
        off = max(abs(cx - (top + bottom) / 2) / (top - bottom), abs(cy - (left + right) / 2) / (left - right))
        if inside and (best is None or (inside, -off) > best[0]):
            best = ((inside, -off), z)
    return best and best[1]


def insert(db, table: str, row: dict) -> None:
    columns = [*SCHEMA[table]["columns"], "_region"]
    db.execute(f"INSERT INTO `{table}` ({','.join(f'`{c}`' for c in columns)}) VALUES ({','.join('?' * len(columns))})", [row[c] for c in columns])


def graveyards(db) -> dict[str, int]:
    """A healer at every graveyard, and a graveyard at the inns of a region whose donors recorded none."""
    regions = {r[0] for r in db.execute("SELECT DISTINCT _region FROM creature")}
    made = 0
    for region in sorted(regions - {r[0] for r in db.execute("SELECT DISTINCT _region FROM game_graveyard")}):
        inns = db.execute("""SELECT c.guid,c.map,c.position_x,c.position_y,c.position_z FROM creature c JOIN creature_template t ON t.entry=c.id
                             WHERE c._region=? AND t.npcflag & 65536 ORDER BY c.guid""", (region,)).fetchall()
        for guid, sea, x, y, z in inns:
            insert(db, "game_graveyard", defaults("game_graveyard") | dict(ID=4_200_000 + made, Map=sea, x=x, y=y, z=z, Comment=f"{region}: inn", _region=region))
            made += 1
        if not inns:
            db.execute("INSERT INTO issue VALUES (?,'graveyard',0,'no donor has a graveyard or an inn here','')", (region,))
    have = defaultdict(list)
    for sea, x, y in db.execute("SELECT c.map,c.position_x,c.position_y FROM creature c JOIN creature_template t ON t.entry=c.id WHERE t.npcflag & 49152"):
        have[sea].append((x, y))
    added = 0
    for region, i, sea, x, y, z in db.execute("SELECT _region,ID,Map,x,y,z FROM game_graveyard ORDER BY ID").fetchall():
        if any((x - a) ** 2 + (y - b) ** 2 < NEAR ** 2 for a, b in have[sea]):
            continue
        insert(db, "creature", defaults("creature") | dict(guid=HEALER_GUID + added, id=HEALER, map=sea, position_x=x, position_y=y, position_z=z,
                                                           spawnMask=1, phaseMask=1, spawntimesecs=300, curhealth=1, Comment=f"{region}: graveyard {i}", _region=region))
        have[sea].append((x, y))
        added += 1
    assert added < 50_000
    return {"graveyards made": made, "healers": added}


def main() -> None:
    db, maps = sqlite3.connect(WORK / "esteria.sqlite"), zone_maps()
    points, where = defaultdict(list), {}
    for q, i, x, y in db.execute("SELECT QuestID,Idx1,X,Y FROM quest_poi_points"):
        points[q, i].append((x, y))
    lost = 0
    for q, i, sea in db.execute("SELECT QuestID,id,MapID FROM quest_poi").fetchall():
        zone = zone_at(maps, sea, points[q, i])
        lost += not zone
        db.execute("UPDATE quest_poi SET WorldMapAreaId=? WHERE QuestID=? AND id=?", (zone[0] if zone else 0, q, i))
        if zone:
            where.setdefault(q, zone[1])
    with (WORK / "db2" / "wago_AreaTable.csv").open(encoding="utf-8") as handle:
        known = {int(r["ID"]) for r in csv.DictReader(handle)} & {r[0] - AREA_BASE for r in dbc_rows("AreaTable")}
    zones = {}
    for q, sort in db.execute("SELECT ID,QuestSortID FROM quest_template ORDER BY ID").fetchall():
        zone = AREA_BASE + sort if sort in known else where.get(q)
        if zone:
            zones[q] = zone
    db.execute("UPDATE quest_template SET QuestSortID=0 WHERE QuestSortID>0")
    done = graveyards(db)
    db.commit()
    OUT.mkdir(exist_ok=True)
    yards = [r[0] for r in db.execute("SELECT ID FROM game_graveyard ORDER BY ID")]
    seas = ",".join(map(str, SEAS))
    (OUT / "sea_zone.sql").write_text(
        "-- Gives the sea maps the zone The Great Sea, so that the nearest graveyard is found. Changes 10 existing map_dbc rows.\nSTART TRANSACTION;\n"
        f"UPDATE `map_dbc` SET `AreaTableID`={GREAT_SEA} WHERE `ID` IN ({seas}) AND `AreaTableID`=0;\n"
        "INSERT INTO `graveyard_zone` (`ID`,`GhostZone`,`Faction`,`Comment`) VALUES\n" +
        ",\n".join(f"({y},{GREAT_SEA},0,'world_population')" for y in yards) + ";\nCOMMIT;\n", encoding="utf-8", newline="\n")
    (OUT / "sea_zone_undo.sql").write_text(
        f"START TRANSACTION;\nDELETE FROM `graveyard_zone` WHERE `GhostZone`={GREAT_SEA} AND `Comment`='world_population';\n"
        f"UPDATE `map_dbc` SET `AreaTableID`=0 WHERE `ID` IN ({seas}) AND `AreaTableID`={GREAT_SEA};\nCOMMIT;\n", encoding="utf-8", newline="\n")
    by_zone = defaultdict(list)
    for q, z in zones.items():
        by_zone[z].append(q)
    (OUT / "quest_zones.sql").write_text(
        "-- Needs QuestDef.cpp to read QuestSortID as int32 first: a 16-bit read would cut these numbers.\n"
        "ALTER TABLE `quest_template` MODIFY `QuestSortID` INT NOT NULL DEFAULT 0;\n" +
        "".join(f"UPDATE `quest_template` SET `QuestSortID`={z} WHERE `ID` IN ({','.join(map(str, qs))});\n" for z, qs in sorted(by_zone.items())),
        encoding="utf-8", newline="\n")
    print({"markers on no zone map": lost, "quests with a zone": len(zones), **done})


if __name__ == "__main__":
    main()
