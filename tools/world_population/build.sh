#!/bin/sh
# Rebuilds everything from the staged donors and loads it into the disposable realm, taking the previous load out first.
set -e
cd "$(dirname "$0")"
SQL="${WORLD_POPULATION_WORK:-D:/EsteriaWork/build}/sql"
export PYTHONIOENCODING=utf8
[ -d "$SQL/undo" ] && python disposable.py sql $(ls -r "$SQL"/undo/*.sql) > /dev/null
rm -rf "$SQL"
python fill.py
python transform.py > "$SQL.transform.log"
python displays.py
python items.py
python zones.py
python quests.py
python grow.py
python collide.py
python export.py
python disposable.py sql "$SQL"/*.sql
