-- "A Lamplight for the Shipwright" (80217) is handed in north of Skolzgal Mill, where its map marker is, but the only
-- Peacekeeper Leif (222362) stood where the quest starts. Lamplighter Kaerter waits there too and gives the next quest,
-- "Up to No Good Down in Silkwood" (80218), which is written in his words.
DELETE FROM `creature` WHERE `guid` IN (12990001, 12990002);
INSERT INTO `creature` (`guid`, `id`, `map`, `spawnMask`, `phaseMask`, `equipment_id`, `position_x`, `position_y`, `position_z`, `orientation`, `spawntimesecs`, `Comment`) VALUES
(12990001, 222362, 1468, 1, 1, 0, 14449.0, 9891.0, 84.6, 0.9, 300, 'Peacekeeper Leif, turn-in of 80217'),
(12990002, 222365, 1468, 1, 1, 0, 14447.5, 9893.5, 84.3, 0.9, 300, 'Lamplighter Kaerter, start of 80218');
DELETE FROM `creature_queststarter` WHERE `id` = 222365 AND `quest` = 80218;
INSERT INTO `creature_queststarter` (`id`, `quest`) VALUES (222365, 80218);
