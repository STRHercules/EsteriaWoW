#!/usr/bin/env python3
"""Generate the Battlemon trainer world: 8 gyms (an Alliance and a Horde leader each), their badges and level caps,
roaming trainers across Eastern Kingdoms, Kalimdor, Outland and Northrend, and a Battlemon Steward (heal, shop,
party) beside every gym leader. Every NPC wears a WoW model: the display of a dressed NPC of a playable race.

    python tools/gen_trainers.py            write data/sql/db-world/base/2026_11_25_07_battlemon_trainers.sql
    python tools/gen_trainers.py --report   also print where everything was placed

Positions come from the world database (housing_dev_world through docker): gym leaders stand three yards in front of
a well-known NPC of their town (ANCHOR), stewards beside them, roaming trainers stand at graveyards (each graveyard once,
however many zones it serves), beside inn stable masters and out in the wild (spread-out critter spawns away from
towns), never within MIN_SPACING yards of another trainer. Each roaming trainer has its own template, a name in its
model's race and a model no other trainer wears (dressed townsfolk of a playable race, read from the server's DBCs). The SQL is self-contained and
idempotent: it deletes its own entries (951000-951299) and spawn guids (9800000-9809999) first.
"""
import argparse
import math
import os
import random
import struct
import subprocess

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'data', 'sql', 'db-world', 'base', '2026_11_25_07_battlemon_trainers.sql')
SCHEMA = 'housing_dev_world'
GUID_BASE = 9800000
GUID_LAST = 9809999

# Badges: gym number, name, type, and the level cap a trainer holding it (and every earlier one) is allowed.
# Gym 0 is the cap with no badge. Each cap sits just above the next gym's ace, so the next fight is always reachable.
BADGES = [
    (0, '', '', 20),
    (1, 'Hearthstone Badge', 'NORMAL', 25),
    (2, 'Verdant Badge', 'GRASS', 33),
    (3, 'Dynamo Badge', 'ELECTRIC', 40),
    (4, 'Tidecaller Badge', 'WATER', 48),
    (5, 'Blackrock Badge', 'FIRE', 56),
    (6, 'Shroud Badge', 'GHOST', 64),
    (7, 'Astral Badge', 'PSYCHIC', 74),
    (8, 'Wyrmrest Badge', 'DRAGON', 100),
]

# Gym leaders: entry, gym, faction (A/H), name, subname, display, anchor (name, map, x-range or None), team.
# A team member is species@level, with :ITEM for a held item. The ace (last) holds the type booster.
GYMS = [
    (951001, 1, 'A', 'Marshal Corwin Hale', 'Goldshire Gym Leader', 3343, ('Marshal Dughan', 0, None),
     '506@11,263@12,399@12,162@14:SILKSCARF'),
    (951002, 1, 'H', 'Brakka the Unbroken', 'Razor Hill Gym Leader', 3736, ("Gar'Thok", 1, None),
     '504@11,19@12,216@12,162@14:SILKSCARF'),
    (951003, 2, 'A', 'Sylvara Moonbrook', 'Darnassus Gym Leader', 1733, ('Arch Druid Fandral Staghelm', 1, None),
     '406@19,43@19,188@20,2@21,44@23:MIRACLESEED'),
    (951004, 2, 'H', 'Hama Mistwalker', 'Thunder Bluff Gym Leader', 10180, ('Cairne Bloodhoof', 1, None),
     '540@19,69@19,70@20,2@21,114@23:MIRACLESEED'),
    (951005, 3, 'A', 'Fizzwick Sparkcog', 'Ironforge Gym Leader', 10216, ('High Tinker Mekkatorque', 0, None),
     '81@27,239@27,25@28,180@29,82@31:MAGNET'),
    (951006, 3, 'H', 'Far Seer Drakka Stormhowl', 'Orgrimmar Gym Leader', 1360, ('Kardris Dreamseeker', 1, None),
     '100@27,403@27,309@28,404@29,310@31:MAGNET'),
    (951007, 4, 'A', 'Captain Maren Saltreef', 'Menethil Harbor Gym Leader', 3292, ('Innkeeper Helbrek', 0, None),
     '183@34,8@35,171@36,419@36,121@38:MYSTICWATER'),
    (951008, 4, 'H', "Zan'jira Wavebinder", "Grom'gol Gym Leader", 1882, ("Commander Aggro'gosh", 0, None),
     '117@34,159@35,55@36,279@36,319@38:MYSTICWATER'),
    (951009, 5, 'A', 'Thane Borin Emberforge', "Morgan's Vigil Gym Leader", 3053, ('Marshal Maxwell', 0, None),
     '126@41,391@42,324@43,78@44,59@46:CHARCOAL'),
    (951010, 5, 'H', 'Warcaller Krazz Blazefist', 'Kargath Gym Leader', 1884, ('Warlord Goretooth', 0, None),
     '229@41,323@42,136@43,38@44,157@46:CHARCOAL'),
    (951011, 6, 'A', 'Inquisitor Morwen Blackmoore', 'Darkshire Gym Leader', 3344,
     ('Commander Althea Ebonlocke', 0, None), '93@49,354@50,429@51,356@52,94@54:SPELLTAG'),
    (951012, 6, 'H', 'Apothecary Ilsa Graves', 'Undercity Gym Leader', 1592, ('Innkeeper Norman', 0, None),
     '426@49,302@50,563@51,609@52,94@54:SPELLTAG'),
    (951013, 7, 'A', 'Anchorite Talen', 'Exodar Gym Leader', 16225, ('Prophet Velen', 530, None),
     '178@57,196@58,437@59,282@60,376@61,65@62:TWISTEDSPOON'),
    (951014, 7, 'H', 'Magistrix Aelinore Dawnspire', 'Silvermoon Gym Leader', 15522, ('Innkeeper Velandra', 530, None),
     '199@57,97@58,475@59,579@60,121@61,65@62:TWISTEDSPOON'),
    (951015, 8, 'A', 'Lord Commander Aldric Frostmane', 'Valiance Keep Gym Leader', 3346,
     ('Maethor Skyshadow', 571, None), '334@66,230@67,330@68,612@69,373@70,149@72:DRAGONFANG'),
    (951016, 8, 'H', 'Wyrmcaller Tahu Thunderhoof', 'Warsong Hold Gym Leader', 3793,
     ('Garrosh Hellscream', 571, (2700, 3000)), '621@66,715@67,706@68,635@69,373@70,445@72:DRAGONFANG'),
]

