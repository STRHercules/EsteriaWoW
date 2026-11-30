-- Eggs hatch by steps walked (acore_characters): steps_left counts down as the trainer moves (BattlemonMgr::WalkEggs)
-- and the egg hatches at 0. Eggs from before this keep their remaining wait, one step per second of it.
-- Safe to run as many times as you like.

DROP PROCEDURE IF EXISTS `battlemon_add_egg_steps`;
DELIMITER $$
CREATE PROCEDURE `battlemon_add_egg_steps`()
BEGIN
  IF NOT EXISTS (
    SELECT 1 FROM `INFORMATION_SCHEMA`.`COLUMNS`
    WHERE `TABLE_SCHEMA` = DATABASE() AND `TABLE_NAME` = 'battlemon_egg' AND `COLUMN_NAME` = 'steps_left'
  ) THEN
    ALTER TABLE `battlemon_egg`
      ADD COLUMN `steps_left` int unsigned NOT NULL DEFAULT '0' COMMENT 'steps until it hatches';
    UPDATE `battlemon_egg` SET `steps_left` = GREATEST(0, CAST(`hatch_at` AS SIGNED) - UNIX_TIMESTAMP());
  END IF;
END$$
DELIMITER ;

CALL `battlemon_add_egg_steps`();
DROP PROCEDURE IF EXISTS `battlemon_add_egg_steps`;
