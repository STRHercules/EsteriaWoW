-- Player ships (SeamlessOcean.cpp): hull tiers bought at a Shipwright (account-wide) and each character's chosen
-- hull. Creating the tables again keeps what is in them.
CREATE TABLE IF NOT EXISTS `seamless_ship_unlock` (
    `account` INT UNSIGNED NOT NULL,
    `tier` TINYINT UNSIGNED NOT NULL,
    PRIMARY KEY (`account`, `tier`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS `seamless_ship` (
    `guid` INT UNSIGNED NOT NULL,
    `hull` INT UNSIGNED NOT NULL,
    PRIMARY KEY (`guid`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
