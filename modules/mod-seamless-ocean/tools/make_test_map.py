"""Seamless Ocean DBC patch: the sea maps' Map.dbc rows (from make_ocean_maps.SEAS), default lights for the seas
without a continent (Light.dbc, client only) and the ship vehicles (HULLS).

Each ship vehicle keeps the steam tank's controls (vehicle 56) with a driver seat placed and framed for its model
(the seats of a stock vehicle on the same model, e.g. vehicle 27 for the Vrykul longboat). The first test map, 1460
(a Map.dbc copy of map 0), is retired: install no longer adds it and removes its server grids. Run with WoW closed.

  python -I make_test_map.py plan              # print what would be written
  python -I make_test_map.py install           # client patch MPQ + server SQL files
  python -I make_test_map.py uninstall         # remove the client patch

Server SQL is written to ../data/sql/db-world/ and applied by hand (module SQL is not auto-applied here); apply
seamless_ship_vehicles.sql before seamless_test_ship.sql and seamless_ships.sql.
"""

from __future__ import annotations

import os
import subprocess
import sys
from pathlib import Path
from typing import NamedTuple

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path.insert(0, str(REPO / "Tools" / "maps_import"))
import lib  # noqa: E402

RETIRED_MAP_ID = 1460  # first test map; its leftover server grids are removed on install
if not os.environ.get("ESTERIA_CLIENT"):
    raise SystemExit("Set ESTERIA_CLIENT to your Esteria client folder (the one holding StormLib.dll and Data)")
CLIENT_DATA = Path(os.environ["ESTERIA_CLIENT"]) / "Data"
# Highest name sorts first and wins (PatchFiles.cpp); 31 Z outranks every installed patch as of 2026-12-01.
PATCH = CLIENT_DATA / ("Patch-" + "Z" * 31 + "SeamlessOcean.MPQ")
CONTAINER = "housing-stage"
SERVER_DATA = "/azerothcore/env/dist/data"
SHIP_SQL_FILE = HERE.parent / "data" / "sql" / "db-world" / "seamless_ship_vehicles.sql"
SEA_SQL_FILE = HERE.parent / "data" / "sql" / "db-world" / "seamless_ocean_maps.sql"
SHIP_VEHICLE = 914600  # test ship; hulls follow (HULLS). Custom rows elsewhere end at 910015.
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


def map_row(db: lib.Dbc, map_id: int, name: str, parent: int, directory: str) -> list[int]:
    """A copy of the parent continent's Map.dbc row (same light/area/expansion) with its own name and Directory."""
    if db.get(map_id) is not None:
        raise SystemExit(f"Map {map_id} already exists; pick another id")
    row = list(db.get(parent))
    row[0] = map_id
    row[1] = db.add_str(directory)
    lib.set_loc(db, row, 5, name, row[21])
    return row


def seas() -> list:
    sys.path.insert(0, str(HERE))  # python -I leaves the script folder off sys.path
    import make_ocean_maps  # imports this module; only needed here

    return make_ocean_maps.SEAS


def sea_rows(db: lib.Dbc) -> list[list[int]]:
    return [map_row(db, s.map_id, s.name, s.row_from, s.directory) for s in seas()]


def light_rows(db: lib.Dbc) -> list[list[int]]:
    """A map-wide light (position and falloff 0) for each sea without a continent, copied from its row_from map's.
    Seas with a continent are lit by it through the client's frame union."""
    rows, next_id = [], max(r[0] for r in db.rows) + 1
    for sea in (s for s in seas() if s.parent_id is None):
        assert not any(r[1] == sea.map_id for r in db.rows), f"Light.dbc already has map {sea.map_id}"
        src = next(r for r in db.rows if r[1] == sea.row_from and not any(r[2:7]))
        rows.append([next_id, sea.map_id] + list(src[2:]))
        next_id += 1
    return rows


SUN_BAND = 9  # LightIntBand band with the colour of the sun, the moon and their glare


