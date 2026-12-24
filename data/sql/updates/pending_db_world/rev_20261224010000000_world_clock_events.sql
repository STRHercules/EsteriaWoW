-- The world clock now runs a day in 3 real hours (GameTime::WORLD_CLOCK_SPEED): day 05:00-21:00, night 21:00-05:00.
-- World midnight falls on every third UTC hour (00:00, 03:00, ...), so world 21:00 is 02:37:30 UTC and each night
-- lasts 60 minutes. Start times are UTC, like the database server.

-- Pyrewood Village, Evening and Leprithus: every night
UPDATE `game_event` SET `start_time` = '2016-10-28 02:37:30', `occurence` = 180, `length` = 60 WHERE `eventEntry` IN (25, 88, 89);

-- Diurnal fishing: world 12:00-18:00. Nocturnal fishing: world 00:00-06:00
UPDATE `game_event` SET `start_time` = '2018-10-28 01:30:00', `occurence` = 180, `length` = 45 WHERE `eventEntry` = 79;
UPDATE `game_event` SET `start_time` = '2018-10-28 00:00:00', `occurence` = 180, `length` = 45 WHERE `eventEntry` = 80;
