-- Individual size (acore_characters): Scarlet/Violet-style height and weight scalars, 0-255 around 128
-- (BattlemonStats::RollSize). Height = species height x 0.8-1.2, which also sizes the model in the world; weight
-- follows the height and drives Low Kick, Heavy Slam and the other weight moves. Pokemon caught before this get a
-- roll of their own when the columns are added. Safe to run as many times as you like.

DROP PROCEDURE IF EXISTS `battlemon_add_owned_size`;
DELIMITER $$
CREATE PROCEDURE `battlemon_add_owned_size`()
BEGIN
  IF NOT EXISTS (
    SELECT 1 FROM `INFORMATION_SCHEMA`.`COLUMNS`
    WHERE `TABLE_SCHEMA` = DATABASE() AND `TABLE_NAME` = 'battlemon_owned' AND `COLUMN_NAME` = 'height_scalar'
  ) THEN
    ALTER TABLE `battlemon_owned`
      ADD COLUMN `height_scalar` tinyint unsigned NOT NULL DEFAULT '128' COMMENT '0-255, 128 = species average',
      ADD COLUMN `weight_scalar` tinyint unsigned NOT NULL DEFAULT '128' COMMENT '0-255, 128 = average for its height';
    UPDATE `battlemon_owned` SET
      `height_scalar` = FLOOR(RAND() * 129) + FLOOR(RAND() * 128),
      `weight_scalar` = FLOOR(RAND() * 129) + FLOOR(RAND() * 128);
  END IF;
END$$
DELIMITER ;

CALL `battlemon_add_owned_size`();
DROP PROCEDURE IF EXISTS `battlemon_add_owned_size`;
