-- Account pet bank. The pet itself stays in character_pet under its own id: in the bank its owner is 0 and its slot 101.
CREATE TABLE IF NOT EXISTS `account_pet` (
  `pet_id` INT UNSIGNED NOT NULL COMMENT 'character_pet.id',
  `account` INT UNSIGNED NOT NULL,
  `level` SMALLINT UNSIGNED NOT NULL COMMENT 'highest level reached; a lower-level holder caps the pet in character_pet only',
  `experience` INT UNSIGNED NOT NULL DEFAULT 0,
  PRIMARY KEY (`pet_id`),
  KEY `account` (`account`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
