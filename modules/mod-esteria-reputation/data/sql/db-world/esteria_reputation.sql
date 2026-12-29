-- Reputation tokens (src/EsteriaReputation.cpp): entry = 4300000 + faction * 10 + amount index.
-- Not for the Oracles and the Frenzyheart: changing sides sets either to Honored, which would be free reputation.
-- Spell 18282 only makes the item usable. No prices, so vendors and the auction house bot never deal in them.
DROP TEMPORARY TABLE IF EXISTS `rep_token_faction`;
CREATE TEMPORARY TABLE `rep_token_faction` (`id` INT UNSIGNED PRIMARY KEY, `name` VARCHAR(64) NOT NULL);
INSERT INTO `rep_token_faction` (`id`, `name`) VALUES
  (21, 'Booty Bay'), (47, 'Ironforge'), (54, 'Gnomeregan Exiles'), (59, 'Thorium Brotherhood'), (68, 'Undercity'),
  (69, 'Darnassus'), (70, 'Syndicate'), (72, 'Stormwind'), (76, 'Orgrimmar'), (81, 'Thunder Bluff'),
  (87, 'Bloodsail Buccaneers'), (92, 'Gelkis Clan Centaur'), (93, 'Magram Clan Centaur'), (270, 'Zandalar Tribe'),
  (349, 'Ravenholdt'), (369, 'Gadgetzan'), (470, 'Ratchet'), (509, 'The League of Arathor'), (510, 'The Defilers'),
  (529, 'Argent Dawn'), (530, 'Darkspear Trolls'), (576, 'Timbermaw Hold'), (577, 'Everlook'),
  (589, 'Wintersaber Trainers'), (609, 'Cenarion Circle'), (729, 'Frostwolf Clan'), (730, 'Stormpike Guard'),
  (749, 'Hydraxian Waterlords'), (809, 'Shen''dralar'), (889, 'Warsong Outriders'), (890, 'Silverwing Sentinels'),
  (909, 'Darkmoon Faire'), (910, 'Brood of Nozdormu'), (911, 'Silvermoon City'), (922, 'Tranquillien'),
  (930, 'Exodar'), (932, 'The Aldor'), (933, 'The Consortium'), (934, 'The Scryers'), (935, 'The Sha''tar'),
  (941, 'The Mag''har'), (942, 'Cenarion Expedition'), (946, 'Honor Hold'), (947, 'Thrallmar'),
  (967, 'The Violet Eye'), (970, 'Sporeggar'), (978, 'Kurenai'), (989, 'Keepers of Time'),
  (990, 'The Scale of the Sands'), (1011, 'Lower City'), (1012, 'Ashtongue Deathsworn'), (1015, 'Netherwing'),
  (1031, 'Sha''tari Skyguard'), (1037, 'Alliance Vanguard'), (1038, 'Ogri''la'), (1050, 'Valiance Expedition'),
  (1052, 'Horde Expedition'), (1064, 'The Taunka'), (1067, 'The Hand of Vengeance'), (1068, 'Explorers'' League'),
  (1073, 'The Kalu''ak'), (1077, 'Shattered Sun Offensive'), (1085, 'Warsong Offensive'), (1090, 'Kirin Tor'),
  (1091, 'The Wyrmrest Accord'), (1094, 'The Silver Covenant'), (1098, 'Knights of the Ebon Blade'),
  (1106, 'Argent Crusade'), (1119, 'The Sons of Hodir'),
  (1124, 'The Sunreavers'), (1126, 'The Frostborn'), (1156, 'The Ashen Verdict');

DROP TEMPORARY TABLE IF EXISTS `rep_token_amount`;
CREATE TEMPORARY TABLE `rep_token_amount` (`idx` TINYINT UNSIGNED PRIMARY KEY, `amount` INT UNSIGNED NOT NULL);
INSERT INTO `rep_token_amount` (`idx`, `amount`) VALUES (0, 100), (1, 500), (2, 1000), (3, 5000), (4, 10000);

DELETE FROM `item_template` WHERE `entry` BETWEEN 4300000 AND 4319999;
INSERT INTO `item_template` (`entry`, `class`, `subclass`, `name`, `displayid`, `Quality`, `AllowableClass`,
  `AllowableRace`, `ItemLevel`, `stackable`, `bonding`, `spellid_1`, `spelltrigger_1`, `description`, `ScriptName`)
SELECT 4300000 + `f`.`id` * 10 + `a`.`idx`, 15, 0,
  CONCAT(`f`.`name`, ' Reputation Token (', FORMAT(`a`.`amount`, 0, 'en_US'), ')'), 58463, 2, -1, -1, 1, 1, 0, 18282, 0,
  CONCAT('Use: adds ', FORMAT(`a`.`amount`, 0, 'en_US'), ' reputation with ', `f`.`name`,
    ' to your whole account. Can be traded, mailed or sold.'), 'item_esteria_reputation_token'
FROM `rep_token_faction` AS `f` CROSS JOIN `rep_token_amount` AS `a`;

-- The client needs the same rows: tools/client_items.py.
DELETE FROM `item_dbc` WHERE `ID` BETWEEN 4300000 AND 4319999;
INSERT INTO `item_dbc` (`ID`, `ClassID`, `SubclassID`, `Sound_Override_Subclassid`, `Material`, `DisplayInfoID`,
  `InventoryType`, `SheatheType`)
SELECT `entry`, `class`, `subclass`, -1, `Material`, `displayid`, 0, 0 FROM `item_template`
WHERE `entry` BETWEEN 4300000 AND 4319999;

DROP TEMPORARY TABLE `rep_token_faction`;
DROP TEMPORARY TABLE `rep_token_amount`;
