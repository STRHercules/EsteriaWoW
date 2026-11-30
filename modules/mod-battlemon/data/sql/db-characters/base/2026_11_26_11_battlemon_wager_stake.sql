-- Battlemon wagered duels: what each player put up, held until the duel ends (BattlemonBattles::SettleStakes).
-- A row left here means the server stopped mid-duel; the next startup gives every stake back (RefundStakes).
-- kind: 1 gold (amount in copper), 2 a Pokemon (owned_id, held with battlemon_owned.guid = 0), 3 bag items
-- (item x amount).
CREATE TABLE IF NOT EXISTS `battlemon_wager_stake` (
  `duel_id` int unsigned NOT NULL COMMENT 'BattlemonBattles duel id (per server run)',
  `side` tinyint unsigned NOT NULL,
  `guid` int unsigned NOT NULL COMMENT 'characters.guid who staked it',
  `kind` tinyint unsigned NOT NULL,
  `amount` int unsigned NOT NULL DEFAULT 0,
  `owned_id` int unsigned NOT NULL DEFAULT 0,
  `item` varchar(32) NOT NULL DEFAULT '',
  `created` int unsigned NOT NULL DEFAULT 0,
  PRIMARY KEY (`duel_id`, `side`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='Battlemon duel wagers in escrow';
