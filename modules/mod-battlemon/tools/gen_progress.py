#!/usr/bin/env python3
"""Battlemon achievements and daily / weekly quests: one list, written to every place that needs it.

    python tools/gen_progress.py

Writes
  src/BattlemonProgress.h                                         achievement thresholds and quest-credit ids (C++)
  data/sql/db-world/base/2026_11_26_06_battlemon_progress.sql    achievement_dbc / achievement_category_dbc rows,
                                                                  quest-credit creatures, quests, pools, givers
tools/stage_achievements.py imports ACHIEVEMENTS, CATEGORY and ICONS from here for the client's DBC rows.

Achievements are one-shot (no criteria): the server counts (catches, shinies, eggs hatched, badges, trainers beaten,
Pokedex species, Hall of Fame) and completes them (BattlemonMgr::CheckAchievements). Quest objectives are "kill
credit" for invisible creature entries the server hands out on Battlemon events (KilledMonsterCredit); the quest log
shows each objective's ObjectiveText. Quest text is ASCII: deploy SQL goes through mysql without a charset.
"""
import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HEADER = os.path.join(ROOT, 'src', 'BattlemonProgress.h')
SQL = os.path.join(ROOT, 'data', 'sql', 'db-world', 'base', '2026_11_26_06_battlemon_progress.sql')

CATEGORY = (15300, 'Battlemon')   # top-level achievement category
ICON_BASE = 96000                 # SpellIcon ids for the achievement icons (client registry overlay)
# Achievement icons: SpellIcon name (Interface\Icons\<name>.blp) -> Pixelmon texture for the ones not already
# installed as item icons by tools/stage_item_icons.py (those are BM_<ITEM>).
EXTRA_ICONS = {
    'BM_ACH_BADGE1': 'item/badges/boulderbadge.png',
    'BM_ACH_BADGE4': 'item/badges/cascadebadge.png',
    'BM_ACH_BADGE8': 'item/badges/earthbadge.png',
    'BM_ACH_CHAMPION': 'item/badges/goldbravesymbol.png',
    'BM_ACH_DEX': 'item/keyitems/catching_charm.png',
}
# id, stat, need, title, description, points, icon. need 0 for DEX means "every species that counts".
# Within a stat the ids rise with need; each one supersedes the one before (the UI shows them as a series).
ACHIEVEMENTS = [
    (9600, 'CATCHES', 1, 'Gotcha!', 'Catch a wild Pokemon.', 10, 'BM_POKEBALL'),
    (9601, 'CATCHES', 25, 'Catching On', 'Catch 25 wild Pokemon.', 10, 'BM_GREATBALL'),
    (9602, 'CATCHES', 100, 'Pokemon Collector', 'Catch 100 wild Pokemon.', 10, 'BM_ULTRABALL'),
    (9603, 'CATCHES', 250, 'Seasoned Catcher', 'Catch 250 wild Pokemon.', 20, 'BM_DUSKBALL'),
    (9604, 'CATCHES', 500, 'Master Catcher', 'Catch 500 wild Pokemon.', 20, 'BM_QUICKBALL'),
    (9605, 'CATCHES', 1000, "Gotta Catch 'Em All", 'Catch 1,000 wild Pokemon.', 25, 'BM_MASTERBALL'),
    (9610, 'SHINIES', 1, 'Something Shiny', 'Catch a shiny Pokemon.', 10, 'BM_SHINYSTONE'),
    (9611, 'SHINIES', 10, 'Shiny Hunter', 'Catch 10 shiny Pokemon.', 20, 'BM_STARPIECE'),
    (9612, 'SHINIES', 50, 'Shining Legend', 'Catch 50 shiny Pokemon.', 25, 'BM_SHINYCHARM'),
    (9620, 'HATCHED', 1, 'Oh? An Egg!', 'Hatch a Pokemon egg.', 10, 'BM_LUCKYEGG'),
    (9621, 'HATCHED', 10, 'Egg Hatcher', 'Hatch 10 Pokemon eggs.', 10, 'BM_OVALSTONE'),
    (9622, 'HATCHED', 50, 'Breeding Expert', 'Hatch 50 Pokemon eggs.', 20, 'BM_DESTINYKNOT'),
    (9630, 'BADGES', 1, 'First Badge', 'Earn a gym badge.', 10, 'BM_ACH_BADGE1'),
    (9631, 'BADGES', 4, 'Halfway There', 'Earn four gym badges.', 10, 'BM_ACH_BADGE4'),
    (9632, 'BADGES', 8, 'All Eight Badges', 'Earn all eight gym badges.', 20, 'BM_ACH_BADGE8'),
    (9633, 'CHAMPION', 1, 'Pokemon Champion', 'Defeat the Elite Four and the Champion.', 25, 'BM_ACH_CHAMPION'),
    (9640, 'TRAINERS', 10, 'Up-and-Coming Trainer', 'Defeat 10 different trainers.', 10, 'BM_MUSCLEBAND'),
    (9641, 'TRAINERS', 50, 'Veteran Trainer', 'Defeat 50 different trainers.', 10, 'BM_EXPERTBELT'),
    (9642, 'TRAINERS', 150, 'Ace Trainer', 'Defeat 150 different trainers.', 20, 'BM_CHOICEBAND'),
    (9645, 'DEX', 50, 'Pokedex: 50', 'Own 50 different species.', 10, 'BM_ACH_DEX'),
    (9646, 'DEX', 150, 'Pokedex: 150', 'Own 150 different species.', 10, 'BM_ACH_DEX'),
    (9647, 'DEX', 400, 'Pokedex: 400', 'Own 400 different species.', 20, 'BM_ACH_DEX'),
    (9648, 'DEX', 0, 'Pokedex Complete', 'Own every species that lives in the wild (legendaries and mythicals aside).',
     25, 'BM_SHINYCHARM'),
]
STATS = ['CATCHES', 'SHINIES', 'HATCHED', 'BADGES', 'CHAMPION', 'TRAINERS', 'DEX']