def open_sea_skies(light: lib.Dbc, params: lib.Dbc, ints: lib.Dbc, floats: lib.Dbc) -> list[str]:
    """Map-wide lights over open sea draw no skybox. Northrend's default clear weather uses the Howling Fjord skybox
    (Fiord.mdx, cliff walls) that its terrain normally hides; on the Northern Sea (lit by Northrend through the frame
    union) and the corner seas it showed as dark slabs. Each map-wide light of the seas and their lighting maps gets
    a skybox-less copy of its clear-weather params; zone lights keep theirs. Band rows follow the client's numbering
    (params id * 18 - 17.. in LightIntBand, * 6 - 5.. in LightFloatBand).

    A light whose skybox has its own sun and moon colours the client's black (band 9). Without the skybox they need a
    colour again: the copy takes Eastern Kingdoms' (light 1), like the seas lit by it."""
    maps = {s.row_from for s in seas()} | {s.map_id for s in seas()}
    clones: dict[int, int] = {}
    changed = []
    for i, row in enumerate(light.rows):
        if row[1] not in maps or any(row[2:7]):
            continue
        clear = row[7]
        src = params.get(clear)
        if not src or not src[2]:
            continue
        if clear not in clones:
            new = max(r[0] for r in params.rows) + 1
            assert all(ints.get(new * 18 - 17 + k) is None for k in range(18)), new
            assert all(floats.get(new * 6 - 5 + k) is None for k in range(6)), new
            params.rows.append([new, src[1], 0] + list(src[3:]))
            bands = [list(ints.get(clear * 18 - 17 + k)[1:]) for k in range(18)]
            if not any(v & 0xFFFFFF for v in bands[SUN_BAND][17:]):
                bands[SUN_BAND] = list(ints.get(light.get(1)[7] * 18 - 17 + SUN_BAND)[1:])
            ints.rows.extend([new * 18 - 17 + k] + band for k, band in enumerate(bands))
            floats.rows.extend([new * 6 - 5 + k] + list(floats.get(clear * 6 - 5 + k)[1:]) for k in range(6))
            clones[clear] = new
        light.rows[i] = [row[0], row[1]] + list(row[2:7]) + [clones[clear]] + list(row[8:])
        changed.append(f"light {row[0]} (map {row[1]}): clear params {clear} -> {clones[clear]}")
    return changed


def client_files() -> lib.ClientFiles:
    """The client's archives without our own patch: install rebuilds it from what lies underneath."""
    cf = lib.ClientFiles(CLIENT_DATA, HERE)
    # The limousine patch (tools/limousine) sorts above ours and copies our Vehicle rows: rerun its install after ours.
    ignored = {PATCH.name.lower(), ("Patch-" + "Z" * 32 + "Limousine.MPQ").lower()}
    cf.archives = [a for a in cf.archives if a.name.lower() not in ignored]
    return cf.open()


def client_map_dbc() -> tuple[bytes, str]:
    cf = client_files()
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


class Hull(NamedTuple):
    """A player ship's Vehicle row: seats from the model's own vehicle, driver controls from CONTROL_VEHICLE."""
    vehicle: int                  # new Vehicle.dbc id; its driver seat gets the same VehicleSeat id
    model: int                    # vehicle whose seats are attached to this hull's model
    turn: float | None            # m_turnSpeed (rad/s); None keeps the steam tank's
    zoom: tuple[float, float, float]  # driver camera: entering zoom, min, max
    extra: tuple[tuple[float, float, float], ...] = ()  # more passenger seats: offsets from the last seat's attachment


# Player hulls (SeamlessOcean.cpp Hulls); passenger seats per tier: rowboat 1, canoe 3, longboat 6, frigate 7.
HULLS = [
    Hull(914600, MODEL_VEHICLE, None, (25.0, 8.0, 45.0)),                    # GM test ship (longboat)
    Hull(914601, 548, 3.142, (12.0, 4.0, 30.0)),                             # rowboat (human)
    Hull(914602, 616, 3.142, (12.0, 4.0, 30.0)),                             # rowboat (blood elf)
    Hull(914603, 615, 3.142, (12.0, 4.0, 30.0)),                             # skiff (night elf)
    Hull(914604, MODEL_VEHICLE, 2.0, (25.0, 8.0, 45.0)),                     # Vrykul longboats
    Hull(914605, 88, 2.4, (14.0, 5.0, 30.0), ((1.5, 0.0, 0.0), (-1.5, 0.0, 0.0), (-3.0, 0.0, 0.0))),  # canoe
    Hull(914606, 472, 1.2, (45.0, 15.0, 90.0), ((30.0, -10.0, 12.0), (20.0, 10.0, 10.0), (-5.0, 0.0, 12.0))),
    Hull(914607, 471, 1.2, (45.0, 15.0, 90.0), ((25.0, -10.0, 10.0), (20.0, 10.0, 10.0), (5.0, 5.0, 15.0))),
]
EXTRA_SEAT = 914611  # first id for the extra passenger seats


