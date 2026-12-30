"""The new tameable kinds, their Tame and Lore abilities, and the Pet Codex: world SQL, the addon's catalogue and the
client's tables.

  python tools/build_pets.py sql      # writes data/sql/db-world/esteria_pet_*.sql and the addon's codex_data.lua
  python tools/build_pets.py crates   # writes only the Pet Bank and Pet Crate part, esteria_pet_zz_crates.sql
  python tools/build_pets.py plan     # builds the client's rows in memory and says what install would add
  python tools/build_pets.py install  # WoW closed: a registry overlay revision with the spells and the crate item, and
                                      # Patch-<34 Z>EsteriaPets.MPQ with the pet families, the achievements and its icon

Needs ESTERIA_CLIENT, like the other modules' tools. Reads the live world database unless ESTERIA_PETS_DB names another
as container/database. Which looks can be tamed is LOOKS below, picked by hand; everything else follows from it.

The archive holds the client's whole CreatureFamily, Achievement, Achievement_Category and CharTitles tables plus ours,
and sorts above Ascendant's, Battlemon's, Skate's and Sailing's. To reinstall one of those, delete ours first and run
this install again after it. Undo install: delete the archive and copy the RetailCasc.ini backup it prints back.
"""

from __future__ import annotations

import collections
import functools
import hashlib
import os
import re
import shutil
import struct
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
MODULES = HERE.parents[1]
for tool in ('mod-seamless-ocean', 'mod-battlemon', 'mod-esteria-skate'):
    sys.path.insert(0, str(MODULES / tool / 'tools'))
sys.path += [str(MODULES / 'mod-seasonpass/tools'), str(MODULES.parent / 'tools')]
import dream_path as dp  # noqa: E402
import make_ship_registry as registry_tool  # noqa: E402
import make_test_map as m  # noqa: E402
import stage_skate as skate  # noqa: E402  (reads the achievement tables the client uses today)

lib = m.lib
m.server_dbc = functools.cache(m.server_dbc)   # Spell.dbc alone is 53 MB
m.DB_CONTAINER, m.WORLD_DB = os.environ.get('ESTERIA_PETS_DB', f'{m.DB_CONTAINER}/{m.WORLD_DB}').split('/')
SQL = HERE.parent / 'data/sql/db-world'
ADDON = MODULES.parents[1] / 'wowdecomp/Addons/EsteriaPets/codex_data.lua'
ARCHIVE = 'Patch-' + 'Z' * 34 + 'EsteriaPets.MPQ'
MASK, MINUS_ONE = registry_tool.NAME_MASK, 0xFFFFFFFF
BEAST = 1

# Keep in step with src/PetRules.h. name: (creature type, first spell id, icon). The spells are Tame, its hidden second
# half (as 1515 and 13481) and Lore.
KINDS = {
    'Dragon': (2, 930200, 'INV_Misc_Head_Dragon_Red'),
    'Dragonkin': (2, 930210, 'INV_Misc_Head_Dragon_Bronze'),
    'Elemental': (4, 930220, 'Spell_Fire_Elemental_Totem'),
    'Undead': (6, 930230, 'Spell_Shadow_RaiseDead'),
    'Demon': (3, 930240, 'Spell_Shadow_SummonFelHunter'),
    'Mechanical': (9, 930250, 'INV_Gizmo_02'),
}
PLURAL = {'Dragon': 'dragon', 'Dragonkin': 'dragonkin', 'Elemental': 'elemental', 'Undead': 'undead creature',
          'Demon': 'demon', 'Mechanical': 'machine'}
BONUSES = 930290, 930291        # the hidden passives behind individual values and training; the client never sees them
SHARED_POWER, SHARED_PERCENT = 930292, 55     # on both pets while two are out: each deals and withstands this much
PET_BANK, UNBOX = 930293, 930294
FIRST, LAST = 930200, 930299
CRATE = 3450300                 # keep in step with ITEM_PET_CRATE in the core's PetDefines.h; also its display's id
CRATE_ART = {CRATE: HERE / 'art/pet-crate.webp'}
ITEM_MISC, PET_ITEM = 15, 2         # item class and subclass

