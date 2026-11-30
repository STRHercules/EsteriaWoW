-- Per-character Battlemon settings the server acts on (acore_characters), set from the addon's Options page
-- (src/BattlemonMgr.cpp, OPTION). A missing row means the default. Safe to run repeatedly.
--   expshare  1 = Gen 6+ Exp. Share: the whole party earns EXP (0 = only fighters and a held Exp. Share)

CREATE TABLE IF NOT EXISTS `battlemon_option` (
  `guid` int unsigned NOT NULL COMMENT 'characters.guid',
  `name` varchar(32) NOT NULL,
  `value` int NOT NULL,
  PRIMARY KEY (`guid`, `name`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;
