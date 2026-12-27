-- What an item with an identity did, over all its owners
CREATE TABLE IF NOT EXISTS `item_history` (
  `identity_id` INT UNSIGNED NOT NULL,
  `kills` INT UNSIGNED NOT NULL DEFAULT '0',
  `bosses` INT UNSIGNED NOT NULL DEFAULT '0',
  `blood_duels` INT UNSIGNED NOT NULL DEFAULT '0' COMMENT 'Ranked ones its wearer won',
  PRIMARY KEY (`identity_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='Deeds of individual items';

-- Who wore it, and how familiar each of them is with it
CREATE TABLE IF NOT EXISTS `item_owner` (
  `identity_id` INT UNSIGNED NOT NULL,
  `owner_guid` INT UNSIGNED NOT NULL,
  `owner_name` VARCHAR(30) NOT NULL COMMENT 'As it was when they first wore it',
  `first_owned` INT UNSIGNED NOT NULL,
  `familiarity` INT UNSIGNED NOT NULL DEFAULT '0',
  `hidden` TINYINT UNSIGNED NOT NULL DEFAULT '0' COMMENT '1 keeps the name out of tooltips',
  PRIMARY KEY (`identity_id`, `owner_guid`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='Owners of individual items and their familiarity';
