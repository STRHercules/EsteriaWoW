-- GLB house styles (wowdecomp Tools/ArcadeProp/build.py, folder Houses): display rows, gameobjects, exterior styles/pieces.
-- Re-apply after housing_world.sql, which clears housing_exterior_style/piece.
-- the foundation and category columns arrived after the first styles; added only when missing
SET @has_foundation = (SELECT COUNT(*) FROM information_schema.columns WHERE table_schema = DATABASE()
  AND table_name = 'housing_exterior_style' AND column_name = 'foundation');
SET @add_foundation = IF(@has_foundation = 0, 'ALTER TABLE `housing_exterior_style` ADD COLUMN `foundation` TINYINT UNSIGNED NOT NULL DEFAULT 1', 'DO 0');
PREPARE add_foundation FROM @add_foundation;
EXECUTE add_foundation;
DEALLOCATE PREPARE add_foundation;
SET @has_category = (SELECT COUNT(*) FROM information_schema.columns WHERE table_schema = DATABASE()
  AND table_name = 'housing_exterior_style' AND column_name = 'category');
SET @add_category = IF(@has_category = 0, 'ALTER TABLE `housing_exterior_style` ADD COLUMN `category` VARCHAR(32) NOT NULL DEFAULT \'Vanilla\'', 'DO 0');
PREPARE add_category FROM @add_category;
EXECUTE add_category;
DEALLOCATE PREPARE add_category;
-- Blue Hearth Inn (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610021;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610021, 'World\\Esteria\\Houses\\BlueHearthInn.m2', -6.7374, -11.0000, 0.0000, 6.7374, 11.0000, 11.9922);
DELETE FROM `gameobject_template` WHERE `entry` = 9610601;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610601, 5, 3610021, 'Blue Hearth Inn', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90012;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90012, 'Blue Hearth Inn', 1, 'Custom');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90012;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90012, 'base', 9610601, 0, 0, 0.000, 0, 0, 0), (90012, 'door_hook', 0, 4.410, 0, 1.090, 0, 0.7, 0);
-- Lionheart Manor (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610022;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610022, 'World\\Esteria\\Houses\\LionheartManor.m2', -8.4016, -12.0000, 0.0000, 8.4016, 12.0000, 19.5711);
DELETE FROM `gameobject_template` WHERE `entry` = 9610602;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610602, 5, 3610022, 'Lionheart Manor', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90022;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90022, 'Lionheart Manor', 1, 'Custom');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90022;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90022, 'base', 9610602, 0, 0, 0.000, 0, 0, 0), (90022, 'door_hook', 0, 1.150, 0, 2.370, 0, 0.7, 0);
-- Lioncrest Manor (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610023;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610023, 'World\\Esteria\\Houses\\LioncrestManor.m2', -8.8765, -11.0000, 0.0000, 8.8765, 11.0000, 20.1968);
DELETE FROM `gameobject_template` WHERE `entry` = 9610603;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610603, 5, 3610023, 'Lioncrest Manor', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90032;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90032, 'Lioncrest Manor', 1, 'Custom');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90032;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90032, 'base', 9610603, 0, 0, 0.000, 0, 0, 0), (90032, 'door_hook', 0, 4.090, 0, 2.000, 0, 0.7, 0);
-- Lioncrest Inn (Apartments) (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610024;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610024, 'World\\Esteria\\Houses\\LioncrestInn.m2', -5.8348, -10.1652, 0.0000, 5.8348, 10.1652, 26.0000);
DELETE FROM `gameobject_template` WHERE `entry` = 9610604;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610604, 5, 3610024, 'Lioncrest Inn (Apartments)', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90042;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90042, 'Lioncrest Inn (Apartments)', 1, 'Custom');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90042;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90042, 'base', 9610604, 0, 0, 0.000, 0, 0, 0), (90042, 'door_hook', 0, 2.740, 0, 1.280, 0, 0.7, 0);
-- Runic Clockwork Seal (Vault) (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610025;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610025, 'World\\Esteria\\Houses\\RunicClockworkSeal.m2', -3.9462, -4.0000, 0.0000, 3.9462, 4.0000, 1.2415);
DELETE FROM `gameobject_template` WHERE `entry` = 9610605;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610605, 10, 3610025, 'Runic Clockwork Seal (Vault)', '', 1, 'go_esteria_housing_front_door');
DELETE FROM `housing_exterior_style` WHERE `style` = 90052;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90052, 'Runic Clockwork Seal (Vault)', 1, 'Custom');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90052;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90052, 'base', 9610605, 0, 0, -1.000, 0, 0, 0), (90052, 'door_hook', 0, 0.000, 0, 0, 0, 0, 0);
-- Stonebound Gate (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610026;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610026, 'World\\Esteria\\Houses\\StoneboundGate.m2', -2.8640, -4.0000, 0.0000, 2.8640, 4.0000, 6.4501);
DELETE FROM `gameobject_template` WHERE `entry` = 9610606;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610606, 10, 3610026, 'Stonebound Gate', '', 1, 'go_esteria_housing_front_door');
DELETE FROM `housing_exterior_style` WHERE `style` = 90062;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90062, 'Stonebound Gate', 1, 'Custom');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90062;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90062, 'base', 9610606, 0, 0, 0.000, 0, 0, 0), (90062, 'door_hook', 0, 0.000, 0, 0.000, 0, 0, 0);
-- Terran Command Center (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610027;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610027, 'World\\Esteria\\Houses\\CommandCenter.m2', -10.8739, -11.0000, -0.3338, 10.8739, 11.0000, 16.1252);
DELETE FROM `gameobject_template` WHERE `entry` = 9610607;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610607, 5, 3610027, 'Terran Command Center', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90072;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90072, 'Terran Command Center', 0, 'StarCraft');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90072;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90072, 'base', 9610607, 0, 0, 0.000, 0, 0, 0), (90072, 'door_hook', 0, 4.700, 0, 2.310, 0, 0.7, 0);
-- Terran Barracks (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610028;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610028, 'World\\Esteria\\Houses\\Barracks.m2', -6.1065, -9.3000, 0.0239, 6.1065, 9.3000, 11.6970);
DELETE FROM `gameobject_template` WHERE `entry` = 9610608;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610608, 5, 3610028, 'Terran Barracks', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90082;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90082, 'Terran Barracks', 0, 'StarCraft');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90082;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90082, 'base', 9610608, 0, 0, 0.000, 0, 0, 0), (90082, 'door_hook', 0, 5.800, 0, 0.270, 0, 0.7, 0);
-- Terran Starport (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610029;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610029, 'World\\Esteria\\Houses\\Starport.m2', -11.0099, -9.2000, -0.0426, 11.0099, 9.2000, 11.8649);
DELETE FROM `gameobject_template` WHERE `entry` = 9610609;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610609, 5, 3610029, 'Terran Starport', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90092;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90092, 'Terran Starport', 0, 'StarCraft');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90092;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90092, 'base', 9610609, 0, 0, 0.000, 0, 0, 0), (90092, 'door_hook', 0, 3.900, 0, 0.270, 0, 0.7, 0);
-- Terran Supply Depot (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610030;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610030, 'World\\Esteria\\Houses\\SupplyDepot.m2', -8.7661, -7.9500, -6.8080, 8.7661, 7.9500, 6.3396);
DELETE FROM `gameobject_template` WHERE `entry` = 9610610;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610610, 5, 3610030, 'Terran Supply Depot', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90102;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90102, 'Terran Supply Depot', 0, 'StarCraft');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90102;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90102, 'base', 9610610, 0, 0, 0.000, 0, 0, 0), (90102, 'door_hook', 0, 5.300, 0, 0.950, 0, 0.7, 0);
-- Terran Factory (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610031;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610031, 'World\\Esteria\\Houses\\Factory.m2', -8.0861, -8.5000, -0.2428, 8.0861, 8.5000, 17.0152);
DELETE FROM `gameobject_template` WHERE `entry` = 9610611;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610611, 5, 3610031, 'Terran Factory', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90112;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90112, 'Terran Factory', 0, 'StarCraft');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90112;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90112, 'base', 9610611, 0, 0, 0.000, 0, 0, 0), (90112, 'door_hook', 0, 2.300, 0, 2.550, 0, 0.7, 0);
-- Terran Bunker (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610032;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610032, 'World\\Esteria\\Houses\\Bunker.m2', -6.8707, -5.5500, -2.4608, 6.8707, 5.5500, 4.6767);
DELETE FROM `gameobject_template` WHERE `entry` = 9610612;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610612, 5, 3610032, 'Terran Bunker', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90122;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90122, 'Terran Bunker', 0, 'StarCraft');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90122;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90122, 'base', 9610612, 0, 0, 0.000, 0, 0, 0), (90122, 'door_hook', 0, 6.900, 0, 0.270, 0, 0.7, 0);
-- Protoss Nexus (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610033;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610033, 'World\\Esteria\\Houses\\Nexus.m2', -11.7000, -11.7000, 0.0000, 11.7000, 11.7000, 15.2480);
DELETE FROM `gameobject_template` WHERE `entry` = 9610613;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610613, 5, 3610033, 'Protoss Nexus', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90132;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90132, 'Protoss Nexus', 0, 'StarCraft');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90132;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90132, 'base', 9610613, 0, 0, 0.000, 0, 0, 0), (90132, 'door_hook', 0, 11.700, 0, 0.270, 0, 0.7, 0);
-- Protoss Gateway (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610034;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610034, 'World\\Esteria\\Houses\\Gateway.m2', -10.4915, -10.9000, -1.4281, 10.4915, 10.9000, 16.4260);
DELETE FROM `gameobject_template` WHERE `entry` = 9610614;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610614, 5, 3610034, 'Protoss Gateway', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90142;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90142, 'Protoss Gateway', 0, 'StarCraft');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90142;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90142, 'base', 9610614, 0, 0, 0.000, 0, 0, 0), (90142, 'door_hook', 0, 10.500, 0, 0.270, 0, 0.7, 0);
-- Zerg Hatchery (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610035;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610035, 'World\\Esteria\\Houses\\Hatchery.m2', -12.1410, -12.3000, -5.5924, 12.1410, 12.3000, 14.6733);
DELETE FROM `gameobject_template` WHERE `entry` = 9610615;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610615, 5, 3610035, 'Zerg Hatchery', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90152;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90152, 'Zerg Hatchery', 0, 'StarCraft');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90152;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90152, 'base', 9610615, 0, 0, 0.000, 0, 0, 0), (90152, 'door_hook', 0, 12.100, 0, 0.270, 0, 0.7, 0);
-- Zerg Spawning Pool (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610036;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610036, 'World\\Esteria\\Houses\\SpawningPool.m2', -6.7278, -8.2500, -0.2650, 6.7278, 8.2500, 6.0188);
DELETE FROM `gameobject_template` WHERE `entry` = 9610616;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610616, 5, 3610036, 'Zerg Spawning Pool', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90162;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90162, 'Zerg Spawning Pool', 0, 'StarCraft');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90162;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90162, 'base', 9610616, 0, 0, 0.000, 0, 0, 0), (90162, 'door_hook', 0, 5.200, 0, 0.270, 0, 0.7, 0);
-- Zerg Spire (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610037;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610037, 'World\\Esteria\\Houses\\Spire.m2', -5.2021, -5.5500, -0.6261, 5.2021, 5.5500, 15.7925);
DELETE FROM `gameobject_template` WHERE `entry` = 9610617;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610617, 5, 3610037, 'Zerg Spire', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90172;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90172, 'Zerg Spire', 0, 'StarCraft');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90172;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90172, 'base', 9610617, 0, 0, 0.000, 0, 0, 0), (90172, 'door_hook', 0, 5.300, 0, 0.270, 0, 0.7, 0);
-- Terran Orbital Command (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610038;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610038, 'World\\Esteria\\Houses\\OrbitalCommand.m2', -10.8739, -11.0000, -0.3338, 10.8739, 11.0000, 20.3820);
DELETE FROM `gameobject_template` WHERE `entry` = 9610618;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610618, 5, 3610038, 'Terran Orbital Command', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90182;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90182, 'Terran Orbital Command', 0, 'StarCraft');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90182;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90182, 'base', 9610618, 0, 0, 0.000, 0, 0, 0), (90182, 'door_hook', 0, 4.700, 0, 2.310, 0, 0.7, 0);
-- Terran Planetary Fortress (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610039;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610039, 'World\\Esteria\\Houses\\PlanetaryFortress.m2', -10.8554, -12.5000, -0.3333, 10.8554, 12.5000, 22.4117);
DELETE FROM `gameobject_template` WHERE `entry` = 9610619;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610619, 5, 3610039, 'Terran Planetary Fortress', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90192;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90192, 'Terran Planetary Fortress', 0, 'StarCraft');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90192;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90192, 'base', 9610619, 0, 0, 0.000, 0, 0, 0), (90192, 'door_hook', 0, 4.700, 0, 2.310, 0, 0.7, 0);
-- Terran Engineering Bay (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610040;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610040, 'World\\Esteria\\Houses\\EngineeringBay.m2', -7.5026, -9.2000, -0.1790, 7.5026, 9.2000, 9.6153);
DELETE FROM `gameobject_template` WHERE `entry` = 9610620;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610620, 5, 3610040, 'Terran Engineering Bay', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90202;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90202, 'Terran Engineering Bay', 0, 'StarCraft');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90202;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90202, 'base', 9610620, 0, 0, 0.000, 0, 0, 0), (90202, 'door_hook', 0, 7.500, 0, 0.270, 0, 0.7, 0);
-- Terran Armory (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610041;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610041, 'World\\Esteria\\Houses\\Armory.m2', -6.2998, -6.7000, -0.4773, 6.2998, 6.7000, 9.6647);
DELETE FROM `gameobject_template` WHERE `entry` = 9610621;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610621, 5, 3610041, 'Terran Armory', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90212;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90212, 'Terran Armory', 0, 'StarCraft');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90212;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90212, 'base', 9610621, 0, 0, 0.000, 0, 0, 0), (90212, 'door_hook', 0, 5.100, 0, 0.270, 0, 0.7, 0);
-- Terran Fusion Core (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610042;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610042, 'World\\Esteria\\Houses\\FusionCore.m2', -9.7903, -8.3000, -1.8609, 9.7903, 8.3000, 7.6088);
DELETE FROM `gameobject_template` WHERE `entry` = 9610622;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610622, 5, 3610042, 'Terran Fusion Core', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90222;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90222, 'Terran Fusion Core', 0, 'StarCraft');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90222;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90222, 'base', 9610622, 0, 0, 0.000, 0, 0, 0), (90222, 'door_hook', 0, 9.600, 0, 0.270, 0, 0.7, 0);
-- Terran Ghost Academy (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610043;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610043, 'World\\Esteria\\Houses\\GhostAcademy.m2', -7.2618, -6.7000, -0.0402, 7.2618, 6.7000, 14.2105);
DELETE FROM `gameobject_template` WHERE `entry` = 9610623;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610623, 5, 3610043, 'Terran Ghost Academy', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90232;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90232, 'Terran Ghost Academy', 0, 'StarCraft');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90232;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90232, 'base', 9610623, 0, 0, 0.000, 0, 0, 0), (90232, 'door_hook', 0, 7.250, 0, 0.270, 0, 0.7, 0);
-- Terran Refinery (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610044;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610044, 'World\\Esteria\\Houses\\Refinery.m2', -7.6814, -9.9000, -9.4174, 7.6814, 9.9000, 12.4423);
DELETE FROM `gameobject_template` WHERE `entry` = 9610624;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610624, 5, 3610044, 'Terran Refinery', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90242;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90242, 'Terran Refinery', 0, 'StarCraft');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90242;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90242, 'base', 9610624, 0, 0, 0.000, 0, 0, 0), (90242, 'door_hook', 0, 7.700, 0, 0.270, 0, 0.7, 0);
-- Terran Missile Turret (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610045;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610045, 'World\\Esteria\\Houses\\MissileTurret.m2', -2.6222, -2.8000, -0.0680, 2.6222, 2.8000, 7.5521);
DELETE FROM `gameobject_template` WHERE `entry` = 9610625;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610625, 5, 3610045, 'Terran Missile Turret', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90252;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90252, 'Terran Missile Turret', 0, 'StarCraft');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90252;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90252, 'base', 9610625, 0, 0, 0.000, 0, 0, 0), (90252, 'door_hook', 0, 2.600, 0, 0.270, 0, 0.7, 0);
-- Terran Sensor Tower (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610046;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610046, 'World\\Esteria\\Houses\\SensorTower.m2', -2.5676, -3.0000, -0.0319, 2.5676, 3.0000, 12.8791);
DELETE FROM `gameobject_template` WHERE `entry` = 9610626;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610626, 5, 3610046, 'Terran Sensor Tower', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90262;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90262, 'Terran Sensor Tower', 0, 'StarCraft');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90262;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90262, 'base', 9610626, 0, 0, 0.000, 0, 0, 0), (90262, 'door_hook', 0, 2.450, 0, 0.270, 0, 0.7, 0);
-- Terran Tech Lab (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610047;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610047, 'World\\Esteria\\Houses\\TechLab.m2', -5.2244, -5.9500, -0.0433, 5.2244, 5.9500, 8.2941);
DELETE FROM `gameobject_template` WHERE `entry` = 9610627;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610627, 5, 3610047, 'Terran Tech Lab', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90272;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90272, 'Terran Tech Lab', 0, 'StarCraft');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90272;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90272, 'base', 9610627, 0, 0, 0.000, 0, 0, 0), (90272, 'door_hook', 0, 4.100, 2.65, 0.270, 0, 0.7, 0);
-- Terran Reactor (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610048;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610048, 'World\\Esteria\\Houses\\Reactor.m2', -4.6003, -6.2000, -0.0434, 4.6003, 6.2000, 10.1951);
DELETE FROM `gameobject_template` WHERE `entry` = 9610628;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610628, 5, 3610048, 'Terran Reactor', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90282;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90282, 'Terran Reactor', 0, 'StarCraft');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90282;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90282, 'base', 9610628, 0, 0, 0.000, 0, 0, 0), (90282, 'door_hook', 0, 3.500, 2.4, 0.270, 0, 0.7, 0);
-- Terran Tech Reactor (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610049;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610049, 'World\\Esteria\\Houses\\TechReactor.m2', -5.0274, -5.7500, -0.2913, 5.0274, 5.7500, 7.8318);
DELETE FROM `gameobject_template` WHERE `entry` = 9610629;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610629, 5, 3610049, 'Terran Tech Reactor', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90292;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90292, 'Terran Tech Reactor', 0, 'StarCraft');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90292;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90292, 'base', 9610629, 0, 0, 0.000, 0, 0, 0), (90292, 'door_hook', 0, 2.600, 1.55, 0.270, 0, 0.7, 0);
-- Terran Merc Compound (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610050;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610050, 'World\\Esteria\\Houses\\MercCompound.m2', -8.0379, -8.0000, -1.7977, 8.0379, 8.0000, 10.1556);
DELETE FROM `gameobject_template` WHERE `entry` = 9610630;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610630, 5, 3610050, 'Terran Merc Compound', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90302;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90302, 'Terran Merc Compound', 0, 'StarCraft');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90302;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90302, 'base', 9610630, 0, 0, 0.000, 0, 0, 0), (90302, 'door_hook', 0, 8.100, 0, 0.270, 0, 0.7, 0);
-- Terran Science Facility (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610051;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610051, 'World\\Esteria\\Houses\\ScienceFacility.m2', -8.3622, -8.5000, -0.0552, 8.3622, 8.5000, 16.6719);
DELETE FROM `gameobject_template` WHERE `entry` = 9610631;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610631, 5, 3610051, 'Terran Science Facility', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90312;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90312, 'Terran Science Facility', 0, 'StarCraft');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90312;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90312, 'base', 9610631, 0, 0, 0.000, 0, 0, 0), (90312, 'door_hook', 0, 8.300, 0, 0.270, 0, 0.7, 0);
-- Terran Hive Mind Emulator (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610052;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610052, 'World\\Esteria\\Houses\\HiveMindEmulator.m2', -4.0834, -4.9000, -0.0872, 4.0834, 4.9000, 18.3073);
DELETE FROM `gameobject_template` WHERE `entry` = 9610632;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610632, 5, 3610052, 'Terran Hive Mind Emulator', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90322;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90322, 'Terran Hive Mind Emulator', 0, 'StarCraft');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90322;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90322, 'base', 9610632, 0, 0, 0.000, 0, 0, 0), (90322, 'door_hook', 0, 4.100, 0, 0.270, 0, 0.7, 0);
-- Terran Perdition Turret (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610053;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610053, 'World\\Esteria\\Houses\\PerditionTurret.m2', -3.3130, -3.6500, 0.0032, 3.3130, 3.6500, 7.2431);
DELETE FROM `gameobject_template` WHERE `entry` = 9610633;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610633, 5, 3610053, 'Terran Perdition Turret', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90332;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90332, 'Terran Perdition Turret', 0, 'StarCraft');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90332;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90332, 'base', 9610633, 0, 0, 0.000, 0, 0, 0), (90332, 'door_hook', 0, 2.650, 0, 0.270, 0, 0.7, 0);
-- Terran Auto-Turret (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610054;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610054, 'World\\Esteria\\Houses\\AutoTurret.m2', -3.2000, -3.2000, -0.0074, 3.2000, 3.2000, 4.9307);
DELETE FROM `gameobject_template` WHERE `entry` = 9610634;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610634, 5, 3610054, 'Terran Auto-Turret', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90342;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90342, 'Terran Auto-Turret', 0, 'StarCraft');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90342;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90342, 'base', 9610634, 0, 0, 0.000, 0, 0, 0), (90342, 'door_hook', 0, 3.200, 0, 0.270, 0, 0.7, 0);
-- Rustic Cottage Farm (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610055;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610055, 'World\\Esteria\\Houses\\RusticCottageFarm.m2', -24.7979, -24.0000, 0.0000, 24.7979, 24.0000, 22.7523);
DELETE FROM `gameobject_template` WHERE `entry` = 9610635;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610635, 5, 3610055, 'Rustic Cottage Farm', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90352;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90352, 'Rustic Cottage Farm', 0, 'Floating');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90352;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90352, 'base', 9610635, 0, 0, -6.780, 0, 0, 0), (90352, 'door_hook', 0, -7.600, -5.7, 0.760, 0, 0.7, 0);
-- Lunar Sanctuary (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610056;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610056, 'World\\Esteria\\Houses\\LunarSanctuary.m2', -22.8187, -24.0000, 0.0000, 22.8187, 24.0000, 27.0084);
DELETE FROM `gameobject_template` WHERE `entry` = 9610636;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610636, 5, 3610056, 'Lunar Sanctuary', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90362;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90362, 'Lunar Sanctuary', 0, 'Floating');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90362;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90362, 'base', 9610636, 0, 0, -9.040, 0, 0, 0), (90362, 'door_hook', 0, -5.500, -2.1, 0.810, 0, 0.7, 0);
-- Alliance Floating Manor (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610057;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610057, 'World\\Esteria\\Houses\\AllianceFloatingManor.m2', -24.0031, -24.0000, 0.0000, 24.0031, 24.0000, 28.6766);
DELETE FROM `gameobject_template` WHERE `entry` = 9610637;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610637, 5, 3610057, 'Alliance Floating Manor', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90372;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90372, 'Alliance Floating Manor', 0, 'Floating');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90372;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90372, 'base', 9610637, 0, 0, -10.760, 0, 0, 0), (90372, 'door_hook', 0, -6.700, -0.5, 1.140, 0, 0.7, 0);
-- Floating Island Estate (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610058;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610058, 'World\\Esteria\\Houses\\FloatingIslandEstate.m2', -20.2157, -24.0000, 0.0000, 20.2157, 24.0000, 37.4142);
DELETE FROM `gameobject_template` WHERE `entry` = 9610638;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610638, 5, 3610058, 'Floating Island Estate', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90382;
INSERT INTO `housing_exterior_style` (`style`, `name`, `foundation`, `category`) VALUES (90382, 'Floating Island Estate', 0, 'Floating');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90382;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90382, 'base', 9610638, 0, 0, -17.600, 0, 0, 0), (90382, 'door_hook', 0, -6.500, -3.7, 1.000, 0, 0.7, 0);
