#!/usr/bin/env python3
"""Dream Path Season 1 content: one definition, written out for the server and the client.

    python tools/dream_path.py write                        SQL for the world and characters DBs + SeasonPassRewards.lua
    python tools/dream_path.py stage --out <dir>            client Item.dbc rows so the new items show their icons
    python tools/dream_path.py install <dir>                (WoW closed) points the client at the staged registry

The tracks, Dream Crate, shop and achievements below are the whole season; edit them here and run `write` again.
New items clone a stock item and borrow an existing look, so the client needs only Item.dbc rows for them; the Dream
Crate and Dream Key bring their own icons (CRATE_ART), and the Experience Potion its own spell (POTION_SPELL).

Dream Crates are mod-esteria-crates editions: keys cost Dreamshards (esteria_crate_key.currency). Wings, spell emotes,
dances and Incarnation looks are crate unlocks now (src/SeasonPassDream.cpp, mod-esteria-emotes), so the characters
SQL takes away the wings and spell emotes everyone held and resets every Incarnation choice.
"""
import argparse
import hashlib
import io
import json
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
MODULE = HERE.parent
WORLD_SQL = MODULE / "data/sql/db-world/seasonpass_zz_season1_redesign.sql"
CHAR_SQL = MODULE / "data/sql/db-characters/seasonpass_zz_season1_redesign.sql"
CHAR_CRATES_SQL = MODULE / "data/sql/db-characters/seasonpass_zz_season1_crates.sql"  # applied after CHAR_SQL
LUA = MODULE / "SeasonPassUI/SeasonPassRewards.lua"
CLIENT = Path("G:/3.3.5a - Dev")
WOWDECOMP = Path("R:/Users/Zach/Documents/GitHub/wowdecomp")
STORM_DLL = WOWDECOMP / "Tools/MountStudio/runtime/backend/StormLib.dll"
# The client sorts patch archives case-insensitively, highest name first: 30 Z's outrank the stock archives.
ARCHIVE = "Patch-" + "Z" * 30 + "DreamCrate.MPQ"

DREAMSHARD = 900200  # the season currency; keep in step with SeasonPass.h
SIGIL = 900201       # one Hero set piece each
POTION = 900250      # Dream Experience Potion; its spell has the same id (SeasonPassDream.cpp SPELL_DREAM_XP)
KEY = 3450002        # Dream Key; crate and key ids live in mod-esteria-crates' range 3450000-3459999
CRATE = 3450102      # Dream Crate: Season One; keep in step with SeasonPass.h ITEM_DREAM_CRATE
CRATE_POOL = 2
KEY_PRICE = 40       # Dreamshards per Dream Key
WING_TOKEN, EMOTE_TOKEN, DANCE_TOKEN, INCARNATION_TOKEN = 3450201, 3450202, 3450203, 3450204
WING_SPELLS = (970200, 970576)     # the Collections wing list; keep in step with SeasonPassDream.cpp
EMOTE_SPELLS = (9500103, 9500210)  # spell emotes (Collections, Emotes)
DOWNLOADS = Path("R:/Users/Zach/Downloads")
CRATE_ART = {CRATE: DOWNLOADS / "SeasonalChest.png", KEY: DOWNLOADS / "DreamChestKey.png"}

# Use spells: clones of 3420001 (a dummy the item scripts intercept) with their own tooltip text.
USE_SPELLS = {900251: ("Dream Unlock", "Unlocks a random collectible you do not own yet."),
              900252: ("Open Dream Crate", "Opens the Crates window. A Dream Key opens the crate.")}
UNLOCK_SPELL, CRATE_SPELL = 900251, 900252

# entry, name, donor item, display id, quality, stack, script, description. Displays are stock icons except the crate's.
NEW_ITEMS = [
    (POTION, "Dream Experience Potion", 39666, 52490, 3, 20, "item_dream_xp_potion",
     "Double experience from kills and quests for 1 hour. Drinking another adds an hour. "
     "The timer pauses while you are offline."),
    (KEY, "Dream Key", 3450001, KEY, 3, 100, "",
     "Opens a Dream Crate. Bought with Dreamshards in Collections, Crates."),
    (CRATE, "Dream Crate: Season One", 3450101, CRATE, 3, 100, "item_esteria_crate",
     "Dream Path, Season One. Open it with a Dream Key in Collections, Crates."),
    (WING_TOKEN, "Dream Wings Token", 3410001, 32743, 4, 20, "item_dream_wing_token",
     "A random set of wings."),
    (EMOTE_TOKEN, "Dream Emote Token", 3410001, 31753, 3, 20, "item_dream_emote_token",
     "A random spell emote."),
    (DANCE_TOKEN, "Dream Dance Token", 3410001, 48802, 4, 20, "item_dream_dance_token",
     "A random dance, for your whole account."),
    (INCARNATION_TOKEN, "Dream Incarnation Token", 3410001, 50842, 4, 20, "item_dream_incarnation_token",
     "A random Incarnation look, for your whole account."),
]

