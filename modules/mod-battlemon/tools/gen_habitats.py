"""Give every Battlemon evolution family a few home zones across Eastern Kingdoms, Kalimdor, Outland and Northrend.

Reads battlemon_species from the dev world DB and the seeded zones from the spawn SQL, then writes
  data/sql/db-world/base/2026_11_25_01_battlemon_habitats.sql   (new zones, Electric themes, battlemon_spawn_habitat)
  addon/Battlemon/Data/Habitat.lua                              (Pokedex "Found in" text)
Deterministic: running it twice gives identical output. Usage: python tools/gen_habitats.py [--report]
"""
import hashlib
import re
import subprocess
import sys
from collections import Counter, defaultdict
from pathlib import Path

MOD = Path(__file__).resolve().parent.parent
SEED = MOD / "data/sql/db-world/base/2026_11_05_08_battlemon_spawns.sql"
OUT_SQL = MOD / "data/sql/db-world/base/2026_11_25_01_battlemon_habitats.sql"
OUT_LUA = MOD / "addon/Battlemon/Data/Habitat.lua"

# Zones the first seed lacks, and Electric themes (the seed has no Electric home below level 67).
NEW_ZONES = {
    2817: (74, 76, "ICE:3,PSYCHIC:3,ELECTRIC:2,FAIRY:2,FLYING:2,STEEL:1", "Crystalsong Forest"),
    4197: (77, 80, "ICE:3,STEEL:3,FIGHTING:2,ROCK:2,ELECTRIC:1,DRAGON:1", "Wintergrasp"),
    4080: (70, 72, "FAIRY:3,PSYCHIC:3,FIRE:2,FLYING:2,STEEL:1,NORMAL:1", "Isle of Quel'Danas"),
}
ELECTRIC = {12: 1, 1: 2, 38: 2, 44: 1, 14: 1, 17: 2, 400: 3, 51: 2, 3483: 2, 406: 1, 16: 2, 40: 1, 3521: 1, 3430: 1,
            10: 1, 8: 1}

CONTINENT = {}
for zid in (14, 17, 141, 148, 215, 331, 357, 361, 400, 405, 406, 440, 490, 493, 618, 1377, 16, 15, 3524, 3525):
    CONTINENT[zid] = "K"
for zid in (3483, 3518, 3519, 3520, 3521, 3522, 3523):
    CONTINENT[zid] = "O"
for zid in (65, 66, 67, 210, 394, 495, 3537, 3711, 2817, 4197):
    CONTINENT[zid] = "N"  # everything else is Eastern Kingdoms (Quel'Danas, Eversong and Ghostlands included)

LEGEND = {144, 145, 146, 150, 151, 243, 244, 245, 249, 250, 251, *range(377, 387), *range(480, 495), *range(638, 650),
          *range(716, 722), *range(785, 793), 800, 801, 802, 807, 808, 809, *range(888, 899), 905,
          1001, 1002, 1003, 1004, 1007, 1008, 1014, 1015, 1016, 1017, 1020, 1021, 1022, 1023, 1024, 1025}
STARTER = {*range(1, 10), *range(152, 161), *range(252, 261), *range(387, 396), *range(495, 504), *range(650, 659),
           *range(722, 731), *range(810, 819), *range(906, 915)}
