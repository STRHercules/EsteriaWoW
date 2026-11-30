-- Eggs as WoW items (acore_characters, src/BattlemonEggs.cpp). An egg in an item has item_guid set and guid 0, and
-- goes wherever the item goes; an egg with item_guid 0 waits in the Egg Box of guid. steps_total is how many steps it
-- started with (the Egg Box progress bar). Eggs from before this go to their trainer's Egg Box.
-- Safe to run as many times as you like.

DROP PROCEDURE IF EXISTS `battlemon_egg_items`;
DELIMITER $$
CREATE PROCEDURE `battlemon_egg_items`()
BEGIN
  IF NOT EXISTS (
    SELECT 1 FROM `INFORMATION_SCHEMA`.`COLUMNS`
    WHERE `TABLE_SCHEMA` = DATABASE() AND `TABLE_NAME` = 'battlemon_egg' AND `COLUMN_NAME` = 'item_guid'
  ) THEN
    ALTER TABLE `battlemon_egg`
      ADD COLUMN `item_guid` int unsigned NOT NULL DEFAULT '0' COMMENT 'item_instance.guid holding it; 0 in the Egg Box',
      ADD COLUMN `steps_total` int unsigned NOT NULL DEFAULT '0' COMMENT 'steps it started with',
      ADD KEY `item_guid` (`item_guid`);
    UPDATE `battlemon_egg` SET `steps_total` = `steps_left`;
  END IF;
END$$
DELIMITER ;

CALL `battlemon_egg_items`();
DROP PROCEDURE IF EXISTS `battlemon_egg_items`;
