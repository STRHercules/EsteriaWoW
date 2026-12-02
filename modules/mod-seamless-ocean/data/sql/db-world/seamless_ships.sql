-- Player ships (SeamlessOcean.cpp Hulls): hull vehicles, the Shipwright and the Ship's Whistle.
-- Apply after seamless_ship_vehicles.sql, seamless_test_ship.sql (the hulls copy creature 9610000) and
-- seamless_ship_spells.sql. A water-walking ship moves at its run speed: speed_run x 7 yd/s (measured in game,
-- 2026-12-02). speed_swim (x 4.72 yd/s) is set to the same yd/s in case a hull ever swims. Rowboats ~12 yd/s,
-- canoe and longboats ~16, frigates ~28 (mounts: 14 at 100%, 20 at 310% ground).

DELETE FROM `creature_template` WHERE `entry` BETWEEN 9610001 AND 9610008;
DROP TEMPORARY TABLE IF EXISTS `seamless_hull_tmp`;
CREATE TEMPORARY TABLE `seamless_hull_tmp` AS SELECT * FROM `creature_template` WHERE `entry` = 9610000;
UPDATE `seamless_hull_tmp` SET `entry` = 9610001, `name` = 'Stormwind Rowboat', `VehicleId` = 914601,
    `speed_swim` = 2.5, `speed_run` = 1.7;
INSERT INTO `creature_template` SELECT * FROM `seamless_hull_tmp`;
UPDATE `seamless_hull_tmp` SET `entry` = 9610002, `name` = 'Silvermoon Rowboat', `VehicleId` = 914602;
INSERT INTO `creature_template` SELECT * FROM `seamless_hull_tmp`;
UPDATE `seamless_hull_tmp` SET `entry` = 9610003, `name` = 'Darnassian Skiff', `VehicleId` = 914603;
INSERT INTO `creature_template` SELECT * FROM `seamless_hull_tmp`;
UPDATE `seamless_hull_tmp` SET `entry` = 9610004, `name` = 'Vrykul Longboat', `VehicleId` = 914604,
    `speed_swim` = 3.4, `speed_run` = 2.3;
INSERT INTO `creature_template` SELECT * FROM `seamless_hull_tmp`;
UPDATE `seamless_hull_tmp` SET `entry` = 9610005, `name` = 'Vrykul Raider';
INSERT INTO `creature_template` SELECT * FROM `seamless_hull_tmp`;
UPDATE `seamless_hull_tmp` SET `entry` = 9610006, `name` = 'Tauren Canoe', `VehicleId` = 914605;
INSERT INTO `creature_template` SELECT * FROM `seamless_hull_tmp`;
UPDATE `seamless_hull_tmp` SET `entry` = 9610007, `name` = 'Alliance Icebreaker', `VehicleId` = 914606,
    `speed_swim` = 6, `speed_run` = 4;
INSERT INTO `creature_template` SELECT * FROM `seamless_hull_tmp`;
UPDATE `seamless_hull_tmp` SET `entry` = 9610008, `name` = 'Forsaken Frigate', `VehicleId` = 914607;
INSERT INTO `creature_template` SELECT * FROM `seamless_hull_tmp`;
DROP TEMPORARY TABLE `seamless_hull_tmp`;

DELETE FROM `creature_template_model` WHERE `CreatureID` BETWEEN 9610001 AND 9610008;
INSERT INTO `creature_template_model` (`CreatureID`, `Idx`, `CreatureDisplayID`, `DisplayScale`, `Probability`,
    `VerifiedBuild`) VALUES
(9610001, 0, 30846, 1, 1, 0),
(9610002, 0, 30852, 1, 1, 0),
(9610003, 0, 30874, 1, 1, 0),
(9610004, 0, 23278, 1, 1, 0),
(9610005, 0, 24946, 1, 1, 0),
(9610006, 0, 21602, 1, 1, 0),
(9610007, 0, 29766, 1, 1, 0),
(9610008, 0, 29771, 1, 1, 0);

-- Others board a ship by clicking it (the next free seat); the owner always holds the helm.
DELETE FROM `npc_spellclick_spells` WHERE `npc_entry` BETWEEN 9610001 AND 9610008;
INSERT INTO `npc_spellclick_spells` (`npc_entry`, `spell_id`, `cast_flags`, `user_type`) VALUES
(9610001, 46598, 1, 1),
(9610002, 46598, 1, 1),
(9610003, 46598, 1, 1),
(9610004, 46598, 1, 1),
(9610005, 46598, 1, 1),
(9610006, 46598, 1, 1),
(9610007, 46598, 1, 1),
(9610008, 46598, 1, 1);