HAB = {  # species.habitat -> zone types that suit it
    'Grassland': {'GRASS', 'NORMAL', 'BUG'}, 'Forest': {'GRASS', 'BUG', 'FAIRY'}, 'WatersEdge': {'WATER', 'GRASS'},
    'Mountain': {'ROCK', 'FIGHTING', 'ICE', 'FLYING'}, 'Sea': {'WATER'}, 'Urban': {'NORMAL', 'ELECTRIC', 'STEEL'},
    'Cave': {'ROCK', 'GROUND', 'DARK', 'POISON'}, 'RoughTerrain': {'GROUND', 'FIRE', 'ROCK', 'FIGHTING'},
}
# Iconic placements, by the family's first-stage name; they are added before the scored picks.
ICONIC = {
    'Pichu': ['Elwynn Forest', 'Loch Modan', 'Stranglethorn Vale'], 'Magikarp': ['Elwynn Forest', 'Darkshore', 'Loch Modan'],
    'Zubat': ['Dun Morogh', 'Badlands', 'Duskwood'], 'Geodude': ['Dun Morogh', 'Loch Modan', 'Redridge Mountains'],
    'Eevee': ['Westfall', 'Hillsbrad Foothills', 'The Barrens'], 'Abra': ['Teldrassil', 'Azshara'],
    'Gastly': ['Tirisfal Glades', 'Duskwood', 'Deadwind Pass'], 'Onix': ['Badlands', 'Searing Gorge'],
    'Ponyta': ['The Barrens', 'Durotar', 'Mulgore'], 'Tauros': ['Mulgore', 'The Barrens', 'Thousand Needles'],
    'Slowpoke': ['Wetlands', 'Dustwallow Marsh', 'Swamp of Sorrows'], 'Lapras': ['Darkshore', 'Azshara'],
    'Snorlax': ['Feralas', 'Un\'Goro Crater'], 'Dratini': ['Swamp of Sorrows', 'Feralas', 'Wetlands'],
    'Larvitar': ['Burning Steppes', 'Badlands'], 'Magnemite': ['Dun Morogh', 'Blasted Lands', 'Netherstorm'],
    'Machop': ['Arathi Highlands', 'Alterac Mountains', 'Thousand Needles'], 'Meowth': ['Westfall', 'Durotar'],
    'Growlithe': ['Burning Steppes', 'Durotar'], 'Vulpix': ['Searing Gorge', 'Durotar'],
    'Poliwag': ['Hillsbrad Foothills', 'Darkshore', 'Wetlands'], 'Sandshrew': ['Tanaris', 'Durotar', 'The Barrens'],
    'Cubone': ['Desolace', 'Badlands'], 'Teddiursa': ['Alterac Mountains', 'Winterspring'],
    'Swinub': ['Dun Morogh', 'Winterspring', 'Borean Tundra'], 'Shuppet': ['Duskwood', 'Deadwind Pass'],
    'Trapinch': ['Tanaris', 'Silithus'], 'Ralts': ['Teldrassil', 'Eversong Woods', 'Azuremyst Isle'],
    'Bagon': ['Dragonblight', 'Blade\'s Edge Mountains'], 'Beldum': ['Netherstorm', 'The Storm Peaks'],
    'Shinx': ['Elwynn Forest', 'The Barrens', 'Thousand Needles'], 'Riolu': ['Arathi Highlands', 'Mulgore'],
    'Gible': ['Tanaris', 'Burning Steppes'],
}


def q(query, schema, container):
    r = subprocess.run(["docker", "exec", "-i", container, "sh", "-c",
                        'MYSQL_PWD="$MYSQL_ROOT_PASSWORD" exec mysql -uroot -NB --default-character-set=utf8mb4 ' + schema],
                       input=query.encode(), capture_output=True)
    assert r.returncode == 0, r.stderr.decode("utf-8", "replace")
    return r.stdout.decode("utf-8", "replace")


def jitter(a, b):
    return int(hashlib.sha1(("%s:%s" % (a, b)).encode()).hexdigest()[:6], 16) / 0xFFFFFF


