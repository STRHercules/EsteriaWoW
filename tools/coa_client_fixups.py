"""Add the lookup rows that imported Conquest of Azeroth spells use and stock 3.3.5a does not have.

Spells name their range, area, duration and cast time by row id. The class import copied the spells but not these
rows, so such a spell had no range at all ("Out of range") or an area of zero yards. Writes the server update, a
client archive with the full tables plus the Malefic Arrow spellbook rows, and a copy of the archive that holds the
effective Spell.dbc with Sanguine Mend's tooltip condition corrected (it named spell 680688, which does not exist).

    python tools/coa_client_fixups.py --storm StormLib.dll --donor <CoA DBC folder> --data <client>/Data \
        --spell-archive <client>/Data/Patch-...Racials.MPQ --out <folder> --sql <update.sql>
"""
import argparse
import ctypes
import glob
import os
import shutil
import struct
from ctypes import wintypes

RANGE = (113, 192, 193, 195, 197, 202, 205, 207, 212, 217, 219, 222, 227, 232, 247, 445)
RADIUS = (66, 190, 191, 192, 193, 195, 197, 199, 202, 207, 212, 217, 219, 227, 287, 387, 437)
DURATION = (489, 509, 514, 608, 663, 792, 793)
CAST_TIME = (210,)
# table: (rows, archive under Data with the stock table, SQL table, SQL columns, row format after the id)
TABLES = {
    "SpellRange": (RANGE, "enUS/patch-enUS-3.MPQ", "spellrange_dbc",
                   "RangeMin_1,RangeMin_2,RangeMax_1,RangeMax_2,Flags", "4fI"),
    "SpellRadius": (RADIUS, "enUS/patch-enUS.MPQ", "spellradius_dbc", "Radius,RadiusPerLevel,RadiusMax", "3f"),
    "SpellDuration": (DURATION, "enUS/patch-enUS-3.MPQ", "spellduration_dbc",
                      "Duration,DurationPerLevel,MaxDuration", "3i"),
    "SpellCastTimes": (CAST_TIME, "enUS/patch-enUS-2.MPQ", "spellcasttimes_dbc", "Base,PerLevel,Minimum", "3i"),
}
COA_ARCHIVE = "Patch-ZZZZZZZZZZZZZZZZZZZZZZZZCoA.MPQ"
LOOKUP_ARCHIVE = "Patch-" + "Z" * 48 + "CoALookups.MPQ"
WITCH_DOCTOR_LINE = 1013
MALEFIC_ARROWS = (801674, 680908, 680909, 680910, 573265, 572364, 572365, 570240, 570241)
MEND_WRONG, MEND_RIGHT = b"$?s680688[", b"$?s681078["

# The map import built these tables on an old base, so stock rows went missing: Icecrown Citadel's door among them.
MAPS_ARCHIVE = "Patch-ZZZZZZZZZZZZZZZZZZZZZZZZZZZCoAMapsDbc.MPQ"
RESTORE = {"AreaTrigger": (), "WorldSafeLocs": range(5, 21), "SoundAmbience": ()}  # table: its string columns

HANDLE, DWORD = ctypes.c_void_p, wintypes.DWORD


