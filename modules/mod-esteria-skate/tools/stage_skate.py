"""The Skateboard item, its aura, the Skate achievements and titles: world SQL and the dev client's data.

  python tools/stage_skate.py sql        # writes data/sql/db-world/esteria_skate.sql (needs housing-stage, ac-database)
  python tools/stage_skate.py plan       # what install would add to the client
  python tools/stage_skate.py install    # WoW closed: registry overlay revision + Patch-<30 Z>SkateAchievements.MPQ

Client:
- A registry overlay revision (Data/Retail/RetailCasc.ini tables=) adding the item, its icon-only display, the aura
  spell and the icon's SpellIcon row (all id 914800).
- Patch-<30 Z>SkateAchievements.MPQ: the icon, and Achievement.dbc / Achievement_Category.dbc / CharTitles.dbc rebuilt
  from the copies the client reads today (Battlemon's archive for the achievements) plus ours. It sorts above
  Battlemon's archive, so rerun this install after stage_achievements.py install (Battlemon) reinstalls its archive.
Undo: delete the archive, copy the RetailCasc.ini backup install prints back.
"""

from __future__ import annotations

import hashlib
import io
import shutil
import subprocess
import sys
import time
from pathlib import Path

from PIL import Image

HERE = Path(__file__).resolve().parent
MODULES = HERE.parents[1]
sys.path.insert(0, str(MODULES / 'mod-seamless-ocean/tools'))
sys.path.insert(0, str(MODULES / 'mod-battlemon/tools'))
import make_ship_registry as registry_tool  # noqa: E402
import make_test_map as m  # noqa: E402
import stage_achievements as battlemon  # noqa: E402  (its patch order and archive reader)

lib = m.lib
CLIENT_DATA = m.CLIENT_DATA
ARCHIVE = 'Patch-' + 'Z' * 30 + 'SkateAchievements.MPQ'
SQL_FILE = HERE.parent / 'data/sql/db-world/esteria_skate.sql'
ART = HERE / 'art/skateboard.webp'

ITEM = SPELL = DISPLAY = ICON = 914800  # keep in step with src/EsteriaSkate.cpp
ICON_PATH = 'Interface\\Icons\\Esteria_Skateboard'
NAME = 'Skateboard'
DONOR_SPELL = 2983  # Sprint (rank 3): a self-cast run speed aura
CATEGORY, CATEGORY_NAME = 15301, 'Skate'
MASK = registry_tool.NAME_MASK
MINUS_ONE = 0xFFFFFFFF
TITLES = {178: (143, '%s the Shredder'), 179: (144, '%s, Skate Legend')}  # id: (bit, name)

# id, supercedes, title, description, points, icon, title reward  (ids match the enum in src/EsteriaSkate.cpp)
ACHIEVEMENTS = [
    (9650, 0, 'Board Certified', 'Obtain a Skateboard.', 10, ICON, 0),
    (9651, 0, 'First Push', 'Skate 100 yards.', 5, 516, 0),
    (9652, 9651, 'Sidewalk Surfer', 'Skate 1,000 yards.', 10, 959, 0),
    (9653, 9652, 'Street Skater', 'Skate 10,000 yards.', 10, 115, 0),
    (9654, 9653, 'Road Warrior', 'Skate 50,000 yards.', 20, 2127, 0),
    (9655, 9654, 'The Shredder', 'Skate 100,000 yards.', 25, ICON, 178),
    (9656, 9655, 'Around the World', 'Skate 500,000 yards.', 50, 2759, 0),
    (9657, 0, 'Skate Rat', 'Spend an hour on your Skateboard.', 10, 1784, 0),
    (9658, 9657, 'Board for Life', 'Spend 10 hours on your Skateboard.', 25, 2899, 0),
    (9659, 0, 'Hang Time', 'Stay in the air for 3 seconds while skating.', 10, 505, 0),
    (9660, 0, 'Capital Cruiser', 'Skate in Stormwind, Ironforge, Darnassus, the Exodar, Orgrimmar, the Undercity, '
     'Thunder Bluff, Silvermoon, Shattrath and Dalaran.', 20, 1491, 0),
    (9661, 0, 'Continental Drift', 'Skate in the Eastern Kingdoms, Kalimdor, Outland and Northrend.', 20, 2578, 0),
    (9662, 0, 'Skate Crew', 'Skate within 30 yards of two group members who are skating too.', 10, 2583, 0),
    (9663, 0, 'Skate Legend', 'Complete The Shredder, Board for Life, Hang Time, Capital Cruiser, Continental Drift '
     'and Skate Crew.', 50, ICON, 179),
]

