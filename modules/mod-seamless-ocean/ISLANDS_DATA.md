# Island content: NPCs, mobs, objects and quests of the sea maps

Everything that lives on the ten sea maps (`1461-1468`, `1470`, `1471`), exported from the live world database on
2026-12-29. A world database built from this repository needs no other database for it.

Map `1469` is not a sea ("The Heart of Azeroth", a separate map). Nothing on it is included.

| Path | What |
|---|---|
| `data/sql/db-world/updates/islands/` | 12 files that add the content (861,166 rows, 78 MB) |
| `data/sql/islands-undo/` | 12 files that take exactly those rows out again |
| `client/files/`, `client/display_rows.json` | the client textures and display rows that nothing else in this repository has |
| `tools/islands_export.py`, `tools/islands_report.json` | how the SQL was made; row counts, exact ID ranges, gaps |

## What each island has

Counted by where each spawn stands. "Creatures" leaves out 1,305 spirit healers and 2,660 invisible exploration
markers; with them the seas hold 241,083 creature and 43,825 object spawns. "Quests" are offered by somebody or
something standing there; "off" are quests that cannot be finished yet and are disabled, so nobody is offered them.

| Land | Sea map | Creatures | Kinds | Objects | Quests | Off |
|---|---|--:|--:|--:|--:|--:|
| Pandaria | 1468 | 33,545 | 3,876 | 7,540 | 1,280 | 119 |
| Broken Isles | 1466 | 37,444 | 5,311 | 11,211 | 1,531 | 49 |
| Draenor | 1471 | 43,774 | 4,962 | 7,953 | 1,092 | 59 |
| Kul Tiras | 1466 | 32,539 | 3,258 | 8,350 | 894 | 19 |
| Zandalar | 1466 | 30,993 | 3,436 | 3,596 | 782 | 19 |
| Dragon Isles | 1467 | 34,912 | 4,903 | 1,329 | 1,048 | 49 |
| Khaz Algar | 1468 | 5,110 | 831 | 1,088 | 187 | 23 |
| Isle of Thunder | 1462, 1466 | 3,503 | 345 | 526 | 156 | 8 |
| The Wandering Isle | 1466 | 2,307 | 292 | 967 | 92 | 8 |
| Zephras Isle | 1466 | 2,294 | 307 | 1,124 | 103 | 10 |
| Siren Isle | 1468 | 1,399 | 168 | 66 | 23 | 4 |
| Exile's Reach | 1470 | 925 | 179 | 68 | 87 | 8 |
| Whispering Reef | 1462 | 128 | 55 | 7 | **0** | 0 |
| Fading Island | 1461 | 772 | 188 | 0 | **0** | 0 |

A quest offered in two lands counts in both. The export holds 7,730 quests in all, 499 of them off.

**Open water:** 7,496 creatures of 13 kinds: floating salvage, pirate ships, and Alliance and Horde patrol ships (23
of them pass close enough to a land to be counted there). Their spawns were in the repository already
(`pending_db_world/rev_1797523123000000000.sql`, made by `make_ocean_fleets.py`); this export only adds the eight
pirate templates it lacked.

**No NPCs, mobs, objects or quests at all, only spirit healers:** Azzarfaire (2 healers), Risen Depths (4), Experience
Island (1) and The City of Karma (1).

**Nothing at all, not even a healer:** Jorundall, Rotting Mire, Verdant Wilds, Un'gol Ruins, Dread Chain, Molten Cay
and Skittering Hollow. Five of the salvage and ships above float by Jorundall. Harandar, Argus and Nazjatar have no
content either and are not on the sea maps.

## Install

1. Build the server from `main`. It needs `mod-seamless-ocean` (ships, salvage, borders), `mod-esteria-worldscale`
   (creature levels and rewards that follow the player) and the `QuestDef.cpp` that reads `QuestSortID` as int32. All
   are in this repository; no other script is used.
2. Import the database as usual ([server-install.md](../../docs/server-install.md)). The importer picks up
   `updates/islands` by itself and loads it last. By hand, on a database that already has the repository's other SQL:

   ```sh
   cd modules/mod-seamless-ocean/data/sql
   cat db-world/updates/islands/*.sql | mysql -u root -p acore_world   # stops at the first error
   ```

3. Build the terrain, collision and pathing of the sea maps from your own client ("Great Sea terrain" in
   server-install.md). Without it the creatures load but have no ground.
