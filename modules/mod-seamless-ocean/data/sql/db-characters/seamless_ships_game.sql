-- Ship game (src/SeamlessShips.cpp): account upgrades, each character's hull damage and sinking, ship-combat opt-in,
-- sailing stats and the items in a ship's hold or spilled in a wreck. Creating the tables again keeps what is in them.
CREATE TABLE IF NOT EXISTS `seamless_ship_upgrade` (
    `account` INT UNSIGNED NOT NULL,
    `tier` TINYINT UNSIGNED NOT NULL,
    `track` TINYINT UNSIGNED NOT NULL,
    `rank` TINYINT UNSIGNED NOT NULL,
    PRIMARY KEY (`account`, `tier`, `track`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS `seamless_ship_state` (
    `guid` INT UNSIGNED NOT NULL,
    `tier` TINYINT UNSIGNED NOT NULL,
    `damage` INT UNSIGNED NOT NULL DEFAULT 0,
    `sunk_until` INT UNSIGNED NOT NULL DEFAULT 0,
    PRIMARY KEY (`guid`, `tier`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS `seamless_ship_pvp` (
    `guid` INT UNSIGNED NOT NULL,
    PRIMARY KEY (`guid`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS `seamless_ship_stats` (
    `guid` INT UNSIGNED NOT NULL,
    `stat` TINYINT UNSIGNED NOT NULL,
    `value` BIGINT UNSIGNED NOT NULL DEFAULT 0,
    PRIMARY KEY (`guid`, `stat`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

-- Items held here are off the character (character_inventory) but keep their item_instance row.
CREATE TABLE IF NOT EXISTS `seamless_ship_hold` (
    `item_guid` INT UNSIGNED NOT NULL,
    `guid` INT UNSIGNED NOT NULL,
    PRIMARY KEY (`item_guid`),
    KEY `idx_guid` (`guid`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS `seamless_ship_spill` (
    `item_guid` INT UNSIGNED NOT NULL,
    PRIMARY KEY (`item_guid`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
