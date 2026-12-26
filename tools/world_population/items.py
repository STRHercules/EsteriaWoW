"""The imported items as the server and the client need them: one look per item, with Retail's own icon, weapon model and
armour textures.

  python items.py      # after transform.py; adds item_dbc and itemdisplayinfo_dbc, writes <work>/client/

The core drops every item without an item_dbc row, so all get one. Look 4000000 + N belongs to Retail item N. Files stay
original: `item_aliases.csv` names each Retail file at the path the 3.3.5 client asks for.
Not carried: helmet and shoulder models, which 3.3.5 finds by race and sex in the model's own name.
"""
import csv
import json
import sqlite3
from collections import defaultdict

from displays import CLIENT, LAYOUT, stock, table, wdbc
from snapshot import HERE, WORK
from transform import DISPLAY, SCHEMA, defaults

LAYOUT |= {
    "item": "ID ClassID SubclassID Sound_Override_Subclassid Material DisplayInfoID InventoryType SheatheType",
    "itemdisplayinfo": "ID ModelName_1:s ModelName_2:s ModelTexture_1:s ModelTexture_2:s InventoryIcon_1:s InventoryIcon_2:s "
                       "GeosetGroup_1 GeosetGroup_2 GeosetGroup_3 Flags SpellVisualID GroupSoundIndex HelmetGeosetVis_1 "
                       "HelmetGeosetVis_2 " + " ".join(f"Texture_{i}:s" for i in range(1, 9)) + " ItemVisual ParticleColorID",
}
BODY = ("ArmUpper", "ArmLower", "Hand", "TorsoUpper", "TorsoLower", "LegUpper", "LegLower", "Foot")
HELD, CLOAK, UNKNOWN = {13, 14, 15, 17, 21, 22, 23, 26}, 16, "INV_Misc_QuestionMark"


def rows_of(name: str) -> list[dict]:
    with (WORK / "db2" / f"wago_{name}.csv").open(encoding="utf-8") as handle:
        return list(csv.DictReader(handle))


def appearances() -> dict[int, dict]:
    """Retail item -> its ItemAppearance row: the ordinary one, not a raid difficulty's."""
    best = {}
    for r in rows_of("ItemModifiedAppearance"):
        rank = (int(r["ItemAppearanceModifierID"]) != 0, int(r["OrderIndex"]), int(r["ID"]))
        item = int(r["ItemID"])
        if item not in best or rank < best[item][0]:
            best[item] = (rank, int(r["ItemAppearanceID"]))
    looks = table("retail", "ItemAppearance")
    return {i: looks[a] for i, (_rank, a) in best.items() if a in looks}


def textures(materials: set[int]) -> dict[int, dict[str, int]]:
    """Material -> file per sex suffix of the 3.3.5 client (_U for both)."""
    parts = {int(r["ID"]): r for r in rows_of("ComponentTextureFileData")}
    out = defaultdict(dict)
    for r in sorted(rows_of("TextureFileData"), key=lambda r: int(r["FileDataID"])):
        material, file = int(r["MaterialResourcesID"]), int(r["FileDataID"])
        if material not in materials or int(r["UsageType"]):
            continue
        part = parts.get(file)
        if part and (int(part["RaceID"]) or int(part["ClassID"])):
            continue
        out[material].setdefault({"0": "M", "1": "F"}.get(part["GenderIndex"], "U") if part else "U", file)
    return out


