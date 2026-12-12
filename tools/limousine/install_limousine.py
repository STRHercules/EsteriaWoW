"""Install the Lionheart Limousine mount on the dev client and write its Housing Dev world SQL.

  python install_limousine.py plan  <build out dir>      # print the rows it would add
  python install_limousine.py install <build out dir>    # WoW closed: client patch + registry + SQL file

The build out dir comes from build_limousine.py (only its Creature/ and Interface/ go in). Run with WoW closed.

Client:
- Patch-<32 Z>Limousine.MPQ: the model, its textures, the spell icon, and Vehicle.dbc / VehicleSeat.dbc rebuilt
  from the winning copies underneath it (today Patch-<31 Z>SeamlessOcean.MPQ) plus the limousine's rows.
  Because it sorts above them, rerun this install after make_test_map.py (Seamless Ocean) reinstalls its patch.
- A new registry overlay revision (Data/Retail/RetailCasc.ini tables=) adding the spell, icon, skill line
  (Mounts), model and the day/night displays.

Server (world DB, applied by hand): spell, creature (with the vehicle), displays, model, vehicle + seats and the
night-lamp aura script binding (mod-account-mounts limousine_lamps.cpp), in
modules/mod-account-mounts/data/sql/db-world/lionheart_limousine.sql.

Undo: delete the patch from Data, point tables= back at the revision install printed, and run the SQL file's
DELETE statements.
"""

from __future__ import annotations

import hashlib
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
sys.path.insert(0, str(REPO / 'modules/mod-seamless-ocean/tools'))
import make_ship_registry as registry_tool  # noqa: E402
import make_test_map as m  # noqa: E402

lib = m.lib
PATCH = m.CLIENT_DATA / ('Patch-' + 'Z' * 32 + 'Limousine.MPQ')
SQL_FILE = REPO / 'modules/mod-account-mounts/data/sql/db-world/lionheart_limousine.sql'

SPELL = CREATURE = VEHICLE = MODEL = ICON = SKILL_ABILITY = DAY_DISPLAY = 914700
NIGHT_DISPLAY = 914701
SEATS = [914701, 914702, 914703, 914704]
DONOR_SPELL, DONOR_VEHICLE, DONOR_SEAT, DONOR_CREATURE = 61425, 312, 2764, 32633  # Traveler's Tundra Mammoth
DONOR_MODEL, DONOR_DISPLAY = 4781, 94056   # a car mount from the Esteria car pack
MOUNTS_SKILL = 777
HIDE_PASSENGER = 0x200
NAME = 'Lionheart Limousine'
MODEL_PATH = 'Creature\\EsteriaLimousine\\LionheartLimousine.mdx'
ICON_PATH = 'Interface\\Icons\\Esteria_LionheartLimousine'
NIGHT_SECONDS = 30000  # how often the aura script checks the hour (ms)
# Texture variations 1/2 feed the model's replaceable textures 11 (lantern halos) and 12 (lantern glass).
DAY_TEXTURES = ('LionheartLimousine_Off', 'LionheartLimousine_Off')
NIGHT_TEXTURES = ('LionheartLimousine_HaloWarm', 'LionheartLimousine_GlowWarm')

# Spell.dbc field indices (3.3.5)
EFFECT, BASE_POINTS, TARGET_A, AURA, PERIOD, MISC = 71, 80, 86, 95, 98, 110
ICON_FIELD, NAME_FIELD, RANK_FIELD, DESCRIPTION, TOOLTIP = 133, 136, 153, 170, 187
APPLY_AURA, PERIODIC_DUMMY, TARGET_UNIT_CASTER = 6, 226, 1


