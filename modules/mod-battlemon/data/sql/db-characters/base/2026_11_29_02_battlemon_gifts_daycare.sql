-- Gifts, in-game trades, milestones and Day Care EXP (acore_characters, src/BattlemonGifts.cpp,
-- src/BattlemonBreeding.cpp). Safe to run repeatedly.

CREATE TABLE IF NOT EXISTS `battlemon_milestone` (
  `guid` int unsigned NOT NULL COMMENT 'characters.guid',
  `milestone` int unsigned NOT NULL COMMENT 'distinct species caught it pays out at',
  `at` int unsigned NOT NULL,
  PRIMARY KEY (`guid`, `milestone`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

CREATE TABLE IF NOT EXISTS `battlemon_npc_gift` (
  `guid` int unsigned NOT NULL COMMENT 'characters.guid',
  `spawn_id` int unsigned NOT NULL COMMENT 'creature spawn guid of the gift trainer',
  `at` int unsigned NOT NULL,
  PRIMARY KEY (`guid`, `spawn_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

CREATE TABLE IF NOT EXISTS `battlemon_npc_trade` (
  `guid` int unsigned NOT NULL COMMENT 'characters.guid',
  `spawn_id` int unsigned NOT NULL COMMENT 'creature spawn guid of the trader',
  `day` int unsigned NOT NULL COMMENT 'days since 1970 (one trade per trader per day)',
  PRIMARY KEY (`guid`, `spawn_id`, `day`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

DROP PROCEDURE IF EXISTS `battlemon_daycare_steps`;
DELIMITER $$
CREATE PROCEDURE `battlemon_daycare_steps`()
BEGIN
  IF NOT EXISTS (
    SELECT 1 FROM `INFORMATION_SCHEMA`.`COLUMNS`
    WHERE `TABLE_SCHEMA` = DATABASE() AND `TABLE_NAME` = 'battlemon_daycare' AND `COLUMN_NAME` = 'steps'
  ) THEN
    ALTER TABLE `battlemon_daycare`
      ADD COLUMN `steps` int unsigned NOT NULL DEFAULT '0' COMMENT 'steps walked since it was left (EXP on take)';
  END IF;
END$$
DELIMITER ;

CALL `battlemon_daycare_steps`();
DROP PROCEDURE IF EXISTS `battlemon_daycare_steps`;
