-- GLB house styles (wowdecomp Tools/ArcadeProp/build.py, folder Houses): display rows, gameobjects, exterior styles/pieces.
-- Re-apply after housing_world.sql, which clears housing_exterior_style/piece.
-- Blue Hearth Inn (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610021;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610021, 'World\\Esteria\\Houses\\BlueHearthInn.m2', -6.7374, -11.0000, 0.0000, 6.7374, 11.0000, 11.9922);
DELETE FROM `gameobject_template` WHERE `entry` = 9610601;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610601, 5, 3610021, 'Blue Hearth Inn', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90012;
INSERT INTO `housing_exterior_style` (`style`, `name`) VALUES (90012, 'Blue Hearth Inn');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90012;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90012, 'base', 9610601, 0, 0, 0.000, 0, 0, 0), (90012, 'door_hook', 0, 4.410, 0, 1.090, 0, 0.7, 0);
-- Lionheart Manor (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610022;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610022, 'World\\Esteria\\Houses\\LionheartManor.m2', -8.4016, -12.0000, 0.0000, 8.4016, 12.0000, 19.5711);
DELETE FROM `gameobject_template` WHERE `entry` = 9610602;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610602, 5, 3610022, 'Lionheart Manor', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90022;
INSERT INTO `housing_exterior_style` (`style`, `name`) VALUES (90022, 'Lionheart Manor');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90022;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90022, 'base', 9610602, 0, 0, 0.000, 0, 0, 0), (90022, 'door_hook', 0, 1.150, 0, 2.370, 0, 0.7, 0);
-- Lioncrest Manor (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610023;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610023, 'World\\Esteria\\Houses\\LioncrestManor.m2', -8.8765, -11.0000, 0.0000, 8.8765, 11.0000, 20.1968);
DELETE FROM `gameobject_template` WHERE `entry` = 9610603;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610603, 5, 3610023, 'Lioncrest Manor', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90032;
INSERT INTO `housing_exterior_style` (`style`, `name`) VALUES (90032, 'Lioncrest Manor');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90032;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90032, 'base', 9610603, 0, 0, 0.000, 0, 0, 0), (90032, 'door_hook', 0, 4.090, 0, 2.000, 0, 0.7, 0);
-- Lioncrest Inn (Apartments) (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610024;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610024, 'World\\Esteria\\Houses\\LioncrestInn.m2', -5.8348, -10.1652, 0.0000, 5.8348, 10.1652, 26.0000);
DELETE FROM `gameobject_template` WHERE `entry` = 9610604;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610604, 5, 3610024, 'Lioncrest Inn (Apartments)', '', 1, '');
DELETE FROM `housing_exterior_style` WHERE `style` = 90042;
INSERT INTO `housing_exterior_style` (`style`, `name`) VALUES (90042, 'Lioncrest Inn (Apartments)');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90042;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90042, 'base', 9610604, 0, 0, 0.000, 0, 0, 0), (90042, 'door_hook', 0, 2.740, 0, 1.280, 0, 0.7, 0);
-- Runic Clockwork Seal (Vault) (wowdecomp Tools/ArcadeProp/build.py)
DELETE FROM `gameobjectdisplayinfo_dbc` WHERE `ID` = 3610025;
INSERT INTO `gameobjectdisplayinfo_dbc` (`ID`, `ModelName`, `GeoBoxMinX`, `GeoBoxMinY`, `GeoBoxMinZ`, `GeoBoxMaxX`, `GeoBoxMaxY`, `GeoBoxMaxZ`) VALUES (3610025, 'World\\Esteria\\Houses\\RunicClockworkSeal.m2', -3.9462, -4.0000, 0.0000, 3.9462, 4.0000, 1.2415);
DELETE FROM `gameobject_template` WHERE `entry` = 9610605;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`) VALUES (9610605, 10, 3610025, 'Runic Clockwork Seal (Vault)', '', 1, 'go_esteria_housing_front_door');
DELETE FROM `housing_exterior_style` WHERE `style` = 90052;
INSERT INTO `housing_exterior_style` (`style`, `name`) VALUES (90052, 'Runic Clockwork Seal (Vault)');
DELETE FROM `housing_exterior_piece` WHERE `style` = 90052;
INSERT INTO `housing_exterior_piece` (`style`, `role`, `gameobject_entry`, `pos_x`, `pos_y`, `pos_z`, `rot_deg`, `mat_x`, `mat_z`) VALUES (90052, 'base', 9610605, 0, 0, -1.000, 0, 0, 0), (90052, 'door_hook', 0, 0.000, 0, 0, 0, 0, 0);
