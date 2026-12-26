"""Reads MySQL 8/9 InnoDB table files (.ibd) without a server into one SQLite file, columns and rows as they are.

  python ibd.py <folder of .ibd files> <out.sqlite>

The file's newest schema copy (SDI) names the columns; rows come from the leaf pages of the clustered index, including rows
written before or after a column was added or dropped in place. Numbers and text only: other types are kept as hex.
"""
import json
import re
import sqlite3
import struct
import sys
import zlib
from pathlib import Path

PAGE, NONE, SDI, INDEX = 16384, 0xFFFFFFFF, 17853, 17855
SIZE = {"tinyint": 1, "smallint": 2, "mediumint": 3, "int": 4, "bigint": 8, "float": 4, "double": 8, "timestamp": 4, "datetime": 5}


def u(data: bytes, at: int, size: int) -> int:
    return int.from_bytes(data[at:at + size], "big")


def private(text: str) -> dict[str, str]:
    return dict(p.split("=", 1) for p in (text or "").split(";") if "=" in p)


def schema(data: bytes) -> dict:
    found = []
    for page in range(0, len(data), PAGE):
        if u(data, page + 24, 2) == SDI and u(data, page + 64, 2) == 0:
            for m in re.finditer(rb"\x78[\x01\x5e\x9c\xda]", data[page:page + PAGE]):
                try:
                    text = json.loads(zlib.decompressobj().decompress(data[page + m.start():page + PAGE]))
                except (zlib.error, ValueError):
                    continue
                if text.get("dd_object_type") == "Table":
                    found.append(text["dd_object"])
    return max(found, key=lambda t: t["last_altered"])


class Column:
    def __init__(self, c: dict, place: int):
        extra = private(c["se_private_data"])
        kind = c["column_type_utf8"] or {"DB_TRX_ID": "sys6", "DB_ROLL_PTR": "sys7", "DB_ROW_ID": "sys6", "FTS_DOC_ID": "sys8"}.get(c["name"], "")
        self.name, self.kind, self.unsigned = c["name"], re.match(r"\w*", kind)[0], c["is_unsigned"]
        self.shown, self.null = c["hidden"] == 1, c["is_nullable"]
        self.place = int(extra.get("physical_pos", place))
        self.added, self.dropped = int(extra.get("version_added", 0)), int(extra.get("version_dropped", 1 << 30))
        self.variable = self.kind in ("varchar", "char") or self.kind.endswith(("text", "blob"))
        self.long = c["char_length"] > 255 or self.kind.endswith(("text", "blob"))
        self.size = SIZE.get(self.kind) or (int(self.kind[3:]) if self.kind.startswith("sys") else 1 if self.kind == "enum" else 0)
        self.default = None if "default" not in extra else self.value(bytes.fromhex(extra["default"]))
        assert self.variable or self.size or self.dropped < 1 << 30, (self.name, kind)

    def value(self, raw: bytes):
        if self.variable:
            return raw.decode("utf-8", "replace")
        if self.kind in ("float", "double"):
            return struct.unpack("<f" if self.kind == "float" else "<d", raw)[0]
        if self.kind.endswith("int"):
            v = int.from_bytes(raw, "big")
            v = v if self.unsigned else v - (1 << 8 * self.size - 1)
            return v if v < 1 << 63 else v - (1 << 64)  # SQLite's numbers are signed: same bits
        return raw.hex()


def table(data: bytes) -> tuple[list[str], list[tuple]]:
    t = schema(data)
    main = t["indexes"][0]
    order = [e["column_opx"] for e in main["elements"]]
    columns = [Column(c, order.index(i) if i in order else 1 << 20) for i, c in enumerate(t["columns"])]
    shown, index = [c for c in columns if c.shown], int(private(main["se_private_data"])["id"])
    layouts: dict[int, list[Column]] = {}

    def layout(version: int) -> list[Column]:
        if version not in layouts:
            layouts[version] = sorted((c for c in columns if c.added <= version < c.dropped), key=lambda c: c.place)
        return layouts[version]

    keys = [columns[e["column_opx"]] for e in main["elements"] if not e["hidden"]] or [c for c in columns if c.name == "DB_ROW_ID"]
    page = int(private(main["se_private_data"])["root"])
    while level := u(data, page * PAGE + 64, 2):  # down the left edge: key, then the page below
        b = data[page * PAGE:(page + 1) * PAGE]
        at = 99 + u(b, 97, 2) & PAGE - 1
        head, where = at - 6, at
        for c in keys:
            size = c.size
            if c.variable:
                size, head = b[head], head - 1
                if c.long and size & 0x80:
                    size, head = (size & 0x3F) << 8 | b[head], head - 1
            where += size
        page = u(b, where, 4)
        assert u(data, page * PAGE + 66, 8) == index and u(data, page * PAGE + 64, 2) == level - 1, (t["name"], "tree")
    rows = []
    while page != NONE:
        b = data[page * PAGE:(page + 1) * PAGE]
        at = 99
        while True:
            at = at + u(b, at - 2, 2) & PAGE - 1
            if at == 112:  # the page's last, artificial record
                break
            bits, head = b[at - 5], at - 6
            if bits & 0x20:  # deleted
                continue
            assert not bits & 0x80, "row format of MySQL 8.0.12-28"
            version = 0
            if bits & 0x40:
                version, head = b[head], head - 1
            fields = layout(version)
            nullable = [c for c in fields if c.null]
            empty = {c.name for n, c in enumerate(nullable) if b[head - n // 8] >> n % 8 & 1}
            head, where, got = head - (len(nullable) + 7) // 8, at, {}
            for c in fields:
                if c.name in empty:
                    got[c.name] = None
                    continue
                size = c.size
                if c.variable:
                    size, head = b[head], head - 1
                    if c.long and size & 0x80:
                        assert not size & 0x40, (t["name"], c.name, "is stored outside the row")
                        size, head = (size & 0x3F) << 8 | b[head], head - 1
                got[c.name] = c.value(b[where:where + size]) if c.shown else None
                where += size
            rows.append(tuple(got.get(c.name, c.default) for c in shown))
        page = u(b, 12, 4)
    return [c.name for c in shown], rows


def main(folder: str, out: str) -> None:
    Path(out).unlink(missing_ok=True)
    db = sqlite3.connect(out)
    for path in sorted(Path(folder).glob("*.ibd")):
        if path.name.startswith("fts_"):  # MySQL's own search index
            continue
        try:
            names, rows = table(path.read_bytes())
        except AssertionError as why:
            print("left out", path.stem, why)
            continue
        db.execute(f"CREATE TABLE `{path.stem}` ({','.join(f'`{n}`' for n in names)})")
        db.executemany(f"INSERT INTO `{path.stem}` VALUES ({','.join('?' * len(names))})", rows)
        db.commit()
    print(db.execute("SELECT count(*) FROM sqlite_master WHERE type='table'").fetchone()[0], "tables")


if __name__ == "__main__":
    main(*sys.argv[1:])
