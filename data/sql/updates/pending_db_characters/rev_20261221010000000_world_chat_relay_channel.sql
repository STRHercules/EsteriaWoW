-- Trade and LookingForGroup share the World Chat Discord relay; the bot picks the Discord channel from this key
ALTER TABLE `world_chat_relay`
  ADD COLUMN `channel` varchar(8) NOT NULL DEFAULT 'world' COMMENT 'world, trade or lfg' AFTER `to_game`;
