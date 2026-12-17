"""Native Retail Shipwright expansion. Art poses match ShipArt.h, distances in scaled yards."""
import numpy as np
import stage_ships as s

# entry: art, tier, quarter turns about Z, forward offset, lift, deck ceiling
FLEET = {
    9610009: (s.Art(3630010, 1542607, 0.205, 15, "Kul Tiran Sloop"), 3, 0, 0, 0, 6),
    9610060: (s.Art(3630011, 1659375, 1, 1, "Kul Tiran Rowboat"), 1, 0, 0, 0, 2),
    9610061: (s.Art(3630012, 1260850, 1, 1, "Nightborne Gondola"), 1, 0, 0, 0.6, 2.5),
    9610062: (s.Art(3630013, 1100086, 1.35, 1, "Night Elf Boat"), 1, 1, 0, 0, 2),
    9610063: (s.Art(3630014, 3036177, 1, 1, "Fae Boat"), 1, 0, 0, 0, 2.6),
    9610064: (s.Art(3630015, 3950886, 1.65, 1, "Tuskarr Sailboat"), 2, 0, 0, 0.35, 3),
    9610065: (s.Art(3630016, 6129712, 0.43, 2, "Vrykul Longship"), 2, 0, 0, 0.6, 4),
    9610066: (s.Art(3630017, 1130223, 0.43, 1, "Vrykul Ghostship"), 2, 0, 15, 1.65, 5),
    9610067: (s.Art(3630018, 1867821, 1.45, 1, "Kul Tiran Barge"), 3, 0, 0, 0.5, 4),
    9610068: (s.Art(3630019, 347782, 1.45, 1, "Goblin Riverboat"), 3, 0, 0, 0, 6),
    9610069: (s.Art(3630020, 531278, 0.55, 10, "Horde Sailing Ship"), 4, 1, 0, 0, 11),
    9610070: (s.Art(3630021, 531274, 0.55, 10, "Alliance Sailing Ship"), 4, 2, 0, 0, 10),
    9610071: (s.Art(3630022, 1447830, 0.72, 6, "Pirate Ship"), 5, 2, 0, 0, 11),
    9610072: (s.Art(3630023, 1126116, 0.8, 13, "Alliance Cargo Ship"), 5, 2, 0, 0, 16),
    9610073: (s.Art(3630024, 627477, 2.2, 1, "Darkspear Troll Canoe"), 2, 0, 0, 1.05, 2.5),
    9610074: (s.Art(3630025, 333243, 1.12, 1, "Zandalari Covered Transport Boat"), 2, 1, 0, 1.1, 2.5),
    9610075: (s.Art(3630026, 804510, .82, 1, "Zandalari Rowboat"), 1, 0, 0, .88, 2),
    9610076: (s.Art(3630027, 1699814, .55, 7, "Small Zandalari Destroyer"), 4, 2, 0, 0, 10),
    9610077: (s.Art(3630028, 1699695, .39, 12, "Zandalari Destroyer"), 5, 0, 0, 0, 24),
}


WORLD_SHIPS = {1699814, 1699695}


def chunks(b):
    import struct
    off = 0
    while off + 8 <= len(b):
        key, n = struct.unpack_from("<4sI", b, off)
        yield key[::-1].decode(), b[off+8:off+8+n]
        off += 8+n


def words(b):
    return np.frombuffer(b, "<u4").tolist()


def groups(st, fdid):
    root = dict(chunks(st.read_file_id(fdid)))
    return words(root["GFID"])[:words(root["MOHD"])[1]]


def world_shape(st, art):
    import struct
    root = dict(chunks(st.read_file_id(art.fdid)))
    files = {art.fdid, *groups(st, art.fdid)}
    for offset in (3, 6, 9):
        files.update(words(root["MOMT"])[offset::16])
    # The moving object uses only the global doodad set, including both sails.
    refs = words(root["MODI"])
    start, count = words(root["MODS"])[5:7]
    for ref in words(root["MODD"])[::10][start:start+count]:
        model = refs[ref & 0xffffff]
        files.add(model)
        data = dict(s.chunks(st.read_file_id(model)))
        assert "SKID" not in data and "AFID" not in data
        for tag in ("SFID", "TXID"):
            files.update(words(data.get(tag, b"")))
    box = struct.unpack_from("<6f", root["MOHD"], 36)
    return s.Shape(sorted(files - {0}), box, SPANS[ARTS.index(art)][1]/art.scale)


def model_rows(cmd, cdi, shapes):
    models, displays = s.model_rows(cmd, cdi, shapes, ARTS)
    for art, row in zip(ARTS, models):
        if art.fdid in WORLD_SHIPS:
            # The vehicle carries a native map object. Its M2 is the client invisible stalker.
            row[2] = cmd.get(cdi.get(11686)[1])[2]
    return models, displays


def pose(entry, triangles):
    _, _, turns, x, z, _ = FLEET[entry]
    t = triangles.copy()
    for _ in range(turns):
        t[..., :2] = np.stack((-t[..., 1], t[..., 0]), axis=-1)
    t += [x, 0, z]
    return t



