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

### World build (2026-12-12, approved mock-up below, built straight on Live)

- `make_ocean_maps.py`: new seas 1466 Central (frame 62,0), 1467 Dragon (92,-36), 1468 Southern (40,62),
  1470 Southeastern (102,62), 1471 Southwestern (155,62); EK's frames (1461, 1465) at column 107; WRAP 168,
  HEIGHT 126. `owner()` covers every tile of the torus once (self-checked: 21168 tiles, each with its full
  neighbour ring inside its own frame).
- Canonical rows are -35..90, not -36..89: Northrend's frame cannot reach row -37, so its row -36 (and the other
  north frames') is the southern band's row 90 as overlap. Same 126-row world, nothing visible moves.
- Outland test area: `REMOVED[0]` (map 0 tiles x3-9 y54-60, row 60 to x27, plus 26,59 and 27,61). 1461 generates
  ocean there and no rule hands anyone to map 0 for them; map 0 keeps them server-side.
- Islands moved to 1461 tiles Fading 49,2; Azzarfaire 53,29; Experience 53,38; Risen 53,46; Karma 47,60 (shore
  46-48 x 59-61). Spawns, Fading's waypoint paths, graveyards, teleports and characters on them move with
  `tools/move_islands_sql.py` (`data/sql/db-world/seamless_islands_move.sql`, undo beside it).
- Client exe: `oceanMaps` default (wowdecomp `CWorldSceneRender.cpp`) lists 1466-1471 (shipped with the exe below).
- Retail places load natively (user: no retroporting). wowdecomp `CascSource` reads a `places=` registry
  (`host;wdtFileDataID;dx;dy;index;x0;y0;x1;y1`) and serves each place's own split tiles under the sea's tile names,
  moved by `RetailTerrain` `ShiftAdt`. Rows: `tools/make_places.py`. Shipped to the Dev folder 2026-12-12 (exe first,
  then `Data/Retail/Registries/great-sea-places-*/places.csv` and the ini line; an older exe rejects the key and
  loses every Retail asset).
