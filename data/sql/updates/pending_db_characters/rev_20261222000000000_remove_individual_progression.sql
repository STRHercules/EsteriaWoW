-- mod-individual-progression is gone: drop its hidden tier and PvP rank quests and its leftover auras.
DELETE FROM `character_queststatus_rewarded` WHERE `quest` BETWEEN 66001 AND 66018 OR `quest` BETWEEN 66101 AND 66114;
DELETE FROM `character_queststatus` WHERE `quest` BETWEEN 66001 AND 66018 OR `quest` BETWEEN 66101 AND 66114;
DELETE FROM `character_aura` WHERE `spell` IN (89501, 89505, 89507, 89509, 89511, 89513, 89515, 89517, 89519);