-- Helm action bar: Full Sail, Half Sail, Furl Sails (seamless_ship_spells.sql).
DELETE FROM `creature_template_spell` WHERE `CreatureID` BETWEEN 9610000 AND 9610008;
INSERT INTO `creature_template_spell` (`CreatureID`, `Index`, `Spell`, `VerifiedBuild`) VALUES
(9610000, 0, 962003, 0), (9610000, 1, 962002, 0), (9610000, 2, 962001, 0),
(9610001, 0, 962003, 0), (9610001, 1, 962002, 0), (9610001, 2, 962001, 0),
(9610002, 0, 962003, 0), (9610002, 1, 962002, 0), (9610002, 2, 962001, 0),
(9610003, 0, 962003, 0), (9610003, 1, 962002, 0), (9610003, 2, 962001, 0),
(9610004, 0, 962003, 0), (9610004, 1, 962002, 0), (9610004, 2, 962001, 0),
(9610005, 0, 962003, 0), (9610005, 1, 962002, 0), (9610005, 2, 962001, 0),
(9610006, 0, 962003, 0), (9610006, 1, 962002, 0), (9610006, 2, 962001, 0),
(9610007, 0, 962003, 0), (9610007, 1, 962002, 0), (9610007, 2, 962001, 0),
(9610008, 0, 962003, 0), (9610008, 1, 962002, 0), (9610008, 2, 962001, 0);

-- Shipwright (a copy of dockmaster Leesha Tannerby, 26548), gossip in npc_seamless_shipwright.
DELETE FROM `creature_template` WHERE `entry` = 9610100;
DROP TEMPORARY TABLE IF EXISTS `seamless_shipwright_tmp`;
CREATE TEMPORARY TABLE `seamless_shipwright_tmp` AS SELECT * FROM `creature_template` WHERE `entry` = 26548;
UPDATE `seamless_shipwright_tmp` SET `entry` = 9610100, `name` = 'Shipwright', `subname` = 'Ships & Whistles',
    `npcflag` = 1, `gossip_menu_id` = 0, `faction` = 35, `AIName` = '', `ScriptName` = 'npc_seamless_shipwright',
    `VerifiedBuild` = 0;
INSERT INTO `creature_template` SELECT * FROM `seamless_shipwright_tmp`;
DROP TEMPORARY TABLE `seamless_shipwright_tmp`;

DELETE FROM `creature_template_model` WHERE `CreatureID` = 9610100;
INSERT INTO `creature_template_model` (`CreatureID`, `Idx`, `CreatureDisplayID`, `DisplayScale`, `Probability`,
    `VerifiedBuild`)
SELECT 9610100, `Idx`, `CreatureDisplayID`, `DisplayScale`, `Probability`, 0 FROM `creature_template_model`
WHERE `CreatureID` = 26548;

DELETE FROM `npc_text` WHERE `ID` = 9610100;
INSERT INTO `npc_text` (`ID`, `text0_0`, `text0_1`, `Probability0`) VALUES
(9610100,
 'Pick a hull and pay the yard. Then blow your whistle in deep water or on a dock and she''ll come to you.',
 'Pick a hull and pay the yard. Then blow your whistle in deep water or on a dock and she''ll come to you.', 1);

-- Beside the dockmasters of Stormwind Harbor, Booty Bay, Ratchet, Valiance Keep and Vengeance Landing.
DELETE FROM `creature` WHERE `guid` BETWEEN 9610100 AND 9610109;
INSERT INTO `creature` (`guid`, `id`, `map`, `spawnMask`, `phaseMask`, `position_x`, `position_y`, `position_z`,
    `orientation`, `spawntimesecs`) VALUES
(9610100, 9610100, 0, 1, 1, -8300.2, 1399.9, 5.3, 5.36, 300),
(9610101, 9610100, 0, 1, 1, -14302.4, 515.4, 9.0, 4.17, 300),
(9610102, 9610100, 1, 1, 1, -987.6, -3798.7, 5.2, 4.0, 300),
(9610103, 9610100, 571, 1, 1, 2238.0, 5129.3, 5.4, 1.57, 300),
(9610104, 9610100, 571, 1, 1, 596.5, -5104.7, 5.3, 1.71, 300);

-- Ship's Whistle (a copy of Huffer's Whistle, 31350): item_seamless_ship_whistle summons or dismisses the ship.
DELETE FROM `item_template` WHERE `entry` = 961050;
DROP TEMPORARY TABLE IF EXISTS `seamless_whistle_tmp`;
CREATE TEMPORARY TABLE `seamless_whistle_tmp` AS SELECT * FROM `item_template` WHERE `entry` = 31350;
UPDATE `seamless_whistle_tmp` SET `entry` = 961050, `class` = 15, `subclass` = 0, `name` = 'Ship''s Whistle',
    `bonding` = 1, `spellid_1` = 962004, `spellcharges_1` = 0, `spellcooldown_1` = -1,
    `description` = 'Calls your ship to you in deep water or at a dock. Use again to send it away.',
    `ScriptName` = 'item_seamless_ship_whistle', `VerifiedBuild` = 0;
INSERT INTO `item_template` SELECT * FROM `seamless_whistle_tmp`;
DROP TEMPORARY TABLE `seamless_whistle_tmp`;
