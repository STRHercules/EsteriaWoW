-- Players (role 195) may chat, mail, trade, /who and add friends across factions, as moderators (194) already could.
DELETE FROM `rbac_linked_permissions` WHERE `id` = 195 AND `linkedId` IN (25, 26, 27, 28, 29, 51);
INSERT INTO `rbac_linked_permissions` (`id`, `linkedId`) VALUES
(195, 25),
(195, 26),
(195, 27),
(195, 28),
(195, 29),
(195, 51);
