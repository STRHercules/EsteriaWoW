"""Rows of esteria.sqlite whose key already exists in the disposable realm's untouched world: there must be none.

  python collide.py      # after `disposable.py up`, before loading anything
"""
import sqlite3
import subprocess
import sys

from disposable import DB
from export import literal
from snapshot import WORK
from transform import SCHEMA


def existing(db: sqlite3.Connection, table: str) -> list[str]:
    key = SCHEMA[table]["key"]
    order = ",".join(f"`{c}`" for c in key)
    rows = db.execute(f"SELECT {order} FROM `{table}`").fetchall()
    sql = f"CREATE TEMPORARY TABLE k AS SELECT {order} FROM `{table}` LIMIT 0;\n" + "".join(
        f"INSERT INTO k VALUES {','.join('(' + ','.join(map(literal, r)) + ')' for r in rows[at:at + 2000])};\n" for at in range(0, len(rows), 2000)) + \
        f"SELECT CONCAT_WS(' ',{order}) FROM `{table}` JOIN k USING ({order});"
    run = subprocess.run(["docker", "exec", "-i", DB, "mysql", "-uroot", "-ptest", "-N", "test_world"], input=sql.encode(), capture_output=True)
    if run.returncode:
        raise SystemExit(f"{table}: {run.stderr.decode()[-500:]}")
    return run.stdout.decode().split("\n")[:-1]


if __name__ == "__main__":
    db, bad = sqlite3.connect(WORK / "esteria.sqlite"), 0
    for (name,) in db.execute("SELECT name FROM sqlite_master WHERE type='table' AND name NOT IN ('issue','quest_state','quest_stage') ORDER BY name").fetchall():
        if hit := existing(db, name):
            bad += len(hit)
            print(f"{name}: {len(hit)} keys exist already, e.g. {hit[:6]}")
    print("collisions:", bad)
    sys.exit(bad > 0)
