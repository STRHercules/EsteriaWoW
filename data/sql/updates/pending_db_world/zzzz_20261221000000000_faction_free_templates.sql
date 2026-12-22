-- Esteria is faction-free: the server must use the deployed Faction-Free FactionTemplate.dbc (every
-- player template friendly to both sides) that the client also ships. The stock AzerothCore rows in
-- `factiontemplate_dbc` override that file at load and restore Alliance/Horde hostility, which made
-- the other side's NPCs hostile and dropped quest reputation from the other side's factions.
-- Runs after zzzz_20261117030000000_server_dbc_reference.sql, which re-inserts the stock rows.
DELETE FROM `factiontemplate_dbc`;
