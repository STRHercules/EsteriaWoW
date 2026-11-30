-- The capture orb thrown by /bm throw and by right-clicking a ball item (src/BattlemonMgr.cpp ThrowOverworld).
-- Its own template, with no script: summoned from the overworld Pokemon template (60000) it was given a Pokemon's look
-- by npc_battlemon_overworld. Entry 60001 must match BattlemonOverworldIds::CaptureOrbEntry; display 311000 is the orb
-- model (BattlemonOverworldIds::CaptureOrbDisplay, installed by tools/build_capture_orb.py). Not selectable, not
-- attackable, civilian. Safe to run as many times as you like.

DELETE FROM `creature_template` WHERE `entry` = 60001;
INSERT INTO `creature_template` (`entry`, `name`, `subname`, `minlevel`, `maxlevel`, `faction`, `npcflag`,
  `speed_walk`, `speed_run`, `rank`, `unit_class`, `unit_flags`, `type`, `flags_extra`, `AIName`,
  `ScriptName`, `VerifiedBuild`)
VALUES (60001, 'Capture Orb', '', 1, 1, 35, 0, 1, 2.57143, 0, 1, 33554434, 10, 2, '', '', 12340);

DELETE FROM `creature_template_model` WHERE `CreatureID` = 60001;
INSERT INTO `creature_template_model` (`CreatureID`, `Idx`, `CreatureDisplayID`, `DisplayScale`, `Probability`,
  `VerifiedBuild`)
VALUES (60001, 0, 311000, 1, 1, 12340);

DELETE FROM `creature_model_info` WHERE `DisplayID` = 311000;
INSERT INTO `creature_model_info` (`DisplayID`, `BoundingRadius`, `CombatReach`, `Gender`, `DisplayID_Other_Gender`,
  `VerifiedBuild`)
VALUES (311000, 0.225, 0.225, 2, 0, 12340);
