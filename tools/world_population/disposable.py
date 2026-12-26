"""A throwaway realm to load the import into. Never connects a test server to the live database.

  python disposable.py up            # MySQL of its own: Live's world copied, characters and accounts empty
  python disposable.py sql FILE ...  # runs SQL files on it, stopping at the first error
  python disposable.py boot [worldserver]  # another build, or
  python disposable.py boot          # Live's worldserver binary and settings against it; prints new log lines
  python disposable.py down          # removes the containers, their network and volume

Live is only read: mysqldump in one consistent snapshot (world: data; the other three: structure alone), and a copy of the
server's binary and settings. The test network has no way out and publishes no port.
"""
import json
import os
import re
import struct
import shutil
import subprocess
import sys
import time
from pathlib import Path

from snapshot import HERE, WORK

NET = os.environ.get("WORLD_TEST_NAME", "world-test")  # another name makes a second realm beside the first
DB, SERVER, VOLUME = f"{NET}-db", f"{NET}-server", f"{NET}-db"
LIVE, LIVE_DB, IMAGE = "housing-stage", "ac-database", "esteria-garrison:stage1"
DATABASES = {"world": "housing_dev_world", "characters": "housing_dev_characters", "auth": "housing_dev_auth",
             "playerbots": "housing_dev_playerbots"}
HOME = WORK / ("realm" if NET == "world-test" else NET)
WAIT = 1500


def run(*args, **kw) -> subprocess.CompletedProcess:
    return subprocess.run(args, check=kw.pop("check", True), **kw)


def mysql(sql: bytes | None = None, handle=None) -> None:
    got = run("docker", "exec", "-i", DB, "mysql", "-uroot", "-ptest", "--default-character-set=utf8mb4", "test_world",
              input=sql, stdin=handle, capture_output=True, check=False)
    if got.returncode:
        raise SystemExit(got.stderr.decode(errors="replace").replace("mysql: [Warning] Using a password on the command line interface can be insecure.\n", "")[:2000])
    if got.stdout:
        print(got.stdout.decode(errors="replace"), end="")


