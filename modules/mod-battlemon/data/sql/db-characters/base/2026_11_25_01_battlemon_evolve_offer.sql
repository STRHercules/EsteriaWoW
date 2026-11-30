-- Evolutions waiting for the player's answer (acore_characters), like battlemon_learn_offer: a level-up or a trade
-- queues one, the addon asks once the battle is over. trigger_kind is 0 level-up, 2 trade (BattlemonEvolution::Trigger);
-- partner is the internal name of the Pokemon received in a trade. Safe to run repeatedly.
CREATE TABLE IF NOT EXISTS `battlemon_evolve_offer` (
  `owned_id` int unsigned NOT NULL,
  `trigger_kind` tinyint unsigned NOT NULL DEFAULT '0',
  `partner` varchar(64) NOT NULL DEFAULT '',
  PRIMARY KEY (`owned_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;
