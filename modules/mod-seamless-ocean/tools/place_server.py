"""Server terrain (grids, collision, pathing) under the Retail places the client loads natively (make_places.py).

The server's extractors read 3.3.5a files, so their input is what the client itself makes of each place: wowdecomp's
RetailAssetProbe --prepared-batch runs the client's own Retail adapter (CascSource places registry, PrepareAdt,
ShiftAdt, PrepareModel, PrepareWmo*) and writes the tiles, models and buildings the client would get. The originals
come from the client's own packed MPQs, offline. Forever places (Zephras Isle) go through the same adapter with a
Forever source (--prepared-batch ... forever), their float masks included, so the grids get the island's holes and the
ocean under it. Setup and the full walkthrough: docs/server-install.md, "Great Sea terrain".

  python place_server.py export <work dir> [<map>:<x>,<y> ...]   # prepared tiles + models per sea (or just these tiles)
  python place_server.py extract <work dir> [no-pathing]   # server maps/vmaps/mmaps per sea
  python place_server.py ocean <work dir> [<map> ...]   # open-sea grids, from the client's own sea maps
  python place_server.py install <work dir>   # into the server's data volume; ocean grids first, places over them
  python place_server.py refresh <work dir>   # after a Zephras mask change: its tiles only, reusing the last extract

Environment:
  ESTERIA_CLIENT        client folder (StormLib.dll, Data); only read
  ESTERIA_PROBE         RetailAssetProbe.exe, built from wowdecomp
  ESTERIA_TOOLS_IMAGE   Docker image the extractors run in (default: compose.server.yml's esteria/server:local)
  ESTERIA_TOOLS_BIN     folder with Linux builds of the extractors, instead of the image's own
  ESTERIA_DATA_VOLUME   install only: the server's data volume
Only to add places the client does not pack yet:
  ESTERIA_RETAIL        local Retail install to read instead of the client's MPQs
  ESTERIA_SEA_WORK      folder with draenor/places-garrisons.csv, zephras/sink/zephras.mask and the Forever caches
  ESTERIA_CASC_KEYS     CASC key file
  python place_server.py pack-forever <work dir>   # after export: Zephras's Forever originals as our own MPQ
  python place_server.py forever-maps <work dir>   # Zephras's minimaps, chunk areas, area names (make_place_maps.py)

<work>/<map>/out/{maps,vmaps,mmaps} and <work>/ocean/<map>/out/maps are what goes into the server's data volume.
Run make_ocean_maps.py install again and the place grids are gone: it rewrites every grid of a sea.
"""
from __future__ import annotations

import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tarfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import make_ocean_maps as mo  # noqa: E402
from make_places import ALL, FOREVER, rects, rows  # noqa: E402
from make_test_map import CLIENT_DATA, lib  # noqa: E402

RETAIL = os.environ.get("ESTERIA_RETAIL")
SEA_WORK = Path(os.environ.get("ESTERIA_SEA_WORK", ""))
CASC_KEYS = os.environ.get("ESTERIA_CASC_KEYS", "")
if RETAIL and not (os.environ.get("ESTERIA_SEA_WORK") and CASC_KEYS):
    raise SystemExit("ESTERIA_RETAIL also needs ESTERIA_SEA_WORK and ESTERIA_CASC_KEYS")
PLACES_CSV = SEA_WORK / "draenor/places-garrisons.csv"  # every place + Draenor (151-row world)
FOREVER_MASK = SEA_WORK / "zephras/sink/zephras.mask"  # make_float_mask.py (sunk, 2026-12-14)
# Forever is read from the local install (user, 2026-12-13: no CASC downloads for map data; the live build 1.60.1.71346,
# because the old beta pin's CDN no longer serves Zephras's core tiles). The client's ForeverCasc.ini must name the same
# product and build, or it won't find the packed originals. Its own decoded cache, never the client's.
FOREVER_PRODUCT, FOREVER_BUILD = "wowf", "c92e92629e8cc3b3e5c28db0b6429cc4"
FOREVER_CASC = f"mode=local\npath={RETAIL}\nproduct={FOREVER_PRODUCT}\nregion=us\nbuild={FOREVER_BUILD}\n" \
               f"locale=2\nkeys={CASC_KEYS}\n"
