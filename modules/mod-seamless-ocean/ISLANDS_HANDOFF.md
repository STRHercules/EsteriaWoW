# Seamless islands: handoff

State as of 2026-12-12. Five standalone maps now also sit inside the Western Sea (map 1461, `SeamlessWestSea`). All of
it is **installed on Live and in the player download**. No build or install is half done. **Nothing here is
committed** (see "Uncommitted files").

## What is where

| Place | Own map | First tile, size on 1461 (x, y) | Raised by | Teleport | Seen in game |
|---|---|---|---|---|---|
| Fading Island | 907 `AzzarArchipelago` | 5,8 / 13x12 | +8.6 | game_tele 2340 | yes, user says fine |
| Risen Depths | 1430 `RisenDepths` | 4,24 / 9x9 | -1.0 | `.tele risendepths` (2006) | not confirmed |
| Experience Island | 1405 `expisland` | 5,38 / 4x3 | 0 | `.tele expisland` (2000) | not confirmed |
| City of Karma | 1412 `TheCityofKarma` | 6,48 / 1x1 + 8 generated shore tiles | +0.45 | `.tele cityofkarma` (2003) | yes, before the water fix |
| Azzarfaire | 909 `Azzarfaire` | 12,50 / 9x8 | +8.7 | game_tele 2375, 2381, 2385 | yes, user says fine |

World position on 1461 = own position minus `(dst - src) * 533.3333`, with x using the tile *row* (y) difference and y the
tile *column* (x) difference; `Island.world()` in the tool does it. The standalone maps still exist and are unchanged,
but their teleports and graveyards moved to 1461.

User decisions: the three newer spots, a sloped shore around Karma, and "install when checks pass" for that batch.
Karma went 4 tiles east of the approved spot so its shore stays off the 1462/1461 seam. The user then asked for Karma's
water to match the sea; that fix is installed but not yet confirmed in game.

## The tool

`tools/make_islands.py`; the docstring and the `ISLANDS` table are the reference. Run it **without** `python -I` (it
needs the user-installed numpy). Stage folder: `G:/housing-build/seamless-islands`.

```
python make_islands.py client  G:/housing-build/seamless-islands   # client MPQ + teleport SQL, about 1 minute
python make_islands.py extract G:/housing-build/seamless-islands   # docker: ground, collision, pathing of 1430/1405/1412
python make_islands.py server  G:/housing-build/seamless-islands   # merged server files of all five
python make_islands.py check   G:/housing-build/seamless-islands   # must finish without an assertion
```

- Fading Island and Azzarfaire: existing server files (`src/` in the stage folder), shifted.
- The other three had no server ground, collision or pathing. `extract` runs the server's own extractors (`bin/`) over
  the finished 1461 tiles, so the results need no shifting.
- Look-only changes (textures, water shade, lights) need `client` and `check`. Changes to heights, water levels,
  areas or placed objects need all four steps, in order.

## Easy to get wrong

- **The client patch must stay last.** It carries whole copies of `Light`, `WorldMapArea`, `WorldMapTransforms`,
  `md5translate.trs` and `Azeroth.wdl`. After reinstalling anything from `make_test_map.py`, `make_sea_map_ui.py` or
  `make_ocean_maps.py`, or adding rows to those DBCs elsewhere, rebuild and reinstall it, or it hides the new rows.
- `make_ocean_maps.py install` deletes every `1461????.map` on the server and writes plain ocean. Reinstall the island
  grids after it. Check which data volume and database `make_test_map.py` points at first (it has an uncommitted change).
- **`ISLANDS` must stay in row order**, with the extracted islands next to each other: collision trees are joined by
  splitting on that axis.
- **4-bit texture masks:** 1430 and 1412 use them, the sea map does not. `widen_alpha` converts them losslessly.
- **Water color** comes from depth bytes in the ADT's MH2O data. Open ocean is 255. `shade_sea` rewrites Karma and its
  shore: 255 from 15 yards down, fading to the beach.
- **Extractor:** use `vmap4_extractor` without `-l`; `-l` adds pieces that should not block players. Tile 7,27 needs the
  coarser pathing setting the tool writes, otherwise it exceeds 65,535 points and gets no pathing.
- **17 collision models (.vmo) in `server/vmaps` differ from Live's and were deliberately not installed**, because
  other zones use Live's. Copy only names Live lacks; never overwrite.
