-- FactionTemplate.dbc (mod-Faction-Free) makes both sides' soldiers friendly to every player, so quests that need
-- them killed could not be finished: Kul Tiras at Tiragarde Keep, Hillsbrad, Northwatch Hold, Bael Modan and others.
-- Listed: creatures a quest needs whose every spawned source was friendly. 14 is hostile to players.
UPDATE `creature_template` SET `faction` = 14 WHERE `entry` IN (
    232, 1867, 1888, 1889, 1912, 1913, 1914, 1915, 2120, 2265, 2266, 2267, 2269, 2271, 2272, 2304, 2305, 2332,
    2335, 2344, 2345, 2346, 2358, 2359, 2360, 2387, 2403, 2404, 2415, 2448, 2449, 2450, 2451, 2583, 2584, 2585,
    2607, 2612, 2628, 2659, 2691, 2692, 2693, 2694, 2714, 3128, 3129, 3192, 3374, 3375, 3376, 3377, 3378, 3385,
    3386, 3392, 3393, 3454, 3455, 3577, 3578, 3986, 4051, 4053, 4054, 4057, 4273, 4479, 4480, 4481, 4834, 5278,
    5682, 5683, 5797, 6668, 8518, 8563, 8564, 8565, 11680, 11681, 11684, 12676, 12677, 12678, 12856, 14275,
    15968, 16330, 16846, 17304, 21023, 21956, 23962, 23963, 23964, 23983, 24398, 24400, 27118, 27424, 27493,
    27500, 27501, 27509, 27511, 32189, 32201) AND `faction` IN (11, 76, 79, 85, 88, 118, 122, 123, 124, 149, 534, 714, 1055, 1077, 1097, 1314, 1315, 1514, 1576, 1651, 1891, 1898, 1899, 1934, 1979, 2143);

-- These also guard towns the other side uses: 7 can be attacked but does not attack first.
UPDATE `creature_template` SET `faction` = 7 WHERE `entry` IN (
    27117, 27456, 27475, 27549, 27550, 27676, 31414) AND `faction` IN (1315, 1979, 2004, 2032, 2143);