# The install streams: files the game never needed are not in it. Those come once, at build time, from the CDN at the
# same build into the same decoded cache, and ship in the MPQ like the rest.
FOREVER_ONLINE = f"mode=online\nproduct={FOREVER_PRODUCT}\nregion=us\nbuild={FOREVER_BUILD}\n" \
                 "cdn=7fb9853baf594337cef6b5ef7b101d91\nversion=1.60.1.71346\nlocale=2\n" \
                 f"keys={CASC_KEYS}\npath={(SEA_WORK / 'forever-cdn').as_posix()}\n"
FOREVER_CACHE = SEA_WORK / "forever-local-decoded"
# Sorts with the SeamlessPlaces patches (same Z run); holds originals only, so order against them does not matter.
FOREVER_PATCH = "Patch-" + "Z" * 31 + "SeamlessZephras.MPQ"
FOREVER_REF = re.compile(rb"forever[\\/](\d+)\.([a-z0-9]{2,4})", re.I)
TOOLS_IMAGE = os.environ.get("ESTERIA_TOOLS_IMAGE", "esteria/server:local")
TOOLS_BIN = os.environ.get("ESTERIA_TOOLS_BIN")  # map_extractor, vmap4_*, mmaps_generator
THREADS = min(16, os.cpu_count() or 1)


def place_tiles(places=None) -> dict[int, list[tuple[int, int]]]:
    """Owner sea -> its local tiles under the places' footprints (the sea the server hands players to there)."""
    out: dict[int, list[tuple[int, int]]] = {}
    seas = {s.map_id: s for s in mo.SEAS}
    for _name, _wdt, gx, gy, w, h, dx, dy, tiles in (ALL + FOREVER if places is None else places):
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


def packed_ini(work: Path, forever: bool) -> Path:
    """The client's own ini (build, places registry, float masks) turned offline: with mode=files and a path inside Data
    the probe reads the originals from the client's MPQs only, never a CDN, and writes nothing to the client."""
    if "data" in (p.lower() for p in work.resolve().parts):
        raise SystemExit("The work folder must not be inside a folder named Data: the probe would look for MPQs there")
    source = CLIENT_DATA / "Retail" / ("ForeverCasc.ini" if forever else "RetailCasc.ini")
    ini = dict(ln.strip().split("=", 1) for ln in source.read_text(encoding="utf-8").splitlines() if "=" in ln)
    if "places" not in ini:
        raise SystemExit(f"{source} has no places registry: update the client first")
    csv = work / ("forever-places.csv" if forever else "places.csv")
    lines = []
    for ln in (source.parent / ini["places"]).read_text(encoding="utf-8").splitlines():
        f = ln.split(";")
        if len(f) == 10:  # the float mask, relative to the client's ini
            f[9] = (source.parent / f[9].strip()).resolve().as_posix()
        lines.append(";".join(f) + "\n")
    csv.write_text("".join(lines), encoding="utf-8")
    out = work / source.name
    out.write_text("mode=files\n" + "".join(f"{k}={ini[k]}\n" for k in ("product", "build", "locale"))
                   + f"path={CLIENT_DATA.resolve().as_posix()}\nplaces={csv.name}\n", encoding="utf-8")
    return out