- MySQL: `ALTER TABLE` on a temporary table commits the transaction, so never use it in a trial you plan to roll back.

## Database on Live (`housing_dev_world`)

This module's SQL was applied by hand; Live does not auto-apply updates.

| File | What | Undo |
|---|---|---|
| `data/sql/db-world/seamless_islands_graveyards.sql` | graveyards 6069, 6070, 6099, 6100; healers 9840050-53 | no undo file |
| `tools/fading_island_creatures.sql` | 772 Fading Island creatures, guids 9841000-9841771 | `fading_island_creatures_undo.sql` |
| `data/sql/db-world/seamless_islands_graveyards_2.sql` | graveyards 1803, 1854-1857 moved, 6101 new; healers 9840054-58; healer 9700903 moved | `tools/seamless_islands_graveyards_2_undo.sql` |
| `<stage>/seamless_islands_tele.sql` | teleports; safe to rerun | `seamless_islands_tele_rollback.sql`, **all five islands at once** |

Startup logs "wrong spawn mask 1 ... map 1461" once per spawn there. It is a warning; the creatures still load.

## Installing

Live is container `housing-stage`; its data is volume `esteriawow_ac-client-data`, read-only there, so write through a
throwaway container. `G:/3.3.5a - Dev/Data` is the player download itself: **a file copied there is published to
players within minutes.** Live and player-facing installs need the user's go-ahead.

1. Check that WoW is closed (it locks the MPQ) and, for server changes, that no character has `online = 1`.
2. Back up the MPQ, `1461*` in maps/vmaps/mmaps, and the tables you touch.
3. Client-only change: copy the MPQ in and compare it. No server restart needed.
4. Server change: copy the `1461*` files and only the missing `.vmo` files, apply the SQL, `docker restart
   housing-stage`, wait for "World Initialized", then `docker restart stage-chat-forward`.

## Backups (drive E: is nearly full, about 17 GB free)

- `E:/EsteriaBackups/seamless-islands-20261212-044503`: before any islands.
- `E:/EsteriaBackups/fading-island-creatures-20261212-052134`: before the creatures.
- `E:/EsteriaBackups/seamless-islands-3more-20261212-072148`: before Risen Depths, Experience Island and Karma. Holds
  the old MPQ, the 1461 server files, the world tables and `added-vmo.txt` (the 76 collision models that were added). The
  `before-karma-water-*.MPQ` in it is the patch from just before the water fix.

To undo the last batch, restore that MPQ and the 1461 tar, run the graveyards_2 undo, and set teleports 2000, 2003 and
2006 back to their old values from the dump. Prefer that to loading the whole dump, which would also revert later edits.
The 76 added models can stay.

## Checked and not checked

Passed: no terrain gaps to the open sea; server and client ground agree on the three newer islands; collision lookups
match after merging; every tile above the abyss has pathing; doodad ids are unique; water shade at Karma's outer edge
matches the sea; installed server files and MPQ equal the staged ones; Live restarted cleanly.

Not checked: the three newer places and the water fix in game, NPC movement there, and spirit healers on the spot. The
Risen Depths healers at graveyards 1854 and 1856 stand underwater, at their original positions.

## Open items (none requested yet; ask the user first)

- Risen Depths, Experience Island and Karma have no creatures besides healers. No spawn data for them exists here.
- Karma's generated beach has no minimap image, so it probably shows as water. Its sand may not blend perfectly with
  the original ground.
- Small water-shade jumps at tile edges: Experience Island 19 points (faint), Fading Island 90 points (some large).
- About two thirds of Fading Island's land is named "Helyas revenge (general area)" (area 10111).
- On Fading Island, Hardluck town has no pathing (map 907 had none either) and 30 placeholder quest NPCs have no quests.
- Many landmasses in the connected world are missing from the world map. Diagram:
  `G:/housing-build/seamless-islands/azeroth-map.png` (made before the last three islands).
- Character guid 560 was last seen logged out on standalone map 1412 and was left there.

## Uncommitted files

On `main` in EsteriaWoW, all untracked: this file, `tools/make_islands.py`, `tools/fading_island_creatures.sql` and its
undo, `tools/seamless_islands_graveyards_2_undo.sql`, and both `seamless_islands_graveyards*.sql`. The modified
`tools/make_test_map.py` is an **earlier change that is not part of this work**; leave it out of an islands commit unless
the user says otherwise. Commit and push only when the user asks.
