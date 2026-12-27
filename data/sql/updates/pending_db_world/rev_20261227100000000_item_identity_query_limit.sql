-- CMSG_ESTERIA_ITEM_QUERY (0x550): drop item identity lookups past 20 a second
DELETE FROM `antidos_opcode_policies` WHERE `Opcode` = 1360;
INSERT INTO `antidos_opcode_policies` (`Opcode`, `Policy`, `MaxAllowedCount`) VALUES
(1360, 5, 20);
