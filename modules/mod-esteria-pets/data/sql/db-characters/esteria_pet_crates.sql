-- Boxed pets. The pet stays in character_pet and account_pet, whose account follows whoever holds the crate; this row
-- keeps it out of the bank. One crate, one pet: neither can appear twice.
CREATE TABLE IF NOT EXISTS `pet_crate` (
  `pet_id` INT UNSIGNED NOT NULL COMMENT 'character_pet.id',
  `crate` INT UNSIGNED NOT NULL COMMENT 'item_identity.id of the crate item',
  PRIMARY KEY (`pet_id`),
  UNIQUE KEY `crate` (`crate`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

-- Accounts that have ever had a pet in the bank: their characters keep the Pet Bank ability for good.
CREATE TABLE IF NOT EXISTS `account_pet_bank` (
  `account` INT UNSIGNED NOT NULL,
  PRIMARY KEY (`account`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

-- What each tamed pet has done, whoever it belonged to at the time.
CREATE TABLE IF NOT EXISTS `pet_history` (
  `pet_id` INT UNSIGNED NOT NULL COMMENT 'character_pet.id',
  `first_owner` VARCHAR(12) NOT NULL COMMENT 'the character''s name when it was tamed, or when histories began',
  `tamed_at` INT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'unix time, 0 for a pet from before histories',
  `keeper` INT UNSIGNED NOT NULL COMMENT 'account that last had it',
  `owners` INT UNSIGNED NOT NULL DEFAULT 1 COMMENT 'times it went to another account, and the first',
  `kills` INT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'killing blows on creatures',
  `assists` INT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'creatures it hurt that someone else finished',
  `player_kills` INT UNSIGNED NOT NULL DEFAULT 0,
  `dungeon_bosses` INT UNSIGNED NOT NULL DEFAULT 0,
  `raid_bosses` INT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'and world bosses',
  `deaths` INT UNSIGNED NOT NULL DEFAULT 0,
  `damage_dealt` BIGINT UNSIGNED NOT NULL DEFAULT 0,
  `damage_taken` BIGINT UNSIGNED NOT NULL DEFAULT 0,
  `times_healed` INT UNSIGNED NOT NULL DEFAULT 0,
  `healing_taken` BIGINT UNSIGNED NOT NULL DEFAULT 0,
  `times_fed` INT UNSIGNED NOT NULL DEFAULT 0,
  `yards` INT UNSIGNED NOT NULL DEFAULT 0,
  `seconds` INT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'alive and out',
  PRIMARY KEY (`pet_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