class Storm:
    def __init__(self, path):
        self.lib = ctypes.WinDLL(path)
        for name, args in (("SFileOpenArchive", [ctypes.c_wchar_p, DWORD, DWORD, ctypes.POINTER(HANDLE)]),
                           ("SFileCreateArchive", [ctypes.c_wchar_p, DWORD, DWORD, ctypes.POINTER(HANDLE)]),
                           ("SFileOpenFileEx", [HANDLE, ctypes.c_char_p, DWORD, ctypes.POINTER(HANDLE)]),
                           ("SFileReadFile", [HANDLE, HANDLE, DWORD, ctypes.POINTER(DWORD), HANDLE]),
                           ("SFileAddFileEx", [HANDLE, ctypes.c_wchar_p, ctypes.c_char_p, DWORD, DWORD, DWORD]),
                           ("SFileCompactArchive", [HANDLE, HANDLE, ctypes.c_bool]),
                           ("SFileCloseArchive", [HANDLE]), ("SFileCloseFile", [HANDLE])):
            function = getattr(self.lib, name)
            function.argtypes, function.restype = args, ctypes.c_bool
        self.lib.SFileGetFileSize.argtypes, self.lib.SFileGetFileSize.restype = [HANDLE, HANDLE], DWORD

    def call(self, name, *args):
        if not getattr(self.lib, name)(*args):
            raise SystemExit(f"{name} failed: {ctypes.GetLastError()}")

    def read(self, archive, name):
        mpq, file, done = HANDLE(), HANDLE(), DWORD()
        self.call("SFileOpenArchive", archive, 0, 0x100, ctypes.byref(mpq))
        self.call("SFileOpenFileEx", mpq, name.encode(), 0, ctypes.byref(file))
        size = self.lib.SFileGetFileSize(file, None)
        data = ctypes.create_string_buffer(size)
        self.call("SFileReadFile", file, data, size, ctypes.byref(done), None)
        self.lib.SFileCloseFile(file)
        self.lib.SFileCloseArchive(mpq)
        return data.raw[:done.value]

    def write(self, archive, files, create):
        mpq = HANDLE()
        if create:
            self.call("SFileCreateArchive", archive, 0x00100000, 16, ctypes.byref(mpq))
        else:
            self.call("SFileOpenArchive", archive, 0, 0, ctypes.byref(mpq))
        for name, data in files.items():
            loose = archive + ".tmp"
            with open(loose, "wb") as out:
                out.write(data)
            self.call("SFileAddFileEx", mpq, loose, name.encode(), 0x80000200, 2, 2)  # replace, zlib
            os.remove(loose)
        if not create:
            self.call("SFileCompactArchive", mpq, None, False)
        self.call("SFileCloseArchive", mpq)


class Dbc:
    def __init__(self, data):
        assert data[:4] == b"WDBC"
        count, self.fields, self.size, _ = struct.unpack_from("<4I", data, 4)
        end = 20 + count * self.size
        self.rows = {struct.unpack_from("<I", data, at)[0]: data[at:at + self.size] for at in range(20, end, self.size)}
        self.strings = data[end:]

    def text(self, offset):
        return self.strings[offset:self.strings.index(b"\0", offset) + 1]

    def pack(self, ordered=True):
        rows = b"".join(self.rows[key] for key in (sorted(self.rows) if ordered else self.rows))
        return struct.pack("<4s4I", b"WDBC", len(self.rows), self.fields, self.size, len(self.strings)) + rows + self.strings


def registry_ids(data, table):
    """Rows the client adds to a table itself at startup. It refuses to start when an id is there twice."""
    ids = set()
    for path in glob.glob(os.path.join(data, "Retail", "Registries", "*", table.lower() + ".dbc")):
        with open(path, "rb") as source:
            ids |= set(Dbc(source.read()).rows)
    return ids


def restored_tables(storm, data):
    """The map import's tables with the stock rows it lost put back."""
    files = {}
    for table, strings in RESTORE.items():
        name = f"DBFilesClient\\{table}.dbc"
        stock = Dbc(storm.read(os.path.join(data, "enUS/patch-enUS-3.MPQ"), name))
        used = Dbc(storm.read(os.path.join(data, MAPS_ARCHIVE), name))
        assert (stock.fields, stock.size) == (used.fields, used.size), table
        for row_id in sorted(set(stock.rows) - set(used.rows) - registry_ids(data, table)):
            row = bytearray(stock.rows[row_id])
            for column in strings:
                text = stock.text(struct.unpack_from("<I", row, column * 4)[0])
                struct.pack_into("<I", row, column * 4, len(used.strings) if text != b"\0" else 0)
                used.strings += text if text != b"\0" else b""
            used.rows[row_id] = bytes(row)
        if table == "AreaTrigger":  # the client reads a map's rows until the first row of a higher map
            used.rows = dict(sorted(used.rows.items(), key=lambda row: (struct.unpack_from("<I", row[1], 4)[0], row[0])))
            files[name] = used.pack(ordered=False)
        else:
            files[name] = used.pack()
        check = Dbc(files[name])
        assert set(stock.rows) <= set(check.rows) | registry_ids(data, table), table
    return files


