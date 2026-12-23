-- Players can use .unstuck on themselves; the staff form is unchanged.
UPDATE `command` SET `security` = 0, `help` = 'Syntax: .unstuck\n\nSends you to your hearth location, even while dead. 30 minute cooldown.\n\nStaff: .unstuck $playername [inn/graveyard/startzone] teleports that player instead, with no cooldown.' WHERE `name` = 'unstuck';
