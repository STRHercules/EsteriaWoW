"""Ascendant spells, Masterwork's stat lines, achievements, titles and caches: world SQL and the client's copies.

  python tools/stage_ascendant.py sql      # writes data/sql/db-world/esteria_ascendant_{spells,masterwork,
                                           # recognition}.sql (reads ac-database)
  python tools/stage_ascendant.py table    # writes wowdecomp Assets/Ascendant/ItemRandomProperties.dbc, the client's
                                           # whole table with the Masterwork rows; build_shell_mpq.py packs it
  python tools/stage_ascendant.py plan     # builds the client rows in memory and says what install would add
  python tools/stage_ascendant.py install  # WoW closed: a registry overlay revision with the spells, the caches and
                                           # the glow added, and Patch-<33 Z>EsteriaAscendant.MPQ with the
                                           # achievements and titles

The server decides every amount when it casts; the rows only carry type, duration, school and text. Without the client
rows the effects still work, but the combat log and the debuff icons have no name.
The archive holds the client's whole Achievement, Achievement_Category and CharTitles tables plus ours, and sorts above
Battlemon's, Skate's and Sailing's. To reinstall one of those, delete ours first and run this install again after it.
Undo install: delete the archive and copy the RetailCasc.ini backup it prints back.
"""

from __future__ import annotations

import hashlib
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
MODULES = HERE.parents[1]
sys.path.insert(0, str(MODULES / 'mod-seamless-ocean/tools'))
sys.path.insert(0, str(MODULES / 'mod-battlemon/tools'))
sys.path.insert(0, str(MODULES / 'mod-esteria-skate/tools'))
import make_ship_registry as registry_tool  # noqa: E402
import make_test_map as m  # noqa: E402
import stage_skate as skate  # noqa: E402  (reads the achievement tables the client uses today)

lib = m.lib
SQL_FILE = HERE.parent / 'data/sql/db-world/esteria_ascendant_spells.sql'
MASTERWORK_FILE = SQL_FILE.with_name('esteria_ascendant_masterwork.sql')
TABLE_FILE = MODULES.parents[1] / 'wowdecomp/Assets/Ascendant/ItemRandomProperties.dbc'
FIRST, LAST = 930000, 930099  # reserved for this module; src/AscendantMgr.h treats the whole range as its own
MASK = registry_tool.NAME_MASK
MINUS_ONE = 0xFFFFFFFF

# Spell.dbc 3.3.5 field indices
DISPEL, MECHANIC, ATTR, ATTR_EX, ATTR_EX3, ATTR_EX4, CAST_TIME, DURATION, RANGE = 2, 3, 4, 5, 7, 8, 28, 40, 46
STACKS = 49
EQUIPPED_CLASS, EFFECT, DIE, BASE_POINTS, TARGET_A, AURA, PERIOD, MISC = 68, 71, 74, 80, 86, 95, 98, 110
CLASS_MASK, ICON, NAME, RANK, DESCRIPTION, TOOLTIP, FAMILY, SCHOOL = 122, 133, 136, 153, 170, 187, 208, 225

HIDDEN_PASSIVE = 0x1D0          # as Hawk Eye: passive, hidden, ability; never sent to the client
ABILITY = 0x10
NO_THREAT = 0x400               # ATTR1: the hit that caused it already made the threat
FIXED = 0x20000000 | 0x10000    # ATTR3: ignore caster modifiers, cannot trigger procs
PER_CASTER = 0x80               # ATTR3: every caster keeps an aura of their own on the target
FIXED_TAKEN = 0x100             # ATTR4: ignore damage taken modifiers (already in the hit it copies)
SELF, ENEMY = 1, 6
SELF_RANGE, ANYWHERE = 1, 13
APPLY_AURA, SCHOOL_DAMAGE = 6, 2

