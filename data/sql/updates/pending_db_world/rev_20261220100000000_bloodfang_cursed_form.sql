-- Cursed Form uses the Bloodfang Worgen look (retail display 36772) instead of the plain Shadowfang worgen.
-- Client half: tools/bloodfang_form.py.
DELETE FROM `creaturedisplayinfoextra_dbc` WHERE `ID` = 24245;
INSERT INTO `creaturedisplayinfoextra_dbc` (`ID`, `DisplayRaceID`, `DisplaySexID`, `SkinID`, `FaceID`, `HairStyleID`, `HairColorID`, `FacialHairID`, `BakeName`) VALUES
(24245, 12, 0, 3, 2, 1, 0, 9, 'BloodfangWorgen.blp');

DELETE FROM `creaturedisplayinfo_dbc` WHERE `ID` = 36772;
INSERT INTO `creaturedisplayinfo_dbc` (`ID`, `ModelID`, `ExtendedDisplayInfoID`, `CreatureModelScale`, `CreatureModelAlpha`, `BloodLevel`) VALUES
(36772, 3141, 24245, 1, 255, 3);

DELETE FROM `creature_model_info` WHERE `DisplayID` = 36772;
INSERT INTO `creature_model_info` (`DisplayID`, `BoundingRadius`, `CombatReach`, `Gender`, `DisplayID_Other_Gender`) VALUES
(36772, 0.389, 1.5, 0, 0);

-- The creature the transform spells name. It is never spawned; only its model is used.
DELETE FROM `creature_template` WHERE `entry` = 56332;
INSERT INTO `creature_template` (`entry`, `name`, `minlevel`, `maxlevel`, `faction`, `unit_class`, `type`) VALUES
(56332, 'Bloodfang Worgen', 80, 80, 35, 1, 7);

DELETE FROM `creature_template_model` WHERE `CreatureID` = 56332;
INSERT INTO `creature_template_model` (`CreatureID`, `Idx`, `CreatureDisplayID`, `DisplayScale`, `Probability`) VALUES
(56332, 0, 36772, 1, 1);

-- Blood Curse (through its helper 563124), Running Wild and Eternal Curse.
UPDATE `spell_dbc` SET `EffectMiscValue_1` = 56332 WHERE `ID` = 563124 AND `EffectAura_1` = 56;
UPDATE `spell_dbc` SET `EffectMiscValue_2` = 56332 WHERE `ID` = 800175 AND `EffectAura_2` = 56;
UPDATE `spell_dbc` SET `EffectMiscValue_3` = 56332 WHERE `ID` = 800157 AND `EffectAura_3` = 56;

-- Accursed Form pointed at a transform that does not exist (562722), so it changed nothing.
DELETE FROM `spell_linked_spell` WHERE `spell_trigger` = 562572 AND `spell_effect` IN (562722, 563124);
INSERT INTO `spell_linked_spell` (`spell_trigger`, `spell_effect`, `type`, `comment`) VALUES
(562572, 563124, 2, 'CoA Accursed Form - worgen transform helper');
