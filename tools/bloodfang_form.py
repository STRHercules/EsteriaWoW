"""Adds the Bloodfang Worgen look (retail display 36772) to the client for the Bloodmage's Cursed Form.

The worgen model, skins and faces already ship with the playable race. Missing are the two table rows and the one
ready-made skin texture the client needs for a creature with a character body, which is put together here from the
race's own art. All three go into the Racials overlay, which already carries the CreatureDisplayInfo players load.
Safe to re-run; run it again if that overlay is rebuilt. The server half is
rev_20261220100000000_bloodfang_cursed_form.sql.

  python tools/bloodfang_form.py <client Data folder> <output folder>    # writes the patched overlay, changes nothing
"""
import shutil
import struct
import sys
import tempfile
from pathlib import Path

from PIL import Image

from cars_mount_pack import Storm
from skin_additions import png_to_blp
from slime_centaur_racials import STORM_DLL

OVERLAY = "Patch-" + "Z" * 45 + "Racials.MPQ"
TABLES = "DBFilesClient" + chr(92)
# ID, model (WorgenMale), sound, extended info, scale 1.0, alpha, no textures or portrait, blood 3
DISPLAY = (36772, 3141, 0, 24245, 0x3F800000, 255, 0, 0, 0, 0, 3, 0, 0, 0, 0, 0)
# ID, race 12 (worgen), male, skin, face, hair, hair color, facial hair, 11 empty item slots, flags; then the texture
EXTRA = (24245, 12, 0, 3, 2, 1, 0, 9) + (0,) * 12
BAKE = "BloodfangWorgen.blp"
WORGEN = chr(92).join(("Character", "Worgen", "Male", "WorgenMale"))
# The skin (color 3), then what is laid over it and where: face 2 and the loincloth.
LAYERS = (("Skin00_03", (0, 0)), ("FaceUpper02_03", (0, 320)), ("FaceLower02_03", (0, 384)),
          ("NakedPelvisSkin_regular", (256, 192)))


def with_row(data, row, text=None):
    magic, count, fields, size, strings = struct.unpack("<4s4I", data[:20])
    if text:
        # Appended once; a second run finds it again.
        tail, needle = data[20 + count * size:], b"\0" + text.encode("ascii") + b"\0"
        if needle not in tail:
            data += needle[1:]
            strings += len(needle) - 1
        row += (data[20 + count * size:].index(needle) + 1,)
    if fields != len(row):
        raise SystemExit(f"unexpected table layout: {fields} fields")
    rows = [data[20 + i * size:20 + (i + 1) * size] for i in range(count)]
    kept = [r for r in rows if r[:4] != struct.pack("<I", row[0])] + [struct.pack(f"<{fields}I", *row)]
    return struct.pack("<4s4I", magic, len(kept), fields, size, strings) + b"".join(kept) + data[20 + count * size:]


def winner(storm, folder, name):
    """The copy the client loads: the highest patch-*.MPQ that carries the file."""
    archives = sorted(folder.glob("[Pp]atch-*.[Mm][Pp][Qq]"), key=lambda p: p.name.lower(), reverse=True)
    for path in archives:
        archive = storm.open_archive(path)
        try:
            return path.name, storm.read(archive, name)
        except OSError:
            continue
        finally:
            storm.dll.SFileCloseArchive(archive)
    raise SystemExit(f"{name} not found in {folder}")


def bake(storm, folder):
    skin = None
    for name, corner in LAYERS:
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "layer.blp"
            path.write_bytes(winner(storm, folder, WORGEN + name + ".blp")[1])
            layer = Image.open(path).convert("RGBA")
        if skin:
            skin.paste(layer, corner, layer)
        else:
            skin = layer.copy()
            skin.putalpha(255)
    return skin


def main(folder, output):
    storm = Storm(STORM_DLL)
    output.mkdir(parents=True, exist_ok=True)
    preview = output / "BloodfangWorgen.png"
    bake(storm, folder).save(preview)
    entries = {chr(92).join(("Textures", "BakedNpcTextures", BAKE)): png_to_blp(preview)}
    for table, row, text in (("CreatureDisplayInfo.dbc", DISPLAY, None), ("CreatureDisplayInfoExtra.dbc", EXTRA, BAKE)):
        source, data = winner(storm, folder, TABLES + table)
        if source.lower() > OVERLAY.lower():
            raise SystemExit(f"{source} outranks {OVERLAY} for {table}; patch that one instead")
        entries[TABLES + table] = with_row(data, row, text)
        print(table, "from", source, len(data), "->", len(entries[TABLES + table]))
    staged = output / OVERLAY
    shutil.copy2(folder / OVERLAY, staged)
    storm.replace_archive_entries(staged, entries)
    archive = storm.open_archive(staged)
    try:
        assert all(storm.read(archive, name) == data for name, data in entries.items())
    finally:
        storm.dll.SFileCloseArchive(archive)
    print("staged", staged, staged.stat().st_size)


if __name__ == "__main__":
    main(Path(sys.argv[1]), Path(sys.argv[2]))
