#!/usr/bin/env python3
"""Give the rideable Pokemon models (src/BattlemonRide.cpp RIDEABLE) a mount point so a rider shows on them.

    python tools/stage_ride_mounts.py stage --out G:/housing-build/stage/battlemon-ride-<date>
    python tools/stage_ride_mounts.py install G:/housing-build/stage/battlemon-ride-<date>   (WoW closed)

The converted Battlemon M2s have no attachments, and the client draws a rider only at the mount's attachment 0
(a stock horse has it on its spine bone), so riding one hid the player. Stage reads the copy of each model the client
uses, appends one attachment (id 0, on the bone that carries the top of the back, at that point in the bind pose, so
the rider moves with the body) plus the attachment lookup, and packs the patched files into their own archive, which
sorts above Patch-ZzzzBattlemon.MPQ. Geometry, skins and textures are untouched; the overworld models change only by
the extra attachment.

A mount always draws at its display's own scale (the overworld sizes Pokemon with the object scale instead, and the
models are built 1 yard tall), so stage also adds a mount display per model, RIDE_OFFSET + the Pokemon's display, at
the species' real height kept between MIN_METERS and MAX_METERS so a trainer fits on it (same yards per meter as
BattlemonOverworld.HumanYards / HumanMeters). They go in a clone of the client registry overlay (`tables=` in
Data/Retail/RetailCasc.ini); the server only sends the id (src/BattlemonRide.cpp RideDisplayOffset), so it needs no
DBC rows. Undo: copy install-backup/RetailCasc.ini back and delete the archive from Data.

Seats set in game with the Ride Fitter (/bm ridefit; world table battlemon_ride_seat, offsets per mount display in model
units on top of attachment 0, and a bone, -1 for the one under the seat) are baked in, on top of the seats baked
before (data/ride_seats.json, the record of every baked seat, since each stage starts from the original models):
stage moves each model's mount point by its seat and onto its bone (the client's pick for -1: the heaviest bone of
the nearest vertex); install records the seats in that file and deletes the rows it baked (only if nobody changed
them since), so the client does not add them twice.

Flying mounts also get their Pixelmon flight clip as FlyStand / FlyRun (tools/pixelmon/fly_clip.py; needs the
Pixelmon jar unpacked at --pixelmon), so the client's mount flight picker shows them flying instead of standing. A
species whose flight uses a different mesh in Pixelmon (Pidgeot, the legendary birds...) is listed as skipped.
"""
import argparse
import csv
import ctypes
import hashlib
import json
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import stage_achievements as sa  # noqa: E402  (client patch order and the StormLib wrapper)
sys.path.insert(0, str(HERE / "pixelmon"))

icons = sa.icons
CLIENT = sa.CLIENT
ARCHIVE = "Patch-ZzzzBattlemonRide.MPQ"
SRC = HERE.parent / "src"
B = "\\"
RIDE_OFFSET = 400000          # src/BattlemonRide.cpp RideDisplayOffset
SEATS_FILE = HERE.parent / "data/ride_seats.json"  # mount display -> [x, y, z, bone] baked into the models
YARDS_PER_METER = 2.03 / 1.80  # BattlemonOverworld.HumanYards / HumanMeters
MIN_METERS, MAX_METERS = 1.6, 3.5


def rideable_species():
    text = (SRC / "BattlemonRide.cpp").read_text(encoding="utf-8")
    body = text[text.index("RIDEABLE[] = {"):]
    body = body[:body.index("};")]
    return re.findall(r'\{"([A-Z0-9]+)", Ride::', body)


def baked_seats():
    return {int(k): tuple(v) for k, v in json.loads(SEATS_FILE.read_text()).items()} if SEATS_FILE.exists() else {}


def combine(baked, row):
    """A Ride Fitter row is relative to the installed model, which already has the baked seat: offsets add up, and
    the row's bone (-1 automatic included) replaces the baked one."""
    if not row:
        return baked
    if not baked:
        return row
    return (*(round(b + r, 4) for b, r in zip(baked[:3], row[:3])), row[3])


def flying_species():
    text = (SRC / "BattlemonRide.cpp").read_text(encoding="utf-8")
    return set(re.findall(r'\{"([A-Z0-9]+)", Ride::Fly\}', text))


