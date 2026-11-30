#!/usr/bin/env python3
"""Complete the move catalog from a Pokemon Showdown checkout (data/*.ts read as text).

    python tools/import_moves_complete.py <path-to-pokemon-showdown>

Writes two world SQL files:
* 2026_11_26_00_battlemon_moves_complete.sql: every mainline move the catalog lacks (Gen 9, the Let's Go partner moves,
  the Starmobile torques, Power Shift, Nihil Light, Struggle) with the battle-engine function code chosen for it in
  EFFECTS below, and the existing moves whose numbers changed in Gen 9 (Recover's PP, Swords Dance's PP, Mist Ball...).
  Z-Moves and Max / G-Max moves are left out: they only exist with those battle gimmicks. The sixteen typed Hidden
  Powers are one move here (its type comes from the IVs).
* 2026_11_26_01_battlemon_learnsets_new_moves.sql: who learns the new moves. Level-up rows use the newest generation
  that lists a level; TM, tutor and event-free egg sources go to the tutor pool (eggs also to the egg-move table).
  A Showdown forme's moves go to its species, or to the form's own pool for the Alolan and Galarian forms that have one.
Both are safe to run repeatedly. Every move in EFFECTS must exist in Showdown and every new move must be in EFFECTS.
"""
import os
import re
import sys

from import_showdown import entries, read, scalar, pairs

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SQL_DIR = os.path.join(ROOT, 'data', 'sql', 'db-world', 'base')

TARGET = {'normal': 'NearOther', 'self': 'User', 'adjacentAlly': 'NearAlly', 'adjacentFoe': 'NearFoe',
          'allAdjacentFoes': 'AllNearFoes', 'allAdjacent': 'AllNearOthers', 'randomNormal': 'RandomNearFoe',
          'any': 'Other', 'allySide': 'UserSide', 'foeSide': 'FoeSide', 'all': 'BothSides', 'allies': 'UserAndAllies',
          'scripted': 'NearOther'}
FLAG = {'contact': 'Contact', 'protect': 'CanProtect', 'mirror': 'CanMirrorMove', 'punch': 'Punching',
        'bite': 'Biting', 'sound': 'Sound', 'powder': 'Powder', 'pulse': 'Pulse', 'bullet': 'Bomb',
        'dance': 'Dance', 'defrost': 'ThawsUser', 'nometronome': 'CannotMetronome', 'slicing': 'Slicing',
        'wind': 'Wind'}

