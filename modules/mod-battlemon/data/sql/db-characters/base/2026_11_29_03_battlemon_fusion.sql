-- Fusions outside battle (acore_characters, src/BattlemonFormChange.cpp): a fused Kyurem, Necrozma or Calyrex and the
-- partner it took in (guid 0 while fused; it comes back when they separate). Safe to run repeatedly.

CREATE TABLE IF NOT EXISTS `battlemon_fusion` (
  `owned_id` int unsigned NOT NULL COMMENT 'battlemon_owned.id of the fused Pokemon',
  `partner_id` int unsigned NOT NULL COMMENT 'battlemon_owned.id of the partner inside it',
  PRIMARY KEY (`owned_id`),
  UNIQUE KEY `partner_id` (`partner_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;