def spell_row(db: lib.Dbc, donor: list[int]) -> list[int]:
    row = list(donor)
    row[0] = SPELL
    row[MISC] = CREATURE
    row[ICON_FIELD] = ICON
    # Effect 3: periodic dummy that lets the aura script switch the lantern display at dusk and dawn.
    row[EFFECT + 2], row[AURA + 2], row[PERIOD + 2], row[TARGET_A + 2] = (APPLY_AURA, PERIODIC_DUMMY,
                                                                          NIGHT_SECONDS, TARGET_UNIT_CASTER)
    row[BASE_POINTS + 2] = 0
    lib.set_loc(db, row, NAME_FIELD, NAME, registry_tool.NAME_MASK)
    lib.set_loc(db, row, RANK_FIELD, '', registry_tool.NAME_MASK - 2)
    lib.set_loc(db, row, DESCRIPTION, 'Summons and dismisses the Lionheart Limousine. Up to four friends can ride '
                'along as passengers.', registry_tool.NAME_MASK)
    lib.set_loc(db, row, TOOLTIP, 'Riding in style.', registry_tool.NAME_MASK)
    return row


def model_row(db: lib.Dbc, donor: list[int], bounds) -> list[int]:
    (x0, y0, z0), (x1, y1, z1) = bounds
    row = list(donor)
    row[0] = MODEL
    row[2] = db.add_str(MODEL_PATH)
    row[4] = lib.f2u(1.0)                      # ModelScale
    row[14] = lib.f2u(max(x1 - x0, y1 - y0))   # CollisionWidth
    row[15] = lib.f2u(z1 - z0)                 # CollisionHeight
    row[17:23] = [lib.f2u(v) for v in (x0, y0, z0, x1, y1, z1)]
    return row


def display_rows(db: lib.Dbc, donor: list[int]) -> list[list[int]]:
    rows = []
    for display, textures in ((DAY_DISPLAY, DAY_TEXTURES), (NIGHT_DISPLAY, NIGHT_TEXTURES)):
        row = list(donor)
        row[0], row[1], row[4], row[5] = display, MODEL, lib.f2u(1.0), 255
        row[6], row[7], row[8], row[9] = db.add_str(textures[0]), db.add_str(textures[1]), 0, 0
        rows.append(row)
    return rows


def vehicle_rows(veh: lib.Dbc, seat: lib.Dbc) -> tuple[list[int], list[list[int]]]:
    """The mammoth's vehicle with four passenger seats; passengers are hidden inside the car."""
    for table, ids in ((veh, [VEHICLE]), (seat, SEATS)):
        taken = [i for i in ids if table.get(i)]
        if taken:
            raise SystemExit(f'ids already in the base data: {taken}')
    vrow = list(veh.get(DONOR_VEHICLE))
    vrow[0] = VEHICLE
    vrow[6:14] = [0] + SEATS + [0] * (7 - len(SEATS))  # slot 0 stays empty: the owner drives as the mount
    srows = []
    for sid in SEATS:
        srow = list(seat.get(DONOR_SEAT))
        srow[0] = sid
        srow[1] |= HIDE_PASSENGER
        srows.append(srow)
    return vrow, srows


def without_ours(table: lib.Dbc, ids) -> lib.Dbc:
    table.rows = [r for r in table.rows if r[0] not in set(ids)]
    return table


def client_files() -> lib.ClientFiles:
    cf = lib.ClientFiles(m.CLIENT_DATA, HERE)
    cf.archives = [a for a in cf.archives if a.name.lower() != PATCH.name.lower()]
    return cf.open()


def model_files(out: Path) -> dict[str, bytes]:
    files = {}
    for path in sorted(p for top in ('Creature', 'Interface') for p in (out / top).rglob('*') if p.is_file()):
        files[str(path.relative_to(out)).replace('/', '\\')] = path.read_bytes()
    if not any(name.endswith('LionheartLimousine.m2') for name in files):
        raise SystemExit(f'{out} has no LionheartLimousine.m2; run build_limousine.py first')
    return files


def body_bounds(files: dict[str, bytes]):
    import struct
    data = next(v for k, v in files.items() if k.endswith('.m2'))
    values = struct.unpack_from('<6f', data, 0xbc)  # collision box (the car without its light cones)
    return values[:3], values[3:]


