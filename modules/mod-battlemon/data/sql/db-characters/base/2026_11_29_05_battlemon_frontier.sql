-- Battle Frontier (acore_characters, src/BattlemonFrontier.cpp): Battle Tower streaks and the ranked ladder, one season
-- per calendar month (season = YYYYMM). Safe to run repeatedly.

CREATE TABLE IF NOT EXISTS `battlemon_tower` (
  `guid` int unsigned NOT NULL COMMENT 'characters.guid',
  `streak` int unsigned NOT NULL DEFAULT '0' COMMENT 'wins in a row now',
  `best` int unsigned NOT NULL DEFAULT '0' COMMENT 'longest streak',
  `battles` int unsigned NOT NULL DEFAULT '0',
  PRIMARY KEY (`guid`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

CREATE TABLE IF NOT EXISTS `battlemon_ranked` (
  `guid` int unsigned NOT NULL COMMENT 'characters.guid',
  `season` int unsigned NOT NULL COMMENT 'YYYYMM',
  `rating` int NOT NULL DEFAULT '1000' COMMENT 'Elo',
  `wins` int unsigned NOT NULL DEFAULT '0',
  `losses` int unsigned NOT NULL DEFAULT '0',
  PRIMARY KEY (`guid`, `season`),
  KEY `season_rating` (`season`, `rating`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;