def hull_rows(veh: lib.Dbc, seat: lib.Dbc) -> tuple[list[list[int]], list[list[int]]]:
    """New Vehicle rows and the VehicleSeat rows they add (driver seats, extra passenger seats)."""
    vrows, srows, next_extra = [], [], EXTRA_SEAT
    ctrl = veh.get(CONTROL_VEHICLE)
    driver = seat.get(ctrl[6])
    for hull in HULLS:
        if veh.get(hull.vehicle) is not None or seat.get(hull.vehicle) is not None:
            raise SystemExit(f"Vehicle/seat {hull.vehicle} already exists; pick other ids")
        model = veh.get(hull.model)
        seats = [x for x in model[6:14] if x]
        srow = list(seat.get(seats[0]))
        srow[0] = hull.vehicle
        for i in (1, 41, 44, 45):  # Flags (CAN_CONTROL...), VehicleAbilityDisplay, UiSkin, FlagsB
            srow[i] = driver[i]
        # The source seats lock the camera near the seat; let the driver zoom out over the hull.
        srow[1] |= 0x01000000  # VEHICLE_SEAT_FLAG_ENABLE_VEHICLE_ZOOM
        srow[55:58] = [lib.f2u(z) for z in hull.zoom]  # CameraEnteringZoom, CameraSeatZoomMin/Max
        srows.append(srow)
        ids = [hull.vehicle] + seats[1:]
        for offset in hull.extra:
            extra = list(seat.get(seats[-1]))
            assert seat.get(next_extra) is None, next_extra
            extra[0] = next_extra
            extra[3:6] = [lib.f2u(v) for v in offset]  # AttachmentOffsetX/Y/Z
            srows.append(extra)
            ids.append(next_extra)
            next_extra += 1
        assert len(ids) <= 8, hull
        vrow = list(ctrl)
        vrow[0] = hull.vehicle
        if hull.turn is not None:
            vrow[2] = lib.f2u(hull.turn)
        vrow[6:14] = ids + [0] * (8 - len(ids))
        for i in (14, 17, 33):  # mouse-look pitch, camera pitch/yaw offsets
            vrow[i] = model[i]
        # CameraFadeDistScalarMin/Max: the client fades the vehicle while the camera is within scalar x model
        # radius; the longboat is so large that 1.0/1.5 hid it (and its driver) permanently.
        vrow[15] = vrow[16] = lib.f2u(0.0)
        vrows.append(vrow)
    return vrows, srows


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


def in_data_volume(script: str) -> None:
    """The server mounts the client-data volume read-only, so write through a throwaway container."""
    image = subprocess.run(["docker", "inspect", CONTAINER, "--format", "{{.Config.Image}}"], capture_output=True,
                           text=True, check=True).stdout.strip()
    volume = subprocess.run(["docker", "inspect", CONTAINER, "--format",
                             '{{range .Mounts}}{{if eq .Destination "' + SERVER_DATA + '"}}{{.Name}}{{end}}{{end}}'],
                            capture_output=True, text=True, check=True).stdout.strip()
    # Script on stdin: thousands of grid copies exceed the Windows command-line limit (32 KB) as an argument.
    subprocess.run(["docker", "run", "--rm", "-i", "-u", "0", "--entrypoint", "sh", "-v", f"{volume}:/data", image,
                    "-s"], input=script.replace("; ", "\n").encode(), check=True)  # bytes: no CRLF for sh


