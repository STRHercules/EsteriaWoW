"""World map and minimap for the seamless sea maps (client patch only).

  python -I make_sea_map_ui.py plan      # counts, writes nothing
  python -I make_sea_map_ui.py install   # writes the patch (WoW closed)
  python -I make_sea_map_ui.py preview X # renders continent tile list X ("Azeroth 20,42 ...") to PNGs in the scratch dir

World map: the client places the player through WorldMapTransforms (map + region -> another map + offset), the way
it puts Azuremyst on Kalimdor's map. Each sea map gets one row onto the continent whose coordinates it shares, so
GetPlayerMapPosition and the Azeroth view stop returning 0,0 at sea. The two corner seas use Northrend's frame,
whose rows they share (make_ocean_maps.SEAS offsets).

Minimap: tiles are looked up by "<map dir>\\mapX_YY.blp" in Textures\\Minimap\\md5translate.trs. The sea maps have
no entries at all, and the merged continents lack images for their Cataclysm tiles (Vashj'ir, Tol Barad, Kezan's
waters, the moved Eversong and Azuremyst tiles). Missing continent tiles are rendered from their ADT (texture
layers' mean colours blended by the alpha maps, hill shading from the heights, water tinted by depth); sea-map
copies of continent tiles reuse the continent's image and generated ocean tiles share one rendered ocean tile.
shortcut: no doodads, buildings or baked shadows in rendered tiles; render those properly if anyone needs them.
"""
from __future__ import annotations

import io
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import make_ocean_maps as mo  # noqa: E402
from make_test_map import CLIENT_DATA, lib  # noqa: E402