# Roaming trainer archetypes: the types they favour and the titles they go by. Every roaming trainer is its own template
# (entry ROAMER_BASE + n) with its own name and model, so no two look or read alike.
ARCHETYPES = [
    ('GRASS,BUG', ['Grovewalker', 'Bug Catcher', 'Herbalist', 'Thornkeeper']),
    ('WATER,ICE', ['Tideseeker', 'Angler', 'Swimmer', 'Fisherman']),
    ('FIRE,DRAGON', ['Pyromancer', 'Firebreather', 'Kiln Tender', 'Ember Scout']),
    ('ROCK,GROUND,STEEL', ['Stonecarver', 'Hiker', 'Prospector', 'Tunneler']),
    ('ELECTRIC,FLYING', ['Stormrider', 'Bird Keeper', 'Sky Scout', 'Tinker']),
    ('GHOST,DARK,POISON', ['Shadeweaver', 'Gravetender', 'Hex Maniac', 'Poisoner']),
    ('FIGHTING,NORMAL', ['Brawler', 'Black Belt', 'Pit Fighter', 'Ace Trainer']),
    ('ICE,WATER,STEEL', ['Frostbinder', 'Skier', 'Rime Hunter', 'Iceborn']),
    ('NORMAL,FLYING,GRASS', ['Wildheart', 'Ranger', 'Camper', 'Picnicker']),
    ('PSYCHIC,FAIRY', ['Arcanist', 'Psychic', 'Mystic', 'Seer']),
]
ROAMER_BASE = 952000
ROAMER_LAST = 952999

