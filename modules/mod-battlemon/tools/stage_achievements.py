#!/usr/bin/env python3
"""Put the Battlemon achievements (tools/gen_progress.py) into the dev client.

    python tools/stage_achievements.py stage --out G:/housing-build/stage/battlemon-achievements-<date>
    python tools/stage_achievements.py install G:/housing-build/stage/battlemon-achievements-<date>   (WoW closed)

The server has its rows already (world SQL 2026_11_26_06_battlemon_progress). The client needs:
  - Achievement.dbc and Achievement_Category.dbc with the Battlemon rows. Those tables are not in the client's
    registry overlay, so the whole files go in their own archive, Patch-ZZZ...ZBattlemonAchievements.MPQ (Data\\
    patch-*.MPQ load before the locale patches). Stage builds them from the server's copies; install rebuilds them
    from the copies the client actually reads (the highest-priority archive holding each, per the client's patch
    order; on the dev client Achievement.dbc comes from Data/Patch-F.MPQ), so nothing the client shows changes, and
    refuses if a higher-priority archive than ours holds either table. Archives are opened read-only.
  - SpellIcon rows for the achievement icons (ids from gen_progress.ICON_BASE) in a clone of the registry overlay
    (`tables=` in Data/Retail/RetailCasc.ini), and the five icons not already installed as item icons.
Install backs RetailCasc.ini up in the stage folder; undo = copy it back and delete the archive.
"""
import argparse
import ctypes
import hashlib
import json
import os
import shutil
import struct
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import gen_progress as progress  # noqa: E402
import stage_item_icons as icons  # noqa: E402  (also puts wowdecomp's helpers on the path)

CLIENT = icons.CLIENT
ARCHIVE = "Patch-" + "Z" * 30 + "BattlemonAchievements.MPQ"
B = "\\"
DBCS = ["Achievement.dbc", "Achievement_Category.dbc"]
MASK = 16712190  # the "enUS string present" flags value stock rows use
MINUS_ONE = 0xFFFFFFFF


def sha(data):
    return hashlib.sha256(data).hexdigest()


def read_dbc(data, fields):
    magic, count, nfields, stride, size = struct.unpack_from("<4s4I", data)
    assert magic == b"WDBC" and nfields == fields and stride == fields * 4, (magic, nfields)
    start = 20 + count * stride
    rows = [list(struct.unpack_from(f"<{fields}I", data, 20 + i * stride)) for i in range(count)]
    return rows, bytearray(data[start:start + size])


def pack(fields, rows, pool):
    return (struct.pack("<4s4I", b"WDBC", len(rows), fields, fields * 4, len(pool)) +
            b"".join(struct.pack(f"<{fields}I", *r) for r in rows) + bytes(pool))


def display(text):
    """Client text keeps the accents the server SQL leaves out."""
    return text.replace("Pokemon", "Pok\u00e9mon").replace("Pokedex", "Pok\u00e9dex")


def build_dbcs(server_dir):
    adata = (server_dir / "Achievement.dbc").read_bytes()
    cdata = (server_dir / "Achievement_Category.dbc").read_bytes()
    arows, apool = read_dbc(adata, 62)
    crows, cpool = read_dbc(cdata, 20)
    ours = {a[0] for a in progress.ACHIEVEMENTS}
    assert not ours & {r[0] for r in arows}, "achievement ids already used"
    assert progress.CATEGORY[0] not in {r[0] for r in crows}, "category id already used"

    def add(pool, text):
        offset = len(pool)
        pool.extend(display(text).encode("utf-8") + b"\0")
        return offset

    icon_ids = progress.icon_ids()
    previous = {}
    for order, (aid, stat, need, title, desc, points, icon) in enumerate(progress.ACHIEVEMENTS, 1):
        r = [0] * 62
        r[0], r[1], r[2], r[3] = aid, MINUS_ONE, MINUS_ONE, previous.get(stat, 0)
        r[4], r[20] = add(apool, title), MASK
        r[21], r[37] = add(apool, desc), MASK
        r[38], r[39], r[40], r[41], r[42] = progress.CATEGORY[0], points, order, 0, icon_ids[icon]
        r[59] = MASK
        arows.append(r)
        previous[stat] = aid
    c = [0] * 20
    c[0], c[1], c[2], c[18], c[19] = progress.CATEGORY[0], MINUS_ONE, add(cpool, progress.CATEGORY[1]), MASK, 11
    crows.append(c)
    new_a, new_c = pack(62, arows, apool), pack(20, crows, cpool)
    # The stock rows are untouched: same rows, same string pool prefix.
    assert read_dbc(new_a, 62)[0][:len(arows) - len(progress.ACHIEVEMENTS)] == read_dbc(adata, 62)[0]
    assert read_dbc(new_c, 20)[0][:-1] == read_dbc(cdata, 20)[0]
    return {"Achievement.dbc": (adata, new_a), "Achievement_Category.dbc": (cdata, new_c)}


