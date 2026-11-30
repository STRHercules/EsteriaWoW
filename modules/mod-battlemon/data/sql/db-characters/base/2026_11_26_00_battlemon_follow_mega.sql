-- Followers shown in their Mega form (acore_characters): one row per Pokemon whose owner turned the Mega look on
-- (Party > MORE > MEGA LOOK). Safe to run repeatedly.

CREATE TABLE IF NOT EXISTS `battlemon_follow_mega` (
  `owned_id` int unsigned NOT NULL COMMENT 'battlemon_owned.id',
  PRIMARY KEY (`owned_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;