def up() -> None:
    down()
    HOME.mkdir(parents=True, exist_ok=True)
    run("docker", "network", "create", "--internal", NET, stdout=subprocess.DEVNULL)
    run("docker", "run", "-d", "--name", DB, "--network", NET, "-v", f"{VOLUME}:/var/lib/mysql", "-e", "MYSQL_ROOT_PASSWORD=test",
        "mysql:8.4", "--innodb-flush-log-at-trx-commit=0", "--skip-log-bin", "--innodb-buffer-pool-size=1G",
        "--max-allowed-packet=256M", "--sql-mode=", stdout=subprocess.DEVNULL)
    while run("docker", "exec", DB, "mysql", "-h127.0.0.1", "-uroot", "-ptest", "-e", "select 1", check=False,
              capture_output=True).returncode:
        time.sleep(2)
    for name, source in DATABASES.items():
        run("docker", "exec", DB, "mysql", "-uroot", "-ptest", "-e", f"CREATE DATABASE test_{name}", capture_output=True)
        what = "" if name == "world" else "--no-data"
        dump = subprocess.Popen(["docker", "exec", LIVE_DB, "sh", "-c",
                                 'mysqldump -uroot -p"$MYSQL_ROOT_PASSWORD" --single-transaction --skip-lock-tables --no-tablespaces '
                                 f"--set-gtid-purged=OFF {what} {source}"], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        run("docker", "exec", "-i", DB, "mysql", "-uroot", "-ptest", f"test_{name}", stdin=dump.stdout, capture_output=True)
        if dump.wait():
            raise SystemExit(f"mysqldump {source} failed")
    # What the server needs to start and holds no person: the update list of each database, the realm row and client builds.
    for name, tables in {"auth": "updates updates_include build_info realmlist rbac_permissions rbac_linked_permissions rbac_default_permissions", "characters": "updates updates_include active_arena_season",
                         "playerbots": "updates updates_include"}.items():
        dump = run("docker", "exec", LIVE_DB, "sh", "-c", 'mysqldump -uroot -p"$MYSQL_ROOT_PASSWORD" --single-transaction --no-tablespaces '
                   f"--skip-lock-tables --set-gtid-purged=OFF --no-create-info --force {DATABASES[name]} {tables}", capture_output=True, check=False).stdout
        run("docker", "exec", "-i", DB, "mysql", "-uroot", "-ptest", f"test_{name}", input=dump, capture_output=True)
    run("docker", "cp", f"{LIVE}:/azerothcore/env/dist/etc", str(HOME), stdout=subprocess.DEVNULL)
    print("ready")


def boot(binary: str = "") -> None:
    run("docker", "rm", "-f", SERVER, check=False, capture_output=True)
    mysql(b"DELETE FROM test_characters.creature_respawn; DELETE FROM test_characters.gameobject_respawn;")  # nobody is still dead from the last run
    if binary:  # a build of this branch, with the settings of its own modules
        shutil.copyfile(binary, HOME / "worldserver")
        for conf in (HERE.parents[1] / "modules").glob("mod-esteria-worldscale/conf/*.conf.dist"):
            shutil.copyfile(conf, HOME / "etc" / "modules" / conf.stem)
    else:
        run("docker", "cp", f"{LIVE}:/azerothcore/env/dist/bin/worldserver", str(HOME / "worldserver"), stdout=subprocess.DEVNULL)
    env = [f"AC_{k}_DATABASE_INFO={DB};3306;root;test;test_{v}" for k, v in
           (("LOGIN", "auth"), ("WORLD", "world"), ("CHARACTER", "characters"), ("PLAYERBOTS", "playerbots"))]
    env += ["AC_DATA_DIR=/azerothcore/env/dist/data", "AC_UPDATES_ENABLE_DATABASES=0", "AC_AI_PLAYERBOT_ENABLED=0", "AC_SOAP_ENABLED=0", "AC_WARDEN_ENABLED=0", "AC_WORLD_SERVER_PORT=8085", "AC_DIE_COMMAND_MODE=0", "AC_CONSOLE_ENABLE=1"]
    (HOME / "logs").mkdir(exist_ok=True)
    args = [a for e in env for a in ("-e", e)]
    for source, target in mounts():
        args += ["-v", f"{source}:{target}:ro"]
    # Capped so that a shortage of memory ends this server, never Live.
    run("docker", "run", "-dit", "--name", SERVER, "--network", NET, "--memory", "9g", "--memory-swap", "9g", "--cpus", "6", *args, "-v", f"{HOME / 'etc'}:/azerothcore/env/dist/etc:ro",
        "-v", f"{HOME / 'worldserver'}:/azerothcore/env/dist/bin/worldserver:ro", "-v", f"{HOME / 'logs'}:/azerothcore/env/dist/logs",
        "--entrypoint", "/azerothcore/env/dist/bin/worldserver", IMAGE, "-c", "/azerothcore/env/dist/etc/worldserver.conf", stdout=subprocess.DEVNULL)
    begin = time.time()
    while time.time() - begin < WAIT:
        log = run("docker", "logs", SERVER, capture_output=True).stdout.decode(errors="replace")
        state = run("docker", "inspect", "-f", "{{.State.Running}}", SERVER, capture_output=True).stdout.strip()
        if "ready..." in log or state != b"true":
            break
        time.sleep(5)
    log = re.sub(r"\x1b\[[0-9;]*m", "", log)
    (HOME / "boot.log").write_text(log, encoding="utf-8")
    print("started" if "ready..." in log else "NOT STARTED", f"{time.time() - begin:.0f} s,", len(log.splitlines()), "lines in", HOME / "boot.log")


def play(args: list[str], script: str = "playtest.py") -> None:
    """Runs playtest.py (or livetest.py) inside the private network, with accounts made for it here."""
    from playtest import session_key
    from snapshot import HERE, WORK
    text = run("git", "show", "HEAD:src/server/game/Server/Protocol/Opcodes.h", cwd=HERE, capture_output=True).stdout.decode()
    codes = {m[1]: int(m[2], 16) for m in re.finditer(r"^\s+([CSM]+SG_\w+)\s*=\s*(0x[0-9A-Fa-f]+)", text, re.M)}
    (WORK / "opcodes.json").write_text(json.dumps(codes))
    from transform import DBC
    data = (DBC / "Lock.dbc").read_bytes()
    _m, count, fields, size, _s = struct.unpack_from("<4s4I", data)
    locks = [struct.unpack_from(f"<{fields}I", data, 20 + i * size) for i in range(count)]
    (WORK / "locks.json").write_text(json.dumps({r[0]: [r[9 + i] for i in range(8) if r[1 + i] == 2] for r in locks}))
    tag = f"P{int(time.time()) % 10**8}"
    names = [f"{tag}X{n}" for n in range(int(args[args.index("--clients") + 1]) + 4 if "--clients" in args else 5)]  # four for the second round
    mysql("".join(f"INSERT INTO test_auth.account (username,salt,verifier,session_key,expansion,os) VALUES ('{n}',REPEAT('0',32),REPEAT('0',32),X'{session_key(n).hex()}',2,'Win') "
                  "ON DUPLICATE KEY UPDATE session_key=VALUES(session_key);"
                  f"REPLACE INTO test_auth.account_access (id,gmlevel,RealmID) SELECT id,3,-1 FROM test_auth.account WHERE username='{n}';"
                  f"REPLACE INTO test_auth.rbac_account_permissions (accountId,permissionId,granted,realmId) SELECT id,1,1,-1 FROM test_auth.account WHERE username='{n}';" for n in names).encode())  # 1: logs out at once
    run("docker", "run", "--rm", "--network", NET, "-e", "PYTHONUNBUFFERED=1", "-v", f"{HERE}:/tool:ro", "-v", f"{WORK}:/work", "python:3.13-slim",
        "python", f"/tool/{script}", *args, "--tag", tag, check=False)


def mounts() -> list[tuple[str, str]]:
    """Live's read-only mounts (client data and its overriding files), as they are."""
    text = run("docker", "inspect", LIVE, "--format", '{{range .Mounts}}{{if eq .Type "volume"}}{{.Name}}{{else}}{{.Source}}{{end}}|{{.Destination}}\n{{end}}',
               capture_output=True).stdout.decode()
    pairs = [line.split("|") for line in text.splitlines() if "|" in line]
    pairs = [(re.sub(r"^/run/desktop/mnt/host/(\w)/", r"\1:/", s), d) for s, d in pairs]
    return [(s, d) for s, d in pairs if d.startswith(("/azerothcore/env/dist/data", "/azerothcore/lua_scripts", "/azerothcore/modules"))]


def down() -> None:
    run("docker", "rm", "-f", SERVER, DB, check=False, capture_output=True)
    run("docker", "volume", "rm", VOLUME, check=False, capture_output=True)
    run("docker", "network", "rm", NET, check=False, capture_output=True)


if __name__ == "__main__":
    command, files = (sys.argv + [""])[1], sys.argv[2:]
    if command == "sql":
        for name in files:
            begin = time.time()
            with Path(name).open("rb") as handle:
                mysql(handle=handle)
            print(f"{Path(name).name}: {time.time() - begin:.1f} s")
    elif command == "play":
        play(files)
    elif command == "live":
        play(files, "livetest.py")
    elif command == "scale":
        play(files, "scaletest.py")
    elif command == "boot":
        boot(*files)
    elif command in ("up", "down"):
        globals()[command]()
    else:
        raise SystemExit(__doc__)
