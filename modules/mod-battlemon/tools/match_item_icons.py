#!/usr/bin/env python3
"""Match every Battlemon catalog item to a Pixelmon item texture.

    python tools/match_item_icons.py [--pixelmon <textures dir>] [--db housing_dev_world] [--json out.json]

Rules, in order (no fuzzy scoring, so a wrong picture never sneaks in):
  1. ALIASES below (checked by eye).
  2. The item's internal name equals a texture's stem with everything but letters and digits removed
     ("ability_shield.png" -> ABILITYSHIELD), preferring the item/ folders over the rest.
  3. TMs / HMs / TRs: the disc of their move's type (tmfire.png); HMs without their own disc use the TM one.
  4. Pocket fallbacks: an unmatched berry, ball or mail item gets that pocket's generic picture.
Prints the misses; with --json writes {internal: texture path}.
"""
import argparse
import json
import os
import re
import subprocess
import sys

DEFAULT = r"G:\Downloads\HDWoWModels\Pixelmon-1.21.1-9.4.2-universal\assets\pixelmon\textures"
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)

# internal name -> texture path relative to the textures dir
ALIASES = {
    "FOSSILIZEDBIRD": "item/fossils/birdfossil.png", "FOSSILIZEDFISH": "item/fossils/fishfossil.png",
    "FOSSILIZEDDRAKE": "item/fossils/drakefossil.png", "FOSSILIZEDDINO": "item/fossils/dinofossil.png",
    "STICKYBARB": "item/helditems/poisonbarb.png", "PEWTERCRUNCHIES": "item/healingitems/lavacookie.png",
    "EXPCANDYXS": "item/healingitems/xs_exp_candy.png", "EXPCANDYS": "item/healingitems/s_exp_candy.png",
    "EXPCANDYM": "item/healingitems/m_exp_candy.png", "EXPCANDYL": "item/healingitems/l_exp_candy.png",
    "EXPCANDYXL": "item/healingitems/xl_exp_candy.png",
    "XSPATK": "item/battleitems/xspecialattack.png", "XSPDEF": "item/battleitems/xspecialdefense.png",
    "MAXMUSHROOMS": "item/valuables/big_mushroom.png",
    "POKEDOLL": "item/battleitems/fluffytail.png", "POKETOY": "item/battleitems/fluffytail.png",
    "BICYCLE": "item/bikes/mach.png", "ITEMFINDER": "item/itemfindernohit.png",
    "DOWSINGMACHINE": "item/itemfindernohit.png", "TOWNMAP": "item/dungeonmap.png",
    "MEGARING": "item/keyitems/key_stone.png", "ODDKEYSTONE": "item/valuables/relic_statue.png",
    "BOTTLECAP": "item/evivitems/silver_bottlecap.png", "GOLDBOTTLECAP": "item/evivitems/golden_bottlecap.png",
}
# Mints by the stat their nature raises (Serious, the neutral one, is cyan).
for stat, colour in (("LONELY ADAMANT NAUGHTY BRAVE", "red"), ("BOLD IMPISH LAX RELAXED", "yellow"),
                     ("MODEST MILD RASH QUIET", "blue"), ("CALM GENTLE CAREFUL SASSY", "green"),
                     ("TIMID HASTY JOLLY NAIVE", "pink"), ("SERIOUS", "cyan")):
    for nature in stat.split():
        ALIASES[nature + "MINT"] = f"item/mints/mint_{colour}.png"
# X items of every strength share the X item's picture (X Attack 2 -> X Attack).
for base, art in (("XATTACK", "xattack"), ("XDEFENSE", "xdefense"), ("XSPATK", "xspecialattack"),
                  ("XSPDEF", "xspecialdefense"), ("XSPEED", "xspeed"), ("XACCURACY", "xaccuracy"),
                  ("DIREHIT", "direhit")):
    for n in ("2", "3", "6"):
        ALIASES[base + n] = f"item/battleitems/{art}.png"
# Pockets whose leftovers get a generic picture rather than none.
FALLBACK = {5: "item/berries/oranberry.png", 3: "item/pokeballs/poke_ball.png", 6: "item/mail/orangemail.png",
            7: "item/battleitems/guardspec.png", 8: "item/keyitems/oval_charm.png"}


def norm(text):
    return re.sub(r"[^a-z0-9]", "", text.lower())


def query(db, sql):
    out = subprocess.run(['docker', 'exec', '-i', 'ac-database', 'sh', '-c',
                          'MYSQL_PWD="$MYSQL_ROOT_PASSWORD" exec mysql -uroot -NB --default-character-set=utf8mb4 ' + db],
                         input=sql, capture_output=True, text=True, encoding='utf-8', check=True).stdout
    return [line.split('\t') for line in out.splitlines()]


def textures(root):
    """normalized stem -> relative path; item/ wins over other folders, shorter paths over longer."""
    found = {}
    for folder, _, names in os.walk(root):
        for name in names:
            if not name.lower().endswith('.png'):
                continue
            rel = os.path.relpath(os.path.join(folder, name), root).replace('\\', '/')
            key = norm(name[:-4])
            rank = (0 if rel.startswith('item/') else 1, rel.count('/'), len(rel))
            if key not in found or rank < found[key][0]:
                found[key] = (rank, rel)
    return {k: v[1] for k, v in found.items()}


def machine_types(db):
    """TM/HM item -> its move's type, from src/BattlemonTms.h and the catalog."""
    header = open(os.path.join(ROOT, 'src', 'BattlemonTms.h'), encoding='utf-8').read()
    pairs = re.findall(r'\{"((?:TM|HM)\d+)", "([A-Z0-9]+)"\}', header)
    types = dict(query(db, 'SELECT internal_name, type FROM battlemon_moves;'))
    return {item: types.get(move, 'NORMAL').lower() for item, move in pairs}


def match(root, db):
    tex = textures(root)
    machines = machine_types(db)
    out, misses = {}, []
    for ident, internal, name, pocket in query(db, 'SELECT id, internal_name, name, pocket FROM battlemon_items ORDER BY id;'):
        pocket = int(pocket or 0)
        rel = ALIASES.get(internal) or tex.get(norm(internal)) or tex.get(norm(name))
        if not rel and internal in machines:
            kind = internal[:2].lower()
            rel = tex.get(kind + machines[internal]) or tex.get('tm' + machines[internal]) or tex.get('tmnormal')
        if not rel and re.fullmatch(r'TR\d+', internal):
            rel = tex.get('trnormal')
        if not rel and pocket in FALLBACK:
            rel = FALLBACK[pocket]
        if rel:
            assert os.path.isfile(os.path.join(root, rel)), (internal, rel)
            out[internal] = rel
        else:
            misses.append((int(ident), internal, name, pocket))
    return out, misses


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--pixelmon', default=DEFAULT)
    ap.add_argument('--db', default='housing_dev_world')
    ap.add_argument('--json')
    args = ap.parse_args()
    out, misses = match(args.pixelmon, args.db)
    for m in misses:
        print('miss', *m)
    print(f'{len(out)} matched, {len(misses)} missing')
    if args.json:
        with open(args.json, 'w', encoding='utf-8') as fh:
            json.dump(out, fh, indent=1, sort_keys=True)
    return 0


if __name__ == '__main__':
    sys.exit(main())
