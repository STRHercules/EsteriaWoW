-- Dream unlock tokens were copied from a unique item: let duplicates stack.
UPDATE `item_template` SET `maxcount` = 0 WHERE `entry` IN (3450201, 3450202, 3450203, 3450204);
