-- Blood Curse links Worgen Form Visual. Running Wild and Eternal Curse use the same missing transform.
-- Shadowfang Wolfguard (3854) resolves to the standard black Worgen display (203).
UPDATE `spell_dbc` SET `EffectMiscValue_1` = 3854
WHERE `ID` = 563124 AND `EffectAura_1` = 56 AND `EffectMiscValue_1` = 56332;

UPDATE `spell_dbc` SET `EffectMiscValue_2` = 3854
WHERE `ID` = 800175 AND `EffectAura_2` = 56 AND `EffectMiscValue_2` = 56332;

UPDATE `spell_dbc` SET `EffectMiscValue_3` = 3854
WHERE `ID` = 800157 AND `EffectAura_3` = 56 AND `EffectMiscValue_3` = 56332;