# id: name, donor for the icon, fields, tooltip
SPELLS = {
    930000: ('Ascendant Bleed', 772, {MECHANIC: 15, DURATION: 32, RANGE: ANYWHERE, EFFECT: APPLY_AURA, TARGET_A: ENEMY,
                                   AURA: 3, PERIOD: 2000}, 'Bleeding.'),
    930001: ('Ascendant Sunder', 58567, {DURATION: 1, RANGE: ANYWHERE, EFFECT: APPLY_AURA, TARGET_A: ENEMY, AURA: 101,
                                 MISC: 1, BASE_POINTS: MINUS_ONE - 1}, 'Armor decreased.'),
    930002: ('Ascendant Strike', 16511, {RANGE: ANYWHERE, EFFECT: SCHOOL_DAMAGE, TARGET_A: ENEMY}, ''),
    930003: ('Ascendant Execute', 5308, {RANGE: ANYWHERE, EFFECT: SCHOOL_DAMAGE, TARGET_A: ENEMY}, ''),
    930004: ('Ascendant Tempo', 13877, {DURATION: 31, RANGE: SELF_RANGE, EFFECT: APPLY_AURA, TARGET_A: SELF, AURA: 138},
             'Attack speed increased.'),
    930005: ('Crippled', 1715, {MECHANIC: 11, DURATION: 35, RANGE: ANYWHERE, EFFECT: APPLY_AURA, TARGET_A: ENEMY,
                                AURA: 33, BASE_POINTS: MINUS_ONE - 1}, 'Movement speed reduced.'),
    930006: ('Ascendant Stance', 14251, {ATTR: HIDDEN_PASSIVE, DURATION: 21, RANGE: SELF_RANGE, EFFECT: APPLY_AURA,
                                       TARGET_A: SELF, AURA: 4}, ''),
    930007: ('Eagle Eye', 19498, {ATTR: HIDDEN_PASSIVE, DURATION: 21, RANGE: SELF_RANGE, EFFECT: APPLY_AURA,
                                  TARGET_A: SELF, AURA: 107, MISC: 5, FAMILY: 9, CLASS_MASK: 0x7FA01,
                                  CLASS_MASK + 1: 0x88801081, CLASS_MASK + 2: 0x401}, ''),
    930008: ('Momentum', 12328, {STACKS: 5, DURATION: 31, RANGE: SELF_RANGE, EFFECT: APPLY_AURA, TARGET_A: SELF,
                                 AURA: 4}, 'Damage with two-handed swords increased.'),
    930009: ('Ascendant Guard', 2565, {DURATION: 32, RANGE: SELF_RANGE, EFFECT: APPLY_AURA, TARGET_A: SELF, AURA: 4},
             'Damage taken from creatures reduced.'),
    930010: ('Weakened', 1160, {ATTR_EX3: FIXED | PER_CASTER, DURATION: 1, RANGE: ANYWHERE, EFFECT: APPLY_AURA,
                                TARGET_A: ENEMY, AURA: 4}, 'Deals less damage to the caster.'),
    930011: ('Venomed Edge', 2818, {DISPEL: 4, DURATION: 32, RANGE: ANYWHERE, EFFECT: APPLY_AURA, TARGET_A: ENEMY,
                                    AURA: 3, PERIOD: 1000, SCHOOL: 8}, 'Poisoned.'),
    930012: ('Aftershock', 7922, {MECHANIC: 12, DURATION: 39, RANGE: ANYWHERE, EFFECT: APPLY_AURA, TARGET_A: ENEMY,
                                  AURA: 12}, 'Stunned.'),
    930013: ('Ascendant Disarm', 676, {MECHANIC: 3, DURATION: 35, RANGE: ANYWHERE, EFFECT: APPLY_AURA,
                                       TARGET_A: ENEMY, AURA: 67}, 'Disarmed.'),
    930014: ('Pinning Bolt', 19185, {MECHANIC: 7, DURATION: 35, RANGE: ANYWHERE, EFFECT: APPLY_AURA, TARGET_A: ENEMY,
                                     AURA: 26}, 'Rooted.'),
    930015: ('Ascendant Speed', 2983, {DURATION: 35, RANGE: SELF_RANGE, EFFECT: APPLY_AURA, TARGET_A: SELF, AURA: 31},
             'Movement speed increased.'),
    930016: ('Ascendant Focus', 12043, {DURATION: 31, RANGE: SELF_RANGE, EFFECT: APPLY_AURA, TARGET_A: SELF, AURA: 79,
                                        MISC: 126}, 'Spell damage increased.'),
    930017: ('Ascendant Ward', 17, {DURATION: 1, RANGE: SELF_RANGE, EFFECT: APPLY_AURA, TARGET_A: SELF, AURA: 69,
                                    MISC: 127}, 'Absorbs damage.'),
    930018: ('Fleet Hand', 2983, {ATTR: HIDDEN_PASSIVE, DURATION: 21, RANGE: SELF_RANGE, EFFECT: APPLY_AURA,
                                  TARGET_A: SELF, AURA: 129}, ''),
    930019: ('Ascendant Steadiness', 12043, {ATTR: HIDDEN_PASSIVE, DURATION: 21, RANGE: SELF_RANGE,
                                             EFFECT: APPLY_AURA, TARGET_A: SELF, AURA: 149, MISC: 127}, ''),
    930020: ('Shield Mastery', 2565, {ATTR: HIDDEN_PASSIVE, DURATION: 21, RANGE: SELF_RANGE, EFFECT: APPLY_AURA,
                                      TARGET_A: SELF, AURA: 150}, ''),
    # The mounts module's: safe fall and swim speed, water walking, water breathing
    930021: ('Ascendant Saddle', 130, {ATTR: HIDDEN_PASSIVE, DURATION: 21, RANGE: SELF_RANGE, EFFECT: APPLY_AURA,
                                       EFFECT + 1: APPLY_AURA, TARGET_A: SELF, TARGET_A + 1: SELF, DIE + 1: 1,
                                       AURA: 144, AURA + 1: 58}, ''),
    930022: ('Water Strider', 546, {ATTR: HIDDEN_PASSIVE, DURATION: 21, RANGE: SELF_RANGE, EFFECT: APPLY_AURA,
                                    TARGET_A: SELF, AURA: 104}, ''),
    930023: ('Deep Breath', 131, {ATTR: HIDDEN_PASSIVE, DURATION: 21, RANGE: SELF_RANGE, EFFECT: APPLY_AURA,
                                  TARGET_A: SELF, AURA: 82}, ''),
}


