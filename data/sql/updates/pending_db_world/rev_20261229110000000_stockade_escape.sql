-- The Stockades exit portal: arrested players can try to pick it (mod-esteria-housing, EsteriaStockadeExit).
DELETE FROM `areatrigger_scripts` WHERE `entry` = 503;
INSERT INTO `areatrigger_scripts` (`entry`, `ScriptName`) VALUES (503, 'at_esteria_stockade_exit');
