-- Expanded duels (mod-esteria-duels): every match with its escrowed stakes, and who has held the title the Bloody.
-- A Gold or Blood Duel row is written open in the commit that takes the stakes and closed in the commit that pays.

CREATE TABLE IF NOT EXISTS `esteria_duel` (
    `id` INT UNSIGNED NOT NULL,
    `type` TINYINT UNSIGNED NOT NULL COMMENT '0 friendly, 1 gold, 2 blood',
    `challenger_guid` INT UNSIGNED NOT NULL,
    `challenger_account` INT UNSIGNED NOT NULL,
    `opponent_guid` INT UNSIGNED NOT NULL,
    `opponent_account` INT UNSIGNED NOT NULL,
    `stake` INT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'copper each side put in',
    `state` TINYINT UNSIGNED NOT NULL DEFAULT 0 COMMENT '0 open (stakes held), 1 settled, 2 void (stakes returned)',
    `winner_guid` INT UNSIGNED NOT NULL DEFAULT 0,
    `fled` TINYINT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'the loser left the area or the game',
    `ranked` TINYINT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'counts for the leaderboards',
    `season` SMALLINT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'year and quarter it ended in, 20264 is Q4 2026',
    `challenger_damage` INT UNSIGNED NOT NULL DEFAULT 0,
    `challenger_healing` INT UNSIGNED NOT NULL DEFAULT 0,
    `opponent_damage` INT UNSIGNED NOT NULL DEFAULT 0,
    `opponent_healing` INT UNSIGNED NOT NULL DEFAULT 0,
    `created` TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    `ended` TIMESTAMP NULL DEFAULT NULL,
    PRIMARY KEY (`id`),
    KEY `state` (`state`),
    KEY `ranking` (`type`, `ranked`, `season`, `winner_guid`),
    KEY `challenger` (`challenger_guid`),
    KEY `opponent` (`opponent_guid`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS `esteria_duel_champion` (
    `id` INT UNSIGNED NOT NULL AUTO_INCREMENT,
    `guid` INT UNSIGNED NOT NULL,
    `season` SMALLINT UNSIGNED NOT NULL,
    `since` TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    `until` TIMESTAMP NULL DEFAULT NULL COMMENT 'NULL for the current holder',
    PRIMARY KEY (`id`),
    KEY `until` (`until`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
