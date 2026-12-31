-- The client's HD night elf ship has higher decks than the stock model these spawns were placed on.
-- Captains started below the wheel deck (17.55) and dropped to the hull; four sailors stood inside theirs (5.82).
UPDATE `creature` SET `position_x` = 31.8, `position_y` = 0, `position_z` = 17.6
WHERE `guid` IN (142717, 142723, 142737) AND `id` IN (24456, 25050, 25025);

UPDATE `creature` SET `position_z` = 5.85
WHERE `guid` IN (142726, 142727, 142733, 142736) AND `id` IN (25054, 25055, 25021, 25024);
