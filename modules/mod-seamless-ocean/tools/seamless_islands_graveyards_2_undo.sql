-- Undoes data/sql/db-world/seamless_islands_graveyards_2.sql: graveyards go back to the standalone maps.
UPDATE `game_graveyard` SET `Map` = 1430, `x` = -903.531, `y` = 32.3347, `z` = -140 WHERE `ID` = 1854;
UPDATE `game_graveyard` SET `Map` = 1430, `x` = -661.079, `y` = -527.589, `z` = 1 WHERE `ID` = 1855;
UPDATE `game_graveyard` SET `Map` = 1430, `x` = 143.787, `y` = -415.238, `z` = -65 WHERE `ID` = 1856;
UPDATE `game_graveyard` SET `Map` = 1430, `x` = 143.159, `y` = 238.254, `z` = 4 WHERE `ID` = 1857;
UPDATE `game_graveyard` SET `Map` = 1412, `x` = 11422.1, `y` = 11665.1, `z` = 0.000765 WHERE `ID` = 1803;
DELETE FROM `game_graveyard` WHERE `ID` = 6101;
DELETE FROM `graveyard_zone` WHERE (`ID` = 6101 AND `GhostZone` = 30010) OR (`ID` BETWEEN 1854 AND 1857 AND `GhostZone` = 10433);
UPDATE `creature` SET `map` = 1412, `position_x` = 11431.5, `position_y` = 11667.2, `position_z` = 0.000765
WHERE `guid` = 9700903 AND `id` = 6491 AND `map` = 1461;
DELETE FROM `creature` WHERE `guid` BETWEEN 9840054 AND 9840058 AND `id` = 6491;
