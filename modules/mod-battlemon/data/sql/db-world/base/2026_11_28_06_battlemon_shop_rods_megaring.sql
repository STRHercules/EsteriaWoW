-- Pokemon rods and the Mega Ring in the shop (acore_world), in Battlemon Points. Rods fish only Pokemon (/bm fish, or
-- right-click one in the WoW bags; src/BattlemonMgr.cpp FishWithRod); the Mega Ring is the Key Stone a trainer needs
-- to choose Mega Evolution with the battle HUD's MEGA button. Safe to run as many times as you like.

DELETE FROM `battlemon_shop` WHERE `item_internal_name` IN ('OLDROD', 'GOODROD', 'SUPERROD', 'MEGARING');
INSERT INTO `battlemon_shop` (`item_internal_name`, `cost`, `sort_order`) VALUES
('OLDROD', 50, 2190),
('GOODROD', 250, 2191),
('SUPERROD', 1000, 2192),
('MEGARING', 1500, 2232);