# Quest credit: invisible creature entries; the server credits them on Battlemon events.
TYPES = ['NORMAL', 'FIRE', 'WATER', 'ELECTRIC', 'GRASS', 'ICE', 'FIGHTING', 'POISON', 'GROUND', 'FLYING', 'PSYCHIC',
         'BUG', 'ROCK', 'GHOST', 'DRAGON', 'DARK', 'STEEL', 'FAIRY']
CREDIT_TYPE_BASE = 967001  # + index in TYPES: caught a Pokemon of that type
CREDITS = {
    'CATCH': (967020, 'Pokemon caught'),
    'WILD_WIN': (967021, 'Wild battles won'),
    'TRAINER': (967022, 'Trainers defeated'),
    'HATCH': (967023, 'Eggs hatched'),
    'EVOLVE': (967024, 'Pokemon evolved'),
    'DUEL': (967025, 'Duels won against players'),
    'NIGHT': (967028, 'Pokemon caught at night'),
    'OUTBREAK': (967029, 'Outbreak Pokemon caught'),
    'WALK': (967030, 'Hundreds of yards walked with your follower'),
}
WALK_CREDIT_YARDS = 100
QUEST_GIVERS = [900598, 951201, 951202]  # Center Attendant, the two gym Stewards
QUEST_FIRST, QUEST_LAST = 96000, 96099
POOL_DAILY, POOL_DAILY_TYPE, POOL_WEEKLY = 96100, 96101, 96102
DAILY_POINTS, WEEKLY_POINTS = 100, 500
FLAG_DAILY, FLAG_WEEKLY = 0x1000, 0x8000

