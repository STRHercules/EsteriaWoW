START TRANSACTION;
DELETE FROM `graveyard_zone` WHERE `GhostZone`=214 AND `Comment`='world_population';
UPDATE `map_dbc` SET `AreaTableID`=0 WHERE `ID` IN (1461,1462,1463,1464,1465,1466,1467,1468,1470,1471) AND `AreaTableID`=214;
COMMIT;
