"""python -m unittest test_world_population      (the data checks need a finished build and are skipped without one)"""
import hashlib
import math
import sqlite3
import struct
import unittest
from collections import Counter

import export
import fill
import playtest
from quests import Quests
from repair import PROFESSION_SORTS, sampled_chances
from snapshot import WORK, region_file
from transform import REGIONS, spawn_id, trigger_id

BUILD = WORK / "esteria.sqlite"


class Numbers(unittest.TestCase):
    def test_spawn_numbers_never_meet_and_stay_below_the_cores_limit(self):
        self.assertLess(spawn_id(16_399_999), 16_777_215)
        self.assertRaises(AssertionError, spawn_id, 17_000_000)
        self.assertRaises(AssertionError, spawn_id, 5)
        self.assertLess(trigger_id(1_292_000), spawn_id(13_400_000))
        self.assertNotEqual(trigger_id(290_000), trigger_id(1_266_000))

    def test_the_fill_stage_has_numbers_of_its_own(self):
        last = fill.GUID + fill.GUIDS * len(REGIONS)
        for r in REGIONS:
            path = region_file("packs", r["name"])
            if path.is_file():
                db = sqlite3.connect(path)
                for table in ("creature", "gameobject"):
                    if db.execute("SELECT 1 FROM sqlite_master WHERE name=?", (table,)).fetchone():
                        taken = db.execute(f"SELECT COUNT(*) FROM {table} WHERE guid BETWEEN ? AND ?", (fill.GUID, last)).fetchone()[0]
                        self.assertEqual(taken, 0, f"{r['name']} {table}")


class Loot(unittest.TestCase):
    def test_only_the_plain_drops_of_overfull_creatures_take_the_sampled_rate(self):
        def drop(entry, item, chance, quest=0, reference=0):
            return dict(Entry=entry, Item=item, Chance=chance, QuestRequired=quest, GroupId=0, Reference=reference)
        rows = [drop(72895, 1, 90), drop(72895, 2, 90), drop(72895, 3, 90), drop(72895, 4, 90),  # 4 is not sampled
                drop(72895, 7, 0.2), drop(72895, 5, 100, quest=1), drop(72895, 6, 100, reference=6),
                drop(72000, 1, 90), drop(80000, 1, 400)]  # an ordinary creature and one outside the packs in question
        seen = {(e, i): 0.5 for e in (72895, 72000, 80000) for i in (1, 2, 3, 5, 6, 7)}
        self.assertEqual(sampled_chances(rows, seen), {(72895, i): 0.5 for i in (1, 2, 3)} | {(72895, 7): 0.2})


class Text(unittest.TestCase):
    def test_sql_text_cannot_end_early(self):
        self.assertEqual(export.literal("a'b\\c\n"), "'a\\'b\\\\c\\n'")
        self.assertEqual(export.literal(None), "NULL")
        self.assertEqual(export.literal(0.1), "0.1")

    def test_names_meet_whatever_their_ending(self):
        self.assertTrue(fill.stems("Prideclaw Pelts") & fill.stems("Shen'dar Prideclaw"))
        self.assertTrue(fill.stems("Flutterflies") & fill.stems("Flutterfly Dust"))
        self.assertFalse(fill.stems("Collect them from the") & fill.stems("Collect with them"))


class Areas(unittest.TestCase):
    def test_inside_near_and_far(self):
        square = [(0, 0), (200, 0), (200, 200), (0, 200)]
        self.assertTrue(fill.within((100, 100), square))
        self.assertTrue(fill.within((-10, -10), square))
        self.assertFalse(fill.within((-100, 100), square))
        self.assertTrue(fill.within((50, 0), [(0, 0)]))
        self.assertFalse(fill.within((61, 0), [(0, 0)]))
        self.assertFalse(fill.within((0, 0), []))


