-- The Alliance Frigate is turned to sail bow first: everything players saved on its deck turns with it.
-- Run exactly once, with the world server stopped: a second run would turn it all back.
UPDATE `seamless_ship_cannon` SET `x` = -`x`, `y` = -`y`, `yaw` = IF(`yaw` > 0, `yaw` - 180, `yaw` + 180) WHERE `hull` = 9610011;
UPDATE `seamless_ship_decor` SET `x` = -`x`, `y` = -`y`, `yaw` = IF(`yaw` > 0, `yaw` - 180, `yaw` + 180) WHERE `hull` = 9610011;
-- A staff helm fit for the old layout would put the captain back at the prow: use the new default.
DELETE FROM `seamless_ship_fit` WHERE `hull` = 9610011;
