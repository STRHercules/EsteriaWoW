-- Takes out what fading_island_creatures.sql put in (its ids are free of anything else).
CREATE TEMPORARY TABLE fi_entry (PRIMARY KEY (entry)) AS
SELECT DISTINCT id AS entry FROM creature WHERE guid BETWEEN 9841000 AND 9841771 AND map = 1461;
DELETE w FROM waypoint_data w JOIN creature_addon a ON a.path_id = w.id WHERE a.path_id > 0 AND a.guid BETWEEN 9841000 AND 9841771;
DELETE FROM creature_addon WHERE guid BETWEEN 9841000 AND 9841771;
DELETE FROM creature WHERE guid BETWEEN 9841000 AND 9841771 AND map = 1461;
DELETE s FROM smart_scripts s JOIN fi_entry e
ON (s.source_type = 0 AND s.entryorguid = e.entry) OR (s.source_type = 9 AND FLOOR(s.entryorguid / 100) = e.entry);
DELETE x FROM creature_text x JOIN fi_entry e ON e.entry = x.CreatureID;
DELETE q FROM creature_equip_template q JOIN fi_entry e ON e.entry = q.CreatureID;
DELETE m FROM creature_template_model m JOIN fi_entry e ON e.entry = m.CreatureID;
DELETE t FROM creature_template t JOIN fi_entry e ON e.entry = t.entry;
DROP TEMPORARY TABLE fi_entry;
