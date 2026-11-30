-- The rest of the mainline move catalog, from Pokemon Showdown. Written by tools/import_moves_complete.py;
-- re-run the tool instead of editing. Safe to run repeatedly.

DELETE FROM `battlemon_moves` WHERE `internal_name` IN ('ALLURINGVOICE', 'AQUASTEP', 'ARMORCANNON', 'AXEKICK', 'BADDYBAD', 'BARBBARRAGE', 'BITTERMALICE', 'BLAZINGTORQUE', 'BLEAKWINDSTORM', 'BOUNCYBUBBLE', 'BURNINGBULWARK', 'BUZZYBUZZ', 'CEASELESSEDGE', 'CHILLINGWATER', 'CHILLYRECEPTION', 'CHLOROBLAST', 'COLLISIONCOURSE', 'COMBATTORQUE', 'COMEUPPANCE', 'DIRECLAW', 'DOODLE', 'DOUBLESHOCK', 'DRAGONCHEER', 'ELECTRODRIFT', 'ELECTROSHOT', 'ESPERWING', 'FICKLEBEAM', 'FILLETAWAY', 'FLOATYFALL', 'FREEZYFROST', 'GLAIVERUSH', 'GLITZYGLOW', 'HARDPRESS', 'HEADLONGRUSH', 'HYDROSTEAM', 'ICESPINNER', 'INFERNALPARADE', 'IVYCUDGEL', 'LASTRESPECTS', 'LUMINACRASH', 'LUNARBLESSING', 'MAGICALTORQUE', 'MAKEITRAIN', 'MATCHAGOTCHA', 'MORTALSPIN', 'MYSTICALPOWER', 'NIHILLIGHT', 'NOXIOUSTORQUE', 'ORDERUP', 'PIKAPAPOW', 'POPULATIONBOMB', 'POUNCE', 'POWERSHIFT', 'PSYBLADE', 'PSYCHICNOISE', 'PSYSHIELDBASH', 'RAGEFIST', 'RAGINGBULL', 'RAGINGFURY', 'REVIVALBLESSING', 'RUINATION', 'SALTCURE', 'SANDSEARSTORM', 'SAPPYSEED', 'SHEDTAIL', 'SILKTRAP', 'SIZZLYSLIDE', 'SNOWSCAPE', 'SPARKLYSWIRL', 'SPICYEXTRACT', 'SPINOUT', 'SPLISHYSPLASH', 'SPRINGTIDESTORM', 'STONEAXE', 'STRUGGLE', 'SUPERCELLSLAM', 'SYRUPBOMB', 'TAKEHEART', 'TEMPERFLARE', 'TERABLAST', 'TERASTARSTORM', 'THUNDERCLAP', 'TIDYUP', 'TORCHSONG', 'TRAILBLAZE', 'TRIPLEARROWS', 'UPPERHAND', 'VEEVEEVOLLEY', 'WAVECRASH', 'WICKEDTORQUE', 'WILDBOLTSTORM', 'ZIPPYZAP');
SET @id := (SELECT COALESCE(MAX(`id`), 0) FROM `battlemon_moves`);
INSERT INTO `battlemon_moves` (`id`, `internal_name`, `name`, `type`, `move_category`, `power`, `accuracy`, `pp`, `target`, `function_code`, `flags`, `priority`, `effect_chance`, `description`) VALUES
(@id := @id + 1, 'ALLURINGVOICE', 'Alluring Voice', 'FAIRY', 'Special', 80, 100, 10, 'NearOther', 'ConfuseTargetIfTargetStatsRaisedThisTurn', 'CanProtect,CanMirrorMove,Sound', 0, 0, '100% confuse target that had a stat rise this turn.'),
(@id := @id + 1, 'AQUASTEP', 'Aqua Step', 'WATER', 'Physical', 80, 100, 10, 'NearOther', 'RaiseUserSpeed1', 'Contact,CanProtect,CanMirrorMove,Dance', 0, 100, '100% chance to raise the user''s Speed by 1.'),
(@id := @id + 1, 'ARMORCANNON', 'Armor Cannon', 'FIRE', 'Special', 120, 100, 5, 'NearOther', 'LowerUserDefSpDef1', 'CanProtect,CanMirrorMove', 0, 0, 'Lowers the user''s Defense and Sp. Def by 1.'),
(@id := @id + 1, 'AXEKICK', 'Axe Kick', 'FIGHTING', 'Physical', 120, 90, 10, 'NearOther', 'ConfuseTargetCrashDamageIfFails', 'Contact,CanProtect,CanMirrorMove', 0, 30, '30% confusion. User loses 50% max HP if miss.'),
(@id := @id + 1, 'BADDYBAD', 'Baddy Bad', 'DARK', 'Special', 80, 95, 15, 'NearOther', 'StartWeakenPhysicalDamageAgainstUserSideDamagingMove', 'CanProtect,CanMirrorMove', 0, 0, 'Summons Reflect.'),
(@id := @id + 1, 'BARBBARRAGE', 'Barb Barrage', 'POISON', 'Physical', 60, 100, 10, 'NearOther', 'PoisonTargetDoublePowerIfTargetPoisoned', 'CanProtect,CanMirrorMove', 0, 50, '50% psn. 2x power if target already poisoned.'),
(@id := @id + 1, 'BITTERMALICE', 'Bitter Malice', 'GHOST', 'Special', 75, 100, 10, 'NearOther', 'LowerTargetAttack1', 'CanProtect,CanMirrorMove', 0, 100, '100% chance to lower the target''s Attack by 1.'),
(@id := @id + 1, 'BLAZINGTORQUE', 'Blazing Torque', 'FIRE', 'Physical', 80, 100, 10, 'NearOther', 'BurnTarget', 'CanProtect', 0, 30, '30% chance to burn the target.'),
(@id := @id + 1, 'BLEAKWINDSTORM', 'Bleakwind Storm', 'FLYING', 'Special', 100, 80, 10, 'AllNearFoes', 'LowerTargetSpeed1AlwaysHitsInRain', 'CanProtect,CanMirrorMove,Wind', 0, 30, '30% to lower foe(s) Speed by 1. Rain: can''t miss.'),
(@id := @id + 1, 'BOUNCYBUBBLE', 'Bouncy Bubble', 'WATER', 'Special', 60, 100, 20, 'NearOther', 'HealUserByHalfOfDamageDone', 'CanProtect,CanMirrorMove', 0, 0, 'User recovers 50% of the damage dealt.'),
(@id := @id + 1, 'BURNINGBULWARK', 'Burning Bulwark', 'FIRE', 'Status', 0, 0, 10, 'User', 'ProtectUserBurningBulwark', '', 4, 0, 'Protects from damaging attacks. Contact: burn.'),
(@id := @id + 1, 'BUZZYBUZZ', 'Buzzy Buzz', 'ELECTRIC', 'Special', 60, 100, 20, 'NearOther', 'ParalyzeTarget', 'CanProtect,CanMirrorMove', 0, 100, '100% chance to paralyze the foe.'),
(@id := @id + 1, 'CEASELESSEDGE', 'Ceaseless Edge', 'DARK', 'Physical', 65, 90, 15, 'NearOther', 'AddSpikesToFoeSideDamagingMove', 'Contact,CanProtect,CanMirrorMove,Slicing', 0, 0, 'Sets a layer of Spikes on the opposing side.'),
(@id := @id + 1, 'CHILLINGWATER', 'Chilling Water', 'WATER', 'Special', 50, 100, 20, 'NearOther', 'LowerTargetAttack1', 'CanProtect,CanMirrorMove', 0, 100, '100% chance to lower the target''s Attack by 1.'),
(@id := @id + 1, 'CHILLYRECEPTION', 'Chilly Reception', 'ICE', 'Status', 0, 0, 10, 'BothSides', 'StartHailWeatherSwitchOutUser', '', 0, 0, 'Starts Snow. User switches out.'),
(@id := @id + 1, 'CHLOROBLAST', 'Chloroblast', 'GRASS', 'Special', 150, 95, 5, 'NearOther', 'UserLosesHalfOfTotalHP', 'CanProtect,CanMirrorMove', 0, 0, 'User loses 50% max HP.'),
(@id := @id + 1, 'COLLISIONCOURSE', 'Collision Course', 'FIGHTING', 'Physical', 100, 100, 5, 'NearOther', 'IncreasePowerIfSuperEffective', 'Contact,CanProtect,CanMirrorMove', 0, 0, 'Deals 1.3333x damage with supereffective hits.'),
(@id := @id + 1, 'COMBATTORQUE', 'Combat Torque', 'FIGHTING', 'Physical', 100, 100, 10, 'NearOther', 'ParalyzeTarget', 'CanProtect', 0, 30, '30% chance to paralyze the target.'),
(@id := @id + 1, 'COMEUPPANCE', 'Comeuppance', 'DARK', 'Physical', 1, 100, 10, 'NearOther', 'CounterDamagePlusHalf', 'Contact,CanProtect,CanMirrorMove', 0, 0, 'If hit by an attack, returns 1.5x damage.'),
(@id := @id + 1, 'DIRECLAW', 'Dire Claw', 'POISON', 'Physical', 80, 100, 15, 'NearOther', 'PoisonParalyzeOrSleepTarget', 'Contact,CanProtect,CanMirrorMove', 0, 50, '50% chance to sleep, poison, or paralyze target.'),
(@id := @id + 1, 'DOODLE', 'Doodle', 'NORMAL', 'Status', 0, 100, 10, 'NearFoe', 'SetUserAndAllyAbilityToTargetAbility', '', 0, 0, 'User and ally''s Abilities become target''s Ability.'),
(@id := @id + 1, 'DOUBLESHOCK', 'Double Shock', 'ELECTRIC', 'Physical', 120, 100, 5, 'NearOther', 'UserLosesElectricType', 'Contact,CanProtect,CanMirrorMove', 0, 0, 'User''s Electric type: typeless; must be Electric.'),
(@id := @id + 1, 'DRAGONCHEER', 'Dragon Cheer', 'DRAGON', 'Status', 0, 0, 15, 'NearAlly', 'RaiseAllyCriticalHitRate', '', 0, 0, 'Ally: Crit ratio +1, or +2 if ally is Dragon type.'),
(@id := @id + 1, 'ELECTRODRIFT', 'Electro Drift', 'ELECTRIC', 'Special', 100, 100, 5, 'NearOther', 'IncreasePowerIfSuperEffective', 'Contact,CanProtect,CanMirrorMove', 0, 0, 'Deals 1.3333x damage with supereffective hits.'),
(@id := @id + 1, 'ELECTROSHOT', 'Electro Shot', 'ELECTRIC', 'Special', 130, 100, 10, 'NearOther', 'TwoTurnAttackChargeRaiseUserSpAtk1OneTurnInRain', 'CanProtect,CanMirrorMove', 0, 0, 'Raises Sp. Atk by 1, hits turn 2. Rain: no charge.'),
(@id := @id + 1, 'ESPERWING', 'Esper Wing', 'PSYCHIC', 'Special', 80, 100, 10, 'NearOther', 'RaiseUserSpeed1', 'CanProtect,CanMirrorMove,HighCriticalHitRate', 0, 100, '100% chance to raise user Speed by 1. High crit.'),
(@id := @id + 1, 'FICKLEBEAM', 'Fickle Beam', 'DRAGON', 'Special', 80, 100, 5, 'NearOther', 'RandomlyDoublePower', 'CanProtect,CanMirrorMove', 0, 0, 'Has a 30% chance this move''s power is doubled.'),
(@id := @id + 1, 'FILLETAWAY', 'Fillet Away', 'NORMAL', 'Status', 0, 0, 10, 'User', 'RaiseUserAtkSpAtkSpd2LoseHalfOfTotalHP', '', 0, 0, '+2 Attack, Sp. Atk, Speed for 1/2 user''s max HP.'),
(@id := @id + 1, 'FLOATYFALL', 'Floaty Fall', 'FLYING', 'Physical', 90, 95, 15, 'NearOther', 'FlinchTarget', 'Contact,CanProtect,CanMirrorMove', 0, 30, '30% chance to make the target flinch.'),
(@id := @id + 1, 'FREEZYFROST', 'Freezy Frost', 'ICE', 'Special', 100, 90, 10, 'NearOther', 'ResetAllBattlersStatStages', 'CanProtect,CanMirrorMove', 0, 0, 'Eliminates all stat changes.'),
(@id := @id + 1, 'GLAIVERUSH', 'Glaive Rush', 'DRAGON', 'Physical', 120, 100, 5, 'NearOther', 'UserVulnerableUntilNextAction', 'Contact,CanProtect,CanMirrorMove', 0, 0, 'User takes sure-hit 2x damage until its next turn.'),
(@id := @id + 1, 'GLITZYGLOW', 'Glitzy Glow', 'PSYCHIC', 'Special', 80, 95, 15, 'NearOther', 'StartWeakenSpecialDamageAgainstUserSideDamagingMove', 'CanProtect,CanMirrorMove', 0, 0, 'Summons Light Screen.'),
(@id := @id + 1, 'HARDPRESS', 'Hard Press', 'STEEL', 'Physical', 1, 100, 10, 'NearOther', 'PowerHigherWithTargetHPMax100', 'Contact,CanProtect,CanMirrorMove', 0, 0, 'More power the more HP the target has left.'),
(@id := @id + 1, 'HEADLONGRUSH', 'Headlong Rush', 'GROUND', 'Physical', 120, 100, 5, 'NearOther', 'LowerUserDefSpDef1', 'Contact,CanProtect,CanMirrorMove,Punching', 0, 0, 'Lowers the user''s Defense and Sp. Def by 1.'),
(@id := @id + 1, 'HYDROSTEAM', 'Hydro Steam', 'WATER', 'Special', 80, 100, 15, 'NearOther', 'IncreasePowerInSun', 'CanProtect,CanMirrorMove,ThawsUser', 0, 0, 'During Sun: 1.5x damage instead of half.'),
(@id := @id + 1, 'ICESPINNER', 'Ice Spinner', 'ICE', 'Physical', 80, 100, 15, 'NearOther', 'RemoveTerrainDamagingMove', 'Contact,CanProtect,CanMirrorMove', 0, 0, 'Ends the effects of terrain.'),
(@id := @id + 1, 'INFERNALPARADE', 'Infernal Parade', 'GHOST', 'Special', 60, 100, 15, 'NearOther', 'BurnTargetDoublePowerIfTargetStatusProblem', 'CanProtect,CanMirrorMove', 0, 30, '30% burn. 2x power if target is already statused.'),
(@id := @id + 1, 'IVYCUDGEL', 'Ivy Cudgel', 'GRASS', 'Physical', 100, 100, 10, 'NearOther', 'TypeDependsOnUserOgerponForm', 'CanProtect,CanMirrorMove,HighCriticalHitRate', 0, 0, 'High critical hit ratio. Type depends on user''s form.'),
(@id := @id + 1, 'LASTRESPECTS', 'Last Respects', 'GHOST', 'Physical', 50, 100, 10, 'NearOther', 'PowerHigherWithFaintedAllies', 'CanProtect,CanMirrorMove', 0, 0, '+50 power for each time a party member fainted.'),
(@id := @id + 1, 'LUMINACRASH', 'Lumina Crash', 'PSYCHIC', 'Special', 80, 100, 10, 'NearOther', 'LowerTargetSpDef2', 'CanProtect,CanMirrorMove', 0, 100, '100% chance to lower the target''s Sp. Def by 2.'),
(@id := @id + 1, 'LUNARBLESSING', 'Lunar Blessing', 'PSYCHIC', 'Status', 0, 0, 5, 'UserAndAllies', 'HealUserAndAlliesQuarterOfTotalHPCureStatus', '', 0, 0, 'User and allies: healed 1/4 max HP, status cured.'),
(@id := @id + 1, 'MAGICALTORQUE', 'Magical Torque', 'FAIRY', 'Physical', 100, 100, 10, 'NearOther', 'ConfuseTarget', 'CanProtect', 0, 30, '30% chance to confuse the target.'),
(@id := @id + 1, 'MAKEITRAIN', 'Make It Rain', 'STEEL', 'Special', 120, 100, 5, 'AllNearFoes', 'LowerUserSpAtk1', 'CanProtect,CanMirrorMove', 0, 0, 'Lowers the user''s Sp. Atk by 1. Hits foe(s).'),
(@id := @id + 1, 'MATCHAGOTCHA', 'Matcha Gotcha', 'GRASS', 'Special', 80, 90, 15, 'AllNearFoes', 'HealUserByHalfOfDamageDoneBurnTarget', 'CanProtect,CanMirrorMove,ThawsUser', 0, 0, '20% burn. Recovers 50% dmg dealt. Thaws foe(s).'),
(@id := @id + 1, 'MORTALSPIN', 'Mortal Spin', 'POISON', 'Physical', 30, 100, 15, 'AllNearFoes', 'PoisonTargetRemoveUserBindingAndEntryHazards', 'Contact,CanProtect,CanMirrorMove', 0, 0, 'Poisons foes, frees user from hazards/bind/leech.'),
(@id := @id + 1, 'MYSTICALPOWER', 'Mystical Power', 'PSYCHIC', 'Special', 70, 90, 10, 'NearOther', 'RaiseUserSpAtk1', 'CanProtect,CanMirrorMove', 0, 100, '100% chance to raise the user''s Sp. Atk by 1.'),
(@id := @id + 1, 'NIHILLIGHT', 'Nihil Light', 'DRAGON', 'Special', 100, 100, 10, 'AllNearFoes', 'IgnoreTargetDefSpDefEvaStatStages', 'CanProtect,CanMirrorMove', 0, 0, ''),
(@id := @id + 1, 'NOXIOUSTORQUE', 'Noxious Torque', 'POISON', 'Physical', 100, 100, 10, 'NearOther', 'PoisonTarget', 'CanProtect', 0, 30, '30% chance to poison the target.'),
(@id := @id + 1, 'ORDERUP', 'Order Up', 'DRAGON', 'Physical', 80, 100, 10, 'NearOther', 'None', 'CanProtect', 0, 0, 'Curly|Droopy|Stretchy eaten: +1 Atk|Def|Spe.'),
(@id := @id + 1, 'PIKAPAPOW', 'Pika Papow', 'ELECTRIC', 'Special', 1, 0, 20, 'NearOther', 'PowerHigherWithUserHappiness', 'CanProtect,CanMirrorMove', 0, 0, 'Max happiness: 102 power. Can''t miss.'),
(@id := @id + 1, 'POPULATIONBOMB', 'Population Bomb', 'NORMAL', 'Physical', 20, 90, 10, 'NearOther', 'HitTenTimes', 'Contact,CanProtect,CanMirrorMove,Slicing', 0, 0, 'Hits 10 times. Each hit can miss.'),
(@id := @id + 1, 'POUNCE', 'Pounce', 'BUG', 'Physical', 50, 100, 20, 'NearOther', 'LowerTargetSpeed1', 'Contact,CanProtect,CanMirrorMove', 0, 100, '100% chance to lower the target''s Speed by 1.'),
(@id := @id + 1, 'POWERSHIFT', 'Power Shift', 'NORMAL', 'Status', 0, 0, 10, 'User', 'UserSwapBaseAtkDef', '', 0, 0, 'Switches user''s Attack and Defense stats.'),
(@id := @id + 1, 'PSYBLADE', 'Psyblade', 'PSYCHIC', 'Physical', 80, 100, 15, 'NearOther', 'IncreasePowerInElectricTerrain', 'Contact,CanProtect,CanMirrorMove,Slicing', 0, 0, 'During Electric Terrain: 1.5x power.'),
(@id := @id + 1, 'PSYCHICNOISE', 'Psychic Noise', 'PSYCHIC', 'Special', 75, 100, 10, 'NearOther', 'DisableTargetHealingMoves2Turns', 'CanProtect,CanMirrorMove,Sound', 0, 100, 'For 2 turns, the target is prevented from healing.'),
(@id := @id + 1, 'PSYSHIELDBASH', 'Psyshield Bash', 'PSYCHIC', 'Physical', 70, 90, 10, 'NearOther', 'RaiseUserDefense1', 'Contact,CanProtect,CanMirrorMove', 0, 100, '100% chance to raise the user''s Defense by 1.'),
(@id := @id + 1, 'RAGEFIST', 'Rage Fist', 'GHOST', 'Physical', 50, 100, 10, 'NearOther', 'PowerHigherWithUserTimesHit', 'Contact,CanProtect,CanMirrorMove,Punching', 0, 0, '+50 power for each time user was hit. Max 6 hits.'),
(@id := @id + 1, 'RAGINGBULL', 'Raging Bull', 'NORMAL', 'Physical', 90, 100, 10, 'NearOther', 'RemoveScreensTypeDependsOnUserForm', 'Contact,CanProtect,CanMirrorMove', 0, 0, 'Destroys screens. Type depends on user''s form.'),
(@id := @id + 1, 'RAGINGFURY', 'Raging Fury', 'FIRE', 'Physical', 120, 100, 10, 'RandomNearFoe', 'MultiTurnAttackConfuseUserAtEnd', 'CanProtect,CanMirrorMove', 0, 0, 'Lasts 2-3 turns. Confuses the user afterwards.'),
(@id := @id + 1, 'REVIVALBLESSING', 'Revival Blessing', 'NORMAL', 'Status', 0, 0, 1, 'User', 'RevivePokemonHalfHP', '', 0, 0, 'Revives a fainted Pokemon to 50% HP.'),
(@id := @id + 1, 'RUINATION', 'Ruination', 'DARK', 'Special', 1, 90, 10, 'NearOther', 'FixedDamageHalfTargetHP', 'CanProtect,CanMirrorMove', 0, 0, 'Does damage equal to 1/2 target''s current HP.'),
(@id := @id + 1, 'SALTCURE', 'Salt Cure', 'ROCK', 'Physical', 40, 100, 15, 'NearOther', 'StartSaltCureTarget', 'CanProtect,CanMirrorMove', 0, 0, 'Deals 1/8 max HP each turn; 1/4 on Steel, Water.'),
(@id := @id + 1, 'SANDSEARSTORM', 'Sandsear Storm', 'GROUND', 'Special', 100, 80, 10, 'AllNearFoes', 'BurnTargetAlwaysHitsInRain', 'CanProtect,CanMirrorMove,Wind', 0, 20, '20% chance to burn foe(s). Can''t miss in rain.'),
(@id := @id + 1, 'SAPPYSEED', 'Sappy Seed', 'GRASS', 'Physical', 100, 90, 10, 'NearOther', 'StartLeechSeedTarget', 'CanProtect,CanMirrorMove', 0, 0, 'Summons Leech Seed.'),
(@id := @id + 1, 'SHEDTAIL', 'Shed Tail', 'NORMAL', 'Status', 0, 0, 10, 'User', 'UserMakeSubstituteSwitchOut', '', 0, 0, 'User takes 1/2 its max HP to pass a substitute.'),
(@id := @id + 1, 'SILKTRAP', 'Silk Trap', 'BUG', 'Status', 0, 0, 10, 'User', 'ProtectUserSilkTrap', '', 4, 0, 'Protects from damaging attacks. Contact: -1 Spe.'),
(@id := @id + 1, 'SIZZLYSLIDE', 'Sizzly Slide', 'FIRE', 'Physical', 60, 100, 20, 'NearOther', 'BurnTarget', 'Contact,CanProtect,CanMirrorMove,ThawsUser', 0, 100, '100% chance to burn the foe.'),
(@id := @id + 1, 'SNOWSCAPE', 'Snowscape', 'ICE', 'Status', 0, 0, 10, 'BothSides', 'StartHailWeather', '', 0, 0, 'For 5 turns, snow falls. Ice: 1.5x Def.'),
(@id := @id + 1, 'SPARKLYSWIRL', 'Sparkly Swirl', 'FAIRY', 'Special', 120, 85, 5, 'NearOther', 'CureUserPartyStatus', 'CanProtect,CanMirrorMove', 0, 0, 'Cures the user''s party of all status conditions.'),
(@id := @id + 1, 'SPICYEXTRACT', 'Spicy Extract', 'GRASS', 'Status', 0, 0, 15, 'NearOther', 'RaiseTargetAttack2LowerTargetDefense2', 'CanProtect,CanMirrorMove', 0, 0, 'Raises target''s Atk by 2 and lowers its Def by 2.'),
(@id := @id + 1, 'SPINOUT', 'Spin Out', 'STEEL', 'Physical', 100, 100, 5, 'NearOther', 'LowerUserSpeed2', 'Contact,CanProtect,CanMirrorMove', 0, 0, 'Lowers the user''s Speed by 2.'),
(@id := @id + 1, 'SPLISHYSPLASH', 'Splishy Splash', 'WATER', 'Special', 90, 100, 15, 'AllNearFoes', 'ParalyzeTarget', 'CanProtect,CanMirrorMove', 0, 30, '30% chance to paralyze the target.'),
(@id := @id + 1, 'SPRINGTIDESTORM', 'Springtide Storm', 'FAIRY', 'Special', 100, 80, 5, 'AllNearFoes', 'LowerTargetAttack1', 'CanProtect,CanMirrorMove,Wind', 0, 30, '30% chance to lower the foe(s) Attack by 1.'),
(@id := @id + 1, 'STONEAXE', 'Stone Axe', 'ROCK', 'Physical', 65, 90, 15, 'NearOther', 'AddStealthRocksToFoeSideDamagingMove', 'Contact,CanProtect,CanMirrorMove,Slicing', 0, 0, 'Sets Stealth Rock on the target''s side.'),
(@id := @id + 1, 'STRUGGLE', 'Struggle', 'NORMAL', 'Physical', 50, 0, 1, 'RandomNearFoe', 'StruggleRecoil', 'Contact,CanProtect', 0, 0, 'User loses 1/4 of its max HP.'),
(@id := @id + 1, 'SUPERCELLSLAM', 'Supercell Slam', 'ELECTRIC', 'Physical', 100, 95, 15, 'NearOther', 'CrashDamageIfFails', 'Contact,CanProtect,CanMirrorMove', 0, 0, 'User is hurt by 50% of its max HP if it misses.'),
(@id := @id + 1, 'SYRUPBOMB', 'Syrup Bomb', 'GRASS', 'Special', 60, 85, 10, 'NearOther', 'StartLowerTargetSpeed1EachTurn', 'CanProtect,CanMirrorMove,Bomb', 0, 0, 'Target''s Speed is lowered by 1 stage for 3 turns.'),
(@id := @id + 1, 'TAKEHEART', 'Take Heart', 'PSYCHIC', 'Status', 0, 0, 15, 'User', 'RaiseUserSpAtkSpDef1CureStatus', '', 0, 0, 'Cures user''s status, raises Sp. Atk, Sp. Def by 1.'),
(@id := @id + 1, 'TEMPERFLARE', 'Temper Flare', 'FIRE', 'Physical', 75, 100, 10, 'NearOther', 'DoublePowerIfUserLastMoveFailed', 'Contact,CanProtect,CanMirrorMove', 0, 0, 'Power doubles if the user''s last move failed.'),
(@id := @id + 1, 'TERABLAST', 'Tera Blast', 'NORMAL', 'Special', 80, 100, 10, 'NearOther', 'None', 'CanProtect,CanMirrorMove', 0, 0, 'If Terastallized: Phys. if Atk > SpA, type = Tera.'),
(@id := @id + 1, 'TERASTARSTORM', 'Tera Starstorm', 'NORMAL', 'Special', 120, 100, 5, 'NearOther', 'None', 'CanProtect,CanMirrorMove', 0, 0, 'Terapagos-Stellar: Stellar type, hits both foes.'),
(@id := @id + 1, 'THUNDERCLAP', 'Thunderclap', 'ELECTRIC', 'Special', 70, 100, 5, 'NearOther', 'FailsIfTargetActed', 'CanProtect,CanMirrorMove', 1, 0, 'Usually goes first. Fails if target is not attacking.'),
(@id := @id + 1, 'TIDYUP', 'Tidy Up', 'NORMAL', 'Status', 0, 0, 10, 'User', 'RaiseUserAtkSpd1RemoveHazardsAndSubstitutes', '', 0, 0, 'User +1 Atk, Spe. Clears all substitutes/hazards.'),
(@id := @id + 1, 'TORCHSONG', 'Torch Song', 'FIRE', 'Special', 80, 100, 10, 'NearOther', 'RaiseUserSpAtk1', 'CanProtect,CanMirrorMove,Sound', 0, 100, '100% chance to raise the user''s Sp. Atk by 1.'),
(@id := @id + 1, 'TRAILBLAZE', 'Trailblaze', 'GRASS', 'Physical', 50, 100, 20, 'NearOther', 'RaiseUserSpeed1', 'Contact,CanProtect,CanMirrorMove', 0, 100, '100% chance to raise the user''s Speed by 1.'),
(@id := @id + 1, 'TRIPLEARROWS', 'Triple Arrows', 'FIGHTING', 'Physical', 90, 100, 10, 'NearOther', 'LowerTargetDefense1FlinchTargetTripleArrows', 'CanProtect,CanMirrorMove,HighCriticalHitRate', 0, 0, 'High crit. Target: 50% -1 Defense, 30% flinch.'),
(@id := @id + 1, 'UPPERHAND', 'Upper Hand', 'FIGHTING', 'Physical', 65, 100, 15, 'NearOther', 'FlinchTargetFailsIfTargetActed', 'Contact,CanProtect,CanMirrorMove', 3, 100, '100% flinch. Fails unless target using priority attack.'),
(@id := @id + 1, 'VEEVEEVOLLEY', 'Veevee Volley', 'NORMAL', 'Physical', 1, 0, 20, 'NearOther', 'PowerHigherWithUserHappiness', 'Contact,CanProtect,CanMirrorMove', 0, 0, 'Max happiness: 102 power. Can''t miss.'),
(@id := @id + 1, 'WAVECRASH', 'Wave Crash', 'WATER', 'Physical', 120, 100, 10, 'NearOther', 'RecoilThirdOfDamageDealt', 'Contact,CanProtect,CanMirrorMove', 0, 0, 'Has 33% recoil.'),
(@id := @id + 1, 'WICKEDTORQUE', 'Wicked Torque', 'DARK', 'Physical', 80, 100, 10, 'NearOther', 'SleepTarget', 'CanProtect', 0, 10, '10% chance to cause the target to fall asleep.'),
(@id := @id + 1, 'WILDBOLTSTORM', 'Wildbolt Storm', 'ELECTRIC', 'Special', 100, 80, 10, 'AllNearFoes', 'ParalyzeTargetAlwaysHitsInRain', 'CanProtect,CanMirrorMove,Wind', 0, 20, '20% chance to paralyze foe(s). Rain: can''t miss.'),
(@id := @id + 1, 'ZIPPYZAP', 'Zippy Zap', 'ELECTRIC', 'Physical', 80, 100, 10, 'NearOther', 'RaiseUserEvasion1', 'Contact,CanProtect,CanMirrorMove', 2, 100, 'Goes first. Raises user''s evasion by 1.');

