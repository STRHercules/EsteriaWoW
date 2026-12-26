"""Lets the worgen's Running Wild (110052, 110053) be cancelled by pressing it again.

The client only cancels an active spell on a second press if its row has an active icon. These two rows had none, so the
icon they already show is used. esteria_client_dbc.py makes the rows, but the table players load is the Racials
overlay's copy, so that one is patched here. Safe to re-run.

  python tools/running_wild_toggle.py <client Data folder> <output folder>    # writes the patched overlay, changes nothing
"""
import shutil
import struct
import sys
from pathlib import Path

SPELLS = (110052, 110053)


def with_toggle(data, icon, active):
    """The same table with the active icon of SPELLS set; `icon` and `active` are the two field numbers."""
    count, _, size, _ = struct.unpack("<4I", data[4:20])
    out, found = bytearray(data), set()
    for row in range(20, 20 + count * size, size):
        spell, = struct.unpack_from("<I", out, row)
        if spell in SPELLS:
            out[row + active * 4:row + active * 4 + 4] = out[row + icon * 4:row + icon * 4 + 4]
            found.add(spell)
    if found != set(SPELLS):
        raise SystemExit(f"Running Wild rows missing: {sorted(set(SPELLS) - found)}")
    return bytes(out)


def main(folder, output):
    from bloodfang_form import OVERLAY, TABLES, winner
    from cars_mount_pack import Storm
    from drakkin_drakonid_racials import field_index
    from slime_centaur_racials import STORM_DLL

    storm, fields, name = Storm(STORM_DLL), field_index(), TABLES + "Spell.dbc"
    source, data = winner(storm, folder, name)
    if source.lower() != OVERLAY.lower():
        raise SystemExit(f"players load Spell.dbc from {source}, not {OVERLAY}; patch that one instead")
    patched = with_toggle(data, fields["SpellIconID"], fields["ActiveIconID"])
    output.mkdir(parents=True, exist_ok=True)
    staged = output / OVERLAY
    shutil.copy2(folder / OVERLAY, staged)
    storm.replace_archive_entries(staged, {name: patched}, compress=True)
    storm.compact_archive(staged)
    archive = storm.open_archive(staged)
    try:
        assert storm.read(archive, name) == patched
    finally:
        storm.dll.SFileCloseArchive(archive)
    print("staged", staged, staged.stat().st_size)


if __name__ == "__main__":
    main(Path(sys.argv[1]), Path(sys.argv[2]))