# ---------------------------------------------------------------------------
#  Hero sets: four armour types, weapon + head + shoulders + chest, claimed with Dreamforged Sigils.
#  Item ids: 9002S0 + slot (S = set 1-4, slot 0 weapon, 1 head, 2 shoulders, 3 chest).
#  donor = the heirloom whose stats and scaling it takes; look = the item whose model and icon it borrows.
#  Heads have no 3.3.5 heirloom, so they take the chest's stats (chest and head share a stat budget).
# ---------------------------------------------------------------------------
HERO_SETS = [
    ("Dreamwarden", "Plate", "Melee (Strength)", [
        ("Dreamwarden's Greatsword", "Weapon", 44092, 44092),
        ("Dreamwarden's Helm", "Head", 48685, 16731),
        ("Dreamwarden's Pauldrons", "Shoulders", 42949, 42949),
        ("Dreamwarden's Breastplate", "Chest", 48685, 48685),
    ]),
    ("Verdant Stalker", "Leather", "Melee (Agility)", [
        ("Verdant Stalker's Blade", "Weapon", 44096, 44096),
        ("Verdant Stalker's Hood", "Head", 48689, 16707),
        ("Verdant Stalker's Shoulderpads", "Shoulders", 42952, 42952),
        ("Verdant Stalker's Tunic", "Chest", 48689, 48689),
    ]),
    ("Wildwind Ranger", "Mail", "Ranged", [
        ("Wildwind Longbow", "Weapon", 42946, 42946),
        ("Wildwind Coif", "Head", 48677, 16677),
        ("Wildwind Spaulders", "Shoulders", 42950, 42950),
        ("Wildwind Hauberk", "Chest", 48677, 48677),
    ]),
    ("Emerald Dreamweaver", "Cloth", "Caster", [
        ("Dreamweaver's Staff", "Weapon", 42947, 42947),
        ("Dreamweaver's Cowl", "Head", 48691, 16698),
        ("Dreamweaver's Mantle", "Shoulders", 42985, 42985),
        ("Dreamweaver's Robe", "Chest", 48691, 48691),
    ]),
]


def set_items():
    """(entry, name, donor, look, inventory type override or None, set index, slot index)"""
    out = []
    for s, (_, _, _, pieces) in enumerate(HERO_SETS, 1):
        for slot, (name, kind, donor, look) in enumerate(pieces):
            out.append((900200 + s * 10 + slot, name, donor, look, 1 if kind == "Head" else None, s, slot))
    return out


# Items the server knows that the client does not (their icons showed as red question marks): the new ones above
# and the older Dream Path items players already hold or that the season still hands out.
OLD_ITEMS = [900011, 900012, 900013, 900014, 900021, 900022, 900023, 900024, 900031, 900032, 900033, 900034,
             900041, 900042, 900043, 900044, 900051, 900052, 900053, 900054, 900061, 900062, 900063, 900064,
             900071, 900072, 900073, 900074, 900081, 900082, 900083, 900084, 900091, 900092, 900093, 900094,
             900101, 900102, 900111, 900112, 900113, 900114] + list(range(900121, 900137))

# The old one-handed, two-handed and main-hand set weapons and the heirloom each was cloned from
# (seasonpass_items.sql), whose weapon type they get back.
OLD_WEAPONS = {900011: 44096, 900021: 42945, 900041: 44091, 900051: 42947, 900061: 42943, 900071: 42948,
               900081: 44095, 900091: 44091, 900111: 44095}

# ---------------------------------------------------------------------------
#  Reward track. type: 0 item, 1 gold (id = copper), 3 Dream Chest (id 0, quality rolled on opening).
# ---------------------------------------------------------------------------
def item(entry, name, count=1):
    return {"type": 0, "id": entry, "count": count, "name": name if count == 1 else f"{name} x{count}"}


def potions(n):
    return item(POTION, "Dream Experience Potion", n)


def shards(n):
    return item(DREAMSHARD, "Dreamshard", n) | {"name": f"{n} Dreamshards"}


def chest(n=1):
    """type 3: Dream Crates (the server hands out item CRATE)."""
    return {"type": 3, "id": 0, "count": n, "name": "Dream Crate" if n == 1 else f"{n}x Dream Crate"}


# Tier 0: Dreamshards and consumables, no gear.
WELCOME = [shards(100), potions(2), item(33447, "Runic Healing Potion", 10), item(33448, "Runic Mana Potion", 10),
           item(34722, "Heavy Frostweave Bandage", 10)]

# No bags anywhere: they are obsolete on Esteria.
BAGS = {21841, 41599, 38082, 4500, 14156, 1725}

FREE_SPECIAL = {
    3: potions(1),
    7: item(34722, "Heavy Frostweave Bandage", 10),
    12: item(29960, "Captured Firefly"),
    15: item(23705, "Tabard of Flame"),
    18: item(21540, "Elune's Lantern"),
    22: item(23713, "Hippogryph Hatchling"),
    27: potions(2),
    33: item(34535, "Azure Whelpling"),
    38: item(23709, "Tabard of Frost"),
    42: item(13379, "Piccolo of the Flaming Fire"),
    47: item(44965, "Teldrassil Sproutling"),
    50: item(900102, "Tabard of the Nightmare"),
    55: item(18660, "World Enlarger"),
    58: item(35504, "Phoenix Hatchling"),
    63: item(KEY, "Dream Key", 2),
    67: item(34493, "Dragon Kite"),
    72: item(44430, "Titanium Seal of Dalaran"),
    75: item(900133, "Reins of the Dream Steed"),
    78: item(44983, "Strand Crawler"),
    83: item(37254, "Super Simian Sphere"),
    88: item(46767, "Warbot Ignition Key"),
    93: item(34753, "Great Feast", 5),
    97: item(35227, "Goblin Weather Machine - Prototype 01-B"),
    100: item(900121, "Reins of the Azure Drake"),
}

HERO_SPECIAL = {85: shards(150), 90: chest(2), 95: shards(250), 100: item(900101, "Reins of the Nightmare Drake")}


