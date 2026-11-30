-- Follower titles: "Pikachu" over "<Zach's Follower>". The line under a creature's name comes from its template and
-- every client caches it by entry, so each followed Pokemon (per form) gets its own template from this pool of 4096
-- (entries 1100000-1104095). The server names a slot when it is first claimed and records it below; slots are never
-- reused. INSERT IGNORE keeps claimed slots if this file runs again.

CREATE TABLE IF NOT EXISTS `battlemon_follower_title` (
  `entry` int unsigned NOT NULL COMMENT 'creature_template entry in the pool',
  `owned_id` int unsigned NOT NULL COMMENT 'characters.battlemon_owned.id',
  `form_id` int unsigned NOT NULL,
  `owner_guid` int unsigned NOT NULL,
  `name` varchar(100) NOT NULL,
  `title` varchar(100) NOT NULL,
  PRIMARY KEY (`entry`),
  UNIQUE KEY `owned_form` (`owned_id`, `form_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

SET SESSION cte_max_recursion_depth = 5000;

-- The pool: passive, friendly, unclickable humanoid templates (not critters, so the overworld never re-morphs one).
INSERT IGNORE INTO `creature_template` (`entry`, `name`, `subname`, `minlevel`, `maxlevel`, `faction`, `npcflag`,
  `speed_walk`, `speed_run`, `unit_class`, `unit_flags`, `type`, `flags_extra`)
WITH RECURSIVE `n` (`i`) AS (SELECT 0 UNION ALL SELECT `i` + 1 FROM `n` WHERE `i` < 4095)
SELECT 1100000 + `i`, 'Battlemon Follower', '', 1, 1, 35, 0, 1, 1.14286, 1, 258, 7, 16785474 FROM `n`;

INSERT IGNORE INTO `creature_template_model` (`CreatureID`, `Idx`, `CreatureDisplayID`, `DisplayScale`, `Probability`)
WITH RECURSIVE `n` (`i`) AS (SELECT 0 UNION ALL SELECT `i` + 1 FROM `n` WHERE `i` < 4095)
SELECT 1100000 + `i`, 0, 50025, 1, 1 FROM `n`;