def probe(work: Path, names: list[str], into: Path, forever: bool = False) -> None:
    if forever:
        names = [n for n in names if n.lower().startswith(("forever", "world\\maps\\"))]  # 3.3.5 models: our MPQs
    if not names:
        return
    exe = os.environ.get("ESTERIA_PROBE")
    if not exe or not Path(exe).is_file():
        raise SystemExit("Set ESTERIA_PROBE to RetailAssetProbe.exe (docs/server-install.md, Great Sea terrain)")
    lst = work / "names.txt"
    lst.write_text("\n".join(names) + "\n", encoding="utf-8")
    if not RETAIL:
        ini = packed_ini(work, forever)
    elif forever:
        csv = work / "forever-places.csv"
        csv.write_text("".join(r.split("  #")[0] + "\n" for r in rows(None, FOREVER, FOREVER_MASK.as_posix())),
                       encoding="utf-8")
        ini = work / "ForeverOnline.ini"
        tail = f"cache={FOREVER_CACHE.as_posix()}\nplaces={csv.as_posix()}\n"
        ini.write_text(FOREVER_CASC + tail, encoding="utf-8")
        (work / "ForeverCdn.ini").write_text(FOREVER_ONLINE + tail, encoding="utf-8")
    else:
        ini = work / "RetailLocal.ini"
        ini.write_text(f"mode=local\npath={RETAIL}\nproduct=wow\nregion=us\nplaces={PLACES_CSV}\n",
                       encoding="utf-8")
    args = [exe, str(ini), "--prepared-batch", str(lst), str(into)] + (["forever"] if forever else [])
    run = subprocess.run(args, capture_output=True, text=True)
    failed = [ln for ln in run.stdout.splitlines() if ln.startswith("fail")]
    if run.returncode and not failed:  # it never got to the list
        raise SystemExit(f"RetailAssetProbe: {run.stderr.strip() or run.returncode}")
    if RETAIL and forever and failed:
        lst.write_text("".join(ln[5:].split(": ")[0] + "\n" for ln in failed), encoding="utf-8")
        args[1] = str(work / "ForeverCdn.ini")
        run = subprocess.run(args, capture_output=True, text=True)
        print(f"  {len(failed)} not in the install, from the CDN at the same build")
        failed = [ln for ln in run.stdout.splitlines() if ln.startswith("fail")]
    print(f"  {len(names) - len(failed)} of {len(names)} prepared" + (f"; e.g. {failed[0][:160]}" if failed else ""))


def strings(b: bytes) -> list[str]:
    return [s.decode("latin-1") for s in b.split(b"\0") if s]


def export(work: Path, *only: str) -> None:
    work.mkdir(parents=True, exist_ok=True)
    forever_tiles, wanted = place_tiles(FOREVER), place_tiles()
    if only:
        picked = {(int(m), tuple(map(int, t.split(",")))) for m, t in (a.split(":") for a in only)}
        unknown = picked - {(m, t) for m, ts in wanted.items() for t in ts}
        if unknown:
            raise SystemExit(f"not place tiles: {sorted(unknown)}")
        wanted = {m: [t for t in ts if (m, t) in picked] for m, ts in wanted.items()}
    for map_id, tiles in sorted(wanted.items()):
        own = set(forever_tiles.get(map_id, []))
        for forever, part in ((False, [t for t in tiles if t not in own]), (True, [t for t in tiles if t in own])):
            if part:
                export_part(work, map_id, part, forever)
    if not only:  # the West Sea holds no place, only its islands: extract adds them from the client
        (work / str(mo.SEAS[0].map_id) / "files").mkdir(parents=True, exist_ok=True)


