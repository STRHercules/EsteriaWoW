-- Pirate versions inherit the NPC AI and faction, never the player vehicle or seats.
CREATE TEMPORARY TABLE `pirate_roster_tmp` AS SELECT * FROM `creature_template` WHERE `entry` = 9610050;
UPDATE `pirate_roster_tmp` SET `entry` = 9610052, `name` = 'Bilgewater Runner', `speed_swim` = 5.3, `speed_run` = 3.55;
REPLACE INTO `creature_template` SELECT * FROM `pirate_roster_tmp`;
UPDATE `pirate_roster_tmp` SET `entry` = 9610053, `name` = 'Duskwake Cutter', `speed_swim` = 5.5, `speed_run` = 3.7;
REPLACE INTO `creature_template` SELECT * FROM `pirate_roster_tmp`;
UPDATE `pirate_roster_tmp` SET `entry` = 9610054, `name` = 'Saltfang Barge', `speed_swim` = 3.65, `speed_run` = 2.5;
REPLACE INTO `creature_template` SELECT * FROM `pirate_roster_tmp`;
UPDATE `pirate_roster_tmp` SET `entry` = 9610055, `name` = 'Dreadwake Frigate', `speed_swim` = 4.55, `speed_run` = 3.1;
REPLACE INTO `creature_template` SELECT * FROM `pirate_roster_tmp`;
UPDATE `pirate_roster_tmp` SET `entry` = 9610056, `name` = 'Redwake Privateer', `speed_swim` = 4.9, `speed_run` = 3.3;
REPLACE INTO `creature_template` SELECT * FROM `pirate_roster_tmp`;
UPDATE `pirate_roster_tmp` SET `entry` = 9610057, `name` = 'Blackiron Ironclad', `speed_swim` = 3.6, `speed_run` = 2.45;
REPLACE INTO `creature_template` SELECT * FROM `pirate_roster_tmp`;
DROP TEMPORARY TABLE `pirate_roster_tmp`;
REPLACE INTO `creature_template_model` (`CreatureID`, `Idx`, `CreatureDisplayID`, `DisplayScale`, `Probability`, `VerifiedBuild`)
SELECT 9610052, 0, `CreatureDisplayID`, `DisplayScale`, 1, 0 FROM `creature_template_model` WHERE `CreatureID` = 9610068 AND `Idx` = 0
UNION ALL SELECT 9610053, 0, `CreatureDisplayID`, `DisplayScale`, 1, 0 FROM `creature_template_model` WHERE `CreatureID` = 9610010 AND `Idx` = 0
UNION ALL SELECT 9610054, 0, `CreatureDisplayID`, `DisplayScale`, 1, 0 FROM `creature_template_model` WHERE `CreatureID` = 9610067 AND `Idx` = 0
UNION ALL SELECT 9610055, 0, `CreatureDisplayID`, `DisplayScale`, 1, 0 FROM `creature_template_model` WHERE `CreatureID` = 9610008 AND `Idx` = 0
UNION ALL SELECT 9610056, 0, `CreatureDisplayID`, `DisplayScale`, 1, 0 FROM `creature_template_model` WHERE `CreatureID` = 9610011 AND `Idx` = 0
UNION ALL SELECT 9610057, 0, `CreatureDisplayID`, `DisplayScale`, 1, 0 FROM `creature_template_model` WHERE `CreatureID` = 9610007 AND `Idx` = 0;
UPDATE `spell_dbc` SET `Description_Lang_enUS` = 'Fire a built-in hull gun at your target. Ships without hull guns use the nearest unmanned cannon.' WHERE `ID` = 962010;
UPDATE `spell_dbc` SET `Description_Lang_enUS` = 'Fire built-in guns and unmanned cannons at targets off either side within 100 yards.' WHERE `ID` = 962011;