FERAL, MEAT_FISH, ANYTHING = 1, 3, 63
# family id: name, kind, donor family (abilities, talent tree, talents), icon, food, scale at level 1 and 60
FAMILIES = {
    60: ('Dragon', 'Dragon', 30, 'INV_Misc_Head_Dragon_Red', MEAT_FISH, .35, .6),             # Fire Breath, Cunning
    61: ('Dragonkin', 'Dragonkin', 11, 'INV_Misc_Head_Dragon_Bronze', MEAT_FISH, .6, .8),     # Savage Rend, Ferocity
    62: ('Fire Elemental', 'Elemental', 45, 'Spell_Fire_Fire', ANYTHING, .5, .75),            # Lava Breath, Ferocity
    63: ('Water Elemental', 'Elemental', 38, 'Spell_Frost_SummonWaterElemental', ANYTHING, .5, .75),  # Froststorm
    64: ('Earth Elemental', 'Elemental', 9, 'Spell_Nature_EarthElemental_Totem', ANYTHING, .5, .75),  # Pummel, Tenacity
    65: ('Air Elemental', 'Elemental', 27, 'Spell_Nature_Cyclone', ANYTHING, .5, .75),       # Lightning Breath, Cunning
    66: ('Plant', 'Elemental', 8, 'Spell_Nature_ResistNature', ANYTHING, .5, .75),            # Pin, Tenacity
    67: ('Arcane Elemental', 'Elemental', 34, 'Spell_Arcane_Arcane04', ANYTHING, .5, .75),    # Nether Shock, Cunning
    68: ('Undead', 'Undead', 25, 'Spell_Shadow_RaiseDead', MEAT_FISH, .6, .85),               # Tendon Rip, Ferocity
    69: ('Spirit', 'Undead', 7, 'Spell_Shadow_Haunting', ANYTHING, .7, .9),                   # Demoralizing Screech
    70: ('Demon', 'Demon', 31, 'Spell_Shadow_SummonFelHunter', MEAT_FISH, .55, .8),           # Ravage, Cunning
    71: ('Machine', 'Mechanical', 5, 'INV_Gizmo_02', ANYTHING, .5, .8),                       # Gore, Tenacity
}

# Model files that make good pets: no people, ships, turrets, scenery or colossi. The retail continents' models are
# numbered instead of named.
LOOKS = {
    60: """drake dragonwhelp faeriedragon northrenddragon protodragon netherdragon northrenddrake netherdrakeoutland
        dragonwhelpoutland 4278602 3947971 1280971 4423740 1109072 4416923 1108725 1044156 4509877 4496325 577443
        1313657 4227968 4492522 587703 4281540""",
    61: """dragonspawncaster dragonspawnarmored dragonspawn dragonfootsoldier dragonspawnarmorednexus
        dragonspawnoverlord dragonspawngreater netherdrakonid dragonspawnoverlordnexus 4485357 4183015 4216711 4217881
        4252337 4226171 4236546""",
    62: 'fireelemental revenantfire 3952432 1025028 436878 2132887 531411 577387',
    63: """waterelemental revenantwater slimelesser 4226093 1031648 426123 3948746 410346 2198446 2735964 4327591
        2168127 390813 3457112""",
    64: """elementalearth golemstone revenantearth golemiron zuldrakgolem golemcannonstone golemcannoniron 4050827
        2101161 426122 999701 396354 1140964 1786375 1256350 405301 400775 1721658 576676 124957 791819 1859601""",
    65: 'airelemental revenantair wailingwindscreature 3946582 426121 1249243 4052268 4033880',
    66: """bogbeast ent lasher lasherorchid ancientprotector ancientprotectorcrystalsong fungalmonster sporecreature
        1722688 918944 586057 970453 970457 980871 1869518 124765 1365657 4559662 970147 253185 970143 1351442 2026821
        2404896 253184 874570 124753 4559664""",
    67: 'manafiend lessermanafiend manafiendgreen arcanegolem arcanegolembroken 977055 122957 4484262 4236958 977051',
    68: """ghoul fleshgolem skeletonnaked skeleton gargoyle northrendghoul northrendgeist superzombie
        northrendskeletonmale cryptfiend zombie skeletonmale zombiearm undeadicetroll zombiefiedvrykul skeletonmage
        bonegolem nerubianwarrior cryptlord nerubianspiderling nerubianpriest undead_eagle zombiefiedvrykulcaster
        nerubian flyingnerubian nerubiancaster undeadhorse undeadbeast northrendfrostwurm northrendundeaddrake
        northrendghoulspiked 1029309 1709992 405423 1699583 126300 1669236 1137922 124801 1109171 1137921 1132140""",
    69: 'banshee ghost shade wight coldwraith wolf_ghost 590978 123040 320622 1313539',
    70: """satyr felguard felhound succubus imp shivan darkhound grell doomguardoutland moargminion doomguard
        wrathguard impoutland beholder infernal felboar moarg1 moarg2 moarg3 moarg4 moarg5 eyeofkilrog
        voidwalker_outland voidterror abyssal_outland felbeastshadowmoon voidcaller voidwraith voidwalker dreadlord
        fleshbeast 1127297 1115848 1098889 1247570 1100490 1240190 1108873 1098452 1108258 511081 1138592 1138493
        1255741 1255735 1138562 1133999 123071 1252113 1245325 904970 960662 1119637 126521 124802 513909 1245247
        1303191 514819 125869""",
    71: """gnomebot golemharvest golemiron golemstone gnomespidertank02 gnomespidertank clockworkgnome
        clockworkgnome_d goblinshredder gnomebombot gnomemechastrider gnomealertbot arcanegolem arcanegolembroken
        felgolem 1124496 1000727 2621133 2618874 1022442 1338909 876971 122953 1934028 2622502 2565090 893080 1794798
        2490776""",
}
TALLEST = 5.0                   # yards, as a full-grown pet

