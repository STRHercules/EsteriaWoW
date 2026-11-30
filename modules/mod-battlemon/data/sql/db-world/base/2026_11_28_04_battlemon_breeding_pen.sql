-- The Breeding Pen (src/BattlemonPen.cpp): a placeable piece of housing decor (decor 40400, category 8, Collections)
-- that borrows the Lush Garden Stable's retail model (decor 18794). Type 2 (questgiver) with no quests, so using it
-- opens go_battlemon_breeding_pen's gossip, as the housing collection pieces do. Needs mod-esteria-housing's
-- housing_world.sql first; reapply after that file rebuilds the catalog. Every row is replaced, so it reapplies.

DELETE FROM `housing_decor_catalog` WHERE `decor_id` = 40400;
DELETE FROM `gameobject_template` WHERE `entry` = 9506300;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `size`, `ScriptName`)
  SELECT 9506300, 2, c.display_id, 'Breeding Pen', 1, 'go_battlemon_breeding_pen'
  FROM `housing_decor_catalog` c WHERE c.decor_id = 18794;
INSERT INTO `housing_decor_catalog` (`decor_id`, `model_fdid`, `display_id`, `gameobject_entry`, `name`, `category`, `surface`, `budget_cost`, `min_scale`, `max_scale`, `origin`, `enabled`)
  SELECT 40400, c.model_fdid, c.display_id, 9506300, 'Breeding Pen', 8, 0, 1, 0.5, 2, 'retail', 1
  FROM `housing_decor_catalog` c WHERE c.decor_id = 18794;