def encode_blp(img: Image.Image) -> bytes:
    """Palettized BLP2 (encoding 1, 8-bit alpha, full mip chain: the layout of the client's own enc=1 textures),
    one median-cut palette from the base level for every mip."""
    pal = img.convert("RGB").quantize(256)
    levels, mip = [], img.convert("RGB")
    while True:
        idx = (pal if not levels else mip.quantize(palette=pal, dither=Image.Dither.NONE)).tobytes()
        levels.append(idx + b"\xff" * len(idx))
        if mip.size == (1, 1):
            break
        mip = mip.resize((max(1, mip.width // 2), max(1, mip.height // 2)), Image.BOX)
    rgb = pal.getpalette()[:768]
    rgb += [0] * (768 - len(rgb))
    palette = b"".join(bytes((rgb[i + 2], rgb[i + 1], rgb[i], 0)) for i in range(0, 768, 3))
    offsets, sizes, at = [], [], 8 + 4 + 4 + 4 + 64 + 64 + 1024
    for lv in levels:
        offsets.append(at)
        sizes.append(len(lv))
        at += len(lv)
    pad = [0] * (16 - len(levels))
    return (b"BLP2" + struct.pack("<I", 1) + bytes((1, 8, 8, 1)) + struct.pack("<II", *img.size)
            + struct.pack("<16I", *offsets, *pad) + struct.pack("<16I", *sizes, *pad) + palette + b"".join(levels))

PATCH = CLIENT_DATA / ("Patch-" + "Z" * 31 + "SeamlessMapUI.MPQ")
TRS = "Textures\\Minimap\\md5translate.trs"
OUT_DIR = "Esteria"  # our images: Textures\Minimap\Esteria\<map dir>\mapX_YY.blp
CONTINENTS = {0: "Azeroth", 1: "Kalimdor", 571: "Northrend"}
# Cataclysm area ids are missing from the client's AreaTable; this copy has them (field 2 = parent).
AREA_TABLE = Path(r"G:\EsteriaTransfers\Kalibros-OpenAzeroth-20261031\metadata\dbc\AreaTable.dbc")
UNDERWATER_ZONE = 5146  # Vashj'ir: drawn as seabed, the way players see it, not as open water
STEP = mo.CHUNK / 8.0  # yards between outer height vertices
MAGMA, SLIME = (205, 90, 30), (90, 140, 40)


def tile_key(directory: str, x: int, y: int) -> str:
    return f"{directory}\\map{x}_{y:02d}.blp"  # the client's s_minimapTileFormat


def transform_rows(db: lib.Dbc) -> list[list[int]]:
    """One WorldMapTransforms row per sea: its whole map onto the continent frame it shares (offset in yards)."""
    frames = {mid: next(s.offset for s in mo.SEAS if s.parent_id == mid) for mid in CONTINENTS}
    rows, next_id = [], max(r[0] for r in db.rows) + 1
    for sea in mo.SEAS:
        target = sea.parent_id if sea.parent_id is not None else 571
        assert not any(r[1] == sea.map_id for r in db.rows), f"WorldMapTransforms already has map {sea.map_id}"
        fx, fy = frames[target]
        # Global tile = local tile + frame offset; world X follows tile y, world Y tile x (both decreasing).
        dx, dy = (fy - sea.offset[1]) * mo.TILE, (fx - sea.offset[0]) * mo.TILE
        lim = 32 * mo.TILE
        rows.append([next_id, sea.map_id] + [lib.f2u(v) for v in (-lim, -lim, lim, lim)]
                    + [target, lib.f2u(dx), lib.f2u(dy), 0])
        next_id += 1
    return rows


def trs_entries(data: bytes) -> dict[str, str]:
    out = {}
    for line in data.decode("latin-1").splitlines():
        if "\t" in line and not line.startswith("dir:"):
            k, v = line.split("\t", 1)
            out[k.lower()] = v
    return out


class Renderer:
    def __init__(self, cf: lib.ClientFiles):
        self.cf = cf
        self.colours: dict[str, np.ndarray | None] = {}
        area = lib.Dbc(AREA_TABLE.read_bytes())
        parent = {r[0]: r[2] for r in area.rows}

        def under(a: int) -> bool:
            for _ in range(6):
                if a == UNDERWATER_ZONE:
                    return True
                a = parent.get(a, 0)
            return False

        self.underwater = {a for a in parent if under(a)}
        self.water = np.array(self.ocean_colour(), np.float32)

    def ocean_colour(self) -> tuple[int, int, int]:
        """Median colour of a stock open-sea minimap tile (Azeroth 25,63 area: the Great Sea off Stranglethorn)."""
        names = trs_entries(self.cf.read(TRS))
        for x, y in ((24, 60), (25, 60), (20, 50), (30, 60)):
            hit = names.get(tile_key("Azeroth", x, y).lower())
            data = hit and self.cf.read("Textures\\Minimap\\" + hit)
            if data:
                rgb = np.asarray(Image.open(io.BytesIO(data)).convert("RGB")).reshape(-1, 3)
                return tuple(int(v) for v in np.median(rgb, axis=0))
        return (31, 58, 82)

    def colour(self, name: str) -> np.ndarray | None:
        if name not in self.colours:
            data = self.cf.read(name)
            c = None
            if data:
                try:
                    c = np.asarray(Image.open(io.BytesIO(data)).convert("RGB"), np.float32).reshape(-1, 3).mean(0)
                except Exception:  # noqa: BLE001 - an unreadable texture just falls back to grey
                    c = None
            self.colours[name] = c
        return self.colours[name]

    def render(self, adt: bytes, big_alpha: bool) -> Image.Image | None:
        top = {t: o for t, o, _s in mo.chunks(adt) if t in ("MTEX", "MH2O")}
        mtex = []
        if "MTEX" in top:
            size = struct.unpack_from("<I", adt, top["MTEX"] + 4)[0]
            mtex = [n.decode("latin-1") for n in adt[top["MTEX"] + 8:top["MTEX"] + 8 + size].split(b"\0") if n]
        mh2o = top["MH2O"] + 8 if "MH2O" in top else None
        heights = np.zeros((129, 129), np.float32)
        img = np.full((256, 256, 3), 110.0, np.float32)
        level = np.full((256, 256), -1e9, np.float32)  # water surface per pixel
        liquid = np.zeros((256, 256), np.uint8)  # 1 water, 2 magma, 3 slime
        seabed = np.zeros((256, 256), bool)
        n = 0
        for tag, o, _s in mo.chunks(adt):
            if tag != "MCNK":
                continue
            h = o + 8
            flags, ix, iy, layers = struct.unpack_from("<4I", adt, h)
            if not (0 <= ix < 16 and 0 <= iy < 16):
                continue
            ofs_mcvt, _nrm, ofs_mcly = struct.unpack_from("<3I", adt, h + 0x14)
            ofs_mcal, size_mcal = struct.unpack_from("<2I", adt, h + 0x24)
            area_id = struct.unpack_from("<I", adt, h + 0x34)[0]
            base_z = struct.unpack_from("<f", adt, h + 0x70)[0]
            v = np.array(struct.unpack_from("<145f", adt, o + ofs_mcvt + 8), np.float32) + base_z
            outer = np.array([v[r * 17:r * 17 + 9] for r in range(9)])
            heights[iy * 8:iy * 8 + 9, ix * 8:ix * 8 + 9] = outer
            col = np.zeros((16, 16, 3), np.float32) + 110.0
            alpha_base = o + ofs_mcal + 8
            for k in range(min(layers, 4)):
                tex_id, lflags, aoff = struct.unpack_from("<3I", adt, o + ofs_mcly + 8 + k * 16)
                c = self.colour(mtex[tex_id]) if tex_id < len(mtex) else None
                if c is None:
                    continue
                if k == 0:
                    col[:] = c
                    continue
                a = alpha_plane(adt, alpha_base + aoff, lflags, big_alpha, flags)
                if a is None:
                    continue
                a = a.reshape(16, 4, 16, 4).mean((1, 3))[:, :, None] / 255.0
                col = col * (1 - a) + c * a
            img[iy * 16:iy * 16 + 16, ix * 16:ix * 16 + 16] = col
            seabed[iy * 16:iy * 16 + 16, ix * 16:ix * 16 + 16] = area_id in self.underwater
            if mh2o is not None:
                ofs_inst, count = struct.unpack_from("<2I", adt, mh2o + (iy * 16 + ix) * 12)
                if ofs_inst and count:
                    ltype, _lvf, lo, hi, xo, yo, w, hgt = struct.unpack_from("<HH2f4B", adt, mh2o + ofs_inst)
                    ys = slice(iy * 16 + yo * 2, iy * 16 + (yo + hgt) * 2)
                    xs = slice(ix * 16 + xo * 2, ix * 16 + (xo + w) * 2)
                    level[ys, xs] = (lo + hi) / 2
                    liquid[ys, xs] = 2 if ltype in (3, 7, 11, 19) else 3 if ltype in (4, 8, 12, 20) else 1
            n += 1
        if not n:
            return None
        # Hill shading, light from the north-west (image up = north, left = west).
        gy, gx = np.gradient(heights, STEP)
        shade = np.clip(1.0 + (-gx - gy) * 0.35 / np.sqrt(1 + gx * gx + gy * gy), 0.6, 1.3)
        shade = np.asarray(Image.fromarray(shade.astype(np.float32), "F").resize((256, 256), Image.BILINEAR))
        hpx = np.asarray(Image.fromarray(heights, "F").resize((256, 256), Image.BILINEAR))
        img = img * shade[:, :, None]
        depth = level - hpx
        wet = (liquid > 0) & (depth > 0)
        mix = np.where(seabed, 0.3, np.clip(0.45 + depth / 60.0, 0.0, 0.92))
        tint = np.where((liquid == 2)[:, :, None], MAGMA, np.where((liquid == 3)[:, :, None], SLIME, self.water))
        img = np.where(wet[:, :, None], img * (1 - mix[:, :, None]) + tint * mix[:, :, None], img)
        return Image.fromarray(np.clip(img, 0, 255).astype(np.uint8), "RGB")


def alpha_plane(adt: bytes, at: int, lflags: int, big: bool, chunk_flags: int) -> np.ndarray | None:
    """64x64 alpha of one layer: RLE-compressed (MCLY 0x200), 8-bit (big alpha) or 4-bit."""
    if lflags & 0x200:
        out, p = bytearray(), at
        while len(out) < 4096 and p < len(adt):
            b = adt[p]
            p += 1
            count = b & 0x7F
            if b & 0x80:
                out += bytes([adt[p]]) * count
                p += 1
            else:
                out += adt[p:p + count]
                p += count
        return np.frombuffer(bytes(out[:4096]).ljust(4096, b"\0"), np.uint8).reshape(64, 64).astype(np.float32)
    if big:
        raw = adt[at:at + 4096]
        return np.frombuffer(raw.ljust(4096, b"\0"), np.uint8).reshape(64, 64).astype(np.float32)
    raw = np.frombuffer(adt[at:at + 2048].ljust(2048, b"\0"), np.uint8)
    a = np.stack([raw & 0xF, raw >> 4], axis=1).reshape(64, 64).astype(np.float32) * 17
    if not chunk_flags & 0x8000:  # not "do not fix alpha": the last row and column repeat the one before
        a[:, 63], a[63, :] = a[:, 62], a[62, :]
    return a


def main() -> None:
    action = sys.argv[1] if len(sys.argv) > 1 else "plan"
    if action == "install" and PATCH.exists():
        PATCH.unlink()  # ours: rebuild from what is underneath
    cf = lib.ClientFiles(CLIENT_DATA, HERE)
    cf.archives = [p for p in cf.archives if p.name.lower() != PATCH.name.lower()]
    cf.open()
    r = Renderer(cf)
    print(f"ocean colour {tuple(int(v) for v in r.water)}")

    if action == "preview":
        out = Path(sys.argv[3] if len(sys.argv) > 3 else HERE)
        directory = sys.argv[2].split()[0]
        big = mphd_big(cf, directory)
        for xy in sys.argv[2].split()[1:]:
            x, y = map(int, xy.split(","))
            img = r.render(cf.read(f"{mo.SEAS[0].folder(directory)}_{x}_{y}.adt"), big)
            img.save(out / f"{directory}_{x}_{y}.png")
            stock = trs_entries(cf.read(TRS)).get(tile_key(directory, x, y).lower())
            if stock:
                Image.open(io.BytesIO(cf.read("Textures\\Minimap\\" + stock))).save(out / f"{directory}_{x}_{y}_stock.png")
        print(f"previews in {out}")
        return

    trs_raw = cf.read(TRS)
    print(f"md5translate.trs provider: {cf.provider(TRS)}")
    names = trs_entries(trs_raw)
    files: dict[str, bytes] = {}
    added: dict[str, str] = {}
    for mid, directory in CONTINENTS.items():
        folder = mo.SEAS[0].folder(directory)
        big = mphd_big(cf, directory)
        rendered = 0
        for (x, y) in sorted(mo.parent_tiles(cf.read(folder + ".wdt"))):
            key = tile_key(directory, x, y)
            if key.lower() in names:
                continue
            target = f"{OUT_DIR}\\{key}"
            if action == "install":
                img = r.render(cf.read(f"{folder}_{x}_{y}.adt"), big)
                if img is None:
                    continue
                files["Textures\\Minimap\\" + target] = encode_blp(img)
            added[key] = target
            rendered += 1
        print(f"{directory}: {rendered} tiles rendered")

    ocean_target = f"{OUT_DIR}\\ocean.blp"
    tpl = mo.SEAS[0]
    if action == "install":
        files["Textures\\Minimap\\" + ocean_target] = encode_blp(r.render(
            cf.read(f"{tpl.folder(tpl.template_dir)}_{tpl.template[0]}_{tpl.template[1]}.adt"),
            mphd_big(cf, tpl.template_dir)))
    for sea in mo.SEAS:
        folder = sea.folder(sea.directory)
        wdt = cf.read(folder + ".wdt")
        if wdt is None:
            print(f"{sea.directory}: not installed, skipped")
            continue
        manifest = cf.read(folder + ".seamless")
        copies = {tuple(map(int, line.split()[:2])) for line in (manifest or b"").decode().splitlines()[1:] if line}
        counts = [0, 0]
        for (x, y) in sorted(mo.parent_tiles(wdt)):
            if (x, y) in copies:
                src = tile_key(sea.parent_dir, x, y)
                target = names.get(src.lower()) or added.get(src)
                counts[0] += 1
            else:
                target = ocean_target
                counts[1] += 1
            if target:
                added[tile_key(sea.directory, x, y)] = target
        print(f"{sea.directory}: {counts[0]} continent copies, {counts[1]} ocean tiles")

    wmt = lib.Dbc(cf.read("DBFilesClient\\WorldMapTransforms.dbc"))
    new_rows = transform_rows(wmt)
    wmt.rows.extend(new_rows)
    print(f"WorldMapTransforms provider: {cf.provider('DBFilesClient/WorldMapTransforms.dbc')}; rows "
          + ", ".join(f"{row[1]}->{row[6]} offset ({lib.u2f(row[7]):.0f}, {lib.u2f(row[8]):.0f})" for row in new_rows))
    print(f"md5translate entries added: {len(added)}; images: {len(files)}")
    if action != "install":
        return

    # Ours first: the client stops reading at the last line, so the stock file's own ending stays last.
    ours = "dir: Esteria\r\n" + "".join(f"{k}\t{v}\r\n" for k, v in added.items())
    files[TRS] = ours.encode("latin-1") + trs_raw
    files["DBFilesClient\\WorldMapTransforms.dbc"] = wmt.to_bytes()
    storm = lib.storm()
    storm.create_archive(PATCH, files, compress=True)
    handle = lib.open_ro(PATCH)
    assert storm.read(handle, TRS) == files[TRS], "patch read-back failed"
    print(f"installed {PATCH} ({sum(len(v) for v in files.values()) / 1e6:.0f} MB uncompressed)")


def mphd_big(cf: lib.ClientFiles, directory: str) -> bool:
    wdt = cf.read(mo.SEAS[0].folder(directory) + ".wdt")
    return bool(next(struct.unpack_from("<I", wdt, o + 8)[0] for t, o, _s in mo.chunks(wdt) if t == "MPHD") & 0x4)


if __name__ == "__main__":
    main()
