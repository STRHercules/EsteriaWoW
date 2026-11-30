-- Battlemon Auction House (acore_characters): Pokemon for gold, Pokemon for a wanted Pokemon, and gold bounties for
-- a wanted Pokemon (src/BattlemonAuction.cpp).
--
-- Escrow: a listed or offered Pokemon is an ordinary battlemon_owned row with guid 0 (like a sealed Poke Ball, the
-- Day Care or the Wonder Trade stash); battlemon_auction.owned_id or battlemon_auction_offer.owned_id is what marks it
-- as held here, and seller_guid / guid is whose it is. A bounty's reward is taken from the poster when it is posted.
--
-- Gold owed (a sale price, a bounty reward, a refunded bounty) is the row's price, owed to payee_guid while paid = 0;
-- the worldserver mails it and sets paid = 1 in one transaction, so a restart never loses or repeats a payment.
--
-- Pokemon at guid 0 that belong to no ball, Day Care slot, stash or open listing / offer are orphans:
--   SELECT o.id FROM battlemon_owned o
--   LEFT JOIN battlemon_ball_item b ON b.owned_id = o.id
--   LEFT JOIN battlemon_daycare d ON d.owned_id = o.id
--   LEFT JOIN battlemon_wonder_stash w ON w.owned_id = o.id
--   LEFT JOIN battlemon_auction a ON a.owned_id = o.id AND a.state = 0 AND a.kind IN (1, 2)
--   LEFT JOIN battlemon_auction_offer f ON f.owned_id = o.id AND f.state = 0
--   WHERE o.guid = 0 AND b.owned_id IS NULL AND d.owned_id IS NULL AND w.owned_id IS NULL
--     AND a.id IS NULL AND f.id IS NULL;
--
-- Safe to run repeatedly.

CREATE TABLE IF NOT EXISTS `battlemon_auction` (
  `id` int unsigned NOT NULL AUTO_INCREMENT,
  `kind` tinyint unsigned NOT NULL COMMENT '1 sale, 2 trade, 3 bounty',
  `state` tinyint unsigned NOT NULL DEFAULT '0' COMMENT '0 open, 1 done, 2 expired, 3 cancelled',
  `seller_guid` int unsigned NOT NULL COMMENT 'characters.guid that listed it (the poster of a bounty)',
  `owned_id` int unsigned NOT NULL DEFAULT '0' COMMENT 'battlemon_owned.id held here; a done bounty: the one handed in',
  `price` int unsigned NOT NULL DEFAULT '0' COMMENT 'copper: sale price or bounty reward',
  `want_species` smallint unsigned NOT NULL DEFAULT '0' COMMENT 'trade / bounty: wanted species id',
  `want_level` tinyint unsigned NOT NULL DEFAULT '0' COMMENT 'minimum level, 0 = any',
  `want_shiny` tinyint unsigned NOT NULL DEFAULT '0' COMMENT '0 any, 1 shiny, 2 not shiny',
  `want_form` int unsigned NOT NULL DEFAULT '0' COMMENT 'battlemon_forms.id, 0 = any form',
  `created_at` int unsigned NOT NULL DEFAULT '0' COMMENT 'unix time',
  `expires_at` int unsigned NOT NULL DEFAULT '0' COMMENT 'unix time',
  `closed_at` int unsigned NOT NULL DEFAULT '0' COMMENT 'unix time, 0 while open',
  `buyer_guid` int unsigned NOT NULL DEFAULT '0' COMMENT 'buyer, accepted offerer or bounty fulfiller',
  `payee_guid` int unsigned NOT NULL DEFAULT '0' COMMENT 'who is owed price, 0 = nobody',
  `paid` tinyint unsigned NOT NULL DEFAULT '0' COMMENT '1 once the gold was mailed',
  PRIMARY KEY (`id`),
  KEY `state` (`state`, `expires_at`),
  KEY `seller` (`seller_guid`, `closed_at`),
  KEY `buyer` (`buyer_guid`, `closed_at`),
  KEY `payout` (`paid`, `payee_guid`),
  KEY `owned` (`owned_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci COMMENT='Battlemon Auction House listings';

CREATE TABLE IF NOT EXISTS `battlemon_auction_offer` (
  `id` int unsigned NOT NULL AUTO_INCREMENT,
  `auction_id` int unsigned NOT NULL COMMENT 'battlemon_auction.id (a trade listing)',
  `guid` int unsigned NOT NULL COMMENT 'characters.guid that made the offer',
  `owned_id` int unsigned NOT NULL COMMENT 'battlemon_owned.id offered, guid 0 while the offer is open',
  `state` tinyint unsigned NOT NULL DEFAULT '0' COMMENT '0 open, 1 accepted, 3 withdrawn or returned',
  `created_at` int unsigned NOT NULL DEFAULT '0' COMMENT 'unix time',
  PRIMARY KEY (`id`),
  KEY `auction` (`auction_id`, `state`),
  KEY `guid` (`guid`, `state`),
  KEY `owned` (`owned_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci COMMENT='Battlemon Auction House trade offers';