def main() -> None:
    db = sqlite3.connect(WORK / "esteria.sqlite")
    db.row_factory = sqlite3.Row
    retail, looks, infos = table("retail", "Item"), appearances(), table("retail", "ItemDisplayInfo")
    back = {b: int(a) for a, b in json.loads((HERE / "idmap.json").read_text())["item"].items()}
    names, by_name = {}, {}
    for r in rows_of("ItemSparse"):
        names[int(r["ID"])] = r["Display_lang"]
        by_name.setdefault(r["Display_lang"], int(r["ID"]))

    def origin(r: dict) -> int:
        """The Retail item an imported one is: by number if the name agrees, else by name, else by number alone."""
        d = back.get(r["entry"], r["entry"])
        return d if names.get(d) == r["name"] else by_name.get(r["name"], d if d in retail else 0)
    ours, known = [dict(r) for r in db.execute("SELECT * FROM item_template ORDER BY entry")], stock("Item")
    donor = {r["entry"]: d if (d := origin(r)) in retail else 0 for r in ours}
    display_of = {e: int(looks[d]["ItemDisplayInfoID"]) for e, d in donor.items() if d in looks}
    body = defaultdict(dict)
    wanted = set(display_of.values())
    for r in rows_of("ItemDisplayInfoMaterialRes"):
        if int(r["ItemDisplayInfoID"]) in wanted and int(r["ComponentSection"]) < 8:
            body[int(r["ItemDisplayInfoID"])][int(r["ComponentSection"])] = int(r["MaterialResourcesID"])
    materials = {m for b in body.values() for m in b.values()} | {int(infos[i]["ModelMaterialResourcesID_0"]) for i in wanted if i in infos}
    files, sounds = textures(materials), stock("ItemGroupSounds")
    models = {}
    for r in sorted(rows_of("ModelFileData"), key=lambda r: int(r["FileDataID"])):
        models.setdefault(int(r["ModelResourcesID"]), int(r["FileDataID"]))
    items, shown, aliases, held, issues = [], {}, {}, {}, []
    for r in ours:
        entry, d = r["entry"], donor[r["entry"]]
        look = DISPLAY + d if d else DISPLAY
        info = infos.get(display_of.get(entry, 0))
        icon = (int(retail[d]["IconFileDataID"]) or int(looks.get(d, {}).get("DefaultIconFileDataID", 0))) if d else 0
        row = defaults("itemdisplayinfo_dbc") | dict(ID=look, InventoryIcon_1=f"r{icon}" if icon else UNKNOWN)
        if icon:
            aliases[f"Interface\\Icons\\r{icon}.blp"] = icon
        else:
            issues.append(("item", entry, "Retail has no icon for it", r["name"]))
        if d and int(retail[d]["ItemGroupSoundsID"]) in sounds:
            row["GroupSoundIndex"] = int(retail[d]["ItemGroupSoundsID"])
        slot = r["InventoryType"]
        if info and slot:
            model, material = int(info["ModelResourcesID_0"]), int(info["ModelMaterialResourcesID_0"])
            if slot in HELD and model in models:
                file, skin = models[model], files.get(material, {}).get("U", 0)
                row["ModelName_1"], row["ModelTexture_1"] = f"retail/{file}.m2", f"retail/{skin}" if skin else ""
                held[look] = (file, skin)
            elif slot == CLOAK and "U" in files.get(material, {}):
                row["ModelTexture_1"] = f"r{material}"
                aliases[f"Item\\ObjectComponents\\Cape\\r{material}.blp"] = files[material]["U"]
            elif slot in (1, 3) and model:
                issues.append(("item", entry, "its helmet or shoulder model is not shown when worn", r["name"]))
            if slot not in HELD:
                for n in range(3):
                    row[f"GeosetGroup_{n + 1}"] = int(info[f"GeosetGroup_{n}"])
                for section, m in body[int(info["ID"])].items():
                    for sex, file in files.get(m, {}).items():
                        row[f"Texture_{section + 1}"] = f"r{m}"
                        aliases[f"Item\\TextureComponents\\{BODY[section]}Texture\\r{m}_{sex}.blp"] = file
        shown[look] = row
        db.execute("UPDATE item_template SET displayid=? WHERE entry=?", (look, entry))
        items.append(defaults("item_dbc") | dict(ID=entry, ClassID=r["class"], SubclassID=r["subclass"], Material=r["Material"], DisplayInfoID=look,
                                                 Sound_Override_Subclassid=r["SoundOverrideSubclass"], InventoryType=slot, SheatheType=r["sheath"],
                                                 _region=r["_region"]))
    for name, made in (("item", items), ("itemdisplayinfo", [shown[k] | dict(_region="shared") for k in sorted(shown)])):
        columns = [*SCHEMA[f"{name}_dbc"]["columns"], "_region"]
        db.execute(f"DROP TABLE IF EXISTS `{name}_dbc`")
        db.execute(f"CREATE TABLE `{name}_dbc` ({','.join(f'`{c}`' for c in columns)}, PRIMARY KEY (`ID`))")
        db.executemany(f"INSERT INTO `{name}_dbc` VALUES ({','.join('?' * len(columns))})", ([r[c] for c in columns] for r in made))
        (CLIENT / f"{name}.dbc").write_bytes(wdbc(name, made))
    lines = [f"{file};{path}" for path, file in sorted(aliases.items())]
    (CLIENT / "item_aliases.csv").write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    (CLIENT / "equipment.csv").write_text("".join(f"{d};{m};{t}\n" for d, (m, t) in sorted(held.items()) if t), encoding="utf-8", newline="\n")
    db.executemany("INSERT INTO issue VALUES ('shared',?,?,?,?)", issues)
    db.commit()
    print({"items": len(items), "looks": len(shown), "aliases": len(lines), "held": len(held), "held without a texture": sum(not t for _m, t in held.values()),
           "in the stock client's Item table": len({r["ID"] for r in items} & known), "no icon": sum(i[2].startswith("Retail has no icon") for i in issues),
           "helmets and shoulders": sum("helmet" in i[2] for i in issues)})


if __name__ == "__main__":
    main()