# Spell.dbc 3.3.5 field indices
CATEGORY_F, ATTR, STANCES, STANCES_NOT = 1, 4, 12, 14
RECOVERY, CATEGORY_RECOVERY, AURA_INTERRUPT, DURATION = 29, 30, 31 + 1, 40
POWER, MANA, EFFECT, BASE_POINTS, TARGET_A, AURA, MISC = 41, 42, 71, 80, 86, 95, 110
CLASS_MASK, VISUAL, ICON_FIELD, ACTIVE_ICON = 122, 131, 133, 134
NAME_FIELD, RANK_FIELD, DESCRIPTION, TOOLTIP, MANA_PCT, FAMILY, FAMILY_FLAGS = 136, 153, 170, 187, 204, 208, 209
INFINITE_DURATION, AURA_INTERRUPT_MOUNT, ATTR0_CANT_CANCEL = 21, 0x00020000, 0x80000000


def spell_row(db: lib.Dbc, donor: list[int]) -> list[int]:
    row = list(donor)
    row[0] = SPELL
    for field in (CATEGORY_F, RECOVERY, CATEGORY_RECOVERY, POWER, MANA, MANA_PCT, FAMILY, VISUAL, VISUAL + 1,
                  ACTIVE_ICON, STANCES, STANCES + 1, STANCES_NOT, STANCES_NOT + 1):
        row[field] = 0
    row[CLASS_MASK:CLASS_MASK + 9] = [0] * 9
    row[FAMILY_FLAGS:FAMILY_FLAGS + 3] = [0] * 3
    row[ATTR] &= ~ATTR0_CANT_CANCEL
    row[AURA_INTERRUPT] = AURA_INTERRUPT_MOUNT
    row[DURATION] = INFINITE_DURATION
    for i in (1, 2):  # only the speed effect
        row[EFFECT + i] = row[AURA + i] = row[BASE_POINTS + i] = row[TARGET_A + i] = row[MISC + i] = 0
    assert row[AURA] == 31, 'donor effect 1 is not a run speed aura'
    row[BASE_POINTS] = 99  # +100%: 14 yards a second, what the board's run-speed lease expects
    row[ICON_FIELD] = ICON
    lib.set_loc(db, row, NAME_FIELD, NAME, MASK)
    lib.set_loc(db, row, RANK_FIELD, '', MASK - 2)
    lib.set_loc(db, row, DESCRIPTION, 'Hop on your Skateboard. Cancel the buff or press Leave to step off.', MASK)
    lib.set_loc(db, row, TOOLTIP, 'Skating.', MASK)
    return row


def achievement_rows(db: lib.Dbc) -> list[list[int]]:
    rows = []
    for order, (aid, prev, title, desc, points, icon, reward) in enumerate(ACHIEVEMENTS, 1):
        r = [0] * 62
        r[0], r[1], r[2], r[3] = aid, MINUS_ONE, MINUS_ONE, prev
        lib.set_loc(db, r, 4, title, MASK)
        lib.set_loc(db, r, 21, desc, MASK)
        r[38], r[39], r[40], r[42] = CATEGORY, points, order, icon
        lib.set_loc(db, r, 43, f'Title Reward: {TITLES[reward][1].replace("%s", "").strip(", ")}' if reward else '',
                    MASK)
        rows.append(r)
    return rows


