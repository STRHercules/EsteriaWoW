#!/usr/bin/env python3
"""Give every Battlemon WoW item its Pixelmon icon on the dev client.

    python tools/stage_item_icons.py stage --out G:/housing-build/stage/battlemon-icons-<date>
    python tools/stage_item_icons.py install G:/housing-build/stage/battlemon-icons-<date>     (WoW closed)

The client takes a bag item's icon from its own Item.dbc (display id) and ItemDisplayInfo.dbc (icon name), read from
the registry overlay named by Data/Retail/RetailCasc.ini `tables=`. Staging clones that registry and appends:
  - one icon-only ItemDisplayInfo row per catalog item: id 965000 + item id, icon BM_<INTERNAL>;
  - one Item.dbc row per Battlemon WoW item (data/sql/db-world/base/2026_11_26_04_battlemon_wow_items.sql): bag
    items 965000 + id, sealed Pokemon 4935000 + ((ball id - 405) * 2 + shiny) * 1100 + species (their ball's icon), and the
    old 960000 / 962000 balls (the Poke Ball's icon).
Rows already in our ranges (an earlier run) are replaced; every other row is asserted unchanged. The icons, and the
addon's held-item badge (BM_HeldItem), go in their own archive that sorts after every other patch. Install copies the
registry to Registries/<revision>, repoints only the `tables=` line and copies the archive; backups go in the stage
folder. Matching rules: tools/match_item_icons.py.
"""
import argparse
import hashlib
import io
import json
import os
import shutil
import struct
import subprocess
import sys
from pathlib import Path

from PIL import Image

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
WOWDECOMP = Path(r"R:\Users\Zach\Documents\GitHub\wowdecomp")
sys.path.insert(0, str(WOWDECOMP / "Tools" / "RetailAssets"))
sys.path.insert(0, str(WOWDECOMP / "Tools" / "CosmeticsPack"))
sys.path.insert(0, r"R:\Users\Zach\Documents\GitHub\EsteriaWoW\tools")
import native_import as native  # noqa: E402
import cars_mount_pack  # noqa: E402
from backpack_icons import blp_bytes  # noqa: E402
import match_item_icons as match  # noqa: E402

CLIENT = Path("G:/3.3.5a - Dev")
STORM_DLL = WOWDECOMP / "Tools" / "MountStudio" / "runtime" / "backend" / "StormLib.dll"
ARCHIVE = "Patch-" + "Z" * 30 + "BattlemonIcons.MPQ"
B = "\\"
ICON = 64
BAG_BASE, MON_BASE, LEGACY_BASE = 965000, 4935000, 960000   # keep in step with src/BattlemonBall.h
FIRST_BALL, BALL_SLOTS, SPECIES_SLOTS = 405, 28, 1100
DEXNAV_ITEM = 964001   # src/BattlemonDexNav.h; data/sql/db-world/base/2026_11_26_10_battlemon_dexnav.sql
EGG_ITEM, EGG_DISPLAY = 964002, 18047   # src/BattlemonBall.h; 2026_11_29_00_battlemon_egg_item.sql (stock INV_Egg_02)
OUR_ITEMS = [(BAG_BASE, BAG_BASE + 999), (MON_BASE, MON_BASE + 2 * BALL_SLOTS * SPECIES_SLOTS - 1), (LEGACY_BASE, 963999),
             (DEXNAV_ITEM, DEXNAV_ITEM), (EGG_ITEM, EGG_ITEM)]
# The client's merge rules (wowdecomp Engine/Source/Retail/ClientTables.cpp): added rows need ids 1-5000000 that are
# not already in the table, and a table holds at most 1000000 rows.
CLIENT_MAX_ID, CLIENT_MAX_ROWS = 5000000, 1000000
OUR_DISPLAYS = (BAG_BASE, BAG_BASE + 999)
# Item.dbc class / subclass per pocket, as the item_template rows (auction house categories).
POCKET_CLASS = {2: (0, 1), 3: (0, 8), 4: (0, 4), 5: (0, 5), 7: (0, 2)}


def sha(data):
    return hashlib.sha256(data).hexdigest()


def icon_name(internal):
    return "BM_" + internal


