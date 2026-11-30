-- PP Ups (acore_characters): two bits per move slot (slot n in bits 2n..2n+1, 0-3 PP Ups). Each PP Up adds a fifth of
-- the move's base PP; PP Max sets all three at once. They follow the move when moves are rearranged.
-- Safe to run repeatedly.

DROP PROCEDURE IF EXISTS `battlemon_add_pp_ups`;
DELIMITER $$
CREATE PROCEDURE `battlemon_add_pp_ups`()
BEGIN
  IF NOT EXISTS (
    SELECT 1 FROM `INFORMATION_SCHEMA`.`COLUMNS`
    WHERE `TABLE_SCHEMA` = DATABASE() AND `TABLE_NAME` = 'battlemon_owned' AND `COLUMN_NAME` = 'pp_ups'
  ) THEN
    ALTER TABLE `battlemon_owned` ADD COLUMN `pp_ups` tinyint unsigned NOT NULL DEFAULT '0';
  END IF;

  -- The 2D->3D rollback copies removed rows back with SELECT *, so the backup table keeps the same columns.
  IF EXISTS (
    SELECT 1 FROM `INFORMATION_SCHEMA`.`TABLES`
    WHERE `TABLE_SCHEMA` = DATABASE() AND `TABLE_NAME` = 'battlemon_3d_removed_owned'
  ) AND NOT EXISTS (
    SELECT 1 FROM `INFORMATION_SCHEMA`.`COLUMNS`
    WHERE `TABLE_SCHEMA` = DATABASE() AND `TABLE_NAME` = 'battlemon_3d_removed_owned' AND `COLUMN_NAME` = 'pp_ups'
  ) THEN
    ALTER TABLE `battlemon_3d_removed_owned` ADD COLUMN `pp_ups` tinyint unsigned NOT NULL DEFAULT '0';
  END IF;
END$$
DELIMITER ;
CALL `battlemon_add_pp_ups`();
DROP PROCEDURE IF EXISTS `battlemon_add_pp_ups`;
