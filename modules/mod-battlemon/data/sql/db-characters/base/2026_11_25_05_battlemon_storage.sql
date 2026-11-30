-- Storage (acore_characters): a nickname and a box (1-8, 0 = none) for every owned Pokemon, and the names a player
-- gave their boxes. Safe to run repeatedly.

DROP PROCEDURE IF EXISTS `battlemon_add_storage`;
DELIMITER $$
CREATE PROCEDURE `battlemon_add_storage`()
BEGIN
  IF NOT EXISTS (
    SELECT 1 FROM `INFORMATION_SCHEMA`.`COLUMNS`
    WHERE `TABLE_SCHEMA` = DATABASE() AND `TABLE_NAME` = 'battlemon_owned' AND `COLUMN_NAME` = 'nickname'
  ) THEN
    ALTER TABLE `battlemon_owned`
      ADD COLUMN `nickname` varchar(24) NOT NULL DEFAULT '',
      ADD COLUMN `box` tinyint unsigned NOT NULL DEFAULT '0';
  END IF;

  -- The 2D->3D rollback copies removed rows back with SELECT *, so the backup table keeps the same columns.
  IF EXISTS (
    SELECT 1 FROM `INFORMATION_SCHEMA`.`TABLES`
    WHERE `TABLE_SCHEMA` = DATABASE() AND `TABLE_NAME` = 'battlemon_3d_removed_owned'
  ) AND NOT EXISTS (
    SELECT 1 FROM `INFORMATION_SCHEMA`.`COLUMNS`
    WHERE `TABLE_SCHEMA` = DATABASE() AND `TABLE_NAME` = 'battlemon_3d_removed_owned' AND `COLUMN_NAME` = 'nickname'
  ) THEN
    ALTER TABLE `battlemon_3d_removed_owned`
      ADD COLUMN `nickname` varchar(24) NOT NULL DEFAULT '',
      ADD COLUMN `box` tinyint unsigned NOT NULL DEFAULT '0';
  END IF;
END$$
DELIMITER ;
CALL `battlemon_add_storage`();
DROP PROCEDURE IF EXISTS `battlemon_add_storage`;

CREATE TABLE IF NOT EXISTS `battlemon_box` (
  `guid` int unsigned NOT NULL,
  `box` tinyint unsigned NOT NULL,
  `name` varchar(24) NOT NULL DEFAULT '',
  PRIMARY KEY (`guid`, `box`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='Battlemon storage box names';
