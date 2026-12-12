# Great Sea islands: handoff for Claude

For a new Claude Code session that continues this work. State as of 2026-12-12.

- **Done:** five standalone maps now also sit inside the Western Sea (map 1461, `SeamlessWestSea`). They are installed
  on Live and in the player download, and committed on EsteriaWoW `main`. No build or install is half done.
- **Next:** the user wants to keep going with the 15 places under "To port". Only planning exists for those so far.

## The chat this comes from

Everything below was worked out in one Claude Code chat. Read it when this file does not explain *why* something is so.

- Session ID: `71bb81bd-2b0a-4234-a896-49bcf988fbfd` (project folder `R:/Users/Zach/Documents/GitHub/wowdecomp`)
- Reopen it in a terminal, from that folder: `claude --resume 71bb81bd-2b0a-4234-a896-49bcf988fbfd`
- Full transcript:
  `C:/Users/Zach/.claude/projects/R--Users-Zach-Documents-GitHub-wowdecomp/71bb81bd-2b0a-4234-a896-49bcf988fbfd.jsonl`.
  It is over 17 MB, so search it instead of reading it whole. Useful words: `make_islands`, `RisenDepths`,
  `widen_alpha`, `Shore`, `shade_sea`, `install.sh`, `vmap4_extractor`.
- It was summarized partway, so its early part (the first two islands, the creatures, the world diagram) is only in the
  transcript.
- Project memories from it: `seamless-islands`, `azeroth-world-inventory`, `cdn-manifest`, `world-homes`.

The user's messages in that chat that set the direction:

1. Place Fading Island and Azzarfaire in the sea; "Do both at once"; "Yes, install".
2. Add graveyards and Fading Island's CoA creatures: "Yes, both together".
3. A diagram of every landmass now in Azeroth.
4. "I want to now work on adding these to the great sea; Risen Depths, Karma, ExpIsland". Answers given: use the proposed
   spots, add a sloped shore to Karma, install when checks pass.
5. Make Karma's water the same color as the Great Sea.
6. Commit everything to the main branches, then continue with the list below.

## To port

The user's list, in their grouping:

**Expansion landmasses**
- [ ] Pandaria
- [ ] Broken Isles
- [ ] Kul Tiras
- [ ] Zandalar
- [ ] Dragon Isles
- [ ] Khaz Algar / Isle of Dorn

**Expedition islands**
- [ ] Dread Chain
- [ ] Jorundall
- [ ] Molten Clay (Retail calls it Molten Cay)
- [ ] Rotting Mire
- [ ] Skittering Hollow
- [ ] Un'gol Ruins
- [ ] Verdant Wilds
- [ ] Whispering Reef

**Floating over the Great Sea**
- [ ] Zephras Isle (from WoW: Forever; in the air, with open, sailable sea underneath)

### What exists already

- **Plan:** `docs/GREAT_SEA_RETAIL_PORT.md` in the wowdecomp repository, drafted outside this chat. It has Retail map IDs,
  intended positions, conversion steps and test steps. Its claims were not checked in this chat, and it predates the
  commit, so ignore where it calls the island tool untracked.
- **World map: use `docs/azeroth-map.png` beside this file.** The user wants this one as the reference, not the chart made
  by the other session (`great-sea-survey.png`). It is drawn from the real terrain and includes all five islands.
  Scale: 20 pixels per tile; the top-left corner is global tile gx 2, gy -27, and 8 empty rows above it are cropped off.
  Draw proposed positions on this map, to scale. To redraw it, run `python draw2.py` in
  `G:/housing-build/seamless-islands/map-drawing` (full size there: `azeroth.png`, 40 pixels per tile).
- **Survey of free sea:** `Tools/great_sea_survey.py` in wowdecomp (uncommitted when this was written, made by another
  session) lists which tiles are free in `build/great-sea-survey.csv`. Use its numbers, not its picture. Check
  `git status` and whether that session is finished before editing it.
- **Wanted positions:** the plan links an image of the layout. If the link is dead, ask the user for it again.
- The world already has some Battle for Azeroth expedition islands (pink on the map): Havenswood, Crestfall, Crapopolis
  and a few unnamed isles. Compare the unnamed ones with the list above before importing anything twice.

### Settle the fit first

The survey suggests the plan's positions are the hard part. Space is in tiles of 533 yards, wide x tall, and excludes a
one-tile margin:

| Free block | Where (global tile, top left) |
|---|---|
| 29x35 | far northwest, gx 3 gy -35 |
| 29x35 | far northeast, gx 94 gy -35 |
| 15x33 | east of Eastern Kingdoms, gx 108 gy 30 |
| 12x59 | west of Kalimdor, gx 3 gy 4 |
| 10x31 | east of Northrend, gx 82 gy -28 |

Crossing the seams between sea maps, the northeast block grows to 43x46, but an island across a seam needs the handoff
rules and shared terrain extended. The open strip between Kalimdor and the Western Sea islands is only about 7 wide. So the
plan's "between Broken Isles and Pandaria" and "south central" positions probably do not fit at full size. No continent
has been measured yet. Likely choices for the user: different positions, more sea maps, or a larger world.

### Suggested order

1. Measure all 15 places from Retail data: tile mask without the surrounding ocean, heights, sea level.
2. Draw every one to scale on `docs/azeroth-map.png`. **Get the user's approval of the positions before converting.**
3. Pilot one expedition island from Retail to finished sea tiles in a separate stage folder and client copy. The plan
   suggests Verdant Wilds.
4. Then the other expedition islands, then the continents. Zephras Isle can go separately once its source is found; the
   plan says its map data is partly encrypted.

Use the `wow-retroport` skill for conversion. Differences from the five islands so far:

- Those were already 3.3.5 maps in our client. These need converting from Retail first (models, textures, terrain).
- `make_islands.py` only targets map 1461 and needs rectangular islands. Continents need another sea map as target and
  tile masks.
- All places that use `extract=True` currently share one collision tree that must not overlap the shifted islands' rows.
  New places between them will trip the `merge_trees` assertion. Fix the merging; do not remove the assertion.
- A floating island cannot replace sea tiles, since a tile has one ground height. It has to be placed objects.
- Disk space is short: about 43 GB free on G:, 17 GB on E: (backups), 5 GB on T:.

Not decided by the user: positions, creatures and quests (assume land only until asked), whether Khaz Algar includes its
underground zones, and any install. The earlier "install when checks pass" covered only Risen Depths, Karma and Experience
Island.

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
  grids after it. First check which data volume and database `make_test_map.py` points at.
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

## Open items on the five islands (none requested; ask the user first)

- Risen Depths, Experience Island and Karma have no creatures besides healers. No spawn data for them exists here.
- Karma's generated beach has no minimap image, so it probably shows as water. Its sand may not blend perfectly with
  the original ground.
- Small water-shade jumps at tile edges: Experience Island 19 points (faint), Fading Island 90 points (some large).
- About two thirds of Fading Island's land is named "Helyas revenge (general area)" (area 10111).
- On Fading Island, Hardluck town has no pathing (map 907 had none either) and 30 placeholder quest NPCs have no quests.
- Many landmasses in the connected world are missing from the in-game world map; `docs/azeroth-map.png` shows them all.
- Character guid 560 was last seen logged out on standalone map 1412 and was left there.
