-- Ship-local distances in centimetres, yaw in degrees, scale in percent.
CREATE TABLE IF NOT EXISTS `seamless_ship_fit` (
    `hull` INT UNSIGNED NOT NULL,
    `hx` INT NOT NULL, `hy` INT NOT NULL, `hz` INT NOT NULL, `heading` INT NOT NULL,
    `dx` INT NOT NULL, `dy` INT NOT NULL, `dz` INT NOT NULL, `facing` INT NOT NULL,
    `stance` INT NOT NULL,
    PRIMARY KEY (`hull`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS `seamless_ship_decor` (
    `guid` INT UNSIGNED NOT NULL,
    `hull` INT UNSIGNED NOT NULL,
    `slot` INT UNSIGNED NOT NULL,
    `decor` INT UNSIGNED NOT NULL,
    `x` INT NOT NULL, `y` INT NOT NULL, `z` INT NOT NULL, `yaw` INT NOT NULL, `scale` INT NOT NULL,
    PRIMARY KEY (`guid`, `hull`, `slot`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