# Names by the model's race (CreatureDisplayInfoExtra.DisplayRaceID): (male firsts, female firsts, surnames).
# A race with no surname list goes by one name, as its NPCs do.
NAMES = {
    1: (['Aldric', 'Bram', 'Cedric', 'Darren', 'Edwin', 'Gareth', 'Harlan', 'Jasper', 'Lionel', 'Marcus', 'Oswin',
         'Roland', 'Tobias', 'Wendel'],
        ['Adela', 'Brienne', 'Cora', 'Delia', 'Elsbeth', 'Gwen', 'Helena', 'Isolde', 'Lysa', 'Maribel', 'Rosalind',
         'Tamsin', 'Willa', 'Yvette'],
        ['Ashford', 'Blackwood', 'Brightwater', 'Crowley', 'Fairbanks', 'Hollis', 'Kendrick', 'Marsh', 'Pennington',
         'Redmond', 'Stoneridge', 'Thornton', 'Whitlock', 'Yorke']),
    2: (['Brokk', 'Durgash', 'Gorgath', 'Grukk', 'Karg', 'Morrak', 'Nazgrul', 'Rakzul', 'Thrukk', 'Urzog', 'Zagash'],
        ['Agra', 'Draka', 'Gesha', 'Kasha', 'Mogra', 'Rhoka', 'Shandra', 'Torga', 'Urka', 'Zulga'],
        ['Redtusk', 'Bonecrusher', 'Dreadmaw', 'Ironhide', 'Ragefist', 'Skullsplitter', 'Stonetusk', 'Gorehowl',
         'Wolfrunner']),
    3: (['Baelgar', 'Borin', 'Dagran', 'Durnik', 'Grimnir', 'Hjalmar', 'Kardin', 'Brogan', 'Rurik', 'Thorgrim'],
        ['Brenna', 'Dagna', 'Helga', 'Kerra', 'Moira', 'Olga', 'Sigrun', 'Thora', 'Ulla', 'Ysolde'],
        ['Anvilmar', 'Barrelhelm', 'Coppervein', 'Deepforge', 'Flintbeard', 'Granitehand', 'Ironfoot', 'Stonehelm',
         'Ambershield']),
    4: (['Aeranas', 'Calenor', 'Elandris', 'Faelan', 'Ilthalas', 'Kaelen', 'Lorandis', 'Talanar', 'Velanor'],
        ['Aelyra', 'Elyndra', 'Ilyara', 'Kyra', 'Lysandra', 'Naelia', 'Felaria', 'Sylara', 'Aranis', 'Vaela'],
        ['Duskwhisper', 'Moonglade', 'Nightbreeze', 'Shadowleaf', 'Starfall', 'Swiftbrook', 'Thornbough',
         'Wildgrove']),
    5: (['Ambrose', 'Basil', 'Corwin', 'Edgar', 'Horace', 'Mortimer', 'Silas', 'Thaddeus', 'Victor', 'Wendell'],
        ['Agatha', 'Beatrix', 'Cordelia', 'Hester', 'Lenore', 'Matilda', 'Morwen', 'Prudence', 'Sybil', 'Ursula'],
        ['Ashgrave', 'Blight', 'Coldmoor', 'Graves', 'Hollow', 'Mournwell', 'Pale', 'Shade', 'Thorne']),
    6: (['Aponi', 'Bahe', 'Chogan', 'Hakan', 'Kotori', 'Mato', 'Nahele', 'Takoda', 'Tahu', 'Yuma'],
        ['Ahote', 'Halona', 'Kaya', 'Magena', 'Nayeli', 'Onida', 'Sakari', 'Taini', 'Winona'],
        ['Cloudrunner', 'Earthsong', 'Stonehoof', 'Mistwalker', 'Plainstrider', 'Windhorn', 'Rainsong',
         'Skyhorn', 'Thunderhoof']),
    7: (['Bimble', 'Fizzwick', 'Gizzle', 'Kazzle', 'Nibbs', 'Pip', 'Sprocket', 'Tinkerton', 'Wizzle'],
        ['Bixie', 'Dinna', 'Fizzy', 'Gimble', 'Kiki', 'Nessa', 'Pippa', 'Tilly', 'Zippy'],
        ['Cogspin', 'Fizzlebolt', 'Gearwhistle', 'Mekkaspark', 'Sprocketfuse', 'Steamwhistle', 'Tinkerspan']),
    8: (["Jin'zil", "Kal'tun", "Mazzik", "Jakkar", "Vel'zan", "Zalrek", "Zan'tuk", "Zal'kesh", "Zuljah"],
        ["Ja'ra", "Kaj'ra", "Mazzala", "Sen'kai", "Valuna", "Zalai", "Zen'kiki", "Zula"],
        []),
    10: (['Aelthas', 'Belanor', 'Caladis', 'Elrendar', 'Lorthenis', 'Rovanel', 'Seranthis', 'Talanor', 'Varelis'],
         ['Aelinore', 'Belaena', 'Elarya', 'Ilsavar', 'Lirielle', 'Narisa', 'Saeleth', 'Sylvara', 'Vaelia'],
         ['Brightblade', 'Dawnspire', 'Duskbloom', 'Goldenbough', 'Sunhollow', 'Sunweaver', 'Spellfire']),
    11: (['Adumar', 'Arkadin', 'Ezuun', 'Iurdan', 'Keldor', 'Morenai', 'Nashuun', 'Orelis', 'Tavor', 'Vindicar'],
         ['Aelaara', 'Ishanah', 'Kayala', 'Lyrael', 'Mirelle', 'Nalari', 'Ryshala', 'Shalia', 'Velaana', 'Ysharra'],
         []),
}