def category_row(db: lib.Dbc) -> list[int]:
    r = [0] * 20
    r[0], r[1] = CATEGORY, MINUS_ONE
    lib.set_loc(db, r, 2, CATEGORY_NAME, MASK)
    r[19] = 12  # after Battlemon (11)
    return r


def title_rows(db: lib.Dbc) -> list[list[int]]:
    rows = []
    for tid, (bit, name) in TITLES.items():
        r = [0] * 37
        r[0] = tid
        lib.set_loc(db, r, 2, name, MASK)
        lib.set_loc(db, r, 19, name, MASK)
        r[36] = bit
        rows.append(r)
    return rows


def with_ours(table: lib.Dbc, rows: list[list[int]], what: str) -> lib.Dbc:
    ids = {r[0] for r in rows}
    taken = ids & table.ids()
    if taken:
        raise SystemExit(f'{what} ids already in the base data: {sorted(taken)}')
    if what == 'CharTitles':
        bits = {r[36] for r in table.rows} & {r[36] for r in rows}
        if bits:
            raise SystemExit(f'title bits already used: {sorted(bits)}')
    table.rows.extend(rows)
    return table


def icon_blp() -> bytes:
    sys.path.insert(0, str(battlemon.icons.WOWDECOMP / 'Tools' / 'CosmeticsPack'))
    from backpack_icons import blp_bytes
    png = io.BytesIO()
    Image.open(ART).convert('RGBA').resize((64, 64), Image.Resampling.LANCZOS).save(png, 'PNG')
    png.seek(0)
    return blp_bytes(png)


# ------------------------------------------------------------------------------------------------ server SQL

def sql_text(value: str) -> str:
    return "'" + value.replace('\\', '\\\\').replace("'", "''") + "'"


def server_sql() -> str:
    sspell = m.server_dbc('Spell')
    for name in ('Achievement', 'Achievement_Category', 'CharTitles'):
        base = m.server_dbc(name)
        ours = {'Achievement': [a[0] for a in ACHIEVEMENTS], 'Achievement_Category': [CATEGORY],
                'CharTitles': list(TITLES)}[name]
        if set(ours) & base.ids():
            raise SystemExit(f'server {name}.dbc already has {sorted(set(ours) & base.ids())}')
    if sspell.get(SPELL):
        raise SystemExit(f'server Spell.dbc already has {SPELL}')
    srow = spell_row(sspell, sspell.get(DONOR_SPELL))
    cols = m.db_columns('spell_dbc')
    out = ['-- Skateboard item, aura, Skate achievements and titles (generated by tools/stage_skate.py sql). '
           'World DB.\n', m.insert_sql('spell_dbc', cols, sspell, srow)]
    out.append(f'DELETE FROM `item_template` WHERE `entry` = {ITEM};\n'
               'INSERT INTO `item_template` (`entry`, `class`, `subclass`, `SoundOverrideSubclass`, `name`, '
               '`displayid`, `Quality`, `InventoryType`, `AllowableClass`, `AllowableRace`, `ItemLevel`, `maxcount`, '
               '`stackable`, `bonding`, `Material`, `spellid_1`, `spelltrigger_1`, `spellcharges_1`, '
               '`spellcooldown_1`, `spellcategorycooldown_1`, `description`) VALUES '
               f"({ITEM}, 15, 4, -1, '{NAME}', {DISPLAY}, 4, 0, -1, -1, 1, 1, 1, 1, 1, {SPELL}, 0, 0, 1500, -1, "
               "'Runes on the wheels hum when it rolls.');\n")
    out.append(f'DELETE FROM `achievement_category_dbc` WHERE `ID` = {CATEGORY};\n'
               'INSERT INTO `achievement_category_dbc` (`ID`, `Parent`, `Name_Lang_enUS`, `Name_Lang_Mask`, '
               f"`Ui_Order`) VALUES ({CATEGORY}, -1, '{CATEGORY_NAME}', {MASK}, 12);\n")
    first, last = ACHIEVEMENTS[0][0], ACHIEVEMENTS[-1][0]
    values = []
    for order, (aid, prev, title, desc, points, icon, reward) in enumerate(ACHIEVEMENTS, 1):
        values.append(f'({aid}, -1, -1, {prev}, {sql_text(title)}, {MASK}, {sql_text(desc)}, {MASK}, '
                      f'{CATEGORY}, {points}, {order}, 0, {icon}, {MASK}, 0, 0)')
    out.append(f'DELETE FROM `achievement_dbc` WHERE `ID` BETWEEN {first} AND {last};\n'
               'INSERT INTO `achievement_dbc` (`ID`, `Faction`, `Instance_Id`, `Supercedes`, `Title_Lang_enUS`, '
               '`Title_Lang_Mask`, `Description_Lang_enUS`, `Description_Lang_Mask`, `Category`, `Points`, '
               '`Ui_Order`, `Flags`, `IconID`, `Reward_Lang_Mask`, `Minimum_Criteria`, `Shares_Criteria`) VALUES\n'
               + ',\n'.join(values) + ';\n')
    ids = ', '.join(str(t) for t in TITLES)
    out.append(f'DELETE FROM `chartitles_dbc` WHERE `ID` IN ({ids});\n'
               'INSERT INTO `chartitles_dbc` (`ID`, `Condition_ID`, `Name_Lang_enUS`, `Name_Lang_Mask`, '
               '`Name1_Lang_enUS`, `Name1_Lang_Mask`, `Mask_ID`) VALUES\n'
               + ',\n'.join(f'({t}, 0, {sql_text(n)}, {MASK}, {sql_text(n)}, {MASK}, {bit})'
                            for t, (bit, n) in TITLES.items()) + ';\n')
    rewards = [(a[0], a[6]) for a in ACHIEVEMENTS if a[6]]
    out.append(f'DELETE FROM `achievement_reward` WHERE `ID` IN ({", ".join(str(a) for a, _ in rewards)});\n'
               'INSERT INTO `achievement_reward` (`ID`, `TitleA`, `TitleH`, `ItemID`, `Sender`, `Subject`, `Body`, '
               '`MailTemplateID`) VALUES\n'
               + ',\n'.join(f"({a}, {t}, {t}, 0, 0, '', '', 0)" for a, t in rewards) + ';\n')
    return ''.join(out)