def spell_rows(db: lib.Dbc, donors: lib.Dbc) -> list[list[int]]:
    rows = []
    for spell, (name, donor, fields, tooltip) in SPELLS.items():
        row = [0] * db.fields
        row[0], row[ATTR], row[ATTR_EX], row[ATTR_EX3], row[ATTR_EX4] = spell, ABILITY, NO_THREAT, FIXED, FIXED_TAKEN
        row[CAST_TIME], row[EQUIPPED_CLASS], row[SCHOOL], row[DIE] = 1, MINUS_ONE, 1, 1
        row[ICON] = donors.get(donor)[ICON]
        for field, value in fields.items():
            row[field] = value
        for field, text in ((NAME, name), (RANK, ''), (DESCRIPTION, ''), (TOOLTIP, tooltip)):
            lib.set_loc(db, row, field, text, MASK)
        rows.append(row)
    return rows


def server_sql() -> str:
    db = m.server_dbc('Spell')
    taken = [i for i in db.ids() if FIRST <= i <= LAST]
    if taken:
        raise SystemExit(f'server Spell.dbc already uses {taken}')
    cols = m.db_columns('spell_dbc')
    out = ['-- Spells behind Ascendant weapon effects (generated by tools/stage_ascendant.py sql). World DB.\n']
    out += [m.insert_sql('spell_dbc', cols, db, row) for row in spell_rows(db, db)]
    out = [text.replace(str(0x88801081 - 2**32), str(0x88801081)) for text in out]  # the mask column is unsigned
    out.append("""
DELETE FROM `spell_script_names` WHERE `spell_id` = 930006;
INSERT INTO `spell_script_names` (`spell_id`, `ScriptName`) VALUES
(930006, 'aura_ascendant_stance');

-- dodged (0x10), parried (0x20) and blocked (0x40) melee swings and abilities; the script holds the cooldowns
DELETE FROM `spell_proc` WHERE `SpellId` = 930006;
INSERT INTO `spell_proc` (`SpellId`, `ProcFlags`, `SpellTypeMask`, `SpellPhaseMask`, `HitMask`, `Chance`) VALUES
(930006, 0x28, 0x7, 0x2, 0x70, 100);
""")
    return ''.join(out)


