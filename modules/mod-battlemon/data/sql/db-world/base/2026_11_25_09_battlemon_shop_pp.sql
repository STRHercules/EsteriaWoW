-- PP items for the Battlemon shop (acore_world), in Battlemon Points: PP Up / PP Max (permanent, from the Bag),
-- Ethers / Elixirs (restore PP in battle), the Leppa Berry (held: restores a move that runs out), and the two escape
-- items from the trapping work (Shed Shell: always switch out; Smoke Ball: always flee a wild battle).
-- Safe to run repeatedly.

DELETE FROM `battlemon_shop` WHERE `item_internal_name` IN
  ('PPUP', 'PPMAX', 'ETHER', 'MAXETHER', 'ELIXIR', 'MAXELIXIR', 'LEPPABERRY', 'SHEDSHELL', 'SMOKEBALL');
INSERT INTO `battlemon_shop` (`item_internal_name`, `cost`, `sort_order`) VALUES
('ETHER', 40, 1730),
('MAXETHER', 90, 1731),
('ELIXIR', 120, 1732),
('MAXELIXIR', 250, 1733),
('LEPPABERRY', 30, 1734),
('PPUP', 300, 1735),
('PPMAX', 800, 1736),
('SHEDSHELL', 150, 1737),
('SMOKEBALL', 100, 1738);
