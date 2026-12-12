-- Legacy node definitions (mod-esteria-legacy). Rows arrive in phase 2.

CREATE TABLE IF NOT EXISTS `legacy_node` (
    `id`                SMALLINT UNSIGNED NOT NULL,
    `tree`              TINYINT UNSIGNED NOT NULL DEFAULT 0 COMMENT '0 main, 1 PvP',
    `branch`            TINYINT UNSIGNED NOT NULL,
    `tier`              TINYINT UNSIGNED NOT NULL,
    `max_rank`          TINYINT UNSIGNED NOT NULL DEFAULT 1,
    `cost`              TINYINT UNSIGNED NOT NULL DEFAULT 1,
    `requires_node`     SMALLINT UNSIGNED NOT NULL DEFAULT 0,
    `requires_affinity` TINYINT UNSIGNED NOT NULL DEFAULT 0,
    `effect_type`       TINYINT UNSIGNED NOT NULL DEFAULT 0 COMMENT '0 aura spell, 1 server modifier',
    `effect_spell`      INT UNSIGNED NOT NULL DEFAULT 0,
    `effect_key`        VARCHAR(32) NOT NULL DEFAULT '',
    `effect_value`      FLOAT NOT NULL DEFAULT 0,
    `pve_combat`        TINYINT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'main-tree combat node: off in every PvP context',
    `name`              VARCHAR(64) NOT NULL DEFAULT '',
    `description`       VARCHAR(255) NOT NULL DEFAULT '',
    `icon`              VARCHAR(128) NOT NULL DEFAULT '',
    PRIMARY KEY (`id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

-- Phase 2 nodes: the root plus tiers 1-2 of the branches whose effects have server hooks today.
-- Branches: 0 Warfare, 1 Exploration, 2 Artisanry, 3 Survival, 4 Commerce, 5 Homesteading, 6 Companionship,
-- 7 Infamy; 255 = the root. Homesteading, Companionship and Infamy nodes arrive in phase 5 (below).
-- effect_value is per rank. Tier 1 needs the root; tier n needs (n-1) * 5 points spent in that branch.
-- requires_affinity: 1 = Legacy.AffinityTier1 Branch Affinity (tier III), 2 = Legacy.AffinityTier2 (capstone).
DELETE FROM `legacy_node` WHERE `id` IN (1, 101, 102, 103, 104, 105, 106, 201, 202, 203, 204, 205, 206,
    301, 302, 303, 304, 305, 306, 401, 402, 403, 404, 405, 406, 501, 502, 503, 504, 505, 506,
    601, 602, 603, 604, 605, 606, 701, 702, 703, 704, 705, 706, 801, 802, 803, 804, 805, 806,
    107, 407, 707, 1101, 1103, 1105, 1106, 1201, 1202, 1203, 1205, 1206, 1301, 1302, 1303, 1304, 1305, 1306,
    1401, 1402, 1403, 1404, 1405, 1406);
INSERT INTO `legacy_node` (`id`, `tree`, `branch`, `tier`, `max_rank`, `cost`, `requires_node`, `effect_type`, `effect_key`, `effect_value`, `name`, `description`, `icon`) VALUES
(1,   0, 255, 0, 1, 1, 0, 1, 'xp_all_pct',        2, 'Legacy',            '+2% experience from every source on all characters.', 'Spell_Holy_SurgeOfLight'),
(101, 0, 0,   1, 3, 1, 1, 1, 'xp_kill_pct',       5, 'Veteran''s Insight', '+5% experience from kills per rank.', 'Ability_Warrior_BattleShout'),
(102, 0, 0,   1, 2, 1, 1, 1, 'xp_elite_pct',     10, 'Elite Hunter',      '+10% experience from elite kills per rank.', 'Ability_Hunter_SniperShot'),
(103, 0, 0,   2, 2, 1, 1, 1, 'xp_dungeon_pct',   10, 'Dungeon Delver',    '+10% experience from kills in dungeons and raids per rank.', 'INV_Misc_Key_03'),
(201, 0, 1,   1, 3, 1, 1, 1, 'mount_speed_pct',   5, 'Swift Hooves',      '+5% ground mount speed per rank.', 'Ability_Mount_RidingHorse'),
(202, 0, 1,   1, 2, 1, 1, 1, 'xp_explore_pct',   25, 'Wayfinder',         '+25% experience from discovering areas per rank.', 'INV_Misc_Map_01'),
(203, 0, 1,   2, 2, 1, 1, 1, 'xp_quest_pct',      5, 'Long Road',         '+5% experience from quests per rank.', 'INV_Misc_Note_01'),
(301, 0, 2,   1, 3, 1, 1, 1, 'craft_skill_chance',10, 'Practiced Hands',  '+10% chance per rank of an extra crafting skill point.', 'Trade_BlackSmithing'),
(302, 0, 2,   1, 3, 1, 1, 1, 'gather_skill_chance',10, 'Keen Eye',        '+10% chance per rank of an extra gathering skill point.', 'Trade_Herbalism'),
(303, 0, 2,   2, 1, 1, 1, 1, 'skill_chance_all', 15, 'Artisan''s Focus',  '+15% chance of an extra crafting or gathering skill point.', 'Trade_Engineering'),
(401, 0, 3,   1, 2, 1, 1, 1, 'repair_discount_pct',10, 'Mend and Make Do','-10% repair cost per rank.', 'INV_Hammer_20'),
(501, 0, 4,   1, 3, 1, 1, 1, 'vendor_discount_pct', 2, 'Silver Tongue',   '-2% vendor, repair, flight and training prices per rank.', 'INV_Misc_Coin_02'),
(502, 0, 4,   1, 3, 1, 1, 1, 'rep_gain_pct',      5, 'Good Name',         '+5% reputation gained per rank.', 'Achievement_Reputation_01'),
(503, 0, 4,   2, 2, 1, 1, 1, 'gold_loot_pct',     5, 'Deep Pockets',      '+5% gold looted per rank.', 'INV_Misc_Bag_10');

-- Phase 4: a fourth tier-II talent per filled branch (so tier III's 10 points are reachable), then tier III and the
-- capstone behind Branch Affinity. legacy_xp_pct raises Legacy XP earned from play (not milestones or GM grants).
INSERT INTO `legacy_node` (`id`, `tree`, `branch`, `tier`, `max_rank`, `cost`, `requires_node`, `requires_affinity`, `effect_type`, `effect_key`, `effect_value`, `name`, `description`, `icon`) VALUES
(104, 0, 0, 2, 3, 1, 1,   0, 1, 'gold_loot_pct',       3, 'Spoils of War',      '+3% gold looted per rank.', 'INV_Misc_Bag_11'),
(105, 0, 0, 3, 5, 1, 1,   1, 1, 'xp_kill_pct',         3, 'Warborn',            '+3% experience from kills per rank.', 'Ability_Warrior_Rampage'),
(106, 0, 0, 4, 1, 1, 105, 2, 1, 'legacy_xp_pct',       5, 'Legend of the Field','+5% Legacy XP from everything you do.', 'Spell_Holy_BlessingOfStrength'),
(204, 0, 1, 2, 3, 1, 1,   0, 1, 'xp_explore_pct',     10, 'Seasoned Traveller', '+10% experience from discovering areas per rank.', 'INV_Misc_Map02'),
(205, 0, 1, 3, 5, 1, 1,   1, 1, 'mount_speed_pct',     2, 'Horizon Chaser',     '+2% ground mount speed per rank.', 'Ability_Mount_WhiteTiger'),
(206, 0, 1, 4, 1, 1, 205, 2, 1, 'legacy_xp_pct',       5, 'Wanderer''s Legacy', '+5% Legacy XP from everything you do.', 'INV_Misc_Spyglass_02'),
(304, 0, 2, 2, 3, 1, 1,   0, 1, 'craft_skill_chance',  5, 'Steady Work',        '+5% chance per rank of an extra crafting skill point.', 'Trade_Tailoring'),
(305, 0, 2, 3, 5, 1, 1,   1, 1, 'skill_chance_all',    5, 'Master''s Touch',    '+5% chance per rank of an extra crafting or gathering skill point.', 'Trade_Alchemy'),
(306, 0, 2, 4, 1, 1, 305, 2, 1, 'legacy_xp_pct',       5, 'Artisan''s Legacy',  '+5% Legacy XP from everything you do.', 'INV_Misc_Gem_02'),
(504, 0, 4, 2, 2, 1, 1,   0, 1, 'repair_discount_pct', 5, 'Haggler',            '-5% repair cost per rank.', 'INV_Misc_Coin_03'),
(505, 0, 4, 3, 5, 1, 1,   1, 1, 'vendor_discount_pct', 1, 'Merchant Prince',    '-1% vendor, repair, flight and training prices per rank.', 'INV_Misc_Coin_17'),
(506, 0, 4, 4, 1, 1, 505, 2, 1, 'gold_loot_pct',       5, 'Trader''s Legacy',   '+5% gold looted.', 'INV_Misc_Coin_16');

-- Phase 5: Survival's rest and the three branches fed by other modules (housing, Battlemon, crime). Each has two
-- talents in tiers I and II (10 ranks, enough to reach tier III), tier III behind Branch Affinity and a capstone.
-- env_damage_pct: falls, lava, slime, drowning and fatigue. survival_skill_chance: cooking and first aid.
-- room_discount_pct covers rooms and house upgrades; upkeep_discount_pct a world home's weekly upkeep.
-- rep_loss_pct: reputation lost (a friendly NPC murdered). Every discount and reduction is capped at 90%.
INSERT INTO `legacy_node` (`id`, `tree`, `branch`, `tier`, `max_rank`, `cost`, `requires_node`, `requires_affinity`, `effect_type`, `effect_key`, `effect_value`, `name`, `description`, `icon`) VALUES
(402, 0, 3, 1, 3, 1, 1,   0, 1, 'env_damage_pct',        10, 'Sure Footing',          '-10% damage from falls, lava, slime, drowning and fatigue per rank.', 'Spell_Magic_FeatherFall'),
(403, 0, 3, 2, 3, 1, 1,   0, 1, 'survival_skill_chance', 10, 'Camp Craft',            '+10% chance per rank of an extra cooking or first aid skill point.', 'INV_Misc_Food_15'),
(404, 0, 3, 2, 2, 1, 1,   0, 1, 'env_damage_pct',         5, 'Weathered',             '-5% damage from falls, lava, slime, drowning and fatigue per rank.', 'Spell_Nature_StoneSkinTotem'),
(405, 0, 3, 3, 5, 1, 1,   1, 1, 'survival_skill_chance',  5, 'Old Hand',              '+5% chance per rank of an extra cooking or first aid skill point.', 'INV_Misc_Bandage_15'),
(406, 0, 3, 4, 1, 1, 405, 2, 1, 'legacy_xp_pct',          5, 'Survivor''s Legacy',    '+5% Legacy XP from everything you do.', 'Spell_Nature_Regenerate'),
(601, 0, 5, 1, 3, 1, 1,   0, 1, 'room_discount_pct',      5, 'Master Builder',        '-5% price of house rooms and upgrades per rank.', 'INV_Hammer_01'),
(602, 0, 5, 1, 3, 1, 1,   0, 1, 'decor_discount_pct',     5, 'Eye for Decor',         '-5% price of decor from the catalogue per rank.', 'INV_Misc_Gift_01'),
(603, 0, 5, 2, 2, 1, 1,   0, 1, 'plot_discount_pct',     10, 'Land Grant',            '-10% price of neighborhood plots per rank.', 'INV_Scroll_03'),
(604, 0, 5, 2, 3, 1, 1,   0, 1, 'upkeep_discount_pct',    5, 'Good Steward',          '-5% world home upkeep per rank.', 'INV_Misc_Coin_01'),
(605, 0, 5, 3, 5, 1, 1,   1, 1, 'upkeep_discount_pct',    3, 'Pillar of the Community','-3% world home upkeep per rank.', 'Spell_Holy_DevotionAura'),
(606, 0, 5, 4, 1, 1, 605, 2, 1, 'legacy_xp_pct',          5, 'Homesteader''s Legacy', '+5% Legacy XP from everything you do.', 'INV_Misc_Rune_01'),
(701, 0, 6, 1, 3, 1, 1,   0, 1, 'battlemon_xp_pct',      10, 'Trainer''s Bond',       '+10% experience for your Battlemon per rank.', 'Ability_Hunter_BeastTraining'),
(702, 0, 6, 1, 3, 1, 1,   0, 1, 'battlemon_catch_pct',    5, 'Steady Throw',          '+5% chance to catch a Battlemon per rank.', 'Ability_Hunter_BeastCall'),
(703, 0, 6, 2, 2, 1, 1,   0, 1, 'battlemon_xp_pct',       5, 'Seasoned Handler',      '+5% experience for your Battlemon per rank.', 'Ability_Hunter_Pet_Wolf'),
(704, 0, 6, 2, 2, 1, 1,   0, 1, 'battlemon_catch_pct',    5, 'Lucky Throw',           '+5% chance to catch a Battlemon per rank.', 'INV_Misc_Dice_01'),
(705, 0, 6, 3, 5, 1, 1,   1, 1, 'mount_speed_pct',        2, 'Bonded Steed',          '+2% ground mount speed per rank.', 'Ability_Mount_Charger'),
(706, 0, 6, 4, 1, 1, 705, 2, 1, 'legacy_xp_pct',          5, 'Companion''s Legacy',   '+5% Legacy XP from everything you do.', 'INV_Box_PetCarrier_01'),
(801, 0, 7, 1, 3, 1, 1,   0, 1, 'pickpocket_gold_pct',   15, 'Light Fingers',         '+15% gold from picking pockets per rank.', 'INV_ThrowingKnife_04'),
(802, 0, 7, 1, 3, 1, 1,   0, 1, 'rep_loss_pct',          10, 'Low Profile',           '-10% reputation lost per rank.', 'Ability_Stealth'),
(803, 0, 7, 2, 3, 1, 1,   0, 1, 'pickpocket_gold_pct',   10, 'Cutpurse',              '+10% gold from picking pockets per rank.', 'INV_Misc_Coin_04'),
(804, 0, 7, 2, 2, 1, 1,   0, 1, 'rep_loss_pct',          10, 'Forgettable Face',      '-10% reputation lost per rank.', 'Ability_Rogue_Disguise'),
(805, 0, 7, 3, 5, 1, 1,   1, 1, 'pickpocket_gold_pct',    5, 'Master Thief',          '+5% gold from picking pockets per rank.', 'Ability_Sap'),
(806, 0, 7, 4, 1, 1, 805, 2, 1, 'legacy_xp_pct',          5, 'Infamous Legacy',       '+5% Legacy XP from everything you do.', 'INV_Misc_Bone_HumanSkull_01');

-- Phase 6: combat. pve_combat talents (main tree) work only in the PvE context and only against creatures; the PvP
-- tree (tree 1) only in Wilderness or while PvP-flagged in the open world, and only against players and their pets.
-- Neither works in battlegrounds, arenas or duels (LegacyMgr::Context). PvP branches: 0 Vanguard, 1 Bulwark,
-- 2 Skirmish, 3 Bloodprice; PvP tier III and capstones need PvP Affinity.
INSERT INTO `legacy_node` (`id`, `tree`, `branch`, `tier`, `max_rank`, `cost`, `requires_node`, `requires_affinity`, `effect_type`, `effect_key`, `effect_value`, `pve_combat`, `name`, `description`, `icon`) VALUES
(107,  0, 0, 3, 5, 1, 1,    1, 1, 'pve_damage_pct',        1,   1, 'Battle-Hardened',   '+1% damage to creatures per rank. Off in PvP, Wilderness, battlegrounds and arenas.', 'Ability_Warrior_DecisiveStrike'),
(407,  0, 3, 3, 5, 1, 1,    1, 1, 'pve_damage_taken_pct',  1,   1, 'Thick Hide',        '-1% damage taken from creatures per rank. Off in PvP, Wilderness, battlegrounds and arenas.', 'INV_Misc_LeatherScrap_08'),
(707,  0, 6, 3, 5, 1, 1,    1, 1, 'pve_healing_pct',       1,   1, 'Kindred Spirit',    '+1% healing done per rank. Off in PvP, Wilderness, battlegrounds and arenas.', 'Spell_Nature_HealingTouch'),
(1101, 1, 0, 1, 5, 1, 1,    0, 1, 'pvp_damage_pct',        0.5, 0, 'Bloodlust',         '+0.5% damage to players per rank.', 'Ability_Warrior_Charge'),
(1103, 1, 0, 2, 5, 1, 1,    0, 1, 'pvp_damage_pct',        0.5, 0, 'Relentless',        '+0.5% damage to players per rank.', 'Ability_Warrior_Rampage'),
(1105, 1, 0, 3, 5, 1, 1,    1, 1, 'pvp_damage_pct',        0.5, 0, 'Warlord''s Edge',   '+0.5% damage to players per rank.', 'Ability_Warrior_BloodFrenzy'),
(1106, 1, 0, 4, 1, 1, 1105, 2, 1, 'pvp_damage_pct',        2.5, 0, 'Conqueror',         '+2.5% damage to players.', 'INV_Sword_48'),
(1201, 1, 1, 1, 5, 1, 1,    0, 1, 'pvp_damage_taken_pct',  0.5, 0, 'Steel Nerves',      '-0.5% damage taken from players per rank.', 'INV_Shield_06'),
(1202, 1, 1, 2, 3, 1, 1,    0, 1, 'pvp_healing_pct',       2,   0, 'Second Wind',       '+2% healing done per rank.', 'Spell_Holy_Renew'),
(1203, 1, 1, 2, 2, 1, 1,    0, 1, 'pvp_damage_taken_pct',  0.5, 0, 'Iron Will',         '-0.5% damage taken from players per rank.', 'Spell_Holy_DevotionAura'),
(1205, 1, 1, 3, 5, 1, 1,    1, 1, 'pvp_damage_taken_pct',  0.5, 0, 'Bulwark',           '-0.5% damage taken from players per rank.', 'Ability_Defend'),
(1206, 1, 1, 4, 1, 1, 1205, 2, 1, 'pvp_damage_taken_pct',  2.5, 0, 'Unbreakable',       '-2.5% damage taken from players.', 'Spell_Holy_AshesToAshes'),
(1301, 1, 2, 1, 3, 1, 1,    0, 1, 'pvp_speed_pct',         0.5, 0, 'Fleet Foot',        '+0.5% run speed per rank.', 'Ability_Rogue_Sprint'),
(1302, 1, 2, 1, 3, 1, 1,    0, 1, 'pvp_mount_speed_pct',   2,   0, 'Outrider',          '+2% mounted speed per rank.', 'Ability_Mount_BlackDireWolf'),
(1303, 1, 2, 2, 2, 1, 1,    0, 1, 'pvp_speed_pct',         0.5, 0, 'Slippery',          '+0.5% run speed per rank.', 'Ability_Rogue_QuickRecovery'),
(1304, 1, 2, 2, 2, 1, 1,    0, 1, 'pvp_mount_speed_pct',   2,   0, 'Hard Rider',        '+2% mounted speed per rank.', 'Ability_Mount_NightmareHorse'),
(1305, 1, 2, 3, 5, 1, 1,    1, 1, 'pvp_speed_pct',         0.5, 0, 'Evasive Footwork',  '+0.5% run speed per rank.', 'Ability_Rogue_Feint'),
(1306, 1, 2, 4, 1, 1, 1305, 2, 1, 'pvp_speed_pct',         2,   0, 'Ghost of the Field','+2% run speed.', 'Ability_Rogue_FleetFooted'),
(1401, 1, 3, 1, 3, 1, 1,    0, 1, 'pvp_affinity_pct',      5,   0, 'Notoriety',         '+5% PvP Affinity from honorable kills per rank.', 'Achievement_PVP_A_01'),
(1402, 1, 3, 1, 3, 1, 1,    0, 1, 'pvp_kill_heal_pct',     3,   0, 'Blood Price',       'Honorable kills restore 3% of your health per rank.', 'Spell_Shadow_LifeDrain02'),
(1403, 1, 3, 2, 2, 1, 1,    0, 1, 'pvp_affinity_pct',      5,   0, 'Infamous Name',     '+5% PvP Affinity from honorable kills per rank.', 'INV_Misc_Bone_HumanSkull_01'),
(1404, 1, 3, 2, 2, 1, 1,    0, 1, 'pvp_kill_heal_pct',     3,   0, 'Red Tithe',         'Honorable kills restore 3% of your health per rank.', 'Spell_Shadow_LifeDrain'),
(1405, 1, 3, 3, 5, 1, 1,    1, 1, 'pvp_affinity_pct',      3,   0, 'Dread Reputation',  '+3% PvP Affinity from honorable kills per rank.', 'Spell_Shadow_DeathScream'),
(1406, 1, 3, 4, 1, 1, 1405, 2, 1, 'pvp_kill_heal_pct',    10,   0, 'Red Harvest',       'Honorable kills restore 10% of your health.', 'Ability_Warrior_BloodNova');
