"""Build the Dev ocean skyline textures from the installed terrain and WDL stack.
Run after installing the sea, horizon and WorldMapAreas packages. Output is staged only.
"""
import argparse
import io
import struct
from pathlib import Path

from collections import Counter
from concurrent.futures import ProcessPoolExecutor
from functools import lru_cache

import numpy as np
from PIL import Image

import make_horizon as horizon
from make_sea_map_ui import alpha_plane, encode_blp


def open_stack(paths):
    global storm, handles, retail
    storm = horizon.mo.lib.storm()
    handles = []
    retail = {}
    for p in paths:
        try:
            handle = horizon.mo.lib.open_ro(p)
            handles.append(handle)
            if "SeamlessPlaces-" in p.name or "SeamlessZephras" in p.name:
                for name in storm.read(handle, "(listfile)").decode().splitlines():
                    if name.endswith(".bin"):
                        key = ("wowf-" in name, int(name.split("\\")[-1][:-4]))
                        retail.setdefault(key, (handle, name))
        except OSError:
            continue


def read(name):
    if isinstance(name, tuple):
        if name not in retail:
            raise FileNotFoundError(str(name))
        return storm.read(*retail[name])
    for handle in handles:
        try:
            return storm.read(handle, name)
        except OSError:
            continue
    raise FileNotFoundError(name)


def native_tiles():
    # Placed islands overlay flat sea ADTs. Resolve the same root/tex0
    # FileDataIDs as CascSource, including wrapped and masked footprints.
    mo = horizon.mo
    result = {}
    for forever, places in ((False, horizon.ALL), (True, horizon.FOREVER)):
        for _, wdt, gx, gy, w, h, dx, dy, tiles in places:
            data = read((forever, wdt))
            maid = next(o + 8 for t, o, _ in mo.chunks(data) if t == "MAID")
            for x0, y0, x1, y1 in horizon.rects(gx, gy, w, h, dx, dy, tiles):
                for y in range(y0, y1 + 1):
                    for x in range(x0, x1 + 1):
                        root, tex = struct.unpack_from("<I8xI", data, maid + 32 * (64*y + x))
                        if root:
                            result[(x + dx) % mo.WRAP, (y + dy) % mo.HEIGHT] = ((forever, root), (forever, tex))
    return result


def filtered(raw):
    # Use an existing mip when available. Decoding the full-resolution
    # diffuse for every worker is expensive, especially for large DXT files.
    if raw[:4] == b"BLP2":
        w, h = struct.unpack_from("<II", raw, 12)
        level = min(15, max(0, min(w, h).bit_length() - 6))
        start = struct.unpack_from("<I", raw, 20 + 4*level)[0]
        size = struct.unpack_from("<I", raw, 84 + 4*level)[0]
        if level and start and size and start + size <= len(raw):
            head = bytearray(raw[:1172])
            struct.pack_into("<III", head, 12, w >> level, h >> level, len(head))
            struct.pack_into("<I", head, 84, size)
            raw = bytes(head) + raw[start:start+size]
    return Image.open(io.BytesIO(raw)).convert("RGB")


@lru_cache(maxsize=2048)
def material(name):
    # Four terrain repeats per chunk. Filter each repeat before tiling to
    # avoid aliasing fine rock and grass detail into the distant mips.
    try:
        img = filtered(read(name))
    except (OSError, ValueError, NotImplementedError):
        return None
    return np.tile(np.asarray(img.resize((4, 4), Image.Resampling.BOX), np.float32), (4, 4, 1))


def terrain(adt, big, split=None):
    chunks = list(horizon.mo.chunks(adt))
    if split:
        forever, data = split
        parts = list(horizon.mo.chunks(data))
        names = next(([(forever, i) for i, in struct.iter_unpack("<I", data[o+8:o+8+n])]
                      for t, o, n in parts if t == "MDID"), [])
        paint = [(o+8, n) for t, o, n in parts if t == "MCNK"]
        if len(paint) != 256:
            return None
    else:
        data = adt
        names = next(([s.decode("latin1").replace("/", "\\").lower()
                       for s in adt[o+8:o+8+n].rstrip(b"\0").split(b"\0")]
                      for t, o, n in chunks if t == "MTEX"), [])
    if not names:
        return None
    textures = [material(n) for n in names]
    pixels = np.zeros((256, 256, 3), np.float32)
    covered = np.zeros((16, 16), bool)
    for tag, o, size in chunks:
        if tag != "MCNK":
            continue
        flags, x, y, count = struct.unpack_from("<4I", adt, o + 8)
        if x >= 16 or y >= 16:
            continue
        if split:
            start, length = paint[y*16+x]
            offsets = {t: start+k for t, k, _ in horizon.mo.chunks(data[start:start+length])}
            layers = offsets.get("MCLY")
            if layers is None:
                continue
            count = struct.unpack_from("<I", data, layers+4)[0] // 16
            alpha = offsets.get("MCAL", 0)
            tint = adt.find(b"VCCM", o+136, o+8+size)
        else:
            layers = o + struct.unpack_from("<I", adt, o + 8 + 0x1c)[0]
            alpha = o + struct.unpack_from("<I", adt, o + 8 + 0x24)[0]
            tint = o + struct.unpack_from("<I", adt, o + 8 + 0x74)[0]
        if not count or data[layers:layers+4] != b"YLCM" or (count > 1 and data[alpha:alpha+4] != b"LACM"):
            continue
        out = pixels[y*16:y*16+16, x*16:x*16+16]
        for i in range(count):
            idx, mode, offset = struct.unpack_from("<3I", data, layers + 8 + 16*i)
            if idx >= len(textures) or textures[idx] is None:
                break
            if not i:
                base = textures[idx]
                out[:] = base
                continue
            weights = alpha_plane(data, alpha + 8 + offset, mode, big, flags)
            weight = weights.reshape(16, 4, 16, 4).mean((1, 3))[:, :, None] / 255
            # Big alpha stores independent weights with implicit residual
            # base. Legacy nibble maps are successive paint operations.
            out += weight * (textures[idx] - (base if big else out))
        else:
            if flags & 0x40 and adt[tint:tint+4] == b"VCCM":
                bgra = np.frombuffer(adt, np.uint8, 145*4, tint+8).reshape(145, 4)
                rgb = bgra[:, 2::-1].astype(np.float32) / 127.5
                corners = rgb[outer]
                centers = rgb[inner]
                # Each quarter cell lies halfway from a corner to its center.
                for dy in range(2):
                    for dx in range(2):
                        out[dy::2, dx::2] *= (corners[dy:dy+8, dx:dx+8] + centers) * .5
            covered[y, x] = True
    if not covered.any():
        return None
    return Image.fromarray(pixels.clip(0, 255).astype(np.uint8)), covered