-- Gen 9 numbers for moves the catalog already had.
UPDATE `battlemon_moves` SET `pp` = 20, `priority` = 1, `accuracy` = 100 WHERE `internal_name` = 'POWDER';
UPDATE `battlemon_moves` SET `pp` = 5, `priority` = 0, `accuracy` = 100, `power` = 75 WHERE `internal_name` = 'WICKEDBLOW';
UPDATE `battlemon_moves` SET `pp` = 5, `priority` = 0, `accuracy` = 0 WHERE `internal_name` = 'ROOST';
UPDATE `battlemon_moves` SET `pp` = 20, `priority` = 0, `accuracy` = 100, `power` = 55 WHERE `internal_name` = 'GRASSYGLIDE';
UPDATE `battlemon_moves` SET `pp` = 5, `priority` = 0, `accuracy` = 0 WHERE `internal_name` = 'SHOREUP';
UPDATE `battlemon_moves` SET `pp` = 5, `priority` = 0, `accuracy` = 100, `power` = 120 WHERE `internal_name` = 'GLACIALLANCE';
UPDATE `battlemon_moves` SET `pp` = 5, `priority` = 0, `accuracy` = 0 WHERE `internal_name` = 'MILKDRINK';
UPDATE `battlemon_moves` SET `pp` = 5, `priority` = 0, `accuracy` = 0 WHERE `internal_name` = 'RECOVER';
UPDATE `battlemon_moves` SET `pp` = 5, `priority` = 0, `accuracy` = 0 WHERE `internal_name` = 'SLACKOFF';
UPDATE `battlemon_moves` SET `pp` = 5, `priority` = 0, `accuracy` = 0 WHERE `internal_name` = 'SOFTBOILED';
UPDATE `battlemon_moves` SET `pp` = 20, `priority` = 0, `accuracy` = 0 WHERE `internal_name` = 'SWORDSDANCE';
UPDATE `battlemon_moves` SET `pp` = 5, `priority` = 0, `accuracy` = 100, `power` = 95 WHERE `internal_name` = 'LUSTERPURGE';
UPDATE `battlemon_moves` SET `pp` = 5, `priority` = 0, `accuracy` = 100, `power` = 95 WHERE `internal_name` = 'MISTBALL';
UPDATE `battlemon_moves` SET `pp` = 5, `priority` = 0, `accuracy` = 0 WHERE `internal_name` = 'REST';
UPDATE `battlemon_moves` SET `pp` = 10, `priority` = 0, `accuracy` = 0 WHERE `internal_name` = 'WONDERROOM';
