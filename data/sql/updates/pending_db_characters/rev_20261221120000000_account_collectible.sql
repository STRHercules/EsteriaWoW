-- Cosmetics shared by every character of an account (mod-account-mounts)
CREATE TABLE IF NOT EXISTS `account_collectible` (
  `account` INT UNSIGNED NOT NULL,
  `type` TINYINT UNSIGNED NOT NULL COMMENT '0 spell, 1 item',
  `id` INT UNSIGNED NOT NULL,
  PRIMARY KEY (`account`, `type`, `id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='Mounts, pets, wings, spell emotes, hearthstones and the Skateboard';

-- Hearthstones and Skateboards already owned; spells are picked up at the next login
INSERT IGNORE INTO `account_collectible` (`account`, `type`, `id`)
SELECT DISTINCT c.`account`, 1, i.`itemEntry` FROM `item_instance` i
JOIN `characters` c ON c.`guid` = i.`owner_guid`
WHERE c.`account` > 0 AND i.`itemEntry` IN (1002337, 1002338, 1002339, 1002340, 914800);
