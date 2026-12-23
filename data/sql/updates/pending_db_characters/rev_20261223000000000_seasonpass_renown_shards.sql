-- Dreamshards that Dream Renown has paid this season, shown in the Dream Path's Renown tab.
ALTER TABLE `character_seasonpass`
  ADD COLUMN `renown_shards` INT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'Dreamshards paid by Renown' AFTER `renown_points`;
