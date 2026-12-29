-- History: what was run on live by hand. A new install gets the result from data/sql/db-world/updates/islands.
-- Graveyards and spirit healers of Risen Depths, Experience Island and The City of Karma, now in the Western Sea (map
-- 1461). Apply by hand, then restart the worldserver. Undo: tools/seamless_islands_graveyards_2_undo.sql.
-- Positions: each island's own, shifted like tools/make_islands.py shifts the islands. Experience Island had no
-- graveyard: its new one is at its teleport.
UPDATE `game_graveyard` SET `Map` = 1461, `x` = 1229.80, `y` = 12832.33, `z` = -141.00 WHERE `ID` = 1854;
UPDATE `game_graveyard` SET `Map` = 1461, `x` = 1472.25, `y` = 12272.41, `z` = 0.00 WHERE `ID` = 1855;
UPDATE `game_graveyard` SET `Map` = 1461, `x` = 2277.12, `y` = 12384.76, `z` = -66.00 WHERE `ID` = 1856;
UPDATE `game_graveyard` SET `Map` = 1461, `x` = 2276.49, `y` = 13038.25, `z` = 3.00 WHERE `ID` = 1857;
UPDATE `game_graveyard` SET `Map` = 1461, `x` = -8844.57, `y` = 13798.43, `z` = 0.45 WHERE `ID` = 1803;
DELETE FROM `game_graveyard` WHERE `ID` = 6101;
INSERT INTO `game_graveyard` (`ID`, `Map`, `x`, `y`, `z`, `Comment`) VALUES
(6101, 1461, -4126.39, 13801.60, 34.58, 'Experience Island');

DELETE FROM `graveyard_zone` WHERE (`ID` = 6101 AND `GhostZone` = 30010) OR (`ID` BETWEEN 1854 AND 1857 AND `GhostZone` = 10433);
INSERT INTO `graveyard_zone` (`ID`, `GhostZone`, `Faction`, `Comment`) VALUES
(6101, 30010, 0, 'Experience Island'),
(1854, 10433, 0, 'Boundless Depths (Risen Depths)'),
(1855, 10433, 0, 'Boundless Depths (Risen Depths)'),
(1856, 10433, 0, 'Boundless Depths (Risen Depths)'),
(1857, 10433, 0, 'Boundless Depths (Risen Depths)');

UPDATE `creature` SET `map` = 1461, `position_x` = -8835.17, `position_y` = 13800.53, `position_z` = 0.45
WHERE `guid` = 9700903 AND `id` = 6491 AND `map` = 1412;
DELETE FROM `creature` WHERE `guid` BETWEEN 9840054 AND 9840058 AND `id` = 6491;
INSERT INTO `creature` (`guid`, `id`, `map`, `position_x`, `position_y`, `position_z`, `orientation`, `spawntimesecs`,
`curhealth`) VALUES
(9840054, 6491, 1461, 1229.80, 12832.33, -141.00, 0, 300, 4121),
(9840055, 6491, 1461, 1472.25, 12272.41, 0.00, 0, 300, 4121),
(9840056, 6491, 1461, 2277.12, 12384.76, -66.00, 0, 300, 4121),
(9840057, 6491, 1461, 2276.49, 13038.25, 3.00, 0, 300, 4121),
(9840058, 6491, 1461, -4126.39, 13801.60, 34.58, 0, 300, 4121);