# Masterwork: one ItemRandomProperties row per stat and amount, each pointing at a "+N Stat" enchantment the game has.
PROPERTY_FIRST, PROPERTY_LAST = 2200, 2699      # free in both tables; the server keeps the id in 16 bits
PROPERTY_NAME = '(Masterwork)'                  # the client puts it behind the item's name
# ItemModType: agility, strength, intellect, spirit, stamina, defense, dodge, parry, block, hit, crit, haste, expertise,
# attack power, mana per 5 seconds, armor penetration, spell power
STATS = (3, 4, 5, 6, 7, 12, 13, 14, 15, 31, 32, 36, 37, 38, 43, 44, 45)
HIGHEST = {38: 80, 45: 45}                      # 5% of the richest crafted item (736 points), other stats below


def masterwork_rows(enchants: lib.Dbc, known: set[int]) -> list[tuple[int, int, int, int]]:
    """(property, stat, amount, enchantment); known = enchantments the client has as well."""
    found = {}
    for r in sorted(enchants.rows):
        text, amount, stat = enchants.text(r[14]), r[5], r[11]
        # one effect, type 5 = stat, and a text that says just that
        if (r[2] == 5 and not r[3] and not r[4] and stat in STATS and 0 < amount <= HIGHEST.get(stat, 40)
                and r[0] in known and text.startswith(f'+{amount} ') and ' and ' not in text):
            found.setdefault((stat, amount), r[0])
    rows = [(PROPERTY_FIRST + i, stat, amount, found[stat, amount]) for i, (stat, amount) in enumerate(sorted(found))]
    assert rows[-1][0] <= PROPERTY_LAST and {r[1] for r in rows} == set(STATS)
    return rows


def client_dbc(name: str) -> lib.Dbc:
    files = m.client_files()
    try:
        return m.client_dbc(files, name)
    finally:                        # an archive left open here cannot be replaced by install
        for _, handle in files.handles:
            lib.storm().dll.SFileCloseArchive(handle)


def masterworks() -> list[tuple[int, int, int, int]]:
    return masterwork_rows(m.server_dbc('SpellItemEnchantment'),
                           client_dbc('SpellItemEnchantment').ids())