def appearances():
    """form -> [(display, shiny), ...] from src/BattlemonModelCatalog.h."""
    out = {}
    for form, shiny, display in re.findall(r"\{(\d+), (true|false), (\d+)\}",
                                           (SRC / "BattlemonModelCatalog.h").read_text(encoding="utf-8")):
        out.setdefault(int(form), []).append((int(display), shiny == "true"))
    return out


class Flight:
    """Adds the Pixelmon flight clip to a flying mount's M2 (tools/pixelmon/fly_clip.py)."""

    def __init__(self, pixelmon):
        import catalog
        import fly_clip
        self.catalog, self.fly_clip, self.source = catalog, fly_clip, Path(pixelmon)
        self.meshes = {}
        with (CLIENT / "Interface/AddOns/Battlemon/Data/csv/forms.csv").open(encoding="utf-8-sig") as f:
            self.forms = {int(r["id"]): r for r in csv.DictReader(f)}
        self.species = {}
        for path in (self.source / "data/pixelmon/species").glob("*.json"):
            data = json.loads(path.read_text(encoding="utf8"))
            self.species[int(data["dex"])] = data
        if not self.species:
            raise SystemExit(f"no Pixelmon species under {self.source}; pass --pixelmon")

    def add(self, data, form, shiny, variant=""):
        """(patched data, None) or (data, why it was skipped)."""
        row = self.forms.get(form)
        try:
            # A "(Flying)" form (the model a spread-wing flyer swaps to in the air) already loops its flight as Stand.
            if variant.endswith(":flying"):
                return self.fly_clip.add_fly(data, None), None
            if not row or int(row["species_id"]) not in self.species:
                raise self.fly_clip.Mismatch("form not in the Pixelmon catalog")
            appearance = self.catalog.resolve_appearance(self.source, row, self.species[int(row["species_id"])],
                                                         shiny)
            # Normal and shiny share mesh and clips: prepare each once.
            key = (appearance.get('model'), appearance.get('fly_animation'), str(appearance.get('animations')),
                   appearance.get('fps'), str(appearance.get('source_transform')))
            if key not in self.meshes:
                self.meshes[key] = self.fly_clip.fly_mesh(appearance)
            return self.fly_clip.add_fly(data, self.meshes[key]), None
        except (self.fly_clip.Mismatch, self.catalog.Unsupported) as error:
            return data, str(error)


def mysql(db, sql):
    return subprocess.run(["docker", "exec", "ac-database", "mysql", "-uroot", "-ppassword", "-N", "-e", sql, db],
                          capture_output=True, text=True, check=True).stdout


def saved_seats(db):
    """mount display -> (x, y, z, bone) from the Ride Fitter."""
    out = mysql(db, "SELECT display, x, y, z, bone FROM battlemon_ride_seat")
    rows = [line.split("\t") for line in out.splitlines() if line.strip()]
    return {int(r[0]): (float(r[1]), float(r[2]), float(r[3]), int(r[4])) for r in rows}


def nearest_bone(data, point):
    """The heaviest-weighted bone of the vertex nearest point (as the client's NearestSeatBone)."""
    count, offset = struct.unpack_from("<II", data, 0x3C)
    best, bone = None, 0
    for i in range(count):
        x, y, z, w0, w1, w2, w3, b0, b1, b2, b3 = struct.unpack_from("<3f4B4B", data, offset + 48 * i)
        d = (x - point[0]) ** 2 + (y - point[1]) ** 2 + (z - point[2]) ** 2
        if best is None or d < best:
            weights = [w0, w1, w2, w3]
            best, bone = d, [b0, b1, b2, b3][weights.index(max(weights))]
    return bone


def forms_of(species, db):
    names = ",".join("'" + s + "'" for s in species)
    sql = (f"SELECT f.id, s.internal_name, COALESCE(s.height, 0), COALESCE(f.variant, '') FROM battlemon_forms f "
           f"JOIN battlemon_species s ON s.id = f.species_id WHERE s.internal_name IN ({names})")
    out = mysql(db, sql)
    rows = [line.split("\t") for line in out.splitlines() if line.strip()]
    return {int(r[0]): (r[1], float(r[2]), r[3] if len(r) > 3 else "") for r in rows}


def ride_scale(meters):
    return round(min(max(meters, MIN_METERS), MAX_METERS) * YARDS_PER_METER, 3)


