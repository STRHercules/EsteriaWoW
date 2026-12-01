"""Seamless Ocean prototype: a test map that reuses Eastern Kingdoms' terrain files.

The new Map.dbc row points at the "Azeroth" directory, so every client tile is byte-identical to map 0 and the
client can adopt its parsed tiles across the handoff. Run with WoW closed.

  python -I make_test_map.py plan              # print what would be written
  python -I make_test_map.py install           # client patch MPQ + server SQL file + server .map copies
  python -I make_test_map.py uninstall         # remove the client patch and the copied server .map files

Server SQL is written to ../data/sql/db-world/ and applied by hand (module SQL is not auto-applied here).
"""

from __future__ import annotations

import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path.insert(0, str(REPO / "Tools" / "maps_import"))
import lib  # noqa: E402

MAP_ID = 1460
MAP_NAME = "Seamless Test Sea"
CLIENT_DATA = Path(r"G:\3.3.5a - Dev\Data")
# Highest name sorts first and wins (PatchFiles.cpp); 31 Z outranks every installed patch as of 2026-12-01.
PATCH = CLIENT_DATA / ("Patch-" + "Z" * 31 + "SeamlessOcean.MPQ")
CONTAINER = "housing-stage"
SERVER_DATA = "/azerothcore/env/dist/data"
GRIDS = [(gx, gy) for gx in range(50, 55) for gy in range(24, 30)]  # around (-10700, 2800), grid 52/26
SQL_FILE = HERE.parent / "data" / "sql" / "db-world" / "seamless_test_map.sql"


def locales() -> list[str]:
    return ["enUS", "enGB", "koKR", "frFR", "deDE", "enCN", "zhCN", "enTW", "zhTW", "esES", "esMX", "ruRU",
            "ptPT", "ptBR", "itIT", "Unk"]


def columns() -> list[tuple[str, str]]:
    """Map.dbc 3.3.5 layout (66 fields) as map_dbc columns; s = string, f = float, i = int."""
    cols = [("ID", "i"), ("Directory", "s"), ("InstanceType", "i"), ("Flags", "i"), ("PVP", "i")]
    cols += [(f"MapName_Lang_{l}", "s") for l in locales()] + [("MapName_Lang_Mask", "i"), ("AreaTableID", "i")]
    for d in ("MapDescription0", "MapDescription1"):
        cols += [(f"{d}_Lang_{l}", "s") for l in locales()] + [(f"{d}_Lang_Mask", "i")]
    cols += [("LoadingScreenID", "i"), ("MinimapIconScale", "f"), ("CorpseMapID", "i"), ("CorpseX", "f"),
             ("CorpseY", "f"), ("TimeOfDayOverride", "i"), ("ExpansionID", "i"), ("RaidOffset", "i"),
             ("MaxPlayers", "i")]
    assert len(cols) == 66, len(cols)
    return cols


def test_row(db: lib.Dbc) -> list[int]:
    if db.get(MAP_ID) is not None:
        raise SystemExit(f"Map {MAP_ID} already exists; pick another MAP_ID")
    row = list(db.get(0))
    row[0] = MAP_ID
    lib.set_loc(db, row, 5, MAP_NAME, row[21])
    return row


def client_map_dbc() -> tuple[bytes, str]:
    cf = lib.ClientFiles(CLIENT_DATA, HERE).open()
    data = cf.read("DBFilesClient\\Map.dbc")
    if data is None:
        raise SystemExit("client Map.dbc not found")
    return data, cf.provider("DBFilesClient/Map.dbc")


def server_map_dbc() -> lib.Dbc:
    out = subprocess.run(["docker", "exec", CONTAINER, "cat", f"{SERVER_DATA}/dbc/Map.dbc"], capture_output=True,
                         check=True).stdout
    return lib.Dbc(out)


def sql_for(db: lib.Dbc, row: list[int]) -> str:
    names, values = [], []
    for (name, kind), raw in zip(columns(), row):
        names.append(f"`{name}`")
        if kind == "s":
            values.append("'" + db.text(raw).replace("\\", "\\\\").replace("'", "''") + "'")
        elif kind == "f":
            values.append(repr(lib.u2f(raw)))
        else:
            values.append(str(raw - (1 << 32) if raw & 0x80000000 else raw))
    return (f"-- Seamless Ocean test map {MAP_ID}: a copy of map 0 (Directory Azeroth) for the handoff prototype.\n"
            f"DELETE FROM `map_dbc` WHERE `ID` = {MAP_ID};\n"
            f"INSERT INTO `map_dbc` ({', '.join(names)}) VALUES ({', '.join(values)});\n")


def grid_files() -> list[tuple[str, str]]:
    return [(f"/data/maps/000{gx:02d}{gy:02d}.map", f"/data/maps/{MAP_ID}{gx:02d}{gy:02d}.map")
            for gx, gy in GRIDS]


def in_data_volume(script: str) -> None:
    """The server mounts the client-data volume read-only, so write through a throwaway container."""
    image = subprocess.run(["docker", "inspect", CONTAINER, "--format", "{{.Config.Image}}"], capture_output=True,
                           text=True, check=True).stdout.strip()
    volume = subprocess.run(["docker", "inspect", CONTAINER, "--format",
                             '{{range .Mounts}}{{if eq .Destination "' + SERVER_DATA + '"}}{{.Name}}{{end}}{{end}}'],
                            capture_output=True, text=True, check=True).stdout.strip()
    subprocess.run(["docker", "run", "--rm", "-u", "0", "--entrypoint", "sh", "-v", f"{volume}:/data", image, "-c",
                    script], check=True)


def main() -> None:
    action = sys.argv[1] if len(sys.argv) > 1 else "plan"
    if action == "uninstall":
        if PATCH.exists():
            PATCH.unlink()
        in_data_volume("rm -f " + " ".join(dst for _src, dst in grid_files()))
        print("removed client patch and server map copies; drop the map_dbc row by hand if applied")
        return

    if action == "install" and PATCH.exists():
        PATCH.unlink()  # ours: rebuild from the Map.dbc underneath it

    raw, provider = client_map_dbc()
    client = lib.Dbc(raw)
    client.rows.append(test_row(client))
    server = server_map_dbc()
    srow = test_row(server)
    print(f"client Map.dbc provider: {provider} ({len(client.rows)} rows after add)")
    print(f"patch: {PATCH.name}")
    print(f"server rows from container {CONTAINER}; {len(grid_files())} grid files to copy")
    if action != "install":
        return

    storm = lib.storm()
    storm.create_archive(PATCH, {"DBFilesClient\\Map.dbc": client.to_bytes()})
    check = lib.Dbc(storm.read(lib.open_ro(PATCH), "DBFilesClient\\Map.dbc"))
    assert check.get(MAP_ID) is not None, "patch read-back failed"
    SQL_FILE.parent.mkdir(parents=True, exist_ok=True)
    SQL_FILE.write_text(sql_for(server, srow), encoding="utf-8", newline="\n")
    in_data_volume("; ".join(f"if [ -f {src} ] && [ ! -e {dst} ]; then cp {src} {dst}; fi" for src, dst in grid_files())
                   + "; ls /data/maps | grep -c '^" + str(MAP_ID) + "'")
    print(f"installed {PATCH}, wrote {SQL_FILE}, copied grids")


if __name__ == "__main__":
    main()
