-- The Curator: salvage and the museum, taken off the item upgrade NPC (npc_esteria_curator in mod-item-upgrade).
-- A Darkfallen dressed and placed with the Dev Menu in Stormwind, the Dalaran bank and the Orgrimmar auction house;
-- this keeps that look and those places.
DELETE FROM `creature_template` WHERE `entry` = 9980002;
INSERT INTO `creature_template` (`entry`, `name`, `subname`, `IconName`, `gossip_menu_id`, `minlevel`, `maxlevel`, `exp`, `faction`, `npcflag`, `speed_walk`, `speed_run`, `speed_swim`, `speed_flight`, `detection_range`, `BaseAttackTime`, `RangeAttackTime`, `unit_class`, `unit_flags`, `unit_flags2`, `type`, `HealthModifier`, `movementId`, `flags_extra`, `ScriptName`, `VerifiedBuild`) VALUES
(9980002, 'Curator', 'Salvage & Museum', NULL, 0, 75, 75, 2, 35, 1, 1, 1.42857, 1, 1, 18, 2000, 2000, 1, 32768, 2064, 7, 1.5, 144, 2, 'npc_esteria_curator', 12340);

DELETE FROM `creature_template_model` WHERE `CreatureID` = 9980002;
INSERT INTO `creature_template_model` (`CreatureID`, `Idx`, `CreatureDisplayID`, `DisplayScale`, `Probability`) VALUES
(9980002, 0, 60028, 1, 1);

DELETE FROM `creature` WHERE `id` = 9980002;
INSERT INTO `creature` (`guid`, `id`, `map`, `spawnMask`, `phaseMask`, `equipment_id`, `position_x`, `position_y`, `position_z`, `orientation`, `spawntimesecs`, `curhealth`) VALUES
(13300240, 9980002, 0, 1, 1, 0, -8801.65, 668.784, 96.2017, 4.05459, 300, 15953),
(13300243, 9980002, 571, 1, 1, 1, 5974.97, 594.907, 650.627, 1.94161, 300, 15953),
(13300244, 9980002, 1, 1, 1, 1, 1662.1, -4449.23, 19.5283, 6.12451, 300, 15953);

-- The Dev Menu module makes this table itself on its first start.
CREATE TABLE IF NOT EXISTS `coa_npc_outfit` (
  `entry` int unsigned NOT NULL,
  `outfit` varchar(600) NOT NULL,
  `comment` varchar(100) NOT NULL DEFAULT '',
  PRIMARY KEY (`entry`)
) ENGINE=InnoDB COMMENT='Dev Menu: player-race NPC looks';
DELETE FROM `coa_npc_outfit` WHERE `entry` = 9980002;
INSERT INTO `coa_npc_outfit` (`entry`, `outfit`, `comment`) VALUES
(9980002, '43,0,6,2,1,1,1,0,16953,0,16958,16952,16954,16957,0,16956,0,0,0,0,0', 'Curator');
