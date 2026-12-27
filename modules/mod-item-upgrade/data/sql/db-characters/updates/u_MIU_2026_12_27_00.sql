-- Upgrades belong to the item, not to the character who bought them. Keep the best row of any item listed twice.
DELETE a FROM `character_item_upgrade` a JOIN `character_item_upgrade` b
  ON a.`item_guid` = b.`item_guid` AND a.`stat_id` = b.`stat_id` AND a.`guid` < b.`guid`;
DELETE a FROM `character_weapon_upgrade` a JOIN `character_weapon_upgrade` b
  ON a.`item_guid` = b.`item_guid`
  AND (a.`upgrade_perc` < b.`upgrade_perc` OR (a.`upgrade_perc` = b.`upgrade_perc` AND a.`guid` < b.`guid`));
DELETE a FROM `character_weapon_speed_upgrade` a JOIN `character_weapon_speed_upgrade` b
  ON a.`item_guid` = b.`item_guid`
  AND (a.`upgrade_perc` < b.`upgrade_perc` OR (a.`upgrade_perc` = b.`upgrade_perc` AND a.`guid` < b.`guid`));
ALTER TABLE `character_item_upgrade` DROP PRIMARY KEY, ADD PRIMARY KEY (`item_guid`, `stat_id`);
ALTER TABLE `character_weapon_upgrade` DROP PRIMARY KEY, ADD PRIMARY KEY (`item_guid`);
ALTER TABLE `character_weapon_speed_upgrade` DROP PRIMARY KEY, ADD PRIMARY KEY (`item_guid`);
