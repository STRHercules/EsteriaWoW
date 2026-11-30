-- Where each Pokemon came from (acore_characters): the ball it was caught in, its original trainer's name as it was
-- then, and how, when, where and at what level it was met (src/BattlemonBall.h, BattlemonBall::Met).
--
-- Existing rows keep met_how 0 (unknown) and a Poke Ball; their OT name is filled in from ot_guid where that
-- character still exists. The new worldserver writes these columns, so this must be in before it starts.
-- Safe to run as many times as you like: everything sits behind the `ball` check.

DROP PROCEDURE IF EXISTS `battlemon_add_origin`;
DELIMITER $$
CREATE PROCEDURE `battlemon_add_origin`()
BEGIN
  IF NOT EXISTS (
    SELECT 1 FROM `INFORMATION_SCHEMA`.`COLUMNS`
    WHERE `TABLE_SCHEMA` = DATABASE() AND `TABLE_NAME` = 'battlemon_owned' AND `COLUMN_NAME` = 'ball'
  ) THEN
    ALTER TABLE `battlemon_owned`
      ADD COLUMN `ball` varchar(32) NOT NULL DEFAULT 'POKEBALL' COMMENT 'battlemon_items.internal_name it was caught in',
      ADD COLUMN `ot_name` varchar(64) NOT NULL DEFAULT '' COMMENT 'original trainer name when met',
      ADD COLUMN `met_how` tinyint unsigned NOT NULL DEFAULT '0' COMMENT '0 unknown, 1 caught, 2 hatched, 3 gift, 4 GM',
      ADD COLUMN `met_level` tinyint unsigned NOT NULL DEFAULT '0',
      ADD COLUMN `met_at` int unsigned NOT NULL DEFAULT '0' COMMENT 'unix time',
      ADD COLUMN `met_zone` int unsigned NOT NULL DEFAULT '0' COMMENT 'AreaTable id';
  END IF;

  -- Character names on this server can be longer than the stock 12 (a first version of this file used 12).
  IF EXISTS (
    SELECT 1 FROM `INFORMATION_SCHEMA`.`COLUMNS`
    WHERE `TABLE_SCHEMA` = DATABASE() AND `TABLE_NAME` = 'battlemon_owned' AND `COLUMN_NAME` = 'ot_name'
      AND `CHARACTER_MAXIMUM_LENGTH` < 64
  ) THEN
    ALTER TABLE `battlemon_owned` MODIFY COLUMN `ot_name` varchar(64) NOT NULL DEFAULT ''
      COMMENT 'original trainer name when met';
  END IF;
  UPDATE `battlemon_owned` o JOIN `characters` c ON c.`guid` = o.`ot_guid`
    SET o.`ot_name` = LEFT(c.`name`, 64) WHERE o.`ot_name` = '';

  -- The 2D->3D migration's backup table must keep the same columns (see 2026_11_05_00_battlemon_individual.sql).
  IF EXISTS (
    SELECT 1 FROM `INFORMATION_SCHEMA`.`TABLES`
    WHERE `TABLE_SCHEMA` = DATABASE() AND `TABLE_NAME` = 'battlemon_3d_removed_owned'
  ) AND NOT EXISTS (
    SELECT 1 FROM `INFORMATION_SCHEMA`.`COLUMNS`
    WHERE `TABLE_SCHEMA` = DATABASE() AND `TABLE_NAME` = 'battlemon_3d_removed_owned' AND `COLUMN_NAME` = 'ball'
  ) THEN
    ALTER TABLE `battlemon_3d_removed_owned`
      ADD COLUMN `ball` varchar(32) NOT NULL DEFAULT 'POKEBALL',
      ADD COLUMN `ot_name` varchar(64) NOT NULL DEFAULT '',
      ADD COLUMN `met_how` tinyint unsigned NOT NULL DEFAULT '0',
      ADD COLUMN `met_level` tinyint unsigned NOT NULL DEFAULT '0',
      ADD COLUMN `met_at` int unsigned NOT NULL DEFAULT '0',
      ADD COLUMN `met_zone` int unsigned NOT NULL DEFAULT '0';
  END IF;
  IF EXISTS (
    SELECT 1 FROM `INFORMATION_SCHEMA`.`COLUMNS`
    WHERE `TABLE_SCHEMA` = DATABASE() AND `TABLE_NAME` = 'battlemon_3d_removed_owned' AND `COLUMN_NAME` = 'ot_name'
      AND `CHARACTER_MAXIMUM_LENGTH` < 64
  ) THEN
    ALTER TABLE `battlemon_3d_removed_owned` MODIFY COLUMN `ot_name` varchar(64) NOT NULL DEFAULT '';
  END IF;
END$$
DELIMITER ;

CALL `battlemon_add_origin`();
DROP PROCEDURE IF EXISTS `battlemon_add_origin`;
