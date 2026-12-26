"""Source adapter for full mysqldump files: the listed tables -> <work>/dumps/<source>.sqlite, donor columns unchanged.

  python adapter_dump.py [source ...]

Streams the archive through 7z; nothing is unpacked to disk and no donor statement is ever executed. A row that does not
parse to exactly the table's columns stops the run.
"""
import re
import sqlite3
import subprocess
import sys

from adapter_whe import ESCAPES
from snapshot import HERE, WORK

CACHE = HERE / "cache"
TABLES = set("""creature creature_addon creature_template creature_template_addon creature_template_model
creature_template_difficulty creature_template_movement creature_equip_template creature_model_info creature_text
creature_queststarter creature_questender creature_loot_template creature_onkill_reputation creature_formations
gameobject gameobject_addon gameobject_template gameobject_template_addon gameobject_queststarter gameobject_questender
gameobject_loot_template reference_loot_template skinning_loot_template pickpocketing_loot_template item_loot_template
quest_template quest_template_addon quest_objectives quest_offer_reward quest_request_items quest_details quest_poi
quest_poi_points gossip_menu gossip_menu_option creature_template_gossip npc_text npc_vendor broadcast_text page_text
smart_scripts conditions waypoint_data waypoint_scripts waypoints waypoint_path waypoint_path_node locales_quest
areatrigger_involvedrelation areatrigger_scripts areatrigger_tavern areatrigger_teleport npc_spellclick_spells
trainer trainer_spell creature_trainer spawn_group item_template spell_area graveyard_zone world_safe_locs
game_graveyard_zone scene_template creature_template_scaling phase_area terrain_swap_defaults
item item_sparse creature_display_info gameobject_display_info""".split())
SOURCES = {  # archive (or folder of plain dumps), name filter inside the archive
    "tdb_1210": ("tdb_1210", "*.sql"), "tdb_1127": ("tdb_1127", "*.sql"), "forever": ("forever", "*.sql"),
    "skyfire": ("skyfire", "*.sql"), "ashamane": ("ashamane", "*.sql"), "dynasty": ("dynasty", None),
    "legion": ("legion", None), "bfa": (str(WORK / "donors" / "zrbfacore"), None)}
VALUE = re.compile(r"\s*(?:_binary\s*)?(?:'((?:[^'\\]|\\.|'')*)'|([^',()\s]+))\s*([,)])", re.S)
COLUMN = re.compile(r"\s*`(\w+)`\s")


def lines(source: str):
    folder, inside = SOURCES[source]
    for path in sorted(p for p in (CACHE / folder).rglob("*") if p.is_file()):
        if path.suffix.lower() == ".sql":
            with path.open(encoding="utf-8", errors="replace") as handle:
                yield from handle
        elif path.suffix.lower() in (".7z", ".zip", ".rar"):
            run = subprocess.Popen(["7z", "e", "-so", "-r", str(path), inside], stdout=subprocess.PIPE,
                                   stderr=subprocess.DEVNULL)
            for line in run.stdout:
                yield line.decode("utf-8", "replace")
            if run.wait():
                raise SystemExit(f"7z failed on {path.name}")


def value(text, bare):
    if bare is None:
        return re.sub(r"\\(.)", lambda m: ESCAPES.get(m[1], m[1]), text.replace("''", "'"), flags=re.S)
    if bare.upper() == "NULL":
        return None
    if bare[:2].lower() == "0x":
        return int(bare, 16)
    try:
        number = int(bare)
    except ValueError:
        return float(bare)
    return number if number < 1 << 63 else bare  # SQLite has no unsigned 64-bit; such flag masks stay text


def rows(text: str, at: int, width: int):
    """The value tuples of one INSERT from position `at`; raises on anything that is not a tuple of `width` values."""
    while True:
        start = text.find("(", at)
        if start < 0:
            return
        if text[at:start].strip(" ,\r\n\t"):
            raise ValueError("unexpected text between rows: " + text[at:start][:80])
        at, row = start + 1, []
        while True:
            m = VALUE.match(text, at)
            if not m:
                raise ValueError("unparsed value: " + text[at:at + 80])
            row.append(value(m[1], m[2]))
            at = m.end()
            if m[3] == ")":
                break
        if len(row) != width:
            raise ValueError(f"{len(row)} values for {width} columns")
        yield row


def load(source: str) -> None:
    target = WORK / "dumps" / f"{source}.sqlite"
    target.parent.mkdir(parents=True, exist_ok=True)
    target.unlink(missing_ok=True)
    db = sqlite3.connect(target)
    db.execute("PRAGMA synchronous=OFF")
    columns: dict[str, list[str]] = {}
    creating, inserting, count = None, None, {}
    for line in lines(source):
        if inserting:
            buffer.append(line)
        elif creating:
            if m := COLUMN.match(line):
                columns[creating].append(m[1])
            elif line.startswith(")"):
                db.execute(f"DROP TABLE IF EXISTS `{creating}`")  # a later file of the same donor replaces a table
                db.execute(f"CREATE TABLE `{creating}` ({','.join(f'`{c}`' for c in columns[creating])})")
                creating = None
            continue
        elif m := re.match(r"CREATE TABLE (?:IF NOT EXISTS )?`(\w+)`", line):
            if m[1] in TABLES:
                creating, columns[m[1]] = m[1], []
            continue
        elif m := re.match(r"(?:INSERT|REPLACE)(?:\s+IGNORE)?\s+INTO\s+`(\w+)`\s*(\([^)]*\))?\s*VALUES", line, re.I):
            if m[1] not in columns:
                continue
            inserting, buffer, begin = m[1], [line], m.end()
            listed = re.findall(r"`(\w+)`", m[2]) if m[2] else columns[m[1]]
        else:
            continue
        if line.rstrip().endswith(";"):
            if len(listed) != len(columns[inserting]) and set(listed) - set(columns[inserting]):
                raise ValueError(f"{inserting}: unknown columns {set(listed) - set(columns[inserting])}")
            cursor = db.executemany(f"INSERT INTO `{inserting}` ({','.join(f'`{c}`' for c in listed)}) VALUES "
                                    f"({','.join('?' * len(listed))})", rows("".join(buffer).rstrip()[:-1], begin, len(listed)))
            count[inserting] = count.get(inserting, 0) + cursor.rowcount
            inserting = None
    if inserting or creating:
        raise ValueError("the dump ends inside a statement")
    for table, names in columns.items():
        db.execute(f"CREATE INDEX `i_{table}` ON `{table}` (`{names[0]}`)")
    db.commit()
    print(source, dict(sorted(count.items())), flush=True)


if __name__ == "__main__":
    for name in sys.argv[1:] or SOURCES:
        load(name)