MIN_SPACING = 40.0      # yards between any two trainers on a map: no two ever stand at the same spot
WILD_SPACING = 300.0    # between two wild trainers, so they spread across a zone
TOWN_RADIUS = 120.0     # a wild trainer never stands this close to an innkeeper, vendor or flight master
MAX_GRAVEYARDS_PER_ZONE = 2
MAX_WILD = 160
MAPS = (0, 1, 530, 571)

# The Battlemon League at the Argent Tournament Grounds (Icecrown): a circuit of the pavilions, Elite Four then the
# Champion. entry, stage, name, subname, display, anchor, team. Needs all eight badges; fought in order, back to back.
LEAGUE = [
    (951021, 1, 'Frostwarden Kaelira', 'Elite Four - Ice', 1723, ('Crok Scourgebane', 571, None),
     '91@74,365@75,478@75,473@76,471@76,461@77:NEVERMELTICE'),
    (951022, 2, 'Deathlord Varimar Coldheart', 'Elite Four - Dark', 1579, ('Ambrose Boltspark', 571, None),
     '430@75,359@76,197@76,229@77,635@77,248@78:BLACKGLASSES'),
    (951023, 3, 'Thane Brannoc Ironjaw', 'Elite Four - Steel', 29623, ('Deathstalker Visceri', 571, None),
     '227@76,462@77,530@77,212@78,306@78,376@79:METALCOAT'),
    (951024, 4, 'Crusader Aldren Brightblade', 'Elite Four - Fighting', 16811, ('Dame Evniki Kapsalis', 571, None),
     '237@77,68@78,534@78,214@78,475@79,448@80:BLACKBELT'),
    (951025, 5, 'Grand Champion Sorrelia Brightwind', 'Battlemon Champion', 24285, ('Eadric the Pure', 571, None),
     '143@80:LEFTOVERS,468@81:SITRUSBERRY,637@81:SITRUSBERRY,350@82:LEFTOVERS,130@82:SITRUSBERRY,445@84:LIFEORB'),
]

# Rivals: one per faction, summoned beside the player after each badge with the team for that badge count.
# entry, faction, name, display, the roster per badge count (species, ace last). Levels follow the next gym's ace.
RIVALS = [
    (951031, 'A', 'Elise Hartwell', 3445, [
        [396, 133], [397, 315, 133], [397, 315, 58, 471], [398, 315, 58, 131, 471],
        [398, 407, 59, 131, 448, 471]]),
    (951032, 'H', "Jin'zo Swiftspear", 4068, [
        [198, 246], [198, 228, 246], [198, 228, 453, 247], [430, 229, 453, 130, 247],
        [430, 229, 454, 130, 212, 248]]),
]
NEXT_ACE = [23, 31, 38, 46, 54, 62, 72, 76]  # the rival after badge n fights just below the next gym's ace
RIVAL_ACE_ITEM = {471: 'NEVERMELTICE', 248: 'BLACKGLASSES', 247: 'BLACKGLASSES'}


def rival_team(rosters):
    tiers = []
    for badges in range(1, 9):
        roster = rosters[min(badges, len(rosters)) - 1]
        ace = NEXT_ACE[badges - 1] - 1
        members = [f'{sp}@{ace - 2}' for sp in roster[:-1]]
        item = RIVAL_ACE_ITEM.get(roster[-1]) if badges >= 3 else None
        members.append(f'{roster[-1]}@{ace}' + (f':{item}' if item else ''))
        tiers.append(','.join(members))
    return '|'.join(tiers)


# Battlemon Stewards (heal, shop, party, Day Care): the Center's services in a WoW-modelled NPC by every gym.
STEWARDS = {'A': (951201, 'Steward Ellie Brightwater', 5444), 'H': (951202, 'Steward Grenna Ashmane', 5706)}
# Beside the leader is inside a wall in Gar'Thok's keep, so this one stands behind her instead.
STEWARD_SPOTS = {'Brakka the Unbroken': (1, 273.2, -4710.98, 17.572, 5.672)}