# id, pool, title, credit key (or type name), count, objective text, story, reward item, amount, copper
QUESTS = [
    (96001, POOL_DAILY, 'Catch of the Day', 'CATCH', 5, 'Pokemon caught',
     'Fresh trainers always ask me how to fill a Pokedex. Show them how it is done: catch five wild Pokemon today.',
     'POKEBALL', 10, 50000),
    (96002, POOL_DAILY, 'Wild Practice', 'WILD_WIN', 5, 'Wild battles won',
     'A team grows strong by battling. Win five battles against wild Pokemon today.', 'SUPERPOTION', 3, 50000),
    (96003, POOL_DAILY, 'Trainer Rounds', 'TRAINER', 2, 'Trainers defeated',
     'Trainers wander every road out there, itching for a battle. Defeat two of them today.', 'EXPCANDYM', 1, 50000),
    (96004, POOL_DAILY, 'Egg Watch', 'HATCH', 1, 'Eggs hatched',
     'An egg needs a trainer who keeps moving. Hatch one today; the Day Care can help you get one.', 'RARECANDY', 1,
     50000),
    (96005, POOL_DAILY, 'Out for a Walk', 'WALK', 20, 'Hundreds of yards walked with your follower',
     'Pokemon love a good walk. Walk two thousand yards with a Pokemon following you today.', 'SOOTHEBELL', 1, 50000),
    (96006, POOL_DAILY, 'Night Owls', 'NIGHT', 2, 'Pokemon caught at night',
     'Some Pokemon only come out after dark. Catch two of them between eight in the evening and four in the morning.',
     'DUSKBALL', 5, 50000),
    (96007, POOL_DAILY, 'Growing Up', 'EVOLVE', 1, 'Pokemon evolved',
     'Nothing beats watching a Pokemon evolve. Evolve one of yours today.', 'EXPCANDYL', 1, 50000),
] + [
    (96010 + i, POOL_DAILY_TYPE, t.capitalize() + ' Specialist', t, 3, t.capitalize() + '-type Pokemon caught',
     f'Researchers want fresh notes on {t.capitalize()}-type Pokemon. Catch three of them today.', 'GREATBALL', 5,
     50000)
    for i, t in enumerate(TYPES)
] + [
    (96030, POOL_WEEKLY, 'The Big Catch', 'CATCH', 30, 'Pokemon caught',
     'This week, show the region what a real collector looks like: catch thirty wild Pokemon.', 'ULTRABALL', 10,
     250000),
    (96031, POOL_WEEKLY, 'Road Warrior', 'TRAINER', 10, 'Trainers defeated',
     'Ten trainers this week. Beat them all and come back.', 'RARECANDY', 3, 250000),
    (96032, POOL_WEEKLY, 'Egg Marathon', 'HATCH', 5, 'Eggs hatched',
     'Five eggs, five new friends. Hatch them this week.', 'BOTTLECAP', 1, 250000),
    (96033, POOL_WEEKLY, 'Prove Yourself', 'DUEL', 3, 'Duels won against players',
     'Beating wild Pokemon is one thing. Win three duels against other trainers this week.', 'EXPCANDYXL', 1,
     250000),
    (96034, POOL_WEEKLY, 'Outbreak Response', 'OUTBREAK', 5, 'Outbreak Pokemon caught',
     'When an outbreak is reported, be there. Catch five outbreak Pokemon this week.', 'QUICKBALL', 10, 250000),
    (96035, POOL_WEEKLY, 'Long Road', 'WALK', 200, 'Hundreds of yards walked with your follower',
     'Twenty thousand yards with a Pokemon by your side. It will love you for it.', 'LUXURYBALL', 5, 250000),
    (96036, POOL_WEEKLY, 'Evolution Week', 'EVOLVE', 5, 'Pokemon evolved',
     'Evolve five Pokemon this week.', 'RARECANDY', 3, 250000),
]
POOLS = [(POOL_DAILY, 2, 'Battlemon daily quests'), (POOL_DAILY_TYPE, 1, 'Battlemon daily type quest'),
         (POOL_WEEKLY, 2, 'Battlemon weekly quests')]


def credit_of(key):
    return CREDIT_TYPE_BASE + TYPES.index(key) if key in TYPES else CREDITS[key][0]


def q(text):
    assert text.isascii(), text
    return "'" + text.replace("\\", "\\\\").replace("'", "''") + "'"


def write_header():
    lines = [
        '#ifndef BATTLEMON_PROGRESS_H',
        '#define BATTLEMON_PROGRESS_H',
        '',
        '// Written by tools/gen_progress.py; edit the lists there and re-run it.',
        '#include <cstdint>',
        '',
        'namespace BattlemonProgress',
        '{',
        'enum Stat : uint8_t',
        '{',
    ] + [f'    {s},' for s in STATS] + [
        '};',
        '',
        'struct Achievement',
        '{',
        '    uint32_t id;',
        '    Stat stat;',
        '    uint32_t need; // DEX 0: every species the Shiny Charm asks for',
        '};',
        '',
        'inline constexpr Achievement ACHIEVEMENTS[] = {',
    ] + [f'    {{ {a[0]}, {a[1]}, {a[2]} }}, // {a[3]}' for a in ACHIEVEMENTS] + [
        '};',
        '',
        '// Quest credit creatures (world creature_template): KilledMonsterCredit on Battlemon events.',
        f'constexpr uint32_t CREDIT_TYPE_BASE = {CREDIT_TYPE_BASE}; // + index in TYPES: caught one of that type',
        'inline constexpr char const* TYPES[] = { ' + ', '.join(f'"{t}"' for t in TYPES) + ' };',
    ] + [f'constexpr uint32_t CREDIT_{k} = {v[0]}; // {v[1]}' for k, v in CREDITS.items()] + [
        f'constexpr uint32_t WALK_CREDIT_YARDS = {WALK_CREDIT_YARDS};',
        '',
        '// Battlemon Points for turning in a Battlemon quest (ids QUEST_FIRST-QUEST_LAST).',
        f'constexpr uint32_t QUEST_FIRST = {QUEST_FIRST};',
        f'constexpr uint32_t QUEST_LAST = {QUEST_LAST};',
        f'constexpr uint32_t DAILY_POINTS = {DAILY_POINTS};',
        f'constexpr uint32_t WEEKLY_POINTS = {WEEKLY_POINTS};',
        '}',
        '',
        '#endif',
        '',
    ]
    with open(HEADER, 'w', encoding='ascii', newline='\n') as fh:
        fh.write('\n'.join(lines))


