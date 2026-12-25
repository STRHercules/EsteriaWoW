-- Ascendant Skills (mod-esteria-ascendant): what each character has earned. Level and points come from `xp`.

CREATE TABLE IF NOT EXISTS `character_ascendant` (
    `guid`        INT UNSIGNED NOT NULL,
    `skill_id`    SMALLINT UNSIGNED NOT NULL,
    `xp`          BIGINT UNSIGNED NOT NULL DEFAULT 0,
    `respecs`     INT UNSIGNED NOT NULL DEFAULT 0,
    `respec_day`  INT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'day of the last respec; the count decays from it. 0 = never',
    `day`         INT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'days since epoch (server time)',
    `day_xp`      INT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'XP earned on that day, before catch-up',
    `claimed`     INT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'rewards up to this level were mailed',
    PRIMARY KEY (`guid`, `skill_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS `character_ascendant_node` (
    `guid`      INT UNSIGNED NOT NULL,
    `node_id`   SMALLINT UNSIGNED NOT NULL,
    `node_rank` TINYINT UNSIGNED NOT NULL,
    PRIMARY KEY (`guid`, `node_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
