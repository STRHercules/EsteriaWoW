-- The Healing Machine (src/BattlemonHousing.cpp): housing decor 40403 in the Collections tab, with its own client model
-- from wowdecomp Tools/ArcadeProp (BattlemonHealingMachine). Every row is replaced, so it reapplies.

DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610020;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`,
  `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES
(3610020, 'World\\Esteria\\Battlemon\\BattlemonHealingMachine.m2', -2.2427, -1.6444, 0, 2.2427, 1.6444, 1.4);

DELETE FROM `gameobject_template` WHERE `entry` = 9506303;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES
(9506303, 2, 3610020, 'Healing Machine', 'Speak', 1, 'go_battlemon_healing_machine');

DELETE FROM `housing_decor_catalog` WHERE `decor_id` = 40403;
INSERT INTO `housing_decor_catalog` (`decor_id`, `model_fdid`, `display_id`, `gameobject_entry`, `name`, `category`,
  `surface`, `budget_cost`, `min_scale`, `max_scale`, `origin`, `enabled`) VALUES
(40403, 1073741838, 3610020, 9506303, 'Healing Machine', 8, 0, 1, 0.5, 1.5, 'custom', 1);