def main() -> None:
    action = sys.argv[1] if len(sys.argv) > 1 else "plan"
    if action == "uninstall":
        if PATCH.exists():
            PATCH.unlink()
        print("removed client patch; drop the map_dbc / vehicle rows by hand if applied")
        return

    if action == "install" and PATCH.exists():
        PATCH.unlink()  # ours: rebuild from the Map.dbc underneath it

    raw, provider = client_map_dbc()
    client = lib.Dbc(raw)
    client.rows.extend(sea_rows(client))
    server = server_map_dbc()
    server_sea_rows = sea_rows(server)
    cf = client_files()
    cveh, cseat = client_dbc(cf, "Vehicle"), client_dbc(cf, "VehicleSeat")
    clight = client_dbc(cf, "Light")
    new_lights = light_rows(clight)
    clight.rows.extend(new_lights)
    lparams, lints, lfloats = (client_dbc(cf, n) for n in ("LightParams", "LightIntBand", "LightFloatBand"))
    skies = open_sea_skies(clight, lparams, lints, lfloats)
    vrows, seat_rows = hull_rows(cveh, cseat)
    cveh.rows.extend(vrows)
    cseat.rows.extend(seat_rows)
    sveh, sseat = server_dbc("Vehicle"), server_dbc("VehicleSeat")
    server_vrows, server_seat_rows = hull_rows(sveh, sseat)
    print(f"client Map.dbc provider: {provider} ({len(client.rows)} rows after add, sea maps "
          f"{[r[0] for r in server_sea_rows]})")
    print(f"client Vehicle.dbc provider: {cf.provider('DBFilesClient/Vehicle.dbc')}; hull vehicles "
          + ", ".join(f"{r[0]} seats {[x for x in r[6:14] if x]}" for r in vrows))
    print(f"client Light.dbc provider: {cf.provider('DBFilesClient/Light.dbc')}; new lights "
          f"{[(r[0], r[1]) for r in new_lights]}; skybox removed: {skies}")
    print(f"patch: {PATCH.name}; server rows from container {CONTAINER}")
    if action != "install":
        return

    storm = lib.storm()
    storm.create_archive(PATCH, {"DBFilesClient\\Map.dbc": client.to_bytes(),
                                 "DBFilesClient\\Vehicle.dbc": cveh.to_bytes(),
                                 "DBFilesClient\\VehicleSeat.dbc": cseat.to_bytes(),
                                 "DBFilesClient\\Light.dbc": clight.to_bytes(),
                                 "DBFilesClient\\LightParams.dbc": lparams.to_bytes(),
                                 "DBFilesClient\\LightIntBand.dbc": lints.to_bytes(),
                                 "DBFilesClient\\LightFloatBand.dbc": lfloats.to_bytes()})
    handle = lib.open_ro(PATCH)
    sea_id = server_sea_rows[0][0]
    assert lib.Dbc(storm.read(handle, "DBFilesClient\\Map.dbc")).get(sea_id) is not None, "patch read-back failed"
    assert lib.Dbc(storm.read(handle, "DBFilesClient\\Vehicle.dbc")).get(SHIP_VEHICLE) == vrows[0], "read-back failed"
    seat_cols, veh_cols = db_columns("vehicleseat_dbc"), db_columns("vehicle_dbc")
    SHIP_SQL_FILE.write_text("-- Ship vehicles: the test ship and the player hulls (generated by "
                             "tools/make_test_map.py; apply before seamless_test_ship.sql and seamless_ships.sql).\n"
                             + "".join(insert_sql("vehicleseat_dbc", seat_cols, sseat, r) for r in server_seat_rows)
                             + "".join(insert_sql("vehicle_dbc", veh_cols, sveh, r) for r in server_vrows),
                             encoding="utf-8", newline="\n")
    SEA_SQL_FILE.write_text("-- Seamless Ocean sea maps (generated by tools/make_test_map.py from "
                            "make_ocean_maps.SEAS).\n"
                            + "".join(insert_sql("map_dbc", columns(), server, r) for r in server_sea_rows)
                            + f"DELETE FROM `map_dbc` WHERE `ID` = {RETIRED_MAP_ID};\n",
                            encoding="utf-8", newline="\n")
    in_data_volume(f"rm -f /data/maps/{RETIRED_MAP_ID}????.map")
    print(f"installed {PATCH}, wrote {SEA_SQL_FILE} and {SHIP_SQL_FILE}, removed map {RETIRED_MAP_ID} grids")


if __name__ == "__main__":
    main()
