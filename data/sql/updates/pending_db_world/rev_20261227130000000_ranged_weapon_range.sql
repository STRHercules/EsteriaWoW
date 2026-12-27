-- Ranged weapons without a range modifier give every bow, gun and wand attack a range of 0 yards ("Out of range").
UPDATE `item_template` SET `RangedModRange` = 100
WHERE `class` = 2 AND `subclass` IN (2, 3, 16, 18, 19) AND `InventoryType` IN (15, 25, 26) AND `RangedModRange` = 0;

-- Clients keep item data between logins; a new cache number makes them ask again.
UPDATE `version` SET `cache_id` = 18 WHERE `cache_id` < 18;