# ------------------------------------------------------------------------------------------------ client

def client_tables():
    """The client's live Achievement / Achievement_Category / CharTitles (highest-priority archive holding each)."""
    battlemon.DBCS = ['Achievement.dbc', 'Achievement_Category.dbc', 'CharTitles.dbc']
    battlemon.ARCHIVE = ARCHIVE  # leave our own archive out of the search
    storm = battlemon.icons.cars_mount_pack.Storm(battlemon.icons.STORM_DLL)
    copies = battlemon.client_copies(storm)
    live = copies.pop('_live')
    errors = {path: c for path, c in copies.items() if 'error' in c}
    if errors or set(live) != set(battlemon.DBCS):
        raise SystemExit(f'cannot read the client tables: {errors or sorted(set(battlemon.DBCS) - set(live))}')
    for name, (path, _) in live.items():
        theirs = Path(path).name.lower()
        if theirs.startswith('patch-') and Path(path).parent == CLIENT_DATA and theirs > ARCHIVE.lower():
            raise SystemExit(f'{path} outranks {ARCHIVE} for {name}')
    return {name: (path, lib.Dbc(data)) for name, (path, data) in live.items()}


def build_client():
    live = client_tables()
    files = {
        'DBFilesClient\\Achievement.dbc': with_ours(live['Achievement.dbc'][1],
                                                     achievement_rows(live['Achievement.dbc'][1]), 'Achievement'),
        'DBFilesClient\\Achievement_Category.dbc': with_ours(live['Achievement_Category.dbc'][1],
                                                             [category_row(live['Achievement_Category.dbc'][1])],
                                                             'Achievement_Category'),
        'DBFilesClient\\CharTitles.dbc': with_ours(live['CharTitles.dbc'][1], title_rows(live['CharTitles.dbc'][1]),
                                                   'CharTitles'),
    }
    files = {name: t.to_bytes() for name, t in files.items()}
    files[ICON_PATH + '.blp'] = icon_blp()

    registry, config = registry_tool.current_registry()
    names = ('item', 'itemdisplayinfo', 'spell', 'spellicon')
    tables = {n: lib.Dbc((registry / f'{n}.dbc').read_bytes()) for n in names}
    cf = m.client_files()
    base_spell = m.client_dbc(cf, 'Spell')
    for n, t in tables.items():
        if t.get(ITEM):
            t.rows = [r for r in t.rows if r[0] != ITEM]  # ours from an earlier install: rebuilt below
    for n in ('Spell', 'Item', 'ItemDisplayInfo', 'SpellIcon'):
        if m.client_dbc(cf, n).get(ITEM):
            raise SystemExit(f'client {n}.dbc already has {ITEM}')
    tables['spell'].rows.append(spell_row(tables['spell'], base_spell.get(DONOR_SPELL)))
    tables['item'].rows.append([ITEM, 15, 4, MINUS_ONE, 1, DISPLAY, 0, 0])
    display = [0] * 25
    display[0], display[5] = DISPLAY, tables['itemdisplayinfo'].add_str('Esteria_Skateboard')
    tables['itemdisplayinfo'].rows.append(display)
    tables['spellicon'].rows.append([ICON, tables['spellicon'].add_str(ICON_PATH)])
    blobs = {f'{n}.dbc': t.to_bytes() for n, t in tables.items()}
    revision = 'skate-' + hashlib.sha256(b''.join(blobs.values())).hexdigest()[:12]
    print(f'achievements from {live["Achievement.dbc"][0]}, titles from {live["CharTitles.dbc"][0]}')
    print(f'registry {registry.name} -> {revision}; {ARCHIVE} with {len(files)} files')
    return files, registry, config, blobs, revision