class Protocol(unittest.TestCase):
    def test_packed_guid_and_cipher(self):
        for guid in (0, 1, 0xF13003D683000045):
            self.assertEqual(playtest.Reader(playtest.packed(guid)).guid(), guid)
        self.assertEqual(playtest.Arc4(b"key").crypt(playtest.Arc4(b"key").crypt(b"header")), b"header")

    def test_a_spline_in_an_update_is_stepped_over(self):
        nodes = struct.pack("<I", 2) + struct.pack("<6f", *range(6))
        block = struct.pack("<HIHI4f", 0x20, 0x8000000, 0, 0, 1, 2, 3, 0) + struct.pack("<I9f", 0, *[1] * 9) + \
            struct.pack("<IIIIfffI", 0, 0, 0, 0, 1, 1, 0, 0) + nodes + struct.pack("<B3f", 0, 0, 0, 0)
        r, thing = playtest.Reader(block), {}
        playtest.Session.movement(r, thing)
        self.assertEqual((r.p, thing["at"]), (len(block), (1, 2, 3)))


@unittest.skipUnless(BUILD.is_file(), "no build")
class Build(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.db = sqlite3.connect(f"file:{BUILD.as_posix()}?mode=ro", uri=True)

    def count(self, sql, *args):
        return self.db.execute(sql, args).fetchone()[0]

    def test_every_finishable_quest_has_people_and_targets(self):
        for end in ("starter", "ender"):
            given = "" if end == "ender" else " AND ID NOT IN (SELECT startquest FROM item_template) AND ID NOT IN (SELECT RewardNextQuest FROM quest_template)"
            self.assertEqual(self.count(f"SELECT COUNT(*) FROM quest_template JOIN quest_state ON quest=ID WHERE state<>'blocked'{given} AND ID NOT IN "
                                        f"(SELECT quest FROM creature_quest{end} UNION SELECT quest FROM gameobject_quest{end})"), 0, end)

    def test_every_blocked_quest_is_disabled_with_a_reason_and_no_other(self):
        self.assertEqual(self.count("SELECT COUNT(*) FROM quest_state WHERE (state='blocked')<>(quest IN (SELECT entry FROM disables WHERE sourceType=1))"), 0)
        self.assertEqual(self.count("SELECT COUNT(*) FROM quest_state WHERE state='blocked' AND IFNULL(reason,'')=''"), 0)

    def test_every_open_quest_can_be_reached(self):
        copy = sqlite3.connect(":memory:")
        self.db.backup(copy)
        quests = Quests(copy, sqlite3.connect(WORK / "live.sqlite"))
        quests.blocked = {r[0]: "" for r in self.db.execute("SELECT quest FROM quest_state WHERE state='blocked'")}
        self.assertEqual(quests.all.keys() - quests.reach() - quests.blocked.keys(), set())

    def test_no_quest_giver_or_target_is_a_critter(self):  # mod-battlemon replaces critters
        self.assertEqual(self.count("SELECT COUNT(*) FROM creature_template WHERE type=8 AND entry IN (SELECT id FROM creature_queststarter JOIN quest_state USING (quest) WHERE state<>'blocked' "
                                    "UNION SELECT RequiredNpcOrGo1 FROM quest_template JOIN quest_state ON quest=ID WHERE state<>'blocked')"), 0)

    def test_all_loot_exists(self):
        live = sqlite3.connect(WORK / "live.sqlite")
        items = {r[0] for r in live.execute("SELECT entry FROM item_template")} | {r[0] for r in self.db.execute("SELECT entry FROM item_template")}
        for table in ("creature_loot_template", "gameobject_loot_template", "reference_loot_template"):
            self.assertEqual({r[0] for r in self.db.execute(f"SELECT Item FROM {table} WHERE Reference=0")} - items, set(), table)

    def test_numbers_fit_the_columns(self):
        for table in ("creature", "gameobject"):
            low, high = self.db.execute(f"SELECT MIN(guid),MAX(guid) FROM {table}").fetchone()
            self.assertTrue(10_000_000 <= low and high < 13_400_000, table)
        self.assertEqual(self.count("SELECT COUNT(*) FROM quest_template WHERE QuestSortID NOT BETWEEN -32768 AND 32767"), 0)
        self.assertEqual(self.count("SELECT COUNT(*) FROM creature_template WHERE maxlevel>83 OR minlevel>maxlevel"), 0)

    def test_objects_stand_on_whole_rotations(self):
        for guid, *turn in self.db.execute("SELECT guid,rotation0,rotation1,rotation2,rotation3 FROM gameobject"):
            self.assertAlmostEqual(math.sqrt(sum(v * v for v in turn)), 1, 2, guid)

    def test_no_profession_header_without_its_skill(self):
        for sort, n in self.db.execute("SELECT QuestSortID,COUNT(*) FROM quest_template JOIN quest_template_addon USING (ID) WHERE QuestSortID<0 AND RequiredSkillID=0 GROUP BY 1"):
            self.assertNotIn(-sort, PROFESSION_SORTS, n)

    def test_the_validator_says_the_same_twice(self):
        ask = "SELECT quest,state,reason FROM quest_state ORDER BY quest"
        copy = sqlite3.connect(":memory:")
        self.db.backup(copy)
        Quests(copy, sqlite3.connect(WORK / "live.sqlite")).run()
        copy.row_factory = None
        self.assertEqual(Counter(copy.execute(ask)), Counter(self.db.execute(ask)))

    def test_nobody_waits_for_a_blocked_quest_to_appear(self):
        copy = sqlite3.connect(":memory:")
        self.db.backup(copy)
        phases = "SELECT COUNT(*) FROM conditions WHERE SourceTypeOrReferenceId=30 AND SourceEntry=156886"
        self.assertEqual(copy.execute(phases).fetchone()[0], 1)  # Meredy Huntswell appears after quest 55882
        copy.execute("DELETE FROM creature_questender WHERE quest=55882")
        copy.execute("DELETE FROM gameobject_questender WHERE quest=55882")
        Quests(copy, sqlite3.connect(WORK / "live.sqlite")).run()
        self.assertEqual(copy.execute(phases).fetchone()[0], 0)

    def test_no_item_means_another_of_esterias(self):
        from repair import retail_items
        live = dict(sqlite3.connect(WORK / "live.sqlite").execute("SELECT entry,name FROM item_template"))
        ours = {r[0] for r in self.db.execute("SELECT entry FROM item_template")}
        columns = [("quest_template", f"{c}{i}") for c, n in (("RewardItem", 4), ("RewardChoiceItemID", 6), ("RequiredItemId", 6), ("ItemDrop", 4)) for i in range(1, n + 1)]
        for table, column in [*columns, ("npc_vendor", "item"), ("creature_loot_template", "Item"), ("gameobject_loot_template", "Item")]:
            plain = " AND Reference=0" if "loot" in table else ""
            for (i,) in self.db.execute(f"SELECT DISTINCT `{column}` FROM `{table}` WHERE `{column}`>=56000{plain}").fetchall():
                if i not in ours and i in live and i in retail_items():
                    self.assertEqual(live[i].strip().lower(), retail_items()[i]["Display_lang"].strip().lower(), (table, i))

    def test_books_have_pages(self):
        live = {r[0] for r in sqlite3.connect(WORK / "live.sqlite").execute("SELECT ID FROM page_text")}
        pages = dict(self.db.execute("SELECT ID,NextPageID FROM page_text"))
        self.assertGreater(len(pages), 100)
        self.assertFalse(pages.keys() & live)
        for (page,) in self.db.execute("SELECT Data0 FROM gameobject_template WHERE type=9 AND Data0>0").fetchall():
            self.assertTrue(page in pages or page in live, page)
        self.assertTrue(all(not after or after in pages or after in live for after in pages.values()))

    def test_a_rare_stands_once_and_seasons_end(self):
        crowds = self.db.execute("SELECT p.max_limit,COUNT(*) FROM pool_creature c JOIN pool_template p ON p.entry=c.pool_entry GROUP BY p.entry").fetchall()
        self.assertGreater(len(crowds), 30)
        self.assertTrue(all(limit < places for limit, places in crowds))
        self.assertEqual(self.db.execute("SELECT COUNT(*) FROM gameobject g JOIN gameobject_template t ON t.entry=g.id WHERE t.name='Candy Bucket' "
                                         "AND g.guid NOT IN (SELECT guid FROM game_event_gameobject)").fetchone()[0], 0)

    def test_growing_rewards(self):
        import grow
        values = {r[1]: r for r in grow.table("ScalingStatValues").values()}
        rows = self.db.execute("SELECT i.entry,i.RequiredLevel,i.ScalingStatValue,s.Bonus_1,s.StatID_1,i.class FROM item_template i "
                               "LEFT JOIN scalingstatdistribution_dbc s ON s.ID=i.ScalingStatDistribution WHERE i.ScalingStatDistribution>0").fetchall()
        self.assertGreater(len(rows), 300)
        for entry, least, mask, bonus, stat, kind in rows:
            self.assertEqual(least, 10, entry)
            self.assertIsNotNone(bonus, entry)
            self.assertTrue(kind == 2 or stat > 0, entry)
            column = grow.COLUMN[mask & 0x4001F]
            self.assertLessEqual(values[10][column] * bonus, values[80][column] * bonus, entry)

    def test_quests_follow_the_player(self):
        self.assertEqual(self.db.execute("SELECT DISTINCT QuestLevel,MinLevel FROM quest_template").fetchall(), [(-1, 10)])
        self.assertEqual(self.db.execute("SELECT COUNT(*) FROM quest_template WHERE RewardMoney>0 AND RewardMoneyDifficulty NOT BETWEEN 1 AND 8").fetchone()[0], 0)

    def test_rewards_are_the_items_retail_gives(self):  # an unmapped number could be some other item of Esteria's
        from fill import REWARDS
        from repair import retail_items
        db, names = sqlite3.connect(WORK / "dumps" / "tdb_1210.sqlite"), {}
        for source in (sqlite3.connect(WORK / "live.sqlite"), sqlite3.connect(BUILD)):
            names |= dict(source.execute("SELECT entry,name FROM item_template"))
        items = [c for c in REWARDS if "Item" in c and "Quantity" not in c]
        ask, paid = f"SELECT ID,{','.join(items)} FROM quest_template", 0
        retail = {r[0]: [int(i or 0) for i in r[1:]] for r in db.execute(ask)}
        for quest, *ours in self.db.execute(ask):
            theirs = {retail_items()[i]["Display_lang"] for i in retail.get(quest, ()) if i in retail_items()}
            if theirs:
                paid += 1
                same = {i for i in ours if 0 < i < 56_000} & set(retail[quest])  # a stock item whose name Retail changed later
                self.assertTrue(same or theirs & {names.get(i) for i in ours}, quest)
        self.assertGreater(paid, 500)

    def test_no_quest_names_a_target_twice(self):  # the core would never fill the second slot
        for name, slots in (("RequiredNpcOrGo", 4), ("RequiredItemId", 6)):
            for r in self.db.execute(f"SELECT ID,{','.join(f'{name}{i}' for i in range(1, slots + 1))} FROM quest_template"):
                wanted = [t for t in tuple(r)[1:] if t]
                self.assertEqual(len(wanted), len(set(wanted)), r[0])

    def test_no_quest_object_serves_only_one_of_the_quests_that_need_it(self):
        for i in range(1, 5):
            self.assertEqual(self.db.execute(f"SELECT entry,Data1,ID FROM gameobject_template JOIN quest_template ON RequiredNpcOrGo{i}=-entry WHERE type=10 AND Data1>0 AND Data1<>ID").fetchall(), [])

    def test_vendors_pay_little_and_never_more_than_an_item_costs(self):
        self.assertEqual(self.db.execute("SELECT entry FROM item_template WHERE SellPrice>15000 OR Quality<2 AND SellPrice>1500").fetchall(), [])
        self.assertEqual(self.db.execute("SELECT DISTINCT i.entry FROM item_template i JOIN npc_vendor v ON v.item=i.entry "
                                         "WHERE v.ExtendedCost=0 AND i.SellPrice*i.BuyCount>i.BuyPrice*0.8").fetchall(), [])

    def test_exports_are_the_same_twice(self):
        files = lambda: {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted((WORK / "sql").rglob("*.sql"))}  # noqa: E731
        first = files()
        export.main()
        self.assertEqual(files(), first)


if __name__ == "__main__":
    unittest.main()
