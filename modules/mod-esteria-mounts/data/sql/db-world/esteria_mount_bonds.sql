-- Mount bonds (mod-esteria-mounts): the trees by type of mount, and the mounts that have a tree of their own.

CREATE TABLE IF NOT EXISTS `mount_bond_tree` (
    `id`   SMALLINT UNSIGNED NOT NULL COMMENT '1 ground, 2 flying and 3 aquatic are what mounts get by themselves',
    `name` VARCHAR(32) NOT NULL,
    PRIMARY KEY (`id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS `mount_bond_node` (
    `id`              SMALLINT UNSIGNED NOT NULL COMMENT 'tree_id * 10 + slot',
    `tree_id`         SMALLINT UNSIGNED NOT NULL,
    `slot`            TINYINT UNSIGNED NOT NULL COMMENT '1-8, the place in the window',
    `req_level`       SMALLINT UNSIGNED NOT NULL COMMENT 'bond level',
    `req_node`        SMALLINT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'must be at its highest rank',
    `max_rank`        TINYINT UNSIGNED NOT NULL,
    `cost`            TINYINT UNSIGNED NOT NULL COMMENT 'points per rank',
    `exclusive_group` TINYINT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'only one node of a group per tree',
    `effect_key`      VARCHAR(32) NOT NULL COMMENT 'ride_* and xp_pct of AscendantRules.h EFFECT_NAMES',
    `per_rank`        FLOAT NOT NULL DEFAULT 0 COMMENT 'amount = base + per_rank * rank',
    `base`            FLOAT NOT NULL DEFAULT 0,
    `param`           FLOAT NOT NULL DEFAULT 0,
    `name`            VARCHAR(48) NOT NULL,
    `description`     VARCHAR(255) NOT NULL COMMENT '{a} = amount, {p} = param',
    `icon`            VARCHAR(64) NOT NULL DEFAULT '',
    PRIMARY KEY (`id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS `mount_bond_mount` (
    `spell`   INT UNSIGNED NOT NULL COMMENT 'the mount spell a player learns',
    `tree_id` SMALLINT UNSIGNED NOT NULL,
    `comment` VARCHAR(64) NOT NULL DEFAULT '',
    PRIMARY KEY (`spell`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

DELETE FROM `mount_bond_tree` WHERE `id` IN (1, 2, 3);
INSERT INTO `mount_bond_tree` (`id`, `name`) VALUES
(1, 'Ground'),
(2, 'Flying'),
(3, 'Aquatic');

DELETE FROM `mount_bond_node` WHERE `id` IN (11, 12, 13, 14, 15, 16, 17, 18, 21, 22, 23, 24, 25, 26, 27, 28, 31, 32, 33, 34, 35, 36, 37, 38);
INSERT INTO `mount_bond_node` (`id`, `tree_id`, `slot`, `req_level`, `req_node`, `max_rank`, `cost`, `exclusive_group`, `effect_key`, `per_rank`, `base`, `param`, `name`, `description`, `icon`) VALUES
(11, 1, 1, 2, 0, 3, 1, 0, 'ride_cast', 5, 0, 0, 'Familiar Saddle',
    'You get on this mount {a}% faster.',
    'Ability_Mount_RidingHorse'),
(12, 1, 2, 2, 0, 3, 1, 0, 'ride_seat', 10, 0, 0, 'Calm Nature',
    '{a}% chance to shrug off a daze while you ride this mount.',
    'Ability_Hunter_BeastCall'),
(13, 1, 3, 6, 0, 3, 1, 0, 'ride_fall', 5, 0, 0, 'Sure Footed',
    'You can fall {a} yards farther without damage on this mount.',
    'Spell_Magic_FeatherFall'),
(14, 1, 4, 10, 11, 2, 2, 0, 'ride_swim', 10, 0, 0, 'Strong Swimmer',
    'You swim {a}% faster on this mount.',
    'Ability_Druid_AquaticForm'),
(15, 1, 5, 10, 12, 2, 2, 0, 'xp_pct', 10, 0, 0, 'Shared Road',
    '+{a}% bond XP for this mount.',
    'INV_Misc_Map_01'),
(16, 1, 6, 10, 0, 1, 1, 0, 'ride_flourish', 0, 1, 0, 'Grand Entrance',
    'A burst of golden light greets you every time you get on this mount.',
    'Spell_Holy_SurgeOfLight'),
(17, 1, 7, 20, 14, 1, 4, 1, 'ride_water', 0, 1, 0, 'Water Strider',
    'This mount walks on water.',
    'Spell_Frost_WindWalkOn'),
(18, 1, 8, 20, 15, 1, 4, 1, 'ride_seat', 0, 70, 0, 'Unshakable',
    '{a}% more chance to shrug off a daze while you ride this mount.',
    'Ability_Defend'),
(21, 2, 1, 2, 0, 3, 1, 0, 'ride_cast', 5, 0, 0, 'Familiar Saddle',
    'You get on this mount {a}% faster.',
    'Ability_Mount_RidingHorse'),
(22, 2, 2, 2, 0, 3, 1, 0, 'ride_seat', 10, 0, 0, 'Calm Nature',
    '{a}% chance to shrug off a daze while you ride this mount.',
    'Ability_Hunter_BeastCall'),
(23, 2, 3, 6, 0, 3, 1, 0, 'ride_fall', 5, 0, 0, 'Soft Landing',
    'You can fall {a} yards farther without damage on this mount.',
    'Spell_Magic_FeatherFall'),
(24, 2, 4, 10, 21, 2, 2, 0, 'ride_float', 4, 0, 0, 'Open Wings',
    'When you get off this mount in the air you fall slowly for {a} seconds.',
    'INV_Feather_01'),
(25, 2, 5, 10, 22, 2, 2, 0, 'xp_pct', 10, 0, 0, 'Shared Road',
    '+{a}% bond XP for this mount.',
    'INV_Misc_Map_01'),
(26, 2, 6, 10, 0, 1, 1, 0, 'ride_flourish', 0, 1, 0, 'Grand Entrance',
    'A burst of golden light greets you every time you get on this mount.',
    'Spell_Holy_SurgeOfLight'),
(27, 2, 7, 20, 24, 1, 4, 1, 'ride_float', 0, 15, 0, 'Guardian Descent',
    'When you get off this mount in the air you fall slowly for {a} seconds more.',
    'Spell_Holy_GuardianSpirit'),
(28, 2, 8, 20, 25, 1, 4, 1, 'ride_water', 0, 1, 0, 'Wave Skimmer',
    'This mount walks on water.',
    'Spell_Frost_WindWalkOn'),
(31, 3, 1, 2, 0, 3, 1, 0, 'ride_cast', 5, 0, 0, 'Familiar Saddle',
    'You get on this mount {a}% faster.',
    'Ability_Mount_RidingHorse'),
(32, 3, 2, 2, 0, 3, 1, 0, 'ride_seat', 10, 0, 0, 'Calm Nature',
    '{a}% chance to shrug off a daze while you ride this mount.',
    'Ability_Hunter_BeastCall'),
(33, 3, 3, 6, 0, 3, 1, 0, 'ride_swim', 10, 0, 0, 'Strong Swimmer',
    'You swim {a}% faster on this mount.',
    'Ability_Druid_AquaticForm'),
(34, 3, 4, 10, 31, 1, 3, 0, 'ride_breath', 0, 1, 0, 'Deep Breath',
    'You can breathe under water while you ride this mount.',
    'Spell_Shadow_DemonBreath'),
(35, 3, 5, 10, 32, 2, 2, 0, 'xp_pct', 10, 0, 0, 'Shared Road',
    '+{a}% bond XP for this mount.',
    'INV_Misc_Map_01'),
(36, 3, 6, 10, 0, 1, 1, 0, 'ride_flourish', 0, 1, 0, 'Grand Entrance',
    'A burst of golden light greets you every time you get on this mount.',
    'Spell_Holy_SurgeOfLight'),
(37, 3, 7, 20, 34, 1, 4, 1, 'ride_swim', 0, 40, 0, 'Riptide',
    'You swim {a}% faster still on this mount.',
    'Spell_Frost_SummonWaterElemental'),
(38, 3, 8, 20, 35, 1, 4, 1, 'ride_water', 0, 1, 0, 'Wave Skimmer',
    'This mount walks on water, and no longer dives.',
    'Spell_Frost_WindWalkOn');

DELETE FROM `mount_bond_mount` WHERE `spell` IN (30174, 58983, 64731);
INSERT INTO `mount_bond_mount` (`spell`, `tree_id`, `comment`) VALUES
(30174, 3, 'Riding Turtle'),
(58983, 1, 'Big Blizzard Bear: its spell only casts the right one'),
(64731, 3, 'Sea Turtle');
