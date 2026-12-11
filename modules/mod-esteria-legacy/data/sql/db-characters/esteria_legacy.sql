-- Legacy (mod-esteria-legacy): account-wide progression shared by every character on an account.

CREATE TABLE IF NOT EXISTS `account_legacy` (
    `account_id`  INT UNSIGNED NOT NULL,
    `xp`          BIGINT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'lifetime Legacy XP; rank is derived from it',
    `daily_xp`    INT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'capped XP earned on daily_day',
    `daily_day`   INT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'days since epoch (server time)',
    `respecs`     INT UNSIGNED NOT NULL DEFAULT 0,
    `pvp_respecs` INT UNSIGNED NOT NULL DEFAULT 0,
    `respec_day`  INT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'day of the last main-tree respec; the count decays from it',
    `pvp_respec_day` INT UNSIGNED NOT NULL DEFAULT 0,
    PRIMARY KEY (`account_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS `account_legacy_affinity` (
    `account_id` INT UNSIGNED NOT NULL,
    `branch`     TINYINT UNSIGNED NOT NULL COMMENT '0-7 main-tree branches, 8 PvP',
    `value`      BIGINT UNSIGNED NOT NULL DEFAULT 0,
    PRIMARY KEY (`account_id`, `branch`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS `account_legacy_talent` (
    `account_id` INT UNSIGNED NOT NULL,
    `node_id`    SMALLINT UNSIGNED NOT NULL,
    `node_rank`  TINYINT UNSIGNED NOT NULL,
    PRIMARY KEY (`account_id`, `node_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS `account_legacy_milestone` (
    `account_id` INT UNSIGNED NOT NULL,
    `kind`       TINYINT UNSIGNED NOT NULL COMMENT '1 character level (ref = guid << 8 | level)',
    `ref`        BIGINT UNSIGNED NOT NULL,
    PRIMARY KEY (`account_id`, `kind`, `ref`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