def write_sql():
    out = [
        '-- Battlemon achievements and daily / weekly quests (acore_world), written by tools/gen_progress.py; re-run it',
        '-- instead of editing. The client needs the achievements too: tools/stage_achievements.py.',
        '',
        '-- Achievements: a "Battlemon" category; no criteria, the server completes them (BattlemonMgr::CheckAchievements).',
        f'DELETE FROM `achievement_category_dbc` WHERE `ID` = {CATEGORY[0]};',
        f'INSERT INTO `achievement_category_dbc` (`ID`, `Parent`, `Name_Lang_enUS`, `Name_Lang_Mask`, `Ui_Order`) VALUES '
        f'({CATEGORY[0]}, -1, {q(CATEGORY[1])}, 16712190, 11);',
        f'DELETE FROM `achievement_dbc` WHERE `ID` BETWEEN {ACHIEVEMENTS[0][0]} AND {ACHIEVEMENTS[-1][0]};',
        'INSERT INTO `achievement_dbc` (`ID`, `Faction`, `Instance_Id`, `Supercedes`, `Title_Lang_enUS`, `Title_Lang_Mask`,'
        ' `Description_Lang_enUS`, `Description_Lang_Mask`, `Category`, `Points`, `Ui_Order`, `Flags`, `IconID`,'
        ' `Reward_Lang_Mask`, `Minimum_Criteria`, `Shares_Criteria`) VALUES',
    ]
    rows, previous, icons = [], {}, icon_ids()
    for order, (aid, stat, need, title, desc, points, icon) in enumerate(ACHIEVEMENTS, 1):
        rows.append(f'({aid}, -1, -1, {previous.get(stat, 0)}, {q(title)}, 16712190, {q(desc)}, 16712190, '
                    f'{CATEGORY[0]}, {points}, {order}, 0, {icons[icon]}, 16712190, 0, 0)')
        previous[stat] = aid
    out.append(',\n'.join(rows) + ';')
    out += [
        '',
        '-- Quest credit: invisible creatures the server credits on Battlemon events (never spawned).',
        "DELETE FROM `creature_template_model` WHERE `CreatureID` BETWEEN 967000 AND 967099;",
        "DELETE FROM `creature_template` WHERE `entry` BETWEEN 967000 AND 967099;",
        'INSERT INTO `creature_template` (`entry`, `name`, `subname`, `minlevel`, `maxlevel`, `faction`, `unit_class`, '
        '`flags_extra`) VALUES',
    ]
    credits = [(CREDIT_TYPE_BASE + i, t.capitalize() + '-type Pokemon caught') for i, t in enumerate(TYPES)]
    credits += list(CREDITS.values())
    out.append(',\n'.join(f"({e}, {q(n)}, 'Battlemon quest credit', 1, 1, 35, 1, 128)" for e, n in credits) + ';')
    out.append('INSERT INTO `creature_template_model` (`CreatureID`, `Idx`, `CreatureDisplayID`, `DisplayScale`, '
               '`Probability`) VALUES')
    out.append(',\n'.join(f'({e}, 0, 11686, 1, 1)' for e, _ in credits) + ';')

    ids = ', '.join(str(x[0]) for x in QUESTS)
    givers = ', '.join(map(str, QUEST_GIVERS))
    out += [
        '',
        '-- Quests: given and taken at the Center Attendant and the gym Stewards; pools rotate them (daily: two general and',
        '-- one type quest a day; weekly: two). Rewards: the Battlemon item as a WoW item (put it in the Battlemon bag from',
        '-- the Bag screen or by right-clicking it), some gold, and Battlemon Points on turn-in (BattlemonProgress.h).',
        f'DELETE FROM `creature_queststarter` WHERE `quest` BETWEEN {QUEST_FIRST} AND {QUEST_LAST};',
        f'DELETE FROM `creature_questender` WHERE `quest` BETWEEN {QUEST_FIRST} AND {QUEST_LAST};',
        f'DELETE FROM `pool_quest` WHERE `entry` BETWEEN {QUEST_FIRST} AND {QUEST_LAST};',
        f'DELETE FROM `pool_template` WHERE `entry` IN ({POOL_DAILY}, {POOL_DAILY_TYPE}, {POOL_WEEKLY});',
        f'DELETE FROM `quest_offer_reward` WHERE `ID` BETWEEN {QUEST_FIRST} AND {QUEST_LAST};',
        f'DELETE FROM `quest_request_items` WHERE `ID` BETWEEN {QUEST_FIRST} AND {QUEST_LAST};',
        f'DELETE FROM `quest_template` WHERE `ID` BETWEEN {QUEST_FIRST} AND {QUEST_LAST};',
    ]
    for (qid, pool, title, key, count, objective, story, item, amount, copper) in QUESTS:
        weekly = pool == POOL_WEEKLY
        kind = 'Weekly' if weekly else 'Daily'
        points = WEEKLY_POINTS if weekly else DAILY_POINTS
        log = f'{objective}: {count}. Reward: {points} Battlemon Points.'
        out.append(
            'INSERT INTO `quest_template` (`ID`, `QuestType`, `QuestLevel`, `MinLevel`, `QuestSortID`, `Flags`, '
            '`RewardMoney`, `RewardItem1`, `RewardAmount1`, `LogTitle`, `LogDescription`, `QuestDescription`, '
            '`QuestCompletionLog`, `RequiredNpcOrGo1`, `RequiredNpcOrGoCount1`, `ObjectiveText1`, `VerifiedBuild`) '
            f'SELECT {qid}, 2, -1, 1, 0, {FLAG_WEEKLY if weekly else FLAG_DAILY}, {copper}, 965000 + i.`id`, {amount}, '
            f'{q("Battlemon " + kind + ": " + title)}, {q(log)}, {q(story)}, {q("Return to a Battlemon Center or Steward.")}, '
            f'{credit_of(key)}, {count}, {q(objective)}, 12340 '
            f"FROM `battlemon_items` i WHERE i.`internal_name` = {q(item)};")
    out.append('INSERT INTO `quest_offer_reward` (`ID`, `RewardText`) VALUES')
    out.append(',\n'.join(f"({x[0]}, 'Well done! Your Pokemon are proud of you, and so am I.')" for x in QUESTS) + ';')
    out.append('INSERT INTO `quest_request_items` (`ID`, `CompletionText`) VALUES')
    out.append(',\n'.join(f"({x[0]}, 'How is it going out there?')" for x in QUESTS) + ';')
    out.append('INSERT INTO `pool_template` (`entry`, `max_limit`, `description`) VALUES')
    out.append(',\n'.join(f'({e}, {n}, {q(d)})' for e, n, d in POOLS) + ';')
    out.append('INSERT INTO `pool_quest` (`entry`, `pool_entry`, `description`) VALUES')
    out.append(',\n'.join(f'({x[0]}, {x[1]}, {q(x[2])})' for x in QUESTS) + ';')
    out.append('INSERT INTO `creature_queststarter` (`id`, `quest`) VALUES')
    out.append(',\n'.join(f'({g}, {x[0]})' for g in QUEST_GIVERS for x in QUESTS) + ';')
    out.append('INSERT INTO `creature_questender` (`id`, `quest`) VALUES')
    out.append(',\n'.join(f'({g}, {x[0]})' for g in QUEST_GIVERS for x in QUESTS) + ';')
    out.append(f'UPDATE `creature_template` SET `npcflag` = `npcflag` | 2 WHERE `entry` IN ({givers});')
    out.append(f'-- {len(QUESTS)} quests: {ids}')
    with open(SQL, 'w', encoding='ascii', newline='\n') as fh:
        fh.write('\n'.join(out) + '\n')


def icon_ids():
    """SpellIcon id per icon name, in first-use order from ICON_BASE."""
    out = {}
    for a in ACHIEVEMENTS:
        out.setdefault(a[6], ICON_BASE + len(out))
    return out


def main():
    assert len({a[0] for a in ACHIEVEMENTS}) == len(ACHIEVEMENTS)
    assert all(a[1] in STATS for a in ACHIEVEMENTS)
    assert len({x[0] for x in QUESTS}) == len(QUESTS) and all(QUEST_FIRST <= x[0] <= QUEST_LAST for x in QUESTS)
    write_header()
    write_sql()
    print(f'{len(ACHIEVEMENTS)} achievements, {len(QUESTS)} quests -> {HEADER}, {SQL}')


if __name__ == '__main__':
    main()
