-- The six garrison maps in Draenor's own frame (2026-12-19). The client shows them as an overlay of Draenor where Draenor
-- sits in the South-West Sea (map 1471): Retail tile + (11, 14) (mod-seamless-ocean make_places.py GARRISON_FRAME), so
-- every garrison coordinate moves by X - 14 tiles, Y - 11 tiles (1 tile = 533.33333 yd). A crossing between a garrison
-- and Draenor then changes no coordinates and the client keeps the tiles both maps share.
-- Apply after garrison_world.sql, garrison_dbc_world.sql and garrison_worldmap_world.sql. Safe to re-run: Retail
-- garrison X is always positive (1600..5867) and every moved X negative, so only rows still at Retail X > 0 move.
-- Mirrors kGarrisonFrameX / kGarrisonFrameY in src/Garrison.h.

SET @dx := 14 * 1600 / 3, @dy := 11 * 1600 / 3;

-- waypoints first: they are found through spawns that have not moved yet either way
UPDATE waypoint_data w
    JOIN creature_addon a ON a.path_id = w.id
    JOIN creature c ON c.guid = a.guid
SET w.position_x = w.position_x - @dx, w.position_y = w.position_y - @dy
WHERE c.map IN (1152, 1153, 1158, 1159, 1330, 1331) AND w.position_x > 0;

UPDATE creature SET position_x = position_x - @dx, position_y = position_y - @dy
WHERE map IN (1152, 1153, 1158, 1159, 1330, 1331) AND position_x > 0;

UPDATE gameobject SET position_x = position_x - @dx, position_y = position_y - @dy
WHERE map IN (1152, 1153, 1158, 1159, 1330, 1331) AND position_x > 0;

UPDATE garrison_map_creature SET position_x = position_x - @dx, position_y = position_y - @dy
WHERE map IN (1152, 1153, 1158, 1159, 1330, 1331) AND position_x > 0;

UPDATE garrison_map_gameobject SET position_x = position_x - @dx, position_y = position_y - @dy
WHERE map IN (1152, 1153, 1158, 1159, 1330, 1331) AND position_x > 0;

UPDATE garrison_building_creature SET position_x = position_x - @dx, position_y = position_y - @dy
WHERE map IN (1152, 1153, 1158, 1159, 1330, 1331) AND position_x > 0;

UPDATE garrison_building_gameobject SET position_x = position_x - @dx, position_y = position_y - @dy
WHERE map IN (1152, 1153, 1158, 1159, 1330, 1331) AND position_x > 0;

-- GameObjects.db2: the plots' world positions
UPDATE db2_game_objects SET pos_0 = pos_0 - @dx, pos_1 = pos_1 - @dy
WHERE owner_id IN (1152, 1153, 1158, 1159, 1330, 1331) AND pos_0 > 0;

-- the tier maps' world maps: LocLeft/LocRight are Y, LocTop/LocBottom X
UPDATE worldmaparea_dbc SET LocLeft = LocLeft - @dy, LocRight = LocRight - @dy, LocTop = LocTop - @dx, LocBottom = LocBottom - @dx
WHERE MapID IN (1152, 1153, 1158, 1159, 1330, 1331) AND LocTop > 0;