def masterwork_sql() -> str:
    taken = [i for i in m.server_dbc('ItemRandomProperties').ids() if PROPERTY_FIRST <= i <= PROPERTY_LAST]
    if taken:
        raise SystemExit(f'server ItemRandomProperties.dbc already uses {taken}')
    rows = masterworks()
    langs = [name for name, kind in m.db_columns('itemrandomproperties_dbc') if name.startswith('Name_Lang_')
             and kind == 's' and name != 'Name_Lang_enUS']
    columns = ''.join(f', `{name}`' for name in langs)
    empty = ", ''" * len(langs)
    properties = ',\n'.join(f"({p}, '{PROPERTY_NAME}', {enchant}, '{PROPERTY_NAME}', {MASK}{empty})"
                            for p, _, _, enchant in rows)
    amounts = ',\n'.join(f'({p}, {stat}, {amount})' for p, stat, amount, _ in rows)
    return f"""-- Masterwork stat lines (generated by tools/stage_ascendant.py sql). World DB.

CREATE TABLE IF NOT EXISTS `ascendant_masterwork` (
    `property` SMALLINT UNSIGNED NOT NULL COMMENT 'ItemRandomProperties id',
    `stat`     TINYINT UNSIGNED NOT NULL COMMENT 'ItemModType',
    `amount`   SMALLINT UNSIGNED NOT NULL,
    PRIMARY KEY (`property`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

DELETE FROM `itemrandomproperties_dbc` WHERE `ID` BETWEEN {PROPERTY_FIRST} AND {PROPERTY_LAST};
INSERT INTO `itemrandomproperties_dbc`
    (`ID`, `Name`, `Enchantment_1`, `Name_Lang_enUS`, `Name_Lang_Mask`{columns}) VALUES
{properties};

DELETE FROM `ascendant_masterwork` WHERE `property` BETWEEN {PROPERTY_FIRST} AND {PROPERTY_LAST};
INSERT INTO `ascendant_masterwork` (`property`, `stat`, `amount`) VALUES
{amounts};
"""


def write_table() -> None:
    files = m.client_files()
    source = files.provider('DBFilesClient\\ItemRandomProperties.dbc')
    table = m.client_dbc(files, 'ItemRandomProperties')
    table.rows = [r for r in table.rows if not PROPERTY_FIRST <= r[0] <= PROPERTY_LAST]  # ours from an earlier pack
    rows = masterworks()
    for prop, _, _, enchant in rows:
        row = [0] * table.fields
        row[0], row[1], row[2] = prop, table.add_str(PROPERTY_NAME), enchant
        lib.set_loc(table, row, 7, PROPERTY_NAME, MASK)
        table.rows.append(row)
    blob = table.to_bytes()
    assert all(lib.Dbc(blob).get(r[0]) for r in rows), 'read-back failed'
    TABLE_FILE.parent.mkdir(parents=True, exist_ok=True)
    TABLE_FILE.write_bytes(blob)
    print(f'wrote {TABLE_FILE}: {len(rows)} Masterwork rows on top of {source}, {len(table.rows)} in all')


# ------------------------------------------------------------------------------------------------ recognition

SKILLS_FILE = SQL_FILE.with_name('esteria_ascendant.sql')
RECOGNITION_FILE = SQL_FILE.with_name('esteria_ascendant_recognition.sql')
ARCHIVE = 'Patch-' + 'Z' * 33 + 'EsteriaAscendant.MPQ'
CATEGORY, CATEGORY_NAME, CATEGORY_ORDER = 15303, 'Ascendant Skills', 14
FIVE, BEYOND = 9782, 9783       # AscendantMgr.h; the skills' own achievements are in ascendant_skill
TITLE_ID, TITLE_BIT = 184, 149  # up to 216 and 181; the client has room for bits up to 191
TITLES = {                      # skill id: title for level 100
    44: '%s the Headsman', 172: '%s the Reaver', 43: 'Blademaster %s', 55: 'Warblade %s', 54: '%s the Bonebreaker',
    160: '%s the Earthshaker', 173: '%s the Cutthroat', 473: '%s the Brawler', 162: '%s the Iron Fist',
    229: 'Halberdier %s', 136: 'Runestaff %s', 45: '%s the Deadeye', 226: 'Arbalest %s', 46: 'Sharpshooter %s',
    176: '%s of a Thousand Knives', 228: 'Wandmaster %s', 433: '%s the Bulwark', 186: '%s the Deep Delver',
    182: '%s the Greenthumb', 393: '%s the Trapper', 356: '%s of the Deep Waters', 633: '%s the Lockbreaker',
    171: '%s the Transmuter', 164: 'Forgemaster %s', 333: '%s the Runeweaver', 202: 'Master Tinker %s',
    773: '%s the Illuminator', 755: '%s the Gemwright', 165: '%s the Hidebinder', 197: '%s the Threadweaver',
    185: '%s the Feastmaster', 129: '%s the Field Medic', 762: '%s the Windrider',
}
NO_SPELL_ICON = {'INV_Weapon_Hand_01': 'INV_Gauntlets_04'}      # achievements can only show what SpellIcon.dbc has