def export_part(work: Path, map_id: int, tiles: list[tuple[int, int]], forever: bool) -> None:
    """One source's tiles of one sea, then the models and buildings they name, read through that same source."""
    sea = next(s for s in mo.SEAS if s.map_id == map_id)
    into = work / str(map_id) / "files"
    print(f"{sea.directory}: {len(tiles)} {'Forever' if forever else 'Retail'} tiles")
    names = [f"World\\Maps\\{sea.directory}\\{sea.directory}_{x}_{y}.adt" for x, y in tiles]
    probe(work, names, into, forever)
    wanted = {n.lower().replace("\\", "/") for n in names}
    m2, wmo = set(), set()
    for adt in (into / "world/maps" / sea.directory.lower()).glob("*.adt"):
        if adt.relative_to(into).as_posix() not in wanted:
            continue  # the other source's tiles of this sea
        data = adt.read_bytes()
        for tag, o, s in mo.chunks(data):
            if tag == "MMDX":
                m2 |= {n.lower() for n in strings(data[o + 8:o + 8 + s])}
            elif tag == "MWMO":
                wmo |= {n.lower() for n in strings(data[o + 8:o + 8 + s])}
    probe(work, sorted(wmo) + sorted(m2), into, forever)  # roots register their groups in this source...
    groups, inner = [], set()
    for root in sorted(wmo):
        data = (into / root.replace("\\", "/")).read_bytes() if (into / root.replace("\\", "/")).exists() else b""
        for tag, o, s in mo.chunks(data):
            if tag == "MOHD":
                groups += [f"{root[:-4]}_{g:03d}.wmo" for g in range(struct.unpack_from("<I", data, o + 12)[0])]
            elif tag == "MODN":
                inner |= {n.lower().replace(".mdx", ".m2") for n in strings(data[o + 8:o + 8 + s])}
    probe(work, sorted(wmo) + groups + sorted(inner - m2), into, forever)  # ...so read them again before the groups
    if forever:  # the client also reads every texture, skin and model these name: follow them all, for the MPQ
        seen = {n.lower().replace("/", "\\") for n in names + sorted(wmo) + groups + sorted(inner | m2)}
        while True:
            found = {f"forever\\{m.group(1).decode()}.{m.group(2).decode().lower()}"
                     for f in into.rglob("*") if f.is_file() for m in FOREVER_REF.finditer(f.read_bytes())}
            new = sorted(found - seen)
            if not new:
                break
            seen |= set(new)
            probe(work, new, into, forever)


def pack_input(base: Path, sea, cf, terrain: dict[str, bytes], models: dict[str, bytes]) -> int:
    """<base>/in: a minimal 3.3.5a client holding only `sea`, with exactly the tiles in `terrain`. Returns the count."""
    storm = lib.storm()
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
            db.rows = [r for r in db.rows if r[0] == sea.map_id]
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
    return len(cells)


def run_tools(base: Path, script: str) -> None:
    """Runs `script` in the extractors' image: <base> at /w, $B their folder, output in <base>/extract.log."""
    mount = ["-v", f"{Path(TOOLS_BIN).resolve().as_posix()}:/b:ro"] if TOOLS_BIN else []
    tools = "/b" if TOOLS_BIN else "/azerothcore/env/dist/bin"
    with open(base / "extract.log", "w", encoding="utf-8") as log:
        if subprocess.run(["docker", "run", "--rm", "-i", "-v", f"{base.resolve().as_posix()}:/w", *mount,
                           "-e", f"B={tools}", "--entrypoint", "bash", TOOLS_IMAGE],
                          input=script.encode(), stdout=log, stderr=subprocess.STDOUT).returncode:
            raise SystemExit(f"extractors failed, see {base / 'extract.log'}")
    print("  " + ", ".join(f"{d.name} {len(list(d.iterdir()))}" for d in sorted((base / "out").iterdir())
                           if d.name in ("maps", "vmaps", "mmaps")))


def ocean(work: Path, *only: str) -> None:
    """Every grid of the seas (generated ocean, copied coasts, the West Sea's islands) from the client's own sea maps,
    so a server needs neither make_ocean_maps.py's client patches nor its world DB. The places are flat ocean here:
    install puts their grids over these. The extractor cuts everything below -500 yards, so the few deeper grids are
    rebuilt from the same client tiles afterwards (restore_deep_water.py, needs numpy)."""
    import restore_deep_water
    done = []
    cf = lib.ClientFiles(CLIENT_DATA, HERE).open()
    for sea in mo.SEAS:
        if only and str(sea.map_id) not in only:
            continue
        base = work / "ocean" / str(sea.map_id)
        name = sea.folder(sea.directory)
        terrain = {f"{name}_{x}_{y}.adt".lower(): cf.read(f"{name}_{x}_{y}.adt")
                   for x, y in sorted(mo.parent_tiles(cf.read(name + ".wdt")))}
        missing = [n for n, adt in terrain.items() if not adt]
        if missing:
            raise SystemExit(f"{len(missing)} tiles of {sea.directory} are not in the client, e.g. {missing[0]}")
        print(f"{sea.directory}: {pack_input(base, sea, cf, terrain, {})} tiles; running map_extractor")
        run_tools(base, "set -e\ncd /w; rm -rf out; mkdir out; cd out\n$B/map_extractor -i /w/in -o . -e 1\n")
        done.append(base / "out/maps")
    if not done:
        raise SystemExit("no such sea map")
    clipped, deep = work / "ocean/clipped.tar", work / "ocean/deep"
    shutil.rmtree(deep, ignore_errors=True)
    with tarfile.open(clipped, "w") as tar:
        for maps in done:
            for f in sorted(maps.iterdir()):
                tar.add(f, f.name)
    restore_deep_water.rebuild(clipped, deep)
    clipped.unlink()
    restored = sorted(deep.iterdir())
    for f in restored:
        shutil.copyfile(f, work / "ocean" / f.name[:4] / "out/maps" / f.name)
    print(f"{len(restored)} grids restored below -500 yards")


