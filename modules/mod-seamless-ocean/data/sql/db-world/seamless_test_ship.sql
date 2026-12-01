-- Seamless Test Ship (9610000): Alliance Steam Tank (27587) driving (vehicle 56, 4 seats) with the Vrykul longboat
-- model. The module adds water walking so it drives on the sea surface. Click to board (spellclick 46598).
DROP TEMPORARY TABLE IF EXISTS `seamless_ship_tmp`;
CREATE TEMPORARY TABLE `seamless_ship_tmp` AS SELECT * FROM `creature_template` WHERE `entry` = 27587;
UPDATE `seamless_ship_tmp` SET `entry` = 9610000, `name` = 'Seamless Test Ship', `subname` = NULL, `faction` = 35,
    `AIName` = '', `ScriptName` = '', `lootid` = 0, `gossip_menu_id` = 0, `VerifiedBuild` = 0;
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