# Milestones: species recorded -> achievement id, title, icon, points, item in the mail
CATEGORY, CATEGORY_NAME, CATEGORY_ORDER = 15304, 'Pet Codex', 15
MILESTONES = [
    (10, 9790, 'First Pages', 'INV_Misc_Book_09', 10, 0),
    (25, 9791, 'Field Researcher', 'INV_Misc_Book_11', 10, 44984),      # Ammen Vale Lashling
    (50, 9792, 'Naturalist', 'INV_Misc_Book_07', 20, 43349),            # Tabard of Brute Force
    (100, 9793, 'Creature Scholar', 'INV_Misc_Book_08', 25, 49362),     # Onyxian Whelpling
    (200, 9794, 'Keeper of the Codex', 'INV_Misc_Book_06', 50, 44178),  # Reins of the Albino Drake
]

# Spell.dbc 3.3.5 field indices
ATTR, TARGETS, TARGET_TYPE, CAST_TIME, COOLDOWN, DURATION, RANGE, EQUIPPED_CLASS = 4, 16, 17, 28, 29, 40, 46, 68
EFFECT, DIE, BASE_POINTS, TARGET_A, AURA, MISC, TRIGGER = 71, 74, 80, 86, 95, 110, 116
VISUAL, ICON, NAME, RANK, DESCRIPTION, TOOLTIP, FAMILY, SCHOOL = 131, 133, 136, 153, 170, 187, 208, 225


# ------------------------------------------------------------------------------------------------------ reading

def query(sql: str) -> list[list[str]]:
    out = subprocess.run(['docker', 'exec', '-i', m.DB_CONTAINER, 'sh', '-c',
                          f'mysql -uroot -p"$MYSQL_ROOT_PASSWORD" -N --default-character-set=utf8mb4 {m.WORLD_DB}'],
                         input=sql.encode(), capture_output=True, check=True).stdout.decode('utf-8')
    return [line.split('\t') for line in out.splitlines()]


def look_name(path: str) -> str:
    return re.split(r'[\\/]', path.lower())[-1].rsplit('.', 1)[0]


class Looks:
    """display id -> (model id, look, height in yards); the database's rows win over the server's DBC files."""

    def __init__(self):
        info, data = m.server_dbc('CreatureDisplayInfo'), m.server_dbc('CreatureModelData')
        models = {r[0]: (look_name(data.text(r[2])), lib.u2f(r[4]) * lib.u2f(r[15])) for r in data.rows}
        shown = {r[0]: (r[1], lib.u2f(r[4])) for r in info.rows}
        for i, path, scale, height in query('SELECT ID, ModelName, ModelScale, CollisionHeight '
                                            'FROM creaturemodeldata_dbc'):
            models[int(i)] = look_name(path), float(scale) * float(height)
        for i, model, scale in query('SELECT ID, ModelID, CreatureModelScale FROM creaturedisplayinfo_dbc'):
            shown[int(i)] = int(model), float(scale)
        first: dict[str, int] = {}
        for model in sorted(models):
            first.setdefault(models[model][0], model)
        self.displays = {d: (first[models[model][0]], models[model][0], models[model][1] * scale)
                         for d, (model, scale) in shown.items() if model in models}


class Creature:
    def __init__(self, row: list[str]):
        self.name = row[1]
        (self.entry, self.type, self.family, self.flags, self.rank, self.low, self.high, self.display, self.spawns,
         self.faction, self.plain, *self.heroic) = (int(row[0]), *map(int, row[2:]))


def creatures() -> list[Creature]:
    """Every spawned creature of a tameable kind. plain: nobody's quest giver, vendor, script or vehicle."""
    return [Creature(r) for r in query("""
SELECT t.entry, t.name, t.type, t.family, t.type_flags, t.`rank`, t.minlevel, t.maxlevel, m.CreatureDisplayID, s.n,
    t.faction, t.npcflag = 0 AND t.ScriptName = '' AND t.VehicleId = 0 AND COALESCE(t.subname, '') = ''
    AND (t.flags_extra & 0x82) = 0 AND (t.unit_flags & 0x02000302) = 0
    AND NOT EXISTS (SELECT 1 FROM creature_queststarter q WHERE q.id = t.entry)
    AND NOT EXISTS (SELECT 1 FROM creature_questender q WHERE q.id = t.entry),
    t.difficulty_entry_1, t.difficulty_entry_2, t.difficulty_entry_3
FROM creature_template t
JOIN (SELECT id, COUNT(*) n FROM creature GROUP BY id) s ON s.id = t.entry
JOIN creature_template_model m ON m.CreatureID = t.entry AND m.Idx = 0
WHERE t.type IN (1, 2, 3, 4, 6, 9) ORDER BY t.entry""")]


def friendly_factions() -> set[int]:
    """Faction templates no player can attack: they like all players, or both the Alliance and the Horde."""
    return {r[0] for r in m.server_dbc('FactionTemplate').rows if r[4] & 1 or r[4] & 6 == 6}


