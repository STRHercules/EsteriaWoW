-- DexNav search levels (acore_characters): how many times each character has searched for each species
-- (src/BattlemonDexNav.cpp). A row also marks the species as seen. Safe to run repeatedly.

CREATE TABLE IF NOT EXISTS `battlemon_dexnav` (
  `guid` int unsigned NOT NULL COMMENT 'characters.guid',
  `species_id` int unsigned NOT NULL COMMENT 'battlemon_species.id',
  `searches` int unsigned NOT NULL DEFAULT 0,
  PRIMARY KEY (`guid`, `species_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;