def query(sql):
    out = subprocess.run(
        ['docker', 'exec', '-i', 'ac-database', 'sh', '-c',
         'MYSQL_PWD="$MYSQL_ROOT_PASSWORD" exec mysql -uroot -NB "$1"', 'q', SCHEMA],
        input=sql, text=True, capture_output=True, check=True).stdout
    return [line.split('\t') for line in out.splitlines() if line]


def q(text):
    return "'" + text.replace('\\', '\\\\').replace("'", "''") + "'"


def anchor_position(anchor):
    name, mapid, xrange_ = anchor
    rows = query("SELECT c.map, c.position_x, c.position_y, c.position_z, c.orientation FROM creature c "
                 f"JOIN creature_template t ON t.entry = c.id WHERE t.name = {q(name)} AND c.map = {mapid} "
                 "ORDER BY c.guid;")
    if xrange_:
        rows = [r for r in rows if xrange_[0] <= float(r[1]) <= xrange_[1]]
    if not rows:
        raise SystemExit(f'anchor NPC {name} (map {mapid}) is not spawned in {SCHEMA}')
    m, x, y, z, o = rows[0]
    return int(m), float(x), float(y), float(z), float(o)


def offset(pos, forward, side):
    m, x, y, z, o = pos
    return (m, x + forward * math.cos(o) - side * math.sin(o), y + forward * math.sin(o) + side * math.cos(o), z, o)


def template(entry, name, subname, display, script, npcflag=1):
    return [
        f'DELETE FROM `creature_template` WHERE `entry` = {entry};',
        'INSERT INTO `creature_template` (`entry`, `name`, `subname`, `minlevel`, `maxlevel`, `faction`, `npcflag`, '
        '`speed_walk`, `speed_run`, `unit_class`, `type`, `flags_extra`, `ScriptName`) VALUES '
        f'({entry}, {q(name)}, {q(subname)}, 80, 80, 35, {npcflag}, 1, 1.14286, 1, 7, 2, {q(script)});',
        f'DELETE FROM `creature_template_model` WHERE `CreatureID` = {entry};',
        'INSERT INTO `creature_template_model` (`CreatureID`, `Idx`, `CreatureDisplayID`, `DisplayScale`, '
        f'`Probability`) VALUES ({entry}, 0, {display}, 1, 1);',
    ]


def spawn(guid, entry, pos, wander):
    m, x, y, z, o = pos
    movement = 1 if wander > 0 else 0
    return ('INSERT INTO `creature` (`guid`, `id`, `map`, `spawnMask`, `phaseMask`, `position_x`, `position_y`, '
            '`position_z`, `orientation`, `spawntimesecs`, `wander_distance`, `MovementType`, `Comment`) VALUES '
            f"({guid}, {entry}, {m}, 1, 1, {x:.3f}, {y:.3f}, {z:.3f}, {o:.3f}, 300, {wander}, {movement}, "
            "'mod-battlemon trainers');")


def zones():
    rows = query('SELECT zone_id, min_level, max_level, types, note FROM battlemon_spawn_zone ORDER BY zone_id;')
    return [(int(z), int(lo), int(hi), types, name) for z, lo, hi, types, name in rows]



def archetype_order(zone_types):
    weights = {}
    for part in zone_types.split(','):
        if ':' in part:
            t, w = part.split(':')
            weights[t.strip()] = float(w)

    def score(i):
        return sum(weights.get(t, 0) for t in ARCHETYPES[i][0].split(','))
    return sorted(range(len(ARCHETYPES)), key=lambda i: (-score(i), i))


def dbc(name):
    """The rows of a server DBC (every field read as uint32), from the running Housing Dev worldserver."""
    data = subprocess.run(['docker', 'exec', 'housing-stage', 'cat', f'/azerothcore/env/dist/data/dbc/{name}'],
                          capture_output=True, check=True).stdout
    magic, count, fields, size, _ = struct.unpack_from('<4s4I', data)
    assert magic == b'WDBC', name
    return [struct.unpack_from(f'<{fields}I', data, 20 + i * size) for i in range(count)]


