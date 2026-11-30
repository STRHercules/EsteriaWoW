#!/usr/bin/env python3
"""Write each species' wild-encounter rules from the main games (PokeAPI's data, which is taken from the games).

    python tools/gen_wild_data.py <pokeapi csv dir> [--db housing_dev_world]

The csv dir holds PokeAPI's data/v2/csv files (github.com/PokeAPI/pokeapi): pokemon, pokemon_species,
pokemon_items, items, versions, encounters, encounter_condition_values, encounter_condition_value_map.

Per species (only rows that differ from "any time, any weather, no item, not legendary" are written):
  time_mask    when it appears, from Gold/Silver/Crystal, HeartGold/SoulSilver and Diamond/Pearl/Platinum, the games
               with morning / day / night encounter tables: 1 morning (04-10), 2 day (10-20), 4 night (20-04), the
               union over its time-conditioned encounters there (a Hoothoot in a headbutt tree has no time, its grass
               slots are night-only: it is a night Pokemon). No time-conditioned encounter gives 7. The server keeps
               a species out of the wild outside its times.
  weather_mask the Sword/Shield (and DLC) Wild Area weathers it appears in, one bit each in WEATHERS order, 0 when it
               has no weather-conditioned encounter. Most of them also live on routes in any weather, so the server
               only makes them likelier in a matching weather (Battlemon.Wild.WeatherBoost), never absent.
  held_items   what it may hold in the wild, from the newest game that lists any for it: "PEARL:50,BIGPEARL:5"
               (percent). Items the catalog lacks are left out (printed).
  dex_exempt   1 for legendary and mythical species (the Shiny Charm does not ask for them).
Output: data/sql/db-world/base/2026_11_26_05_battlemon_species_wild.sql (ASCII; re-run instead of editing) and
addon/Battlemon/Data/Wild.lua for the Pokedex (the same rules plus each species' EV yield from battlemon_species_ev;
copy it into the client's AddOns/Battlemon/Data by hand, as with Habitat.lua).
"""
import argparse
import collections
import csv
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'data', 'sql', 'db-world', 'base', '2026_11_26_05_battlemon_species_wild.sql')
OUT_LUA = os.path.join(ROOT, 'addon', 'Battlemon', 'Data', 'Wild.lua')
TIME_GAMES = {'gold', 'silver', 'crystal', 'heartgold', 'soulsilver', 'diamond', 'pearl', 'platinum'}
TIMES = {'time-morning': 1, 'time-day': 2, 'time-night': 4}
# Keep in step with src/BattlemonWild.h (Weather).
WEATHERS = ['normal', 'overcast', 'intense-sun', 'fog', 'thunderstorm', 'raining', 'sandstorm', 'snowing',
            'snowstorm']
ALL_WEATHER = (1 << len(WEATHERS)) - 1
# PokeAPI keeps an item's old name where the catalog uses the new one.
RENAMED = {'STICK': 'LEEK', 'PRETTYWING': 'PRETTYFEATHER'}


def norm(text):
    return re.sub(r'[^A-Z0-9]', '', text.upper())


def rows(folder, name):
    with open(os.path.join(folder, name + '.csv'), encoding='utf-8') as fh:
        return list(csv.DictReader(fh))


def query(db, sql):
    out = subprocess.run(['docker', 'exec', '-i', 'ac-database', 'sh', '-c',
                          'MYSQL_PWD="$MYSQL_ROOT_PASSWORD" exec mysql -uroot -NB ' + db],
                         input=sql, capture_output=True, text=True, encoding='utf-8', check=True).stdout
    return [line.split('\t') for line in out.splitlines()]


