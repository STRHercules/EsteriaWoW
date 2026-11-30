-- The Battlemon League: how often each trainer has been crowned Champion, and the Hall of Fame (the team that won,
-- each time). A run in progress (which Elite is next, the damage carried) lives only in the server's memory.

CREATE TABLE IF NOT EXISTS `battlemon_league` (
  `guid` int unsigned NOT NULL COMMENT 'characters.guid',
  `champion_wins` int unsigned NOT NULL DEFAULT '0',
  `first_at` int unsigned NOT NULL COMMENT 'unix time of the first Champion win',
  PRIMARY KEY (`guid`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

CREATE TABLE IF NOT EXISTS `battlemon_hall_of_fame` (
  `id` int unsigned NOT NULL AUTO_INCREMENT,
  `guid` int unsigned NOT NULL COMMENT 'characters.guid',
  `at` int unsigned NOT NULL,
  `team` varchar(255) NOT NULL COMMENT 'formId@level,... of the winning team',
  PRIMARY KEY (`id`),
  KEY `guid` (`guid`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;
