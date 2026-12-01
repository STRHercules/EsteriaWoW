"""Seamless Ocean prototype: a test map that reuses Eastern Kingdoms' terrain files, plus the test ship's seats.

The new Map.dbc row points at the "Azeroth" directory, so every client tile is byte-identical to map 0 and the
client can adopt its parsed tiles across the handoff. The ship vehicle keeps the steam tank's controls (vehicle 56)
with a driver seat placed and framed for the Vrykul longboat model (vehicle 27's seats). Run with WoW closed.

  python -I make_test_map.py plan              # print what would be written
  python -I make_test_map.py install           # client patch MPQ + server SQL file + server .map copies
  python -I make_test_map.py uninstall         # remove the client patch and the copied server .map files

Server SQL is written to ../data/sql/db-world/ and applied by hand (module SQL is not auto-applied here); apply
seamless_test_ship_vehicle.sql before seamless_test_ship.sql.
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
SHIP_SQL_FILE = HERE.parent / "data" / "sql" / "db-world" / "seamless_test_ship_vehicle.sql"
SEA_SQL_FILE = HERE.parent / "data" / "sql" / "db-world" / "seamless_ocean_maps.sql"
SHIP_VEHICLE = 914600  # free in client DBCs (custom rows end at 910015) and in vehicle_dbc / vehicleseat_dbc
SHIP_SEAT = 914600
CONTROL_VEHICLE = 56   # Alliance Steam Tank: driver seat that can steer, vehicle UI
MODEL_VEHICLE = 27     # Vrykul Landing Ship: seats attached to the longboat model (display 23278)
DB_CONTAINER = "ac-database"
WORLD_DB = "housing_dev_world"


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


def test_row(db: lib.Dbc, map_id: int = MAP_ID, name: str = MAP_NAME, parent: int = 0,
             directory: str | None = None) -> list[int]:
    """A copy of the parent continent's Map.dbc row (same light/area/expansion), renamed; the test map keeps the
    parent's Directory, sea maps get their own."""
    if db.get(map_id) is not None:
        raise SystemExit(f"Map {map_id} already exists; pick another id")
    row = list(db.get(parent))
    row[0] = map_id
    if directory:
        row[1] = db.add_str(directory)
    lib.set_loc(db, row, 5, name, row[21])
    return row


def sea_rows(db: lib.Dbc) -> list[list[int]]:
    sys.path.insert(0, str(HERE))  # python -I leaves the script folder off sys.path
    import make_ocean_maps  # imports this module; only needed here

    return [test_row(db, s.map_id, s.name, s.parent_id, s.directory) for s in make_ocean_maps.SEAS]


def client_map_dbc() -> tuple[bytes, str]:
    cf = lib.ClientFiles(CLIENT_DATA, HERE).open()
    data = cf.read("DBFilesClient\\Map.dbc")
    if data is None:
        raise SystemExit("client Map.dbc not found")
    return data, cf.provider("DBFilesClient/Map.dbc")


def server_dbc(name: str) -> lib.Dbc:
    out = subprocess.run(["docker", "exec", CONTAINER, "cat", f"{SERVER_DATA}/dbc/{name}.dbc"], capture_output=True,
                         check=True).stdout
    return lib.Dbc(out)


def server_map_dbc() -> lib.Dbc:
    return server_dbc("Map")


def client_dbc(cf: lib.ClientFiles, name: str) -> lib.Dbc:
    data = cf.read(f"DBFilesClient\\{name}.dbc")
    if data is None:
        raise SystemExit(f"client {name}.dbc not found")
    return lib.Dbc(data)


def ship_rows(veh: lib.Dbc, seat: lib.Dbc) -> tuple[list[int], list[int]]:
    """New Vehicle + driver VehicleSeat rows: controls from CONTROL_VEHICLE, placement/camera from MODEL_VEHICLE."""
    if veh.get(SHIP_VEHICLE) is not None or seat.get(SHIP_SEAT) is not None:
        raise SystemExit(f"Vehicle/seat {SHIP_VEHICLE}/{SHIP_SEAT} already exists; pick other ids")
    ctrl, model = veh.get(CONTROL_VEHICLE), veh.get(MODEL_VEHICLE)
    driver = seat.get(ctrl[6])
    srow = list(seat.get(model[6]))
    srow[0] = SHIP_SEAT
    for i in (1, 41, 44, 45):  # Flags (CAN_CONTROL...), VehicleAbilityDisplay, UiSkin, FlagsB
        srow[i] = driver[i]
    # Both source seats lock the camera near the seat; let the driver zoom out over the longboat.
    srow[1] |= 0x01000000  # VEHICLE_SEAT_FLAG_ENABLE_VEHICLE_ZOOM
    srow[55:58] = [lib.f2u(25.0), lib.f2u(8.0), lib.f2u(45.0)]  # CameraEnteringZoom, CameraSeatZoomMin/Max
    vrow = list(ctrl)
    vrow[0] = SHIP_VEHICLE
    vrow[6:14] = [SHIP_SEAT] + list(model[7:14])  # passengers keep the landing ship's own seats
    for i in (14, 17, 33):  # mouse-look pitch, camera pitch/yaw offsets
        vrow[i] = model[i]
    # CameraFadeDistScalarMin/Max: the client fades the vehicle while the camera is within scalar x model radius;
    # the longboat is so large that 1.0/1.5 hid it (and its driver) permanently.
    vrow[15] = vrow[16] = lib.f2u(0.0)
    return vrow, srow


