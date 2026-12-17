-- Individual ship fittings, in deck centimetres and degrees. Absent rows use the original seat.
CREATE TABLE IF NOT EXISTS `seamless_ship_cannon` (
    `guid` INT UNSIGNED NOT NULL,
    `hull` INT UNSIGNED NOT NULL,
    `slot` TINYINT UNSIGNED NOT NULL,
    `x` INT NOT NULL,
    `y` INT NOT NULL,
    `z` INT NOT NULL,
    `yaw` INT NOT NULL,
    PRIMARY KEY (`guid`, `hull`, `slot`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