GLOW, GLOW_NAME, GLOW_VISUAL = 9301, 'Ascendant Legend', 102    # YellowGlow_High

# item: name, icon display, quality, what one of is inside. Nothing a player may only carry one of in the common one.
CACHES = {
    930000: ('Ascendant Cache', 16028, 3, 'Holds one toy, tabard or companion.',
             (23713, 32542, 32566, 32588, 33079, 33219, 33223, 34480, 34493, 34499, 35227, 35275, 38050, 38301, 38309,
              38310, 38311, 38312, 38313, 38314, 38578, 45037, 45047, 49287, 49703, 49704, 54212, 54452)),
    930001: ('Legendary Ascendant Cache', 9632, 5, 'Holds one rare mount.', (49282, 49286, 49290, 54068, 54069)),
}


def skills() -> list[tuple[int, str, str, int]]:
    """(skill, name, icon, achievement), by achievement"""
    rows = re.findall(r"^\((\d+), [0-3], \d+, \d+, '(.*?)', '(\w+)', (\d+)\)",
                      SKILLS_FILE.read_text(encoding='utf-8'), re.M)
    out = sorted(((int(s), name, icon, int(a)) for s, name, icon, a in rows), key=lambda r: r[3])
    assert {r[0] for r in out} == set(TITLES) and len({r[3] for r in out} | {FIVE, BEYOND}) == len(TITLES) + 2
    return out


def title_rows(db: lib.Dbc) -> list[list[int]]:
    rows = []
    for i, (skill, *_) in enumerate(skills()):
        r = [0] * 37
        r[0], r[36] = TITLE_ID + i, TITLE_BIT + i
        lib.set_loc(db, r, 2, TITLES[skill], MASK)
        lib.set_loc(db, r, 19, TITLES[skill], MASK)
        rows.append(r)
    return rows


def achievement_rows(db: lib.Dbc, icons: dict[str, int]) -> list[list[int]]:
    wanted = [(a, f'Master of {name}', f'Reach Ascendant level 100 in {name}.', 25, icon,
               'Title Reward: ' + TITLES[skill].replace('%s', '').strip(' ,')) for skill, name, icon, a in skills()]
    wanted.append((FIVE, 'Many Paths', 'Reach Ascendant level 100 in five skills.', 50, 'INV_Misc_Book_11', ''))
    wanted.append((BEYOND, 'Beyond Mastery', 'Reach Ascendant level 250 in one skill.', 50, 'Spell_Holy_SealOfMight',
                   ''))
    rows = []
    for order, (aid, title, text, points, icon, reward) in enumerate(wanted, 1):
        r = [0] * 62
        r[0], r[1], r[2] = aid, MINUS_ONE, MINUS_ONE
        lib.set_loc(db, r, 4, title, MASK)
        lib.set_loc(db, r, 21, text, MASK)
        r[38], r[39], r[40], r[42] = CATEGORY, points, order, icons[NO_SPELL_ICON.get(icon, icon).lower()]
        lib.set_loc(db, r, 43, reward, MASK)
        rows.append(r)
    return rows


def category_row(db: lib.Dbc) -> list[int]:
    r = [0] * 20
    r[0], r[1], r[19] = CATEGORY, MINUS_ONE, CATEGORY_ORDER
    lib.set_loc(db, r, 2, CATEGORY_NAME, MASK)
    return r


def spell_icons() -> dict[str, int]:
    table = client_dbc('SpellIcon')
    return {table.text(r[1]).split('\\')[-1].lower(): r[0] for r in table.rows}


