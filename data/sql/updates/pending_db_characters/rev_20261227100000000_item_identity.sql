-- One row per notable physical item, kept after the item is gone so its history and ID are never reused
CREATE TABLE IF NOT EXISTS `item_identity` (
  `id` INT UNSIGNED NOT NULL COMMENT 'Sent to clients in ITEM_FIELD_PROPERTY_SEED',
  `item_guid` INT UNSIGNED DEFAULT NULL COMMENT 'NULL once the item no longer exists',
  `item_entry` INT UNSIGNED NOT NULL,
  `creator_guid` INT UNSIGNED NOT NULL DEFAULT '0',
  `creator_name` VARCHAR(30) NOT NULL DEFAULT '' COMMENT 'As it was when the item was made',
  `created_at` INT UNSIGNED NOT NULL DEFAULT '0',
  `serial` INT UNSIGNED NOT NULL DEFAULT '0' COMMENT 'Nth of its entry made on this realm, 0 if found',
  `label` TINYINT UNSIGNED NOT NULL DEFAULT '0' COMMENT '1 Mastercraft',
  `name` VARCHAR(40) NOT NULL DEFAULT '',
  `description` VARCHAR(160) NOT NULL DEFAULT '',
  `look_entry` INT UNSIGNED NOT NULL DEFAULT '0' COMMENT 'Item whose appearance it wears, 0 for its own',
  `flags` TINYINT UNSIGNED NOT NULL DEFAULT '0' COMMENT '1 personalized, 2 has had another owner than its maker, 4 given to the museum',
  `title_id` TINYINT UNSIGNED NOT NULL DEFAULT '0' COMMENT 'These three: ItemHistoryRules.h, 0 none',
  `engraving_id` TINYINT UNSIGNED NOT NULL DEFAULT '0',
  `effect_id` TINYINT UNSIGNED NOT NULL DEFAULT '0',
  PRIMARY KEY (`id`),
  UNIQUE KEY `item_guid` (`item_guid`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='Permanent identity of individual items';