def chosen() -> tuple[dict[int, int], dict[int, list[Creature]], dict[int, str]]:
    """New families by entry, creatures by species, and the skipped looks for the report.

    A species is a family and a look, whatever the skin: family * 10,000,000 + the look's lowest CreatureModelData id,
    so it stays the same as long as the family and the model do."""
    looks, friends = Looks(), friendly_factions()
    kind_type = {f: KINDS[row[1]][0] for f, row in FAMILIES.items()}
    wanted = {(kind_type[f], look): f for f, names in LOOKS.items() for look in names.split()}
    family_of, species, skipped = {}, collections.defaultdict(list), {}
    for c in creatures():
        model, look, height = looks.displays.get(c.display, (0, '', 0.0))
        if not model:
            continue
        if c.type == BEAST:
            family = c.family if c.family and c.flags & 1 else 0
        else:
            family = wanted.get((c.type, look), 0)
            # Those with a family already are mostly the warlock's own pets. Someone unique is a character, not a
            # species, unless it is a rare.
            if (0 < c.family < min(FAMILIES) or not c.plain or c.rank == 3 or c.faction in friends
                    or (c.spawns < 2 and c.rank not in (2, 4))):
                family = 0
            elif family and height * FAMILIES[family][6] > TALLEST:
                skipped[c.entry] = f'{c.name} ({look}, {height:.0f} yards)'
                family = 0
            if family:
                family_of[c.entry] = family
        if family:
            assert model < 10_000_000
            species[family * 10_000_000 + model].append(c)
    return family_of, dict(sorted(species.items())), skipped


# -------------------------------------------------------------------------------------------------------- zones

GRID = 533.3333333


def zones(entries: set[int]) -> dict[int, collections.Counter]:
    """entry -> how many spawn in each zone, from the server's own terrain files."""
    spawns = [(int(e), int(mp), float(x), float(y)) for e, mp, x, y in query(
        'SELECT id, map, position_x, position_y FROM creature') if int(e) in entries]

    def tile(map_id: int, x: float, y: float) -> str:
        return f'{map_id:03d}{int(32 - x / GRID):02d}{int(32 - y / GRID):02d}'
    names = sorted({tile(mp, x, y) for _, mp, x, y in spawns})
    # The area ids sit in the first 600 bytes; missing files (dungeons without terrain) give nothing.
    script = '\n'.join(f'f={m.SERVER_DATA}/maps/{n}.map; [ -f $f ] && printf "%s" "@@{n}@@" && head -c 600 $f'
                       for n in names)
    blob = subprocess.run(['docker', 'exec', '-i', m.CONTAINER, 'sh', '-s'], input=(script + '\ntrue\n').encode(),
                          capture_output=True, check=True).stdout
    grids = {}
    parts = re.split(rb'@@(\d{7,9})@@', blob)[1:]
    for name, data in zip(parts[::2], parts[1::2]):
        offset = struct.unpack_from('<I', data, 12)[0]
        assert data[:4] == b'MAPS' and data[offset:offset + 4] == b'AREA', name
        flags, whole = struct.unpack_from('<HH', data, offset + 4)
        grids[name.decode()] = [whole] * 256 if flags & 1 else struct.unpack_from('<256H', data, offset + 8)
    assert set(grids) <= set(names)

    table = m.server_dbc('AreaTable')
    areas = {r[0]: (r[2], table.text(r[11])) for r in table.rows}
    areas.update({int(i): (int(parent), name) for i, parent, name in query(
        "SELECT ID, ParentAreaID, COALESCE(AreaName_Lang_enUS, '') FROM areatable_dbc")})
    map_table = m.server_dbc('Map')
    maps = {r[0]: map_table.text(r[5]) for r in map_table.rows}
    maps.update({int(i): name for i, name in query("SELECT ID, COALESCE(MapName_Lang_enUS, '') FROM map_dbc")})

    found = collections.defaultdict(collections.Counter)
    for entry, mp, x, y in spawns:
        grid, name = grids.get(tile(mp, x, y)), ''
        if grid:
            cell = grid[(int(16 * (32 - x / GRID)) & 15) * 16 + (int(16 * (32 - y / GRID)) & 15)]
            for _ in range(5):
                parent, name = areas.get(cell, (0, ''))
                if not parent:
                    break
                cell = parent
        found[entry][name or maps.get(mp, '')] += 1
    return found


# ---------------------------------------------------------------------------------------------------------- rows

def spell_icons() -> dict[str, int]:
    table = m.server_dbc('SpellIcon')   # stock icons only, so the client's ids are the same
    return {table.text(r[1]).split('\\')[-1].lower(): r[0] for r in table.rows}


def bank_rows(db: lib.Dbc, donors: lib.Dbc) -> list[list[int]]:
    """Pet Bank and what using a Pet Crate casts. Scripts do the work; these are the cast itself."""
    rows = []
    for donor, spell, name, text, cooldown, visual in (
            (62757, PET_BANK, 'Pet Bank',       # Call Stabled Pet, with the motions of Dismiss Pet
             'Opens your Pet Bank: every pet of your account, wherever you are.', 25000, 3402),
            (3365, UNBOX, 'Unbox Pet', 'Opens the crate. The pet inside is yours from then on and moves into your Pet '
             'Bank with everything it has learned and done.', 0, 180)):    # Opening
        row = list(donors.get(donor))
        row[0], row[ATTR] = spell, (row[ATTR] | 0x10000000) & ~0x80     # out of combat; shown in the spell book
        row[TARGETS] = 0                                                # Opening needs a chest to click on
        row[CAST_TIME], row[COOLDOWN], row[COOLDOWN + 1], row[DURATION], row[RANGE] = 5, cooldown, 0, 0, 1   # 2 seconds
        for field in (EFFECT, DIE, BASE_POINTS, TARGET_A, AURA, MISC, TRIGGER):
            row[field:field + 3] = 0, 0, 0
        row[EFFECT], row[TARGET_A], row[VISUAL] = 3, 1, visual          # a dummy on the caster
        row[FAMILY:FAMILY + 4] = 0, 0, 0, 0
        for field, value in ((NAME, name), (RANK, ''), (DESCRIPTION, text), (TOOLTIP, '')):
            lib.set_loc(db, row, field, value, MASK)
        rows.append(row)
    return rows


