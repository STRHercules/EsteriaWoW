-- Esteria's Enchanted Steed Chest: the catch-all mount crate, with every mount an item can teach. The chest is only
-- found (raid bosses, world bosses, holiday bosses); its key is sold in Collections, Crates for Dreamshards.
-- Client half: tools/stage_steed_chest.py. Safe to run again: that also adds mounts made since.

-- Flags 2048 (as on emblems): when a chest drops, everyone who may loot the boss gets their own.
DELETE FROM `item_template` WHERE `entry` IN (3450003, 3450103);
INSERT INTO `item_template` (`entry`, `class`, `subclass`, `name`, `displayid`, `Quality`, `Flags`, `InventoryType`,
`ItemLevel`, `stackable`, `maxcount`, `bonding`, `BuyPrice`, `SellPrice`, `spellid_1`, `spelltrigger_1`,
`spellcharges_1`, `ScriptName`, `description`) VALUES
(3450003, 15, 4, 'Enchanted Steed Key', 3450003, 4, 0, 0, 1, 100, 0, 0, 0, 0, 0, 0, 0, '',
 'Opens Esteria''s Enchanted Steed Chest. Bought with Dreamshards in Collections, Crates.'),
(3450103, 15, 4, 'Esteria''s Enchanted Steed Chest', 3450103, 4, 2048, 0, 1, 100, 0, 0, 0, 0, 900253, 0, 0,
 'item_esteria_crate', 'Holds a mount you do not own yet. Open it with an Enchanted Steed Key in Collections, Crates.');

DELETE FROM `itemdisplayinfo_dbc` WHERE `ID` IN (3450003, 3450103);
INSERT INTO `itemdisplayinfo_dbc` (`ID`, `InventoryIcon_1`) VALUES
(3450003, 'EsteriaCrate-3450003'),
(3450103, 'EsteriaCrate-3450103');

-- The chest's use spell: the item script acts before it is cast.
DELETE FROM `spell_dbc` WHERE `ID` = 900253;
DROP TEMPORARY TABLE IF EXISTS `steed_spell`;
CREATE TEMPORARY TABLE `steed_spell` AS SELECT * FROM `spell_dbc` WHERE `ID` = 3420001;
UPDATE `steed_spell` SET `ID` = 900253, `Name_Lang_enUS` = 'Open Enchanted Steed Chest',
`Description_Lang_enUS` = 'Opens the Crates window. An Enchanted Steed Key opens the chest.';
INSERT INTO `spell_dbc` SELECT * FROM `steed_spell`;
DROP TEMPORARY TABLE `steed_spell`;

-- 100 Dreamshards (900200) a key; price 0 = the chest itself is never sold.
DELETE FROM `esteria_crate_key` WHERE `item` = 3450003;
INSERT INTO `esteria_crate_key` (`item`, `price`, `max_per_purchase`, `currency`) VALUES
(3450003, 100, 10, 900200);

DELETE FROM `esteria_crate_edition` WHERE `crate` = 3450103;
INSERT INTO `esteria_crate_edition` (`crate`, `key_item`, `pool`, `price`, `enabled`) VALUES
(3450103, 3450003, 4, 0, 1);

