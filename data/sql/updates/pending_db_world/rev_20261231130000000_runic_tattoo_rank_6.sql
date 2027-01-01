-- Runemasters never got rank 6 of the Fire, Arcane and Frost Runic Tattoos: the Conquest of Azeroth rank table the
-- import reads stops at rank 5, because CoA sells these three from its class trainer. Same levels as that trainer.
DELETE FROM `cw_coa_automatic` WHERE `spell` IN (803753, 803763, 807839);
INSERT INTO `cw_coa_automatic` (`entry`, `class`, `spec`, `spell`, `req_level`, `requires`, `baseline`, `team`) VALUES
(3000000820, 32, 0, 807839, 70, '', 1, 2), -- Frost
(3000000827, 32, 0, 803763, 76, '', 1, 2), -- Arcane
(3000000833, 32, 0, 803753, 76, '', 1, 2); -- Fire
