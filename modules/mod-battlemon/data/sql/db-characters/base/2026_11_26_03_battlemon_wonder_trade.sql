-- Wonder Trade's reserve stash (acore_characters). A trainer who wonder-trades with nobody else waiting gets a random
-- Pokemon from here, and the one they gave goes in. A Pokemon in the stash is an ordinary battlemon_owned row with
-- guid 0 (like a sealed Poke Ball or the Day Care), so it keeps its IVs, moves, original trainer and met data; this
-- table is what marks it as the stash's. Nothing is ever removed except by being traded out, so the stash only grows.
-- The worldserver seeds it once, when it is empty (Battlemon.Trade.WonderSeed): no legendaries or mythicals.
-- Wonder trades are logged in battlemon_trade_log like any other; guid_b 0 there means the stash.
-- Safe to run repeatedly.

CREATE TABLE IF NOT EXISTS `battlemon_wonder_stash` (
  `owned_id` int unsigned NOT NULL COMMENT 'battlemon_owned.id, guid 0 while it is here',
  `given_by` int unsigned NOT NULL DEFAULT '0' COMMENT 'characters.guid that put it in, 0 = server seed',
  `added_at` int unsigned NOT NULL DEFAULT '0' COMMENT 'unix time',
  PRIMARY KEY (`owned_id`),
  KEY `given_by` (`given_by`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci COMMENT='Battlemon Wonder Trade reserve';
