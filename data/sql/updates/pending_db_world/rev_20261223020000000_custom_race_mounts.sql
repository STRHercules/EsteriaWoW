-- Custom races have no racial mount vendor. Horde ones buy wolves and learn riding as orcs do, Alliance ones horses
-- as humans do: the same sides as GetReputationRaceMask. Bit 32 is both Darkfallen, who share one mask.
SET @HORDE := 256 | 8192 | 16384 | 32768 | 65536 | 524288 | 2097152 | 134217728 | 536870912 | 2147483648; -- 9, 14-17, 20, 22, 28, 30, 32
SET @ALLIANCE := 2048 | 4096 | 131072 | 262144 | 1048576 | 4194304 | 8388608 | 16777216 | 268435456 | 1073741824 | 2147483648; -- 12, 13, 18, 19, 21, 23-25, 29, 31, 32

-- 3161 wolf vendor, 4020 wolf riding trainer. Rows for the other races (value 1789) stay as they are.
UPDATE `conditions` SET `ConditionValue1` = `ConditionValue1` | @HORDE
WHERE `SourceTypeOrReferenceId` IN (14, 15) AND `SourceGroup` IN (3161, 4020) AND `ConditionTypeOrReference` = 16 AND `ConditionValue1` & 0x7FF = 2;

-- 4004 horse vendors, 4018 horse riding trainer. Rows for the other races (value 1790) stay as they are.
UPDATE `conditions` SET `ConditionValue1` = `ConditionValue1` | @ALLIANCE
WHERE `SourceTypeOrReferenceId` IN (14, 15) AND `SourceGroup` IN (4004, 4018) AND `ConditionTypeOrReference` = 16 AND `ConditionValue1` & 0x7FF = 1;
