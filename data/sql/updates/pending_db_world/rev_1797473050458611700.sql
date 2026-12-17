-- Mounted ship shots use raw model attachments without the dungeon gunship's random drift.
UPDATE `spellvisual_dbc` SET `Flags` = `Flags` | 512, `MissileDestinationAttachment` = 19, `MissileMotion` = 0 WHERE `ID` = 962020;
