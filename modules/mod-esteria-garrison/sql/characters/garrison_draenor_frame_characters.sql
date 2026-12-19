-- Characters saved inside a garrison when its maps moved to Draenor's frame (sql/world/garrison_draenor_frame.sql).
-- Apply with the world server stopped. Safe to re-run: only rows still at Retail X > 0 move.

SET @dx := 14 * 1600 / 3, @dy := 11 * 1600 / 3;

UPDATE characters SET position_x = position_x - @dx, position_y = position_y - @dy
WHERE map IN (1152, 1153, 1158, 1159, 1330, 1331) AND position_x > 0;

UPDATE character_homebind SET posX = posX - @dx, posY = posY - @dy
WHERE mapId IN (1152, 1153, 1158, 1159, 1330, 1331) AND posX > 0;

UPDATE corpse SET posX = posX - @dx, posY = posY - @dy
WHERE mapId IN (1152, 1153, 1158, 1159, 1330, 1331) AND posX > 0;