def model_pool(taken):
    """Displays of dressed townsfolk of a playable race, as {display: (race, sex)}: models ordinary vendors, trainers,
    innkeepers and the like wear, never one an elite or boss wears (a famous face), nor one already given out."""
    extra = {r[0]: r for r in dbc('CreatureDisplayInfoExtra.dbc')}
    info = {r[0]: r[3] for r in dbc('CreatureDisplayInfo.dbc')}
    famous = {int(d) for (d,) in query(
        'SELECT DISTINCT m.CreatureDisplayID FROM creature_template_model m JOIN creature_template t '
        'ON t.entry = m.CreatureID WHERE t.`rank` > 0;')}
    # vendor, trainer, flight master, innkeeper, banker, stable master, repair
    townsfolk = {int(d) for (d,) in query(
        'SELECT DISTINCT m.CreatureDisplayID FROM creature_template_model m JOIN creature_template t '
        'ON t.entry = m.CreatureID WHERE t.`rank` = 0 AND t.type = 7 AND t.npcflag & 4469904 AND t.entry < 900000;')}
    pool = {}
    for display in sorted(townsfolk - famous - taken):
        row = extra.get(info.get(display, 0))
        # race, sex; then 11 equipment slots (fields 8-18): four or more worn reads as dressed.
        if row and row[1] in NAMES and sum(1 for v in row[8:19] if v) >= 4:
            pool[display] = (row[1], row[2])
    return pool


def far_enough(spot, placed, spacing):
    m, x, y = spot[0], spot[1], spot[2]
    return all(pm != m or math.hypot(px - x, py - y) >= spacing for pm, px, py in placed)


def graveyard_spots():
    """One spot per graveyard: a graveyard serving several zones (the Wetlands one also serves its neighbours) is used
    once, by the first zone that lists it, and each zone takes at most MAX_GRAVEYARDS_PER_ZONE."""
    used, spots = set(), []
    for zone_id, lo, hi, types, zone_name in zones():
        rows = query('SELECT g.ID, g.Map, g.x, g.y, g.z FROM game_graveyard g JOIN graveyard_zone z ON z.ID = g.ID '
                     f'WHERE z.GhostZone = {zone_id} ORDER BY g.ID;')
        taken = 0
        for gid, m, x, y, z in rows:
            if gid in used or taken >= MAX_GRAVEYARDS_PER_ZONE:
                continue
            used.add(gid)
            taken += 1
            # A few yards off the graveyard so the trainer is not standing in the spirit healer. A zone's first graveyard
            # gets its best-matching archetype, the second the next best.
            spots.append(((int(m), float(x) + 6.0, float(y) + 4.0, float(z), (taken * 2.1) % 6.28), 10,
                          archetype_order(types)[(taken - 1) % 2], f'graveyard in {zone_name}'))
    return spots


def inn_spots():
    """Beside every stable master on the four continents (they stand at the inns)."""
    rows = query('SELECT c.map, c.position_x, c.position_y, c.position_z, c.orientation, t.name FROM creature c '
                 'JOIN creature_template t ON t.entry = c.id WHERE t.npcflag & 4194304 '
                 f"AND c.map IN ({','.join(map(str, MAPS))}) ORDER BY c.guid;")
    return [(offset((int(m), float(x), float(y), float(z), float(o)), 2.5, -3.5), 0, None, f'inn, beside {name}')
            for m, x, y, z, o, name in rows]


def wild_spots():
    """Out in the wild: critter spawns (always on open ground) well away from towns, spread across each map."""
    towns = [(int(m), float(x), float(y)) for m, x, y in query(
        'SELECT c.map, c.position_x, c.position_y FROM creature c JOIN creature_template t ON t.entry = c.id '
        f"WHERE t.npcflag & (65536 | 128 | 8192) AND c.map IN ({','.join(map(str, MAPS))});")]
    rows = query('SELECT c.map, c.position_x, c.position_y, c.position_z FROM creature c JOIN creature_template t '
                 f"ON t.entry = c.id WHERE t.type = 8 AND c.map IN ({','.join(map(str, MAPS))}) ORDER BY c.guid;")
    spots, chosen = [], []
    for m, x, y, z in rows:
        spot = (int(m), float(x), float(y), float(z), 0.0)
        if len(spots) >= MAX_WILD or not far_enough(spot, towns, TOWN_RADIUS) \
                or not far_enough(spot, chosen, WILD_SPACING):
            continue
        chosen.append(spot[:3])
        spots.append((spot, 8, None, 'wild'))
    return spots