def extract(work: Path, pathing: bool = True) -> None:
    cf = lib.ClientFiles(CLIENT_DATA, HERE).open()
    for map_id in sorted({*place_tiles(), mo.SEAS[0].map_id}):
        sea = next(s for s in mo.SEAS if s.map_id == map_id)
        base, files = work / str(map_id), work / str(map_id) / "files"
        if not files.is_dir():
            continue  # a sea this work dir did not export (one sea's rebuild)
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
        for name, adt in list(terrain.items()):  # stock 3.3.5 models placed in prepared tiles (Zephras's rocks)
            for tag, o, n in mo.chunks(adt):
                if tag == "MMDX":
                    for m in strings(adt[o + 8:o + 8 + n]):
                        m = m.lower()
                        if m not in models and not m.startswith(("retail\\", "forever\\")):
                            models[m] = cf.read(m) or b""
        models = {k: v for k, v in models.items() if v}
        cells = pack_input(base, sea, cf, terrain, models)
        (base / "mmaps-config.yaml").write_bytes((HERE.parents[2] / "src/tools/mmaps_generator/mmaps-config.yaml").read_bytes())
        print(f"{sea.directory}: {cells} tiles, {len(models)} model files; running extractors")
        script = f"""set -e
cd /w; rm -rf out; mkdir -p out/vmaps out/mmaps; cd out
$B/map_extractor -i /w/in -o . -e 1
$B/vmap4_extractor -d /w/in/Data
$B/vmap4_assembler Buildings vmaps
{f"$B/mmaps_generator {map_id} --threads {THREADS} --silent --config /w/mmaps-config.yaml" if pathing else ""}
"""
        run_tools(base, script)


def refresh(work: Path) -> None:
    """Zephras only, after a mask or lift change (about 20 min instead of 50): re-prepare the Forever place's tiles into
    files/, put just those in patch-5.MPQ (the extractors read it over the last extract's patch-4), and rerun the
    extractors keeping the last extract's Buildings, whose buildings are skipped. Collision is still assembled for the
    whole sea: one vmtree indexes every spawn. Needs a finished extract of the same work dir; no pathing."""
    storm = lib.storm()
    for map_id, tiles in sorted(place_tiles(FOREVER).items()):
        sea = next(s for s in mo.SEAS if s.map_id == map_id)
        base, files = work / str(map_id), work / str(map_id) / "files"
        if not (base / "out/Buildings").is_dir():
            continue
        names = [f"World\\Maps\\{sea.directory}\\{sea.directory}_{x}_{y}.adt".lower() for x, y in tiles]
        for n in names:
            (files / n.replace("\\", "/")).unlink(missing_ok=True)
        probe(work, names, files, forever=True)
        patch = base / "in/Data/patch-5.MPQ"
        patch.unlink(missing_ok=True)
        storm.create_archive(patch, {n: (files / n.replace("\\", "/")).read_bytes() for n in names}, compress=True)
        print(f"{sea.directory}: {len(names)} Forever tiles; running extractors")
        script = """set -e
cd /w/out; rm -rf maps vmaps; rm -f Buildings/dir Buildings/dir_bin; mkdir -p vmaps mmaps
$B/map_extractor -i /w/in -o . -e 1 > map_extractor.log 2>&1 &
$B/vmap4_extractor -d /w/in/Data
wait $!
$B/vmap4_assembler Buildings vmaps
"""  # the two extractors write different folders, so they run side by side
        run_tools(base, script)


