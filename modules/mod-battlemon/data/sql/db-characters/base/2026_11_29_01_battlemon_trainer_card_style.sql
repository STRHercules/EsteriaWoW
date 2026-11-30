-- Trainer Card customisation (acore_characters, src/BattlemonCard.cpp): the coloured band's style, which way the
-- character model faces, and a partner Pokemon shown large beside the trainer. Safe to run repeatedly.

DROP PROCEDURE IF EXISTS `battlemon_card_style`;
DELIMITER $$
CREATE PROCEDURE `battlemon_card_style`()
BEGIN
  IF NOT EXISTS (
    SELECT 1 FROM `INFORMATION_SCHEMA`.`COLUMNS`
    WHERE `TABLE_SCHEMA` = DATABASE() AND `TABLE_NAME` = 'battlemon_trainer_card' AND `COLUMN_NAME` = 'style'
  ) THEN
    ALTER TABLE `battlemon_trainer_card`
      ADD COLUMN `style` tinyint unsigned NOT NULL DEFAULT 0 COMMENT 'band style (UI/TrainerCardFrame.lua STYLES)',
      ADD COLUMN `facing` tinyint unsigned NOT NULL DEFAULT 0 COMMENT 'character model turned in eighths',
      ADD COLUMN `partner` int unsigned NOT NULL DEFAULT 0 COMMENT 'battlemon_owned.id shown beside the trainer';
  END IF;
END$$
DELIMITER ;

CALL `battlemon_card_style`();
DROP PROCEDURE IF EXISTS `battlemon_card_style`;
