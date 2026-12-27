-- Commissions: who may take one, what the crafter needs, what the customer wants written on the item, and the rating
ALTER TABLE `housing_commission`
  ADD COLUMN `audience` TINYINT UNSIGNED NOT NULL DEFAULT '0' COMMENT '0 everyone, 1 a guild, 2 one crafter',
  ADD COLUMN `target` INT UNSIGNED NOT NULL DEFAULT '0' COMMENT 'Guild ID or character guid',
  ADD COLUMN `min_skill` SMALLINT UNSIGNED NOT NULL DEFAULT '0' COMMENT 'In the profession of the recipe',
  ADD COLUMN `min_ascendant` SMALLINT UNSIGNED NOT NULL DEFAULT '0' COMMENT 'Ascendant level in that profession',
  ADD COLUMN `item_name` VARCHAR(40) NOT NULL DEFAULT '',
  ADD COLUMN `item_description` VARCHAR(160) NOT NULL DEFAULT '',
  ADD COLUMN `look_entry` INT UNSIGNED NOT NULL DEFAULT '0',
  ADD COLUMN `rating` TINYINT UNSIGNED NOT NULL DEFAULT '0' COMMENT '1 to 5 stars from the customer, 0 not rated';
