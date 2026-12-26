"""Adds the import's client data to the client's live registry, next to whatever is there now.

  python client.py plan FOLDER      # builds the changed files into FOLDER and checks them by the client's own rules
  python client.py install FOLDER   # WoW closed: backs up, then copies FOLDER over the client. This publishes it.

One conflicting ID or bad string makes the client drop the whole table, so plan refuses what MergeClientTable
(wowdecomp Engine/Source/Retail/ClientTables.cpp) refuses. Changed: a new registry revision, Data/Retail/RetailCasc.ini
and Data/HotS/MountSkins.csv. Undo: copy the backup's two files back.
"""
import hashlib
import shutil
import struct
import subprocess
import sys
import time
from pathlib import Path

from snapshot import HERE, WORK

MODULES = Path(r"R:\Users\Zach\Documents\GitHub\EsteriaWoW\modules")  # the full checkout: it has the client readers
sys.path.insert(0, str(MODULES / "mod-seamless-ocean" / "tools"))
import make_ship_registry as registry_tool  # noqa: E402
import make_test_map as m  # noqa: E402

CLIENT, OURS = m.CLIENT_DATA.parent, WORK / "client"
SKINS, INI = Path("Data/HotS/MountSkins.csv"), Path("Data/Retail/RetailCasc.ini")
BEGIN, END = "# world_population begin", "# world_population end"
LIMIT, GROW_FIRST = 5_000_000, 5000
# table -> its string columns, as in ClientTables.cpp
TABLES = {"Item": (), "ItemDisplayInfo": (1, 2, 3, 4, 5, 6, *range(15, 23)), "CreatureModelData": (2,), "CreatureDisplayInfo": (6, 7, 8, 9),
          "GameObjectDisplayInfo": (1,), "ScalingStatDistribution": ()}


def read(data: bytes) -> tuple[int, dict[int, list[int]], bytes]:
    magic, count, fields, size, strings = struct.unpack_from("<4s4I", data)
    assert magic == b"WDBC" and size == fields * 4 and len(data) == 20 + count * size + strings, "table layout"
    rows = [list(struct.unpack_from(f"<{fields}I", data, 20 + i * size)) for i in range(count)]
    return fields, {r[0]: r for r in rows}, data[20 + count * size:]


def merge(name: str, base: bytes, live: bytes, ours: bytes) -> bytes:
    """The live additions plus ours; ours replace an earlier install of the same IDs."""
    fields, stock, _ = read(base)
    f2, rows, pool = read(live)
    f3, new, texts = read(ours)
    assert fields == f2 == f3, f"{name}: field counts differ"
    if name == "ScalingStatDistribution":  # our file is the whole table: only the new curves are additions
        new = {i: r for i, r in new.items() if i >= GROW_FIRST}
    clash = sorted(set(new) & set(stock))
    assert not clash, f"{name}: {len(clash)} IDs are in the base table, e.g. {clash[:5]}"
    taken = [i for i in set(new) & set(rows) if name not in ("Item",) and i < 4_000_000 and i < GROW_FIRST]
    assert not taken, f"{name}: IDs already added by others: {taken[:5]}"
    if name == "Item":
        differs = [i for i in set(new) & set(rows) if rows[i][5] != new[i][5] and not 4_000_000 <= rows[i][5] < LIMIT]
        assert not differs, f"Item: {len(differs)} IDs belong to other items, e.g. {differs[:5]}"
    for row in new.values():
        for c in TABLES[name]:
            row[c] = row[c] + len(pool) if row[c] else 0
    rows |= new
    pool += texts
    for i, row in rows.items():
        assert 0 < i <= max(LIMIT, max(stock)) and i not in stock, f"{name} {i}: outside the client's index or already there"
        assert all(row[c] < len(pool) for c in TABLES[name]), f"{name} {i}: string offset"
    assert pool[:1] == b"\0" and pool[-1:] == b"\0", f"{name}: string pool"
    print(f"{name}: base {len(stock)}, live additions {len(rows) - len(new)}, ours {len(new)}")
    return struct.pack("<4s4I", b"WDBC", len(rows), fields, fields * 4, len(pool)) + b"".join(struct.pack(f"<{fields}I", *r) for r in rows.values()) + pool


def lines(path: Path) -> list[str]:
    return [x for x in path.read_text(encoding="utf-8-sig").splitlines() if x.strip()]


