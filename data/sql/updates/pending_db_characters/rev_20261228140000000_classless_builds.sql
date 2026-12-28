-- Builds a Classless Hero saved and can switch between
CREATE TABLE IF NOT EXISTS `cw_char_builds` (
  `guid` INT UNSIGNED NOT NULL,
  `slot` TINYINT UNSIGNED NOT NULL,
  `name` VARCHAR(100) NOT NULL,
  `active` TINYINT UNSIGNED NOT NULL DEFAULT '0' COMMENT '1 for the one in use; its live copy is in the other cw_char tables',
  `level` TINYINT UNSIGNED NOT NULL DEFAULT '0' COMMENT 'Player level when it was last stored',
  `used` TINYINT UNSIGNED NOT NULL DEFAULT '0' COMMENT '1 once the Hero had it in use, bars included',
  `stat_str` INT UNSIGNED NOT NULL DEFAULT '0',
  `stat_agi` INT UNSIGNED NOT NULL DEFAULT '0',
  `stat_sta` INT UNSIGNED NOT NULL DEFAULT '0',
  `stat_int` INT UNSIGNED NOT NULL DEFAULT '0',
  `stat_spi` INT UNSIGNED NOT NULL DEFAULT '0',
  `display_power` TINYINT UNSIGNED NOT NULL DEFAULT '255',
  `archetype` INT UNSIGNED NOT NULL DEFAULT '0',
  PRIMARY KEY (`guid`, `slot`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='Saved builds of Classless Heroes';

CREATE TABLE IF NOT EXISTS `cw_char_build_entries` (
  `guid` INT UNSIGNED NOT NULL,
  `slot` TINYINT UNSIGNED NOT NULL,
  `kind` TINYINT UNSIGNED NOT NULL COMMENT '0 ability, 1 talent, 2 action button, 3 ability not bought yet, 4 talent not bought yet',
  `id` INT UNSIGNED NOT NULL,
  `value` INT UNSIGNED NOT NULL DEFAULT '0' COMMENT 'Talent rank, or packed button',
  PRIMARY KEY (`guid`, `slot`, `kind`, `id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='Contents of the saved builds';
