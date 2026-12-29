"""Run from the EsteriaWoW root. Uses an isolated MySQL 8.4 container with a temporary data directory."""

import re
import subprocess
import time
from pathlib import Path

db = Path("src/server/database/Database/Implementation/CharacterDatabase.cpp").read_text()


def statement(name, *args):
    block = db.split("PrepareStatement(CHAR_" + name + ",", 1)[1].split("CONNECTION_", 1)[0]
    sql = "".join(re.findall(r'"([^"]*)"', block))
    assert sql.count("?") == len(args)
    return sql.replace("?", "{}").format(*args) + ";\n"


def run(sql):
    r = subprocess.run(
        ["docker", "exec", "-i", container, "mysql", "-uroot", "-NB", "justice"],
        check=False,
        input=sql,
        text=True,
        capture_output=True,
    )
    if r.returncode:
        raise RuntimeError(r.stderr)
    return r.stdout.strip().splitlines()


def test_cases():
    for suffix in ["city_offenses", "city_cases"]:
        run(next(Path("data/sql/updates/pending_db_characters").glob("*_" + suffix + ".sql")).read_text())
    run("""
    CREATE TABLE characters(guid int PRIMARY KEY,money int unsigned,deleteDate bigint DEFAULT NULL);
    INSERT INTO characters(guid,money) VALUES(1,1000000),(2,2000),(3,800000);
    CREATE TABLE character_world_pvp_bounty(target_guid int,sponsor_guid int,amount bigint,state int,expires_at datetime);
    INSERT INTO character_world_pvp_bounty VALUES(1,0,250000,1,UTC_TIMESTAMP()+INTERVAL 1 DAY),
    (1,42,10000000,1,UTC_TIMESTAMP()+INTERVAL 1 DAY);
    INSERT INTO character_city_offense(offender_guid,victim_guid,source,receipt,points,occurred_at,expires_at)
    VALUES(1,2,1,1,10,UTC_TIMESTAMP(),UTC_TIMESTAMP()+INTERVAL 1 DAY),
    (1,3,2,2,3,UTC_TIMESTAMP(),UTC_TIMESTAMP()+INTERVAL 1 DAY);
    """)
    assert run(statement("SEL_CITY_CHARGES", 1, 1)) == ["1\t3\t2\t250000"]

    # Exercise the actual GM command SQL against an isolated ledger.
    commands = Path("modules/mod-esteria-world-pvp/src/WorldPvpEscrowCommands.cpp").read_text()
    body = commands.split("static bool Wanted(", 1)[1].split("static bool ShowWanted(", 1)[0]
    clear, insert = [
        "".join(re.findall(r'"([^"]*)"', block.split(");", 1)[0])) + ";"
        for block in body.split("trans->Append(")[1:]
    ]
    assert run("SELECT COUNT(*) FROM character_city_offense WHERE offender_guid=1") == ["2"]
    run(insert.format(31, 3, 10) + insert.format(31, 3, 20) + insert.format(31, 4, 10) * 3)

    def charges():
        murders, points, _, reward = run(statement("SEL_CITY_CHARGES", 31, 31))[0].split("\t")
        return int(murders), int(points), int(reward)

    assert charges() == (3, 30, 0)
    assert len(run(statement("SEL_CITY_OFFENSES", 31))) == 5
    run("START TRANSACTION;" + clear.format(31) + insert.format(31, 3, 9) + "COMMIT;")
    assert charges() == (0, 9, 0)
    run(clear.format(31))
    assert charges() == (0, 0, 0)
    assert not run(statement("SEL_CITY_OFFENSES", 31))
    assert run(statement("SEL_CITY_CHARGES", 1, 1)) == ["1\t3\t2\t250000"]
    run(insert.format(31, 4, 10) + "UPDATE character_city_offense SET expires_at=UTC_TIMESTAMP() WHERE offender_guid=31;")
    assert charges() == (0, 0, 0)
    print("Passed: GM points, simulated murders, replacement, clear, expiry and target isolation")

    run(insert.format(32, 5, 9) + insert.format(32, 6, 12))
    assert run(statement("SEL_CITY_CHARGES", 32, 32))[0].split("\t")[:2] == ["0", "21"]
    run(clear.format(32))
    assert not run(statement("SEL_CITY_OFFENSES", 32))

    def admit(guid):
        run(
            "START TRANSACTION;"
            + statement("FREE_CITY_BEDS")
            + statement("INS_CITY_CASE", guid, 960, 960, 550000, 3, 0, 250000, 2)
            + "COMMIT;"
        )

    def case(guid):
        return run(statement("SEL_CITY_CASE", guid))[0].split("\t")

    assert case(1)[0] == "NULL"
    for i in range(1, 22):
        admit(i)
    assert case(20)[1] == "20" and case(21)[1] == "21"
    assert int(case(1)[3]) - int(case(1)[2]) == 960

    def pay(guid, caseid, money):
        run(statement("PAY_CITY_CASE", guid, caseid, money))

    pay(2, 2, 2000)
    assert case(2)[6] == "0"
    pay(1, 2, 1000000)
    pay(1, 1, 999999)
    assert case(1)[6] == "0"
    run("START TRANSACTION;" + statement("PAY_CITY_CASE", 1, 1, 1000000) + "ROLLBACK;")
    assert run(statement("SEL_CITY_PAYMENT", 1, 1)) == ["0\t1000000"]
    pay(1, 1, 1000000)
    pay(1, 1, 450000)
    assert run(statement("SEL_CITY_PAYMENT", 1, 1)) == ["2\t450000"]
    run(
        statement("SETTLE_CITY_OFFENSES", 1, 1)
        + statement("RETIRE_CITY_REWARD", 1)
        + statement("RELEASE_CITY_CASE", 1, 1, 1)
    )
    assert case(1)[6] == "3"
    assert run(statement("SEL_CITY_CHARGES", 1, 1)) == ["0\t0\t0\t0"]
    assert run("SELECT sponsor_guid,state FROM character_world_pvp_bounty ORDER BY sponsor_guid;") == [
        "0\t5",
        "42\t1",
    ]
    run(statement("CLOSE_CITY_CASE", 1, 1))
    assert case(1)[0] == "NULL"
    admit(22)
    assert case(22)[1] == "1"
    run("UPDATE character_city_case SET decision_until=UNIX_TIMESTAMP()-90 WHERE id=3;")
    pay(3, 3, 800000)
    assert case(3)[6] == "0"
    run(statement("SERVE_CITY_CASE", 3, 3))
    c = case(3)
    assert c[6] == "1" and int(c[3]) == int(c[2]) + 960
    run("UPDATE character_city_case SET release_at=UNIX_TIMESTAMP()-1 WHERE id=3;")
    admit(23)
    assert case(23)[1] == "3" and case(3)[1] == "NULL"
    run(statement("SERVE_CITY_CASE", 2, 2))
    assert case(2)[6] == "1"
    first_release = case(2)[3]
    run(statement("SERVE_CITY_CASE", 2, 2))
    assert case(2)[3] == first_release
    assert run(statement("SEL_CITY_PAYMENT", 2, 2)) == ["1\t2000"]
    # Exercise the full union. Individual aggregates can return correct values even when the
    # combined MySQL result is unordered or loses the aggregate values.
    ui = Path("modules/mod-esteria-world-pvp/src/WorldPvpCrimeUi.cpp").read_text()
    leaders = ui.split("void SendLeaders(", 1)[1].split('Query(player, "T",', 1)[1].split(",\n        format);", 1)[0]
    query = "".join(re.findall(r'"([^"]*)"', leaders))
    run("""
    ALTER TABLE characters ADD name varchar(32), ADD account int DEFAULT 42;
    UPDATE characters SET name=CONCAT('Player',guid);
    ALTER TABLE character_world_pvp_bounty ADD sponsor_account int DEFAULT 42;
    CREATE TABLE character_world_pvp_murder_log(killer_guid int);
    CREATE TABLE character_world_pvp_pickpocket(thief_guid int,settled int,amount int);
    UPDATE character_city_case SET release_at=UNIX_TIMESTAMP()+840 WHERE guid=2;
    UPDATE character_city_case SET release_at=UNIX_TIMESTAMP()-1 WHERE guid=1;
    """)
    admit(1)
    result = run("SET timestamp=UNIX_TIMESTAMP();" + query)
    assert result[:4] == ["4\tPlayer1\t2", "4\tPlayer2\t1", "4\tPlayer3\t1", "5\tPlayer3\t960"], result
    assert result[5:] == ["6\tPlayer1\t550000"], result
    assert result[4].startswith("5\tPlayer2\t") and 120 <= int(result[4].split("\t")[2]) < 150
    # A breakout ends the case and frees the bed, but leaves the old charges and adds its own.
    run(insert.format(40, 3, 12) + insert.format(40, 4, 10))
    admit(40)
    escaped = case(40)[0]
    run(statement("SERVE_CITY_CASE", 40, escaped))
    run("START TRANSACTION;" + statement("INS_CITY_CHARGE", 40, 7, 30) + statement("RELEASE_CITY_CASE", 0, 40, escaped) +
        "COMMIT;")
    assert case(40)[1] == "NULL" and case(40)[6] == "3"
    run(statement("CLOSE_CITY_CASE", 40, escaped))
    assert case(40)[0] == "NULL"
    assert run(statement("SEL_CITY_CHARGES", 40, 40))[0].split("\t")[:2] == ["1", "42"]
    admit(40)
    assert case(40)[0] not in ("NULL", escaped), "can be arrested again"
    print("Passed: prison escape keeps every charge and frees the bed")
    print("Passed: arrest totals, paid and pending exclusion, offline cap and partial service")
    print(
        "Passed: admission, overflow, payment validation, replay, settlement, contracts, offline deadlines, reuse"
    )


if __name__ == "__main__":
    container = subprocess.check_output(
        [
            "docker",
            "run",
            "--rm",
            "-d",
            "--network",
            "none",
            "--tmpfs",
            "/var/lib/mysql",
            "-e",
            "MYSQL_ALLOW_EMPTY_PASSWORD=yes",
            "-e",
            "MYSQL_DATABASE=justice",
            "mysql:8.4",
        ],
        text=True,
    ).strip()
    try:
        for _ in range(90):
            try:
                run("SELECT 1")
                if run("SELECT @@skip_networking") == ["0"]:
                    break
            except RuntimeError:
                pass
            time.sleep(1)
        else:
            raise TimeoutError("MySQL did not become ready")
        test_cases()
    finally:
        subprocess.run(["docker", "stop", "--timeout", "5", container], check=True)
