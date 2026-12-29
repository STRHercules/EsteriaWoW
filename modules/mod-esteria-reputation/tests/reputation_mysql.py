"""Run from the EsteriaWoW root. Uses an isolated MySQL 8.4 container with a temporary data directory."""

import re
import subprocess
import time
from pathlib import Path

DB = Path("src/server/database/Database/Implementation/CharacterDatabase.cpp").read_text(encoding="utf-8")
MERGE = next(Path("data/sql/updates").rglob("*_account_reputation.sql")).read_text(encoding="utf-8")
TOKENS = Path("modules/mod-esteria-reputation/data/sql/db-world/esteria_reputation.sql").read_text(encoding="utf-8")


def statement(name, *args):
    block = DB.split("PrepareStatement(CHAR_" + name + ",", 1)[1].split("CONNECTION_", 1)[0]
    sql = "".join(re.findall(r'"([^"]*)"', block))
    assert sql.count("?") == len(args)
    return sql.replace("?", "{}").format(*args) + ";\n"


def run(sql):
    r = subprocess.run(["docker", "exec", "-i", container, "mysql", "-uroot", "-NB", "rep"], input=sql,
                       text=True, encoding="utf-8", capture_output=True)
    if r.returncode:
        raise RuntimeError(r.stderr)
    return r.stdout.strip().splitlines()


def test_accounts():
    run("""CREATE TABLE characters(guid INT PRIMARY KEY, account INT);
    INSERT INTO characters VALUES (1, 7), (2, 7), (3, 8), (4, 0);
    CREATE TABLE character_reputation(guid INT, faction INT, standing INT, flags INT);
    INSERT INTO character_reputation VALUES (1, 529, 900, 1), (2, 529, 4200, 1), (3, 529, -300, 1), (4, 529, 9999, 1),
    (1, 70, -500, 1), (2, 70, -900, 1);""")
    balances = "SELECT account, faction, standing FROM account_reputation ORDER BY 1, 2"
    run(MERGE)
    assert run(balances) == ["7\t70\t-500", "7\t529\t4200", "8\t529\t-300"], "highest per account and faction"

    # Two characters of one account save their own changes, in any order, and a new faction starts from nothing.
    run(statement("UPD_ACCOUNT_REPUTATION", 7, 529, 250) + statement("UPD_ACCOUNT_REPUTATION", 7, 529, -1000) +
        statement("UPD_ACCOUNT_REPUTATION", 8, 1106, 75))
    # A save that fails takes the item and the balance back together.
    run("START TRANSACTION;" + statement("UPD_ACCOUNT_REPUTATION", 7, 529, -1000) + "ROLLBACK;")
    after = ["7\t70\t-500", "7\t529\t3450", "8\t529\t-300", "8\t1106\t75"]
    assert run(balances) == after, run(balances)
    run(MERGE)
    assert run(balances) == after, "running the merge again must not give reputation back"
    run(statement("DEL_ACCOUNT_REPUTATION", 7))
    assert run(balances) == after[2:]


def test_tokens():
    run(Path("data/sql/base/db_world/item_template.sql").read_text(encoding="utf-8").split("LOCK TABLES")[0])
    run(Path("data/sql/base/db_world/item_dbc.sql").read_text(encoding="utf-8").split("LOCK TABLES")[0])
    run(TOKENS)
    run(TOKENS)
    assert run("SELECT COUNT(*) FROM item_dbc WHERE ClassID = 15 AND DisplayInfoID > 0") == ["360"]
    assert run("""SELECT COUNT(*), COUNT(DISTINCT name), SUM(stackable = 1 AND bonding = 0 AND BuyPrice = 0
        AND SellPrice = 0 AND ScriptName = 'item_esteria_reputation_token') FROM item_template""") == ["360\t360\t360"]
    # The amounts here and in the script have to agree.
    code = Path("modules/mod-esteria-reputation/src/EsteriaReputation.cpp").read_text(encoding="utf-8")
    amounts = [int(x) for x in re.search(r"AMOUNTS = \{([^}]*)\}", code)[1].split(",")]
    names = run("SELECT name FROM item_template WHERE entry BETWEEN 4305290 AND 4305299 ORDER BY entry")
    assert names == [f"Argent Dawn Reputation Token ({a:,})" for a in amounts], names


container = subprocess.check_output(
    ["docker", "run", "--rm", "-d", "--network", "none", "--tmpfs", "/var/lib/mysql",
     "-e", "MYSQL_ALLOW_EMPTY_PASSWORD=yes", "-e", "MYSQL_DATABASE=rep", "mysql:8.4"], text=True).strip()
try:
    for _ in range(90):
        try:
            if run("SELECT @@skip_networking") == ["0"]:
                break
        except RuntimeError:
            pass
        time.sleep(1)
    else:
        raise TimeoutError("MySQL did not become ready")
    test_accounts()
    test_tokens()
    print("reputation SQL: all checks passed")
finally:
    subprocess.run(["docker", "stop", "--timeout", "5", container], check=True, stdout=subprocess.DEVNULL)