def install(files, registry, config, blobs, revision) -> None:
    running = subprocess.run(['tasklist'], capture_output=True, text=True).stdout.lower()
    if 'wow.exe' in running or 'wowclient' in running:
        raise SystemExit('Close WoW first: the client holds its archives and registry open.')
    backup = CLIENT_DATA.parent / '_backups' / f'skate-data-{time.strftime("%Y%m%d-%H%M%S")}'
    backup.mkdir(parents=True)
    shutil.copy2(registry_tool.INI, backup / 'RetailCasc.ini')
    archive = CLIENT_DATA / ARCHIVE
    if archive.exists():
        shutil.copy2(archive, backup / ARCHIVE)
        archive.unlink()  # ours: rebuilt from what lies underneath
    storm = lib.storm()
    storm.create_archive(archive, files)
    handle = lib.open_ro(archive)
    for name, data in files.items():
        assert storm.read(handle, name) == data, f'archive read-back failed: {name}'
    target = registry_tool.RETAIL / 'Registries' / revision
    if not target.exists():
        shutil.copytree(registry, target)
        for name, blob in blobs.items():
            (target / name).write_bytes(blob)
    assert lib.Dbc((target / 'item.dbc').read_bytes()).get(ITEM), 'registry read-back failed'
    lines = [f'tables=Registries/{revision}' if line.startswith('tables=') else line for line in config.splitlines()]
    registry_tool.INI.write_bytes(('\r\n'.join(lines) + '\r\n').encode('utf-8'))  # the client's ini is CRLF
    print(f'installed {ARCHIVE} and registry {revision} (was {registry.name}); backup in {backup}')


def main() -> None:
    if len(sys.argv) != 2 or sys.argv[1] not in ('sql', 'plan', 'install'):
        raise SystemExit(__doc__)
    if sys.argv[1] == 'sql':
        SQL_FILE.parent.mkdir(parents=True, exist_ok=True)
        SQL_FILE.write_text(server_sql(), encoding='utf-8', newline='\n')
        print(f'wrote {SQL_FILE}')
        return
    built = build_client()
    if sys.argv[1] == 'install':
        install(*built)


if __name__ == '__main__':
    main()
