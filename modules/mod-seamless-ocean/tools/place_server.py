"""Server terrain (grids, collision, pathing) under the Retail places the client loads natively (make_places.py).

The server's extractors read 3.3.5a files, so their input is what the client itself makes of each place: wowdecomp's
RetailAssetProbe --prepared-batch runs the client's own Retail adapter (CascSource places registry, PrepareAdt,
ShiftAdt, PrepareModel, PrepareWmo*) over the local Retail install and writes the tiles, models and buildings the
client would get. Nothing here is shipped to players; the client keeps reading Retail.

  python place_server.py export <work dir>    # prepared tiles + models per sea, from the local Retail install
  python place_server.py extract <work dir>   # server maps/vmaps/mmaps per sea (docker housing-build:base)

<work>/<map>/out/{maps,vmaps,mmaps} is what goes into the server's data volume (the sea maps had no vmaps/mmaps).
Run make_ocean_maps.py install again and the place grids are gone: it rewrites every grid of a sea.
"""
from __future__ import annotations

import json
import struct
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import make_ocean_maps as mo  # noqa: E402
from make_places import ALL, rects  # noqa: E402
from make_test_map import CLIENT_DATA, lib  # noqa: E402

PROBE = Path(r"R:\Users\Zach\Documents\GitHub\wowdecomp\build\retail-satchel\Release\RetailAssetProbe.exe")
PLACES_CSV = Path(r"G:\RetroportWork\great-sea\places2.csv")
BIN = Path(r"G:\housing-build\seamless-islands\bin")  # the server's map_extractor, vmap4_*, mmaps_generator


def place_tiles() -> dict[int, list[tuple[int, int]]]:
    """Owner sea -> its local tiles under the places' footprints (the sea the server hands players to there)."""
    out: dict[int, list[tuple[int, int]]] = {}
    seas = {s.map_id: s for s in mo.SEAS}
    for _name, _wdt, gx, gy, w, h, dx, dy, tiles in ALL:
        for x0, y0, x1, y1 in rects(gx, gy, w, h, dx, dy, tiles):
            for x in range(x0 + dx, x1 + dx + 1):
                for y in range(y0 + dy, y1 + dy + 1):
                    sea = seas[mo.owner(x, y)]
                    out.setdefault(sea.map_id, []).append(mo.target_tile(seas[1462], sea, (x, y)))
    return {k: sorted(set(v)) for k, v in out.items()}


def island_tiles(map_id: int) -> set[tuple[int, int]]:
    """The West Sea's five islands with their shore (make_islands.py): make_ocean_maps install resets every grid of
    the sea and a map's collision is one tree, so the sea's extraction carries them again, from the client's files."""
    if map_id != mo.SEAS[0].map_id:
        return set()
    cache = HERE / "island_tiles.json"  # written by `python place_server.py islands` (make_islands needs numpy)
    return {tuple(t) for t in json.loads(cache.read_text(encoding="utf-8"))}


def write_island_tiles(_work: Path) -> None:
    import make_islands as mi
    tiles = sorted({c for i in mi.ISLANDS for c in [i.to(t) for t in i.tiles()] + mi.shore_tiles(i)})
    (HERE / "island_tiles.json").write_text(json.dumps(tiles), encoding="utf-8")
    print(len(tiles), "island tiles")


def live_vmap_tiles(map_id: int) -> set[tuple[int, int]]:
    """Tiles of `map_id` the server already has collision for (the West Sea's five islands): a map's collision is
    one tree, so its extraction must include them again."""
    out = subprocess.run(["docker", "run", "--rm", "-v", "esteriawow_ac-client-data:/data:ro", "alpine", "sh", "-c",
                          f"ls /data/vmaps | grep '^{map_id}_'"], capture_output=True, text=True).stdout
    return {(int(n[5:7]), int(n[8:10])) for n in out.split()}


def probe(work: Path, names: list[str], into: Path) -> None:
    lst = work / "names.txt"
    lst.write_text("\n".join(names) + "\n", encoding="utf-8")
    ini = work / "RetailLocal.ini"
    ini.write_text(f"mode=local\npath=T:/World of Warcraft\nproduct=wow\nregion=us\nplaces={PLACES_CSV}\n", encoding="utf-8")
    run = subprocess.run([str(PROBE), str(ini), "--prepared-batch", str(lst), str(into)], capture_output=True, text=True)
    failed = [ln for ln in run.stdout.splitlines() if ln.startswith("fail")]
    print(f"  {len(names) - len(failed)} of {len(names)} prepared" + (f"; e.g. {failed[0][:160]}" if failed else ""))