# Sample exposed points inside the actual generated deck, preserving the tier's seat order.
def layout(entry, tier, length, beam):
    import re
    data = (s.HERE.parent / "src/ShipDecks.inl").read_text().split(f"case {entry}:")[1].split("};")[0]
    faces = np.array([list(map(int, re.findall(r"-?\d+", line))) for line in data.splitlines()
                      if line.startswith("        {")]).reshape(-1, 3, 3) / 100
    a, b, c = faces.transpose(1, 0, 2)
    inv = np.linalg.inv(np.stack([(b-a)[:, :2], (c-a)[:, :2]], axis=2))

    def seat(x, y):
        for dx, dy in probes:
            xy = [x * length + dx, y * beam + dy]
            u, v = np.einsum("ijk,ik->ij", inv, xy - a[:, :2]).T
            hit = (u >= 0) & (v >= 0) & (u + v <= 1)
            if hit.any():
                height = a[:, 2] + u * (b-a)[:, 2] + v * (c-a)[:, 2]
                if height[hit].max() > .25:
                    return (*xy, float(height[hit].max()))
        raise ValueError((entry, x, y))

    probes = sorted([(i/5, j/5) for i in range(-15, 16) for j in range(-15, 16)],
                    key=lambda p: p[0]**2 + p[1]**2)
    helm = seat(-1, 0)
    if tier == 1:
        return [helm, seat(.8, 0)], []
    crew = [seat(x, side*.42) for x in (-.5, 0, .5) for side in (1, -1)]
    if tier == 2:
        return [helm] + crew, []
    guns = [seat(x, side) for x in (0, .55, -.55) for side in (1, -1)]
    if tier == 3:
        return [helm] + crew[:4] + [seat(.65, 0)] + guns[:2], []
    if tier == 4:
        return [helm] + crew[:2] + [seat(.8, 0)] + guns[:4], []
    center = seat(0, 0)
    upper = [tuple(np.subtract(seat(x, side*.42), center))
             for x in (-.65, -.23, .23, .65) for side in (1, -1)]
    return [helm, center] + guns, upper


# Distance from center to helm and usable half-beam, in yards.
SPANS = [(7, 2.6), (2, 1), (2.8, 1), (1.4, .6), (2.6, 1), (3, 1.55), (7, 1.6),
         (7, 1.6), (6, 3.4), (5, 3.4), (10, 4.2), (15, 5), (18, 6), (17, 5.8),
         (4, 1), (4, 1), (2, .8), (16, 4.5), (26, 6)]
ARTS = [row[0] for row in FLEET.values()]
HULLS = [s.NewHull(914710+i if i < 14 else 914820+i-14, entry, art.display, (0, 3.142, 2, 1.8, 1.2, .9)[tier], str(tier),
                   (float(10+10*tier), 5., float(60+20*tier)), {12: 914724, 13: 914725, 18: 914825}.get(i, 0))
         for i, (entry, (art, tier, *_)) in enumerate(FLEET.items())]


def vehicle_rows(vehicle, seats, shapes):
    def offsets(art, shape, tier):
        i = ARTS.index(art)
        return layout(HULLS[i].entry, int(tier), *SPANS[i])
    vehicles, rows = [], []
    for hulls, first in ((HULLS[:14], 914730), (HULLS[14:], 914830)):
        vr, sr = s.vehicle_rows(vehicle, seats, shapes, arts=ARTS, hulls=hulls, first=first, layout_fn=offsets)
        vehicles.extend(vr)
        rows.extend(sr)
    assert len({r[0] for r in rows}) == len(rows)
    return vehicles, rows


ARCHIVE = s.ARCHIVE.replace("SeamlessShips", "ShipwrightFleet")


def package():
    st = s.casc()
    shapes = {a.display: world_shape(st, a) if a.fdid in WORLD_SHIPS else s.shape(st, a) for a in ARTS}
    cf = s.lib.ClientFiles(s.CLIENT_DATA, s.m.HERE)
    cf.archives = [p for p in cf.archives if p.name.lower() != ARCHIVE.lower()]
    cf.open()
    veh, seat, cmd, cdi = [s.m.client_dbc(cf, n) for n in
                           ("Vehicle", "VehicleSeat", "CreatureModelData", "CreatureDisplayInfo")]
    vr, sr = vehicle_rows(veh, seat, shapes)
    files = {f"DBFilesClient\\{name}.dbc": s.with_ours(db, rows, name).to_bytes()
             for name, db, rows in [("Vehicle", veh, vr), ("VehicleSeat", seat, sr)]}
    for f in sorted({i for shape in shapes.values() for i in shape.files}):
        files[s.retail_key(f)] = st.read_file_id(f)
        assert files[s.retail_key(f)]
    registry, config = s.registry_tool.current_registry()
    models, displays = model_rows(cmd, cdi, shapes)
    blobs = {}
    for name, base, rows in [("creaturemodeldata.dbc", cmd, models), ("creaturedisplayinfo.dbc", cdi, displays)]:
        db = s.lib.Dbc((registry / name).read_bytes())
        assert not base.ids().intersection(a.display for a in ARTS)
        owned = {a.display for a in ARTS}
        paths = {}
        if owned & db.ids():
            for art in ARTS:
                row = db.get(art.display)
                if row:
                    if base is cmd:
                        paths[art.display] = row[2]
                    assert (db.text(row[2]) == cmd.text(models[ARTS.index(art)][2]) if base is cmd else row[1] == art.display)
            db.rows = [r for r in db.rows if r[0] not in owned]
        if base is cmd:
            for r in rows:
                r[2] = paths.get(r[0]) or db.add_str(cmd.text(r[2]))
        blobs[name] = s.with_ours(db, rows, name).to_bytes()
    revision = "shipwright-" + s.hashlib.sha256(b"".join(blobs.values())).hexdigest()[:12]
    return shapes, (files, registry, config, blobs, revision)


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser(description="Stage unmodified Retail Shipwright files over the base ship pack.")
    parser.add_argument("action", choices=("plan", "install"))
    args = parser.parse_args()
    _, built = package()
    print(ARCHIVE, len(built[0]), "files", built[-1])
    if args.action == "install":
        s.ARCHIVE = ARCHIVE
        s.install(*built)