def add_ride_rows(registry_data, source_rows, source_strings, scales):
    """Registry CreatureDisplayInfo with a copy of each Pokemon display at RIDE_OFFSET + id and its mount scale
    (replacing an earlier run's); every other row comes back unchanged."""
    rows, pool = icons.native.wdbc(registry_data, 16)
    # An earlier run's rows are exactly the ids this one writes (Pokemon displays reach 400979, so ride ids do too).
    ours = {RIDE_OFFSET + display for display in scales}
    keep = [r for r in rows if r[0] not in ours]
    pool = bytearray(pool)
    taken = {r[0] for r in keep} | set(source_rows)
    added = []
    for display, scale in sorted(scales.items()):
        row = list(source_rows[display])
        row[0] = RIDE_OFFSET + display
        if row[0] in taken:
            raise SystemExit(f"display {row[0]} already exists")
        row[4] = struct.unpack("<I", struct.pack("<f", scale))[0]
        for c in (6, 7, 8):  # texture variation strings move to this table's pool
            text = source_strings[row[c]:].split(b"\0", 1)[0]
            row[c] = len(pool) if text else 0
            if text:
                pool.extend(text + b"\0")
        added.append(row)
    data = (struct.pack("<4s4I", b"WDBC", len(keep) + len(added), 16, 64, len(pool))
            + b"".join(struct.pack("<16I", *r) for r in keep + added) + bytes(pool))
    assert icons.native.wdbc(data, 16)[0][:len(keep)] == keep
    return data


class Client:
    def __init__(self):
        self.storm = icons.cars_mount_pack.Storm(icons.STORM_DLL)
        self.handles = []
        for path in sa.patch_order() + [CLIENT / "Data" / n for n in ["lichking.MPQ", "expansion.MPQ", "common-2.MPQ",
                                                                         "common.MPQ"]]:
            if path.name == ARCHIVE:
                continue
            h = icons.cars_mount_pack.H()
            # Read-only, so a running client does not block it.
            if self.storm.dll.SFileOpenArchive(str(path), 0, 0x100, ctypes.byref(h)):
                self.handles.append((path, h))

    def read(self, name):
        for path, h in self.handles:
            try:
                data = self.storm.read(h, name)
            except Exception:  # noqa: BLE001 - not in this archive
                continue
            if data:
                return path, data
        return None, None

    def dbc(self, name):
        _, d = self.read("DBFilesClient" + B + name)
        n, fields, size, _ = struct.unpack_from("<4I", d, 4)
        rows = {}
        for i in range(n):
            r = struct.unpack_from(f"<{fields}I", d, 20 + i * size)
            rows[r[0]] = r
        return rows, d[20 + n * size:]


def current_registry():
    config = (CLIENT / "Data/Retail/RetailCasc.ini").read_text()
    values = dict(line.split("=", 1) for line in config.splitlines() if "=" in line and not line.startswith("#"))
    return CLIENT / "Data/Retail" / values["tables"], config


def mount_point(data):
    """(bone, x, y, z): the top of the back in the bind pose and the bone that carries it."""
    count, offset = struct.unpack_from("<II", data, 0x3C)
    verts = []
    for i in range(count):
        x, y, z, w0, w1, w2, w3, b0, b1, b2, b3 = struct.unpack_from("<3f4B4B", data, offset + 48 * i)
        weights = [(w0, b0), (w1, b1), (w2, b2), (w3, b3)]
        verts.append((x, y, z, max(weights)[1]))
    xs, ys, zs = [v[0] for v in verts], [v[1] for v in verts], [v[2] for v in verts]
    length, height = max(xs) - min(xs), max(zs) - min(zs)
    cx, cy = (max(xs) + min(xs)) / 2, (max(ys) + min(ys)) / 2
    if height > 1.3 * length:
        # Upright (Charizard, Nidoking...): on the back at shoulder height, not on the head.
        target = min(zs) + 0.7 * height
        band = [v for v in verts if abs(v[2] - target) < 0.08 * height]
        x, y, z, bone = min(band, key=lambda v: v[0])
        return bone, x, cy, z
    column = [v for v in verts if abs(v[0] - cx) <= 0.2 * length]
    x, y, z, bone = max(column, key=lambda v: v[2])
    return bone, cx, cy, z


