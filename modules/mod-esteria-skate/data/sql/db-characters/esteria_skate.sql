-- Skate progress (mod-esteria-skate): totals while the Skateboard aura is up.
CREATE TABLE IF NOT EXISTS `esteria_skate_stats` (
    `guid` INT UNSIGNED NOT NULL,
    `yards` DOUBLE NOT NULL DEFAULT 0,
    `seconds` INT UNSIGNED NOT NULL DEFAULT 0,
    `capitals` INT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'bit per capital, see CAPITALS in EsteriaSkate.cpp',
    `continents` INT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'bits: 0 Eastern Kingdoms, 1 Kalimdor, 2 Outland, 3 Northrend',
    PRIMARY KEY (`guid`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