def icon_blp(path):
    """Pixel art scaled up whole pixels on a dark tile, so 16x16 sprites stay crisp in a 64x64 icon."""
    art = Image.open(path).convert("RGBA")
    scale = max(1, 48 // max(art.size))
    art = art.resize((art.width * scale, art.height * scale), Image.Resampling.NEAREST)
    if max(art.size) > 56:
        art.thumbnail((56, 56), Image.Resampling.NEAREST)
    tile = Image.new("RGBA", (ICON, ICON), (26, 27, 34, 255))
    edge = Image.new("RGBA", (ICON - 4, ICON - 4), (44, 46, 58, 255))
    tile.paste(edge, (2, 2))
    inner = Image.new("RGBA", (ICON - 8, ICON - 8), (30, 31, 40, 255))
    tile.paste(inner, (4, 4))
    tile.alpha_composite(art, ((ICON - art.width) // 2, (ICON - art.height) // 2))
    png = io.BytesIO()
    tile.save(png, "PNG")
    png.seek(0)
    return blp_bytes(png)


def badge_blp(path):
    """The held-item badge keeps its transparency (it sits on top of a portrait)."""
    art = Image.open(path).convert("RGBA").resize((32, 32), Image.Resampling.NEAREST)
    png = io.BytesIO()
    art.save(png, "PNG")
    png.seek(0)
    return blp_bytes(png)


def current_registry():
    config = (CLIENT / "Data/Retail/RetailCasc.ini").read_text()
    values = dict(line.split("=", 1) for line in config.splitlines() if "=" in line and not line.startswith("#"))
    return CLIENT / "Data/Retail" / values["tables"], config


def inside(value, ranges):
    return any(lo <= value <= hi for lo, hi in ranges)


def catalog(db):
    items = [(int(i), n, int(p or 0)) for i, n, p in
             match.query(db, "SELECT id, internal_name, pocket FROM battlemon_items WHERE id < 1000 ORDER BY id;")]
    species = [int(r[0]) for r in match.query(db, "SELECT id FROM battlemon_species WHERE id < 2048 ORDER BY id;")]
    return items, species


def item_rows(items, species):
    """Item.dbc rows: id, class, subclass, sound override, material, display, inventory type, sheath."""
    rows = []
    by_name = {name: ident for ident, name, _ in items}
    for ident, _, pocket in items:
        cls, sub = POCKET_CLASS.get(pocket, (15, 4))
        rows.append([BAG_BASE + ident, cls, sub, 0xFFFFFFFF, 1, BAG_BASE + ident, 0, 0])
    for ident, _, pocket in items:
        if pocket != 3 or not FIRST_BALL <= ident < FIRST_BALL + BALL_SLOTS:
            continue
        for shiny in (0, 1):
            for sid in species:
                if sid < SPECIES_SLOTS:
                    entry = MON_BASE + ((ident - FIRST_BALL) * 2 + shiny) * SPECIES_SLOTS + sid
                    rows.append([entry, 15, 2, 0xFFFFFFFF, 1, BAG_BASE + ident, 0, 0])
    poke = BAG_BASE + by_name["POKEBALL"]
    for sid in species:
        for base in (LEGACY_BASE, LEGACY_BASE + 2000):
            rows.append([base + sid, 15, 2, 0xFFFFFFFF, 1, poke, 0, 0])
    # The DexNav shows the Poke Radar picture.
    rows.append([DEXNAV_ITEM, 15, 4, 0xFFFFFFFF, 1, BAG_BASE + by_name["POKERADAR"], 0, 0])
    rows.append([EGG_ITEM, 15, 2, 0xFFFFFFFF, 1, EGG_DISPLAY, 0, 0])
    return rows


def pack(fields, rows, pool):
    return (struct.pack("<4s4I", b"WDBC", len(rows), fields, fields * 4, len(pool)) +
            b"".join(struct.pack(f"<{fields}I", *row) for row in rows) + bytes(pool))


def patch_registry(registry, items, species):
    displays, dpool = native.wdbc((registry / "itemdisplayinfo.dbc").read_bytes(), 25)
    rows, ipool = native.wdbc((registry / "item.dbc").read_bytes(), 8)
    keep_d = [r for r in displays if not (OUR_DISPLAYS[0] <= r[0] <= OUR_DISPLAYS[1])]
    keep_i = [r for r in rows if not inside(r[0], OUR_ITEMS)]
    strings = bytearray(dpool)
    new_d = [r.copy() for r in keep_d]
    for ident, name, _ in items:
        row = [0] * 25
        row[0], row[5] = BAG_BASE + ident, len(strings)
        strings.extend(icon_name(name).encode() + b"\0")
        new_d.append(row)
    added_i = item_rows(items, species)
    new_i = [r.copy() for r in keep_i] + added_i
    # What the client checks when it merges the overlay: break here, not at the login screen.
    for kept, added in ((keep_d, new_d[len(keep_d):]), (keep_i, added_i)):
        ids = {r[0] for r in kept}
        for r in added:
            assert 0 < r[0] <= CLIENT_MAX_ID, f"id {r[0]} exceeds the client's index budget"
            assert r[0] not in ids, f"id {r[0]} already in the table"
            ids.add(r[0])
        assert len(ids) <= CLIENT_MAX_ROWS
    display_data, item_data = pack(25, new_d, strings), pack(8, new_i, ipool)
    after_d, after_pool = native.wdbc(display_data, 25)
    assert after_pool[:len(dpool)] == dpool and after_d[:len(keep_d)] == keep_d
    assert native.wdbc(item_data, 8)[0][:len(keep_i)] == keep_i
    return display_data, item_data, {"displays_added": len(items), "items_added": len(new_i) - len(keep_i),
                                     "displays_replaced": len(displays) - len(keep_d),
                                     "items_replaced": len(rows) - len(keep_i)}


def stage(args):
    if args.out.exists():
        raise FileExistsError(args.out)
    items, species = catalog(args.db)
    matched, misses = match.match(args.pixelmon, args.db)
    if misses:
        raise SystemExit(f"{len(misses)} items have no icon; extend tools/match_item_icons.py")
    files = {f"Interface{B}Icons{B}{icon_name(n)}.blp": icon_blp(Path(args.pixelmon) / matched[n]) for _, n, _ in items}
    files[f"Interface{B}Icons{B}BM_HeldItem.blp"] = badge_blp(Path(args.pixelmon) / "helditem.png")
    registry, config = current_registry()
    display_data, item_data, counts = patch_registry(registry, items, species)
    revision = "battlemon-icons-" + sha(display_data + item_data)[:12]
    args.out.mkdir(parents=True)
    shutil.copytree(registry, args.out / "registry")
    (args.out / "registry/itemdisplayinfo.dbc").write_bytes(display_data)
    (args.out / "registry/item.dbc").write_bytes(item_data)
    storm = cars_mount_pack.Storm(STORM_DLL)
    archive = args.out / ARCHIVE
    storm.create_archive(archive, files)
    handle = storm.open_archive(archive)
    for name, data in files.items():
        assert storm.read(handle, name) == data, name
    sheet = Image.new("RGB", (40 * 34, ((len(items) + 39) // 40) * 34), (10, 10, 12))
    for i, (_, n, _) in enumerate(items):
        art = Image.open(Path(args.pixelmon) / matched[n]).convert("RGBA").resize((32, 32), Image.Resampling.NEAREST)
        sheet.paste(art, ((i % 40) * 34 + 1, (i // 40) * 34 + 1), art)
    sheet.save(args.out / "contact-sheet.png")
    receipt = {"revision": revision, "registry_base": str(registry), "config_before": config,
               "archive": str(archive), "archive_files": len(files), **counts,
               "icons": {n: matched[n] for _, n, _ in items}, "state": "staged; not installed"}
    (args.out / "receipt.json").write_text(json.dumps(receipt, indent=1) + "\n")
    print(json.dumps({k: v for k, v in receipt.items() if k not in ("icons", "config_before")}, indent=1))


def install(args):
    receipt = json.loads((args.stage / "receipt.json").read_text())
    running = subprocess.run(["tasklist"], capture_output=True, text=True).stdout.lower()
    if "wow.exe" in running or "wowclient" in running:
        raise SystemExit("Close WoW first: the client holds its archives open.")
    _, config = current_registry()
    if config != receipt["config_before"]:
        raise SystemExit("RetailCasc.ini changed since staging; stage again.")
    backup = args.stage / "install-backup"
    backup.mkdir(exist_ok=False)
    shutil.copy2(CLIENT / "Data/Retail/RetailCasc.ini", backup / "RetailCasc.ini")
    target = CLIENT / "Data/Retail/Registries" / receipt["revision"]
    shutil.copytree(args.stage / "registry", target)
    lines = ["tables=Registries/" + receipt["revision"] if line.startswith("tables=") else line
             for line in config.splitlines()]
    (CLIENT / "Data/Retail/RetailCasc.ini").write_text("\n".join(lines) + "\n", encoding="utf-8")
    shutil.copy2(receipt["archive"], CLIENT / "Data" / ARCHIVE)
    receipt["state"] = "installed; RetailCasc.ini backup in install-backup"
    receipt["installed_registry"] = str(target)
    (args.stage / "receipt.json").write_text(json.dumps(receipt, indent=1) + "\n")
    print("installed", receipt["revision"], "- undo: copy install-backup/RetailCasc.ini back and delete",
          CLIENT / "Data" / ARCHIVE)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="command", required=True)
    s = sub.add_parser("stage")
    s.add_argument("--out", type=Path, required=True)
    s.add_argument("--pixelmon", default=match.DEFAULT)
    s.add_argument("--db", default="housing_dev_world")
    i = sub.add_parser("install")
    i.add_argument("stage", type=Path)
    args = ap.parse_args()
    {"stage": stage, "install": install}[args.command](args)


if __name__ == "__main__":
    main()