def strings(b: bytes) -> list[str]:
    return [s.decode("latin-1") for s in b.split(b"\0") if s]


def export(work: Path) -> None:
    for map_id, tiles in sorted(place_tiles().items()):
        sea = next(s for s in mo.SEAS if s.map_id == map_id)
        into = work / str(map_id) / "files"
        print(f"{sea.directory}: {len(tiles)} tiles")
        probe(work, [f"World\\Maps\\{sea.directory}\\{sea.directory}_{x}_{y}.adt" for x, y in tiles], into)
        m2, wmo = set(), set()
        for adt in (into / "world/maps" / sea.directory.lower()).glob("*.adt"):
            data = adt.read_bytes()
            for tag, o, s in mo.chunks(data):
                if tag == "MMDX":
                    m2 |= {n.lower() for n in strings(data[o + 8:o + 8 + s])}
                elif tag == "MWMO":
                    wmo |= {n.lower() for n in strings(data[o + 8:o + 8 + s])}
        probe(work, sorted(wmo) + sorted(m2), into)  # roots register their groups in this source...
        groups, inner = [], set()
        for root in sorted(wmo):
            data = (into / root.replace("\\", "/")).read_bytes() if (into / root.replace("\\", "/")).exists() else b""
            for tag, o, s in mo.chunks(data):
                if tag == "MOHD":
                    groups += [f"{root[:-4]}_{g:03d}.wmo" for g in range(struct.unpack_from("<I", data, o + 12)[0])]
                elif tag == "MODN":
                    inner |= {n.lower().replace(".mdx", ".m2") for n in strings(data[o + 8:o + 8 + s])}
        probe(work, sorted(wmo) + groups + sorted(inner - m2), into)  # ...so read them again before the groups


