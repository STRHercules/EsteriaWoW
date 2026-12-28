-- Mastercraft puts this invisible cooking fire under the player, so it must not burn whoever stands in it.
UPDATE `gameobject_template` SET `ScriptName` = '' WHERE `entry` = 184911 AND `ScriptName` = 'go_flames';
