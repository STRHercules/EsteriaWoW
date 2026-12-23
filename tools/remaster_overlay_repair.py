"""Repairs two clashes between the remastered models in Patch-5-Merged and the archives that load after it.

- Hippogryph roost: patch-I-Merged replaces only the .m2, so the old model (993 vertices) is drawn with the remastered
  .skin files, which name up to 13661. That gave the huge stretched triangles at night elf flight masters and a client
  crash. The remastered .m2 goes on top again, so model and skins match.
- White creatures (kobolds, slimes, ogre magi, ...): these models need two or three textures, but the
  CreatureDisplayInfo that wins has the stock rows, which name one. The texture names come back from Patch-5-Merged.

Both go into the Racials overlay, which already carries the CreatureDisplayInfo players load. Safe to re-run; run it
again if that overlay is rebuilt. Client only, the server does not read texture names.

  python tools/remaster_overlay_repair.py <client Data folder> <output folder>   # writes the patched overlay only
"""
import shutil
import struct
import sys
from functools import cache
from pathlib import Path

from bloodfang_form import OVERLAY, TABLES, winner
from cars_mount_pack import Storm
from slime_centaur_racials import STORM_DLL

REMASTER = "Patch-5-Merged.MPQ"
ROOST = r"World\Generic\NightElf\Passive Doodads\HippogryphRoost\HippogryphRoost"
MODEL, TEXTURES = 1, slice(6, 9)
SKIN_TYPES = (11, 12, 13)   # M2 texture types filled from a display row's three texture names


class Table:
    def __init__(self, data):
        _magic, count, self.fields, self.size, _strings = struct.unpack("<4s4I", data[:20])
        end = 20 + count * self.size
        self.rows = {row[0]: list(row) for row in struct.iter_unpack(f"<{self.fields}I", data[20:end])}
        self.strings = bytearray(data[end:])

    def text(self, offset):
        return self.strings[offset:self.strings.index(0, offset)].decode("latin-1")

    def add(self, text):
        needle = b"\0" + text.encode("latin-1") + b"\0"
        if needle not in self.strings:
            self.strings += needle[1:]
        return self.strings.index(needle) + 1

    def pack(self):
        body = b"".join(struct.pack(f"<{self.fields}I", *row) for row in self.rows.values())
        return struct.pack("<4s4I", b"WDBC", len(self.rows), self.fields, self.size, len(self.strings)) + body \
            + self.strings


def needed_textures(model):
    """Which of a display row's three textures the model draws with."""
    count, offset = struct.unpack_from("<II", model, 0x50)
    types = {struct.unpack_from("<I", model, offset + 16 * i)[0] for i in range(count)}
    return [slot for slot, kind in enumerate(SKIN_TYPES) if kind in types]


def restore(live, remaster, needs):
    """Gives live rows the remaster's texture names where the row leaves a texture its model needs empty."""
    changed = []
    for display, row in live.rows.items():
        source = remaster.rows.get(display)
        if not source or source[MODEL] != row[MODEL]:
            continue
        names = [remaster.text(offset) for offset in source[TEXTURES]]
        slots = needs(row[MODEL])
        if any(not live.text(row[TEXTURES][slot]) for slot in slots) and all(names[slot] for slot in slots):
            row[TEXTURES] = [live.add(name) if name else 0 for name in names]
            changed.append(display)
    return changed


def max_vertex(skin):
    count, offset = struct.unpack_from("<II", skin, 4)
    return max(struct.unpack_from(f"<{count}H", skin, offset))


def main(folder, output):
    storm = Storm(STORM_DLL)
    pack = storm.open_archive(folder / REMASTER)
    try:
        roost = storm.read(pack, ROOST + ".m2")
        remaster = Table(storm.read(pack, TABLES + "CreatureDisplayInfo.dbc"))
    finally:
        storm.dll.SFileCloseArchive(pack)
    vertices = struct.unpack_from("<I", roost, 0x3C)[0]
    for level in range(4):
        assert max_vertex(winner(storm, folder, f"{ROOST}0{level}.skin")[1]) < vertices

    source, data = winner(storm, folder, TABLES + "CreatureDisplayInfo.dbc")
    if source.lower() > OVERLAY.lower():
        raise SystemExit(f"{source} outranks {OVERLAY}; patch that one instead")
    live = Table(data)
    models = Table(winner(storm, folder, TABLES + "CreatureModelData.dbc")[1])

    @cache
    def needs(model):
        # Only where the remastered model is the one players load.
        if model not in models.rows:
            return []
        try:
            name, m2 = winner(storm, folder, models.text(models.rows[model][2]).rsplit(".", 1)[0] + ".m2")
        except SystemExit:
            return []
        return needed_textures(m2) if name == REMASTER and m2[:4] == b"MD20" else []

    # Looking a model up opens every archive, so ask only about rows the remaster gives more textures than ours.
    fuller = {row[MODEL] for display, row in remaster.rows.items() if display in live.rows and
              any(remaster.text(new) and not live.text(old)
                  for new, old in zip(row[TEXTURES], live.rows[display][TEXTURES]))}
    changed = restore(live, remaster, lambda model: needs(model) if model in fuller else [])

    entries = {TABLES + "CreatureDisplayInfo.dbc": live.pack(), ROOST + ".m2": roost}
    output.mkdir(parents=True, exist_ok=True)
    staged = output / OVERLAY
    shutil.copy2(folder / OVERLAY, staged)
    storm.replace_archive_entries(staged, entries)
    archive = storm.open_archive(staged)
    try:
        assert all(storm.read(archive, name) == data for name, data in entries.items())
    finally:
        storm.dll.SFileCloseArchive(archive)
    print(len(changed), "displays repaired:", *changed)
    print("staged", staged, staged.stat().st_size)


def self_check():
    def table(rows, strings):
        return Table(struct.pack("<4s4I", b"WDBC", len(rows), 9, 36, len(strings)) +
                     b"".join(struct.pack("<9I", *row) for row in rows) + strings)

    live = table([(1, 26, 0, 0, 0, 0, 1, 0, 0), (2, 26, 0, 0, 0, 0, 1, 1, 1), (3, 27, 0, 0, 0, 0, 1, 0, 0)], b"\0old\0")
    new = table([(i, 26, 0, 0, 0, 0, 1, 6, 11) for i in (1, 2, 3)], b"\0body\0hair\0gear\0")
    assert restore(live, new, lambda _model: [0, 1, 2]) == [1]      # 2 is complete, 3 has another model
    again = Table(live.pack())
    assert [again.text(o) for o in again.rows[1][TEXTURES]] == ["body", "hair", "gear"]
    assert again.text(again.rows[2][6]) == "old"
    assert restore(again, new, lambda _model: [0, 1, 2]) == []


if __name__ == "__main__":
    self_check()
    main(Path(sys.argv[1]), Path(sys.argv[2]))
