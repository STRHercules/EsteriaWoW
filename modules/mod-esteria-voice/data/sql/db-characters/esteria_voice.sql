-- Esteria proximity voice: per-character audience and account voice bans.
CREATE TABLE IF NOT EXISTS `esteria_voice_character` (
  `guid` INT UNSIGNED NOT NULL,
  `audience` TINYINT UNSIGNED NOT NULL DEFAULT 0 COMMENT '0 everyone, 1 faction, 2 party, 3 guild, 4 friends, 5 off',
  PRIMARY KEY (`guid`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS `esteria_voice_ban` (
  `account` INT UNSIGNED NOT NULL,
  `ends` INT UNSIGNED NOT NULL COMMENT 'unix time',
  `reason` VARCHAR(255) NOT NULL DEFAULT '',
  `banned_by` VARCHAR(32) NOT NULL DEFAULT '',
  PRIMARY KEY (`account`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
