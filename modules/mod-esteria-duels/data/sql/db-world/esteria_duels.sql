-- The title of the season's Blood Duel leader, in dark red. tools/stage_duels.py gives the client the same row.
DELETE FROM `chartitles_dbc` WHERE `ID` = 217;
INSERT INTO `chartitles_dbc` (`ID`, `Condition_ID`, `Name_Lang_enUS`, `Name_Lang_Mask`, `Name1_Lang_enUS`, `Name1_Lang_Mask`, `Mask_ID`) VALUES
(217, 0, '%s |cff8b0000the Bloody|r', 16712190, '%s |cff8b0000the Bloody|r', 16712190, 182);
