"""Source adapter for WHE's continent modpaks: each pack's SQL -> one SQLite staging file, <work>/packs/<region>.sqlite.

  python adapter_whe.py [region ...]

The donor text is untrusted. It never reaches MySQL: only INSERT, UPDATE and DELETE statements naming a known table run,
one at a time, inside a private SQLite file whose authorizer refuses everything else. World tables have Esteria's live
columns and keys (schema.json), so a renamed column or a duplicate key fails here and lands in the `refused` table.
"""
import json
import re
import sqlite3
import sys
from collections import Counter
from pathlib import Path

from snapshot import HERE, WORK

PACKS = {r["name"]: r for r in json.loads((HERE / "regions.json").read_text(encoding="utf-8"))["regions"]}
MODPAKS = HERE / "cache" / "whe" / "modpaks"
SCHEMA = json.loads((HERE / "schema.json").read_text(encoding="utf-8"))
# Client tables the importer reads (looks, taxi, areas, triggers). The rest of a pack's dbc folder is WHE's own client.
DBC = {"creaturedisplayinfo", "creaturedisplayinfoextra", "creaturemodeldata", "gameobjectdisplayinfo", "item",
       "itemdisplayinfo", "areatrigger", "taxinodes", "taxipath", "taxipathnode", "factiontemplate", "vehicle",
       "vehicleseat", "npcsounds", "soundentries"}
# Never imported: WHE's player starts, teleports and classes belong to its own realm.
FOREIGN = {"playercreateinfo", "game_tele", "phase_definitions", "player_race_template"}
TOKEN = re.compile(r"'(?:[^'\\]|\\.|'')*'|\"(?:[^\"\\]|\\.|\"\")*\"|`[^`]*`|--[^\n]*|#[^\n]*|/\*.*?\*/|;", re.S)
ESCAPES = {"n": "\n", "r": "\r", "t": "\t", "0": "\0", "Z": "\x1a", "b": "\b"}
HEAD = re.compile(r"(INSERT(?:\s+IGNORE)?\s+INTO|REPLACE\s+INTO|DELETE\s+FROM|UPDATE)\s+`?(\w+)`?", re.I)


def literal(token: str) -> str:
    """A MySQL string literal as the SQLite one with the same value."""
    quote = token[0]
    body = re.sub(r"\\(.)", lambda m: "\\" + m[1] if m[1] in "%_" else ESCAPES.get(m[1], m[1]),
                  token[1:-1].replace(quote * 2, "\\" + quote), flags=re.S)
    return "'" + body.replace("'", "''") + "'"


def names(plain: str) -> str:
    """MySQL variables as text: a counter becomes NULL (IDs are reassigned anyway), a name such as @Goblin stays one."""
    return re.sub(r"@(\w+)", r"'@\1'", re.sub(r"@(\w+)\s*:=\s*@\1\s*\+\s*1", "NULL", plain))


def values_form(statement: str) -> str:
    """INSERT ... SET a = 1, b = 2, which SQLite lacks, as INSERT ... (a, b) VALUES (1, 2)."""
    m = re.match(r"((?:INSERT|REPLACE)[^(']*?)\s+SET\s+", statement, re.I)
    if not m:
        return statement
    pairs = re.findall(r"`?(\w+)`?\s*=\s*('(?:[^']|'')*'|[^,']+?)\s*(?:,|$)", statement[m.end():])
    return f"{m[1]} ({', '.join(f'`{c}`' for c, _ in pairs)}) VALUES ({', '.join(v for _, v in pairs)})"


def statements(text: str):
    """Statements without comments, in SQLite's dialect."""
    out, at = [], 0
    for m in TOKEN.finditer(text):
        plain, token = text[at:m.start()], m[0]
        out.append(names(plain))
        at = m.end()
        if token == ";":
            if s := "".join(out).strip():
                yield values_form(s)
            out = []
        elif token[0] in "'\"":
            out.append(literal(token))
        elif token[0] == "`":
            out.append(token)
    out.append(names(text[at:]))
    if s := "".join(out).strip():
        yield values_form(s)


