-- Gen 8-9 held items (acore_world): the seven the catalog lacked, and shop entries (Battlemon Points) for them, the
-- 18 Gems, Quick Claw and Utility Umbrella. Their battle effects are in the engine (BattlemonHeldItems.h
-- Kind::Battle). Safe to run repeatedly.

DELETE FROM `battlemon_items` WHERE `internal_name` IN
  ('BOOSTERENERGY', 'COVERTCLOAK', 'LOADEDDICE', 'CLEARAMULET', 'MIRRORHERB', 'PUNCHINGGLOVE', 'ABILITYSHIELD');
INSERT INTO `battlemon_items` (`id`, `internal_name`, `name`, `name_plural`, `pocket`, `price`, `field_use`, `battle_use`,
  `flags`, `heal_amount`, `description`) VALUES
(696, 'BOOSTERENERGY', 'Booster Energy', 'Booster Energies', 1, 3000, NULL, NULL, 'Fling_30', NULL,
 'Encapsulated energy that activates the holder''s Protosynthesis or Quark Drive without sun or Electric Terrain. Used up once activated.'),
(697, 'COVERTCLOAK', 'Covert Cloak', 'Covert Cloaks', 1, 3000, NULL, NULL, 'Fling_30', NULL,
 'A hooded cloak that conceals the holder, protecting it from the additional effects of moves.'),
(698, 'LOADEDDICE', 'Loaded Dice', 'Loaded Dice', 1, 3000, NULL, NULL, 'Fling_30', NULL,
 'Dice that always roll high. Moves that strike several times hit at least four times.'),
(699, 'CLEARAMULET', 'Clear Amulet', 'Clear Amulets', 1, 3000, NULL, NULL, 'Fling_30', NULL,
 'A clear, sparkling amulet that stops other Pokemon from lowering the holder''s stats.'),
(700, 'MIRRORHERB', 'Mirror Herb', 'Mirror Herbs', 1, 3000, NULL, NULL, 'Fling_30', NULL,
 'A mysterious herb. When an opponent raises its stats, the holder copies those stat increases. Used up once.'),
(701, 'PUNCHINGGLOVE', 'Punching Glove', 'Punching Gloves', 1, 3000, NULL, NULL, 'Fling_30', NULL,
 'A protective glove that powers up punching moves and keeps the holder from making contact with them.'),
(702, 'ABILITYSHIELD', 'Ability Shield', 'Ability Shields', 1, 3000, NULL, NULL, 'Fling_30', NULL,
 'A shield that stops the holder''s Ability from being changed or suppressed.');

DELETE FROM `battlemon_shop` WHERE `item_internal_name` IN
  ('BOOSTERENERGY', 'COVERTCLOAK', 'LOADEDDICE', 'CLEARAMULET', 'MIRRORHERB', 'PUNCHINGGLOVE', 'ABILITYSHIELD',
   'QUICKCLAW', 'UTILITYUMBRELLA', 'NORMALGEM', 'FIREGEM', 'WATERGEM', 'ELECTRICGEM', 'GRASSGEM', 'ICEGEM',
   'FIGHTINGGEM', 'POISONGEM', 'GROUNDGEM', 'FLYINGGEM', 'PSYCHICGEM', 'BUGGEM', 'ROCKGEM', 'GHOSTGEM', 'DRAGONGEM',
   'DARKGEM', 'STEELGEM', 'FAIRYGEM');
INSERT INTO `battlemon_shop` (`item_internal_name`, `cost`, `sort_order`) VALUES
('BOOSTERENERGY', 300, 2206),
('COVERTCLOAK', 300, 2207),
('LOADEDDICE', 300, 2208),
('CLEARAMULET', 300, 2209),
('MIRRORHERB', 300, 2210),
('PUNCHINGGLOVE', 300, 2211),
('ABILITYSHIELD', 300, 2212),
('QUICKCLAW', 200, 2213),
('UTILITYUMBRELLA', 200, 2214),
('NORMALGEM', 80, 2215),
('FIREGEM', 80, 2216),
('WATERGEM', 80, 2217),
('ELECTRICGEM', 80, 2218),
('GRASSGEM', 80, 2219),
('ICEGEM', 80, 2220),
('FIGHTINGGEM', 80, 2221),
('POISONGEM', 80, 2222),
('GROUNDGEM', 80, 2223),
('FLYINGGEM', 80, 2224),
('PSYCHICGEM', 80, 2225),
('BUGGEM', 80, 2226),
('ROCKGEM', 80, 2227),
('GHOSTGEM', 80, 2228),
('DRAGONGEM', 80, 2229),
('DARKGEM', 80, 2230),
('STEELGEM', 80, 2231),
('FAIRYGEM', 80, 2232);