def patch_spellicons(registry):
    rows, pool = icons.native.wdbc((registry / "spellicon.dbc").read_bytes(), 2)
    first, last = progress.ICON_BASE, progress.ICON_BASE + 999
    keep = [r for r in rows if not first <= r[0] <= last]
    strings = bytearray(pool)
    new = [r.copy() for r in keep]
    for name, ident in progress.icon_ids().items():
        assert ident <= icons.CLIENT_MAX_ID and ident not in {r[0] for r in keep}
        new.append([ident, len(strings)])
        strings.extend(f"Interface{B}Icons{B}{name}".encode() + b"\0")
    data = pack(2, new, strings)
    assert icons.native.wdbc(data, 2)[0][:len(keep)] == keep
    return data


def stage(args):
    if args.out.exists():
        raise FileExistsError(args.out)
    server_dir = args.out.with_name(args.out.name + "-server-dbc")
    server_dir.mkdir(parents=True)
    env = {**os.environ, "MSYS_NO_PATHCONV": "1"}
    for name in DBCS:
        subprocess.run(["docker", "cp", f"housing-stage:/azerothcore/env/dist/data/dbc/{name}", str(server_dir / name)],
                       check=True, env=env)
    dbcs = build_dbcs(server_dir)
    registry, config = icons.current_registry()
    spellicon = patch_spellicons(registry)
    revision = "battlemon-achievements-" + sha(spellicon + bytes(registry.name, "utf-8"))[:12]
    args.out.mkdir(parents=True)
    shutil.copytree(registry, args.out / "registry")
    (args.out / "registry/spellicon.dbc").write_bytes(spellicon)
    files = {f"DBFilesClient{B}{name}": new for name, (_, new) in dbcs.items()}
    for name, rel in progress.EXTRA_ICONS.items():
        files[f"Interface{B}Icons{B}{name}.blp"] = icons.icon_blp(Path(args.pixelmon) / rel)
    storm = icons.cars_mount_pack.Storm(icons.STORM_DLL)
    archive = args.out / ARCHIVE
    storm.create_archive(archive, files)
    handle = storm.open_archive(archive)
    for name, data in files.items():
        assert storm.read(handle, name) == data, name
    receipt = {"revision": revision, "registry_base": str(registry), "config_before": config,
               "archive": str(archive), "archive_files": sorted(files),
               "base_dbc": {name: sha(base) for name, (base, _) in dbcs.items()},
               "achievements": len(progress.ACHIEVEMENTS), "state": "staged; not installed"}
    (args.out / "receipt.json").write_text(json.dumps(receipt, indent=1) + "\n")
    print(json.dumps({k: v for k, v in receipt.items() if k != "config_before"}, indent=1))


def patch_order():
    """The client's patch archives, highest priority first (wowdecomp WoW/Source/WowServices/PatchFiles.cpp and
    Client.cpp): Data/patch-*.MPQ and Data/enUS/patch-enUS-*.MPQ sorted by path, Z to A ignoring case, then
    Data/patch.MPQ and Data/enUS/patch-enUS.MPQ, then the base locale archive."""
    data = CLIENT / "Data"
    first = [p for p in data.glob("*.MPQ") if p.name.lower().startswith("patch-") and p.name != ARCHIVE]
    first += [p for p in (data / "enUS").glob("*.MPQ") if p.name.lower().startswith("patch-enus-")]
    first.sort(key=lambda p: str(p.relative_to(CLIENT)).lower(), reverse=True)
    rest = [data / "patch.MPQ", data / "enUS" / "patch-enUS.MPQ", data / "enUS" / "locale-enUS.MPQ"]
    return first + [p for p in rest if p.exists()]