def plan(out: Path) -> None:
    registry, config = registry_tool.current_registry()
    keys = dict(x.split("=", 1) for x in config.splitlines() if "=" in x)
    archives = m.client_files()
    made: dict[str, bytes] = {}
    for name in TABLES:
        file = f"{name.lower()}.dbc"
        base = archives.read(f"DBFilesClient\\{name}.dbc")
        made[file] = merge(name, base, (registry / file).read_bytes(), next(p for p in OURS.glob("*.dbc") if p.name.lower() == file).read_bytes())

    names: dict[str, str] = {}
    for line in lines(registry_tool.RETAIL / keys["aliases"]) + lines(OURS / "item_aliases.csv"):
        if line[0] != "#":
            number, path = line.split(";", 1)
            path = path.strip().replace("\\", "/").lower()
            assert int(number) and names.setdefault(path, number.strip()) == number.strip(), f"conflicting alias {path}"
    made["world-aliases.csv"] = "".join(f"{n};{p}\n" for p, n in names.items()).encode()
    held: dict[int, str] = {}
    for line in lines(registry_tool.RETAIL / keys["equipment"]) + lines(OURS / "equipment.csv"):
        if line[0] != "#":
            display, model, texture = map(int, line.split(";"))
            assert display and model and texture and held.setdefault(display, line) == line, f"duplicate held item {display}"
    made["world-equipment.csv"] = ("# WrathDisplayID;modelFileDataID;textureFileDataID\n" + "".join(x + "\n" for x in held.values())).encode()

    revision = "world-population-" + hashlib.sha256(b"".join(made.values())).hexdigest()[:12]
    shutil.rmtree(out, ignore_errors=True)
    target = out / "Data" / "Retail" / "Registries" / revision
    shutil.copytree(registry, target)
    for file, data in made.items():
        (target / file).write_bytes(data)
    keys |= {"tables": f"Registries/{revision}", "aliases": f"Registries/{revision}/world-aliases.csv", "equipment": f"Registries/{revision}/world-equipment.csv"}
    (out / INI).write_bytes("".join(f"{k}={v}\r\n" for k, v in keys.items()).encode())

    old = (CLIENT / SKINS).read_text(encoding="utf-8")
    if BEGIN in old:
        old = old[:old.index(BEGIN)] + old[old.index(END) + len(END) + 1:]
    ours = [x for x in lines(OURS / "skins.csv") if x[0] != "#"]
    others = {x.split(";", 1)[0] for x in old.splitlines() if x and x[0] != "#"}
    for line in ours:
        display, kind, first, second = line.split(";")
        assert display not in others and ((kind == "t" and int(first) < 32 and int(second)) or (kind == "g" and int(first) < 100 and int(second) < 100)), line
    (out / SKINS).parent.mkdir(parents=True)
    (out / SKINS).write_text("\n".join([old.rstrip("\n"), BEGIN, *ours, END]) + "\n", encoding="utf-8", newline="\n")
    (out / "based-on.txt").write_text(state(), encoding="utf-8")
    print(f"{registry.name} -> {revision}: {len(names)} aliases, {len(held)} held items, {len(ours)} skin rows")


def state() -> str:
    """What the plan was built on: install refuses if another release changed it since."""
    return "\n".join(hashlib.sha256((CLIENT / p).read_bytes()).hexdigest() for p in (INI, SKINS))


def install(out: Path) -> None:
    if any(x in subprocess.run(["tasklist"], capture_output=True, text=True).stdout.lower() for x in ("wow.exe", "wowclient")):
        raise SystemExit("Close WoW first: the client holds its registry open.")
    if (out / "based-on.txt").read_text() != state():
        raise SystemExit("The client changed since the plan: run plan again.")
    backup = CLIENT / "_backups" / f"world-population-{time.strftime('%Y%m%d-%H%M%S')}"
    for p in (INI, SKINS):
        (backup / p).parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(CLIENT / p, backup / p)
    revision = next((out / "Data/Retail/Registries").iterdir())
    shutil.copytree(revision, CLIENT / "Data/Retail/Registries" / revision.name, dirs_exist_ok=True)
    for p in (SKINS, INI):  # the ini last: it switches the client over
        shutil.copyfile(out / p, CLIENT / p)
    print(f"installed {revision.name}; backup {backup}")


if __name__ == "__main__":
    if len(sys.argv) != 3 or sys.argv[1] not in ("plan", "install"):
        raise SystemExit(__doc__)
    globals()[sys.argv[1]](Path(sys.argv[2]))
