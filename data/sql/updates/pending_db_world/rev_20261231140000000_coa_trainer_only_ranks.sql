-- Top ranks nobody could get, for the same reason as the Runic Tattoos in rev_20261231130000000: CoA sells them from
-- its class trainer and its rank table, which the import reads, does not list them. Same levels as that trainer.

-- Lines learned from cw_coa_automatic
DELETE FROM `cw_coa_automatic` WHERE `spell` IN (300866, 572337, 575027, 575044, 575052, 707677, 803664);
INSERT INTO `cw_coa_automatic` (`entry`, `class`, `spec`, `spell`, `req_level`, `requires`, `baseline`, `team`) VALUES
(3000000039, 13, 0, 572337, 68, '', 1, 2), -- Malefic Wrath
(3000000048, 13, 0, 707677, 68, '', 1, 2), -- Power Wuju
(3000000586, 26, 0, 575052, 62, '', 1, 2), -- Silverstream
(3000000604, 27, 0, 300866, 65, '', 1, 2), -- Devotion of Grace
(3000000620, 27, 0, 575044, 68, '', 1, 2), -- Devotion of Radiance
(3000000654, 28, 0, 803664, 61, '', 1, 2), -- Mana Module
(3000000656, 28, 0, 575027, 66, '', 1, 2); -- Emergency Heal

-- Crimson Tide and Firefall take their ranks from the chain alone. Power Wuju and the Devotions are unchained on
-- purpose (UNCHAINED_AUTOMATIC in gen_coa_import.py). Crimson Tide's real rank 8 (504135) was never imported, so its
-- rank 9 follows rank 7 here.
DELETE FROM `spell_ranks` WHERE `spell_id` IN (504136, 572161, 572337, 572891, 575027, 575052, 803664);
INSERT INTO `spell_ranks` (`first_spell_id`, `spell_id`, `rank`) VALUES
(504282, 504136, 8), -- Crimson Tide
(575039, 575052, 6), -- Silverstream
(801905, 572891, 8), -- Firefall
(801905, 572161, 9),
(802684, 575027, 9), -- Emergency Heal
(803658, 803664, 7), -- Mana Module
(807037, 572337, 10); -- Malefic Wrath