def guard(action, arg1, _arg2, _db, _trigger):
    """SQLite authorizer: row reads and writes on the staging tables, nothing else."""
    if action in (sqlite3.SQLITE_INSERT, sqlite3.SQLITE_UPDATE, sqlite3.SQLITE_DELETE):
        return sqlite3.SQLITE_DENY if (arg1 or "").startswith("sqlite_") or arg1 == "refused" else sqlite3.SQLITE_OK
    if action == sqlite3.SQLITE_PRAGMA:
        return sqlite3.SQLITE_OK if arg1 == "table_info" else sqlite3.SQLITE_DENY
    if action == sqlite3.SQLITE_CREATE_VTABLE:
        return sqlite3.SQLITE_OK if arg1 == "pragma_table_info" else sqlite3.SQLITE_DENY
    if action in (sqlite3.SQLITE_READ, sqlite3.SQLITE_SELECT, sqlite3.SQLITE_FUNCTION, sqlite3.SQLITE_TRANSACTION):
        return sqlite3.SQLITE_OK
    return sqlite3.SQLITE_DENY


def create(db: sqlite3.Connection, table: str, columns, key=()) -> None:
    db.set_authorizer(None)
    db.execute(f"CREATE TABLE `{table}` ({','.join(f'`{c}`' for c in columns)}"
               + (f", PRIMARY KEY ({','.join(f'`{c}`' for c in key)})" if key else "") + ")")
    db.set_authorizer(guard)


def load(region: str, pack: str) -> Counter:
    target = WORK / "packs" / (re.sub(r"\W+", "-", region.lower()) + ".sqlite")
    target.parent.mkdir(parents=True, exist_ok=True)
    target.unlink(missing_ok=True)
    db = sqlite3.connect(target, isolation_level=None)
    db.execute("CREATE TABLE refused (file, reason, statement)")
    db.execute("BEGIN")
    tables, count = set(), Counter()

    def refuse(file: Path, reason: str, statement: str) -> None:
        db.set_authorizer(None)
        db.execute("INSERT INTO refused VALUES (?,?,?)", (file.name, reason, statement[:2000]))
        db.set_authorizer(guard)
        count["refused"] += 1

    folder = MODPAKS / pack
    files = sorted((folder / "dbc").rglob("*.sql")) + sorted((folder / "sql" / "db-world" / "base").rglob("*.sql"))
    if not files:
        raise SystemExit(f"{pack}: no files in the cache; run acquire_sources.py --source whe --download")
    for file in files:
        client = "dbc" in file.relative_to(folder).parts[:1]
        for statement in statements(file.read_text(encoding="utf-8")):
            head = HEAD.match(statement)
            table = head[2].lower() if head else ""
            if not head:
                if not statement.upper().startswith("SET '@"):
                    refuse(file, "not a data statement", statement)
                continue
            if table in FOREIGN or (client and table not in DBC):
                count["skipped"] += 1
                continue
            name = "dbc_" + table if client else table
            insert = head[1][0] in "IiRr"
            listed = re.match(r"[^(]*\(([^)]*)\)", statement[head.end():]) if insert else None
            fields = re.findall(r"\w+", listed[1]) if listed else []
            if name not in tables:
                if client:
                    if not insert:
                        continue  # the DELETE that precedes a table's first INSERT
                    create(db, name, fields)
                elif table in SCHEMA:
                    create(db, name, SCHEMA[table]["columns"], SCHEMA[table]["key"])
                else:
                    refuse(file, "no such table on Esteria", statement)
                    continue
                tables.add(name)
            have = {c[1].lower() for c in db.execute(f"SELECT * FROM pragma_table_info('{name}')")} if insert else set()
            for column in (c for c in fields if c.lower() not in have):  # WHE's own column: staged, never exported
                db.set_authorizer(None)
                db.execute(f"ALTER TABLE `{name}` ADD COLUMN `{column}`")
                db.set_authorizer(guard)
                count["extra columns"] += 1
            sql = statement[:head.start(2)] + name + statement[head.end(2):]
            sql = re.sub(r"^INSERT\s+IGNORE", "INSERT OR IGNORE", sql, flags=re.I)
            try:
                count[head[1].split()[0].upper()] += db.execute(sql).rowcount
            except sqlite3.Error as error:
                refuse(file, str(error), statement)
    db.set_authorizer(None)
    db.execute("COMMIT")
    for table in sorted(t for t in tables if not t.startswith("dbc_")):  # MySQL fills omitted columns; SQLite left NULL
        for column, (_kind, default) in SCHEMA[table]["columns"].items():
            if default is not None:
                db.execute(f"UPDATE `{table}` SET `{column}`=? WHERE `{column}` IS NULL",
                           (float(default) if re.fullmatch(r"-?\d+(\.\d+)?", default) else default,))
    db.close()
    return count


def main() -> None:
    for region, row in PACKS.items():
        if row.get("whe") and (len(sys.argv) == 1 or region in sys.argv[1:]):
            print(f"{region}: {dict(load(region, row['whe']))}")


if __name__ == "__main__":
    main()
