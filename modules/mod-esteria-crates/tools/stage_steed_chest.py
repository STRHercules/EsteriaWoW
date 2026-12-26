#!/usr/bin/env python3
"""Client files for Esteria's Enchanted Steed Chest and its key; the server half is esteria_crates_zz_steed.sql.

    python tools/stage_steed_chest.py stage --out <dir>   a registry clone with the item, icon and use spell rows, plus
                                                          an archive with the two icons; the client is not touched
    python tools/stage_steed_chest.py install <dir>       (WoW closed) points the client at the staged registry

The Crates window itself (wowdecomp Addons/EsteriaCrates, with its large art) is loose in Interface/AddOns: copy it.
"""
import argparse
import hashlib
import json
import shutil
import sys
from pathlib import Path

MODULES = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(MODULES / "mod-seasonpass/tools"), str(MODULES.parent / "tools")]
import cars_mount_pack  # noqa: E402
import dream_path as dp  # noqa: E402

KEY, CHEST, SPELL, DONOR_SPELL = 3450003, 3450103, 900253, 3420001
ART = {CHEST: Path("G:/Downloads/HDWoWModels/Esteria\u2019s Enchanted Steed Chest.png"),
       KEY: Path("G:/Downloads/HDWoWModels/Enchanted Steed Key Icon.png")}
SPELL_TEXT = ["Open Enchanted Steed Chest", "Opens the Crates window. An Enchanted Steed Key opens the chest."]
ARCHIVE = "Patch-" + "Z" * 30 + "SteedChest.MPQ"


def add_rows(path, fields, rows, pool=None):
    """The table with `rows` added, or replaced where an earlier run of this script left them."""
    old, strings = dp.wdbc(path.read_bytes(), fields)
    ours = {row[0] for row in rows}
    keep = [row for row in old if row[0] not in ours]
    data = dp.pack(fields, keep + rows, strings if pool is None else pool)
    assert dp.wdbc(data, fields)[0][:len(keep)] == keep
    return data


def spell_table(path):
    rows, pool = dp.wdbc(path.read_bytes(), dp.SPELL_FIELDS)
    row = list(next(r for r in rows if r[0] == DONOR_SPELL))
    assert (row[224], row[225]) == (0, 1), "the donor spell asks for an area; see dream_path.patch_spells"
    row[0] = SPELL
    pool, (row[136], row[170]) = dp.with_strings(pool, SPELL_TEXT)
    return add_rows(path, dp.SPELL_FIELDS, [row], pool)


def stage(args):
    registry, config = dp.current_registry()
    tables = {
        # class 15, subclass 4, no sound override, material 1, icon, not equippable (as in item_template)
        "item.dbc": add_rows(registry / "item.dbc", 8, [[e, 15, 4, 0xFFFFFFFF, 1, e, 0, 0] for e in ART]),
        "itemdisplayinfo.dbc": dp.patch_displays(registry, ART),
        "spell.dbc": spell_table(registry / "spell.dbc"),
    }
    revision = "steed-chest-" + hashlib.sha256(b"".join(tables.values())).hexdigest()[:12]
    args.out.mkdir(parents=True)
    shutil.copytree(registry, args.out / "registry")
    for name, data in tables.items():
        (args.out / "registry" / name).write_bytes(data)
    files = dp.icon_files(ART)
    storm = cars_mount_pack.Storm(dp.STORM_DLL)
    storm.create_archive(args.out / ARCHIVE, files)
    handle = storm.open_archive(args.out / ARCHIVE)
    for name, blob in files.items():
        assert storm.read(handle, name) == blob, name
    receipt = {"revision": revision, "registry_base": str(registry), "config_before": config, "archive": ARCHIVE,
               "state": "staged; not installed"}
    (args.out / "receipt.json").write_text(json.dumps(receipt, indent=1) + "\n")
    print("staged", revision, "from", registry.name)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(required=True)
    s = sub.add_parser("stage")
    s.add_argument("--out", type=Path, required=True)
    s.set_defaults(run=stage)
    i = sub.add_parser("install")
    i.add_argument("stage", type=Path)
    i.set_defaults(run=dp.install)
    args = ap.parse_args()
    args.run(args)


if __name__ == "__main__":
    main()
