"""Original Retail looks for the imported creatures and objects: rows for the server's `_dbc` tables and the client's
supplemental tables, plus the client's skin rows (body textures and shown geosets). Zephras Isle's come from the Forever
client; the two clients use no display number in common here, so one block of IDs serves both.

  python displays.py      # after transform.py; adds rows to esteria.sqlite, writes <work>/client/

Display and model N of Retail become 4000000 + N. Files stay original: the client reads retail\\<FileDataID> itself.
The look of a dressed humanoid follows mod-esteria-garrison's garrison_skins.py (its functions are imported); here the
sleeves, boots, robes and belts also follow the armour the NPC wears.
"""
import csv
import sqlite3
import struct
import sys
from collections import Counter, defaultdict

from snapshot import HERE, WORK
from transform import DBC, DISPLAY, SCHEMA, defaults

sys.path.insert(0, str(HERE.parents[1] / "modules" / "mod-esteria-garrison" / "tools"))
import garrison_skins as skins  # noqa: E402

SOURCES, CLIENT = {"retail": WORK / "db2", "forever": WORK / "db2f"}, WORK / "client"  # namespace -> its DB2 tables
# Field order of the 3.3.5 client tables, by the server's column names. s: string, f: float, anything else: integer.
LAYOUT = {
    "creaturedisplayinfo": "ID ModelID SoundID ExtendedDisplayInfoID CreatureModelScale:f CreatureModelAlpha "
                           "TextureVariation_1:s TextureVariation_2:s TextureVariation_3:s PortraitTextureName:s BloodLevel "
                           "BloodID NPCSoundID ParticleColorID CreatureGeosetData ObjectEffectPackageID",
    "creaturemodeldata": "ID Flags ModelName:s SizeClass ModelScale:f BloodID FootprintTextureID FootprintTextureLength:f "
                         "FootprintTextureWidth:f FootprintParticleScale:f FoleyMaterialID FootstepShakeSize DeathThudShakeSize "
                         "SoundID CollisionWidth:f CollisionHeight:f MountHeight:f GeoBoxMinX:f GeoBoxMinY:f GeoBoxMinZ:f "
                         "GeoBoxMaxX:f GeoBoxMaxY:f GeoBoxMaxZ:f WorldEffectScale:f AttachedEffectScale:f "
                         "MissileCollisionRadius:f MissileCollisionPush:f MissileCollisionRaise:f",
    "gameobjectdisplayinfo": "ID ModelName:s " + " ".join(f"Sound_{i}" for i in range(1, 11)) +
                             " GeoBoxMinX:f GeoBoxMinY:f GeoBoxMinZ:f GeoBoxMaxX:f GeoBoxMaxY:f GeoBoxMaxZ:f ObjectEffectPackageID",
}
BOX = ("GeoBoxMinX", "GeoBoxMinY", "GeoBoxMinZ", "GeoBoxMaxX", "GeoBoxMaxY", "GeoBoxMaxZ")
# NPC armour slot -> geoset group per GeosetGroup_n of its display; the shown mesh is 1 + the value.
ARMOUR = {0: (27, 21), 1: (26,), 2: (8, 10), 3: (8, 10, 13, 22, 28), 4: (18,), 5: (11, 9, 13), 6: (5, 20), 8: (4, 23), 9: (12,), 10: (15,)}


def table(source: str, name: str) -> dict[int, dict]:
    with (SOURCES[source] / f"wago_{name}.csv").open(encoding="utf-8") as handle:
        return {int(r["ID"]): r for r in csv.DictReader(handle)}


def stock(name: str) -> set[int]:
    """IDs of one server DBC file, without continuations."""
    data = (DBC / f"{name}.dbc").read_bytes()
    _m, count, _f, size, _s = struct.unpack_from("<4s4I", data)
    return {struct.unpack_from("<I", data, 20 + i * size)[0] for i in range(count)}


def local_batches(url: str, ids, column: str) -> list[dict]:
    """garrison_skins.batched from the downloaded tables instead of the web."""
    wanted = {str(i) for i in ids}
    with (skins.REF / f"wago_{url.split('/db2/')[1].split('/')[0]}.csv").open(encoding="utf-8") as handle:
        return [r for r in csv.DictReader(handle) if r[column] in wanted]


def wdbc(name: str, rows: list[dict]) -> bytes:
    fields = [f.partition(":")[::2] for f in LAYOUT[name].split()]
    pool, at, body = bytearray(b"\0"), {"": 0}, bytearray()
    for r in rows:
        for column, kind in fields:
            v = r[column]
            if kind == "s":
                if v not in at:
                    at[v] = len(pool)
                    pool += v.encode() + b"\0"
                body += struct.pack("<I", at[v])
            else:
                body += struct.pack("<f", v) if kind == "f" else struct.pack("<I", int(v) & 0xFFFFFFFF)
    return struct.pack("<4s4I", b"WDBC", len(rows), len(fields), 4 * len(fields), len(pool)) + body + pool


