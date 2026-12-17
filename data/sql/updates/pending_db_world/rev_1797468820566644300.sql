UPDATE `creature_template` SET `name` = 'Vrykul Ghostship' WHERE `entry` = 9610066;
UPDATE `spell_dbc` SET `Name_Lang_enUS` = 'Aimed Cannon', `Description_Lang_enUS` = 'Order an unmanned cannon to fire at your target.', `Speed` = 0, `SpellVisualID_1` = 0 WHERE `ID` = 962010;
UPDATE `spell_dbc` SET `SpellVisualID_1` = 962020 WHERE `ID` IN (962012, 962017, 962018, 962020);
DELETE FROM `spellvisual_dbc` WHERE `ID` = 962020;
INSERT INTO `spellvisual_dbc` (`ID`, `CastKit`, `ImpactKit`, `HasMissile`, `MissileModel`, `MissileDestinationAttachment`, `MissileAttachment`, `MissileMotion`) VALUES (962020, 13651, 13649, 1, 5073, 2, 20, 2644);