def roamer_name(race, sex, title, used, rng, counts):
    """A full name no one else has, drawing the least-used first name and surname so repeats only come once a race's
    list is spent."""
    def least(words):
        low = min(counts.get(w, 0) for w in words)
        return rng.choice([w for w in words if counts.get(w, 0) == low])
    firsts = NAMES[race][1 if sex == 1 else 0]
    lasts = NAMES[race][2]
    for _ in range(200):
        first = least(firsts)
        last = least(lasts) if lasts else ''
        name = f'{title} {first}' + (f' {last}' if last else '')
        if name not in used:
            used.add(name)
            for w in (first, last):
                counts[w] = counts.get(w, 0) + 1
            return name
        counts[first] = counts.get(first, 0) + 1  # taken with this title: try the next least-used
    raise SystemExit(f'ran out of {title} names for race {race}')


def build(report):
    lines = [
        '-- Generated by tools/gen_trainers.py: Battlemon gyms, badges, roaming trainers and stewards.',
        '-- Every NPC uses the display of a dressed NPC of a playable race. Edit the tool, not this file.',
        '',
        'CREATE TABLE IF NOT EXISTS `battlemon_gym` (',
        "  `gym` tinyint unsigned NOT NULL COMMENT '1-8; 0 is the cap with no badge',",
        '  `badge` varchar(64) NOT NULL,',
        '  `type` varchar(16) NOT NULL,',
        "  `level_cap` tinyint unsigned NOT NULL COMMENT 'highest level a trainer with this badge may use',",
        '  PRIMARY KEY (`gym`)',
        ') ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;',
        '',
        'CREATE TABLE IF NOT EXISTS `battlemon_trainer` (',
        '  `entry` int unsigned NOT NULL,',
        "  `kind` tinyint unsigned NOT NULL COMMENT '1 roaming, 2 gym leader',",
        "  `gym` tinyint unsigned NOT NULL DEFAULT '0',",
        "  `faction` char(1) NOT NULL DEFAULT '' COMMENT 'A or H: which side the gym copy serves',",
        "  `types` varchar(64) NOT NULL DEFAULT '' COMMENT 'roaming: the types it favours',",
        "  `team` varchar(2048) NOT NULL DEFAULT '' COMMENT 'species@level[:ITEM],...; rival: a team per badge, | between',",
        '  PRIMARY KEY (`entry`)',
        ') ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;',
        '',
        'DELETE FROM `battlemon_gym`;',
        'INSERT INTO `battlemon_gym` (`gym`, `badge`, `type`, `level_cap`) VALUES',
        ',\n'.join(f'({g}, {q(b)}, {q(t)}, {c})' for g, b, t, c in BADGES) + ';',
        '',
        '-- Rivals list eight teams in one row; a table made by an earlier version of this file was too narrow.',
        "ALTER TABLE `battlemon_trainer` MODIFY `team` varchar(2048) NOT NULL DEFAULT '';",
        'DELETE FROM `battlemon_trainer` WHERE `entry` BETWEEN 951000 AND 951299;',
        f'DELETE FROM `creature` WHERE `guid` BETWEEN {GUID_BASE} AND {GUID_LAST};',
        '',
    ]
    guid = GUID_BASE
    placed = []
    placed_positions = []  # every authored NPC's spot, so roaming trainers keep their distance
    for entry, gym, faction, name, sub, display, anchor, team in GYMS:
        lines += template(entry, name, sub, display, 'npc_battlemon_trainer')
        lines.append('INSERT INTO `battlemon_trainer` (`entry`, `kind`, `gym`, `faction`, `team`) VALUES '
                     f'({entry}, 2, {gym}, {q(faction)}, {q(team)});')
        pos = anchor_position(anchor)
        leader = offset(pos, 3.0, 0.0)
        lines.append(spawn(guid, entry, leader, 0))
        placed_positions.append(leader)
        guid += 1
        steward = STEWARDS[faction]
        lines.append(spawn(guid, steward[0], STEWARD_SPOTS.get(name, offset(pos, 3.0, 3.0)), 0))
        guid += 1
        placed.append(f'gym {gym}{faction} {name} beside {anchor[0]} (map {leader[0]} {leader[1]:.0f}, {leader[2]:.0f})')
        lines.append('')
    for faction, (entry, name, display) in STEWARDS.items():
        # npcflag 3: gossip + quest giver (gen_progress.py hands out the Battlemon quests here).
        lines += template(entry, name, 'Battlemon Steward', display, 'npc_battlemon_center', 3)
    lines.append('')
    for entry, stage, name, sub, display, anchor, team in LEAGUE:
        lines += template(entry, name, sub, display, 'npc_battlemon_trainer')
        lines.append('INSERT INTO `battlemon_trainer` (`entry`, `kind`, `gym`, `team`) VALUES '
                     f'({entry}, 3, {stage}, {q(team)});')
        pos = anchor_position(anchor)
        lines.append(spawn(guid, entry, offset(pos, 3.0, 0.0), 0))
        placed_positions.append(pos)
        guid += 1
        placed.append(f'league {stage} {name} beside {anchor[0]}')
    # A steward at each end of the circuit: before the first Elite and beside the Champion.
    lines.append(spawn(guid, STEWARDS['A'][0], offset(anchor_position(LEAGUE[0][5]), 3.0, 3.0), 0))
    guid += 1
    lines.append(spawn(guid, STEWARDS['H'][0], offset(anchor_position(LEAGUE[-1][5]), 3.0, 3.0), 0))
    guid += 1
    for entry, faction, name, display, rosters in RIVALS:
        lines += template(entry, name, 'Your Rival', display, 'npc_battlemon_trainer')
        lines.append('INSERT INTO `battlemon_trainer` (`entry`, `kind`, `faction`, `team`) VALUES '
                     f'({entry}, 4, {q(faction)}, {q(rival_team(rosters))});')
    lines.append('')
    # Roaming trainers: one template per spawn, each with its own name and model, at spots no other trainer is near.
    # The ten shared templates an earlier version spawned everywhere.
    lines.append('DELETE FROM `creature_template` WHERE `entry` BETWEEN 951101 AND 951110;')
    lines.append('DELETE FROM `creature_template_model` WHERE `CreatureID` BETWEEN 951101 AND 951110;')
    lines.append(f'DELETE FROM `creature_template` WHERE `entry` BETWEEN {ROAMER_BASE} AND {ROAMER_LAST};')
    lines.append(f'DELETE FROM `creature_template_model` WHERE `CreatureID` BETWEEN {ROAMER_BASE} AND {ROAMER_LAST};')
    lines.append(f'DELETE FROM `battlemon_trainer` WHERE `entry` BETWEEN {ROAMER_BASE} AND {ROAMER_LAST};')
    rng = random.Random(20261127)
    authored = {g[5] for g in GYMS} | {l[4] for l in LEAGUE} | {r[3] for r in RIVALS} | {s[2] for s in STEWARDS.values()}
    pool = model_pool(authored)
    by_race = {}
    for display, (race, sex) in pool.items():
        by_race.setdefault(race, []).append((display, sex))
    for models in by_race.values():
        rng.shuffle(models)
    races = sorted(by_race)
    name_counts = {}
    used_names = {g[3] for g in GYMS} | {l[2] for l in LEAGUE} | {r[2] for r in RIVALS}
    occupied = [(p[0], p[1], p[2]) for p in placed_positions]
    entry = ROAMER_BASE
    roaming = 0
    rotation = 0
    for pos, wander, order, where in graveyard_spots() + inn_spots() + wild_spots():
        if not far_enough(pos, occupied, MIN_SPACING):
            continue
        if entry > ROAMER_LAST or not any(by_race.values()):
            break
        race = races[roaming % len(races)]
        while not by_race[race]:
            race = races[(races.index(race) + 1) % len(races)]
        display, sex = by_race[race].pop()
        # A graveyard follows its zone's types; elsewhere the archetypes rotate.
        arch = ARCHETYPES[order if order is not None else rotation % len(ARCHETYPES)]
        rotation += 1
        name = roamer_name(race, sex, rng.choice(arch[1]), used_names, rng, name_counts)
        lines += template(entry, name, 'Roaming Pokemon Trainer', display, 'npc_battlemon_trainer')
        lines.append(f'INSERT INTO `battlemon_trainer` (`entry`, `kind`, `types`) VALUES ({entry}, 1, {q(arch[0])});')
        lines.append(spawn(guid, entry, pos, wander))
        occupied.append(pos[:3])
        placed.append(f'roaming {name} ({where}, map {pos[0]} {pos[1]:.0f}, {pos[2]:.0f})')
        guid += 1
        entry += 1
        roaming += 1
    assert guid <= GUID_LAST
    lines.append('')
    with open(OUT, 'w', encoding='utf-8', newline='\n') as fh:
        fh.write('\n'.join(lines))
    print(f'wrote {OUT}: {len(GYMS)} gym leaders, {len(GYMS)} stewards, {roaming} roaming trainers')
    if report:
        print('\n'.join(placed))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('--report', action='store_true')
    build(parser.parse_args().report)
