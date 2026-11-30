-- Berry soil plots in player housing (src/BattlemonHousing.cpp), one row per placed soil (housing placement id).
CREATE TABLE IF NOT EXISTS `battlemon_berry_plot` (
  `placed_id` BIGINT UNSIGNED NOT NULL,
  `guid` INT UNSIGNED NOT NULL COMMENT 'character who planted it',
  `berry` VARCHAR(64) NOT NULL,
  `planted_at` INT UNSIGNED NOT NULL,
  `picked_at` INT UNSIGNED NOT NULL DEFAULT 0,
  PRIMARY KEY (`placed_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