def track():
    """tier -> (free reward, extra free chest or None, hero reward or None)"""
    out = {}
    for t in range(1, 101):
        free = FREE_SPECIAL.get(t) or shards(10 + 5 * ((t - 1) // 20))
        hero = item(SIGIL, "Dreamforged Sigil") if t % 5 == 0 and t <= 80 else HERO_SPECIAL.get(t)
        out[t] = (free, chest() if t % 10 == 0 else None, hero)
    return out


# ---------------------------------------------------------------------------
#  Dream Crate pool (esteria_crate_reward). rarity: 3 rare, 4 epic, 5 legendary; weights sum to 10000.
# ---------------------------------------------------------------------------
CRATE_POOL_ROWS = [
    (3, POTION, 2, 1800), (3, DREAMSHARD, 25, 1200), (3, EMOTE_TOKEN, 1, 1100), (3, POTION, 5, 700),
    (3, 8491, 1, 250), (3, 8500, 1, 250), (3, 44822, 1, 250), (3, 39898, 1, 250),
    (4, WING_TOKEN, 1, 1000), (4, INCARNATION_TOKEN, 1, 1000), (4, DANCE_TOKEN, 1, 400), (4, DREAMSHARD, 100, 300),
    (4, 3410043, 1, 150), (4, 3410044, 1, 150), (4, 3410049, 1, 150), (4, 3410056, 1, 150),
    (4, 1002338, 1, 150), (4, 1002339, 1, 150), (4, 1002340, 1, 150),
    (5, 900122, 1, 60), (5, 900123, 1, 60), (5, 900125, 1, 60), (5, 900101, 1, 60), (5, SIGIL, 1, 150),
    (5, DREAMSHARD, 500, 60),
]

# ---------------------------------------------------------------------------
#  Shop: prices in Dreamshards, one page per category (category, kind 0, item, count, price).
#  Dream Keys are sold in the Crates window (KEY_PRICE).
# ---------------------------------------------------------------------------
SHOP_CATS = ["Dream Path", "Consumables", "Pets", "Toys & Cosmetics", "Mounts"]
SHOP = [
    (1, 0, POTION, 1, 15), (1, 0, POTION, 5, 70), (1, 0, SIGIL, 1, 400),
    (2, 0, 33447, 5, 5), (2, 0, 33448, 5, 5), (2, 0, 34722, 10, 5), (2, 0, 42999, 5, 6), (2, 0, 43015, 2, 12),
    (2, 0, 34753, 2, 12), (2, 0, 46377, 1, 15), (2, 0, 46376, 1, 15), (2, 0, 46378, 1, 15), (2, 0, 46379, 1, 15),
    (2, 0, 40211, 5, 10), (2, 0, 40212, 5, 10), (2, 0, 44325, 5, 8), (2, 0, 44328, 5, 8), (2, 0, 41119, 5, 8),
    (3, 0, 8491, 1, 40), (3, 0, 10360, 1, 40), (3, 0, 8500, 1, 40), (3, 0, 44822, 1, 50), (3, 0, 39898, 1, 50),
    (3, 0, 8494, 1, 60), (3, 0, 23713, 1, 60), (3, 0, 38628, 1, 60), (3, 0, 38658, 1, 60), (3, 0, 29960, 1, 60),
    (3, 0, 44965, 1, 60), (3, 0, 44983, 1, 60), (3, 0, 34535, 1, 80), (3, 0, 35504, 1, 80), (3, 0, 46802, 1, 80),
    (3, 0, 46767, 1, 100),
    (4, 0, 21540, 1, 30), (4, 0, 18660, 1, 40), (4, 0, 13379, 1, 40), (4, 0, 44430, 1, 50), (4, 0, 37254, 1, 60),
    (4, 0, 35227, 1, 60), (4, 0, 32233, 1, 60), (4, 0, 34493, 1, 80), (4, 0, 45047, 1, 80), (4, 0, 23705, 1, 50),
    (4, 0, 23709, 1, 50), (4, 0, 43154, 1, 60), (4, 0, 43157, 1, 60), (4, 0, 900135, 1, 80), (4, 0, 900136, 1, 100),
    (4, 0, 900102, 1, 120), (4, 0, 900134, 1, 150),
    (5, 0, 23720, 1, 300), (5, 0, 900133, 1, 400), (5, 0, 900121, 1, 600), (5, 0, 900122, 1, 600),
    (5, 0, 900128, 1, 600), (5, 0, 900124, 1, 700), (5, 0, 900123, 1, 900), (5, 0, 900130, 1, 900),
    (5, 0, 900132, 1, 1000), (5, 0, 900129, 1, 1200), (5, 0, 900125, 1, 1200), (5, 0, 900126, 1, 1500),
    (5, 0, 900127, 1, 1500), (5, 0, 900131, 1, 2000),
]

# Season achievements (kind as SeasonPass::AchKind). Ids 11 and 12 were the rune achievements.
ACH = [
    (1, 7, 10, 100, "The Beginning: Reach tier 10"), (2, 7, 25, 200, "Quarter Master: Reach tier 25"),
    (3, 7, 50, 300, "Halftime Hero: Reach tier 50"), (4, 7, 75, 400, "Persister: Reach tier 75"),
    (5, 7, 100, 500, "Completionist: Reach tier 100"),
    (6, 0, 1, 150, "Nightmare Baptism: Defeat 1 season world boss"),
    (7, 0, 10, 400, "Dragon Terror: Defeat 10 season world bosses"),
    (8, 0, 25, 800, "World Savior: Defeat 25 season world bosses"),
    (9, 1, 1, 100, "Wanted: Claim 1 bounty"), (10, 1, 10, 400, "Bounty King: Claim 10 bounties"),
    (13, 3, 10, 200, "Weekly Hero: Complete 10 weekly goals"),
    (14, 3, 50, 600, "Weekly Legend: Complete 50 weekly goals"),
    (15, 4, 25, 200, "Duel King: Win 25 duels"), (16, 5, 25, 300, "Rarity Hunter: Slay 25 rare enemies"),
    (17, 6, 5, 300, "Dungeon Wanderer: 5x dungeon of the week"), (18, 8, 1, 500, "Revenant: Reach prestige 1"),
    (19, 9, 7, 200, "Regular: 7 login days in a row"),
    (20, 10, 18, 500, "Explorer of Azeroth: Find all lost places"),
    (21, 12, 10, 200, "Supplier: Complete 10 supply runs"), (22, 12, 50, 600, "Trade Prince: Complete 50 supply runs"),
    (23, 13, 10, 200, "Crate Collector: Collect 10 Dream Crates"),
    (24, 13, 50, 600, "Dream Hoarder: Collect 50 Dream Crates"),
]

# The rune buffs engraved permanently (seasonpass_runes kind 0); their never-ending auras are removed with the runes.
RUNE_BUFFS = (1126, 1243, 1459, 14752, 20217, 19740, 19742, 467, 976, 20911, 19506, 24932)


def check():
    tr = track()
    assert sum(1 for f, c, h in tr.values() if h and h["id"] == SIGIL) == 16, "one sigil per set piece"
    assert len(set_items()) == 16
    assert len(SHOP) == len({(c, k, i, n) for c, k, i, n, _ in SHOP}), "shop entry listed twice"
    assert sum(w for _, _, _, w in CRATE_POOL_ROWS) == 10000
    assert all(3 <= r <= 5 and n >= 1 for r, _, n, _ in CRATE_POOL_ROWS)
    given = [r["id"] for f, c, h in tr.values() for r in (f, c, h) if r] + [r["id"] for r in WELCOME]
    given += [i for _, _, i, _, _ in SHOP] + [i for _, i, _, _ in CRATE_POOL_ROWS]
    assert not BAGS & set(given), "bags are obsolete"


def sql_str(s):
    return "'" + s.replace("\\", "\\\\").replace("'", "''") + "'"


def lua_str(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def clone_sql(entry, name, donor, look, inv, quality=None, desc="", extra=()):
    sets = [f"`entry`={entry}", f"`name`={sql_str(name)}", f"`description`={sql_str(desc)}",
            "`AllowableClass`=-1", "`AllowableRace`=-1", "`BuyPrice`=0", "`SellPrice`=0", *extra]
    if look and look != donor:
        sets.append(f"`displayid`=(SELECT `displayid` FROM `item_template` WHERE `entry`={look})")
    if inv:
        sets.append(f"`InventoryType`={inv}")
    if quality:
        sets.append(f"`Quality`={quality}")
    return ("DROP TEMPORARY TABLE IF EXISTS `bp_tmp`;\n"
            f"CREATE TEMPORARY TABLE `bp_tmp` AS SELECT * FROM `item_template` WHERE `entry`={donor};\n"
            f"UPDATE `bp_tmp` SET {', '.join(sets)};\n"
            "INSERT INTO `item_template` SELECT * FROM `bp_tmp`;\n")


# ---------------------------------------------------------------------------
#  The Experience Potion's spell: a clone of the one-hour Elixir of Mighty Agility (28497) with two effects,
#  +100% kill experience (aura 200) and +100% quest experience (aura 291). Spell.dbc layout (234 fields):
# ---------------------------------------------------------------------------
STOCK_SPELL_DBC = MODULE.parent / "mod-custom-server/data/dbc/retroported-races/Spell.dbc"
SPELL_FIELDS = 234
SPELL_FLOATS = {47, 77, 78, 79, 101, 102, 103, 119, 120, 121, 216, 217, 218, 229, 230, 231}
SPELL_TEXT = {136: "Dream Insight", 153: "",
              170: "Increases experience gained from killing monsters and completing quests by $s1% for $d. "
                   "Drinking another potion adds an hour.",
              187: "Experience from kills and quests increased by $s1%."}
SPELL_STRINGS = {f for start in SPELL_TEXT for f in range(start, start + 16)}  # 16 locales; the 17th is flags
EFFECT_COLUMNS = range(71, 122, 3)  # Effect, DieSides, ... PointsPerCombo: one column per effect, 3 apart


def potion_spell_row():
    """The spell row as 234 uint32 (floats as their bits); string fields hold 0 until a pool is chosen."""
    rows, _ = wdbc(STOCK_SPELL_DBC.read_bytes(), SPELL_FIELDS)
    row = list(next(r for r in rows if r[0] == 28497))
    assert row[40] == 42 and row[71] == 6 and row[95] == 29, "28497 is no longer the one-hour stat elixir"
    row[0] = POTION
    row[7] |= 0x00100000  # SPELL_ATTR3_DEATH_PERSISTENT: the hour survives dying
    for col in EFFECT_COLUMNS:
        row[col + 1] = row[col]  # effect 2 starts as a copy of effect 1
    for e, aura in ((0, 200), (1, 291)):
        # apply aura, 99+1 = +100%, no misc value, no trigger spell
        row[71 + e], row[80 + e], row[95 + e], row[110 + e], row[116 + e] = 6, 99, aura, 0, 0
    for f in SPELL_STRINGS:
        row[f] = 0
    return row


def potion_spell_sql():
    row = potion_spell_row()
    values = []
    for f, v in enumerate(row):
        if f in SPELL_STRINGS:
            values.append(sql_str(SPELL_TEXT.get(f, "")))
        elif f in SPELL_FLOATS:
            values.append(repr(struct.unpack("<f", struct.pack("<I", v))[0]))
        else:
            values.append(str(struct.unpack("<i", struct.pack("<I", v))[0]))
    return f"INSERT INTO `spell_dbc` VALUES ({', '.join(values)});"


def world_sql():
    out = ["-- Dream Path Season 1 redesign. Generated by tools/dream_path.py: edit the script, not this file.",
           "-- Hero sets (claimed with Dreamforged Sigils), the Dreamshard currency, new tracks, shop and achievements;",
           "-- the Dream Crate (keys bought with Dreamshards) replaces the Dream Chests; English only; no runes.", ""]
    out.append("DELETE FROM `item_template` WHERE `entry` BETWEEN 900200 AND 900249;")
    out.append(clone_sql(DREAMSHARD, "Dreamshard", 40752, 34052, None, 3,
                         "Currency of the Dream Path. Spend it in the Dream Path shop."))
    out.append(clone_sql(SIGIL, "Dreamforged Sigil", 40752, 47241, None, 4,
                         "Claim one piece of a Hero set in the Dream Path window."))
    for entry, name, donor, look, inv, s, _ in set_items():
        title, armor, role = HERO_SETS[s - 1][:3]
        out.append(clone_sql(entry, name, donor, look, inv, None,
                             f"Dream Path Hero set: {title} ({armor}, {role}). Scales to level 80."))
    out.append("")
    out.append("-- Dream Experience Potion, Dream Crate and Key, and the unlock tokens the crate holds.")
    out.append(f"DELETE FROM `item_template` WHERE `entry` IN ({', '.join(str(e[0]) for e in NEW_ITEMS)});")
    for entry, name, donor, display, quality, stack, script, desc in NEW_ITEMS:
        extra = [f"`displayid`={display}", f"`stackable`={stack}", f"`ScriptName`={sql_str(script)}",
                 "`Bonding`=0", "`RequiredLevel`=0", "`ItemLevel`=1"]
        if entry == POTION:
            extra += [f"`spellid_1`={POTION}", "`spellcategory_1`=0", "`spellcategorycooldown_1`=-1",
                      "`spellcooldown_1`=1000"]
        elif entry == CRATE:
            extra.append(f"`spellid_1`={CRATE_SPELL}")
        elif script.endswith("_token"):
            # The donor is unique; a second token must stack, not go to the mail.
            extra += [f"`spellid_1`={UNLOCK_SPELL}", "`maxcount`=0"]
        out.append(clone_sql(entry, name, donor, None, None, quality, desc, extra))
    out.append("DROP TEMPORARY TABLE IF EXISTS `bp_tmp`;")
    out.append("-- Icon-only display rows for the crate and key (the client gets the same rows and BLPs from `stage`).")
    out.append("INSERT IGNORE INTO `itemdisplayinfo_dbc` (`ID`, `InventoryIcon_1`) VALUES " +
               ", ".join(f"({e}, 'EsteriaCrate-{e}')" for e in CRATE_ART) + ";")
    out.append("")
    out.append(f"-- Spell {POTION}: +100% experience from kills (aura 200) and quests (aura 291) for an hour, kept "
               "through death.")
    out.append(f"DELETE FROM `spell_dbc` WHERE `ID` IN ({POTION}, {', '.join(map(str, USE_SPELLS))});")
    out.append(potion_spell_sql())
    out.append("-- Use spells for the tokens and the crate: the item scripts act before they are cast.")
    for spell, (name, desc) in USE_SPELLS.items():
        out.append("DROP TEMPORARY TABLE IF EXISTS `bp_spell`;")
        out.append("CREATE TEMPORARY TABLE `bp_spell` AS SELECT * FROM `spell_dbc` WHERE `ID` = 3420001;")
        out.append(f"UPDATE `bp_spell` SET `ID` = {spell}, `Name_Lang_enUS` = {sql_str(name)}, "
                   f"`Description_Lang_enUS` = {sql_str(desc)};")
        out.append("INSERT INTO `spell_dbc` SELECT * FROM `bp_spell`;")
    out.append("DROP TEMPORARY TABLE IF EXISTS `bp_spell`;")
    out.append("")
    out.append(f"-- The Dream Crate: an mod-esteria-crates edition whose keys cost Dreamshards (pool {CRATE_POOL}).")
    out.append(f"DELETE FROM `esteria_crate_edition` WHERE `crate` = {CRATE};")
    out.append(f"DELETE FROM `esteria_crate_key` WHERE `item` = {KEY};")
    out.append(f"DELETE FROM `esteria_crate_reward` WHERE `pool` = {CRATE_POOL};")
    out.append("INSERT INTO `esteria_crate_key` (`item`, `price`, `max_per_purchase`, `currency`) VALUES "
               f"({KEY}, {KEY_PRICE}, 10, {DREAMSHARD});")
    out.append("INSERT INTO `esteria_crate_edition` (`crate`, `key_item`, `pool`, `price`, `enabled`) VALUES "
               f"({CRATE}, {KEY}, {CRATE_POOL}, 0, 1);")
    out.append("INSERT INTO `esteria_crate_reward` (`pool`, `idx`, `item`, `count`, `weight`, `rarity`) VALUES")
    out.append(",\n".join(f"({CRATE_POOL},{i},{it},{n},{w},{r})" for i, (r, it, n, w) in enumerate(CRATE_POOL_ROWS))
               + ";")
    out.append("")
    out.append("-- Wings are crate unlocks now: new characters no longer start with them.")
    out.append(f"DELETE FROM `playercreateinfo_spell_custom` WHERE `Spell` BETWEEN {WING_SPELLS[0]} AND {WING_SPELLS[1]};")
    out.append("")
    out.append("-- The old Dream Path weapons were 'Miscellaneous', so skills needing a melee or ranged weapon refused "
               "them.")
    cases = " ".join(f"WHEN {e} THEN {d}" for e, d in OLD_WEAPONS.items())
    out.append(f"UPDATE `item_template` `t` JOIN `item_template` `d` ON `d`.`entry` = CASE `t`.`entry` {cases} END "
               f"SET `t`.`subclass` = `d`.`subclass` WHERE `t`.`entry` IN ({', '.join(map(str, OLD_WEAPONS))});")
    out.append("")

    tr = track()
    out.append("DELETE FROM `seasonpass_rewards` WHERE `season` = 1;")
    rows = []
    for slot, r in enumerate(WELCOME):
        rows.append((0, 0, slot, r))
    for t, (free, extra, hero) in tr.items():
        rows.append((t, 0, 0, free))
        if extra:
            rows.append((t, 0, 1, extra))
        if hero:
            rows.append((t, 1, 0, hero))
    out.append("INSERT INTO `seasonpass_rewards` (`season`,`tier`,`track`,`classmask`,`slot`,`type`,`id`,`count`,"
               "`name`,`name_en`) VALUES")
    out.append(",\n".join(f"(1,{t},{tk},0,{sl},{r['type']},{r['id']},{r['count']},{sql_str(r['name'])},"
                          f"{sql_str(r['name'])})" for t, tk, sl, r in rows) + ";")
    out.append("")

    out.append("-- The Dream Chests are gone: season rewards are Dream Crates (mod-esteria-crates).")
    out.append("DROP TABLE IF EXISTS `seasonpass_chest_loot`;")
    out.append("DROP TABLE IF EXISTS `seasonpass_chest_rarity`;")
    out.append("")

    out.append("-- price: Dreamshards (it was copper)")
    out.append("DELETE FROM `seasonpass_shop`;")
    out.append("INSERT INTO `seasonpass_shop` (`slot`,`kind`,`item`,`count`,`price`) VALUES")
    out.append(",\n".join(f"({n},{k},{i},{c},{p})" for n, (_, k, i, c, p) in enumerate(SHOP, 1)) + ";")
    out.append("")

    out.append("DELETE FROM `seasonpass_achievements`;")
    out.append("INSERT INTO `seasonpass_achievements` (`id`,`kind`,`goal`,`points`,`name`,`name_en`) VALUES")
    out.append(",\n".join(f"({i},{k},{g},{p},{sql_str(n)},{sql_str(n)})" for i, k, g, p, n in ACH) + ";")
    out.append("")

    out.append("DROP TABLE IF EXISTS `seasonpass_runes`;")
    out.append("DELETE FROM `creature_template_model` WHERE `CreatureID` = 987001;")
    out.append("DELETE FROM `creature_template` WHERE `entry` = 987001;")
    for entry, name, sub in ((987000, "Chronicler Elenya", "Dream Path"),
                             (987002, "Jinba", "Dream Path Merchant"),
                             (987003, "Dreamkeeper Lyra", "Dream Path Teleporter")):
        out.append(f"UPDATE `creature_template` SET `name`={sql_str(name)}, `subname`={sql_str(sub)} "
                   f"WHERE `entry`={entry};")
    out.append("")
    out.append("-- Every name in English (the module was German first).")
    for table in ("seasonpass_weekly", "seasonpass_zones", "seasonpass_bounty", "seasonpass_dungeons",
                  "seasonpass_discoveries", "seasonpass_mutators", "seasonpass_teleports"):
        out.append(f"UPDATE `{table}` SET `name` = `name_en` WHERE `name_en` <> '';")
    for table in ("seasonpass_bounty", "seasonpass_worldboss"):
        out.append(f"UPDATE `{table}` SET `zone` = `zone_en` WHERE `zone_en` <> '';")
    return "\n".join(out) + "\n"


def char_sql():
    return "\n".join([
        "-- Dream Path Season 1 redesign. Generated by tools/dream_path.py: edit the script, not this file.",
        "-- The seasonal runes are gone: their engravings, and the never-ending buffs the buff runes kept up.",
        "-- Spells the ability runes taught stay: a classless character may know them from elsewhere.",
        "DELETE FROM `character_seasonpass_runes`;",
        f"DELETE FROM `character_aura` WHERE `maxDuration` = -1 AND `spell` IN ({', '.join(map(str, RUNE_BUFFS))});",
        "UPDATE `character_seasonpass` SET `start_rune` = 0, `lang` = 1;",
        "-- Every tier has new rewards: points stay, and the tiers already reached can be claimed again.",
        "UPDATE `character_seasonpass` SET `claimed_tier` = 0, `claimed_epic` = 0 WHERE `season` = 1;",
    ]) + "\n"


def char_crates_sql():
    return "\n".join([
        "-- Dream Crates. Generated by tools/dream_path.py: edit the script, not this file.",
        "-- Wings, spell emotes and Incarnation looks are Dream Crate unlocks now: everyone starts over.",
        f"DELETE FROM `character_spell` WHERE `spell` BETWEEN {WING_SPELLS[0]} AND {WING_SPELLS[1]};",
        f"DELETE FROM `character_spell` WHERE `spell` BETWEEN {EMOTE_SPELLS[0]} AND {EMOTE_SPELLS[1]};",
        "DELETE FROM `character_incarnation`;",
        "CREATE TABLE IF NOT EXISTS `account_incarnation` (",
        "  `account` INT UNSIGNED NOT NULL,",
        "  `category` INT UNSIGNED NOT NULL,",
        "  `display` INT UNSIGNED NOT NULL,",
        "  PRIMARY KEY (`account`, `category`, `display`)",
        ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='Incarnation looks unlocked from Dream Crates';",
    ]) + "\n"


def lua_reward(r):
    return f"{{ type = {r['type']}, id = {r['id']}, count = {r['count']}, name = {lua_str(r['name'])} }}"


def lua():
    out = ["-- Dream Path Season 1 rewards. Generated by tools/dream_path.py: edit the script, not this file.", ""]
    out.append(f"BP_CURRENCY = {DREAMSHARD}")
    out.append(f"BP_SIGIL = {SIGIL}")
    out.append("")
    out.append("BP_WELCOME = {")
    out += [f"  {lua_reward(r)}," for r in WELCOME]
    out.append("}")
    out.append("")
    out.append("BP_REWARDS = {")
    for t, (free, extra, hero) in track().items():
        parts = [f"free = {lua_reward(free)}"]
        if extra:
            parts.append(f"chest = {lua_reward(extra)}")
        if hero:
            parts.append(f"epic = {lua_reward(hero)}")
        out.append(f"  [{t}] = {{ {', '.join(parts)} }},")
    out.append("}")
    out.append("")
    out.append("BP_HERO_SETS = {")
    for s, (title, armor, role, pieces) in enumerate(HERO_SETS, 1):
        ids = ", ".join(f"{{ id = {900200 + s * 10 + i}, name = {lua_str(n)}, slot = {lua_str(k)} }}"
                        for i, (n, k, _, _) in enumerate(pieces))
        out.append(f"  {{ name = {lua_str(title)}, armor = {lua_str(armor)}, role = {lua_str(role)}, "
                   f"pieces = {{ {ids} }} }},")
    out.append("}")
    out.append("")
    out.append("BP_SHOP = {")
    out += [f"  [{n}] = {{ kind = {k}, id = {i}, count = {c}, price = {p}, cat = {cat} }},"
            for n, (cat, k, i, c, p) in enumerate(SHOP, 1)]
    out.append("}")
    out.append("BP_SHOP_CATS = {")
    out += [f"  [{i}] = {{ name = {lua_str(n)} }}," for i, n in enumerate(SHOP_CATS, 1)]
    out.append("}")
    out.append("")
    out.append("BP_ACH = {")
    out += [f"  [{i}] = {{ kind = {k}, goal = {g}, points = {p}, name = {lua_str(n)} }}," for i, k, g, p, n in ACH]
    out.append("}")
    return "\n".join(out) + "\n"


def write(_args):
    check()
    for path, text in ((WORLD_SQL, world_sql()), (CHAR_SQL, char_sql()), (CHAR_CRATES_SQL, char_crates_sql()),
                       (LUA, lua())):
        path.write_text(text, encoding="utf-8", newline="\n")
        print("wrote", path.relative_to(MODULE))


# ---------------------------------------------------------------------------
#  Client: Item.dbc rows (id, class, subclass, sound override, material, display, inventory type, sheath) for the
#  items above, appended to a clone of the registry Data/Retail/RetailCasc.ini names, as
#  mod-battlemon/tools/stage_item_icons.py does for its items.
# ---------------------------------------------------------------------------
CLIENT_MAX_ID, CLIENT_MAX_ROWS = 5000000, 1000000


def query(sql, db="housing_dev_world"):
    cmd = ["docker", "exec", "-i", "ac-database", "sh", "-c", f'mysql -N -B -uroot -p"$MYSQL_ROOT_PASSWORD" {db}']
    res = subprocess.run(cmd, input=sql, capture_output=True, text=True, check=True)
    return [line.split("\t") for line in res.stdout.splitlines() if line]


def client_rows():
    fields = "`entry`, `class`, `subclass`, `soundOverrideSubclass`, `Material`, `displayid`, `InventoryType`, `sheath`"
    def rows_for(ids):
        got = {int(r[0]): [int(v) & 0xFFFFFFFF for v in r] for r in
               query(f"SELECT {fields} FROM item_template WHERE entry IN ({','.join(map(str, ids))});")}
        missing = set(ids) - set(got)
        assert not missing, f"not in item_template: {sorted(missing)}"
        return got
    rows = rows_for(OLD_ITEMS)
    # New items come from their donor and look, so this works before the world SQL is applied.
    news = [(DREAMSHARD, 40752, 34052, None), (SIGIL, 40752, 47241, None)] + \
           [(e, d, lk, inv) for e, _, d, lk, inv, _, _ in set_items()]
    base = rows_for({d for _, d, _, _ in news} | {lk for _, _, lk, _ in news})
    for entry, donor, look, inv in news:
        row = list(base[donor])
        row[0], row[5] = entry, base[look][5]
        if inv:
            row[6] = inv
        rows[entry] = row
    donors = rows_for({e[2] for e in NEW_ITEMS})
    for entry, _, donor, display, *_ in NEW_ITEMS:
        row = list(donors[donor])
        row[0], row[5] = entry, display
        rows[entry] = row
    # The old weapons' subclass as the world SQL sets it.
    donors = rows_for(set(OLD_WEAPONS.values()))
    for entry, donor in OLD_WEAPONS.items():
        rows[entry][2] = donors[donor][2]
    return [rows[k] for k in sorted(rows)]


def wdbc(data, fields):
    magic, count, nfields, size, pool = struct.unpack_from("<4s4I", data)
    assert magic == b"WDBC" and nfields == fields and size == fields * 4
    rows = [list(struct.unpack_from(f"<{fields}I", data, 20 + i * size)) for i in range(count)]
    return rows, data[20 + count * size:]


def pack(fields, rows, pool):
    return (struct.pack("<4s4I", b"WDBC", len(rows), fields, fields * 4, len(pool)) +
            b"".join(struct.pack(f"<{fields}I", *row) for row in rows) + bytes(pool))


def current_registry():
    config = (CLIENT / "Data/Retail/RetailCasc.ini").read_text()
    values = dict(line.split("=", 1) for line in config.splitlines() if "=" in line and not line.startswith("#"))
    return CLIENT / "Data/Retail" / values["tables"], config


def icon_files(crate_art=CRATE_ART):
    """The crate and key icons (128px BLP), the art padded square on transparency."""
    sys.path.insert(0, str(WOWDECOMP / "Tools/CosmeticsPack"))
    from backpack_icons import blp_bytes
    from PIL import Image
    out = {}
    for entry, source in crate_art.items():
        image = Image.open(source).convert("RGBA")
        side = max(image.size)
        square = Image.new("RGBA", (side, side), (0, 0, 0, 0))
        square.paste(image, ((side - image.width) // 2, (side - image.height) // 2))
        png = io.BytesIO()
        square.resize((128, 128), Image.Resampling.LANCZOS).save(png, "PNG")
        png.seek(0)
        out[f"Interface\\Icons\\EsteriaCrate-{entry}.blp"] = blp_bytes(png)
    return out


def addon_files():
    """The Dream Path window: this archive outranks the older ones that carry a copy of it."""
    return {f"Interface\\AddOns\\SeasonPassUI\\{p.name}": p.read_bytes() for p in (MODULE / "SeasonPassUI").iterdir()}


def with_strings(pool, texts):
    """Appends texts to a string pool; returns the new pool and their offsets."""
    pool, offsets = bytearray(pool), []
    for text in texts:
        offsets.append(len(pool) if text else 0)
        if text:
            pool += text.encode() + b"\0"
    return pool, offsets


def patch_displays(registry, crate_art=CRATE_ART):
    rows, pool = wdbc((registry / "itemdisplayinfo.dbc").read_bytes(), 25)
    keep = [r for r in rows if r[0] not in crate_art]
    pool, offsets = with_strings(pool, [f"EsteriaCrate-{e}" for e in crate_art])
    added = [[e, 0, 0, 0, 0, off] + [0] * 19 for e, off in zip(crate_art, offsets)]
    data = pack(25, keep + added, pool)
    assert wdbc(data, 25)[0][:len(keep)] == keep
    return data


def patch_spells(registry):
    rows, pool = wdbc((registry / "spell.dbc").read_bytes(), SPELL_FIELDS)
    ours = {POTION, *USE_SPELLS}
    keep = [r for r in rows if r[0] not in ours]
    # Older cosmetics packs wrote the school mask one column early, as RequiredAreasID 1: "needs to be in Brill".
    dummy = list(next(r for r in rows if r[0] == 3420001))
    dummy[224], dummy[225] = 0, 1
    keep = [dummy if r[0] == 3420001 else r for r in keep]
    row = potion_spell_row()
    starts = sorted(SPELL_TEXT)
    pool, offsets = with_strings(pool, [SPELL_TEXT[f] for f in starts])
    for f, off in zip(starts, offsets):
        row[f] = off
    added = [row]
    for spell, (name, desc) in USE_SPELLS.items():
        row = list(dummy)
        pool, (row[136], row[170]) = with_strings(pool, [name, desc])
        row[0] = spell
        added.append(row)
    data = pack(SPELL_FIELDS, keep + added, pool)
    assert wdbc(data, SPELL_FIELDS)[0][:len(keep)] == keep
    return data


def stage(args):
    if args.out.exists():
        raise FileExistsError(args.out)
    registry, config = current_registry()
    rows, pool = wdbc((registry / "item.dbc").read_bytes(), 8)
    added = client_rows()
    ours = {r[0] for r in added}
    keep = [r for r in rows if r[0] not in ours]  # an earlier run of this script
    ids = {r[0] for r in keep}
    for r in added:
        assert 0 < r[0] <= CLIENT_MAX_ID and r[0] not in ids
        ids.add(r[0])
    assert len(ids) <= CLIENT_MAX_ROWS
    data = pack(8, keep + added, pool)
    assert wdbc(data, 8)[0][:len(keep)] == keep
    displays, spells = patch_displays(registry), patch_spells(registry)
    revision = "dream-path-" + hashlib.sha256(data + displays + spells).hexdigest()[:12]
    args.out.mkdir(parents=True)
    shutil.copytree(registry, args.out / "registry")
    (args.out / "registry/item.dbc").write_bytes(data)
    (args.out / "registry/itemdisplayinfo.dbc").write_bytes(displays)
    (args.out / "registry/spell.dbc").write_bytes(spells)
    sys.path.insert(0, str(MODULE.parents[1] / "tools"))
    import cars_mount_pack
    storm = cars_mount_pack.Storm(STORM_DLL)
    files = {**icon_files(), **addon_files()}
    storm.create_archive(args.out / ARCHIVE, files)
    handle = storm.open_archive(args.out / ARCHIVE)
    for name, blob in files.items():
        assert storm.read(handle, name) == blob, name
    receipt = {"revision": revision, "registry_base": str(registry), "config_before": config,
               "items_added": len(added), "items_replaced": len(rows) - len(keep), "archive": ARCHIVE,
               "state": "staged; not installed"}
    (args.out / "receipt.json").write_text(json.dumps(receipt, indent=1) + "\n")
    print(json.dumps({k: v for k, v in receipt.items() if k != "config_before"}, indent=1))


def install(args):
    receipt = json.loads((args.stage / "receipt.json").read_text())
    running = subprocess.run(["tasklist"], capture_output=True, text=True).stdout.lower()
    if "wow.exe" in running or "wowclient" in running:
        raise SystemExit("Close WoW first: the client reads its tables at start.")
    _, config = current_registry()
    if config != receipt["config_before"]:
        raise SystemExit("RetailCasc.ini changed since staging; stage again.")
    backup = args.stage / "install-backup"
    backup.mkdir(exist_ok=False)
    shutil.copy2(CLIENT / "Data/Retail/RetailCasc.ini", backup / "RetailCasc.ini")
    shutil.copytree(args.stage / "registry", CLIENT / "Data/Retail/Registries" / receipt["revision"])
    ini = CLIENT / "Data/Retail/RetailCasc.ini"
    raw = ini.read_bytes()  # keep the file's own line endings
    new = re.sub(rb"(?m)^tables=[^\r\n]*", b"tables=Registries/" + receipt["revision"].encode(), raw, count=1)
    assert new != raw
    ini.write_bytes(new)
    if receipt.get("archive"):
        if (CLIENT / "Data" / receipt["archive"]).exists():
            shutil.copy2(CLIENT / "Data" / receipt["archive"], backup / receipt["archive"])
        shutil.copy2(args.stage / receipt["archive"], CLIENT / "Data" / receipt["archive"])
    receipt["state"] = "installed; RetailCasc.ini backup in install-backup"
    (args.stage / "receipt.json").write_text(json.dumps(receipt, indent=1) + "\n")
    print("installed", receipt["revision"], "- undo: copy install-backup/RetailCasc.ini back")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="command", required=True)
    sub.add_parser("write")
    s = sub.add_parser("stage")
    s.add_argument("--out", type=Path, required=True)
    i = sub.add_parser("install")
    i.add_argument("stage", type=Path)
    args = ap.parse_args()
    {"write": write, "stage": stage, "install": install}[args.command](args)


if __name__ == "__main__":
    main()