def extract(work: Path) -> None:
    cf = lib.ClientFiles(CLIENT_DATA, HERE).open()
    storm = lib.storm()
    for map_id, tiles in sorted(place_tiles().items()):
        sea = next(s for s in mo.SEAS if s.map_id == map_id)
        base, files = work / str(map_id), work / str(map_id) / "files"
        terrain, models = {}, {}
        for f in files.rglob("*"):
            if f.is_file():
                rel = f.relative_to(files).as_posix().replace("/", "\\")
                (terrain if f.suffix == ".adt" else models)[rel] = f.read_bytes()
        own = island_tiles(map_id) - {tuple(map(int, Path(n).stem.split("_")[-2:])) for n in terrain}
        for x, y in sorted(own):  # tiles the client already has (islands): their finished ADTs and models
            name = f"{sea.folder(sea.directory)}_{x}_{y}.adt"
            adt = cf.read(name)
            terrain[name.lower()] = adt
            for tag, o, n in mo.chunks(adt):
                if tag in ("MMDX", "MWMO"):
                    for m in strings(adt[o + 8:o + 8 + n]):
                        m = m.lower().replace(".mdx", ".m2")
                        if m in models: continue
                        data = cf.read(m)
                        if not data: continue
                        models[m] = data
                        for t2, p2, n2 in mo.chunks(data) if tag == "MWMO" else ():
                            if t2 == "MOHD":
                                for g in range(struct.unpack_from("<I", data, p2 + 12)[0]):
                                    gn = f"{m[:-4]}_{g:03d}.wmo"; models[gn] = cf.read(gn) or b""
                            elif t2 == "MODN":
                                for dn in strings(data[p2 + 8:p2 + 8 + n2]):
                                    dn = dn.lower().replace(".mdx", ".m2"); models.setdefault(dn, cf.read(dn) or b"")
        models = {k: v for k, v in models.items() if v}
        cells = {tuple(map(int, Path(n).stem.split("_")[-2:])) for n in terrain}
        wdt = bytearray(cf.read(sea.folder(sea.directory) + ".wdt"))
        at = mo.main_offset(bytes(wdt))
        for y in range(64):
            for x in range(64):
                struct.pack_into("<I", wdt, at + (y * 64 + x) * 8, int((x, y) in cells))
        terrain[sea.folder(sea.directory).lower() + ".wdt"] = bytes(wdt)
        dbcs = {}
        for n in ("Map", "GameObjectDisplayInfo", "LiquidType", "AreaTable"):
            db = lib.Dbc(cf.read(f"DBFilesClient\\{n}.dbc"))
            if n == "Map":
                db.rows = [r for r in db.rows if r[0] == map_id]
            elif n == "GameObjectDisplayInfo":
                db.rows = db.rows[:1]
            dbcs[f"DBFilesClient\\{n}.dbc"] = db.to_bytes()
        dbcs["component.wow-enUS.txt"] = b'<componentinfo version="12340"/>'
        data = base / "in/Data"
        (data / "enUS").mkdir(parents=True, exist_ok=True)
        for path, content in ((data / "enUS/locale-enUS.MPQ", dbcs), (data / "enUS/patch-enUS.MPQ", dbcs),
                              (data / "patch-4.MPQ", terrain), (data / "patch-6.MPQ", models)):
            path.unlink(missing_ok=True)
            storm.create_archive(path, content, compress=True)
        (base / "mmaps-config.yaml").write_bytes((HERE.parents[2] / "src/tools/mmaps_generator/mmaps-config.yaml").read_bytes())
        print(f"{sea.directory}: {len(cells)} tiles, {len(models)} model files; running extractors")
        script = f"""set -e
cd /w; rm -rf out; mkdir -p out/vmaps out/mmaps; cd out
/b/map_extractor -i /w/in -o . -e 1
/b/vmap4_extractor -d /w/in/Data
/b/vmap4_assembler Buildings vmaps
/b/mmaps_generator {map_id} --threads 12 --silent --config /w/mmaps-config.yaml
"""
        with open(base / "extract.log", "w", encoding="utf-8") as log:
            subprocess.run(["docker", "run", "--rm", "-i", "-v", f"{base.resolve().as_posix()}:/w", "-v",
                            f"{BIN.as_posix()}:/b:ro", "--entrypoint", "bash", "housing-build:base"],
                           input=script.encode(), stdout=log, stderr=subprocess.STDOUT, check=True)
        out = base / "out"
        print(f"  " + ", ".join(f"{d} {len(list((out / d).iterdir()))}" for d in ("maps", "vmaps", "mmaps")))


def install(work: Path) -> None:
    """Into Live's data volume (written through a throwaway container: the server mounts it read-only): each sea's
    grids (overwritten), its collision and pathing (the sea's old ones removed first) and collision models Live lacks.
    Run after make_ocean_maps.py install, which resets every sea grid. Restart the world server afterwards."""
    for base in sorted(d for d in work.iterdir() if d.name.isdigit() and (d / "out/maps").is_dir()):
        m = base.name
        script = f"""set -e
cd /w/out
cp maps/*.map /data/maps/
rm -f /data/vmaps/{m}.vmtree /data/vmaps/{m}_*.vmtile /data/mmaps/{m}.mmap /data/mmaps/{m}????.mmtile
cp vmaps/{m}.vmtree vmaps/{m}_*.vmtile /data/vmaps/
new=0; for f in vmaps/*.vmo; do b=$(basename "$f"); [ -e "/data/vmaps/$b" ] || {{ cp "$f" /data/vmaps/; new=$((new+1)); }}; done
cp mmaps/* /data/mmaps/
echo "{m}: maps $(ls maps | wc -l), vmtiles $(ls vmaps/{m}_*.vmtile | wc -l), new models $new, mmtiles $(ls mmaps | grep -c mmtile)"
"""
        subprocess.run(["docker", "run", "--rm", "-i", "-v", "esteriawow_ac-client-data:/data", "-v",
                        f"{base.resolve().as_posix()}:/w:ro", "alpine", "sh"], input=script.encode(), check=True)


def main() -> None:
    steps = {"export": export, "extract": extract, "islands": write_island_tiles, "install": install}
    if len(sys.argv) != 3 or sys.argv[1] not in steps:
        raise SystemExit(__doc__)
    steps[sys.argv[1]](Path(sys.argv[2]))


if __name__ == "__main__":
    main()