def build(folder, ours, items):
    """ours: normalized species name -> our species id; items: our item internal names."""
    species = {r['id']: r for r in rows(folder, 'pokemon_species')}
    pokemon = {r['id']: r['species_id'] for r in rows(folder, 'pokemon')}
    versions = {r['id']: (r['identifier'], int(r['version_group_id'])) for r in rows(folder, 'versions')}
    values = {r['id']: r['identifier'] for r in rows(folder, 'encounter_condition_values')}
    item_names = {r['id']: r['identifier'] for r in rows(folder, 'items')}
    conds = collections.defaultdict(set)
    for r in rows(folder, 'encounter_condition_value_map'):
        conds[r['encounter_id']].add(values[r['encounter_condition_value_id']])

    def our_id(api_species):
        return ours.get(norm(species[api_species]['identifier'])) if api_species in species else None

    time_mask, weather_mask = {}, {}
    for e in rows(folder, 'encounters'):
        sid = our_id(pokemon.get(e['pokemon_id'], ''))
        game = versions[e['version_id']][0]
        if not sid:
            continue
        c = conds.get(e['id'], set())
        if game in TIME_GAMES:
            time_mask[sid] = time_mask.get(sid, 0) | sum(bit for name, bit in TIMES.items() if name in c)
        if 'sword' in game or 'shield' in game:
            weather_mask[sid] = weather_mask.get(sid, 0) | sum(1 << i for i, w in enumerate(WEATHERS)
                                                                if 'weather-' + w in c)

    # Held items: the newest version group that lists any for the species' default Pokemon.
    by_group = collections.defaultdict(lambda: collections.defaultdict(dict))
    missing = collections.Counter()
    for r in rows(folder, 'pokemon_items'):
        api_species = pokemon.get(r['pokemon_id'])
        if r['pokemon_id'] != api_species:  # alternate forms (ids above 10000) hold what the default form does
            continue
        sid = our_id(api_species)
        item = norm(item_names[r['item_id']])
        item = RENAMED.get(item, item)
        if not sid:
            continue
        if item not in items:
            missing[item] += 1
            continue
        group = versions[r['version_id']][1]
        by_group[sid][group][item] = max(int(r['rarity']), by_group[sid][group].get(item, 0))
    held = {sid: groups[max(groups)] for sid, groups in by_group.items()}

    exempt = {our_id(i) for i, r in species.items() if r['is_legendary'] == '1' or r['is_mythical'] == '1'}
    exempt.discard(None)
    return time_mask, weather_mask, held, exempt, missing


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('csv')
    ap.add_argument('--db', default='housing_dev_world')
    args = ap.parse_args()
    ours = {norm(name): int(i) for i, name in query(args.db, 'SELECT id, internal_name FROM battlemon_species;')}
    items = {r[0] for r in query(args.db, 'SELECT internal_name FROM battlemon_items;')}
    time_mask, weather_mask, held, exempt, missing = build(args.csv, ours, items)

    lines = [
        '-- Wild-encounter rules per species (acore_world), from the main games via PokeAPI; written by',
        '-- tools/gen_wild_data.py (see its docstring for the rules). Re-run it instead of editing. Species without a row',
        '-- appear at any time and in any weather, hold nothing and count toward the Shiny Charm.',
        '-- time_mask: 1 morning (04-10), 2 day (10-20), 4 night (20-04), server time.',
        '-- weather_mask bits: ' + ', '.join(f'{1 << i} {w}' for i, w in enumerate(WEATHERS)) + '.',
        '',
        'CREATE TABLE IF NOT EXISTS `battlemon_species_wild` (',
        '  `species_id` int unsigned NOT NULL,',
        "  `time_mask` tinyint unsigned NOT NULL DEFAULT '7',",
        "  `weather_mask` smallint unsigned NOT NULL DEFAULT '0' COMMENT 'weathers it is likelier in, 0 = none',",
        "  `held_items` varchar(255) NOT NULL DEFAULT '' COMMENT 'ITEM:percent,...',",
        "  `dex_exempt` tinyint unsigned NOT NULL DEFAULT '0' COMMENT 'legendary or mythical',",
        '  PRIMARY KEY (`species_id`)',
        ') ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;',
        '',
        'DELETE FROM `battlemon_species_wild`;',
    ]
    values = []
    for sid in sorted(set(ours.values())):
        t = time_mask.get(sid, 0) or 7
        w = weather_mask.get(sid, 0)
        h = ','.join(f'{item}:{pct}' for item, pct in sorted(held.get(sid, {}).items()))
        x = 1 if sid in exempt else 0
        if (t, w, h, x) != (7, 0, '', 0):
            assert len(h) < 255 and h.isascii(), (sid, h)
            values.append(f"({sid}, {t}, {w}, '{h}', {x})")
    lines.append('INSERT INTO `battlemon_species_wild` (`species_id`, `time_mask`, `weather_mask`, `held_items`, '
                 '`dex_exempt`) VALUES')
    lines.append(',\n'.join(values) + ';')
    with open(OUT, 'w', encoding='ascii', newline='\n') as fh:
        fh.write('\n'.join(lines) + '\n')
    # The Pokedex copy: Battlemon.Wild[species id] = { t = time mask, w = weather mask, h = held items, x = 1 for
    # legendary / mythical, ev = EV yield "hp,atk,def,spa,spd,spe" }.
    evs = {int(r[0]): ','.join(r[1:7]) for r in query(args.db, 'SELECT species_id, ev_hp, ev_atk, ev_def, ev_spa, '
                                                               'ev_spd, ev_spe FROM battlemon_species_ev;')}
    lua = ['-- Generated by tools/gen_wild_data.py: wild-encounter rules from the main games for the Pokedex.',
           '-- t: 1 morning, 2 day, 4 night; w: Sword/Shield weather bits (' + ', '.join(WEATHERS) + '); h: wild held',
           '-- items (percent); x: legendary or mythical; ev: EV yield hp,atk,def,spa,spd,spe.',
           'Battlemon = Battlemon or {}',
           'Battlemon.WildWeathers = { ' + ', '.join(f'"{w}"' for w in WEATHERS) + ' }',
           'Battlemon.Wild = {']
    for sid in sorted(set(ours.values())):
        t = time_mask.get(sid, 0) or 7
        w = weather_mask.get(sid, 0)
        h = ','.join(f'{item}:{pct}' for item, pct in sorted(held.get(sid, {}).items(), key=lambda kv: -kv[1]))
        lua.append(f'[{sid}]={{t={t},w={w},h="{h}",x={1 if sid in exempt else 0},ev="{evs.get(sid, "0,0,0,0,0,0")}"}},')
    lua.append('}')
    with open(OUT_LUA, 'w', encoding='ascii', newline='\n') as fh:
        fh.write('\n'.join(lua) + '\n')

    counts = collections.Counter()
    for sid in ours.values():
        counts['time-limited'] += (time_mask.get(sid, 0) or 7) != 7
        counts['weather-favoured'] += bool(weather_mask.get(sid, 0))
        counts['hold items'] += bool(held.get(sid))
    print(dict(counts), 'exempt', len(exempt), 'rows', len(values), '->', OUT)
    if missing:
        print('items not in the catalog (left out):', ', '.join(f'{k}x{v}' for k, v in missing.most_common()))
    return 0


if __name__ == '__main__':
    sys.exit(main())
