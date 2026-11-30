-- Battlemon pieces for player housing (src/BattlemonHousing.cpp), placeable from the housing editor's Collections tab
-- (category 8) beside the Breeding Pen. Berry Soil and the Fishing Pond borrow retail decor models (Loammy Soil 16962,
-- Spring Blossom Pond 17797); the soil's model follows its plant (Starseed Sapling, Nagrand Blueberry Bush) through the
-- housing display hook. The Healing Machine (decor 40403, gameobject 9506303, display 3610020) has its own model and
-- comes from wowdecomp Tools/ArcadeProp (BattlemonHealingMachine). Type 2 with no quests, so using one runs the script.
-- Needs mod-esteria-housing's housing_world.sql first; every row is replaced, so it reapplies.

DELETE FROM `housing_decor_catalog` WHERE `decor_id` IN (40401, 40402);
DELETE FROM `gameobject_template` WHERE `entry` IN (9506301, 9506302);
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`)
  SELECT 9506301, 2, c.display_id, 'Berry Soil', 'Interact', 1, 'go_battlemon_berry_soil'
  FROM `housing_decor_catalog` c WHERE c.decor_id = 16962;
INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `size`, `ScriptName`)
  SELECT 9506302, 2, c.display_id, 'Pokemon Fishing Pond', 'Interact', 1, 'go_battlemon_fishing_pond'
  FROM `housing_decor_catalog` c WHERE c.decor_id = 17797;
INSERT INTO `housing_decor_catalog` (`decor_id`, `model_fdid`, `display_id`, `gameobject_entry`, `name`, `category`,
  `surface`, `budget_cost`, `min_scale`, `max_scale`, `origin`, `enabled`)
  SELECT 40401, c.model_fdid, c.display_id, 9506301, 'Berry Soil', 8, 0, 1, 0.5, 2, 'retail', 1
  FROM `housing_decor_catalog` c WHERE c.decor_id = 16962;
INSERT INTO `housing_decor_catalog` (`decor_id`, `model_fdid`, `display_id`, `gameobject_entry`, `name`, `category`,
  `surface`, `budget_cost`, `min_scale`, `max_scale`, `origin`, `enabled`)
  SELECT 40402, c.model_fdid, c.display_id, 9506302, 'Pokemon Fishing Pond', 8, 0, 1, 0.5, 2, 'retail', 1
  FROM `housing_decor_catalog` c WHERE c.decor_id = 17797;