def install(work: Path) -> None:
    """Into the server's data volume (written through a throwaway container: the server mounts it read-only): the
    open-sea grids if `ocean` made them, then each sea's place grids over them, its collision and pathing (the sea's
    old ones removed first) and collision models the volume lacks. A sea built without pathing keeps the volume's. Run after
    make_ocean_maps.py install, which resets every sea grid. Restart the world server afterwards."""
    volume = os.environ.get("ESTERIA_DATA_VOLUME")
    if not volume or subprocess.run(["docker", "volume", "inspect", volume], capture_output=True).returncode:
        raise SystemExit("Set ESTERIA_DATA_VOLUME to the server's existing data volume (docker volume ls)")
    for base in sorted(work.glob("ocean/*/out/maps")):
        subprocess.run(["docker", "run", "--rm", "-v", f"{volume}:/data", "-v", f"{base.resolve().as_posix()}:/w:ro",
                        "alpine", "sh", "-c", "cp /w/*.map /data/maps/ && echo ocean: $(ls /w | wc -l) grids"],
                       check=True)
    for base in sorted(d for d in work.iterdir() if d.name.isdigit() and (d / "out/maps").is_dir()):
        m = base.name
        script = f"""set -e
cd /w/out
cp maps/*.map /data/maps/
rm -f /data/vmaps/{m}.vmtree /data/vmaps/{m}_*.vmtile
if ls mmaps | grep -q mmtile; then rm -f /data/mmaps/{m}.mmap /data/mmaps/{m}????.mmtile; cp mmaps/* /data/mmaps/; fi
cp vmaps/{m}.vmtree vmaps/{m}_*.vmtile /data/vmaps/
new=0; for f in vmaps/*.vmo; do b=$(basename "$f"); [ -e "/data/vmaps/$b" ] || {{ cp "$f" /data/vmaps/; new=$((new+1)); }}; done
echo "{m}: maps $(ls maps | wc -l), vmtiles $(ls vmaps/{m}_*.vmtile | wc -l), new models $new, mmtiles $(ls mmaps | grep -c mmtile)"
"""
        subprocess.run(["docker", "run", "--rm", "-i", "-v", f"{volume}:/data", "-v",
                        f"{base.resolve().as_posix()}:/w:ro", "alpine", "sh"], input=script.encode(), check=True)


def unwrap(payload: bytes, path) -> bytes:
    """A decoded-cache file is 'WDC1', size, checksum, then the original (wowdecomp Tools/RetailAssets/pack_cache.py)."""
    magic, size, _checksum = struct.unpack_from("<IIQ", payload)
    if magic != 0x31434457 or len(payload) != size + 16:
        raise ValueError(f"Invalid decoded original: {path}")
    return payload[16:]


def pack_forever(work: Path) -> None:
    """Every Forever original the export read (tiles, models, WMOs, textures, skins), from its decoded cache, as one
    patch MPQ under the names the client's Forever source looks for first (CascSource::PackedName), so players never
    download them. Staged in <work>/client; installing it is the user's call."""
    scope = FOREVER_CACHE / f"{FOREVER_PRODUCT}-{FOREVER_BUILD}"
    files = {}
    for path in sorted(scope.glob("*/strict/id-*.bin")):
        locale, fid = path.parts[-3], path.stem.removeprefix("id-")
        assert locale.isdecimal() and fid.isdecimal(), path
        files[f"EsteriaRetail\\{FOREVER_PRODUCT}-{FOREVER_BUILD}\\{locale}\\{fid}.bin"] = unwrap(path.read_bytes(), path)
    assert files, f"nothing decoded under {scope}: run export first"
    out = work / "client" / FOREVER_PATCH
    out.parent.mkdir(parents=True, exist_ok=True)
    out.unlink(missing_ok=True)
    storm = lib.storm()
    storm.create_archive(out, files, compress=True)
    handle = storm.open_archive(out)
    for name in files:
        assert storm.read(handle, name) == files[name], f"read-back failed: {name}"
    size = out.stat().st_size
    assert size < 2 * 1024 ** 3 - 64 * 1024 ** 2, "over the client's MPQ size limit: split it"
    print(f"{out}: {len(files)} originals, {sum(map(len, files.values())) / 1e6:.0f} MB raw, {size / 1e6:.0f} MB packed")