def spell_rows(db: lib.Dbc, donors: lib.Dbc, icons: dict[str, int], server: bool) -> list[list[int]]:
    """Copies of Tame Beast, its hidden half and Beast Lore for each kind; for the server also the two bonuses."""
    rows = []

    def copy(donor: int, spell: int, name: str, text: str, tooltip: str) -> list[int]:
        row = list(donors.get(donor))
        row[0] = spell
        for field, value in ((NAME, name), (RANK, ''), (DESCRIPTION, text), (TOOLTIP, tooltip)):
            lib.set_loc(db, row, field, value, MASK)
        rows.append(row)
        return row

    for kind, (creature_type, first, icon) in KINDS.items():
        one = PLURAL[kind]
        article = 'an' if one[0] in 'aeiou' else 'a'
        tame = copy(1515, first, f'Tame {kind}',
                    f'Begins taming {article} {one} to be your companion.  Your armor is reduced by ${first}s3% while '
                    f'you focus on taming it for 20 sec.  If you lose its attention for any reason, the taming process '
                    'will fail.', 'Taming pet.')
        half = copy(13481, first + 1, f'Tame {kind}', '', '')
        lore = copy(1462, first + 2, f'{kind} Lore',
                    f'Study {article} {one}: records it in your Pet Codex and reveals its individual values.',
                    'Lore revealed.')
        tame[TRIGGER + 1] = first + 1
        if server:                          # nature-immune creatures can be studied too, as the hidden half has it
            lore[ATTR + 2] |= 0x04000000    # SPELL_ATTR2_NO_SCHOOL_IMMUNITIES
        for row in (tame, half, lore):
            row[TARGET_TYPE], row[ICON] = 1 << creature_type - 1, icons[icon.lower()]
    if server:
        # The amounts of the first two come from PetGenes.cpp.
        # health, all damage, armor; magic damage taken, movement speed, healing received.
        for spell, name, auras in ((BONUSES[0], 'Pet Prowess', ((133, 0), (79, 127), (101, 1))),
                                   (BONUSES[1], 'Pet Resilience', ((87, 126), (129, 0), (118, 127))),
                                   (SHARED_POWER, 'Shared Power', ((133, 0), (79, 127)))):
            row = [0] * db.fields
            row[0], row[ATTR], row[28], row[DURATION], row[RANGE] = spell, 0x1D0, 1, 21, 1  # as Hawk Eye: hidden
            row[EQUIPPED_CLASS], row[SCHOOL], row[ICON] = MINUS_ONE, 1, 1
            for i, (aura, misc) in enumerate(auras):
                row[EFFECT + i], row[TARGET_A + i], row[AURA + i], row[MISC + i] = 6, 1, aura, misc
                if spell == SHARED_POWER:
                    row[BASE_POINTS + i] = SHARED_PERCENT - 100 & 0xFFFFFFFF
            for field, value in ((NAME, name), (RANK, ''), (DESCRIPTION, ''), (TOOLTIP, '')):
                lib.set_loc(db, row, field, value, MASK)
            rows.append(row)
    return rows


def family_rows(db: lib.Dbc) -> list[list[int]]:
    rows = []
    for family, (name, _, donor, icon, food, low, high) in FAMILIES.items():
        row = list(db.get(donor))   # keeps the donor's skill lines, talent tree and talent mask
        row[0], row[1], row[3], row[7] = family, lib.f2u(low), lib.f2u(high), food
        lib.set_loc(db, row, 10, name, MASK)
        row[27] = db.add_str('Interface\\Icons\\' + icon)
        rows.append(row)
    return rows


def achievement_rows(db: lib.Dbc, icons: dict[str, int]) -> list[list[int]]:
    rows = []
    for order, (count, aid, title, icon, points, item) in enumerate(MILESTONES, 1):
        r = [0] * 62
        r[0], r[1], r[2], r[3] = aid, MINUS_ONE, MINUS_ONE, MILESTONES[order - 2][1] if order > 1 else 0
        lib.set_loc(db, r, 4, title, MASK)
        lib.set_loc(db, r, 21, f'Record {count} species in your Pet Codex.', MASK)
        r[38], r[39], r[40], r[42] = CATEGORY, points, order, icons[icon.lower()]
        lib.set_loc(db, r, 43, f'Reward: {item_name(item)}' if item else '', MASK)
        rows.append(r)
    return rows


ITEMS: dict[int, str] = {}


