"""Adds the reputation tokens to a copy of the client's item registry (Data/Retail/Registries/<name>/item.dbc).

    python client_items.py OLD_ITEM_DBC NEW_ITEM_DBC

Point `tables` in RetailCasc.ini at the folder that holds the new file and the old one's other tables.
"""
import re
import struct
import sys
from pathlib import Path

SQL = Path(__file__).resolve().parents[1] / "data/sql/db-world/esteria_reputation.sql"


def main(old: Path, new: Path) -> None:
    sql = SQL.read_text(encoding="utf-8")
    factions = [int(x) for x in re.findall(r"\((\d+), '", sql)]
    display = int(re.search(r"'\)'\), (\d+), 2,", sql)[1])
    data = old.read_bytes()
    magic, count, fields, size, text = struct.unpack_from("<4s4I", data)
    assert (magic, fields, size) == (b"WDBC", 8, 32), "not an Item.dbc"
    rows = data[20:20 + count * size]
    entries = [4300000 + f * 10 + i for f in factions for i in range(5)]
    # The client will not start with a higher ID (wowdecomp Engine/Source/Retail/ClientTables.cpp).
    assert max(entries) <= 5000000
    assert not {r[0] for r in struct.iter_unpack("<8I", rows)} & set(entries), "already added"
    rows += b"".join(struct.pack("<3Ii4I", e, 15, 0, -1, 0, display, 0, 0) for e in entries)
    new.write_bytes(struct.pack("<4s4I", magic, count + len(entries), fields, size, text) + rows + data[20 + count * size:])
    print(f"{count} items, {len(entries)} tokens added")


if __name__ == "__main__":
    main(Path(sys.argv[1]), Path(sys.argv[2]))
