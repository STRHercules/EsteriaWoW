"""The client side of the duels in one archive: the portrait menu, the PvP window's addon and the title "the Bloody".

  python tools/stage_duels.py <folder>    # writes Patch-<34 Z>EsteriaDuels.MPQ there and checks it

The live client is only read. The archive sorts above every other copy of these files (the shell, World PvP, City
Watch and Ascendant archives), so build it again after changing UnitPopup, CrimeWindow or the titles in one of those.
Undo: delete the archive.
"""

from __future__ import annotations

import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
WOWDECOMP = Path(__file__).resolve().parents[4] / 'wowdecomp'
sys.path.insert(0, str(HERE.parents[1] / 'mod-esteria-skate/tools'))
sys.path.insert(0, str(WOWDECOMP / 'Tools/EsteriaShell'))
import build_shell_mpq as shell  # noqa: E402  (patches the portrait menu)
import stage_skate as skate  # noqa: E402  (reads the title table the client uses today)

ARCHIVE = 'Patch-' + 'Z' * 34 + 'EsteriaDuels.MPQ'
TITLES = {217: (182, '%s |cff8b0000the Bloody|r')}      # id: (bit, name), as in data/sql/db-world/esteria_duels.sql
ADDON = ('EsteriaWanted.toc', 'CrimeWindow.lua', 'Duels.lua')


def titles() -> bytes:
    sql = (HERE.parent / 'data/sql/db-world/esteria_duels.sql').read_text(encoding='utf-8')
    for tid, (bit, name) in TITLES.items():
        assert f"({tid}, 0, '{name}'" in sql and f'{bit});' in sql, 'the server SQL has another title'
    skate.ARCHIVE = ARCHIVE         # leaves an earlier one of ours out of the search
    skate.TITLES = TITLES
    path, table = skate.client_tables()['CharTitles.dbc']
    before = len(table.rows)
    data = skate.with_ours(table, skate.title_rows(table), 'CharTitles').to_bytes()
    check = skate.lib.Dbc(data)
    assert len(check.rows) == before + len(TITLES) and all(check.get(t) for t in TITLES), 'read-back failed'
    print(f'titles from {path}: {before} + {len(TITLES)}')
    return data


def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    files = shell.patched_unit_popup(str(skate.CLIENT_DATA.parent))
    for name in ADDON:
        files['Interface\\AddOns\\EsteriaWanted\\' + name] = (WOWDECOMP / 'Addons/EsteriaWanted' / name).read_bytes()
    files['DBFilesClient\\CharTitles.dbc'] = titles()

    path = Path(sys.argv[1]) / ARCHIVE
    path.unlink(missing_ok=True)
    storm = skate.lib.storm()
    storm.create_archive(path, files)
    handle = skate.lib.open_ro(path)
    assert all(storm.read(handle, name) == data for name, data in files.items()), 'archive read-back failed'
    print(path, *files, sep='\n  ')


if __name__ == '__main__':
    main()
