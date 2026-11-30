-- Trainer Card (acore_characters, src/BattlemonCard.cpp): what each character chose to show on its card, and the
-- species it has seen in battle (the card's and the Dex's "seen" count; caught ones count as seen too).
-- Safe to run repeatedly.

CREATE TABLE IF NOT EXISTS `battlemon_trainer_card` (
  `guid` int unsigned NOT NULL COMMENT 'characters.guid',
  `theme` tinyint unsigned NOT NULL DEFAULT 0 COMMENT 'colour theme (UI/TrainerCardFrame.lua THEMES)',
  `title` varchar(32) NOT NULL DEFAULT '' COMMENT 'one of the titles it has earned (BattlemonMgr::CardTitles)',
  `motto` varchar(160) NOT NULL DEFAULT '' COMMENT 'free text, 60 characters at most',
  `showcase` varchar(80) NOT NULL DEFAULT '' COMMENT 'up to six battlemon_owned ids, comma separated',
  PRIMARY KEY (`guid`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

CREATE TABLE IF NOT EXISTS `battlemon_dex_seen` (
  `guid` int unsigned NOT NULL COMMENT 'characters.guid',
  `species_id` int unsigned NOT NULL COMMENT 'battlemon_species.id',
  PRIMARY KEY (`guid`, `species_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;
