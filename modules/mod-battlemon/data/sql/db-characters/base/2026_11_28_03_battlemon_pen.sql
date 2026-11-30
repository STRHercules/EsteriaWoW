-- The Breeding Pen (acore_characters), a piece of housing decor (src/BattlemonPen.cpp): the two Pokemon a character
-- left there (their battlemon_owned rows move to guid 0 while they stay, as at the Day Care) and the eggs waiting to
-- be collected. Safe to run repeatedly.

CREATE TABLE IF NOT EXISTS `battlemon_pen` (
  `guid` int unsigned NOT NULL COMMENT 'characters.guid',
  `slot` tinyint unsigned NOT NULL COMMENT '1 or 2',
  `owned_id` int unsigned NOT NULL COMMENT 'battlemon_owned.id',
  PRIMARY KEY (`guid`, `slot`),
  UNIQUE KEY `owned_id` (`owned_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

CREATE TABLE IF NOT EXISTS `battlemon_pen_state` (
  `guid` int unsigned NOT NULL COMMENT 'characters.guid',
  `checked_at` int unsigned NOT NULL DEFAULT 0 COMMENT 'unix time the egg clock last counted from',
  `eggs` tinyint unsigned NOT NULL DEFAULT 0 COMMENT 'eggs waiting at the pen',
  PRIMARY KEY (`guid`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;