outer = np.arange(9)[:, None] * 17 + np.arange(9)
inner = outer[:-1, :-1] + 9


def shade_tile(job):
    path, big, source, rugged = job
    try:
        if isinstance(path, tuple):
            adt = read(path[0])
            split = (path[0][0], read(path[1]))
        else:
            adt = read(path)
            split = None
    except FileNotFoundError:
        adt = None
    result = terrain(adt, big or bool(split), split) if adt else None
    kind = "native" if isinstance(path, tuple) else "terrain"
    if result is None or not result[1].all():
        img = Image.open(io.BytesIO(read("Textures\\Minimap\\" + source))).convert("RGB")
        kind = "map"
        if result:
            kind = "mixed"
            mask = Image.fromarray(result[1].astype(np.uint8) * 255)
            img = Image.composite(result[0], img.resize((256, 256)), mask.resize((256, 256), Image.Resampling.NEAREST))
    else:
        img = result[0]
    size = 128 if rugged else 64
    return kind, encode_blp(img.resize((size, size), Image.Resampling.LANCZOS))


def build(data, output):
    mo = horizon.mo
    storm = mo.lib.storm()
    # Prefer the final map UI and sea overrides to the base game translations.
    paths = sorted(data.glob("*.MPQ"), reverse=True, key=lambda p: (
        "WorldMapAreas" in p.name, "Seamless" in p.name, p.name.lower()))
    paths += sorted((data / "enUS").glob("*.MPQ"), reverse=True)
    open_stack(paths)
    trs = read(r"Textures\Minimap\md5translate.trs").decode("latin1")
    images = {k.lower(): v for k, v in (line.split("\t", 1) for line in trs.splitlines() if "\t" in line)}
    jobs = {}
    native = native_tiles()
    for sea in mo.SEAS:
        wdt = read(sea.folder(sea.directory) + ".wdt")
        headers = {t: o + 8 for t, o, _ in mo.chunks(wdt)}
        main = headers["MAIN"]
        big = bool(wdt[headers["MPHD"]] & 4)
        wdl = read(sea.folder(sea.directory) + ".wdl")
        _, offsets = horizon.wdl_tiles(wdl)
        for i, offset in enumerate(offsets):
            if not offset or max(struct.unpack_from("<545h", wdl, offset + 8)) <= 0:
                continue
            x, y = i % 64, i // 64
            gx, gy = x + sea.offset[0], y + sea.offset[1]
            if mo.owner(gx, gy) != sea.map_id:
                continue
            key = rf"\map{x}_{y:02d}.blp"
            source = images.get(sea.directory.lower() + key)
            if not source or source.lower().endswith(r"\ocean.blp"):
                source = images[sea.parent_dir.lower() + key]
            directory = sea.directory if wdt[main + 8*i] & 1 else sea.parent_dir
            path = rf"World\Maps\{directory}\{directory}_{x}_{y}.adt"
            heights = struct.unpack_from("<545h", wdl, offset + 8)
            rugged = max(heights) - max(0, min(heights)) >= 80
            target = rf"Textures\OceanHorizon\{gx % mo.WRAP}_{gy % mo.HEIGHT}.blp"
            path = native.get((gx % mo.WRAP, gy % mo.HEIGHT), path)
            jobs[target] = (path, big, source, rugged)
    print(f"{len(jobs)} tiles", flush=True)
    files, counts = {}, Counter()
    with ProcessPoolExecutor(max_workers=6, initializer=open_stack, initargs=(paths,)) as pool:
        for name, (kind, blob) in zip(jobs, pool.map(shade_tile, jobs.values(), chunksize=8)):
            counts[kind] += 1
            files[name] = blob
            if len(files) % 500 == 0:
                print(len(files), counts, flush=True)
    print(counts, flush=True)
    if not files or output.exists():
        raise ValueError("Expected land tiles and a new output path")
    storm.create_archive(output, files, compress=True)
    archive = mo.lib.open_ro(output)
    for name, blob in files.items():
        if storm.read(archive, name) != blob:
            raise ValueError(name)
    print(f"Verified {len(files)} horizon textures")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--data", type=Path, default=horizon.mo.base.CLIENT_DATA)
    args = parser.parse_args()
    build(args.data, args.output)
