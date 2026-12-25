-- Class quests are open to every Hero, but ten still needed a priest, mage, warlock or rogue spell to finish.
-- Each gets a second way through; the original way still works. Quest text is English only.

-- 9489 Cleansing the Scar: any helpful spell (or a bandage) on a ranger counts, not only Power Word: Fortitude.
DELETE FROM `smart_scripts` WHERE `entryorguid` = 15938 AND `source_type` = 0 AND `id` BETWEEN 3 AND 10;
INSERT INTO `smart_scripts` (`entryorguid`, `source_type`, `id`, `event_type`, `event_flags`, `action_type`, `action_param1`, `target_type`, `comment`) VALUES
(15938, 0, 3, 8, 512, 33, 15938, 7, 'Eversong Ranger - On Any Spellhit - Quest Credit ''Cleansing the Scar''');

-- 9586 Help Tavara: any healing counts, not only Lesser Heal, Renew or Gift of the Naaru.
DELETE FROM `smart_scripts` WHERE `entryorguid` = 17551 AND `source_type` = 0 AND `id` BETWEEN 0 AND 3;
INSERT INTO `smart_scripts` (`entryorguid`, `source_type`, `id`, `event_type`, `event_flags`, `event_param1`, `event_param2`, `action_type`, `action_param1`, `target_type`, `comment`) VALUES
(17551, 0, 0, 53, 512, 0, 10000000, 33, 17551, 7, 'Tavara - On Receive Heal - Quest Credit ''Help Tavara''');

-- 9364 Fragmented Magic: a Spitelash killed by someone on the quest leaves two clones, as many as Polymorph makes.
DELETE FROM `smart_scripts` WHERE `entryorguid` IN (6190, 6193, 6194, 6195, 6196, 7885, 7886) AND `source_type` = 0 AND `id` IN (20, 21);
INSERT INTO `smart_scripts` (`entryorguid`, `source_type`, `id`, `event_type`, `action_type`, `action_param1`, `action_param2`, `action_param3`, `target_type`, `target_x`, `comment`)
SELECT `entry`, 0, 20, 6, 12, 16479, 3, 30000, 1, 1, CONCAT(`name`, ' - On Death - Summon Polymorph Clone (Fragmented Magic)') FROM `creature_template` WHERE `entry` IN (6190, 6193, 6194, 6195, 6196, 7885, 7886)
UNION ALL
SELECT `entry`, 0, 21, 6, 12, 16479, 3, 30000, 1, -1, CONCAT(`name`, ' - On Death - Summon Polymorph Clone (Fragmented Magic)') FROM `creature_template` WHERE `entry` IN (6190, 6193, 6194, 6195, 6196, 7885, 7886);
DELETE FROM `conditions` WHERE `SourceTypeOrReferenceId` = 22 AND `SourceGroup` IN (21, 22) AND `SourceEntry` IN (6190, 6193, 6194, 6195, 6196, 7885, 7886) AND `SourceId` = 0;
INSERT INTO `conditions` (`SourceTypeOrReferenceId`, `SourceGroup`, `SourceEntry`, `ConditionTypeOrReference`, `ConditionValue1`, `Comment`)
SELECT 22, `id` + 1, `entryorguid`, 9, 9364, 'Spitelash leave clones only for a killer on Fragmented Magic' FROM `smart_scripts`
WHERE `entryorguid` IN (6190, 6193, 6194, 6195, 6196, 7885, 7886) AND `source_type` = 0 AND `id` IN (20, 21);