def skin_rows(source: str, displays: dict[int, dict]) -> list[str]:
    """display;t;type;file and display;g;group;mesh rows. A dressed humanoid is one baked body plus chosen meshes."""
    skins.REF, skins.batched = SOURCES[source], local_batches
    extra = table(source, "CreatureDisplayInfoExtra")
    dressed = {i: extra[int(r["ExtendedDisplayInfoID"])] for i, r in displays.items() if int(r["ExtendedDisplayInfoID"]) in extra}
    body = {i: int(e["HDBakeMaterialResourcesID"]) or int(e["BakeMaterialResourcesID"]) for i, e in dressed.items()}
    looks = skins.customization((int(e["ID"]), int(e["DisplayRaceID"]), int(e["DisplaySexID"])) for i, e in dressed.items())
    files = skins.textures_for({m for m in body.values() if m} | {m for _g, t in looks.values() for m in t.values()})
    chosen = skins.geosets_for(displays)
    armour = defaultdict(dict)
    items = table(source, "ItemDisplayInfo")
    for r in local_batches("/db2/NPCModelItemSlotDisplayInfo/", {int(e["ID"]) for e in dressed.values()}, "NpcModelID"):
        item, slot = items.get(int(r["ItemDisplayInfoID"])), int(r["ItemSlot"])
        for n, group in enumerate(ARMOUR.get(slot, ())):
            if item and (value := int(item[f"GeosetGroup_{n}"])):
                armour[int(r["NpcModelID"])][group] = value + 1
    out = []
    for i, r in sorted(displays.items()):
        meshes = dict(chosen.get(i, {}))
        if i in dressed:
            e = int(dressed[i]["ID"])
            if body[i] in files:
                out.append(f"{DISPLAY + i};t;1;{files[body[i]]}")
            hair, textures = looks.get(e, ({}, {}))
            out += [f"{DISPLAY + i};t;{slot};{files[m]}" for slot, m in sorted(textures.items()) if slot != 1 and m in files]
            meshes = {**dict.fromkeys(range(61), 0), **skins.ANATOMY, **hair, **armour[e], **meshes}
        elif int(r["TextureVariationFileDataID_0"]):
            out.append(f"{DISPLAY + i};t;1;{r['TextureVariationFileDataID_0']}")
        out += [f"{DISPLAY + i};g;{g};{v}" for g, v in sorted(meshes.items()) if g < 100 and 0 <= v < 100]
    return out


def looks(source: str, wanted: set[int], objects: set[int], sounds: set[int], rows: dict[str, list]) -> dict[int, dict]:
    """Adds one client's display, model and object rows; returns the creature displays it has."""
    info, models = table(source, "CreatureDisplayInfo"), table(source, "CreatureModelData")
    displays = {i: info[i] for i in wanted if i in info and int(models.get(int(info[i]["ModelID"]), {}).get("FileDataID", 0))}
    made = {r["ID"] - DISPLAY for r in rows["creaturemodeldata"]}
    for i, r in sorted(displays.items()):
        model = models[int(r["ModelID"])]
        sound = int(r["SoundID"]) or int(model["SoundID"])
        rows["creaturedisplayinfo"].append(defaults("creaturedisplayinfo_dbc") | dict(
            ID=DISPLAY + i, ModelID=DISPLAY + int(r["ModelID"]), SoundID=sound if sound in sounds else 0,
            CreatureModelScale=float(r["CreatureModelScale"]), CreatureModelAlpha=int(r["CreatureModelAlpha"]),
            BloodLevel=int(r["SizeClass"]) if 0 <= int(r["SizeClass"]) < 5 else 1,
            **{f"TextureVariation_{n + 1}": f"{f}.blp" if (f := int(r[f"TextureVariationFileDataID_{n}"])) else "" for n in range(3)}))
    for m in sorted({int(r["ModelID"]) for r in displays.values()} - made):
        r = models[m]
        number = lambda c: float(r[c])  # noqa: E731
        rows["creaturemodeldata"].append(defaults("creaturemodeldata_dbc") | dict(
            ID=DISPLAY + m, Flags=int(r["Flags"]) & 0xFFFF, ModelName=f"{source}\\{r['FileDataID']}.m2", SizeClass=int(r["SizeClass"]),
            ModelScale=number("ModelScale"), FootprintTextureLength=18, FootprintTextureWidth=12, FootprintParticleScale=1,
            CollisionWidth=number("CollisionWidth"), CollisionHeight=number("CollisionHeight"), MountHeight=number("MountHeight"),
            WorldEffectScale=number("WorldEffectScale"), AttachedEffectScale=number("AttachedEffectScale"),
            MissileCollisionRadius=number("MissileCollisionRadius"), MissileCollisionPush=number("MissileCollisionPush"),
            MissileCollisionRaise=number("MissileCollisionRaise"), **{c: number(f"GeoBox_{n}") for n, c in enumerate(BOX)}))
    with (SOURCES[source] / "wago_ModelFileData.csv").open(encoding="utf-8") as handle:
        m2 = {int(r["FileDataID"]) for r in csv.DictReader(handle)}
    things = table(source, "GameObjectDisplayInfo")
    for i in sorted(o for o in objects if o in things and int(things[o]["FileDataID"])):
        r = things[i]
        rows["gameobjectdisplayinfo"].append(defaults("gameobjectdisplayinfo_dbc") | dict(
            ID=DISPLAY + i, ModelName=f"{source}\\{r['FileDataID']}.{'m2' if int(r['FileDataID']) in m2 else 'wmo'}",
            **{c: float(r[f"GeoBox_{n}"]) for n, c in enumerate(BOX)}))
    return displays


