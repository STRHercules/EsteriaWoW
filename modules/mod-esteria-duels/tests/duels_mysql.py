"""Run from the EsteriaWoW root. Runs every query of DuelRules.h in an isolated MySQL 8.4 container."""

import re
import subprocess
import time
import uuid
from pathlib import Path

MODULE = Path("modules/mod-esteria-duels")
SQL = dict(re.findall(r'constexpr char (\w+)\[\] = R"sql\((.*?)\)sql"', (MODULE / "src/DuelRules.h").read_text(), re.S))
container = "duels-test-" + uuid.uuid4().hex[:8]


def run(sql):
    r = subprocess.run(["docker", "exec", "-i", container, "mysql", "-uroot", "-NB", "duels"],
                       check=False, input=sql, text=True, capture_output=True)
    if r.returncode:
        raise RuntimeError(r.stderr)
    return [line.split("\t") for line in r.stdout.strip().splitlines()]


def query(name, *args):
    return run(SQL[name].format(*args) + ";")


ACCOUNT = {1: 10, 2: 20, 3: 30, 4: 30, 5: 50}  # characters 3 and 4 share an account
next_id = 1


def duel(kind, winner, loser, stake=0, day=1, season=20264, ranked=1, state=1, challenger=None):
    global next_id
    first = challenger or winner
    second = loser if first == winner else winner
    query("OPEN", next_id, kind, first, ACCOUNT[first], second, ACCOUNT[second], stake)
    query("CLOSE", state, winner if state == 1 else 0, 0, ranked, season, 100, 10, 200, 20, next_id)
    run(f"UPDATE esteria_duel SET ended='2026-11-{day:02} 12:00:00' WHERE id={next_id};")
    next_id += 1


def test():
    # Applying the file twice has to be harmless.
    schema = (MODULE / "data/sql/db-characters/esteria_duels.sql").read_text()
    run(schema + schema)
    run("CREATE TABLE characters(guid INT UNSIGNED PRIMARY KEY, name VARCHAR(12), deleteDate INT UNSIGNED NULL);"
        "INSERT INTO characters VALUES(1,'Ann',NULL),(2,'Bob',NULL),(3,'Cat',NULL),(4,'Catalt',NULL),(5,'Dee',NULL);")
    assert query("LEADER", 20264, 0) == []

    # One win per opposing account and day, whichever of its characters fought and whoever challenged.
    duel(2, 1, 3)
    duel(2, 1, 3, challenger=3)
    duel(2, 1, 4)
    assert query("LEADER", 20264, 0) == [["1", "1"]]
    duel(2, 1, 3, day=2)
    assert query("LEADER", 20264, 0) == [["1", "2"]]

    # Unranked, void, gold and old wins do not count.
    duel(2, 5, 1, ranked=0)
    duel(2, 5, 1, state=2)
    duel(1, 5, 1, stake=500)
    for day in (1, 2, 3):
        duel(2, 5, 1, day=day, season=20263)
    assert query("LEADER", 20264, 1) == [["1", "2"]]

    # A tie stays with the holder; without a holder the first to get there leads.
    duel(2, 2, 3, day=3)
    duel(2, 2, 1, day=3)
    assert query("LEADER", 20264, 1) == [["1", "2"]]
    assert query("LEADER", 20264, 2) == [["2", "2"]]
    assert query("LEADER", 20264, 0) == [["1", "2"]]
    assert query("BLOOD_BOARD", 20264, 20264, 2) == [["Bob", "2"], ["Ann", "2"]]
    assert query("BLOOD_BOARD", 0, 20264, 1)[0] == ["Dee", "3"], "lifetime spans seasons"
    assert query("LEADER", 20271, 1) == [], "a new season starts without a leader"
    run("UPDATE characters SET deleteDate=1 WHERE guid=1;")
    assert query("LEADER", 20264, 1) == [["2", "2"]], "a deleted character does not lead"
    run("UPDATE characters SET deleteDate=NULL WHERE guid=1;")

    duel(1, 5, 2, stake=1_000_000_000)
    duel(1, 5, 2, stake=1_000_000_000)
    duel(1, 5, 2, stake=1_000_000_000)
    duel(1, 5, 2, stake=1_000_000_000)
    duel(1, 5, 2, stake=1_000_000_000)
    assert query("GOLD_BOARD") == [["Dee", "5000000500"]], "the total passes 32 bits"
    assert query("RECORD", 1) == [["1", "0", "1", "0", "500"], ["2", "4", "5", "0", "0"]]

    # The history shows each side its own numbers, and a void duel as neither won nor lost.
    history = query("HISTORY", 3)
    assert history[0][:4] == ["2", "0", "0", "Bob"] and history[0][5:] == ["200", "20"]
    assert any(row[1] == "2" for row in query("HISTORY", 5))

    # A closed duel cannot be closed again.
    query("CLOSE", 1, 2, 0, 1, 20264, 0, 0, 0, 0, 1)
    assert run("SELECT winner_guid FROM esteria_duel WHERE id=1;") == [["1"]]

    query("OPEN", next_id, 1, 1, 10, 2, 20, 500)
    assert run("SELECT id, stake FROM esteria_duel WHERE state=0;") == [[str(next_id), "500"]], "refunded at startup"


subprocess.run(["docker", "run", "-d", "--rm", "--name", container, "--network", "none", "--tmpfs", "/var/lib/mysql",
                "-e", "MYSQL_ALLOW_EMPTY_PASSWORD=yes", "-e", "MYSQL_DATABASE=duels", "mysql:8.4"],
               check=True, stdout=subprocess.DEVNULL)
try:
    for _ in range(90):
        try:
            # The entrypoint's temporary server has no TCP port, so this waits for the real one.
            subprocess.run(["docker", "exec", container, "mysql", "-h127.0.0.1", "-uroot", "duels", "-e", "SELECT 1"],
                           check=True, capture_output=True)
            break
        except subprocess.CalledProcessError:
            time.sleep(1)
    test()
    print("duel queries passed")
finally:
    subprocess.run(["docker", "rm", "-f", container], check=False, capture_output=True)