def client_copies(storm):
    """Every archive in the client that holds one of DBCS, highest priority first -> {path: {name: sha}}; the copy the
    client actually uses goes under "_live" as (archive, bytes)."""
    found = {"_live": {}}
    for path in patch_order():
        # Read-only (MPQ_OPEN_READ_ONLY): a read-write open fails with error 32 while anything else has it open.
        handle = icons.cars_mount_pack.H()
        if not storm.dll.SFileOpenArchive(str(path), 0, 0x100, ctypes.byref(handle)):
            found[str(path)] = {"error": f"SFileOpenArchive failed ({ctypes.get_last_error()})"}
            continue
        for name in DBCS:
            try:
                data = storm.read(handle, f"DBFilesClient{B}{name}")
            except Exception:  # noqa: BLE001 - absent in this archive
                continue
            if data:
                found.setdefault(str(path), {})[name] = sha(data)
                found["_live"].setdefault(name, (str(path), data))
    return found


def install(args):
    receipt = json.loads((args.stage / "receipt.json").read_text())
    running = subprocess.run(["tasklist"], capture_output=True, text=True).stdout.lower()
    if "wow.exe" in running or "wowclient" in running:
        raise SystemExit("Close WoW first: the client holds its archives open.")
    _, config = icons.current_registry()
    if config != receipt["config_before"]:
        raise SystemExit("RetailCasc.ini changed since staging; stage again.")
    storm = icons.cars_mount_pack.Storm(icons.STORM_DLL)
    copies = client_copies(storm)
    live = copies.pop("_live")
    differing = {path: c for path, c in copies.items() if "error" in c}
    if not differing and set(live) != set(DBCS):
        differing = {"missing": sorted(set(DBCS) - set(live))}
    # Our archive must outrank the one the client reads each table from now, or it would be shadowed.
    ours = ("data\\" + ARCHIVE).lower()
    for name, (path, _) in live.items():
        theirs = str(Path(path).relative_to(CLIENT / "Data")).lower()
        if theirs.startswith("patch-") and theirs > ours[len("data\\"):]:
            differing[path] = {"error": f"outranks {ARCHIVE} for {name}; rename the archive to sort above it"}
    if not differing:
        # Build on the copies the client actually uses (a realm patch may carry its own achievements), not the
        # server's, so nothing the client shows today changes.
        base_dir = args.stage / "client-dbc"
        base_dir.mkdir(exist_ok=True)
        for name, (_, data) in live.items():
            (base_dir / name).write_bytes(data)
        dbcs = build_dbcs(base_dir)
        files = {f"DBFilesClient{B}{name}": new for name, (_, new) in dbcs.items()}
        for name, rel in progress.EXTRA_ICONS.items():
            files[f"Interface{B}Icons{B}{name}.blp"] = icons.icon_blp(Path(icons.match.DEFAULT) / rel)
        archive = Path(receipt["archive"])
        archive.unlink()
        storm.create_archive(archive, files)
        check = storm.open_archive(archive)
        for name, data in files.items():
            assert storm.read(check, name) == data, name
        receipt["live_base"] = {name: {"archive": path, "sha": sha(data)} for name, (path, data) in live.items()}
    if differing:
        raise SystemExit("Not installing; problems with the client's achievement tables:\n"
                         + json.dumps(differing, indent=1))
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
    receipt["client_copies"] = copies
    (args.stage / "receipt.json").write_text(json.dumps(receipt, indent=1) + "\n")
    print("installed", receipt["revision"], "- stock copies matched in", len(copies), "archive(s)")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="command", required=True)
    s = sub.add_parser("stage")
    s.add_argument("--out", type=Path, required=True)
    s.add_argument("--pixelmon", default=icons.match.DEFAULT)
    i = sub.add_parser("install")
    i.add_argument("stage", type=Path)
    args = ap.parse_args()
    {"stage": stage, "install": install}[args.command](args)


if __name__ == "__main__":
    main()
