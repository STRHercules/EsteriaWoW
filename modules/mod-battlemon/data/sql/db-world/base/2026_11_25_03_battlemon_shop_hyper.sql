-- Bottle Caps for Hyper Training and the Soothe Bell (acore_world). Safe to run repeatedly.
INSERT INTO `battlemon_items` (`id`, `internal_name`, `name`, `name_plural`, `pocket`, `price`, `field_use`, `battle_use`, `flags`, `heal_amount`, `description`)
SELECT (SELECT MAX(`id`) + 1 FROM `battlemon_items`), 'BOTTLECAP', 'Bottle Cap', 'Bottle Caps', 2, 0, 'OnPokemon', NULL, NULL, NULL,
       'A beautiful silver bottle cap that gives a Pokémon extra potential in one stat (Hyper Training).'
WHERE NOT EXISTS (SELECT 1 FROM `battlemon_items` WHERE `internal_name` = 'BOTTLECAP');
INSERT INTO `battlemon_items` (`id`, `internal_name`, `name`, `name_plural`, `pocket`, `price`, `field_use`, `battle_use`, `flags`, `heal_amount`, `description`)
SELECT (SELECT MAX(`id`) + 1 FROM `battlemon_items`), 'GOLDBOTTLECAP', 'Gold Bottle Cap', 'Gold Bottle Caps', 2, 0, 'OnPokemon', NULL, NULL, NULL,
       'A beautiful gold bottle cap that gives a Pokémon extra potential in every stat (Hyper Training).'
WHERE NOT EXISTS (SELECT 1 FROM `battlemon_items` WHERE `internal_name` = 'GOLDBOTTLECAP');

DELETE FROM `battlemon_shop` WHERE `item_internal_name` IN ('BOTTLECAP', 'GOLDBOTTLECAP', 'SOOTHEBELL');
INSERT INTO `battlemon_shop` (`item_internal_name`, `cost`, `sort_order`) VALUES
('BOTTLECAP',     400,  1340),
('GOLDBOTTLECAP', 1500, 1350),
('SOOTHEBELL',    150,  1360);
