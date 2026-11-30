#!/usr/bin/env python3
"""Refresh an addon's Data/csv catalog (moves, species, forms, items, abilities) from a world database, then rebuild
its Data/*CSV.lua payloads with tools/export_addon_data.py.

    python tools/refresh_addon_catalog.py "<addon dir>" [--db housing_dev_world] [--container ac-database]

Each CSV keeps its own header (column order); rows come from the battlemon_<name> table ordered by id, with NULL as an
empty field and line breaks or tabs in text folded to spaces. Run it after catalog SQL changes so the client shows the
new moves, forms and items by name.
"""
import argparse
import csv
import io
import os
import subprocess
import sys

TABLES = ['moves', 'species', 'forms', 'items', 'abilities']
HERE = os.path.dirname(os.path.abspath(__file__))


def query(container, db, sql):
    out = subprocess.run(['docker', 'exec', '-i', container, 'sh', '-c',
                          'MYSQL_PWD="$MYSQL_ROOT_PASSWORD" exec mysql -uroot -NB --raw '
                          '--default-character-set=utf8mb4 ' + db],
                         input=sql, capture_output=True, text=True, encoding='utf-8', check=True).stdout
    return [line.split('\t') for line in out.splitlines()]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('addon')
    ap.add_argument('--db', default='housing_dev_world')
    ap.add_argument('--container', default='ac-database')
    args = ap.parse_args()
    for name in TABLES:
        path = os.path.join(args.addon, 'Data', 'csv', name + '.csv')
        with open(path, encoding='utf-8', newline='') as fh:
            header = next(csv.reader(fh))
        cols = ', '.join(f"REPLACE(REPLACE(REPLACE(COALESCE(`{c}`, ''), '\\r', ' '), '\\n', ' '), '\\t', ' ')"
                         for c in header)
        rows = query(args.container, args.db, f'SELECT {cols} FROM `battlemon_{name}` ORDER BY `id`;')
        bad = [r for r in rows if len(r) != len(header)]
        if bad:
            sys.exit(f'{name}: {len(bad)} rows did not split into {len(header)} columns')
        buf = io.StringIO()
        csv.writer(buf, lineterminator='\n').writerows([header] + rows)
        with open(path, 'w', encoding='utf-8', newline='') as fh:
            fh.write(buf.getvalue())
        print(f'{name}: {len(rows)} rows')
    subprocess.run([sys.executable, os.path.join(HERE, 'export_addon_data.py'), args.addon], check=True,
                   stdout=subprocess.DEVNULL)
    print('payloads rebuilt')


if __name__ == '__main__':
    main()
