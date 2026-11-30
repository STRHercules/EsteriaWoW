#!/usr/bin/env python3
"""The capture orb thrown by `/bm throw` (BattlemonOverworldIds::CaptureOrbDisplay = 311000).

    python tools/build_capture_orb.py stage <low-poly orb .glb> --out G:/housing-build/stage/battlemon-orb-<date>
    python tools/build_capture_orb.py install G:/housing-build/stage/battlemon-orb-<date>          (WoW closed)

The source is the Meshy "Arcane Capture Orb" GLB (about 840k triangles), first cut to about 3000 in Blender (see
--help of the stage command; the decimation script sits next to the stage output as decimate.py). Stage builds one
static, unlit, slowly spinning M2 + skin + BLP, a client registry overlay (the live one cloned, plus CreatureModelData
and CreatureDisplayInfo rows 311000) and the server's CreatureDisplayInfo/CreatureModelData copies with the same rows.
Install points Data/Retail/RetailCasc.ini at the new registry, copies the archive into the client and writes the
server DBCs; backups go in the stage folder.
"""
import argparse
import json
import math
import shutil
import struct
import subprocess
import sys
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE / "pixelmon"))
WOWDECOMP = Path(r"R:\Users\Zach\Documents\GitHub\wowdecomp")
sys.path.insert(0, str(WOWDECOMP / "Tools" / "RetailAssets"))
sys.path.insert(0, str(WOWDECOMP / "Tools" / "CosmeticsPack"))
sys.path.insert(0, str(HERE.parents[2] / "tools"))
import native_import as native  # noqa: E402
import cars_mount_pack  # noqa: E402
from backpack_icons import blp_bytes  # noqa: E402
from m2 import build_model  # noqa: E402

CLIENT = Path("G:/3.3.5a - Dev")
STORM_DLL = WOWDECOMP / "Tools" / "MountStudio" / "runtime" / "backend" / "StormLib.dll"
SERVER_DBC = HERE.parents[1] / "mod-custom-server/data/dbc/retroported-races"  # mounted into housing-stage
ARCHIVE = "Patch-" + "Z" * 30 + "BattlemonOrb.MPQ"
DISPLAY = 311000           # src/BattlemonOverworld.h
TEMPLATE = 200000          # a Pokemon display in the registry, for the columns we don't set
FOLDER = "Creature\\BattlemonOrb\\"
STEM = "capture_orb"
DIAMETER = 0.45            # yards
SPIN_MS = 1200


def floatbits(v):
    return struct.unpack("<I", struct.pack("<f", v))[0]


def read_glb(path):
    data = path.read_bytes()
    length = struct.unpack_from("<I", data, 12)[0]
    doc = json.loads(data[20:20 + length])
    binary = data[20 + length + 8:]

    def view(i):
        v = doc["bufferViews"][i]
        return binary[v.get("byteOffset", 0):v.get("byteOffset", 0) + v["byteLength"]]

    def accessor(i):
        a = doc["accessors"][i]
        width = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[a["type"]]
        dtype = {5126: np.float32, 5125: np.uint32, 5123: np.uint16, 5121: np.uint8}[a["componentType"]]
        raw = np.frombuffer(view(a["bufferView"]), dtype, a["count"] * width, a.get("byteOffset", 0))
        return raw.reshape(-1, width) if width > 1 else raw

    assert len(doc["meshes"]) == 1 and len(doc["meshes"][0]["primitives"]) == 1, "expected one mesh, one primitive"
    prim = doc["meshes"][0]["primitives"][0]
    at = prim["attributes"]
    material = doc["materials"][prim["material"]]
    image = doc["images"][doc["textures"][material["pbrMetallicRoughness"]["baseColorTexture"]["index"]]["source"]]
    import io
    return (accessor(at["POSITION"]).astype(float), accessor(at["NORMAL"]).astype(float),
            accessor(at["TEXCOORD_0"]).astype(float), accessor(prim["indices"]).astype(int).tolist(),
            Image.open(io.BytesIO(view(image["bufferView"]))).convert("RGBA"))