def main() -> None:
    if len(sys.argv) != 3 or sys.argv[1] not in ('plan', 'install'):
        raise SystemExit(__doc__)
    action, out = sys.argv[1], Path(sys.argv[2])
    files = model_files(out)
    cf = client_files()
    cveh = without_ours(m.client_dbc(cf, 'Vehicle'), [VEHICLE])
    cseat = without_ours(m.client_dbc(cf, 'VehicleSeat'), SEATS)
    vrow, srows = vehicle_rows(cveh, cseat)
    cveh.rows.append(vrow)
    cseat.rows.extend(srows)

    registry, config = registry_tool.current_registry()
    tables = {name: lib.Dbc((registry / f'{name}.dbc').read_bytes())
              for name in ('spell', 'spellicon', 'skilllineability', 'creaturemodeldata', 'creaturedisplayinfo')}
    without_ours(tables['spell'], [SPELL])
    without_ours(tables['spellicon'], [ICON])
    without_ours(tables['skilllineability'], [SKILL_ABILITY])
    without_ours(tables['creaturemodeldata'], [MODEL])
    without_ours(tables['creaturedisplayinfo'], [DAY_DISPLAY, NIGHT_DISPLAY])
    base = {name: m.client_dbc(cf, name) for name in ('Spell', 'SkillLineAbility', 'CreatureModelData',
                                                       'CreatureDisplayInfo')}
    for name, ids in (('Spell', [SPELL]), ('CreatureModelData', [MODEL]),
                      ('CreatureDisplayInfo', [DAY_DISPLAY, NIGHT_DISPLAY])):
        taken = [i for i in ids if base[name].get(i)]
        if taken:
            raise SystemExit(f'{name} ids already in the base data: {taken}')
    bounds = body_bounds(files)
    added = {
        'spell': [spell_row(tables['spell'], base['Spell'].get(DONOR_SPELL))],
        'spellicon': [[ICON, tables['spellicon'].add_str(ICON_PATH)]],
        'creaturemodeldata': [model_row(tables['creaturemodeldata'], base['CreatureModelData'].get(DONOR_MODEL),
                                        bounds)],
        'creaturedisplayinfo': display_rows(tables['creaturedisplayinfo'],
                                            base['CreatureDisplayInfo'].get(DONOR_DISPLAY)),
    }
    donor_ability = next(r for r in base['SkillLineAbility'].rows if r[2] == DONOR_SPELL)
    added['skilllineability'] = [[SKILL_ABILITY, MOUNTS_SKILL, SPELL] + list(donor_ability[3:])]
    for name, rows in added.items():
        tables[name].rows.extend(rows)
    blobs = {f'{name}.dbc': table.to_bytes() for name, table in tables.items()}
    revision = 'limousine-' + hashlib.sha256(b''.join(blobs.values())).hexdigest()[:12]
    print(f'vehicle {vrow[0]} seats {vrow[6:14]}; Vehicle.dbc from {cf.provider("DBFilesClient/Vehicle.dbc")}')
    print(f'registry {registry.name} -> {revision}; patch {PATCH.name} with {len(files)} model files')
    print(f'model bounds {bounds}')
    sql = server_sql(bounds)
    if action != 'install':
        print(sql[:2000])
        return

    running = subprocess.run(['tasklist'], capture_output=True, text=True).stdout.lower()
    if 'wow.exe' in running or 'wowclient' in running:
        raise SystemExit('Close WoW first: the client holds its archives and registry open.')
    archive = dict(files)
    archive['DBFilesClient\\Vehicle.dbc'] = cveh.to_bytes()
    archive['DBFilesClient\\VehicleSeat.dbc'] = cseat.to_bytes()
    if PATCH.exists():
        PATCH.unlink()  # ours: rebuilt from what lies underneath
    storm = lib.storm()
    storm.create_archive(PATCH, archive)
    handle = lib.open_ro(PATCH)
    for name, data in archive.items():
        assert storm.read(handle, name) == data, f'patch read-back failed: {name}'
    target = registry_tool.RETAIL / 'Registries' / revision
    if not target.exists():
        shutil.copytree(registry, target)
        for name, blob in blobs.items():
            (target / name).write_bytes(blob)
    assert lib.Dbc((target / 'spell.dbc').read_bytes()).get(SPELL) == added['spell'][0], 'registry read-back failed'
    lines = [f'tables=Registries/{revision}' if line.startswith('tables=') else line for line in config.splitlines()]
    registry_tool.INI.write_bytes(('\r\n'.join(lines) + '\r\n').encode('utf-8'))  # the client's ini is CRLF
    SQL_FILE.parent.mkdir(parents=True, exist_ok=True)
    SQL_FILE.write_text(sql, encoding='utf-8', newline='\n')
    print(f'installed {PATCH.name} and registry {revision} (was {registry.name}); wrote {SQL_FILE}')