def add_mount_point(data, seat=(0.0, 0.0, 0.0, -1)):
    if data[:8] != b"MD20" + struct.pack("<I", 264):
        raise ValueError("expected a WotLK M2")
    if struct.unpack_from("<I", data, 0xF0)[0]:
        raise ValueError("already has attachments")
    bone, x, y, z = mount_point(data)
    if seat[:3] != (0.0, 0.0, 0.0) or seat[3] >= 0:
        x, y, z = x + seat[0], y + seat[1], z + seat[2]
        bone = seat[3] if seat[3] >= 0 else nearest_bone(data, (x, y, z))
    sequences = struct.unpack_from("<I", data, 0x1C)[0]
    out = bytearray(data)

    def add(blob, align=4):
        out.extend(b"\0" * (-len(out) % align))
        start = len(out)
        out.extend(blob)
        return start

    # Visible (1) through every sequence: one key at time 0 per sequence.
    times = add(struct.pack("<I", 0))
    value = add(struct.pack("<B", 1))
    time_arrays = add(b"".join(struct.pack("<II", 1, times) for _ in range(sequences)))
    value_arrays = add(b"".join(struct.pack("<II", 1, value) for _ in range(sequences)))
    attachment = struct.pack("<IHH3f", 0, bone, 0, x, y, z) + struct.pack("<hhIIII", 0, -1, sequences, time_arrays,
                                                                          sequences, value_arrays)
    struct.pack_into("<II", out, 0xF0, 1, add(attachment))
    struct.pack_into("<II", out, 0xF8, 1, add(struct.pack("<h", 0)))
    return bytes(out), (bone, round(x, 3), round(y, 3), round(z, 3))


