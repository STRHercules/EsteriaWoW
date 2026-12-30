-- Individual values and training of tamed pets. A pet without a row has values that follow from its id (PetRules::RollValues).
CREATE TABLE IF NOT EXISTS `pet_genes` (
  `pet_id` INT UNSIGNED NOT NULL COMMENT 'character_pet.id',
  `health` TINYINT UNSIGNED NOT NULL COMMENT 'individual values, 0 to 31',
  `attack` TINYINT UNSIGNED NOT NULL,
  `armor` TINYINT UNSIGNED NOT NULL,
  `resistance` TINYINT UNSIGNED NOT NULL,
  `speed` TINYINT UNSIGNED NOT NULL,
  `recovery` TINYINT UNSIGNED NOT NULL,
  `trained_health` TINYINT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'trained ranks, 0 to 10',
  `trained_attack` TINYINT UNSIGNED NOT NULL DEFAULT 0,
  `trained_armor` TINYINT UNSIGNED NOT NULL DEFAULT 0,
  `trained_resistance` TINYINT UNSIGNED NOT NULL DEFAULT 0,
  `trained_speed` TINYINT UNSIGNED NOT NULL DEFAULT 0,
  `trained_recovery` TINYINT UNSIGNED NOT NULL DEFAULT 0,
  `effort` INT UNSIGNED NOT NULL DEFAULT 0,
  PRIMARY KEY (`pet_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

-- The Pet Codex, one per account.
CREATE TABLE IF NOT EXISTS `account_pet_codex` (
  `account` INT UNSIGNED NOT NULL,
  `species` INT UNSIGNED NOT NULL COMMENT 'pet_species.species in the world database',
  `character` INT UNSIGNED NOT NULL COMMENT 'who recorded it',
  `recorded_at` INT UNSIGNED NOT NULL,
  PRIMARY KEY (`account`, `species`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