# Showdown id -> (function code, effect chance or None to take Showdown's). Codes the engine already had are reused;
# the new ones are handled in src/BattlemonMovesExtra.cpp.
EFFECTS = {
    'alluringvoice': ('ConfuseTargetIfTargetStatsRaisedThisTurn', 0),
    'aquastep': ('RaiseUserSpeed1', None),
    'armorcannon': ('LowerUserDefSpDef1', 0),
    'axekick': ('ConfuseTargetCrashDamageIfFails', None),
    'baddybad': ('StartWeakenPhysicalDamageAgainstUserSideDamagingMove', 0),
    'barbbarrage': ('PoisonTargetDoublePowerIfTargetPoisoned', None),
    'bittermalice': ('LowerTargetAttack1', None),
    'blazingtorque': ('BurnTarget', None),
    'bleakwindstorm': ('LowerTargetSpeed1AlwaysHitsInRain', None),
    'bouncybubble': ('HealUserByHalfOfDamageDone', 0),
    'burningbulwark': ('ProtectUserBurningBulwark', 0),
    'buzzybuzz': ('ParalyzeTarget', None),
    'ceaselessedge': ('AddSpikesToFoeSideDamagingMove', 0),
    'chillingwater': ('LowerTargetAttack1', None),
    'chillyreception': ('StartHailWeatherSwitchOutUser', 0),
    'chloroblast': ('UserLosesHalfOfTotalHP', 0),
    'collisioncourse': ('IncreasePowerIfSuperEffective', 0),
    'combattorque': ('ParalyzeTarget', None),
    'comeuppance': ('CounterDamagePlusHalf', 0),
    'direclaw': ('PoisonParalyzeOrSleepTarget', None),
    'doodle': ('SetUserAndAllyAbilityToTargetAbility', 0),
    'doubleshock': ('UserLosesElectricType', 0),
    'dragoncheer': ('RaiseAllyCriticalHitRate', 0),
    'electrodrift': ('IncreasePowerIfSuperEffective', 0),
    'electroshot': ('TwoTurnAttackChargeRaiseUserSpAtk1OneTurnInRain', 0),
    'esperwing': ('RaiseUserSpeed1', None),
    'ficklebeam': ('RandomlyDoublePower', 0),
    'filletaway': ('RaiseUserAtkSpAtkSpd2LoseHalfOfTotalHP', 0),
    'floatyfall': ('FlinchTarget', None),
    'freezyfrost': ('ResetAllBattlersStatStages', 0),
    'glaiverush': ('UserVulnerableUntilNextAction', 0),
    'glitzyglow': ('StartWeakenSpecialDamageAgainstUserSideDamagingMove', 0),
    'hardpress': ('PowerHigherWithTargetHPMax100', 0),
    'headlongrush': ('LowerUserDefSpDef1', 0),
    'hydrosteam': ('IncreasePowerInSun', 0),
    'icespinner': ('RemoveTerrainDamagingMove', 0),
    'infernalparade': ('BurnTargetDoublePowerIfTargetStatusProblem', None),
    'ivycudgel': ('TypeDependsOnUserOgerponForm', 0),
    'lastrespects': ('PowerHigherWithFaintedAllies', 0),
    'luminacrash': ('LowerTargetSpDef2', None),
    'lunarblessing': ('HealUserAndAlliesQuarterOfTotalHPCureStatus', 0),
    'magicaltorque': ('ConfuseTarget', None),
    'makeitrain': ('LowerUserSpAtk1', 0),
    'matchagotcha': ('HealUserByHalfOfDamageDoneBurnTarget', 0),
    'mortalspin': ('PoisonTargetRemoveUserBindingAndEntryHazards', 0),
    'mysticalpower': ('RaiseUserSpAtk1', None),
    'nihillight': ('IgnoreTargetDefSpDefEvaStatStages', 0),
    'noxioustorque': ('PoisonTarget', None),
    'orderup': ('None', 0),
    'pikapapow': ('PowerHigherWithUserHappiness', 0),
    'populationbomb': ('HitTenTimes', 0),
    'pounce': ('LowerTargetSpeed1', None),
    'powershift': ('UserSwapBaseAtkDef', 0),
    'psyblade': ('IncreasePowerInElectricTerrain', 0),
    'psychicnoise': ('DisableTargetHealingMoves2Turns', None),
    'psyshieldbash': ('RaiseUserDefense1', None),
    'ragefist': ('PowerHigherWithUserTimesHit', 0),
    'ragingbull': ('RemoveScreensTypeDependsOnUserForm', 0),
    'ragingfury': ('MultiTurnAttackConfuseUserAtEnd', 0),
    'revivalblessing': ('RevivePokemonHalfHP', 0),
    'ruination': ('FixedDamageHalfTargetHP', 0),
    'saltcure': ('StartSaltCureTarget', 0),
    'sandsearstorm': ('BurnTargetAlwaysHitsInRain', None),
    'sappyseed': ('StartLeechSeedTarget', 0),
    'shedtail': ('UserMakeSubstituteSwitchOut', 0),
    'silktrap': ('ProtectUserSilkTrap', 0),
    'sizzlyslide': ('BurnTarget', None),
    'snowscape': ('StartHailWeather', 0),
    'sparklyswirl': ('CureUserPartyStatus', 0),
    'spicyextract': ('RaiseTargetAttack2LowerTargetDefense2', 0),
    'spinout': ('LowerUserSpeed2', 0),
    'splishysplash': ('ParalyzeTarget', None),
    'springtidestorm': ('LowerTargetAttack1', None),
    'stoneaxe': ('AddStealthRocksToFoeSideDamagingMove', 0),
    'struggle': ('StruggleRecoil', 0),
    'supercellslam': ('CrashDamageIfFails', 0),
    'syrupbomb': ('StartLowerTargetSpeed1EachTurn', 0),
    'takeheart': ('RaiseUserSpAtkSpDef1CureStatus', 0),
    'temperflare': ('DoublePowerIfUserLastMoveFailed', 0),
    'terablast': ('None', 0),
    'terastarstorm': ('None', 0),
    'thunderclap': ('FailsIfTargetActed', 0),
    'tidyup': ('RaiseUserAtkSpd1RemoveHazardsAndSubstitutes', 0),
    'torchsong': ('RaiseUserSpAtk1', None),
    'trailblaze': ('RaiseUserSpeed1', None),
    'triplearrows': ('LowerTargetDefense1FlinchTargetTripleArrows', 0),
    'upperhand': ('FlinchTargetFailsIfTargetActed', None),
    'veeveevolley': ('PowerHigherWithUserHappiness', 0),
    'wavecrash': ('RecoilThirdOfDamageDealt', 0),
    'wickedtorque': ('SleepTarget', None),
    'wildboltstorm': ('ParalyzeTargetAlwaysHitsInRain', None),
    'zippyzap': ('RaiseUserEvasion1', None),
}

