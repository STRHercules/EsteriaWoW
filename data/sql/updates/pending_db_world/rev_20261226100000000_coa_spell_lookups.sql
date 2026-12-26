-- Range, area, duration and cast time rows that imported class spells use and the stock tables lack.
-- Without them about 500 spells had no range or an area of zero yards. Written by
-- tools/coa_client_fixups.py.

DELETE FROM `spellrange_dbc` WHERE `ID` IN (113, 192, 193, 195, 197, 202, 205, 207, 212, 217, 219, 222, 227, 232, 247, 445);
INSERT INTO `spellrange_dbc` (`ID`, `RangeMin_1`, `RangeMin_2`, `RangeMax_1`, `RangeMax_2`, `Flags`) VALUES
(113, 0, 0, 30, 30, 2),
(192, 0, 0, 5, 5, 0),
(193, 0, 0, 6, 6, 0),
(195, 0, 0, 8, 8, 0),
(197, 0, 0, 10, 10, 0),
(202, 0, 0, 15, 15, 0),
(205, 0, 0, 18, 18, 0),
(207, 0, 0, 20, 20, 0),
(212, 0, 0, 25, 25, 0),
(217, 0, 0, 30, 30, 0),
(219, 0, 0, 32, 32, 0),
(222, 0, 0, 35, 35, 0),
(227, 0, 0, 40, 40, 0),
(232, 0, 0, 45, 45, 0),
(247, 0, 0, 60, 60, 0),
(445, 5, 5, 30, 30, 2);

DELETE FROM `spellradius_dbc` WHERE `ID` IN (66, 190, 191, 192, 193, 195, 197, 199, 202, 207, 212, 217, 219, 227, 287, 387, 437);
INSERT INTO `spellradius_dbc` (`ID`, `Radius`, `RadiusPerLevel`, `RadiusMax`) VALUES
(66, 7.5, 0, 7.5),
(190, 3, 0, 3),
(191, 4, 0, 4),
(192, 5, 0, 5),
(193, 6, 0, 6),
(195, 8, 0, 8),
(197, 10, 0, 10),
(199, 12, 0, 12),
(202, 15, 0, 15),
(207, 20, 0, 20),
(212, 25, 0, 25),
(217, 30, 0, 30),
(219, 32, 0, 32),
(227, 40, 0, 40),
(287, 100, 0, 100),
(387, 200, 0, 200),
(437, 250, 0, 250);

DELETE FROM `spellduration_dbc` WHERE `ID` IN (489, 509, 514, 608, 663, 792, 793);
INSERT INTO `spellduration_dbc` (`ID`, `Duration`, `DurationPerLevel`, `MaxDuration`) VALUES
(489, 1900, 0, 1900),
(509, 1200, 0, 1200),
(514, 2200, 0, 2200),
(608, 300000, 0, 300000),
(663, 3600000, 0, 3600000),
(792, 7500, 0, 7500),
(793, 8500, 0, 8500);

DELETE FROM `spellcasttimes_dbc` WHERE `ID` IN (210);
INSERT INTO `spellcasttimes_dbc` (`ID`, `Base`, `PerLevel`, `Minimum`) VALUES
(210, 1, 0, 1);
