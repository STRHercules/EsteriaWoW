-- Custom rare and epic weapons and armor get the disenchant loot of stock items of the same item level, like the
-- custom greens did. Items marked as not disenchantable (skill -1), mostly free cosmetic appearances, stay that way.
UPDATE `item_template` SET
  `RequiredDisenchantSkill` = CASE
    WHEN `ItemLevel` <= 25 THEN 25
    WHEN `ItemLevel` <= 30 THEN 50
    WHEN `ItemLevel` <= 35 THEN 75
    WHEN `ItemLevel` <= 40 THEN 100
    WHEN `ItemLevel` <= 45 THEN 125
    WHEN `ItemLevel` <= 50 THEN 150
    WHEN `ItemLevel` <= 55 THEN 175
    WHEN `ItemLevel` <= 60 THEN 200
    WHEN `ItemLevel` <= 65 THEN 225
    WHEN `ItemLevel` <= 70 THEN 225
    WHEN `ItemLevel` <= 99 THEN 225
    WHEN `ItemLevel` <= 129 THEN 275
    WHEN `ItemLevel` <= 165 THEN 325
    ELSE 325
  END,
  `DisenchantID` = CASE
    WHEN `ItemLevel` <= 25 THEN 41
    WHEN `ItemLevel` <= 30 THEN 42
    WHEN `ItemLevel` <= 35 THEN 43
    WHEN `ItemLevel` <= 40 THEN 44
    WHEN `ItemLevel` <= 45 THEN 45
    WHEN `ItemLevel` <= 50 THEN 46
    WHEN `ItemLevel` <= 55 THEN 47
    WHEN `ItemLevel` <= 60 THEN 48
    WHEN `ItemLevel` <= 65 THEN 48
    WHEN `ItemLevel` <= 70 THEN 49
    WHEN `ItemLevel` <= 99 THEN 50
    WHEN `ItemLevel` <= 129 THEN 52
    WHEN `ItemLevel` <= 165 THEN 53
    ELSE 54
  END
WHERE `Quality` = 3 AND `class` IN (2, 4) AND `DisenchantID` = 0 AND `RequiredDisenchantSkill` >= 0;
UPDATE `item_template` SET
  `RequiredDisenchantSkill` = CASE
    WHEN `ItemLevel` <= 45 THEN 125
    WHEN `ItemLevel` <= 50 THEN 150
    WHEN `ItemLevel` <= 55 THEN 175
    WHEN `ItemLevel` <= 60 THEN 200
    WHEN `ItemLevel` <= 94 THEN 225
    WHEN `ItemLevel` <= 100 THEN 300
    WHEN `ItemLevel` <= 164 THEN 300
    ELSE 375
  END,
  `DisenchantID` = CASE
    WHEN `ItemLevel` <= 45 THEN 61
    WHEN `ItemLevel` <= 50 THEN 62
    WHEN `ItemLevel` <= 55 THEN 63
    WHEN `ItemLevel` <= 60 THEN 64
    WHEN `ItemLevel` <= 94 THEN 65
    WHEN `ItemLevel` <= 100 THEN 66
    WHEN `ItemLevel` <= 164 THEN 67
    ELSE 68
  END
WHERE `Quality` = 4 AND `class` IN (2, 4) AND `DisenchantID` = 0 AND `RequiredDisenchantSkill` >= 0;