# Existing moves whose Gen 9 numbers differ. Power Trip's power stays 1 (the catalog's marker for variable power).
GEN9_FIX = ['POWDER', 'WICKEDBLOW', 'ROOST', 'GRASSYGLIDE', 'SHOREUP', 'GLACIALLANCE', 'MILKDRINK', 'RECOVER',
            'SLACKOFF', 'SOFTBOILED', 'SWORDSDANCE', 'LUSTERPURGE', 'MISTBALL', 'REST', 'WONDERROOM']

# Alolan / Galarian forms that have their own move pools (battlemon_form_moves): Showdown forme suffix -> form name prefix.
REGIONAL = {'alola': 'Alolan ', 'galar': 'Galarian '}


def sql(s):
    return "'" + str(s).replace("\\", "\\\\").replace("'", "''") + "'"


def chunks(rows, size=200):
    for i in range(0, len(rows), size):
        yield rows[i:i + size]


def wanted(mid, mv, catalog):
    if (scalar(mv.get('num', '0')) or 0) <= 0 or mid.upper() in catalog or mid.startswith('hiddenpower'):
        return False
    return 'isZ' not in mv and 'isMax' not in mv


def move_row(mid, mv, text):
    code, chance = EFFECTS[mid]
    if chance is None:
        m = re.search(r'chance:\s*(\d+)', mv.get('secondary', '') + mv.get('secondaries', ''))
        chance = int(m.group(1)) if m else 100
    flags = [FLAG[f] for f in re.findall(r'(\w+):\s*1', mv.get('flags', '')) if f in FLAG]
    if int(scalar(mv.get('critRatio', '1'))) >= 2:
        flags.append('HighCriticalHitRate')
    acc = scalar(mv['accuracy'])
    power = scalar(mv['basePower'])
    if power == 0 and scalar(mv['category']) != 'Status':
        power = 1  # the catalog's marker for "power decided in battle"
    desc = scalar(text[mid].get('shortDesc', "''")) if mid in text else ''
    # ASCII only: the deploy scripts feed SQL to mysql without a character set, so "2× power" is written "2x power".
    desc = desc.replace('×', 'x').encode('ascii', 'replace').decode('ascii')
    return [mid.upper(), scalar(mv['name']), scalar(mv['type']).upper(), scalar(mv['category']), power,
            0 if acc is True else acc, scalar(mv['pp']), TARGET[scalar(mv['target'])], code, ','.join(flags),
            scalar(mv.get('priority', '0')), chance, desc]


def learn_sources(raw):
    """[(gen, kind, level)] from one learnset entry: ["9L15", "9M", "8E"]."""
    return [(int(g), k, int(l or 0)) for g, k, l in re.findall(r'"(\d)([LMTES])(\d*)', raw)]


