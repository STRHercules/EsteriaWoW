-- Every Battlemon item as a WoW item (acore_world), so it can be traded, mailed and sold on the auction house.
-- Entries follow src/BattlemonBall.h. Everything is built from the catalog tables, so re-running this after new
-- items or species picks them up. Safe to run as many times as you like.
--
-- Bag items: 965000 + battlemon_items.id. The Bag screen's TAKE OUT turns bag items into these; right-clicking one
-- (or FROM WOW BAGS on the Bag screen) puts it back. They are filed under the auction house category that fits
-- their pocket.
--
-- Sealed Pokemon: 4935000 + ((ball item id - 405) * 2 + shiny) * 1100 + species id (the dev client refuses added
-- item rows above 5000000), one per ball, species and shiny
-- state, named "<Ball>: <Species>" ("Shiny Ultra Ball: Charizard"), under Miscellaneous > Pet. Each item instance
-- is one Pokemon (characters.battlemon_ball_item); right-clicking it takes the Pokemon back.
--
-- Both use spell 18282 ("Dummy Spell", no tooltip text) only so the client offers right-click; the item scripts
-- claim the click and nothing is cast. SellPrice 0: vendors refuse them (points buy them in the shop).
-- No non-ASCII text in this file: names come from the catalog tables.
--
-- Icons: display 965000 + item id is icon BM_<INTERNAL_NAME>. The client gets those rows and the icon files from
-- tools/stage_item_icons.py; the rows below are the server's copy (the Esteria Inventory names icons from it). Only
-- ids in that range are touched: the table holds full display rows for other items.

INSERT IGNORE INTO `itemdisplayinfo_dbc` (`ID`, `InventoryIcon_1`)
SELECT 965000 + i.`id`, CONCAT('BM_', i.`internal_name`) FROM `battlemon_items` i WHERE i.`id` < 1000;
UPDATE `itemdisplayinfo_dbc` d JOIN `battlemon_items` i ON d.`ID` = 965000 + i.`id`
SET d.`InventoryIcon_1` = CONCAT('BM_', i.`internal_name`) WHERE d.`ID` BETWEEN 965000 AND 965999;

DELETE FROM `item_template` WHERE `entry` BETWEEN 965000 AND 965999;
INSERT INTO `item_template` (`entry`, `class`, `subclass`, `name`, `displayid`, `Quality`, `Flags`, `BuyCount`,
  `BuyPrice`, `SellPrice`, `InventoryType`, `stackable`, `spellid_1`, `spelltrigger_1`, `spellcharges_1`,
  `spellcooldown_1`, `description`, `ScriptName`, `VerifiedBuild`)
SELECT 965000 + i.`id`,
  -- 0 Consumable (1 potion, 2 elixir, 4 scroll, 5 food, 8 other) or 15 Miscellaneous (4 other)
  CASE i.`pocket` WHEN 2 THEN 0 WHEN 3 THEN 0 WHEN 4 THEN 0 WHEN 5 THEN 0 WHEN 7 THEN 0 ELSE 15 END,
  CASE i.`pocket` WHEN 2 THEN 1 WHEN 3 THEN 8 WHEN 4 THEN 4 WHEN 5 THEN 5 WHEN 7 THEN 2 ELSE 4 END,
  i.`name`,
  965000 + i.`id`,             -- its own icon display (tools/stage_item_icons.py)
  1, 0, 1, 0, 0, 0, 999, 18282, 0, 0, -1,
  LEFT(CONCAT(COALESCE(i.`description`, ''), IF(i.`battle_use` = 'OnFoe',
    ' Use: throw it at the wild Pokemon you target, or put it in your Battlemon bag.',
    ' Use: put it in your Battlemon bag.')), 1000),
  'item_battlemon_bag', 12340
FROM `battlemon_items` i
WHERE i.`id` < 1000;

-- The first numbering (5000000 + ball id * 4096 + ...) went past the client's limit; nothing was ever sealed with it.
DELETE FROM `item_template` WHERE `entry` BETWEEN 5000000 AND 6999999;
DELETE FROM `item_template` WHERE `entry` BETWEEN 4935000 AND 4996599;
INSERT INTO `item_template` (`entry`, `class`, `subclass`, `name`, `displayid`, `Quality`, `Flags`, `BuyCount`,
  `BuyPrice`, `SellPrice`, `InventoryType`, `stackable`, `spellid_1`, `spelltrigger_1`, `spellcharges_1`,
  `spellcooldown_1`, `description`, `ScriptName`, `VerifiedBuild`)
SELECT 4935000 + ((b.`id` - 405) * 2 + sh.`v`) * 1100 + s.`id`,
  15, 2,
  CONCAT(IF(sh.`v` = 1, 'Shiny ', ''), b.`name`, ': ', s.`name`),
  965000 + b.`id`,             -- the ball's icon
  IF(sh.`v` = 1, 3, 2),
  32,                          -- NO_USER_DESTROY: a Pokemon is never deleted by accident
  1, 0, 0, 0, 1, 18282, 0, 0, -1,
  CONCAT('Holds one ', IF(sh.`v` = 1, 'shiny ', ''), s.`name`,
    '. Hover for its level, nature and original trainer. Use: take it into your Battlemon collection.'),
  'item_battlemon_ball', 12340
FROM `battlemon_items` b
JOIN `battlemon_species` s ON s.`id` < 1100
JOIN (SELECT 0 AS `v` UNION ALL SELECT 1) sh
WHERE b.`pocket` = 3 AND b.`id` BETWEEN 405 AND 432;

-- The 2026-11-05 one-per-species balls still open the Pokemon sealed in them; give them the silent spell and their
-- names back (that file's accented literal could arrive double-encoded).
UPDATE `item_template` t
JOIN `battlemon_species` s ON t.`entry` IN (960000 + s.`id`, 962000 + s.`id`)
JOIN `battlemon_items` b ON b.`internal_name` = 'POKEBALL'
SET t.`spellid_1` = 18282, t.`displayid` = 965000 + b.`id`,
    t.`name` = CONCAT(IF(t.`entry` >= 962000, 'Shiny ', ''), b.`name`, ': ', s.`name`)
WHERE t.`entry` BETWEEN 960000 AND 963999;