4. Install the client part (below) and restart the world server.

Each file is one transaction of plain `INSERT`s: an ID that is already taken stops the file and nothing is replaced.
`00_foundation` is the only one that changes existing data: it widens `quest_template.QuestSortID` to `INT` and gives
the ten sea rows of `map_dbc` the zone 214 (The Great Sea).

**Realms that already have this content** (live, copies of live, or any database with
`tools/world_population/generated/sql` loaded) must not run these files. If such a realm has automatic updates on,
tell the importer first; an empty hash makes it note the file without running it:

```sql
INSERT IGNORE INTO `updates` (`name`, `hash`, `state`) VALUES
('zzzz_20261229_islands_00_foundation.sql', '', 'MODULE'),
('zzzz_20261229_islands_01_displays.sql', '', 'MODULE'),
('zzzz_20261229_islands_02_rules.sql', '', 'MODULE'),
('zzzz_20261229_islands_03_items.sql', '', 'MODULE'),
('zzzz_20261229_islands_04_creatures.sql', '', 'MODULE'),
('zzzz_20261229_islands_05_objects.sql', '', 'MODULE'),
('zzzz_20261229_islands_06_loot.sql', '', 'MODULE'),
('zzzz_20261229_islands_07_talk_and_trade.sql', '', 'MODULE'),
('zzzz_20261229_islands_08_quests.sql', '', 'MODULE'),
('zzzz_20261229_islands_09_scripts.sql', '', 'MODULE'),
('zzzz_20261229_islands_10_creature_spawns.sql', '', 'MODULE'),
('zzzz_20261229_islands_11_object_spawns.sql', '', 'MODULE');
```

### Undo

Stop the world server and run the undo files last to first:

```sh
cd modules/mod-seamless-ocean/data/sql
cat $(ls -r islands-undo/*.sql) | mysql -u root -p acore_world
mysql -u root -p acore_world -e "DELETE FROM updates WHERE name LIKE 'zzzz_20261229_islands_%'"
```

It deletes by key, so changes made to these rows since are lost with them. Characters that hold these quests or items
lose them: back up the characters database first.

## ID ranges

First and last number of each block; the numbers between are not all used. `tools/islands_report.json` has every block
of every table.