def selftest():
    # Ten-vertex box on bone 3 (top at z 2), one sequence: the point lands on top, the header points at it.
    head = bytearray(304)
    head[:8] = b"MD20" + struct.pack("<I", 264)
    struct.pack_into("<I", head, 0x1C, 1)
    verts = b"".join(struct.pack("<3f4B4B3f2f2f", x, y, z, 255, 0, 0, 0, 3, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0)
                     for x in (-1, 0, 1) for y in (-0.3, 0.3) for z in (0, 2) if not (x == 0 and z == 0))
    struct.pack_into("<II", head, 0x3C, len(verts) // 48, 304)
    patched, point = add_mount_point(bytes(head) + verts)
    assert point == (3, 0.0, 0.0, 2.0), point
    assert add_mount_point(bytes(head) + verts, (0.25, 0.0, -0.5, -1))[1] == (3, 0.25, 0.0, 1.5)
    assert add_mount_point(bytes(head) + verts, (0.0, 0.0, 0.0, 7))[1][0] == 7
    n, ofs = struct.unpack_from("<II", patched, 0xF0)
    assert n == 1 and struct.unpack_from("<IH", patched, ofs) == (0, 3)
    assert combine((0.25, 0.0, -0.4, -1), (0.05, 0.0, -0.03, 2)) == (0.3, 0.0, -0.43, 2)
    assert combine(None, (1, 2, 3, -1)) == (1, 2, 3, -1) and combine((1, 2, 3, 4), None) == (1, 2, 3, 4)
    assert ride_scale(1.9) == round(1.9 * YARDS_PER_METER, 3) and ride_scale(0.5) == ride_scale(MIN_METERS)


def stage(args):
    selftest()
    species = rideable_species()
    forms = forms_of(species, args.db)
    missing = sorted(set(species) - {v[0] for v in forms.values()})
    if missing:
        raise SystemExit("not in battlemon_species: " + ", ".join(missing))
    looks = appearances()
    flyers = flying_species()
    flight = Flight(args.pixelmon)
    flown, grounded = {}, {}
    rows = saved_seats(args.db)
    before = baked_seats()
    seats = {k: combine(before.get(k), rows.get(k)) for k in set(before) | set(rows)}
    baked = {}
    client = Client()
    displays, display_strings = client.dbc("CreatureDisplayInfo.dbc")
    models, strings = client.dbc("CreatureModelData.dbc")
    files, points = {}, {}
    scales = {}
    for form, (name, meters, variant) in sorted(forms.items()):
        for display, shiny in looks.get(form, []):
            row = displays.get(display)
            if not row:
                continue
            scales[display] = ride_scale(meters)
            raw = strings[models[row[1]][2]:].split(b"\0", 1)[0].decode("ascii")
            path = re.sub(r"\.(mdx|mdl)$", ".m2", raw, flags=re.I)
            if path.lower() in {p.lower() for p in files}:
                continue
            source, data = client.read(path)
            if not data:
                raise SystemExit(f"{name} form {form}: {path} is not in the client")
            seat = seats.get(RIDE_OFFSET + display, (0.0, 0.0, 0.0, -1))
            if RIDE_OFFSET + display in seats:
                baked[str(RIDE_OFFSET + display)] = seat
            if name in flyers:
                data, skipped = flight.add(data, form, shiny, variant)
                (grounded if skipped else flown)[path] = skipped or "FlyStand + FlyRun"
            files[path], point = add_mount_point(data, seat)
            points[path] = {"species": name, "form": form, "display": display, "from": str(source), "point": point,
                            "mount_scale": scales[display]}
    registry, config = current_registry()
    table = add_ride_rows((registry / "creaturedisplayinfo.dbc").read_bytes(), displays, display_strings, scales)
    args.out.mkdir(parents=True)
    shutil.copytree(registry, args.out / "registry")
    (args.out / "registry/creaturedisplayinfo.dbc").write_bytes(table)
    revision = "battlemon-ride-" + hashlib.sha256(table).hexdigest()[:12]
    archive = args.out / ARCHIVE
    client.storm.create_archive(archive, files)
    handle = client.storm.open_archive(archive)
    for name, data in files.items():
        assert client.storm.read(handle, name) == data, name
    receipt = {"archive": str(archive), "models": len(files), "species": len(species), "revision": revision,
               "registry_base": str(registry), "config_before": config, "mount_displays": len(scales), "db": args.db,
               "flight_clips": len(flown), "flight_skipped": grounded,
               "baked_seats": baked, "fitter_rows": {str(k): v for k, v in rows.items()},
               "sha256": hashlib.sha256(archive.read_bytes()).hexdigest(), "points": points,
               "state": "staged; not installed"}
    (args.out / "receipt.json").write_text(json.dumps(receipt, indent=1) + "\n")
    print(json.dumps({k: v for k, v in receipt.items() if k not in ("points", "config_before")}, indent=1))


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
    # Same mount displays as an earlier install (only the models changed): that registry is already in place.
    target = CLIENT / "Data/Retail/Registries" / receipt["revision"]
    if not target.exists():
        shutil.copytree(args.stage / "registry", target)
    elif ((target / "creaturedisplayinfo.dbc").read_bytes()
          != (args.stage / "registry/creaturedisplayinfo.dbc").read_bytes()):
        raise SystemExit(f"{target} exists with different rows")
    lines = ["tables=Registries/" + receipt["revision"] if line.startswith("tables=") else line
             for line in config.splitlines()]
    (CLIENT / "Data/Retail/RetailCasc.ini").write_text("\n".join(lines) + "\n", encoding="utf-8")
    shutil.copy2(receipt["archive"], CLIENT / "Data" / ARCHIVE)
    # The seats are in the models now: drop the rows that still hold exactly what was baked.
    # Every seat in these models goes on record; the Ride Fitter rows they absorbed are dropped (unless changed since).
    record = {str(k): list(v) for k, v in baked_seats().items()}
    record.update(receipt.get("baked_seats", {}))
    SEATS_FILE.write_text(json.dumps(dict(sorted(record.items(), key=lambda kv: int(kv[0]))), indent=1) + "\n")
    for display, (x, y, z, bone) in receipt.get("fitter_rows", {}).items():
        mysql(receipt["db"], f"DELETE FROM battlemon_ride_seat WHERE display = {int(display)} AND bone = {int(bone)} "
                             f"AND ABS(x - {x}) < 0.0001 AND ABS(y - {y}) < 0.0001 AND ABS(z - {z}) < 0.0001")
    receipt["state"] = "installed; RetailCasc.ini backup in install-backup"
    (args.stage / "receipt.json").write_text(json.dumps(receipt, indent=1) + "\n")
    print("installed", receipt["revision"], "- undo: copy install-backup/RetailCasc.ini back and delete",
          CLIENT / "Data" / ARCHIVE)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="command", required=True)
    s = sub.add_parser("stage")
    s.add_argument("--out", type=Path, required=True)
    s.add_argument("--db", default="housing_dev_world")
    s.add_argument("--pixelmon", default="G:/Downloads/Pixelmon-1.21.1-9.4.0-universal")
    i = sub.add_parser("install")
    i.add_argument("stage", type=Path)
    args = ap.parse_args()
    {"stage": stage, "install": install}[args.command](args)


if __name__ == "__main__":
    main()
