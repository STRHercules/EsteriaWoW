-- Underbelly Fence. Extended cost 951071 is one earned Ear Trophy.
DELETE FROM `itemdisplayinfo_dbc` WHERE `ID` = 951074;
INSERT INTO `itemdisplayinfo_dbc` (`ID`, `InventoryIcon_1`) VALUES
  (951074, 'INV_Esteria_Lockpick');

DELETE FROM `item_dbc` WHERE `ID` = 951077;
INSERT INTO `item_dbc` (`ID`, `ClassID`, `SubclassID`, `Sound_Override_Subclassid`, `Material`, `DisplayInfoID`, `InventoryType`, `SheatheType`) VALUES
  (951077, 15, 0, -1, 0, 951074, 0, 0);

-- Preserve existing item instances and update the template in place on reapplication.
INSERT INTO `item_template` (`entry`, `class`, `subclass`, `name`, `displayid`, `Quality`, `BuyCount`, `BuyPrice`, `SellPrice`, `AllowableClass`, `AllowableRace`, `ItemLevel`, `RequiredLevel`, `stackable`, `bonding`, `Material`, `description`) VALUES
  (951077, 15, 0, 'Underbelly Lockpick', 951074, 1, 1, 0, 0, -1, -1, 1, 0, 20, 1, 0, 'Carry in your bags to pick a private world home lock. Forcing a stuck lock breaks one pick.') AS `pick`
ON DUPLICATE KEY UPDATE `name` = `pick`.`name`, `displayid` = `pick`.`displayid`,
  `stackable` = `pick`.`stackable`, `bonding` = `pick`.`bonding`, `description` = `pick`.`description`;

DELETE FROM `npc_vendor` WHERE `entry` = 9510704 AND `item` = 951077;
INSERT INTO `npc_vendor` (`entry`, `slot`, `item`, `ExtendedCost`) VALUES
  (9510704, 2, 951077, 951071);
