-- Friendship, Hyper Training and Pokerus (acore_characters). Existing rows start at friendship 70, with no
-- hyper-trained stats and no Pokerus. Safe to run repeatedly: everything sits behind the friendship check.
-- hyper_mask has bit n set (Stat order HP, Atk, Def, SpA, SpD, Spe) when that stat counts as a perfect IV.
-- pokerus: 0 never had it, 1 infected until pokerus_until (unix time), 2 cured.

DROP PROCEDURE IF EXISTS `battlemon_add_friendship`;
DELIMITER $$
CREATE PROCEDURE `battlemon_add_friendship`()
BEGIN
  IF NOT EXISTS (
    SELECT 1 FROM `INFORMATION_SCHEMA`.`COLUMNS`
    WHERE `TABLE_SCHEMA` = DATABASE() AND `TABLE_NAME` = 'battlemon_owned' AND `COLUMN_NAME` = 'friendship'
  ) THEN
    ALTER TABLE `battlemon_owned`
      ADD COLUMN `friendship` tinyint unsigned NOT NULL DEFAULT '70',
      ADD COLUMN `hyper_mask` tinyint unsigned NOT NULL DEFAULT '0',
      ADD COLUMN `pokerus` tinyint unsigned NOT NULL DEFAULT '0',
      ADD COLUMN `pokerus_until` int unsigned NOT NULL DEFAULT '0';
  END IF;

  -- The 2D->3D rollback copies removed rows back with SELECT *, so the backup table keeps the same columns.
  IF EXISTS (
    SELECT 1 FROM `INFORMATION_SCHEMA`.`TABLES`
    WHERE `TABLE_SCHEMA` = DATABASE() AND `TABLE_NAME` = 'battlemon_3d_removed_owned'
  ) AND NOT EXISTS (
    SELECT 1 FROM `INFORMATION_SCHEMA`.`COLUMNS`
    WHERE `TABLE_SCHEMA` = DATABASE() AND `TABLE_NAME` = 'battlemon_3d_removed_owned' AND `COLUMN_NAME` = 'friendship'
  ) THEN
    ALTER TABLE `battlemon_3d_removed_owned`
      ADD COLUMN `friendship` tinyint unsigned NOT NULL DEFAULT '70',
      ADD COLUMN `hyper_mask` tinyint unsigned NOT NULL DEFAULT '0',
      ADD COLUMN `pokerus` tinyint unsigned NOT NULL DEFAULT '0',
      ADD COLUMN `pokerus_until` int unsigned NOT NULL DEFAULT '0';
  END IF;
END$$
DELIMITER ;
CALL `battlemon_add_friendship`();
DROP PROCEDURE IF EXISTS `battlemon_add_friendship`;
