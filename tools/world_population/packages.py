"""Reads QuestPackageItem.db2 (WDC5), the Retail table of the items a quest package pays: `<work>/db2/QuestPackageItem.csv`.

  python -I packages.py <QuestPackageItem.db2> <out.csv>
"""
import csv
import struct
import sys
from pathlib import Path


def read(data: bytes) -> list[tuple[int, ...]]:
    """(ID, field 0, field 1, ...) of every record. Enough for a table of numbers in one unencrypted section."""
    assert data[:4] == b"WDC5", data[:4]
    count, _fields, size, _text, _t, _layout, _low, _high, _locale, _flags, _id, total, _packed, _lookup, info, common, pallet, sections = \
        struct.unpack_from("<9I2H7I", data, 136)
    assert sections == 1 and not common, (sections, common)
    at = 136 + struct.calcsize("<9I2H7I")
    _key, start, records, text, _end, ids, _relations, _offsets, copies = struct.unpack_from("<Q8I", data, at)
    assert records == count and ids == 4 * count, (records, count, ids)
    at += 40 + 4 * total
    storage = [struct.unpack_from("<2H5I", data, at + 24 * i) for i in range(total)]
    values, columns = at + info, []
    for bit, bits, extra, kind, *_ in storage:
        assert kind in (0, 1, 3, 5), kind  # plain, bit-packed, looked up in a pallet, signed bit-packed
        columns.append((bit, bits, kind, struct.unpack_from(f"<{extra // 4}I", data, values) if kind == 3 else ()))
        values += extra
    assert values == at + info + pallet
    numbers = struct.unpack_from(f"<{count}I", data, start + count * size + text)
    out = {}
    for n, ident in enumerate(numbers):
        record = int.from_bytes(data[start + n * size:start + (n + 1) * size], "little")
        row = []
        for bit, bits, kind, looked in columns:
            v = record >> bit & (1 << bits) - 1
            row.append(looked[v] if kind == 3 else v - (1 << bits) if kind == 5 and v >> bits - 1 else v)
        out[ident] = tuple(row)
    for i in range(copies):
        new, old = struct.unpack_from("<2I", data, start + count * size + text + ids + 8 * i)
        out[new] = out[old]
    return [(i, *r) for i, r in sorted(out.items())]


if __name__ == "__main__":
    rows = read(Path(sys.argv[1]).read_bytes())
    with open(sys.argv[2], "w", encoding="utf-8", newline="") as handle:
        csv.writer(handle).writerows([("ID", *(f"f{i}" for i in range(len(rows[0]) - 1))), *rows])
    print(len(rows), "rows; ranges", [(min(c), max(c), len(set(c))) for c in zip(*rows)], rows[:3], rows[-2:])
