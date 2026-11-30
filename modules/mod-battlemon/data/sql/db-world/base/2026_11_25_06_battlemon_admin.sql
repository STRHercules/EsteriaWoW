-- GM panel: live overrides of mod-battlemon .conf options, and the audit trail of every GM change.
-- An option with no row here uses its .conf value; the panel's RESET deletes the row.

CREATE TABLE IF NOT EXISTS `battlemon_admin_option` (
  `name` varchar(96) NOT NULL COMMENT 'the .conf option name, e.g. Battlemon.WinPoints',
  `value` varchar(64) NOT NULL,
  PRIMARY KEY (`name`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

CREATE TABLE IF NOT EXISTS `battlemon_admin_log` (
  `id` int unsigned NOT NULL AUTO_INCREMENT,
  `at` int unsigned NOT NULL COMMENT 'unix time',
  `gm` varchar(32) NOT NULL COMMENT 'character name of the GM',
  `action` varchar(255) NOT NULL,
  PRIMARY KEY (`id`),
  KEY `at` (`at`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;
