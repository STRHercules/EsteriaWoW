-- Custom uncommon weapons and armor had no disenchant loot, so the server refused them. They now give what the stock
-- items of the same item level give. Items marked as not disenchantable (skill -1) stay that way.
UPDATE `item_template` SET
  `RequiredDisenchantSkill` = CASE
    WHEN `ItemLevel` <= 15 THEN 1
    WHEN `ItemLevel` <= 20 THEN 1
    WHEN `ItemLevel` <= 25 THEN 25
    WHEN `ItemLevel` <= 30 THEN 50
    WHEN `ItemLevel` <= 35 THEN 75
    WHEN `ItemLevel` <= 40 THEN 100
    WHEN `ItemLevel` <= 45 THEN 125
    WHEN `ItemLevel` <= 50 THEN 150
    WHEN `ItemLevel` <= 55 THEN 175
    WHEN `ItemLevel` <= 60 THEN 200
    WHEN `ItemLevel` <= 65 THEN 225
    WHEN `ItemLevel` <= 99 THEN 225
    WHEN `ItemLevel` <= 125 THEN 275
    WHEN `ItemLevel` <= 153 THEN 325
    ELSE 350
  END,
  `DisenchantID` = CASE
    WHEN `ItemLevel` <= 15 THEN 21
    WHEN `ItemLevel` <= 20 THEN 22
    WHEN `ItemLevel` <= 25 THEN 23
    WHEN `ItemLevel` <= 30 THEN 24
    WHEN `ItemLevel` <= 35 THEN 25
    WHEN `ItemLevel` <= 40 THEN 26
    WHEN `ItemLevel` <= 45 THEN 27
    WHEN `ItemLevel` <= 50 THEN 28
    WHEN `ItemLevel` <= 55 THEN 29
    WHEN `ItemLevel` <= 60 THEN 30
    WHEN `ItemLevel` <= 65 THEN 31
    WHEN `ItemLevel` <= 99 THEN 32
    WHEN `ItemLevel` <= 125 THEN 33
    WHEN `ItemLevel` <= 153 THEN 34
    ELSE 35
  END
WHERE `Quality` = 2 AND `class` = 2 AND `DisenchantID` = 0 AND `RequiredDisenchantSkill` >= 0;
UPDATE `item_template` SET
  `RequiredDisenchantSkill` = CASE
    WHEN `ItemLevel` <= 15 THEN 1
    WHEN `ItemLevel` <= 20 THEN 1
    WHEN `ItemLevel` <= 25 THEN 25
    WHEN `ItemLevel` <= 30 THEN 50
    WHEN `ItemLevel` <= 35 THEN 75
    WHEN `ItemLevel` <= 40 THEN 100
    WHEN `ItemLevel` <= 45 THEN 125
    WHEN `ItemLevel` <= 50 THEN 150
    WHEN `ItemLevel` <= 55 THEN 175
    WHEN `ItemLevel` <= 60 THEN 200
    WHEN `ItemLevel` <= 65 THEN 225
    WHEN `ItemLevel` <= 80 THEN 225
    WHEN `ItemLevel` <= 99 THEN 225
    WHEN `ItemLevel` <= 125 THEN 275
    WHEN `ItemLevel` <= 153 THEN 325
    ELSE 350
  END,
  `DisenchantID` = CASE
    WHEN `ItemLevel` <= 15 THEN 1
    WHEN `ItemLevel` <= 20 THEN 2
    WHEN `ItemLevel` <= 25 THEN 3
    WHEN `ItemLevel` <= 30 THEN 4
    WHEN `ItemLevel` <= 35 THEN 5
    WHEN `ItemLevel` <= 40 THEN 6
    WHEN `ItemLevel` <= 45 THEN 7
    WHEN `ItemLevel` <= 50 THEN 8
    WHEN `ItemLevel` <= 55 THEN 9
    WHEN `ItemLevel` <= 60 THEN 10
    WHEN `ItemLevel` <= 65 THEN 11
    WHEN `ItemLevel` <= 80 THEN 12
    WHEN `ItemLevel` <= 99 THEN 13
    WHEN `ItemLevel` <= 125 THEN 14
    WHEN `ItemLevel` <= 153 THEN 15
    ELSE 16
  END
WHERE `Quality` = 2 AND `class` = 4 AND `DisenchantID` = 0 AND `RequiredDisenchantSkill` >= 0;
