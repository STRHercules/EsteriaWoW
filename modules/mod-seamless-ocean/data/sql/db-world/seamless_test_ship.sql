-- Seamless Test Ship (9610000): a copy of Alliance Steam Tank (27587) on vehicle 914600 (steam tank controls,
-- longboat seats; seamless_test_ship_vehicle.sql, apply that first) with the Vrykul longboat model. The client swims
-- it at the surface, so speed_swim sets its speed (x 4.72 yd/s: 30 = ~142 yd/s, about 11 minutes for Stormwind ->
-- Durotar -> Northrend -> Stormwind). Click to board (spellclick 46598).
DROP TEMPORARY TABLE IF EXISTS `seamless_ship_tmp`;
CREATE TEMPORARY TABLE `seamless_ship_tmp` AS SELECT * FROM `creature_template` WHERE `entry` = 27587;
UPDATE `seamless_ship_tmp` SET `entry` = 9610000, `name` = 'Seamless Test Ship', `subname` = NULL, `faction` = 35,
    `AIName` = '', `ScriptName` = '', `lootid` = 0, `gossip_menu_id` = 0, `VerifiedBuild` = 0, `VehicleId` = 914600,
    `speed_swim` = 30;
DELETE FROM `creature_template` WHERE `entry` = 9610000;
INSERT INTO `creature_template` SELECT * FROM `seamless_ship_tmp`;
DROP TEMPORARY TABLE `seamless_ship_tmp`;

DELETE FROM `creature_template_model` WHERE `CreatureID` = 9610000;
INSERT INTO `creature_template_model` (`CreatureID`, `Idx`, `CreatureDisplayID`, `DisplayScale`, `Probability`,
    `VerifiedBuild`) VALUES
(9610000, 0, 23278, 1, 1, 0);

DELETE FROM `npc_spellclick_spells` WHERE `npc_entry` = 9610000;
INSERT INTO `npc_spellclick_spells` (`npc_entry`, `spell_id`, `cast_flags`, `user_type`) VALUES
(9610000, 46598, 1, 1);