def item_name(item: int) -> str:
    if not ITEMS:
        ids = ', '.join(str(r[5]) for r in MILESTONES if r[5])
        rows = query(f'SELECT entry, name FROM item_template WHERE entry IN ({ids})')
        ITEMS.update({int(i): name for i, name in rows})
    return ITEMS[item]


def category_row(db: lib.Dbc) -> list[int]:
    r = [0] * 20
    r[0], r[1], r[19] = CATEGORY, MINUS_ONE, CATEGORY_ORDER
    lib.set_loc(db, r, 2, CATEGORY_NAME, MASK)
    return r


# ---------------------------------------------------------------------------------------------------- server files

def wrapped(values, width: int = 112) -> str:
    lines, line = [], ''
    for value in values:
        if len(line) + len(value) + 2 > width:
            lines.append(line)
            line = ''
        line += (' ' if line else '') + value + ','
    return '\n'.join(lines + [line[:-1]])


def kinds_sql(family_of: dict[int, int], species: dict[int, list[Creature]]) -> str:
    families, spells = m.server_dbc('CreatureFamily'), m.server_dbc('Spell')
    taken = [i for i in spells.ids() if FIRST <= i <= LAST] + [i for i in families.ids() if i in FAMILIES]
    if taken:
        raise SystemExit(f'the server already uses {taken}')
    out = ['-- New tameable kinds: pet families, Tame and Lore abilities (generated by tools/build_pets.py sql). '
           'World DB.\n']
    cols = m.db_columns('creaturefamily_dbc')
    out += [m.insert_sql('creaturefamily_dbc', cols, families, row) for row in family_rows(families)]
    cols = m.db_columns('spell_dbc')
    out += [m.insert_sql('spell_dbc', cols, spells, row) for row in spell_rows(spells, spells, spell_icons(), True)]

    tames = [first for _, first, _ in KINDS.values()]
    out.append(f"""
DELETE FROM `spell_script_names` WHERE `ScriptName` IN ('spell_esteria_tame', 'spell_esteria_tame_done',
    'spell_esteria_lore') OR `spell_id` BETWEEN {FIRST} AND {LAST};
INSERT INTO `spell_script_names` (`spell_id`, `ScriptName`) VALUES
""" + ',\n'.join([f"({t}, 'spell_hun_tame_beast'),\n({t}, 'spell_esteria_tame'),\n"
                  f"({t + 1}, 'spell_esteria_tame_done'),\n({t + 2}, 'spell_esteria_lore')" for t in tames]
                 + ["(13481, 'spell_esteria_tame_done')", "(1462, 'spell_esteria_lore')"]) + ';\n')

    out.append(f"""
-- My Build: each Tame ability is an uncommon utility card and brings its Lore and the pet basics Tame Beast brings.
DELETE FROM `cw_forged_spells` WHERE `first_spell` BETWEEN {FIRST} AND {LAST};
INSERT INTO `cw_forged_spells` (`first_spell`, `recipe`, `rarity`, `type`, `enabled`) VALUES
""" + ',\n'.join(f"({first}, 'tame_{kind.lower()}', 1, 0, 1)" for kind, (_, first, _) in KINDS.items()) + f""";
DELETE FROM `cw_form_kits` WHERE `form_spell` BETWEEN {FIRST} AND {LAST};
INSERT INTO `cw_form_kits` (`form_spell`, `granted_spell`, `enabled`, `comment`) VALUES
""" + ',\n'.join(f"({first}, {spell}, 1, 'pets: Tame {kind} -> {name}')" for kind, (_, first, _) in KINDS.items()
                 for spell, name in ((first + 2, f'{kind} Lore'), (883, 'Call Pet'), (982, 'Revive Pet'),
                                     (6991, 'Feed Pet'), (2641, 'Dismiss Pet'), (136, 'Mend Pet'))) + ';\n')

    out.append(f"""
-- The creatures. The family is what makes them tameable (CreatureTemplate::IsTameableKind); 0x1 is the tameable flag.
UPDATE `creature_template` SET `family` = 0 WHERE `family` BETWEEN {min(FAMILIES)} AND {max(FAMILIES)};
""")
    for family, (name, *_) in FAMILIES.items():
        entries = [str(e) for e, f in family_of.items() if f == family]
        out.append(f'-- {name}: {len(entries)}\nUPDATE `creature_template` SET `family` = {family}, `type_flags` = '
                   f'`type_flags` | 1 WHERE `entry` IN (\n{wrapped(entries)});\n')
        # The server wants the heroic versions to be of the same family.
        heroic = [str(e) for s, members in species.items() if s // 10_000_000 == family for c in members
                  for e in c.heroic if e]
        if heroic:
            out.append(f'UPDATE `creature_template` SET `family` = {family} WHERE `entry` IN (\n{wrapped(heroic)});\n')
    return ''.join(out)