def recognition_sql() -> str:
    out = ['-- Ascendant achievements, titles and caches (generated by tools/stage_ascendant.py sql). World DB.\n']
    for name, build in (('Achievement_Category', lambda db: [category_row(db)]),
                        ('Achievement', lambda db: achievement_rows(db, spell_icons())), ('CharTitles', title_rows)):
        db = m.server_dbc(name)
        rows = skate.with_ours(db, build(db), name).rows[-len(build(db)):]
        table = name.lower() + '_dbc'
        out += [m.insert_sql(table, m.db_columns(table), db, r) for r in rows]
    first = skills()[0][3]
    rewards = ',\n'.join(f"({a}, {TITLE_ID + i}, {TITLE_ID + i}, 0, 0, '', '', 0)"
                         for i, (_, _, _, a) in enumerate(skills()))
    out.append(f'DELETE FROM `achievement_reward` WHERE `ID` BETWEEN {first} AND {skills()[-1][3]};\n'
               'INSERT INTO `achievement_reward` (`ID`, `TitleA`, `TitleH`, `ItemID`, `Sender`, `Subject`, `Body`, '
               f'`MailTemplateID`) VALUES\n{rewards};\n')
    ids = ', '.join(map(str, CACHES))
    items = ',\n'.join(f"({i}, 15, 0, -1, '{name}', {display}, {quality}, 4, 0, -1, -1, 1, 1, 1, '{text}')"
                       for i, (name, display, quality, text, _) in CACHES.items())
    out.append(f'DELETE FROM `item_template` WHERE `entry` IN ({ids});\n'
               'INSERT INTO `item_template` (`entry`, `class`, `subclass`, `SoundOverrideSubclass`, `name`, '
               '`displayid`, `Quality`, `Flags`, '
               '`InventoryType`, `AllowableClass`, `AllowableRace`, `ItemLevel`, `stackable`, '
               f'`bonding`, `description`) VALUES\n{items};\n')
    loot = ',\n'.join(f'({i}, {item}, 0, 0, 0, 1, 1, 1, 1)' for i, c in CACHES.items() for item in c[4])
    out.append(f'DELETE FROM `item_loot_template` WHERE `Entry` IN ({ids});\n'
               'INSERT INTO `item_loot_template` (`Entry`, `Item`, `Reference`, `Chance`, `QuestRequired`, `LootMode`, '
               f'`GroupId`, `MinCount`, `MaxCount`) VALUES\n{loot};\n')
    return ''.join(out)


def glow_row(db: lib.Dbc) -> list[int]:
    r = [0] * 38
    r[0], r[31] = GLOW, GLOW_VISUAL
    lib.set_loc(db, r, 14, GLOW_NAME, MASK)
    return r


def client_archive() -> dict[str, bytes]:
    skate.ARCHIVE = ARCHIVE         # leaves an earlier one of ours out of the search
    live = skate.client_tables()
    tables = {name: table for name, (_, table) in live.items()}
    print(f"achievements from {live['Achievement.dbc'][0]}")
    ours = {'Achievement': achievement_rows(tables['Achievement.dbc'], spell_icons()),
            'Achievement_Category': [category_row(tables['Achievement_Category.dbc'])],
            'CharTitles': title_rows(tables['CharTitles.dbc'])}
    return {f'DBFilesClient\\{name}.dbc': skate.with_ours(tables[f'{name}.dbc'], rows, name).to_bytes()
            for name, rows in ours.items()}


