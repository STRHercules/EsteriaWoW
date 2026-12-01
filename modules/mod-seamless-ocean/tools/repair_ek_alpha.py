"""Repairs the Eastern Kingdoms tiles the client cannot load ("CMapChunk::UnpackAlphaShadowBits(): Bad genformat").

`Azeroth.wdt` sets MPHD 0x4 (big alpha), so every MCNK needs flag 0x8000 (do not fix the alpha map): the client
unpacks every chunk's alpha/shadow texture and, without the flag, only knows the legacy 4-bit path and stops. The
island block at EK columns 3-9, rows 54-60 (from patch-N-Merged) holds 8-bit 4096-byte alpha maps (expanded from
4-bit: every byte is 0xNN), but its MCLY offsets still step by 2048 (the 4-bit stride) and none of its chunks has
0x8000. The repair is in place: offsets to 4096 * k, flag 0x8000 on every chunk; nothing moves. A textured chunk that
does not match that exact pattern stops the tool. Run with WoW closed.

  python -I repair_ek_alpha.py check      # list broken tiles and whether each matches the pattern
  python -I repair_ek_alpha.py install    # write the repair patch (sorts after patch-N-Merged)
  python -I repair_ek_alpha.py uninstall
"""

from __future__ import annotations

import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import make_ocean_maps as sea  # noqa: E402
from make_test_map import CLIENT_DATA, lib  # noqa: E402

PATCH = CLIENT_DATA / ("Patch-" + "Z" * 31 + "SeamlessEKAlphaFix.MPQ")
FOLDER = "World\\Maps\\Azeroth\\Azeroth"
ALPHA = 4096  # bytes per uncompressed 8-bit alpha map
OLD_STRIDE = 2048  # the stale 4-bit offset step


def repair(adt: bytes) -> bytes:
    out = bytearray(adt)
    for tag, o, _s in sea.chunks(adt):
        if tag != "MCNK":
            continue
        h = o + 8
        flags, layers = struct.unpack_from("<I", adt, h)[0], struct.unpack_from("<I", adt, h + 0xC)[0]
        if flags & 0x8000:
            continue
        if layers < 2:  # no alpha map: the flag alone
            struct.pack_into("<I", out, h, flags | 0x8000)
            continue
        mcly = o + struct.unpack_from("<I", adt, h + 0x1C)[0] + 8
        mcal = o + struct.unpack_from("<I", adt, h + 0x24)[0]
        assert adt[mcal:mcal + 4] == b"LACM", "MCAL not where the header says"
        mcal_size = struct.unpack_from("<I", adt, mcal + 4)[0]
        assert mcal_size == ALPHA * (layers - 1), (mcal_size, layers)
        for k in range(1, layers):
            layer_flags, offset = struct.unpack_from("<II", adt, mcly + 16 * k + 4)
            assert layer_flags & 0x100 and not layer_flags & 0x200, hex(layer_flags)  # uncompressed alpha map
            assert offset == OLD_STRIDE * (k - 1), (k, offset)
            struct.pack_into("<I", out, mcly + 16 * k + 8, ALPHA * (k - 1))
        data = adt[mcal + 8:mcal + 8 + mcal_size]
        assert all(b >> 4 == b & 15 for b in data), "alpha bytes are not expanded 4-bit values"
        struct.pack_into("<I", out, h, flags | 0x8000)
    return bytes(out)


def main() -> None:
    action = sys.argv[1] if len(sys.argv) > 1 else "check"
    if PATCH.exists() and action in ("install", "uninstall"):
        PATCH.unlink()  # before ClientFiles opens it, so the scan sees the unrepaired tiles
    if action == "uninstall":
        print(f"removed {PATCH.name}")
        return
    cf = lib.ClientFiles(CLIENT_DATA, HERE).open()
    tiles = sea.parent_tiles(cf.read(FOLDER + ".wdt"))
    files = {}
    for x, y in sorted(tiles):
        name = f"{FOLDER}_{x}_{y}.adt"
        adt = cf.read(name)
        if sea.has_unfixed_alpha(adt):
            fixed = repair(adt)
            assert not sea.has_unfixed_alpha(fixed) and len(fixed) == len(adt)
            files[name] = fixed
    print(f"{len(files)} broken tiles, all match the stale-offset pattern:", sorted(files))
    if action != "install" or not files:
        return
    lib.storm().create_archive(PATCH, files, compress=True)
    handle = lib.open_ro(PATCH)
    assert all(lib.storm().read(handle, n) == d for n, d in files.items()), "patch read-back failed"
    print(f"installed {PATCH}")


if __name__ == "__main__":
    main()
