CREATE TABLE IF NOT EXISTS `world_chat_relay` (
  `id` bigint unsigned NOT NULL AUTO_INCREMENT,
  `to_game` tinyint unsigned NOT NULL COMMENT '0 game to Discord, 1 Discord to game',
  `name` varchar(64) NOT NULL,
  `message` text NOT NULL,
  `created` timestamp NOT NULL DEFAULT CURRENT_TIMESTAMP,
  PRIMARY KEY (`id`),
  KEY `idx_direction` (`to_game`, `id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci COMMENT='World Chat messages waiting for the other side';