def build_client():
    registry, config = registry_tool.current_registry()
    table = lib.Dbc((registry / 'spell.dbc').read_bytes())
    table.rows = [r for r in table.rows if not FIRST <= r[0] <= LAST]  # ours from an earlier install
    base = client_dbc('Spell')
    if any(FIRST <= i <= LAST for i in base.ids()):
        raise SystemExit('client Spell.dbc already uses our ids')
    table.rows.extend(spell_rows(table, base))
    items = lib.Dbc((registry / 'item.dbc').read_bytes())
    items.rows = [r for r in items.rows if r[0] not in CACHES]
    items.rows.extend([i, 15, 0, MINUS_ONE, 1, cache[1], 0, 0] for i, cache in CACHES.items())
    enchants = lib.Dbc((registry / 'spellitemenchantment.dbc').read_bytes())
    enchants.rows = [r for r in enchants.rows if r[0] != GLOW]
    enchants.rows.append(glow_row(enchants))
    if set(CACHES) & client_dbc('Item').ids() or GLOW in client_dbc('SpellItemEnchantment').ids():
        raise SystemExit('client Item.dbc or SpellItemEnchantment.dbc already uses our ids')
    blobs = {'spell.dbc': table.to_bytes(), 'item.dbc': items.to_bytes(),
             'spellitemenchantment.dbc': enchants.to_bytes()}
    check = {name: lib.Dbc(blob) for name, blob in blobs.items()}
    assert all(check['spell.dbc'].get(i) for i in SPELLS) and all(check['item.dbc'].get(i) for i in CACHES) \
        and check['spellitemenchantment.dbc'].get(GLOW), 'read-back failed'
    revision = 'ascendant-' + hashlib.sha256(b''.join(blobs.values())).hexdigest()[:12]
    archive = client_archive()
    print(f'registry {registry.name} -> {revision}: {len(SPELLS)} spells, {len(CACHES)} items and the glow; '
          f'{ARCHIVE}: {len(TITLES) + 2} achievements, {len(TITLES)} titles')
    return registry, config, blobs, archive, revision


def install(registry, config, blobs, archive, revision) -> None:
    running = subprocess.run(['tasklist'], capture_output=True, text=True).stdout.lower()
    if 'wow.exe' in running or 'wowclient' in running:
        raise SystemExit('Close WoW first: the client holds its registry open.')
    backup = m.CLIENT_DATA.parent / '_backups' / f'ascendant-data-{time.strftime("%Y%m%d-%H%M%S")}'
    backup.mkdir(parents=True)
    shutil.copy2(registry_tool.INI, backup / 'RetailCasc.ini')
    path = m.CLIENT_DATA / ARCHIVE
    if path.exists():
        shutil.copy2(path, backup / ARCHIVE)
        path.unlink()               # ours: rebuilt from what lies underneath
    lib.storm().create_archive(path, archive)
    handle = lib.open_ro(path)
    assert all(lib.storm().read(handle, name) == data for name, data in archive.items()), 'archive read-back failed'
    target = registry_tool.RETAIL / 'Registries' / revision
    if not target.exists():
        shutil.copytree(registry, target)
        for name, blob in blobs.items():
            (target / name).write_bytes(blob)
    lines = [f'tables=Registries/{revision}' if line.startswith('tables=') else line for line in config.splitlines()]
    registry_tool.INI.write_bytes(('\r\n'.join(lines) + '\r\n').encode('utf-8'))  # the client's ini is CRLF
    print(f'installed {ARCHIVE} and registry {revision} (was {registry.name}); backup in {backup}')


def main() -> None:
    if len(sys.argv) != 2 or sys.argv[1] not in ('sql', 'table', 'plan', 'install'):
        raise SystemExit(__doc__)
    if sys.argv[1] == 'sql':
        SQL_FILE.write_text(server_sql(), encoding='utf-8', newline='\n')
        MASTERWORK_FILE.write_text(masterwork_sql(), encoding='utf-8', newline='\n')
        RECOGNITION_FILE.write_text(recognition_sql(), encoding='utf-8', newline='\n')
        print(f'wrote {SQL_FILE}, {MASTERWORK_FILE.name} and {RECOGNITION_FILE.name}')
        return
    if sys.argv[1] == 'table':
        write_table()
        return
    built = build_client()
    if sys.argv[1] == 'install':
        install(*built)


if __name__ == '__main__':
    main()