FOREVER_MAPS = SEA_WORK / "zephras/maps"  # read by make_place_maps.py


def forever_file(work: Path, fdid: int, table: bool = False) -> bytes:
    """One Forever original (a table read leniently, as the client does), from the install or else the CDN."""
    out = work / "originals" / f"{fdid}.bin"
    if not out.exists():
        out.parent.mkdir(parents=True, exist_ok=True)
        for ini, text in (("ForeverT.ini", FOREVER_CASC), ("ForeverCdnOnly.ini", FOREVER_ONLINE)):
            (work / ini).write_text(text + f"cache={FOREVER_CACHE.as_posix()}\n", encoding="utf-8")
            mode = "--extract-table" if table else "--extract"
            if subprocess.run([os.environ["ESTERIA_PROBE"], str(work / ini), f"forever/{fdid}.{'db2' if table else 'bin'}", mode,
                               str(out)], capture_output=True).returncode == 0:
                break
    return out.read_bytes()


def forever_maps(work: Path) -> None:
    """What make_place_maps.py needs for Zephras: each kept tile's own minimap (WDT MAID, by global tile), its chunk
    area IDs, those areas' names and parents from Forever's own AreaTable (wotlkconv's WoWDBDefs), and its zone maps:
    Forever's UiMap rows (zone types 3 and 6, assigned to one of its areas, with art) as wago's CSV columns, and the
    art tiles' BLPs."""
    from wotlkconv.db import db2, dbd
    from make_places import FOREVER
    out = {"tiles": {}, "minimaps": {}, "areas": {}, "zones": []}
    FOREVER_MAPS.mkdir(parents=True, exist_ok=True)
    for _name, wdt, _gx, _gy, _w, _h, dx, dy, tiles in FOREVER:
        w = forever_file(work, wdt)
        o = w.find(b"DIAM")
        m = w[o + 8:o + 8 + struct.unpack_from("<I", w, o + 4)[0]]
        for x, y in tiles:
            root, minimap = struct.unpack_from("<I", m, (y * 64 + x) * 32)[0], struct.unpack_from("<I", m, (y * 64 + x) * 32 + 28)[0]
            key = f"{x + dx},{y + dy}"
            adt = forever_file(work, root)
            out["tiles"][key] = [struct.unpack_from("<I", adt, o2 + 8 + 0x34)[0] for t, o2, _n in mo.chunks(adt) if t == "MCNK"]
            if minimap:
                (FOREVER_MAPS / f"{minimap}.blp").write_bytes(forever_file(work, minimap))
                out["minimaps"][key] = minimap
    idx = dbd.DbdIndex(Path.home() / ".cache/wotlkconv/definitions")
    table = db2.parse_db2(forever_file(work, 1353545, table=True), "AreaTable", idx, "AreaTable")
    rows = {i: r for i, r in table}
    want = {a for v in out["tiles"].values() for a in v if a}
    while want:
        a = want.pop()
        r = rows[a]
        out["areas"][str(a)] = {"AreaName_lang": r["AreaName_lang"], "ParentAreaID": str(r["ParentAreaID"])}
        if r["ParentAreaID"] and str(r["ParentAreaID"]) not in out["areas"]:
            want.add(r["ParentAreaID"])
    def load(name: str, fdid: int) -> dict[int, dict]:  # list columns split as wago's CSVs have them (Region_0, ...)
        rows = db2.parse_db2(forever_file(work, fdid, table=True), name, idx, name)
        return {i: {f"{k}_{n}" if isinstance(v, list) else k: str(x) for k, v in r.items()
                    for n, x in (enumerate(v) if isinstance(v, list) else [(0, v)])} for i, r in rows}
    ui = {n: load(n, f) for n, f in (("UiMap", 1957206), ("UiMapAssignment", 1957219), ("UiMapXMapArt", 1957217),
                                     ("UiMapArt", 1957202), ("UiMapArtStyleLayer", 1957208), ("UiMapArtTile", 1957210),
                                     ("WorldMapOverlay", 1134579), ("WorldMapOverlayTile", 1957212))}
    arts = {r["UiMapID"]: r["UiMapArtID"] for r in ui["UiMapXMapArt"].values() if r["PhaseID"] == "0"}
    for a in ui["UiMapAssignment"].values():
        u = ui["UiMap"].get(int(a["UiMapID"]))
        if (a["AreaID"] not in out["areas"] or a["WMOGroupID"] not in ("0", "-1") or a["WMODoodadPlacementID"] != "0"
                or not u or u["Type"] not in ("3", "6") or a["UiMapID"] not in arts):
            continue
        art = arts[a["UiMapID"]]
        style = ui["UiMapArt"][int(art)]["UiMapArtStyleID"]
        tiles = [t for t in ui["UiMapArtTile"].values() if t["UiMapArtID"] == art and t["LayerIndex"] == "0"]
        for t in tiles:
            (FOREVER_MAPS / f"{t['FileDataID']}.blp").write_bytes(forever_file(work, int(t["FileDataID"])))
        overlays = []  # explored parts, drawn into the art by make_place_maps (maps ship fully explored)
        for o in ui["WorldMapOverlay"].values():
            parts = [t for t in ui["WorldMapOverlayTile"].values() if t["WorldMapOverlayID"] == o["ID"] and t["LayerIndex"] == "0" and t["FileDataID"] != "0"]
            if o["UiMapArtID"] != art or o["PlayerConditionID"] != "0" or not parts:
                continue
            for t in parts:
                (FOREVER_MAPS / f"{t['FileDataID']}.blp").write_bytes(forever_file(work, int(t["FileDataID"])))
            overlays.append([int(o["OffsetX"]), int(o["OffsetY"]),
                             [[int(t["RowIndex"]), int(t["ColIndex"]), int(t["FileDataID"])] for t in parts]])
        out["zones"].append({"ui_map": u, "assignment": a, "art": art, "tiles": tiles, "overlays": overlays,
                             "style": next(r for r in ui["UiMapArtStyleLayer"].values()
                                           if r["UiMapArtStyleID"] == style and r["LayerIndex"] == "0")})
    (FOREVER_MAPS / "zephras.json").write_text(json.dumps(out, indent=1), encoding="utf-8")
    print(f"{len(out['tiles'])} tiles, {len(out['minimaps'])} minimaps, zone maps:",
          [z["ui_map"]["Name_lang"] for z in out["zones"]], "areas:",
          {k: v["AreaName_lang"] for k, v in out["areas"].items()})


def main() -> None:
    steps = {"export": export, "pack-forever": pack_forever, "forever-maps": forever_maps, "extract": extract,
             "ocean": ocean, "refresh": refresh, "islands": write_island_tiles, "install": install}
    step, extra = sys.argv[1] if len(sys.argv) > 2 else "", sys.argv[3:]
    if step not in steps or extra and step not in ("export", "ocean") and (step, extra) != ("extract", ["no-pathing"]):
        raise SystemExit(__doc__)
    if step in ("pack-forever", "forever-maps") and not RETAIL:
        raise SystemExit(f"{step} reads a Retail install: set ESTERIA_RETAIL")
    if step == "extract":  # players don't need pathing; creatures do
        return extract(Path(sys.argv[2]), pathing=not extra)
    steps[step](Path(sys.argv[2]), *extra)


if __name__ == "__main__":
    main()
