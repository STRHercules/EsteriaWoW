-- The DexNav (acore_world): a key item that lists the Pokemon living in the zone and finds the one you pick
-- (src/BattlemonDexNav.h). Entry 964001 must match BattlemonDexNav::ITEM_ENTRY and tools/stage_item_icons.py.
-- Every Battlemon trainer is given one at login. It shows the Poke Radar's icon (display 965000 + 661, staged by
-- tools/stage_item_icons.py). Spell 18282 ("Dummy Spell") only makes the client offer right-click; the item
-- script claims the use and nothing is cast. Safe to run as many times as you like.

DELETE FROM `item_template` WHERE `entry` = 964001;
INSERT INTO `item_template` (`entry`, `class`, `subclass`, `name`, `displayid`, `Quality`, `Flags`, `BuyCount`,
  `BuyPrice`, `SellPrice`, `InventoryType`, `stackable`, `spellid_1`, `spelltrigger_1`, `spellcharges_1`,
  `spellcooldown_1`, `bonding`, `description`, `ScriptName`, `VerifiedBuild`)
VALUES (964001, 15, 4, 'DexNav', 965661, 3, 0, 1, 0, 0, 0, 1, 18282, 0, 0, -1, 1,
  'Use: see which Pokemon live here and search for one nearby. Searching the same Pokemon again and again finds shinies more often.',
  'item_battlemon_dexnav', 12340);