def crates_sql() -> str:
    spells = m.server_dbc('Spell')
    cols = m.db_columns('spell_dbc')
    out = ['-- The Pet Bank ability and Pet Crates (generated by tools/build_pets.py crates). World DB. After '
           'esteria_pet_kinds.sql,\n-- which clears the script names of all our spells.\n']
    out += [m.insert_sql('spell_dbc', cols, spells, row) for row in bank_rows(spells, spells)]
    out.append(f"""
DELETE FROM `spell_script_names` WHERE `spell_id` IN ({PET_BANK}, {UNBOX}) OR `ScriptName` = 'spell_esteria_feed_pet';
INSERT INTO `spell_script_names` (`spell_id`, `ScriptName`) VALUES
({PET_BANK}, 'spell_esteria_pet_bank'),
({UNBOX}, 'spell_esteria_unbox_pet'),
(6991, 'spell_esteria_feed_pet');

-- Flag 32: nobody deletes a pet by dropping its crate. No price: the auction house bot and vendors leave it alone.
DELETE FROM `item_template` WHERE `entry` = {CRATE};
INSERT INTO `item_template` (`entry`, `class`, `subclass`, `name`, `displayid`, `Quality`, `Flags`, `InventoryType`,
`ItemLevel`, `stackable`, `maxcount`, `bonding`, `BuyPrice`, `SellPrice`, `spellid_1`, `spelltrigger_1`,
`spellcharges_1`, `Material`, `description`) VALUES
({CRATE}, {ITEM_MISC}, {PET_ITEM}, 'Pet Crate', {CRATE}, 4, 32, 0, 1, 1, 0, 0, 0, 0, {UNBOX}, 0, 0, 2, '');
DELETE FROM `itemdisplayinfo_dbc` WHERE `ID` = {CRATE};
INSERT INTO `itemdisplayinfo_dbc` (`ID`, `InventoryIcon_1`) VALUES
({CRATE}, 'EsteriaCrate-{CRATE}');
""")
    return ''.join(out)


def codex_sql(species: dict[int, list[Creature]]) -> str:
    icons = spell_icons()
    rows = [f'({c.entry}, {s})' for s, members in species.items() for c in members]
    out = [f"""-- The Pet Codex: which species each tameable creature is, and the milestones. World DB.
-- Generated by tools/build_pets.py sql.
CREATE TABLE IF NOT EXISTS `pet_species` (
  `entry` INT UNSIGNED NOT NULL COMMENT 'creature_template.entry',
  `species` INT UNSIGNED NOT NULL COMMENT 'family * 10000000 + CreatureModelData id',
  PRIMARY KEY (`entry`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
DELETE FROM `pet_species`;
INSERT INTO `pet_species` (`entry`, `species`) VALUES
{wrapped(rows)};

CREATE TABLE IF NOT EXISTS `pet_codex_milestone` (
  `species` SMALLINT UNSIGNED NOT NULL COMMENT 'how many recorded species it takes',
  `achievement` INT UNSIGNED NOT NULL,
  PRIMARY KEY (`species`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
DELETE FROM `pet_codex_milestone`;
INSERT INTO `pet_codex_milestone` (`species`, `achievement`) VALUES
{wrapped([f'({r[0]}, {r[1]})' for r in MILESTONES])};

"""]
    for name, build in (('Achievement_Category', lambda db: [category_row(db)]),
                        ('Achievement', lambda db: achievement_rows(db, icons))):
        db = m.server_dbc(name)
        rows = build(db)
        skate.with_ours(db, rows, name)
        table = name.lower() + '_dbc'
        out += [m.insert_sql(table, m.db_columns(table), db, r) for r in rows]
    ids = ', '.join(str(r[1]) for r in MILESTONES)
    rewards = ',\n'.join(f"({aid}, 0, 0, {item}, 26984, '{title}', 'Your Pet Codex holds {count} species. "
                         f"The Stable Masters'' guild sends this with its thanks.', 0)"
                         for count, aid, title, _, _, item in MILESTONES if item)
    out.append(f"""DELETE FROM `achievement_reward` WHERE `ID` IN ({ids});
INSERT INTO `achievement_reward` (`ID`, `TitleA`, `TitleH`, `ItemID`, `Sender`, `Subject`, `Body`, `MailTemplateID`)
VALUES
{rewards};
""")
    return ''.join(out)


def catalogue(species: dict[int, list[Creature]]) -> str:
    where = zones({c.entry for members in species.values() for c in members})
    names = m.server_dbc('CreatureFamily')
    lines = []
    for number, members in species.items():
        family = number // 10_000_000
        best = max(members, key=lambda c: (c.spawns, -c.entry))
        spots = collections.Counter()
        for c in members:
            spots.update(where[c.entry])
        spots.pop('', None)
        label, kind = FAMILIES[family][:2] if family in FAMILIES else (names.text(names.get(family)[10]), 'Beast')
        exotic = all(c.flags & 0x10000 for c in members)
        text = [s.replace('\\', '').replace('"', "'") for s in
                (kind, label, best.name, ', '.join(z for z, _ in spots.most_common(3)))]
        lines.append((['Beast', *KINDS].index(kind), label, best.name,
                      f'    {{ {number}, "{text[0]}", "{text[1]}", '
                      f'"{text[2]}", {best.entry}, {min(c.low for c in members)}, {max(c.high for c in members)}, '
                      f'"{text[3]}", {len(members)}, {str(exotic).lower()} }},'))
    return ('-- Every species in the Pet Codex, generated by EsteriaWoW modules/mod-esteria-pets/tools/build_pets.py.\n'
            '-- species, kind, family, its most common creature, that creature\'s entry, lowest and highest level, '
            'zones, creatures, exotic\nEsteriaPetsCodex = {\n' + '\n'.join(line[3] for line in sorted(lines)) + '\n}\n')