def learnsets(path):
    """showdown id -> {move: raw sources} (only the learnset block)."""
    out, cur, inside = {}, None, False
    for line in open(path, encoding='utf-8'):
        m = re.match(r'^\t(\w+): \{$', line)
        if m:
            cur, inside = m.group(1), False
            continue
        if cur and re.match(r'^\t\tlearnset: \{', line):
            inside = True
            out[cur] = {}
            continue
        if inside and re.match(r'^\t\t\},?$', line):
            inside = False
            continue
        if inside:
            m = re.match(r'^\t\t\t(\w+): \[(.*)\],?$', line)
            if m:
                out[cur][m.group(1)] = m.group(2)
    return out


def main():
    sd = os.path.join(sys.argv[1], 'data')
    moves = entries(read(os.path.join(sd, 'moves.ts')))
    text = entries(read(os.path.join(sd, 'text', 'moves.ts')))
    dex = entries(read(os.path.join(sd, 'pokedex.ts')))
    catalog = set(open(sys.argv[2]).read().split()) if len(sys.argv) > 2 else None
    if catalog is None:
        sys.exit('usage: import_moves_complete.py <showdown> <file with the catalog internal names, one per line>')

    new = sorted(mid for mid, mv in moves.items() if wanted(mid, mv, catalog))
    missing = [m for m in new if m not in EFFECTS]
    stale = [m for m in EFFECTS if m not in moves]
    assert not missing and not stale, (missing, stale)
    rows = [move_row(mid, moves[mid], text) for mid in new]

    lines = ['-- The rest of the mainline move catalog, from Pokemon Showdown. Written by tools/import_moves_complete.py;',
             '-- re-run the tool instead of editing. Safe to run repeatedly.', '']
    names = ', '.join(sql(r[0]) for r in rows)
    lines.append(f'DELETE FROM `battlemon_moves` WHERE `internal_name` IN ({names});')
    lines.append('SET @id := (SELECT COALESCE(MAX(`id`), 0) FROM `battlemon_moves`);')
    cols = ('`id`, `internal_name`, `name`, `type`, `move_category`, `power`, `accuracy`, `pp`, `target`, '
            '`function_code`, `flags`, `priority`, `effect_chance`, `description`')
    lines.append(f'INSERT INTO `battlemon_moves` ({cols}) VALUES')
    lines.append(',\n'.join('(@id := @id + 1, ' + ', '.join(sql(v) if isinstance(v, str) else str(v) for v in r) + ')'
                            for r in rows) + ';')
    lines.append('')
    lines.append('-- Gen 9 numbers for moves the catalog already had.')
    for name in GEN9_FIX:
        mv = moves[name.lower()]
        acc = scalar(mv['accuracy'])
        power = scalar(mv['basePower'])
        sets = [f"`pp` = {scalar(mv['pp'])}", f"`priority` = {scalar(mv.get('priority', '0'))}",
                f"`accuracy` = {0 if acc is True else acc}"]
        if power:
            sets.append(f'`power` = {power}')
        lines.append(f"UPDATE `battlemon_moves` SET {', '.join(sets)} WHERE `internal_name` = {sql(name)};")
    with open(os.path.join(SQL_DIR, '2026_11_26_00_battlemon_moves_complete.sql'), 'w', encoding='utf-8',
              newline='\n') as fh:
        fh.write('\n'.join(lines) + '\n')

    # ---- learnsets
    by_num = {}
    for sid, entry in dex.items():
        num = scalar(entry.get('num', '0')) or 0
        base = scalar(entry['baseSpecies']) if 'baseSpecies' in entry else None
        by_num[sid] = (num, scalar(entry.get('forme', "''")) if 'forme' in entry else '', base)
    learn = learnsets(os.path.join(sd, 'learnsets.ts'))
    level, tutor, egg, form_level, form_tutor = {}, set(), set(), {}, set()
    newset = set(new)
    for sid, moves_of in learn.items():
        if sid not in by_num:
            continue
        num, forme, base = by_num[sid]
        if num <= 0 or num > 1025:
            continue
        region = next((r for r in REGIONAL if forme.lower().startswith(r)), None) if forme else None
        for mid, raw in moves_of.items():
            if mid not in newset:
                continue
            src = learn_sources(raw)
            levels = [(g, l) for g, k, l in src if k == 'L']
            teach = any(k in 'MT' for g, k, l in src)
            from_egg = any(k == 'E' for g, k, l in src)
            key = (num, region, base) if region else None
            if levels:
                lvl = max(levels)[1]
                if key:
                    form_level[(key, mid)] = min(form_level.get((key, mid), lvl), lvl)
                else:
                    level[(num, mid)] = min(level.get((num, mid), lvl), lvl)
            if teach or from_egg or not levels:
                (form_tutor.add((key, mid)) if key else tutor.add((num, mid)))
            if from_egg and not key:
                egg.add((num, mid))

    upper = ', '.join(sql(m.upper()) for m in new)
    out = ['-- Who learns the moves added by 2026_11_26_00_battlemon_moves_complete.sql, from Pokemon Showdown',
           '-- learnsets. Written by tools/import_moves_complete.py. Safe to run repeatedly.', '']
    for table in ('battlemon_species_moves', 'battlemon_species_tutor_moves', 'battlemon_form_moves'):
        out.append(f'DELETE FROM `{table}` WHERE `move_internal_name` IN ({upper});')
    out.append(f'DELETE FROM `battlemon_species_egg_moves` WHERE `move_internal_name` IN ({upper});')
    out.append('SET @id := (SELECT COALESCE(MAX(`id`), 0) FROM `battlemon_species_moves`);')
    for part in chunks(sorted(level.items())):
        out.append('INSERT INTO `battlemon_species_moves` (`id`, `species_id`, `level`, `move_internal_name`) VALUES')
        out.append(',\n'.join(f'(@id := @id + 1, {n}, {max(1, l)}, {sql(m.upper())})' for (n, m), l in part) + ';')
    out.append('SET @id := (SELECT COALESCE(MAX(`id`), 0) FROM `battlemon_species_tutor_moves`);')
    for part in chunks(sorted(tutor)):
        out.append('INSERT INTO `battlemon_species_tutor_moves` (`id`, `species_id`, `move_internal_name`) VALUES')
        out.append(',\n'.join(f'(@id := @id + 1, {n}, {sql(m.upper())})' for n, m in part) + ';')
    for part in chunks(sorted(egg)):
        out.append('INSERT IGNORE INTO `battlemon_species_egg_moves` (`species_id`, `move_internal_name`) VALUES')
        out.append(',\n'.join(f'({n}, {sql(m.upper())})' for n, m in part) + ';')
    # Regional forms: only those whose form row already has its own pool, matched by name.
    out.append('SET @id := (SELECT COALESCE(MAX(`id`), 0) FROM `battlemon_form_moves`);')
    regional = [((n, r, b), m, 'level', l) for ((n, r, b), m), l in sorted(form_level.items())]
    regional += [((n, r, b), m, 'tutor', 0) for (n, r, b), m in sorted(form_tutor)]
    for (num, region, base), mid, method, lvl in regional:
        out.append(
            f"INSERT INTO `battlemon_form_moves` (`id`, `form_id`, `method`, `level`, `move_internal_name`) "
            f"SELECT @id := @id + 1, f.`id`, {sql(method)}, {max(1, lvl) if method == 'level' else 0}, "
            f"{sql(mid.upper())} FROM `battlemon_forms` f WHERE f.`species_id` = {num} AND f.`name` = "
            f"{sql(REGIONAL[region] + base)} AND EXISTS (SELECT 1 FROM `battlemon_form_moves` x WHERE "
            f"x.`form_id` = f.`id` AND x.`method` = {sql(method)}) LIMIT 1;")
    with open(os.path.join(SQL_DIR, '2026_11_26_01_battlemon_learnsets_new_moves.sql'), 'w', encoding='utf-8',
              newline='\n') as fh:
        fh.write('\n'.join(out) + '\n')

    learners = {m for (_, m) in level} | {m for (_, m) in tutor}
    print(f'{len(rows)} new moves, {len(GEN9_FIX)} Gen 9 fixes; level rows {len(level)}, tutor {len(tutor)}, '
          f'egg {len(egg)}, regional {len(regional)}; moves nobody learns: '
          f'{sorted(set(new) - learners - {m for (_, m) in form_level} - {m for (_, m) in form_tutor})}')


if __name__ == '__main__':
    main()
