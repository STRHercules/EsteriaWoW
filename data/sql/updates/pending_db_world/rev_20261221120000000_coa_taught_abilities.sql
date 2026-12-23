-- Abilities CoA teaches with a specialisation's automatic passive. The import kept only the parents that are sold as
-- entries, so these ten were never taught (Eternal Curse, Aeon of Resilience, Build: Mechsuit, ...).
DELETE FROM `cw_coa_taught` WHERE `parent` IN (92094, 92097, 92114, 92119, 92131, 92140, 92141, 92148, 524834, 680750);
INSERT INTO `cw_coa_taught` (`parent`, `spell`) VALUES
(92094, 680230),
(92097, 804019),
(92114, 800157),
(92119, 806291),
(92131, 520326),
(92140, 524840),
(92141, 801384),
(92148, 574301),
(524834, 524835),
(680750, 567524);