def write_files() -> None:
    family_of, species, skipped = chosen()
    SQL.mkdir(parents=True, exist_ok=True)
    for path, text in ((SQL / 'esteria_pet_kinds.sql', kinds_sql(family_of, species)),
                       (SQL / 'esteria_pet_codex.sql', codex_sql(species)), (ADDON, catalogue(species))):
        path.write_text(text, encoding='utf-8', newline='\n')
        print(f'wrote {path} ({path.stat().st_size // 1024} KB)')
    for family, (name, *_) in FAMILIES.items():
        entries = [e for e, f in family_of.items() if f == family]
        print(f'  {name}: {len(entries)} creatures, {sum(s // 10_000_000 == family for s in species)} species')
    beasts = [s for s in species if s // 10_000_000 not in FAMILIES]
    print(f'  Beasts: {sum(len(species[s]) for s in beasts)} creatures, {len(beasts)} species')
    print(f'  {len(species)} species in all; too tall: ' + ('; '.join(skipped.values()) or 'none'))


# -------------------------------------------------------------------------------------------------------- client

def client_dbcs(*names: str) -> list[lib.Dbc]:
    """From the client's archives without our own. Listing them takes minutes, so ask for everything at once."""
    files = lib.ClientFiles(m.CLIENT_DATA, HERE)
    files.archives = [a for a in files.archives if a.name.lower() != ARCHIVE.lower()]
    files.open()
    try:
        return [m.client_dbc(files, name) for name in names]
    finally:                        # an archive left open here cannot be replaced by install
        for _, handle in files.handles:
            lib.storm().dll.SFileCloseArchive(handle)


def build_client():
    registry, config = registry_tool.current_registry()
    table = lib.Dbc((registry / 'spell.dbc').read_bytes())
    table.rows = [r for r in table.rows if not FIRST <= r[0] <= LAST]  # ours from an earlier install
    base, families = client_dbcs('Spell', 'CreatureFamily')
    taken = [i for i in base.ids() if FIRST <= i <= LAST] + [i for i in families.ids() if i in FAMILIES]
    if taken:
        raise SystemExit(f'the client already uses {taken}')
    spells = spell_rows(table, base, spell_icons(), False) + bank_rows(table, base)
    table.rows.extend(spells)
    items = lib.Dbc((registry / 'item.dbc').read_bytes())
    items.rows = [r for r in items.rows if r[0] != CRATE] + [[CRATE, ITEM_MISC, PET_ITEM, MINUS_ONE, 2, CRATE, 0, 0]]
    blobs = {'spell.dbc': table.to_bytes(), 'item.dbc': items.to_bytes(),
             'itemdisplayinfo.dbc': dp.patch_displays(registry, CRATE_ART)}
    assert all(lib.Dbc(blobs['spell.dbc']).get(r[0]) for r in spells), 'read-back failed'

    skate.ARCHIVE = ARCHIVE         # leaves an earlier one of ours out of the search
    live = {name: t for name, (_, t) in skate.client_tables().items()}
    ours = {'Achievement': achievement_rows(live['Achievement.dbc'], spell_icons()),
            'Achievement_Category': [category_row(live['Achievement_Category.dbc'])], 'CharTitles': []}
    archive = {f'DBFilesClient\\{name}.dbc': skate.with_ours(live[f'{name}.dbc'], rows, name).to_bytes()
               for name, rows in ours.items()}
    families.rows.extend(family_rows(families))
    archive['DBFilesClient\\CreatureFamily.dbc'] = families.to_bytes()
    archive.update(dp.icon_files(CRATE_ART))
    revision = 'pets-' + hashlib.sha256(b''.join(blobs.values())).hexdigest()[:12]
    print(f'registry {registry.name} -> {revision}: {len(spells)} spells; {ARCHIVE}: {len(FAMILIES)} pet families, '
          f'{len(MILESTONES)} achievements')
    return registry, config, blobs, archive, revision


def install(registry, config, blobs, archive, revision) -> None:
    for program in m.CLIENT_DATA.parent.glob('Wow*.exe'):
        try:
            program.open('r+b').close()     # Windows refuses this while the program runs
        except PermissionError:
            raise SystemExit(f'Close {program} first: the client holds its registry open.') from None
    backup = m.CLIENT_DATA.parent / '_backups' / f'pets-data-{time.strftime("%Y%m%d-%H%M%S")}'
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
    if len(sys.argv) != 2 or sys.argv[1] not in ('sql', 'crates', 'plan', 'install'):
        raise SystemExit(__doc__)
    if sys.argv[1] in ('sql', 'crates'):
        (SQL / 'esteria_pet_zz_crates.sql').write_text(crates_sql(), encoding='utf-8', newline='\n')
    if sys.argv[1] == 'crates':
        return
    if sys.argv[1] == 'sql':
        return write_files()
    built = build_client()
    if sys.argv[1] == 'install':
        install(*built)


if __name__ == '__main__':
    main()
