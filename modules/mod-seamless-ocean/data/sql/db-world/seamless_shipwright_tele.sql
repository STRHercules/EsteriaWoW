-- .tele Shipwright (Stormwind Harbor), ShipwrightBootyBay, ShipwrightRatchet, ShipwrightValianceKeep,
-- ShipwrightVengeanceLanding: 3 yards in front of each Shipwright (seamless_ships.sql spawns). Ids = their spawn guids.
DELETE FROM `game_tele` WHERE `id` BETWEEN 9610100 AND 9610104;
INSERT INTO `game_tele` (`id`, `position_x`, `position_y`, `position_z`, `orientation`, `map`, `name`) VALUES
(9610100, -8298.4, 1397.5, 5.3, 2.22, 0, 'Shipwright'),
(9610101, -14303.9, 512.8, 9.0, 1.03, 0, 'ShipwrightBootyBay'),
(9610102, -989.6, -3801.0, 5.2, 0.86, 1, 'ShipwrightRatchet'),
(9610103, 2238.0, 5132.3, 5.4, 4.71, 571, 'ShipwrightValianceKeep'),
(9610104, 596.1, -5101.7, 5.3, 4.85, 571, 'ShipwrightVengeanceLanding');
