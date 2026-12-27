-- Items that keep their binding when Esteria.Items.FreeTrade is on. Quest items, account-bound items and currencies
-- need no row. An empty table switches the setting off.
CREATE TABLE IF NOT EXISTS `item_stays_bound` (
  `entry` int unsigned NOT NULL,
  `reason` varchar(100) NOT NULL DEFAULT '',
  PRIMARY KEY (`entry`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

DELETE FROM `item_stays_bound` WHERE `entry` IN
(70001, 901211, 914800, 951076, 951077, 1001933, 9500200, 9510710, 9510711, 9510712, 9510713);
INSERT INTO `item_stays_bound` (`entry`, `reason`) VALUES
(70001, 'Mythic keystone'),
(901211, 'Bought with Ear Trophies'),
(914800, 'Skateboard, one per character'),
(951076, 'Bought with Ear Trophies'),
(951077, 'Bought with Ear Trophies'),
(1001933, 'Bought with Ear Trophies'),
(9500200, 'House hearth, one per character'),
(9510710, 'Ear Trophy'),
(9510711, 'Bought with Ear Trophies'),
(9510712, 'Bought with Ear Trophies'),
(9510713, 'Bought with Ear Trophies');

DELETE FROM `item_stays_bound` WHERE `entry` BETWEEN 900001 AND 900199;
INSERT INTO `item_stays_bound` (`entry`, `reason`)
SELECT `entry`, 'Season pass reward' FROM `item_template` WHERE `entry` BETWEEN 900001 AND 900199;

-- Relic Dust: what salvage returns for gear nobody crafted. Copied from Infinite Dust for its icon and bag type.
DELETE FROM `item_template` WHERE `entry` = 951080;
DROP TEMPORARY TABLE IF EXISTS `relic_dust`;
CREATE TEMPORARY TABLE `relic_dust` AS SELECT * FROM `item_template` WHERE `entry` = 34054;
UPDATE `relic_dust` SET `entry` = 951080, `name` = 'Relic Dust', `Quality` = 2, `BuyPrice` = 0, `SellPrice` = 0,
  `bonding` = 0, `stackable` = 1000, `description` = 'What remains of old gear.';
INSERT INTO `item_template` SELECT * FROM `relic_dust`;
DROP TEMPORARY TABLE `relic_dust`;

DELETE FROM `item_dbc` WHERE `ID` = 951080;
INSERT INTO `item_dbc`
(`ID`, `ClassID`, `SubclassID`, `Sound_Override_Subclassid`, `Material`, `DisplayInfoID`, `InventoryType`, `SheatheType`)
SELECT `entry`, `class`, `subclass`, `SoundOverrideSubclass`, `Material`, `displayid`, `InventoryType`, `sheath`
FROM `item_template` WHERE `entry` = 951080;