- Round 2 (user): 5 more surface islands (Harandar, Isle of Thunder, Exile's Reach, The Wandering Isle, Siren Isle),
  `tools/places_round2.json` from wowdecomp `build/great-sea-measure/layout2.py`. Places go only on generated ocean;
  the Eastern Kingdoms stay as they are (no Retail Quel'Thalas). Underground/undersea maps (Hallowfall/Azj-Kahet,
  Zaralek, Nazjatar, Undermine) are not in the ocean; later as own maps with portals, if wanted.
- Server terrain under all 19 places: `tools/place_server.py export|extract|install` (the client's own Retail adapter
  via RetailAssetProbe --prepared-batch, then the server extractors; the West Sea run carries the five islands, since
  a map's collision is one tree). Running make_ocean_maps.py install again wipes it: rerun place_server after.
  Installed on Live 2026-12-12; backup E:/EsteriaBackups/great-sea-places2-20261212-1851. Open: minimap shows ocean.
- Backup: path in `G:/housing-build/seamless-islands/backup-path-3.txt` (all Seamless patches, 146x server files,
  touched rows).

### Final mock-up (2026-12-12)

wowdecomp `build/great-sea-final.png` (`render6.py`): the coastal layout plus the whole-globe world below. User
decisions:
- **North-south: straight, seamless wrap** (torus), not a pole crossing.
- **Remove Blizzard's Outland test area** from the world: land at old global tiles 64-71 x 54-60 and the shallow strip
  along row 60 out to tile 86 (Azeroth map 0 tiles that 1461 now carries as continent copies). On the sea map those
  tiles must become generated ocean, with no handoff to map 0 there. With EK's half moved, they are at gx 110-133.
The mock-up itself is not yet marked approved; the user asked to see it.

### Whole-globe world (2026-12-12, user request)

The user wants "complete globe traversal": the world becomes a full rectangle with no missing corners, wrapping east-west
as now and also north-south. Drawing: wowdecomp `build/great-sea-globe.png` (`render5.py`, on top of the coastal layout).

- The south band (rows 63-89) now spans the whole width, 168 columns. One sea map owns at most about 62 columns, so it
  is three seas: south (gx 41-102, Pandaria and Khaz Algar), southeast (103-155, open ocean) and southwest (156-169
  plus 2-40 across the east-west wrap, open ocean). With the centre and north seas that makes five new sea maps.
- North-south wrap is a torus: leaving the north edge (row -36) enters the south edge (row 89) at the same column.
  This needs a second WRAP for rows in `owner()`/`target_tile()` and handoff rules between every northern edge sea
  (1464, 1463, new north, 1465) and the south seas, whose column ranges differ, so one edge pairs with several seas.
  Not decided: a real pole crossing (exit north, reappear on the north edge half the world away, heading south) is
  more globe-like but cannot be seamless, because the terrain past the edge would have to show the far side.

### Coastal layout (2026-12-12, latest island proposal, not yet approved)

The user rejected the wrap strip below ("completely unnatural"). They asked to scatter the islands that aren't on Retail's
map along the real coasts of Kalimdor and EK instead of building a new ocean for them. Proposal: wowdecomp
`build/great-sea-coasts.png`; data `build/great-sea-measure/world4.json`, made by `world4.py 46 0 0 3` and `render4.py`.
No wrap widening: those islands use existing sea-map tiles only (1461, 1462, 1464). The centre, north and south seas
and the continents are as in the wrap-sea layout.

- Off EK's east coast (global, EK's half already +46): Fading Island 156,2 (northeast of Quel'Danas); Azzarfaire
  160,29; Experience Island 160,38; Risen Depths 160,46; City of Karma 153,59 (south of Stranglethorn).
- Off Kalimdor's west coast: Jorundall 10,-7 (northwest corner sea 1464); Rotting Mire 6,10; Whispering Reef 3,21;
  Verdant Wilds 9,28; Un'gol Ruins 3,38; Dread Chain 12,44; Molten Cay 4,53; Skittering Hollow 13,59.
- They cannot sit closer in: the tiles next to a coast belong to the continent's own map, not the sea map.

### Wrap-sea layout (2026-12-12, replaced by the coastal layout above)

The user found the centre too crowded and asked to extend the ocean west of Kalimdor and east of EK and put the
islands that are not on Retail's map there. That is one sea (the world wraps), so the wrap strip widens by 38 columns
(16 shown west of Kalimdor, 22 east of EK). Proposal: wowdecomp `build/great-sea-wrap.png`; data
`build/great-sea-measure/world3.json`, made by `world3.py 46 16 22 3` and `render3.py`.

- Same three new seas as below (centre 46 wide, north, south), plus the wider wrap sea: about 4 new sea maps in all (the
  wrap strip needs a northern and a southern part, rows -36..0 and 1..63). WRAP becomes 122 + 46 + 38 = 206.
- **Our five islands move off 1461** to the east part of the wrap sea, same north-south order: Fading Island 174,8;
  Risen Depths 176,24; Experience Island 179,36; City of Karma 179,43; Azzarfaire 176,50 (top-left global tile of the
  old rect incl. shore). This means rebuilding and reinstalling them, which is on Live; the standalone maps stay.
- **Expedition islands** go to the west part, one column north to south: Jorundall -9,-17 (north part); Verdant Wilds
  -9,5; Un'gol Ruins -8,14; Dread Chain -8,21; Molten Cay -8,30; Rotting Mire -8,38; Skittering Hollow -9,46; Whispering
  Reef -8,53.
- Continents, with three water tiles between footprints: Broken Isles 87,9; Kul Tiras 87,35; Zandalar 69,36 (centre);
  Dragon Isles 105,-34 (north); Pandaria 68,64 and Khaz Algar 44,64 (south). Kul Tiras is still 22 tiles from Retail's
  spot: Tol Barad and the stock BfA isles (part of map 0, not movable) sit there.

### Retail-map layout (2026-12-12, proposed, replaced by the wrap-sea layout above)

The user then asked for every place where Retail's own world map puts it ("pandaria in the South"), allowing larger seas
or a new centre. Proposal: `build/great-sea-lore.png` in wowdecomp; data `build/great-sea-measure/world2_46.json`,
made by `world2.py 46` and `render2.py`. Targets come from Retail UiMap 947 (Azeroth) via `UiMapAssignment`:
east-west mapped across the sea between Kalimdor's east coast and EK's west coast, north-south by a fit on Kalimdor,
EK and Northrend.

World change: Eastern Kingdoms' half (1461 and 1465) moves 46 columns east (WRAP 122 -> 168), and three new sea maps
without a continent fill the space:
- **New centre sea**, gx 63-108, rows 1-63 (Northrend's sea keeps rows 1-3 for gx up to 92): Broken Isles, Kul Tiras,
  Zandalar and all eight expedition islands, which sit between Zandalar and Kul Tiras.
- **New north sea**, gx 93-138, rows -36 to 0, east of Northrend's sea: Dragon Isles.
- **New south sea**, gx 41-102, rows 63-89, under Kalimdor's frame and the centre: Pandaria and Khaz Algar.
Off Retail's spot: Broken Isles 0.5 tiles, Khaz Algar 4, Zandalar 9, Pandaria 12, Dragon Isles 15, Kul Tiras 21 (Retail
puts it where the CoA islands now sit beside EK). Not yet approved by the user.

| Place | Retail map | Footprint | Top-left gx, gy | Sea | dx, dy |
|---|---|---|---|---|---|
| Dragon Isles | 2444 | 33x34 | 105, -34 | new north | 93, -49 |
| Pandaria | 870 | 27x22 | 68, 64 | new south | 50, 47 |
| Broken Isles | 1220 | 20x23 | 87, 9 | new centre | 73, -9 |
| Kul Tiras | 1643 | 21x17 | 87, 33 | new centre | 69, 12 |
| Zandalar | 1642 | 15x18 | 75, 41 | new centre | 54, 18 |
| Khaz Algar (surface) | 2552 | 14x11 | 44, 64 | new south | 14, 42 |
| Verdant Wilds | 1882 | 5x5 | 87, 30 | new centre | 86, 29 |
| Un'gol Ruins | 1813 | 4x4 | 101, 51 | new centre | 69, 21 |
| Dread Chain | 1893 | 4x5 | 95, 51 | new centre | 65, 24 |
| Jorundall | 1879 | 6x7 | 79, 33 | new centre | 71, 31 |
| Molten Cay | 1897 | 5x6 | 81, 24 | new centre | 54, -3 |
| Rotting Mire | 1892 | 4x5 | 100, 57 | new centre | 89, 45 |
| Skittering Hollow | 1898 | 5x4 | 93, 58 | new centre | 54, 44 |
| Whispering Reef | 1883 | 4x5 | 82, 17 | new centre | 56, -14 |

Global coordinates in this table are in the widened world (EK's half already +46).

### Measured and approved (2026-12-12; replaced by the Retail-map layout above)

Step 1 is done. All 14 Retail places were measured from the local Retail install (12.1.7.71423, `T:/World of Warcraft`,
read with wotlkconv's `CascStorage`; every root ADT, per 33-yard chunk). Sea level is 0 on all of them. Scripts,
`places.json` (land masks), `layout.json` and `layout.csv` are in wowdecomp `build/great-sea-measure/` (git-ignored);
the drawing is `build/great-sea-layout.png` (40 px per tile, top row gy -77). Footprint = land tiles plus a one-tile
shore ring, offshore isles included, no rotation. Global tile = Retail tile + (dx, dy).

**The user approved these positions.** Dragon Isles is approved to get its own new sea map (draft below, not yet
approved as drawn).

| Place | Retail map | Footprint | Top-left gx, gy | Sea map | dx, dy |
|---|---|---|---|---|---|
| Pandaria | 870 | 27x22 | 3, -35 | 1464 | -15, -52 |
| Broken Isles | 1220 | 20x23 | 94, -35 | 1465 | 80, -53 |
| Kul Tiras | 1643 | 21x17 | 3, 38 | 1462 | -15, 17 |
| Zandalar | 1642 | 15x18 | 47, 5 | 1462 | 26, -18 |
| Khaz Algar (surface) | 2552 | 14x11 | 107, -15 | 1465 | 77, -37 |
| Dread Chain | 1893 | 4x5 | 6, 24 | 1462 | -24, -3 |
| Jorundall | 1879 | 6x7 | 82, -10 | 1463 | 74, -12 |
| Molten Cay | 1897 | 5x6 | 47, 57 | 1462 | 20, 30 |
| Rotting Mire | 1892 | 4x5 | 111, 35 | 1461 | 100, 23 |
| Skittering Hollow | 1898 | 5x4 | 110, 50 | 1461 | 71, 36 |
| Un'gol Ruins | 1813 | 4x4 | 6, 12 | 1462 | -26, -18 |
| Verdant Wilds | 1882 | 5x5 | 49, 36 | 1462 | 48, 35 |
| Whispering Reef | 1883 | 4x5 | 58, 54 | 1462 | 32, 23 |
| Dragon Isles | 2444 | 33x34 | 46, -73 | new | 34, -88 |

Dragon Isles fits nowhere in the existing seas (largest free block 29x35). Draft: a sixth sea, no continent, offset
(31, -77) like 1463's columns, owning gx 33-92, gy -76..-36; 1463 then starts at gy -35 so the seam has overlap on both
sides (same pattern as the corners). Needs: a free 3.3.5 map ID (Retail's 1466 is irrelevant; check our Map.dbc),
`SEAS` + `owner()` in `make_ocean_maps.py`, the boundary rules, `make_sea_map_ui.py` placements, Map.dbc row via
`make_test_map.py`, server grids. North of the corners stays the world's edge.

Not checked: land under the sea surface beyond one tile (Whispering Reef's reefs may be cut), duplicate shapes against the
unnamed BfA isles, gaps between places are only one water tile. Zephras Isle is still unmeasured.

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
- **Since 2026-12-13 the world map art patch loads after it** (`Patch-` + 40 Z + `WorldMapArt.MPQ`,
  `tools/make_world_art.py`). It carries whole copies of `WorldMapContinent` and `WorldMapTransforms` (the Azeroth view
  drawn as the whole atlas from the user's parchment art). Rebuild it after the island patch or `make_sea_map_ui.py`:
  `python tools/make_world_art.py install R:/Users/Zach/Documents/GitHub/wowdecomp/docs/great-sea-world-map/parchment-final.webp`.
  Rollback: delete that MPQ.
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
