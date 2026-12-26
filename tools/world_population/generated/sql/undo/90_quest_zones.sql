-- Run after the other undo files: the numbers above 32767 are gone with the imported quests.
ALTER TABLE `quest_template` MODIFY `QuestSortID` SMALLINT NOT NULL DEFAULT 0;
