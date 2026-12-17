-- Match Hearthstone's 10-second cast and ordinary movement/damage interrupts.
UPDATE `spell_dbc` SET `CastingTimeIndex`=7, `InterruptFlags`=31 WHERE `ID`=962021;
UPDATE `item_template` SET `ScriptName`='' WHERE `entry`=961053 AND `spellid_1`=962021;
DELETE FROM `spell_script_names` WHERE `spell_id`=962021 AND `ScriptName`='spell_seamless_ship_hearth';
INSERT INTO `spell_script_names` (`spell_id`,`ScriptName`) VALUES (962021,'spell_seamless_ship_hearth');

-- Great Sea. Retain the ordinary skill, seasonal catches and junk rules.
DELETE FROM `skill_fishing_base_level` WHERE `entry`=214;
INSERT INTO `skill_fishing_base_level` (`entry`,`skill`) VALUES (214,205);
DELETE FROM `fishing_loot_template` WHERE `Entry`=214 AND `Item` IN (11009,11799);
INSERT INTO `fishing_loot_template` (`Entry`,`Item`,`Reference`,`Chance`,`LootMode`,`GroupId`,`Comment`) VALUES
(214,11009,11009,100,1,1,'Great Sea - marine catches'),
(214,11799,11799,100,32768,0,'Great Sea - fishing junk');
