CREATE TABLE IF NOT EXISTS `character_city_offense` (
  `id` bigint unsigned NOT NULL AUTO_INCREMENT,
  `offender_guid` int unsigned NOT NULL,
  `victim_guid` int unsigned NOT NULL,
  `source` tinyint unsigned NOT NULL COMMENT '1 murder log, 2 pickpocket receipt',
  `receipt` bigint unsigned NOT NULL,
  `points` smallint unsigned NOT NULL,
  `occurred_at` datetime NOT NULL,
  `expires_at` datetime NOT NULL,
  `settled_at` datetime DEFAULT NULL,
  PRIMARY KEY (`id`),
  UNIQUE KEY `uq_city_receipt` (`source`, `offender_guid`, `victim_guid`, `receipt`),
  KEY `idx_city_active` (`offender_guid`, `settled_at`, `expires_at`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;
