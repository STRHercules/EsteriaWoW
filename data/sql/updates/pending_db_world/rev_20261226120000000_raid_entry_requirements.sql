-- Raids are open to solo players in every difficulty (with Instance.IgnoreRaid = 1). Heroic Icecrown Citadel and Trial of
-- the Crusader also asked for the achievement for clearing normal first, which kept newcomers out.
DELETE FROM `dungeon_access_requirements` WHERE `requirement_type` = 0 AND `dungeon_access_id` IN (104, 105, 110, 111) AND `requirement_id` IN (4530, 4597, 3917, 3916);