def server_sql(bounds) -> str:
    sveh = without_ours(m.server_dbc('Vehicle'), [VEHICLE])
    sseat = without_ours(m.server_dbc('VehicleSeat'), SEATS)
    vrow, srows = vehicle_rows(sveh, sseat)
    sspell = m.server_dbc('Spell')
    if sspell.get(SPELL):
        raise SystemExit(f'server Spell.dbc already has {SPELL}')
    srow = spell_row(sspell, sspell.get(DONOR_SPELL))
    smodel = m.server_dbc('CreatureModelData')
    sdisplay = m.server_dbc('CreatureDisplayInfo')
    mrow = model_row(smodel, smodel.get(DONOR_MODEL), bounds)
    drows = display_rows(sdisplay, sdisplay.get(DONOR_DISPLAY))
    cols = {t: m.db_columns(t) for t in ('spell_dbc', 'vehicle_dbc', 'vehicleseat_dbc', 'creaturemodeldata_dbc',
                                         'creaturedisplayinfo_dbc')}
    return ''.join([
        '-- Lionheart Limousine mount (generated by tools/limousine/install_limousine.py). Housing Dev world DB.\n',
        m.insert_sql('spell_dbc', cols['spell_dbc'], sspell, srow),
        m.insert_sql('vehicle_dbc', cols['vehicle_dbc'], sveh, vrow),
        *(m.insert_sql('vehicleseat_dbc', cols['vehicleseat_dbc'], sseat, r) for r in srows),
        m.insert_sql('creaturemodeldata_dbc', cols['creaturemodeldata_dbc'], smodel, mrow),
        *(m.insert_sql('creaturedisplayinfo_dbc', cols['creaturedisplayinfo_dbc'], sdisplay, r) for r in drows),
        f'DELETE FROM `creature_model_info` WHERE `DisplayID` IN ({DAY_DISPLAY}, {NIGHT_DISPLAY});\n',
        'INSERT INTO `creature_model_info` (`DisplayID`, `BoundingRadius`, `CombatReach`, `Gender`, '
        f'`DisplayID_Other_Gender`, `VerifiedBuild`) VALUES ({DAY_DISPLAY}, 1.5, 1.5, 2, 0, 0), '
        f'({NIGHT_DISPLAY}, 1.5, 1.5, 2, 0, 0);\n',
        f'DELETE FROM `creature_template_model` WHERE `CreatureID` = {CREATURE};\n',
        f'DELETE FROM `creature_template` WHERE `entry` = {CREATURE};\n',
        'DROP TEMPORARY TABLE IF EXISTS `limousine_tmp`;\n',
        f'CREATE TEMPORARY TABLE `limousine_tmp` SELECT * FROM `creature_template` WHERE `entry` = {DONOR_CREATURE};\n',
        f"UPDATE `limousine_tmp` SET `entry` = {CREATURE}, `name` = '{NAME}', `subname` = '', "
        f'`VehicleId` = {VEHICLE};\n',
        'INSERT INTO `creature_template` SELECT * FROM `limousine_tmp`;\n',
        'DROP TEMPORARY TABLE `limousine_tmp`;\n',
        'INSERT INTO `creature_template_model` (`CreatureID`, `Idx`, `CreatureDisplayID`, `DisplayScale`, '
        f'`Probability`, `VerifiedBuild`) VALUES ({CREATURE}, 0, {DAY_DISPLAY}, 1, 1, 0);\n',
        f'DELETE FROM `spell_script_names` WHERE `spell_id` = {SPELL};\n',
        'INSERT INTO `spell_script_names` (`spell_id`, `ScriptName`) VALUES '
        f"({SPELL}, 'spell_lionheart_limousine_lamps');\n",
    ])


if __name__ == '__main__':
    main()