def main() -> None:
    db = sqlite3.connect(WORK / "esteria.sqlite")
    ask = lambda sql: {r[0] - DISPLAY for r in db.execute(sql) if r[0] >= DISPLAY}  # noqa: E731
    wanted = ask("SELECT DISTINCT CreatureDisplayID FROM creature_template_model") | ask("SELECT DISTINCT mount FROM creature_addon") \
        | ask("SELECT DISTINCT mount FROM creature_template_addon")
    objects = ask("SELECT DISTINCT displayId FROM gameobject_template")
    sounds, lines, found = stock("CreatureSoundData"), [], set()
    rows = {"creaturedisplayinfo": [], "creaturemodeldata": [], "gameobjectdisplayinfo": []}
    for source in SOURCES:
        displays = looks(source, wanted - found, objects - {r["ID"] - DISPLAY for r in rows["gameobjectdisplayinfo"]}, sounds, rows)
        found |= displays.keys()
        lines += skin_rows(source, displays)
    CLIENT.mkdir(exist_ok=True)
    for name, made in rows.items():
        columns = [*SCHEMA[f"{name}_dbc"]["columns"], "_region"]
        db.execute(f"DROP TABLE IF EXISTS `{name}_dbc`")
        db.execute(f"CREATE TABLE `{name}_dbc` ({','.join(f'`{c}`' for c in columns)}, PRIMARY KEY (`ID`))")
        db.executemany(f"INSERT INTO `{name}_dbc` VALUES ({','.join('?' * len(columns))})", ([*(r[c] for c in columns[:-1]), "shared"] for r in made))
        (CLIENT / f"{name}.dbc").write_bytes(wdbc(name, made))
    (CLIENT / "skins.csv").write_text("\n".join(["# world_population begin", *lines, "# world_population end"]) + "\n", encoding="utf-8", newline="\n")
    sizes = {}  # how big each display is to the server: Blizzard's own numbers, as TrinityCore recorded them
    for donor in ("forever", "tdb_1210"):
        source = sqlite3.connect(WORK / "dumps" / f"{donor}.sqlite")
        sizes |= {r[0]: r[1:] for r in source.execute("SELECT DisplayID,BoundingRadius,CombatReach FROM creature_model_info")}
    genders = {i: int(r["Gender"]) for source in reversed(SOURCES) for i, r in table(source, "CreatureDisplayInfo").items()}
    db.execute("DELETE FROM creature_model_info")
    columns = [*SCHEMA["creature_model_info"]["columns"], "_region"]
    stock_looks = {r[0] for r in db.execute("SELECT DISTINCT CreatureDisplayID FROM creature_template_model WHERE CreatureDisplayID<?", (DISPLAY,))}
    live = {r[0] for r in sqlite3.connect(WORK / "live.sqlite").execute("SELECT DisplayID FROM creature_model_info")}
    for display in [r["ID"] for r in rows["creaturedisplayinfo"]] + sorted(stock_looks - live):
        i = display - DISPLAY if display >= DISPLAY else display
        radius, reach = sizes.get(i, (0.3, 1.5))
        row = defaults("creature_model_info") | dict(DisplayID=display, BoundingRadius=radius, CombatReach=reach,
                                                     Gender=genders[i] if genders.get(i) in (0, 1) else 2, _region="shared")
        db.execute(f"INSERT INTO creature_model_info VALUES ({','.join('?' * len(columns))})", [row[c] for c in columns])
    db.execute("DELETE FROM issue WHERE kind IN ('display','object display')")
    lost = [("display", i, "neither client has this display") for i in sorted(wanted - found)] + \
        [("object display", i, "neither client has this object display") for i in sorted(objects - {r["ID"] - DISPLAY for r in rows["gameobjectdisplayinfo"]})]
    db.executemany("INSERT INTO issue VALUES ('shared',?,?,?,'')", lost)
    db.commit()
    print({k: len(v) for k, v in rows.items()}, "skin rows", len(lines), "missing", Counter(k for k, _i, _r in lost), [i for _k, i, _r in lost][:20])


if __name__ == "__main__":
    main()
