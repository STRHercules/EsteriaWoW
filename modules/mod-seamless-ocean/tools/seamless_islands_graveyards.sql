-- History: what was run on live by hand. A new install gets the result from data/sql/db-world/updates/islands.
-- Graveyards and spirit healers on the Western Sea's islands (map 1461). Apply by hand, then restart the worldserver.
-- Positions: CoA's own (game_graveyard 9900301, WorldSafeLocs 6069/6070) shifted like tools/make_islands.py shifts the
-- islands, plus one in the area named Gharna Graveyard. Without zone links the dead go to the default graveyards.
DELETE FROM `game_graveyard` WHERE `ID` IN (6069, 6070, 6099, 6100);
INSERT INTO `game_graveyard` (`ID`, `Map`, `x`, `y`, `z`, `Comment`) VALUES
(6069, 1461, -11598.01, 8231.87, 66.33, 'Azzarfaire - first aid tent'),
(6070, 1461, -11989.51, 6972.07, 420.19, 'Azzarfaire - Azzar''fon Mountain ruins'),
(6099, 1461, 8372.16, 10112.68, 334.93, 'Fading Island - Eyirhold'),
(6100, 1461, 8738.00, 10271.30, 82.40, 'Fading Island - Gharna Graveyard');

DELETE FROM `graveyard_zone` WHERE `ID` IN (6069, 6070, 6099, 6100);
INSERT INTO `graveyard_zone` (`ID`, `GhostZone`, `Faction`, `Comment`) VALUES
(6069, 10078, 0, 'Dawnrise Island - first aid tent'),
(6069, 10081, 0, 'Glorious Azzar Faire - first aid tent'),
(6070, 10078, 0, 'Dawnrise Island - Azzar''fon Mountain ruins'),
(6099, 10019, 0, 'Sea of Azzar - Eyirhold'),
(6099, 10111, 0, 'Fading Island waters - Eyirhold'),
(6099, 10163, 0, 'Fading Island - Eyirhold'),
(6100, 10019, 0, 'Sea of Azzar - Gharna Graveyard'),
(6100, 10111, 0, 'Fading Island waters - Gharna Graveyard'),
(6100, 10163, 0, 'Fading Island - Gharna Graveyard');

DELETE FROM `creature` WHERE `guid` BETWEEN 9840050 AND 9840053 AND `id` = 6491;
INSERT INTO `creature` (`guid`, `id`, `map`, `position_x`, `position_y`, `position_z`, `orientation`, `spawntimesecs`,
`curhealth`) VALUES
(9840050, 6491, 1461, -11598.01, 8231.87, 66.33, 0, 300, 4121),
(9840051, 6491, 1461, -11989.51, 6972.07, 420.19, 0, 300, 4121),
(9840052, 6491, 1461, 8372.16, 10112.68, 334.93, 2.45, 300, 4121),
(9840053, 6491, 1461, 8738.00, 10271.30, 82.40, 0, 300, 4121);
