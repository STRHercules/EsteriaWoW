-- History: what was run on live by hand. A new install gets the result from data/sql/db-world/updates/islands.
-- Fading Island's creatures (CoA map 907) on the Western Sea (map 1461), where make_islands.py put the island.
-- Run by hand against the world database, with CoA's world dump loaded as `coa_live_world`; then restart the worldserver.
-- Offsets are make_islands.py's ISLANDS[0]. The spirit healer (6491) is in seamless_islands_graveyards.sql.
-- Undo: fading_island_creatures_undo.sql. Running this again needs the undo first (no key is overwritten).
SET @dx := 7466.666667, @dy := 14933.333333, @dz := 8.6, @guid := 9840999;

CREATE TEMPORARY TABLE fi_spawn (PRIMARY KEY (old_guid)) AS
SELECT guid AS old_guid, CAST(@guid + ROW_NUMBER() OVER (ORDER BY guid) AS UNSIGNED) AS new_guid, id AS entry
FROM coa_live_world.creature WHERE map = 907 AND id <> 6491
-- 21 of the 31 Hardluck Guards are left out: 10 on the sea floor, 11 standing inside another guard.
AND guid NOT IN (12101033, 12101034, 12101035, 12101036, 12101037, 12101038, 12101039, 12101040, 12101041, 12101043,
 12101044, 12101046, 12101049, 12101050, 12101053, 12101054, 12101056, 12101057, 12101058, 12101059, 12101062);
CREATE TEMPORARY TABLE fi_entry (PRIMARY KEY (entry)) AS SELECT DISTINCT entry FROM fi_spawn;
-- Guards whose looks (977364, 977365, 990952, 990953) are CoA's own: ours are missing or something else.
CREATE TEMPORARY TABLE fi_guard (PRIMARY KEY (entry)) AS
SELECT DISTINCT e.entry FROM fi_entry e JOIN coa_live_world.creature_template_model m ON m.CreatureID = e.entry
WHERE m.CreatureDisplayID > 32754;

INSERT INTO creature_template SELECT t.* FROM coa_live_world.creature_template t JOIN fi_entry e ON e.entry = t.entry;
INSERT INTO creature_template_model SELECT m.* FROM coa_live_world.creature_template_model m
JOIN fi_entry e ON e.entry = m.CreatureID LEFT JOIN fi_guard g ON g.entry = e.entry WHERE g.entry IS NULL;
INSERT INTO creature_equip_template SELECT q.* FROM coa_live_world.creature_equip_template q
JOIN fi_entry e ON e.entry = q.CreatureID LEFT JOIN fi_guard g ON g.entry = e.entry WHERE g.entry IS NULL;
INSERT INTO creature_text SELECT x.* FROM coa_live_world.creature_text x JOIN fi_entry e ON e.entry = x.CreatureID;
INSERT INTO smart_scripts SELECT s.* FROM coa_live_world.smart_scripts s JOIN fi_entry e
ON (s.source_type = 0 AND s.entryorguid = e.entry) OR (s.source_type = 9 AND FLOOR(s.entryorguid / 100) = e.entry);

-- Guards look and arm like Booty Bay Bruisers (4624).
INSERT INTO creature_template_model (CreatureID, Idx, CreatureDisplayID, DisplayScale, Probability, VerifiedBuild)
SELECT g.entry, m.Idx, m.CreatureDisplayID, m.DisplayScale, m.Probability, m.VerifiedBuild
FROM fi_guard g JOIN creature_template_model m ON m.CreatureID = 4624;
INSERT INTO creature_equip_template (CreatureID, ID, ItemID1, ItemID2, ItemID3, VerifiedBuild)
SELECT g.entry, q.ID, q.ItemID1, q.ItemID2, q.ItemID3, q.VerifiedBuild
FROM fi_guard g JOIN creature_equip_template q ON q.CreatureID = 4624 AND q.ID = 1;
-- CoA's placeholders have no quests; players would read "Quest Giver [prepared] L1".
UPDATE creature_template t JOIN fi_entry e ON e.entry = t.entry SET t.subname = '', t.npcflag = t.npcflag & ~2
WHERE t.subname LIKE 'Quest Giver [prepared]%';

INSERT INTO creature (guid, id, map, spawnMask, phaseMask, equipment_id, position_x, position_y, position_z,
 orientation, spawntimesecs, wander_distance, curhealth, curmana, MovementType, npcflag, unit_flags, dynamicflags)
SELECT s.new_guid, c.id, 1461, c.spawnMask, c.phaseMask, c.equipment_id, c.position_x + @dx, c.position_y + @dy,
 c.position_z + @dz, c.orientation, c.spawntimesecs, c.wander_distance, c.curhealth, c.curmana, c.MovementType,
 c.npcflag, c.unit_flags, c.dynamicflags
FROM coa_live_world.creature c JOIN fi_spawn s ON s.old_guid = c.guid;

INSERT INTO creature_addon (guid, path_id, mount, bytes1, bytes2, emote, visibilityDistanceType, auras)
SELECT s.new_guid, a.path_id, a.mount, a.bytes1, a.bytes2, a.emote, a.visibilityDistanceType, a.auras
FROM coa_live_world.creature_addon a JOIN fi_spawn s ON s.old_guid = a.guid;

CREATE TEMPORARY TABLE fi_path AS SELECT w.* FROM coa_live_world.waypoint_data w
WHERE w.id IN (SELECT a.path_id FROM coa_live_world.creature_addon a JOIN fi_spawn s ON s.old_guid = a.guid WHERE a.path_id > 0);
UPDATE fi_path SET position_x = position_x + @dx, position_y = position_y + @dy, position_z = position_z + @dz, wpguid = 0;
INSERT INTO waypoint_data SELECT * FROM fi_path;
DROP TEMPORARY TABLE fi_path, fi_guard, fi_entry, fi_spawn;