| What | Rows | Blocks |
|---|--:|---|
| `creature_template` | 30,519 | 34278-278116 (Retail's own IDs), 400004-400012, 542008, 900101-901047, 950118, 1330000-1340000, 9610050-9610057, 9950001-9950638, 9980015-9989999, 14500000-14500048, 14600000-14600075, 14700000-14700012, 15500002-15500005, 15700000-15700001, 15800000-15800025, 15999001 |
| `gameobject_template` | 12,172 | 195569-507870 (Retail), 566856-581822, 612275-677333, 703257, 15800000-15800003 |
| `item_template` | 10,779 | 52188-282420 (Retail), 3700000-3700370 |
| `quest_template` | 7,730 | 29404-99260 (Retail), 316999 |
| Creature spawns | 233,585 | 9700903, 9841000-9842008, 10007037-13300236 |
| Object spawns | 43,825 | 10400001-13300022 |
| Display IDs | 21,519 creature, 3,176 object, 10,635 item | mostly 4000000 + Retail's ID |
| Gossip menus and texts | 1,944 and 1,742 | 1330000-1570152 |
| Trainers | 61 | 14500-15611 |
| Graveyards | 716 | 1803-6101, 4003168-4007580, 4100001-4104737, 4200000-4200003 |
| Teleports (`game_tele`) | 7 | 2000, 2003, 2006, 2340, 2375, 2381, 2385 |
| Patrol paths (`waypoint_data`) | 24,345 | 13400001-152270310 |
| Creature pools | 65 | 3700000-3700064 |

One difference from live: nine spirit healers have spawn numbers 9842000-9842008 here. On live they are
9840050-9840058, which belong to other creatures in this repository.

No faction, spell, area trigger or `areatable_dbc` row had to be added: what the islands use of those is already in
the repository or in the stock game.

## Client

| Needs | Where |
|---|---|
| Looks of the custom creatures, objects and items | `tools/world_population/generated/client`: a `Data/Retail` registry (DBC tables plus lists that point at Retail's files). The Esteria client then reads the models from Retail's own data, so there are no model files to ship. This includes the pirate and patrol ships |
| 45 textures only Esteria has | `client/files/`, at their client paths. They are already in the player download |
| Rows for 29 creature and 25 object displays that neither the stock game nor the registry has | `client/display_rows.json`: one array per DBC row, fields in the table's order, text written out. They are already in the player download |
| Ship windows and map pins (`EsteriaShips` addon) | [wowdecomp](https://github.com/STRHercules/wowdecomp), `Addons/EsteriaShips`. NPCs and quests work without it |
| The land itself | the client archives below |

The registry only works with the Esteria client (wowdecomp). A stock 3.3.5a client shows none of these looks.

The high-detail character models that ordinary NPCs wear (`patch-Z.MPQ`, 22 models) are a look of the whole client,
not of the islands, and are not copied here.

### Client archives of the land

These 30 archives (13.1 GB) hold the seas, the land and its maps. They are **not** in this repository or in a release:
they are mostly Blizzard's original terrain, buildings and textures, and they come with the Esteria client. Sizes and
SHA-256 of the 2026-12-29 client, to check a copy. Every name starts with `Patch-` and a row of `Z`s.

| Archive | Bytes | SHA-256 |
|---|--:|---|
| `SeamlessCentralSea.MPQ` | 54,055,204 | `94c9f7d3089a4763f32214384ae271f0e3e4e0d9dd47388d76012f6118861410` |
| `SeamlessDragonSea.MPQ` | 33,258,951 | `ac63948a4dbbf351e4f398fbd4ea4d298687f245525fb6378e31006a09730ecb` |
| `SeamlessEKAlphaFix.MPQ` | 21,257,245 | `3d84702840582db058d8d321e8b3ad47584f6bb3d7826c285efa05c5f9006298` |
| `SeamlessEastSea.MPQ` | 269,673,992 | `70ddc405d4e6479647a54633a635995ffe7e82a0d8ad90b6a53ce042053677fe` |
| `SeamlessMapUI.MPQ` | 19,030,347 | `cca788d6f2ab616bf0daa16ec80f6ba9c9c9ed00f41ecd3248109ba772924699` |
| `SeamlessNorthEastSea.MPQ` | 23,034,755 | `fdef81acab9d8184cf189272b8199c3fd6988993e2238c9f551b6a2390bc4e60` |
| `SeamlessNorthSea.MPQ` | 153,852,131 | `8a46f4a6d4e07e1c95f9b3113fe61c8377349a7a31639589d759a6bfe80fa2ef` |
| `SeamlessNorthWestSea.MPQ` | 23,029,175 | `a6505ab95b03f01aacb8e1735ad8bd3c42780e6db092ae8e8c8679d550b74906` |
| `SeamlessOcean.MPQ` | 3,611,915 | `91622ecc87b83df9e80dcd35f8898256ef312c1c1cf6660aeb03f3e73f76501a` |
| `SeamlessPlaces-01.MPQ` | 1,093,818,311 | `3a3c10c7c07788b141b5b45f80fd0ee10e6bc0528103b2e9365546b76fc1fae3` |
| `SeamlessPlaces-02.MPQ` | 1,220,146,426 | `bc0f75ec45519b10539e3acd9fcd29ced96d2b726ee68b79e5764f3968c3670f` |
| `SeamlessPlaces-03.MPQ` | 1,094,482,123 | `e4b9e363bc40d0d4ba0675f7c902e7927721818fad743c6f9d7f1765f2f7fb26` |
| `SeamlessPlaces-04.MPQ` | 1,274,721,214 | `e1da37a22364f1a6e5a4f1c4de59fe33fd1ee4758bd5c7194c641762324adf08` |
| `SeamlessPlaces-05.MPQ` | 979,362,533 | `159fb89cfbbf77f4e128373c5ba263a2d58cd34ff91a3c72a789aeda2fc415da` |
| `SeamlessPlaces-06.MPQ` | 1,012,229,655 | `35ecb3d799493a598113d6d8fefa53025564c699094ca163718044eb5c35503f` |
| `SeamlessPlaces-07.MPQ` | 1,041,918,895 | `2a7ebbaff5c23abe07a7fe1ff50fcac9f2af5d06cf64c03e7045687b47fbe718` |
| `SeamlessPlaces-08.MPQ` | 1,157,940,464 | `eefb2a2262537cd66d2fba8e75a719e6c7d490e6732bc434cc69a06b6e2fb61b` |
| `SeamlessPlaces-09.MPQ` | 632,713,797 | `e7bdf788062e6e7dfc34f7c2b98ba2d0c9453cb23b2086368ed01f4f505365b3` |
| `SeamlessPlaces-10.MPQ` | 1,250,706,327 | `c12da8a909b058e8c2bf04845cb49428b3cafe20f9677c09bd5932f59875e730` |
| `SeamlessPlaces-11.MPQ` | 261,213,440 | `8b62ef8750423391b58ac5e42552c87410c9a8bf44cdc48a4b6d1551a6aecfe3` |
| `SeamlessSouthEastSea.MPQ` | 54,868,328 | `80baa60de4a746d8f939225ecc38e1e38748b9a2588133942a13eeac8c1b367c` |
| `SeamlessSouthSea.MPQ` | 63,708,464 | `992f12cc6c22070598fa383902fea224db8127c10005b4b99dd284c449e93039` |
| `SeamlessSouthWestSea.MPQ` | 54,868,262 | `11db0bf8c19e5b51962f508c1ef20cc28d36e464971a36f7406e340bc374b461` |
| `SeamlessWestSea.MPQ` | 273,520,670 | `2064bfdd5402a0df28951a33f961b4deb61459e5c73c1c94657e440c5bb4796d` |
| `SeamlessWestSeaIslands.MPQ` | 194,282,115 | `7efbe7f52a344d584a71d3162c29e2f92ae32594a3daa68455ca58adcc5a4846` |
| `SeamlessZephras.MPQ` | 437,695,565 | `f6fe7116806e45ba26a72b744e03d207be92e19b3d1402747d9ced2f638fe5af` |
| `SeamlessHorizon.MPQ` | 6,890,202 | `87911271812d269bbeb3392721d3cb795cfa00eae7c4f6e5602de06321c14d11` |
| `SeamlessShips.MPQ` | 20,949,101 | `206cda7764b4d131e2de6f8ce561e1103b50cced52f1e880d9be8edc11d8a97a` |
| `WorldMapAreas.MPQ` | 301,780,329 | `723aef5da9618afffd77e54abfa572efba3f7d912729620a910e5d1cce6d1eb1` |
| `WorldMapArt.MPQ` | 33,201,288 | `83c21d0e80a24732bb28be855630b2372a021b6316c019d91b68346efdbe6abb` |

## Missing or placeholder

- **Quests:** 499 are off because they cannot be finished; the reason for each is in
  `tools/world_population/blocked_quests.tsv`. About a third of the others are simplified: an objective is met by
  speaking or by reaching a place, where the original event is not rebuilt. Of 927 played through in tests, 99 failed
  at some step; which kinds is in `tools/world_population/COVERAGE.md`. Pandaria, Broken Isles, Draenor, Kul Tiras and
  Zandalar were not played through.
- **References that lead nowhere, on live too:** quests, loot and objects name 108 items, 77 creatures, 11 objects and
  39 quests that do not exist. All quests that ask for one are off; the server skips the loot rows.
- **Textures:** 28 textures that creature displays name are in no client archive, so parts of those looks may be
  missing.
- **Scripts:** bosses and special creatures only have SmartAI. No C++ encounter was rebuilt.
- **Fading Island** has creatures but no quests and no objects. Whispering Reef has no quests.

## Making it again

`tools/islands_export.py` explains its settings in its header. It reads the live world database without changing it,
compares with a database built from the repository's other SQL, and writes only the rows that one lacks. `python
islands_export.py check` tests the written files.

A file that was already imported must not be changed: the importer would run it again and stop at the first number.
Put later changes in a new file.

Other settings of the terrain and map tools that used to be fixed paths:

| Variable | What |
|---|---|
| `ESTERIA_RETAIL` | local Retail install |
| `ESTERIA_SEA_WORK` | work folder of the sea terrain (`horizon`, `zephras/maps`) |
| `ESTERIA_WAGO_TABLES` | folder with `wago_<table>.csv`, exported from wago.tools |
| `ESTERIA_AREA_TABLE` | an `AreaTable.dbc` that has the Cataclysm underwater areas |
| `ESTERIA_FOREVER_GRIDS` | server grids of Forever map 2991 (`2991_*.map`) |

These inputs are game data and are not in the repository. They are needed only to draw the client's maps again, not to
install the islands. The converter those tools import is `RaceGuide/sources/Converter`; the archive writer is
`create_archive` in `tools/cars_mount_pack.py`, which loads `StormLib.dll` from the client folder.