def main():
    container = "ac-database"
    schema = "housing_dev_world"
    cols = ['id', 'internal_name', 'name', 'type1', 'type2', 'hp', 'atk', 'def', 'spa', 'spd', 'spe', 'catch_rate',
            'habitat', 'evolutions']
    rows = [dict(zip(cols, l.split('\t'))) for l in q(
        'SELECT ' + ','.join('`%s`' % c for c in cols) + ' FROM battlemon_species ORDER BY id;', schema, container).splitlines()]
    species = {int(r['id']): r for r in rows}

    zones = {}
    text = SEED.read_text(encoding='utf-8')
    for m in re.finditer(r"^\((\d+), (\d+), (\d+), '([^']*)', '((?:[^']|'')*)'\)", text, re.M):
        zones[int(m[1])] = dict(lo=int(m[2]), hi=int(m[3]), name=m[5].replace("''", "'"),
                                types={k: float(v) for k, v in (t.split(':') for t in m[4].split(','))})
    for zid, (lo, hi, types, name) in NEW_ZONES.items():
        zones[zid] = dict(lo=lo, hi=hi, name=name, types={k: float(v) for k, v in (t.split(':') for t in types.split(','))})
    for zid, w in ELECTRIC.items():
        zones[zid]['types'].setdefault('ELECTRIC', float(w))
    assert all(z in CONTINENT or z not in (65, 66) for z in zones)
    by_zone_name = {z['name']: zid for zid, z in zones.items()}
    for names in ICONIC.values():
        for n in names:
            assert n in by_zone_name, n

    prevo, level_of = {}, {}
    by_internal = {r['internal_name']: i for i, r in species.items()}
    for i, r in species.items():
        p = r['evolutions'].split(',') if r['evolutions'] not in ('', 'NULL') else []
        for k in range(0, len(p) - 2, 3):
            t = by_internal.get(p[k])
            if t:
                prevo.setdefault(t, i)
                level_of[t] = int(p[k + 2]) if p[k + 1].startswith('Level') and p[k + 2].isdigit() else 0

    def base(i):
        for _ in range(8):
            if i not in prevo:
                return i
            i = prevo[i]
        return i

    def stage_min(i, step=8):
        chain = []
        while i in prevo and len(chain) < 8:
            chain.append(i)
            i = prevo[i]
        lv = 1
        for s in reversed(chain):
            lv = max(lv, level_of.get(s, 0)) if level_of.get(s, 0) else lv + step
        return min(lv, 100)

    def bst(i):
        return sum(int(species[i][k]) for k in ('hp', 'atk', 'def', 'spa', 'spd', 'spe'))

    def stage_level(i, b):
        lv = stage_min(i)
        if b in STARTER:
            return lv
        return min(95, max(lv, (bst(i) - 200) // 6))

    families = defaultdict(list)
    for i in species:
        families[base(i)].append(i)

    def fit(fam, z):
        best = 0.0
        for s in fam:
            for t in (species[s]['type1'], species[s]['type2']):
                if t and t in z['types']:
                    best = max(best, z['types'][t])
        return best

    def wanted(b):
        if b in LEGEND:
            return 1
        if b in STARTER:
            return 3
        r = int(species[b]['catch_rate'] or 45)
        return 5 if r >= 190 else 4 if r >= 120 else 3 if r >= 60 else 2 if r >= 25 else 1

    load = Counter()
    assigned = defaultdict(list)
    order = sorted(families, key=lambda b: (int(species[b]['catch_rate'] or 0), b))
    for b in order:
        fam = families[b]
        levels = sorted(stage_level(s, b) for s in fam)
        mid = levels[len(levels) // 2]
        wlo, whi = levels[0] - 6, levels[-1] + 32
        k = wanted(b)
        chosen = [by_zone_name[n] for n in ICONIC.get(species[b]['name'], [])][:k + 1]

        def pick(strict):
            cand = []
            for zid, z in zones.items():
                if zid in chosen:
                    continue
                f = fit(fam, z)
                if strict and (f <= 0 or z['hi'] < wlo or z['lo'] > whi):
                    continue
                if b in STARTER and z['lo'] > 25:
                    continue
                hb = 1.0 + (0.5 if any(species[s]['habitat'] in HAB and HAB[species[s]['habitat']] & set(z['types'])
                                       for s in fam) else 0)
                dist = abs((z['lo'] + z['hi']) / 2 - mid)
                same = sum(1 for c in chosen if CONTINENT.get(c, 'E') == CONTINENT.get(zid, 'E'))
                cand.append((max(f, 0.05) * hb * (0.6 + 0.4 * jitter(b, zid)) / (1 + dist / 30.0) / (1 + load[zid] / 8.0)
                             * 0.6 ** same, zid))
            cand.sort(reverse=True)
            return cand

        while len(chosen) < k:
            cand = pick(True) or pick(False)
            chosen.append(cand[0][1])
        for zid in chosen:
            load[zid] += len(fam)
        assigned[b] = chosen

    # ---- report
    if '--report' in sys.argv:
        print(len(zones), 'zones;', len(families), 'families;', len(species), 'species')
        print('per continent:', Counter(CONTINENT.get(z, 'E') for zs in assigned.values() for z in zs))
        print('zones without any family:', [zones[z]['name'] for z in zones if not load[z]])
        lows = sorted(load.items(), key=lambda kv: kv[1])
        print('lightest:', [(zones[z]['name'], n) for z, n in lows[:6]])
        print('heaviest:', [(zones[z]['name'], n) for z, n in lows[-6:]])
        for n in ('Pikachu', 'Charmander', 'Gyarados', 'Larvitar', 'Zubat', 'Eevee', 'Mewtwo', 'Zekrom', 'Magikarp'):
            sid = next((i for i, r in species.items() if r['name'] == n), None)
            if sid:
                print(n, '->', [zones[z]['name'] for z in assigned[base(sid)]])
        # Per-zone variety at the zone's own level range, using the same gate the server applies.
        for zid in (12, 1, 331, 3518, 67):
            z = zones[zid]
            mem = sum(len(families[b]) for b, zs in assigned.items() if zid in zs)
            print(z['name'], 'species at home:', mem)

    # ---- SQL
    out = ["-- Home zones for every Battlemon (generated by tools/gen_habitats.py; do not edit by hand).",
           "-- A species listed here only spawns in these zones; a species with no row still spawns anywhere.",
           "-- Safe to run repeatedly. TRUNCATE battlemon_spawn_habitat to switch the filter off.", "",
           "CREATE TABLE IF NOT EXISTS `battlemon_spawn_habitat` (",
           "  `species_id` INT UNSIGNED NOT NULL,",
           "  `zone_id` INT UNSIGNED NOT NULL,",
           "  PRIMARY KEY (`species_id`, `zone_id`),",
           "  KEY `zone_id` (`zone_id`)",
           ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;", ""]
    out.append("INSERT INTO `battlemon_spawn_zone` (`zone_id`, `min_level`, `max_level`, `types`, `note`) VALUES")
    out.append(",\n".join("(%d, %d, %d, '%s', '%s')" % (zid, lo, hi, t, n.replace("'", "''"))
                          for zid, (lo, hi, t, n) in NEW_ZONES.items()))
    out.append("ON DUPLICATE KEY UPDATE `min_level` = VALUES(`min_level`), `max_level` = VALUES(`max_level`), "
               "`types` = VALUES(`types`), `note` = VALUES(`note`);\n")
    for zid, w in ELECTRIC.items():
        out.append("UPDATE `battlemon_spawn_zone` SET `types` = CONCAT(`types`, ',ELECTRIC:%d') WHERE `zone_id` = %d "
                   "AND `types` NOT LIKE '%%ELECTRIC%%';" % (w, zid))
    out += ["", "DELETE FROM `battlemon_spawn_habitat`;"]
    vals = ["(%d, %d)" % (s, z) for b, zs in sorted(assigned.items()) for s in sorted(families[b]) for z in sorted(zs)]
    for i in range(0, len(vals), 400):
        out.append("INSERT INTO `battlemon_spawn_habitat` (`species_id`, `zone_id`) VALUES\n" + ",\n".join(vals[i:i + 400]) + ";")
    OUT_SQL.write_text("\n".join(out) + "\n", encoding='utf-8', newline='\n')

    lua = ["-- Generated by tools/gen_habitats.py: where each species can be found in the wild.",
           "Battlemon = Battlemon or {}", "Battlemon.Habitat = {"]
    for b, zs in sorted(assigned.items()):
        names = ", ".join(zones[z]['name'] for z in sorted(zs, key=lambda z: (CONTINENT.get(z, 'E'), zones[z]['lo'])))
        for s in sorted(families[b]):
            lua.append('[%d]="%s",' % (s, names.replace('"', '\\"')))
    lua.append("}")
    OUT_LUA.write_text("\n".join(lua) + "\n", encoding='utf-8', newline='\n')
    print('wrote', OUT_SQL.name, len(vals), 'rows;', OUT_LUA.name)


main()
