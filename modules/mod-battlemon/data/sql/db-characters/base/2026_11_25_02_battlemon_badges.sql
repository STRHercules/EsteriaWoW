-- Gym badges a trainer has earned, and when each trainer NPC was last beaten (rematch cooldown and first-win rewards).
-- trainer_key is the creature's spawn guid for a roaming trainer (each one is beaten separately) and the template
-- entry for a gym leader.

CREATE TABLE IF NOT EXISTS `battlemon_badge` (
  `guid` int unsigned NOT NULL COMMENT 'characters.guid',
  `gym` tinyint unsigned NOT NULL COMMENT '1-8',
  `earned_at` int unsigned NOT NULL,
  PRIMARY KEY (`guid`, `gym`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

CREATE TABLE IF NOT EXISTS `battlemon_trainer_win` (
  `guid` int unsigned NOT NULL COMMENT 'characters.guid',
  `trainer_key` int unsigned NOT NULL,
  `wins` int unsigned NOT NULL DEFAULT '0',
  `last_win` int unsigned NOT NULL DEFAULT '0',
  PRIMARY KEY (`guid`, `trainer_key`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;
