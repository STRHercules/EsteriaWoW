-- Mount bonds (mod-esteria-mounts): one per account and mount. Level and points come from `xp`.

CREATE TABLE IF NOT EXISTS `account_mount_bond` (
    `account`    INT UNSIGNED NOT NULL,
    `spell`      INT UNSIGNED NOT NULL COMMENT 'the mount spell a player learns',
    `xp`         INT UNSIGNED NOT NULL DEFAULT 0,
    `name`       VARCHAR(24) NOT NULL DEFAULT '',
    `respecs`    INT UNSIGNED NOT NULL DEFAULT 0,
    `respec_day` INT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'day of the last respec; the count decays from it. 0 = never',
    PRIMARY KEY (`account`, `spell`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS `account_mount_bond_node` (
    `account`   INT UNSIGNED NOT NULL,
    `spell`     INT UNSIGNED NOT NULL,
    `node_id`   SMALLINT UNSIGNED NOT NULL,
    `node_rank` TINYINT UNSIGNED NOT NULL,
    PRIMARY KEY (`account`, `spell`, `node_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS `account_mount_bond_place` (
    `account` INT UNSIGNED NOT NULL,
    `spell`   INT UNSIGNED NOT NULL,
    `zone`    INT UNSIGNED NOT NULL COMMENT 'AreaTable id',
    PRIMARY KEY (`account`, `spell`, `zone`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