-- Pool 4: every mount, all with the same chance. Two items can teach the same mount: it is listed once, by the item
-- without a reputation requirement if there is one. (Pool 3 was the chest's first day: 22 steeds.)
ALTER TABLE `esteria_crate_reward` MODIFY `idx` SMALLINT UNSIGNED NOT NULL COMMENT 'display order';
DELETE FROM `esteria_crate_reward` WHERE `pool` = 4;
INSERT INTO `esteria_crate_reward` (`pool`, `idx`, `item`, `count`, `weight`, `rarity`)
SELECT 4, ROW_NUMBER() OVER (ORDER BY `Quality` DESC, `name`, `entry`) - 1, `entry`, 1, 1, `Quality`
FROM (
    SELECT `entry`, `name`, `Quality`, ROW_NUMBER() OVER (PARTITION BY `spellid_2`
        ORDER BY `RequiredReputationFaction` > 0, `entry`) AS `choice`
    FROM `item_template`
    WHERE `spellid_1` IN (483, 55884) AND `spelltrigger_2` = 6 AND `spellid_2` > 0
        AND ((`class` = 15 AND `subclass` = 5)
            OR `entry` IN (20221, 23193, 23720)) -- Foror's Fabled Steed, Naxxramas Deathcharger, Riding Turtle
        AND `entry` NOT IN (
            1002452, 1002453, 1002454, 1002455, 1002915, 1002916, 1002917, -- their spell does not exist
            236415, 428236, 439040, 901300)                                -- their mount creature does not exist
) `mounts`
WHERE `choice` = 1;

-- Raid bosses, 10%, in every size and difficulty. Where only the last of several bosses to die can be looted, all of
-- them are listed; where all can be looted, one is.
DELETE FROM `creature_loot_template` WHERE `Item` = 3450103;
INSERT INTO `creature_loot_template` (`Entry`, `Item`, `Reference`, `Chance`, `QuestRequired`, `LootMode`, `GroupId`,
`MinCount`, `MaxCount`, `Comment`)
SELECT DISTINCT `t`.`lootid`, 3450103, 0, 10, 0, 1, 0, 1, 1, 'Enchanted Steed Chest - raid boss'
FROM `creature_template` `b`
JOIN `creature_template` `t`
    ON `t`.`entry` IN (`b`.`entry`, `b`.`difficulty_entry_1`, `b`.`difficulty_entry_2`, `b`.`difficulty_entry_3`)
WHERE `t`.`lootid` > 0 AND `b`.`entry` IN (
    12118, 11982, 12259, 12057, 12264, 12056, 12098, 11988, 11502,              -- Molten Core
    10184,                                                                      -- Onyxia's Lair
    12435, 13020, 12017, 11983, 14601, 11981, 14020, 11583,                     -- Blackwing Lair
    14507, 14517, 14510, 11382, 15082, 15083, 15084, 15085, 14509, 15114, 14515, 11380, 14834, -- Zul'Gurub
    15348, 15341, 15340, 15370, 15369, 15339,                                   -- Ruins of Ahn'Qiraj
    15263, 15511, 15543, 15544, 15516, 15510, 15299, 15509, 15275, 15517, 15727, -- Temple of Ahn'Qiraj
    16152, 15687, 16457, 17521, 17534, 18168, 15691, 15688, 16524, 15689, 15690, 17225, -- Karazhan
    18831, 19044, 17257,                                                        -- Gruul, Magtheridon
    21216, 21217, 21215, 21214, 21213, 21212,                                   -- Serpentshrine Cavern
    19514, 19516, 18805, 19622,                                                 -- Tempest Keep
    17767, 17808, 17888, 17842, 17968,                                          -- Mount Hyjal
    22887, 22898, 22841, 22871, 22948, 23420, 22947, 22949, 22917,              -- Black Temple
    23574, 23576, 23578, 23577, 24239, 23863,                                   -- Zul'Aman
    24892, 24882, 25038, 25165, 25166, 25840, 25315,                            -- Sunwell Plateau
    15956, 15953, 15952, 15954, 15936, 16011, 16061, 16060, 16028, 15931, 15932, 15928, 15989, 15990, -- Naxxramas
    28860,                                                                      -- Obsidian Sanctum
    31125, 33993, 35013, 38433,                                                 -- Vault of Archavon
    33113, 33118, 33186, 33293, 32857, 32867, 32927, 33515, 33271, 33288,       -- Ulduar
    34797, 34780, 34496, 34564,                                                 -- Trial of the Crusader
    36612, 36855, 36626, 36627, 36678, 37970, 37955, 36853, 36597,              -- Icecrown Citadel
    39863                                                                       -- Ruby Sanctum
);

-- World bosses, 25%: Azuregos, Lord Kazzak, the four dragons of nightmare, Doom Lord Kazzak, Doomwalker, and Omen
-- (Lunar Festival).
INSERT INTO `creature_loot_template` (`Entry`, `Item`, `Reference`, `Chance`, `QuestRequired`, `LootMode`, `GroupId`,
`MinCount`, `MaxCount`, `Comment`)
SELECT DISTINCT `lootid`, 3450103, 0, 25, 0, 1, 0, 1, 1, 'Enchanted Steed Chest - world boss'
FROM `creature_template`
WHERE `lootid` > 0 AND `entry` IN (6109, 12397, 14887, 14888, 14889, 14890, 18728, 17711, 15467);

-- Raid bosses whose loot is in a chest, 10%.
DELETE FROM `gameobject_loot_template` WHERE `Item` = 3450103;
INSERT INTO `gameobject_loot_template` (`Entry`, `Item`, `Reference`, `Chance`, `QuestRequired`, `LootMode`, `GroupId`,
`MinCount`, `MaxCount`, `Comment`)
SELECT DISTINCT `Data1`, 3450103, 0, 10, 0, 1, 0, 1, 1, 'Enchanted Steed Chest - raid boss'
FROM `gameobject_template`
WHERE `type` = 3 AND `Data1` > 0 AND `entry` IN (
    179703,                                                                     -- Majordomo Executus
    185119,                                                                     -- Karazhan chess event
    181366, 193426,                                                             -- Four Horsemen
    193905, 193967,                                                             -- Malygos
    195046, 195047,                                                             -- Kologarn
    194307, 194308,                                                             -- Hodir
    194312, 194313, 194314, 194315,                                             -- Thorim
    194324, 194325, 194326, 194327, 194328, 194329, 194330, 194331,             -- Freya
    194789, 194956, 194957, 194958,                                             -- Mimiron
    194821, 194822,                                                             -- Algalon
    195631, 195632, 195633, 195635,                                             -- Faction Champions
    201872, 201873, 201874, 201875, 202177, 202178, 202179, 202180,             -- Icecrown gunship battle
    202238, 202239, 202240, 202241,                                             -- Deathbringer Saurfang
    201959, 202338, 202339, 202340                                              -- Valithria Dreamwalker
);

-- Holiday bosses, 15%, in the reward bag each player gets for the first kill of the day: Headless Horseman,
-- Coren Direbrew, Ahune, Crown Chemical Co.
DELETE FROM `item_loot_template` WHERE `Item` = 3450103;
INSERT INTO `item_loot_template` (`Entry`, `Item`, `Reference`, `Chance`, `QuestRequired`, `LootMode`, `GroupId`,
`MinCount`, `MaxCount`, `Comment`) VALUES
(54516, 3450103, 0, 15, 0, 1, 0, 1, 1, 'Loot-Filled Pumpkin - Enchanted Steed Chest'),
(54535, 3450103, 0, 15, 0, 1, 0, 1, 1, 'Keg-Shaped Treasure Chest - Enchanted Steed Chest'),
(54536, 3450103, 0, 15, 0, 1, 0, 1, 1, 'Satchel of Chilled Goods - Enchanted Steed Chest'),
(54537, 3450103, 0, 15, 0, 1, 0, 1, 1, 'Heart-Shaped Box - Enchanted Steed Chest');
