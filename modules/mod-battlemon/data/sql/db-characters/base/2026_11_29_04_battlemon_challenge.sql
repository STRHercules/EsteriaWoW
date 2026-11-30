-- Challenge modes (acore_characters, src/BattlemonChallenge.cpp): Nuzlocke, Hardcore Nuzlocke, Monotype; the zones a
-- Nuzlocke has used its encounter in; the Pokemon it lost (their battlemon_owned rows stay, guid 0).
-- Safe to run repeatedly.

CREATE TABLE IF NOT EXISTS `battlemon_challenge` (
  `guid` int unsigned NOT NULL COMMENT 'characters.guid',
  `mode` tinyint unsigned NOT NULL COMMENT '1 Nuzlocke, 2 Hardcore Nuzlocke, 3 Monotype',
  `mono_type` varchar(16) NOT NULL DEFAULT '' COMMENT 'Monotype: the type allowed',
  `failed` tinyint unsigned NOT NULL DEFAULT '0' COMMENT '1 once the run ended (blacked out)',
  `starter_id` int unsigned NOT NULL DEFAULT '0' COMMENT 'battlemon_owned.id of the starter',
  `started_at` int unsigned NOT NULL,
  PRIMARY KEY (`guid`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

CREATE TABLE IF NOT EXISTS `battlemon_challenge_zone` (
  `guid` int unsigned NOT NULL COMMENT 'characters.guid',
  `zone_id` int unsigned NOT NULL COMMENT 'AreaTable zone id',
  `species_id` int unsigned NOT NULL COMMENT 'the encounter it was used on',
  `at` int unsigned NOT NULL,
  PRIMARY KEY (`guid`, `zone_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

CREATE TABLE IF NOT EXISTS `battlemon_challenge_grave` (
  `guid` int unsigned NOT NULL COMMENT 'characters.guid',
  `owned_id` int unsigned NOT NULL COMMENT 'battlemon_owned.id of the fallen Pokemon',
  `at` int unsigned NOT NULL,
  PRIMARY KEY (`guid`, `owned_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;