def db_columns(table: str) -> list[tuple[str, str]]:
    """(name, kind) from the live table; kind s/f/i as in columns()."""
    out = subprocess.run(["docker", "exec", DB_CONTAINER, "sh", "-c",
                          f'mysql -uroot -p"$MYSQL_ROOT_PASSWORD" -N {WORLD_DB} -e "SHOW COLUMNS FROM {table}"'],
                         capture_output=True, text=True, check=True).stdout
    cols = []
    for line in out.splitlines():
        name, kind = line.split("\t")[:2]
        cols.append((name, "s" if "char" in kind or "text" in kind else "f" if "float" in kind else "i"))
    return cols


def insert_sql(table: str, cols: list[tuple[str, str]], db: lib.Dbc, row: list[int]) -> str:
    assert len(cols) == len(row), (table, len(cols), len(row))
    return (f"DELETE FROM `{table}` WHERE `ID` = {row[0]};\n"
            f"INSERT INTO `{table}` ({', '.join(f'`{n}`' for n, _ in cols)}) VALUES "
            f"({', '.join(sql_value(db, kind, raw) for (_, kind), raw in zip(cols, row))});\n")


def sql_value(db: lib.Dbc, kind: str, raw: int) -> str:
    if kind == "s":
        return "'" + db.text(raw).replace("\\", "\\\\").replace("'", "''") + "'"
    if kind == "f":
        return repr(lib.u2f(raw))
    return str(raw - (1 << 32) if raw & 0x80000000 else raw)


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
    client.rows.extend(sea_rows(client))
    server = server_map_dbc()
    srow = test_row(server)
    server_sea_rows = sea_rows(server)
    cf = lib.ClientFiles(CLIENT_DATA, HERE).open()
    cveh, cseat = client_dbc(cf, "Vehicle"), client_dbc(cf, "VehicleSeat")
    vrow, seat_row = ship_rows(cveh, cseat)
    cveh.rows.append(vrow)
    cseat.rows.append(seat_row)
    sveh, sseat = server_dbc("Vehicle"), server_dbc("VehicleSeat")
    server_vrow, server_seat_row = ship_rows(sveh, sseat)
    print(f"client Map.dbc provider: {provider} ({len(client.rows)} rows after add, sea maps "
          f"{[r[0] for r in server_sea_rows]})")
    print(f"client Vehicle.dbc provider: {cf.provider('DBFilesClient/Vehicle.dbc')}; ship vehicle {SHIP_VEHICLE}, "
          f"driver seat {SHIP_SEAT} flags {seat_row[1]:#x}, seats {[x for x in vrow[6:14] if x]}")
    print(f"patch: {PATCH.name}")
    print(f"server rows from container {CONTAINER}; {len(grid_files())} grid files to copy")
    if action != "install":
        return

    storm = lib.storm()
    storm.create_archive(PATCH, {"DBFilesClient\\Map.dbc": client.to_bytes(),
                                 "DBFilesClient\\Vehicle.dbc": cveh.to_bytes(),
                                 "DBFilesClient\\VehicleSeat.dbc": cseat.to_bytes()})
    handle = lib.open_ro(PATCH)
    assert lib.Dbc(storm.read(handle, "DBFilesClient\\Map.dbc")).get(MAP_ID) is not None, "patch read-back failed"
    assert lib.Dbc(storm.read(handle, "DBFilesClient\\Vehicle.dbc")).get(SHIP_VEHICLE) == vrow, "read-back failed"
    SHIP_SQL_FILE.write_text("-- Seamless Test Ship vehicle (generated by tools/make_test_map.py; apply before "
                             "seamless_test_ship.sql).\n"
                             + insert_sql("vehicleseat_dbc", db_columns("vehicleseat_dbc"), sseat, server_seat_row)
                             + insert_sql("vehicle_dbc", db_columns("vehicle_dbc"), sveh, server_vrow),
                             encoding="utf-8", newline="\n")
    SQL_FILE.parent.mkdir(parents=True, exist_ok=True)
    SQL_FILE.write_text(sql_for(server, srow), encoding="utf-8", newline="\n")
    SEA_SQL_FILE.write_text("-- Seamless Ocean sea maps (generated by tools/make_test_map.py from make_ocean_maps.SEAS)."
                            "\n" + "".join(insert_sql("map_dbc", columns(), server, r) for r in server_sea_rows),
                            encoding="utf-8", newline="\n")
    in_data_volume("; ".join(f"if [ -f {src} ] && [ ! -e {dst} ]; then cp {src} {dst}; fi" for src, dst in grid_files())
                   + "; ls /data/maps | grep -c '^" + str(MAP_ID) + "'")
    print(f"installed {PATCH}, wrote {SQL_FILE}, copied grids")


if __name__ == "__main__":
    main()