-- 1858, 2242, 2478, 8234, 9460 and 6701: what could only be pickpocketed also drops from the body.
-- 4784: Burning Exiles, which carry the coals, also drop the Soul Shard. 2478: Gallywix also carries his lockbox's cache.
DELETE FROM `creature_loot_template` WHERE `Item` IN (7208, 7737, 8072, 19775, 23686, 17124, 6265, 8073);
INSERT INTO `creature_loot_template` (`Entry`, `Item`, `Chance`, `QuestRequired`, `Comment`) VALUES
(6466, 7208, 100, 1, 'Gamon - Tazan''s Key'),
(6909, 7737, 100, 1, 'Sethir the Ancient - Sethir''s Journal'),
(7287, 8072, 100, 1, 'Foreman Silixiz - Silixiz''s Tower Key'),
(7288, 8073, 100, 1, 'Grand Foreman Puzik Gallywix - Cache of Zanzil''s Altered Mixture'),
(6188, 19775, 25, 1, 'Timbermaw Shaman - Sealed Azure Bag'),
(17210, 23686, 100, 1, 'Sentinel Leader - Lacy Handkerchief'),
(2760, 6265, 80, 1, 'Burning Exile - Soul Shard');
INSERT INTO `creature_loot_template` (`Entry`, `Item`, `Chance`, `QuestRequired`, `Comment`)
SELECT DISTINCT ct.`lootid`, p.`Item`, p.`Chance`, 0, CONCAT(ct.`name`, ' - Syndicate Emblem')
FROM `pickpocketing_loot_template` p JOIN `creature_template` ct ON ct.`pickpocketloot` = p.`Entry`
WHERE p.`Item` = 17124 AND ct.`lootid` > 0;
-- 6701 is a repeatable hand-in that need not be in the log, so emblems drop for whoever finished The Manor, Ravenholdt.
DELETE FROM `conditions` WHERE `SourceTypeOrReferenceId` = 1 AND `SourceEntry` = 17124;
INSERT INTO `conditions` (`SourceTypeOrReferenceId`, `SourceGroup`, `SourceEntry`, `ConditionTypeOrReference`, `ConditionValue1`, `Comment`)
SELECT 1, `Entry`, 17124, 8, 6681, 'Syndicate Emblem drops only after The Manor, Ravenholdt' FROM `creature_loot_template` WHERE `Item` = 17124;

-- The letter that starts The Manor, Ravenholdt was offered to real rogues only, which no Hero is.
DELETE FROM `conditions` WHERE `SourceTypeOrReferenceId` = 15 AND `SourceEntry` = 4 AND `ConditionTypeOrReference` = 15 AND `ConditionValue1` = 8
AND `SourceGroup` IN (SELECT `MenuID` FROM `gossip_menu_option` WHERE `OptionID` = 4 AND `OptionText` = '<Take the letter>');

-- 9460: the Sentinel Leader was friendly to every player; her spies are 14 already.
UPDATE `creature_template` SET `faction` = 14 WHERE `entry` = 17210 AND `faction` = 124;

UPDATE `quest_template` SET `LogDescription` = 'Cast any helpful spell, such as Power Word: Fortitude, or use a bandage on 6 Eversong Rangers in the Dead Scar.' WHERE `ID` = 9489;
UPDATE `quest_template` SET `LogDescription` = 'Guvan at Azure Watch wants you to find Tavara and heal her wounds with any healing spell or a bandage.' WHERE `ID` = 9586;
UPDATE `quest_template` SET `LogDescription` = 'Slay the Spitelash of Azshara, or cast Polymorph on them, and kill the clones that appear.  When you have slain 50 Polymorph Clones, return to Archmage Xylem in Azshara.' WHERE `ID` = 9364;
UPDATE `quest_template` SET `LogDescription` = 'Steal Tazan''s key from Gamon, or take it by force, then use it to open his Satchel and deliver its contents to Therzok in the Cleft of Shadow in Orgrimmar.' WHERE `ID` = 1858;
UPDATE `quest_template` SET `LogDescription` = 'Find Sethir the Ancient and bring back any clues that you may discover, by stealth or by force, to Syurna.$B' WHERE `ID` = 2242;
UPDATE `quest_template` SET `LogDescription` = 'Take Silixiz''s Tower Key from Foreman Silixiz, by stealth or by force, then kill two Mutated Venture Co. Drones, two Venture Co. Patrollers, and two Venture Co. Lookouts.$B$BAssassinate Grand Foreman Gallywix and take his head and the Cache of Zanzil''s Altered Mixture, from his body or his lockbox. Take the Cache and Gallywix''s Head back to Shenthul in Orgrimmar for further instruction.$B' WHERE `ID` = 2478;
UPDATE `quest_template` SET `LogDescription` = 'Keltus Darkleaf wants you to take the Lacy Handkerchief from the Sentinel Leader, by stealth or by force, and bring it to him.' WHERE `ID` = 9460;
UPDATE `quest_template` SET `LogDescription` = 'Bring some Fine Gold Thread, 2 Smoldering Coals, and a Soul Shard to Menara Voidrender in the Barrens. The Burning Exiles in the Arathi Highlands carry both coals and shards.' WHERE `ID` = 4784;
UPDATE `quest_request_items` SET `CompletionText` = REPLACE(`CompletionText`, 'Pick their pockets clean and turn', 'Pick their pockets clean, or take the emblems from their bodies, and turn') WHERE `ID` = 6701;