def main():
    parser = argparse.ArgumentParser()
    for name in ("storm", "donor", "data", "spell-archive", "out", "sql"):
        parser.add_argument("--" + name, required=True)
    args = parser.parse_args()
    storm, client, sql = Storm(args.storm), {}, []

    for table, (ids, archive, sql_table, columns, layout) in TABLES.items():
        name = f"DBFilesClient\\{table}.dbc"
        base = Dbc(storm.read(os.path.join(args.data, archive), name))
        with open(os.path.join(args.donor, table + ".dbc"), "rb") as source:
            donor = Dbc(source.read())
        assert (base.fields, base.size) == (donor.fields, donor.size), table
        assert not set(ids) & set(base.rows), table
        values, added = [], registry_ids(args.data, table)
        for row_id in ids:
            row = bytearray(donor.rows[row_id])
            fields = struct.unpack_from("<" + layout, row, 4)
            if table == "SpellRange":  # two localised names, each 16 strings and a mask
                for column in list(range(6, 22)) + list(range(23, 39)):
                    text = donor.text(struct.unpack_from("<I", row, column * 4)[0])
                    offset = len(base.strings) if text != b"\0" else 0
                    base.strings += text if offset else b""
                    struct.pack_into("<I", row, column * 4, offset)
            if row_id not in added:
                base.rows[row_id] = bytes(row)
            values.append("(%s)" % ", ".join("%g" % v if isinstance(v, float) else str(v) for v in (row_id, *fields)))
        client[name] = base.pack()
        sql.append(f"DELETE FROM `{sql_table}` WHERE `ID` IN ({', '.join(map(str, ids))});\n"
                   f"INSERT INTO `{sql_table}` (`ID`, {', '.join(f'`{c}`' for c in columns.split(','))}) VALUES\n"
                   + ",\n".join(values) + ";\n")

    abilities = Dbc(storm.read(os.path.join(args.data, COA_ARCHIVE), "DBFilesClient\\SkillLineAbility.dbc"))
    spells = {struct.unpack_from("<I", row, 8)[0] for row in abilities.rows.values()}
    added = registry_ids(args.data, "SkillLineAbility")
    free = max(row_id for row_id in abilities.rows if row_id < 70000) + 1
    for row_id, spell in enumerate(MALEFIC_ARROWS, free):
        assert spell not in spells and row_id < 70000 and row_id not in added
        abilities.rows[row_id] = struct.pack("<14I", row_id, WITCH_DOCTOR_LINE, spell, 0, 1535, 0, 0, 1, *[0] * 6)
    client["DBFilesClient\\SkillLineAbility.dbc"] = abilities.pack()
    client.update(restored_tables(storm, args.data))

    os.makedirs(args.out, exist_ok=True)
    lookups = os.path.join(args.out, LOOKUP_ARCHIVE)
    if os.path.exists(lookups):
        os.remove(lookups)
    storm.write(lookups, client, create=True)

    spell = storm.read(args.spell_archive, "DBFilesClient\\Spell.dbc")
    assert spell.count(MEND_WRONG) and b"680688" not in spell.replace(MEND_WRONG, b"")
    copy = os.path.join(args.out, os.path.basename(args.spell_archive))
    shutil.copyfile(args.spell_archive, copy)
    storm.write(copy, {"DBFilesClient\\Spell.dbc": spell.replace(MEND_WRONG, MEND_RIGHT)}, create=False)

    for archive, files in ((lookups, client), (copy, {"DBFilesClient\\Spell.dbc": spell.replace(MEND_WRONG, MEND_RIGHT)})):
        for name, data in files.items():
            assert storm.read(archive, name) == data, name
        print(os.path.getsize(archive), archive)

    with open(args.sql, "w", encoding="utf-8", newline="\n") as out:
        out.write("-- Range, area, duration and cast time rows that imported class spells use and the stock tables lack.\n"
                  "-- Without them about 500 spells had no range or an area of zero yards. Written by\n"
                  "-- tools/coa_client_fixups.py.\n\n" + "\n".join(sql))


if __name__ == "__main__":
    main()
