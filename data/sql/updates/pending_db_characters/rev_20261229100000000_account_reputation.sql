-- Reputation earned by an account, shared by all its characters (ReputationMgr). Only what was earned on top of the
-- starting reputation is stored; it can pass Exalted, and the extra is banked for reputation tokens.
CREATE TABLE IF NOT EXISTS `account_reputation` (
  `account` INT UNSIGNED NOT NULL,
  `faction` SMALLINT UNSIGNED NOT NULL COMMENT 'Faction.dbc',
  `standing` INT NOT NULL DEFAULT 0,
  PRIMARY KEY (`account`, `faction`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci COMMENT='Account-wide reputation';

-- Existing characters are merged once: the highest per faction. Later runs leave existing balances alone.
INSERT IGNORE INTO `account_reputation` (`account`, `faction`, `standing`)
SELECT `c`.`account`, `r`.`faction`, MAX(`r`.`standing`)
FROM `character_reputation` AS `r` JOIN `characters` AS `c` ON `c`.`guid` = `r`.`guid`
WHERE `c`.`account` <> 0
GROUP BY `c`.`account`, `r`.`faction`;
