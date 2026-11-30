-- Wild Pokemon take their level from the zone they are met in (level_mode 1: a roll inside the zone's range in
-- battlemon_spawn_zone) instead of following the player's lead Pokemon, which kept every wild Pokemon at level 1 for a
-- new trainer. Zones with no rule still follow the player's party. An administrator's own choice is left alone.
-- Safe to run repeatedly.
INSERT IGNORE INTO `battlemon_spawn_setting` (`name`, `value`) VALUES ('level_mode', '1');
