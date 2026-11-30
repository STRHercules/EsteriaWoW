-- Pokemon Egg (acore_world): one WoW item for every egg; the egg inside is characters.battlemon_egg.item_guid
-- (src/BattlemonEggs.cpp). Entry 964002 must match BattlemonBall::EGG_ITEM_ENTRY and tools/stage_item_icons.py.
-- It borrows the stock egg icon (display 18047, INV_Egg_02). Spell 18282 ("Dummy Spell") only makes the client offer
-- right-click; the item script claims the use. NO_USER_DESTROY (32): an egg is never deleted by accident; SellPrice 0:
-- vendors refuse it. Tooltips add the steps left from the server (EGGINFO). Safe to run as many times as you like.

DELETE FROM `item_template` WHERE `entry` = 964002;
INSERT INTO `item_template` (`entry`, `class`, `subclass`, `name`, `displayid`, `Quality`, `Flags`, `BuyCount`,
  `BuyPrice`, `SellPrice`, `InventoryType`, `stackable`, `spellid_1`, `spelltrigger_1`, `spellcharges_1`,
  `spellcooldown_1`, `bonding`, `description`, `ScriptName`, `VerifiedBuild`)
VALUES (964002, 15, 2, 'Pokemon Egg', 18047, 2, 32, 1, 0, 0, 0, 1, 18282, 0, 0, -1, 0,
  'Hatches as you walk, ride or fly with it in your bags. Use: open your Egg Box.',
  'item_battlemon_egg', 12340);
