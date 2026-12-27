-- Who wrote, reported or cleared the text on an item, and who gave one to the museum. Kept so a cleared text can still
-- be traced to its author.
CREATE TABLE IF NOT EXISTS `item_identity_log` (
  `id` INT UNSIGNED NOT NULL AUTO_INCREMENT,
  `identity_id` INT UNSIGNED NOT NULL,
  `event` TINYINT UNSIGNED NOT NULL COMMENT '1 written, 2 reported, 3 cleared, 4 donated',
  `time` INT UNSIGNED NOT NULL,
  `account_id` INT UNSIGNED NOT NULL DEFAULT '0' COMMENT '0 for the console',
  `guid` INT UNSIGNED NOT NULL DEFAULT '0' COMMENT 'Character of that account',
  `name` VARCHAR(40) NOT NULL DEFAULT '' COMMENT 'The text at that moment',
  `description` VARCHAR(160) NOT NULL DEFAULT '',
  PRIMARY KEY (`id`),
  KEY `identity_id` (`identity_id`),
  KEY `event` (`event`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='Moderation log for item_identity texts';
