-- Account unlocks are per appearance. Retain the old tier receipts for rollback.
CREATE TABLE IF NOT EXISTS `seamless_ship_hull_unlock` (
    `account` INT UNSIGNED NOT NULL,
    `hull` INT UNSIGNED NOT NULL,
    PRIMARY KEY (`account`, `hull`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

-- Grandfather documented use within purchased tiers. Bit 4 was the duplicate Raider.
REPLACE INTO `seamless_ship_hull_unlock` (`account`, `hull`)
SELECT DISTINCT `u`.`account`, IF(`h`.`entry` = 9610005, 9610004, `h`.`entry`)
FROM `seamless_ship_unlock` `u`
JOIN (
    SELECT 9610001 AS `entry`, 1 AS `tier`, 1 AS `bitmask`
    UNION ALL SELECT 9610002 AS `entry`, 1 AS `tier`, 2 AS `bitmask`
    UNION ALL SELECT 9610003 AS `entry`, 1 AS `tier`, 4 AS `bitmask`
    UNION ALL SELECT 9610004 AS `entry`, 2 AS `tier`, 8 AS `bitmask`
    UNION ALL SELECT 9610005 AS `entry`, 2 AS `tier`, 16 AS `bitmask`
    UNION ALL SELECT 9610006 AS `entry`, 2 AS `tier`, 32 AS `bitmask`
    UNION ALL SELECT 9610007 AS `entry`, 4 AS `tier`, 64 AS `bitmask`
    UNION ALL SELECT 9610008 AS `entry`, 4 AS `tier`, 128 AS `bitmask`
    UNION ALL SELECT 9610009 AS `entry`, 3 AS `tier`, 256 AS `bitmask`
    UNION ALL SELECT 9610010 AS `entry`, 3 AS `tier`, 512 AS `bitmask`
    UNION ALL SELECT 9610011 AS `entry`, 5 AS `tier`, 1024 AS `bitmask`
    UNION ALL SELECT 9610012 AS `entry`, 5 AS `tier`, 2048 AS `bitmask`
    UNION ALL SELECT 9610060 AS `entry`, 1 AS `tier`, 4096 AS `bitmask`
    UNION ALL SELECT 9610061 AS `entry`, 1 AS `tier`, 8192 AS `bitmask`
    UNION ALL SELECT 9610062 AS `entry`, 1 AS `tier`, 16384 AS `bitmask`
    UNION ALL SELECT 9610063 AS `entry`, 1 AS `tier`, 32768 AS `bitmask`
    UNION ALL SELECT 9610064 AS `entry`, 2 AS `tier`, 65536 AS `bitmask`
    UNION ALL SELECT 9610065 AS `entry`, 2 AS `tier`, 131072 AS `bitmask`
    UNION ALL SELECT 9610066 AS `entry`, 2 AS `tier`, 262144 AS `bitmask`
    UNION ALL SELECT 9610067 AS `entry`, 3 AS `tier`, 524288 AS `bitmask`
    UNION ALL SELECT 9610068 AS `entry`, 3 AS `tier`, 1048576 AS `bitmask`
    UNION ALL SELECT 9610069 AS `entry`, 4 AS `tier`, 2097152 AS `bitmask`
    UNION ALL SELECT 9610070 AS `entry`, 4 AS `tier`, 4194304 AS `bitmask`
    UNION ALL SELECT 9610071 AS `entry`, 5 AS `tier`, 8388608 AS `bitmask`
    UNION ALL SELECT 9610072 AS `entry`, 5 AS `tier`, 16777216 AS `bitmask`
    UNION ALL SELECT 9610073 AS `entry`, 2 AS `tier`, 33554432 AS `bitmask`
    UNION ALL SELECT 9610074 AS `entry`, 2 AS `tier`, 67108864 AS `bitmask`
    UNION ALL SELECT 9610075 AS `entry`, 1 AS `tier`, 134217728 AS `bitmask`
    UNION ALL SELECT 9610076 AS `entry`, 4 AS `tier`, 268435456 AS `bitmask`
    UNION ALL SELECT 9610077 AS `entry`, 5 AS `tier`, 536870912 AS `bitmask`
) `h` ON `h`.`tier` = `u`.`tier`
JOIN `characters` `c` ON `c`.`account` = `u`.`account`
LEFT JOIN `seamless_ship_stats` `s` ON `s`.`guid` = `c`.`guid` AND `s`.`stat` = 4
WHERE (`s`.`value` & `h`.`bitmask`) <> 0
   OR EXISTS (SELECT 1 FROM `seamless_ship` `x` WHERE `x`.`guid` = `c`.`guid` AND `x`.`hull` = `h`.`entry`)
   OR EXISTS (SELECT 1 FROM `seamless_ship_name` `x` WHERE `x`.`guid` = `c`.`guid` AND `x`.`hull` = `h`.`entry`)
   OR EXISTS (SELECT 1 FROM `seamless_ship_berth` `x` WHERE `x`.`guid` = `c`.`guid` AND `x`.`hull` = `h`.`entry`)
   OR EXISTS (SELECT 1 FROM `seamless_ship_decor` `x` WHERE `x`.`guid` = `c`.`guid` AND `x`.`hull` = `h`.`entry`);

-- A tier without recorded use gets its original default appearance.
REPLACE INTO `seamless_ship_hull_unlock` (`account`, `hull`)
SELECT `u`.`account`, CASE `u`.`tier` WHEN 1 THEN 9610001 WHEN 2 THEN 9610004 WHEN 3 THEN 9610009 WHEN 4 THEN 9610007 WHEN 5 THEN 9610011 END
FROM `seamless_ship_unlock` `u`
WHERE `u`.`tier` BETWEEN 1 AND 5 AND NOT EXISTS (
    SELECT 1 FROM `seamless_ship_hull_unlock` `a`
    WHERE `a`.`account` = `u`.`account` AND `u`.`tier` = CASE `a`.`hull`
        WHEN 9610001 THEN 1
        WHEN 9610002 THEN 1
        WHEN 9610003 THEN 1
        WHEN 9610004 THEN 2
        WHEN 9610006 THEN 2
        WHEN 9610007 THEN 4
        WHEN 9610008 THEN 4
        WHEN 9610009 THEN 3
        WHEN 9610010 THEN 3
        WHEN 9610011 THEN 5
        WHEN 9610012 THEN 5
        WHEN 9610060 THEN 1
        WHEN 9610061 THEN 1
        WHEN 9610062 THEN 1
        WHEN 9610063 THEN 1
        WHEN 9610064 THEN 2
        WHEN 9610065 THEN 2
        WHEN 9610066 THEN 2
        WHEN 9610067 THEN 3
        WHEN 9610068 THEN 3
        WHEN 9610069 THEN 4
        WHEN 9610070 THEN 4
        WHEN 9610071 THEN 5
        WHEN 9610072 THEN 5
        WHEN 9610073 THEN 2
        WHEN 9610074 THEN 2
        WHEN 9610075 THEN 1
        WHEN 9610076 THEN 4
        WHEN 9610077 THEN 5
    END
);

UPDATE `seamless_ship_stats` SET `value` = (`value` & ~16) | 8 WHERE `stat` = 4 AND (`value` & 16) <> 0;
UPDATE `seamless_ship` SET `hull` = 9610004 WHERE `hull` = 9610005;
UPDATE `seamless_ship_berth` SET `hull` = 9610004 WHERE `hull` = 9610005;
-- Preserve conflicting archived rows if both aliases had a name, fit or same decor slot.
UPDATE `seamless_ship_name` AS `old`
LEFT JOIN `seamless_ship_name` AS `kept` ON `kept`.`hull` = 9610004 AND `kept`.`guid` = `old`.`guid`
SET `old`.`hull` = 9610004 WHERE `old`.`hull` = 9610005 AND `kept`.`hull` IS NULL;
UPDATE `seamless_ship_decor` AS `old`
LEFT JOIN `seamless_ship_decor` AS `kept` ON `kept`.`hull` = 9610004 AND `kept`.`guid` = `old`.`guid` AND `kept`.`slot` = `old`.`slot`
SET `old`.`hull` = 9610004 WHERE `old`.`hull` = 9610005 AND `kept`.`hull` IS NULL;
UPDATE `seamless_ship_fit` AS `old`
LEFT JOIN `seamless_ship_fit` AS `kept` ON `kept`.`hull` = 9610004
SET `old`.`hull` = 9610004 WHERE `old`.`hull` = 9610005 AND `kept`.`hull` IS NULL;