def build(glb):
    pos, nrm, uv, tris, image = read_glb(glb)
    axis = np.array([[0., 0, 1], [1, 0, 0], [0, 1, 0]])  # glTF Y-up -> WoW Z-up, as tools/pixelmon/glb_prepare.py
    pos, nrm = pos @ axis.T, nrm @ axis.T
    pos -= (pos.min(axis=0) + pos.max(axis=0)) / 2
    pos *= DIAMETER / np.ptp(pos, axis=0).max()
    assert len(pos) < 65536 and len(tris) % 3 == 0
    vertices = np.hstack([pos, nrm, uv])
    times = np.linspace(0, SPIN_MS, 5).astype(int)
    angles = np.linspace(0, math.tau, 5)
    rotations = np.array([[[0, 0, math.sin(a / 2), math.cos(a / 2)]] for a in angles])
    bounds = (pos.min(axis=0) - .01, pos.max(axis=0) + .01)
    seq = dict(duration=SPIN_MS, speed=0., bounds=bounds, times=times, translations=np.zeros((5, 1, 3)),
               rotations=rotations, scales=np.ones((5, 1, 3)))
    mesh = dict(vertices=vertices, weights=[[(0, 1.)]] * len(vertices), triangles=tris, bones=[("root", -1)],
                bounds=bounds, skeleton_policy="glb_hierarchical_trs", sequences=[dict(seq, id=i) for i in (0, 4, 5)])
    m2, skin = build_model(mesh, STEM, FOLDER + STEM + ".blp", "solid_alpha_key")
    # Unlit and two-sided, opaque: it reads as a glowing orb at any light level.
    m2 = bytearray(m2)
    count, offset = struct.unpack_from("<II", m2, 0x70)
    assert count == 1
    struct.pack_into("<HH", m2, offset, 1 | 4, 0)
    image = image.resize((256, 256), Image.Resampling.LANCZOS)
    import tempfile
    with tempfile.TemporaryDirectory() as tmp:  # blp_bytes reads a file; uncompressed BGRA with mips, ~350 KB
        image.save(Path(tmp) / "orb.png")
        blp = blp_bytes(Path(tmp) / "orb.png")
    files = {FOLDER + STEM + ".m2": bytes(m2), FOLDER + STEM + "00.skin": skin, FOLDER + STEM + ".blp": blp}
    return files, bounds, dict(vertices=len(vertices), triangles=len(tris) // 3), image


def add_rows(display_data, model_data, bounds, client):
    """Append (replacing an earlier run's) row 311000 to both tables; every other row must come back unchanged."""
    d, dpool = native.wdbc(display_data, 16)
    m, mpool = native.wdbc(model_data, 28)
    keep_d = [r for r in d if r[0] != DISPLAY]
    keep_m = [r for r in m if r[0] != DISPLAY]
    dpool, mpool = bytearray(dpool), bytearray(mpool)
    template = next((r for r in d if r[0] == TEMPLATE), None) if client else None
    if template is None:  # the server copy has no Pokemon rows: use the battle effects' first display
        template = next(r for r in d if r[0] == 310000)
    mt = next(r for r in m if r[0] == template[1])
    drow, mrow = list(template), list(mt)
    drow[0], drow[1], drow[4], drow[5] = DISPLAY, DISPLAY, floatbits(1), 255
    for c in (6, 7, 8):
        drow[c] = 0  # offset 0 is the empty string
    mrow[0], mrow[1], mrow[4] = DISPLAY, 0, floatbits(1)
    mrow[2] = len(mpool)
    mpool.extend((FOLDER + STEM + ".mdx").encode() + b"\0")
    mrow[14], mrow[15] = floatbits(DIAMETER / 2), floatbits(DIAMETER)
    mrow[17:23] = [floatbits(float(v)) for v in (*bounds[0], *bounds[1])]

    def pack(fields, rows, pool):
        return (struct.pack("<4s4I", b"WDBC", len(rows), fields, fields * 4, len(pool)) +
                b"".join(struct.pack(f"<{fields}I", *r) for r in rows) + bytes(pool))

    new_d, new_m = pack(16, keep_d + [drow], dpool), pack(28, keep_m + [mrow], mpool)
    assert native.wdbc(new_d, 16)[0][:len(keep_d)] == keep_d
    assert native.wdbc(new_m, 28)[0][:len(keep_m)] == keep_m
    return new_d, new_m


def current_registry():
    config = (CLIENT / "Data/Retail/RetailCasc.ini").read_text()
    values = dict(line.split("=", 1) for line in config.splitlines() if "=" in line and not line.startswith("#"))
    return CLIENT / "Data/Retail" / values["tables"], config


def stage(args):
    if args.out.exists():
        raise FileExistsError(args.out)
    files, bounds, report, image = build(args.glb)
    registry, config = current_registry()
    args.out.mkdir(parents=True)
    shutil.copytree(registry, args.out / "registry")
    cd, cm = add_rows((registry / "creaturedisplayinfo.dbc").read_bytes(),
                      (registry / "creaturemodeldata.dbc").read_bytes(), bounds, True)
    (args.out / "registry/creaturedisplayinfo.dbc").write_bytes(cd)
    (args.out / "registry/creaturemodeldata.dbc").write_bytes(cm)
    (args.out / "server").mkdir()
    sd, sm = add_rows((SERVER_DBC / "CreatureDisplayInfo.dbc").read_bytes(),
                      (SERVER_DBC / "CreatureModelData.dbc").read_bytes(), bounds, False)
    (args.out / "server/CreatureDisplayInfo.dbc").write_bytes(sd)
    (args.out / "server/CreatureModelData.dbc").write_bytes(sm)
    for name, data in files.items():
        target = args.out / "files" / name.replace("\\", "/")
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
    image.save(args.out / "texture.png")
    storm = cars_mount_pack.Storm(STORM_DLL)
    archive = args.out / ARCHIVE
    storm.create_archive(archive, files)
    handle = storm.open_archive(archive)
    for name, data in files.items():
        assert storm.read(handle, name) == data, name
    revision = "battlemon-orb-" + __import__("hashlib").sha256(cd + cm).hexdigest()[:12]
    receipt = dict(revision=revision, registry_base=str(registry), config_before=config, archive=str(archive),
                   source=str(args.glb), display=DISPLAY, **report, state="staged; not installed")
    (args.out / "receipt.json").write_text(json.dumps(receipt, indent=1, default=str) + "\n")
    print(json.dumps({k: v for k, v in receipt.items() if k != "config_before"}, indent=1, default=str))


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
    for name in ("CreatureDisplayInfo.dbc", "CreatureModelData.dbc"):
        shutil.copy2(SERVER_DBC / name, backup / name)
        shutil.copy2(args.stage / "server" / name, SERVER_DBC / name)
    shutil.copytree(args.stage / "registry", CLIENT / "Data/Retail/Registries" / receipt["revision"])
    lines = ["tables=Registries/" + receipt["revision"] if line.startswith("tables=") else line
             for line in config.splitlines()]
    (CLIENT / "Data/Retail/RetailCasc.ini").write_text("\n".join(lines) + "\n", encoding="utf-8")
    shutil.copy2(receipt["archive"], CLIENT / "Data" / ARCHIVE)
    receipt["state"] = "installed; backups in install-backup (restart worldserver to load the server DBCs)"
    (args.stage / "receipt.json").write_text(json.dumps(receipt, indent=1) + "\n")
    print("installed", receipt["revision"], "- undo: restore install-backup/* and delete", CLIENT / "Data" / ARCHIVE)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="command", required=True)
    s = sub.add_parser("stage")
    s.add_argument("glb", type=Path)
    s.add_argument("--out", type=Path, required=True)
    i = sub.add_parser("install")
    i.add_argument("stage", type=Path)
    args = ap.parse_args()
    (stage if args.command == "stage" else install)(args)


if __name__ == "__main__":
    main()
