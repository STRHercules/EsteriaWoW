-- Roaming beasts and bosses (RoamingBosses.cpp). Safe to run again.
-- Each boss borrows the model, level, spawn points and world loot of an ordinary creature (`source`) from its zone.
-- To add one: a free entry from 9991000 to 9991999, a source creature, and is_group 0 (solo) or 1 (three to five players).

CREATE TABLE IF NOT EXISTS `roaming_boss` (
    `entry` int unsigned NOT NULL COMMENT 'creature_template entry of the boss',
    `source` int unsigned NOT NULL COMMENT 'Creature whose spawn points the boss appears at and roams between',
    `is_group` tinyint unsigned NOT NULL DEFAULT 0 COMMENT '0 solo beast, 1 group boss',
    `name` varchar(100) NOT NULL,
    PRIMARY KEY (`entry`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

DELETE FROM `roaming_boss`;
INSERT INTO `roaming_boss` (`entry`, `source`, `is_group`, `name`) VALUES
-- Eastern Kingdoms
(9991001, 118, 0, 'Old Greymuzzle'),              -- Elwynn Forest
(9991002, 1196, 0, 'Frostpaw the Unsated'),       -- Dun Morogh
(9991003, 1548, 0, 'Gravegnaw'),                  -- Tirisfal Glades
(9991004, 15652, 0, 'Sunmane'),                   -- Eversong Woods
(9991005, 1766, 0, 'Moonhowl'),                   -- Silverpine Forest
(9991006, 1188, 0, 'Kolgrum Stonehide'),          -- Loch Modan
(9991007, 157, 0, 'Furrowgore'),                  -- Westfall
(9991008, 114, 1, 'Reaper Unit Zero'),            -- Westfall
(9991009, 16349, 0, 'Palefang the Bereft'),       -- Ghostlands
(9991010, 442, 0, 'Lady Silkfang'),               -- Redridge Mountains
(9991011, 213, 0, 'Nightmaw'),                    -- Duskwood
(9991012, 202, 1, 'Captain Hollowgrave'),         -- Duskwood
(9991013, 1020, 0, 'Razorcrest'),                 -- Wetlands
(9991014, 1040, 1, 'Mirelord Sogg'),              -- Wetlands
(9991015, 2356, 0, 'Old Thornhide'),              -- Hillsbrad Foothills
(9991016, 2406, 0, 'Vex Snowstalker'),            -- Alterac Mountains
(9991017, 2563, 0, 'Widow Harrowleg'),            -- Arathi Highlands
(9991018, 2592, 1, 'Bouldergrief'),               -- Arathi Highlands
(9991019, 682, 0, 'Sheerak the Striped Death'),   -- Stranglethorn Vale
(9991020, 1557, 1, 'Mukadda Treebreaker'),        -- Stranglethorn Vale
(9991021, 2732, 0, 'Dustfang'),                   -- Badlands
(9991022, 92, 1, 'Cragheart'),                    -- Badlands
(9991023, 767, 0, 'Murkstalker'),                 -- Swamp of Sorrows
(9991024, 766, 1, 'Weeping Strangleroot'),        -- Swamp of Sorrows
(9991025, 2926, 0, 'Silverdread'),                -- The Hinterlands
(9991026, 5858, 0, 'Emberweaver'),                -- Searing Gorge
(9991027, 5854, 1, 'Siegebreaker Mark IX'),       -- Searing Gorge
(9991028, 5988, 0, 'Venomspire'),                 -- Blasted Lands
(9991029, 7040, 1, 'Warlord Cinderscale'),        -- Burning Steppes
(9991030, 1817, 0, 'Blightfang'),                 -- Western Plaguelands
(9991031, 1816, 1, 'Grandsire Blightmaw'),        -- Western Plaguelands
(9991032, 8598, 0, 'Rotjaw'),                     -- Eastern Plaguelands
(9991033, 8543, 1, 'Patchgore'),                  -- Eastern Plaguelands
-- Kalimdor
(9991034, 3100, 0, 'Ironbristle'),                -- Durotar
(9991035, 2959, 0, 'Longshadow'),                 -- Mulgore
(9991036, 1999, 0, 'Broodmother Ysk'),            -- Teldrassil
(9991037, 17203, 0, 'Starless'),                  -- Azuremyst Isle
(9991038, 2164, 0, 'Foamjaw'),                    -- Darkshore
(9991039, 17347, 0, 'Crimsonhide'),               -- Bloodmyst Isle
(9991040, 3425, 0, 'Sunclaw'),                    -- The Barrens
(9991041, 3240, 1, 'Thunderhorn the Old'),        -- The Barrens
(9991042, 4007, 0, 'Skitterdoom'),                -- Stonetalon Mountains
(9991043, 3809, 0, 'Urgoth the Wroth'),           -- Ashenvale
(9991044, 3782, 1, 'Gnarlroot the Defiled'),      -- Ashenvale
(9991045, 4124, 0, 'Mesa Phantom'),               -- Thousand Needles
(9991046, 4728, 0, 'Stonegaze'),                  -- Desolace
(9991047, 4726, 1, 'Stormscale Ancient'),         -- Desolace
(9991048, 4412, 0, 'Marshweaver Nix'),            -- Dustwallow Marsh
(9991049, 4328, 1, 'Scalebane Vorzek'),           -- Dustwallow Marsh
(9991050, 5287, 0, 'Gloamhowl'),                  -- Feralas
(9991051, 5262, 1, 'Thunderfist Grodd'),          -- Feralas
(9991052, 5424, 0, 'Dunesting'),                  -- Tanaris
(9991053, 5420, 1, 'Mirrorhide'),                 -- Tanaris
(9991054, 8759, 0, 'Wildmane the Untamed'),       -- Azshara
(9991055, 8957, 0, 'Felmaul'),                    -- Felwood
(9991056, 7139, 1, 'Rotbough'),                   -- Felwood
(9991057, 6508, 0, 'Slashtalon'),                 -- Un'Goro Crater
(9991058, 9164, 1, 'Sailback the Eternal'),       -- Un'Goro Crater
(9991059, 7432, 0, 'Shiverfang'),                 -- Winterspring
(9991060, 7449, 1, 'Twinmaw'),                    -- Winterspring
(9991061, 11737, 0, 'Sandreaver Skarr'),          -- Silithus
(9991062, 11746, 1, 'Dunequake'),                 -- Silithus
-- Northrend
(9991063, 25675, 0, 'Rimefur'),                   -- Borean Tundra
(9991064, 24614, 1, 'Tundralord Ghom'),           -- Borean Tundra
(9991065, 24026, 0, 'Hrimgarn'),                  -- Howling Fjord
(9991066, 24271, 1, 'The Runeforged Breaker'),    -- Howling Fjord
(9991067, 27294, 0, 'Cairnpicker'),               -- Dragonblight
(9991068, 26316, 1, 'Glacierheart'),              -- Dragonblight
(9991069, 27408, 0, 'Duskmane'),                  -- Grizzly Hills
(9991070, 26347, 1, 'Colossus Varn'),             -- Grizzly Hills
(9991071, 28221, 0, 'Skarnweb'),                  -- Zul'Drak
(9991072, 28564, 1, 'Gorestitch'),                -- Zul'Drak
(9991073, 28001, 0, 'Emeraldclaw'),               -- Sholazar Basin
(9991074, 28009, 1, 'Old Shatterhorn'),           -- Sholazar Basin
(9991075, 31233, 0, 'Prismfang'),                 -- Crystalsong Forest
(9991076, 29469, 0, 'Avalanche'),                 -- The Storm Peaks
(9991077, 29504, 1, 'Tempest Vargrim'),           -- The Storm Peaks
(9991078, 31263, 0, 'Carcassian'),                -- Icecrown
(9991079, 30920, 1, 'Dreadheap');                 -- Icecrown

DELETE FROM `creature_template` WHERE `entry` BETWEEN 9991000 AND 9991999;
INSERT INTO `creature_template`
    (`entry`, `name`, `subname`, `minlevel`, `maxlevel`, `exp`, `faction`, `speed_walk`, `speed_run`, `detection_range`, `rank`,
     `DamageModifier`, `BaseAttackTime`, `RangeAttackTime`, `unit_class`, `family`, `type`, `lootid`, `skinloot`, `mingold`, `maxgold`,
     `HealthModifier`, `ManaModifier`, `ExperienceModifier`, `ScriptName`)
SELECT b.`entry`, b.`name`, IF(b.`is_group`, 'Roaming Boss', 'Roaming Beast'),
    GREATEST(s.`minlevel` - 1, 1), LEAST(s.`maxlevel` + 2, 83), s.`exp`, 14, s.`speed_walk`, s.`speed_run`, 25, IF(b.`is_group`, 2, 4),
    IF(b.`is_group`, 4.5, 2), 2000, 2000, s.`unit_class`, s.`family`, s.`type`, b.`entry`, s.`skinloot`, s.`maxlevel` * 100, s.`maxlevel` * 200,
    IF(b.`is_group`, 25, 6), s.`ManaModifier`, IF(b.`is_group`, 5, 3), 'npc_roaming_boss'
FROM `roaming_boss` b JOIN `creature_template` s ON s.`entry` = b.`source`;

DELETE FROM `creature_template_model` WHERE `CreatureID` BETWEEN 9991000 AND 9991999;
INSERT INTO `creature_template_model` (`CreatureID`, `Idx`, `CreatureDisplayID`, `DisplayScale`, `Probability`)
SELECT b.`entry`, 0, m.`CreatureDisplayID`, m.`DisplayScale` * IF(b.`is_group`, 2, 1.6), 1
FROM `roaming_boss` b JOIN `creature_template_model` m ON m.`CreatureID` = b.`source` AND m.`Idx` = 0;

-- Red spirit particles: big for beasts, super big for bosses.
DELETE FROM `creature_template_addon` WHERE `entry` BETWEEN 9991000 AND 9991999;
INSERT INTO `creature_template_addon` (`entry`, `auras`)
SELECT `entry`, IF(`is_group`, '31951', '31309') FROM `roaming_boss`;

-- Gear and recipes from the world loot of the source's level. Dungeon bosses always drop a rare; these seldom do.
-- Dreamshards, Dream Crates and Dream tokens are personal and come from the script.
DELETE FROM `creature_loot_template` WHERE `Entry` BETWEEN 9991000 AND 9991999;
INSERT INTO `creature_loot_template` (`Entry`, `Item`, `Reference`, `Chance`, `GroupId`, `Comment`)
SELECT x.`entry`, x.`Item`, x.`Reference`, x.`total` / COUNT(*) OVER (PARTITION BY x.`entry`, x.`grp`), x.`grp`, CONCAT(x.`name`, ' - ', x.`Comment`)
FROM (
    SELECT b.`entry`, b.`name`, r.`Item`, r.`Reference`, r.`Comment`,
        CASE WHEN r.`Comment` LIKE '% Greens %' THEN 1 WHEN r.`Comment` LIKE '% Blues %' THEN 2 ELSE 3 END AS `grp`,
        CASE WHEN r.`Comment` LIKE '% Greens %' THEN IF(b.`is_group`, 60, 35)
             WHEN r.`Comment` LIKE '% Blues %' THEN IF(b.`is_group`, 15, 5)
             ELSE IF(b.`is_group`, 10, 6) END AS `total`
    FROM `roaming_boss` b
    JOIN (SELECT `Entry`, MAX(`Reference`) AS `world` FROM `creature_loot_template` WHERE `Comment` LIKE '%World Loot%' GROUP BY `Entry`) w
        ON w.`Entry` = (SELECT `lootid` FROM `creature_template` WHERE `entry` = b.`source`)
    JOIN `reference_loot_template` r ON r.`Entry` = w.`world` AND r.`Reference` <> 0
    WHERE r.`Comment` LIKE '% Greens %' OR r.`Comment` LIKE '% Blues %' OR r.`Comment` LIKE '% Patterns %'
) x;

-- Northrend's world loot has no pattern groups, so link its recipe tables directly; the level 80 ones only from level 77.
INSERT INTO `creature_loot_template` (`Entry`, `Item`, `Reference`, `Chance`, `GroupId`, `Comment`)
SELECT b.`entry`, r.`Reference` - 1260000, r.`Reference`, IF(b.`is_group`, 10, 6) / IF(s.`minlevel` >= 77, 3, 1), 3, CONCAT(b.`name`, ' - ', r.`Comment`)
FROM `roaming_boss` b
JOIN `creature_template` s ON s.`entry` = b.`source` AND s.`minlevel` >= 66
JOIN (SELECT 1260001 AS `Reference`, 66 AS `lvl`, 'Cooking Recipes' AS `Comment`
      UNION ALL SELECT 1260002, 77, 'Tailoring Patterns'
      UNION ALL SELECT 1260003, 77, 'Jewelcrafting Designs') r ON s.`minlevel` >= r.`lvl`;
