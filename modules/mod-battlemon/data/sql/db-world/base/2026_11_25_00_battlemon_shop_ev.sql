-- EV training items for the Battlemon shop (acore_world), in Battlemon Points. Vitamins add 10 EVs, feathers 1, the
-- six berries take 10 away; Macho Brace doubles a win's EVs and each Power item adds 8 to its stat (all held).
-- Safe to run repeatedly.

DELETE FROM `battlemon_shop` WHERE `item_internal_name` IN
  ('HPUP', 'PROTEIN', 'IRON', 'CALCIUM', 'ZINC', 'CARBOS', 'HEALTHFEATHER', 'MUSCLEFEATHER', 'RESISTFEATHER',
   'GENIUSFEATHER', 'CLEVERFEATHER', 'SWIFTFEATHER', 'POMEGBERRY', 'KELPSYBERRY', 'QUALOTBERRY', 'HONDEWBERRY',
   'GREPABERRY', 'TAMATOBERRY', 'MACHOBRACE', 'POWERWEIGHT', 'POWERBRACER', 'POWERBELT', 'POWERLENS', 'POWERBAND',
   'POWERANKLET');
INSERT INTO `battlemon_shop` (`item_internal_name`, `cost`, `sort_order`) VALUES
('HPUP',          100, 700),
('PROTEIN',       100, 710),
('IRON',          100, 720),
('CALCIUM',       100, 730),
('ZINC',          100, 740),
('CARBOS',        100, 750),
('HEALTHFEATHER', 15,  760),
('MUSCLEFEATHER', 15,  770),
('RESISTFEATHER', 15,  780),
('GENIUSFEATHER', 15,  790),
('CLEVERFEATHER', 15,  800),
('SWIFTFEATHER',  15,  810),
('POMEGBERRY',    20,  820),
('KELPSYBERRY',   20,  830),
('QUALOTBERRY',   20,  840),
('HONDEWBERRY',   20,  850),
('GREPABERRY',    20,  860),
('TAMATOBERRY',   20,  870),
('MACHOBRACE',    150, 880),
('POWERWEIGHT',   120, 890),
('POWERBRACER',   120, 900),
('POWERBELT',     120, 910),
('POWERLENS',     120, 920),
('POWERBAND',     120, 930),
('POWERANKLET',   120, 940);
