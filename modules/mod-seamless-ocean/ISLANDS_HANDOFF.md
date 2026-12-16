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
- [ ] Zephras Isle (from WoW: Forever; in the air, with open, sailable sea underneath) - source surveyed, see below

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
unnamed BfA isles, gaps between places are only one water tile. Zephras Isle measured separately (see "Zephras Isle source").

### Suggested order

1. Measure all 15 places from Retail data: tile mask without the surrounding ocean, heights, sea level.
2. Draw every one to scale on `docs/azeroth-map.png`. **Get the user's approval of the positions before converting.**
3. Pilot one expedition island from Retail to finished sea tiles in a separate stage folder and client copy. The plan
   suggests Verdant Wilds.
4. Then the other expedition islands, then the continents. Zephras Isle can go separately (source found, see below).

### Zephras Isle source (surveyed 13 Dec 2026)

- **Identity:** Forever map **2991** `Zephras Isle`, own WDT FileDataID 7198644, AreaTable 16593, UiMap 2521/2665.
  Rows read from `C:/ForeverServer/data/dbc/enUS/*.db2` (decrypted by that repack's extractor, build 1.60.1.70124).
- **Encryption is not a blocker.** wotlkconv opened `T:/World of Warcraft` product `wowf` 1.60.1.71346 with
  `~/.cache/wotlkconv/WoW.txt` and extracted the WDT, all 72 obj0 files, one full tile set (root/obj0/obj1/tex0/lod/
  minimap) and every placed M2 and WMO root (294 + 41) with no zero-filled or failed files. Options go after
  `casc extract`, not before it. WMO groups, skins, anims and textures were not tried yet.
- **Footprint:** WDT tiles x 25-33, y 22-29 (72 tiles incl. sea rim); land is about 6x5 tiles. Plateau 600-970 yd,
  peak about 1460; terrain falls to about sea level at the cliff foot. 3893 M2 and 166 WMO placements, all at z 589+.
  WDT has a `MAI2` chunk after `MAID` that the converter may not know.
- **Look:** floating isle chained to anchor pylons, city on the east side, docks and small platforms to the south.
  Previews: `G:/housing-build/seamless-islands/zephras-survey/` (minimap stitch, height map, MAID and model ID lists).
- **User decision (13 Dec):** it floats, above the centre of the Great Sea. Ask before anything that conflicts with an
  existing island or needs approval under this handoff.
- **Orientation:** ForeverServer grids `2991_<y>_<x>.map` hold rows = y, columns = x (checked against the minimap).

### Zephras Isle floating plan (13 Dec 2026, spot approved)

- **Approved by the user 13 Dec:** this spot, and an underside made of existing 3.3.5 floating-rock models.
- **Spot:** Central Sea 1466, Forever tile + (46, -8): kept land x 26-31, y 23-29 -> global gx 72-77, gy 15-21.
  All 1466 generated ocean, no place overlaps it, nearest is Broken Isles 10 tiles east. Drawing:
  `G:/housing-build/seamless-islands/zephras-survey/zephras_spot.png` (on wowdecomp `build/great-sea-preview-legend.png`).
- **How it floats:** load it natively like the Retail places (no conversion), from the client's existing Forever source
  (`Data/Retail/ForeverCasc.ini`, wow_classic_beta 1.60.1.70124, the build the ForeverServer data came from). Only the
  29 tiles holding kept land are taken; the rest of the box stays the sea's own ocean. No Z shift: the plateau is
  already 600-970 yd above sea level.
- **Cut:** cells below 400 yd that connect to the box edge are cut (`floatmask.py 400`, same folder): 5.12 km2 kept,
  nothing inside the plateau falls below the cut. 400 leaves a ~200 yd cliff skirt hanging under the rim. In 3.3.5
  holes: 4429 whole chunks kept, 360 partly kept, 2469 low-res hole quads cut inside those.
- **Client work (wowdecomp):** (1) `SourceForPath` sends every `world/maps/` name to Retail only; route a host tile to
  Forever when Forever's `places` registry claims it. Models then come back as `forever/<id>` on their own
  (`CascSource::Read` scopes the source). (2) A per-place float mask (precomputed hole bits per chunk, from the tool)
  applied after `ShiftAdt`, plus ocean MH2O at the sea's level in every chunk of those tiles (the Forever tiles carry no
  ocean). (3) Its place index (top five object-ID bits) must not collide with the Retail places: 1-19 are used.
- **Underside:** terrain is see-through from below (back faces culled; terrain render never turns culling off), so
  from a ship the plateau vanishes. User choice: place large existing floating-rock models (Nagrand/Netherstorm style,
  already in our client) under the plateau.
- **Server:** the same prepared tiles through `place_server.py`, so the grids carry the holes and the ocean. Check that
  a player at sea under the island is not snapped to the plateau (grid height above the unit should be ignored; verify in
  `Map::GetHeight`) and that corpses/graveyards don't land on it.
- **Built 2026-12-13 (uncommitted, nothing installed):**
  - wowdecomp: `FloatAdt` (fine holes + ocean layer) and `AddDoodads` (rocks into _obj0 with chunk refs over their full
    reach) in `RetailTerrain.cpp`; `places` rows take a 10th field, the float mask file; `SourceForPath` sends a host
    tile to Forever when Forever's registry claims it (`HostsPlaceTile`); `RetailAssetProbe --prepared-batch ... forever`.
    `RetailTerrainTests` covers all three on a real Zephras tile and passes. Shares the working tree with the other
    session's uncommitted place area-ID change (`kPlaceAreaBase`); commit both together or separately with care.
  - EsteriaWoW tools: `make_float_mask.py` (mask + 28 Nagrand floating rocks, scaled so every bottom stays 200 yd above
    the sea; output `G:/RetroportWork/great-sea/zephras/zephras.mask`), `make_places.py` FOREVER list (place index 20,
    `python make_places.py <places.csv> <forever.csv> <mask>`), `place_server.py` exports Forever tiles through the probe.
  - Preview of the rocks: `G:/housing-build/seamless-islands/zephras-survey/zephras_underside.png`.
- **Forever re-pinned (user, 2026-12-13):** the old beta pin (1.60.1.70124) no longer serves 13 of Zephras's 29 root
  ADTs from the CDN, so Forever moves to the live build in `T:/World of Warcraft`: product `wowf`, build
  `c92e92629e8cc3b3e5c28db0b6429cc4`, cdn `7fb9853baf594337cef6b5ef7b101d91`, 1.60.1.71346 (wowdecomp CascSource now
  accepts `wowf`; `config/ForeverCasc.example.ini` updated). All 29 tiles prepare from it, local and CDN identical.
- **No CASC at runtime for map data (user, 2026-12-13):** pull from the local install and ship our own MPQ, as
  SeamlessPlaces-01..09 do for the Retail places (they hold originals named `EsteriaRetail\<product>-<build>\2\<id>.bin`,
  which CascSource reads before any CDN). `place_server.py pack-forever` builds `Patch-` + 31 Z + `SeamlessZephras.MPQ`
  the same way, from what the export read (tiles, models, WMOs, textures, skins). Players' `ForeverCasc.ini` must then
  name product `wowf` and that build, or the packed names won't match.
- **Staged 2026-12-13 (not installed):** `G:/RetroportWork/great-sea/zephras/work2/client/` +
  `Patch-` + 31 Z + `SeamlessZephras.MPQ`, 1900 originals (29 tiles, 461 models, 111 WMO files, 778 textures), 435 MB.
  The T: install streams, so 468 textures it never downloaded came once from the CDN at the same build, at build time.
  Server-side, the 3.3.5 underside rocks have no collision yet (extract only sees prepared Forever files).
  Still to do before a test client: rebuild the exe, a test client copy with the MPQ + a `wowf` ForeverCasc.ini +
  registry (places row + mask), place_server extract into a stage, AreaTable 116593. Moving the client's Forever pin
  also re-keys the Forever race assets (their cache is under `wow_classic_beta-dd3d…`): pack or re-cache them first.
- **Shipped to Dev 2026-12-13 ~17:45 (user-approved):** new Wow.exe, re-keyed `patch-Forever-001.MPQ` (same 1117
  Forever originals under `wowf-c92e…`; 16 newer versions, no table layout change, the 6 dropped rows unused by us),
  the 16 Forever tables in `Data/Retail/Cache/ForeverDecoded/wowf-c92e…/2/tables`, the SeamlessZephras MPQ, registry
  `Data/Retail/Registries/great-sea-zephras-9bcf9788b61d`, and the `wowf` ForeverCasc.ini. Backup (5 Dev files + Live
  1466 tar): `E:/EsteriaBackups/zephras-isle-20261213-174040`.
- **Paused by the user (2026-12-14):** Draenor goes into the ocean first, then one server terrain build for every sea.
  The Central Sea extract in `G:/RetroportWork/great-sea/server4` was stopped mid-pathing (`files/` = server3's Retail
  inputs hard-linked + Zephras's; `out/` is incomplete). Live is untouched (1466.vmtree hash unchanged), no restart.
  Not yet run: `make_place_maps.py install` + `make_world_art.py install` (Zephras area names and minimaps; the first
  try failed on the extract's MPQ lock and changed nothing). `place_server.py extract` now also adds stock 3.3.5 models
  named by prepared tiles (the rocks' collision).
- Fixed in wowdecomp: `RetailPath` hard-coded `retail\`, so a Forever tile named its models and textures as Retail
  files; it now uses the source being read.
- Some edge rocks reach past the outline (west, south): their tops may show from above. Check in game.
- **Also:** Forever AreaTable 16593 is not in our DBC; map its area IDs to a new Zephras Isle row (ID 116593: `kPlaceAreaBase` + 16593, the other session's scheme). Creatures and quests
  are out of scope until asked. Test only in a separate client copy and stage; nothing goes to Live without approval.

### Pathing for every sea (2026-12-14, installed on Live)

- Built in docker volume `esteria-pathing` (`/p/w`) from Live's own grids and collision: maps = symlinks to each
  sea's place + West Sea island tiles (the tile set the extracts use), vmaps = Live's. `mmaps_generator <map>
  --threads 16`; a whole-map run skips tiles that already have a valid mmtile with the same settings, so seeded seas
  only built their gaps. 12 min for everything, plus the retry below.
- **Navmesh origin:** a sea's .mmap origin comes from its largest tile coordinates, and every mmtile stores its x,y
  relative to it. 1464 and 1466's tile sets had grown by a tile since their Live pathing, so those two were rebuilt
  whole; 1462/1467/1468/1470 keep Live's origin and old tiles. Check before mixing: a `--tile` run on an existing tile
  writes only the .mmap.
- **Too many vertices (65535, Detour's 16-bit polygon vertex index; not a setting):** 145 tiles failed. Fixed with
  per-tile `maxSimplificationError: 2` in `src/tools/mmaps_generator/mmaps-config.yaml` (all 145 built). Override
  keys are **"tileY,tileX"** of the generator's log `[tileX,tileY]` (Config::GetConfigForTile looks up
  MakeTileKey(tileY, tileX)).
- Result on Live: 1462 117, 1464 24, 1466 1017, 1467 594, 1468 468, 1470 48, 1471 479 mmtiles. Tiles still without
  pathing are flat seabed grids (no height data), which the generator skips. Mmtile names use the grid's order
  (`<map><y><x>`). Backup of Live's old pathing: volume `esteria-pathing`, `/p/backup-live-mmaps-20261214`.
- CDN (`G:/CDN`, serves `G:/CDN/client/live` -> `G:/3.3.5a - Dev`, rebuilds its manifest when Dev holds still):
  manifest live-20261214105935 matched Dev file for file (19306; sizes; sha256 of everything changed in 2 days),
  Wow.exe and zephras.mask downloaded through it hash-equal.

### Zephras Isle sunk into the sea (2026-12-14, replaces the floating plan above)

- **Why (user, after seeing it in game):** it was not meant to float. The Forever map's cliffs run unbroken from the
  plateau to a flat floor at about 1 yd (our sea level); the map has no water and holes out that floor, which is what
  made it look like a sky island. Renders: session scratch `zephras_sections.png`, `zephras_cut_compare.png`.
- **How:** `make_float_mask.py` now writes a sink mask: ground below 120 yd joined to the box edge (the floor, flat
  filler plates at 20-110 yd with straight edges, the cliffs' gentle foot), slivers under 6 cells, and anything not
  joined to the island go down to the open sea's floor, -500 (1466's generated ocean grids). Bits are per MCVT vertex,
  decided over the whole place, so tile and chunk seams agree (self-checked). No underside rocks. 30 tiles (was 29:
  +(28,29) (29,29), -(26,29)), `make_places.py` ZEPHRAS_TILES updated. Picked 120 from renders at 20/60/120: lower
  keeps straight-edged plates and a straight west slope standing in the sea.
- **wowdecomp:** `SinkAdt` (RetailTerrain.cpp; test `CheckSink` in terrain_tests, passes on a real Zephras tile);
  mask rows of 9728 hex = sink bits, `floor;<z>` row; CascSource runs SinkAdt before FloatAdt's ocean layer.
- **place_server.py:** `FOREVER_MASK` -> `G:/RetroportWork/great-sea/zephras/sink/zephras.mask`; fixed `probe`'s Forever
  filter, which dropped the map tiles themselves (only Forever models were re-prepared).
- **Installed (user-approved):** backup `E:/EsteriaBackups/zephras-sink-20261214-013910` (Wow.exe, ForeverCasc.ini,
  SeamlessZephras, WorldMapAreas, WorldMapArt, Live 1466 maps+vmaps tar). Dev: new Wow.exe
  (`bin/Win/WowClientRetailInventoryPlex.exe`), SeamlessZephras MPQ (1935 originals) from
  `G:/RetroportWork/great-sea/zephras-sink/client`, registry `great-sea-zephras-b9269e8e8472` (places.csv + mask) named
  in ForeverCasc.ini, then `make_place_maps.py install` + `make_world_art.py install`. Live: 1466 from
  `G:/RetroportWork/great-sea/zephras-sink` (`files/` = server4's hard-linked, Zephras's 30 tiles re-exported), extract
  without pathing.
- Live install 2026-12-14 ~02:40: `place_server.py install G:/RetroportWork/great-sea/zephras-sink` (1158 grids, 756
  vmtiles; Live's old 1466 pathing kept, none for Zephras). The old Zephras-only grid 1466 y21 x10 (`14662110.map`) was
  reset to the ocean template; a mistyped delete of `14661021.map` (an ocean grid) was restored from the backup tar.
  `housing-stage` restarted twice, `stage-chat-forward` restarted.
- **Lowered 600 yd (user: "this placement is *perfect*", 2026-12-14):** `LiftAdt` (wowdecomp; test `CheckLift`) moves a
  place's chunks, doodads, WMOs, liquids and MFBO by the mask's `lift;<yards>` row; `make_float_mask.py` LIFT = -600.
  On Dev: Wow.exe with LiftAdt + the mask with `lift;-600`. Live matches since 2026-12-14 ~03:58: new step
  `place_server.py refresh G:/RetroportWork/great-sea/zephras-sink` (re-prepares Zephras's 30 tiles, patch-5.MPQ over
  the last extract, keeps its Buildings, runs both extractors side by side; 25 min instead of 52), then `install`.
  Checked: grids exactly 600 lower, kill plane -600, 756 vmtiles, all 7258 spawned models have a vmo.
- **Kill zones around it (user):** the Forever map's MFBO minimum plane is 350-614 yd (fall-into-the-void height); the
  server kills below it. Live's 30 Zephras grids were patched in place to -1000 (originals in session scratch
  `draenor/zg/`). SinkAdt now puts MFBO's minimum plane 100 yd under the floor; the refresh build carries it (Dev's Wow.exe
  predates it; it only matters to the server).
- **Zone map (2026-12-14, user: the map showed Kalimdor):** Zephras had minimaps and areas but no WorldMapArea row.
  `place_server.py forever-maps` now also saves Forever's UiMap 2521 "Zephras Isle" (area 16593, art 2031, 12 tiles)
  into zephras.json + the art BLPs; `make_place_maps.py` builds it as a Retail zone (WorldMapArea 3102, map 1466,
  area 116593, dir ZephrasIsle, continent 1) and gives Zephras transform rows like the Retail places. Installed on Dev
  with make_world_art.py after it.
- The Forever terrain keeps its own holes in the sunk floor (2204 whole chunks, now 500 yd under water) and in 17 land
  chunks, as in the original.

### Draenor (2026-12-14, installed on Dev and Live with Zephras Isle's server side; not yet tested in game)

- **User decisions:** all of Draenor (Retail map 1116, WDT 842315; its own older Tanaan, not 6.2's map 1464), south of
  Kalimdor in 25 new rows of ocean at the south edge (chosen over spots under Pandaria and under EK). Previews:
  scratchpad copies only; the chosen one is drawn by `preview_kal.py` (session 5c3b3275).
- **World grows to 168 x 151** (`make_ocean_maps.py` HEIGHT 126 -> 151). The new rows 91..115 belong to the southern seas
  1468/1470/1471, whose frames already reach row 125: no new sea map. Northrend's row -36 is now row 115's overlap.
  Self-check: 25368 tiles, each owned once with its ring inside its frame. Only 1468/1470/1471's plans change; the
  other seven seas' plans are identical. Handoff rules 10010 -> 10161.
- **Place:** `make_places.py` `LATER` list: footprint 30x25 at gx 11, gy 89, dx -2, dy 76 (land gx 12-39, gy 90-112),
  all in 1471. Index 21, after Zephras's 20, so no shipped object ID moves. `make_place_maps.py` maps WDT 842315 to
  1116: 420 more area names, 8 zone maps (Frostfire Ridge, Gorgrond, Talador, Shadowmoon Valley, Spires of Arak,
  Nagrand, Tanaan Jungle, Ashran; garrison/city sub-maps skipped). Draenor's chunk areas were added to wowdecomp
  `build/great-sea-measure/retail_areas.json` (backup: `G:/RetroportWork/great-sea/draenor/retail_areas.backup.json`).
- **Staged in `G:/RetroportWork/great-sea/draenor/`:** `places.csv` (registry, all places + Draenor); `work/1471/files`
  (750 prepared tiles + models, the server extract's input); `mpq/` SeamlessPlaces-10 and -11 (9689 Retail originals
  not already in -01..09, 1.41 GiB, closure in `closure.json`); `client/` the three southern sea patches at 151 rows and
  `seamless_ocean_boundaries.sql`. `originals/` (2.2 GB) can go once the MPQs are accepted.
- **Still to do:** the world map art: `make_world_art.py` asserts the painting is 168:126 (4:3); at 151 rows the
  parchment needs 25 more rows (Draenor included) before it can be rebuilt. Then `make_place_maps.py install` and
  `make_world_art.py install`; the all-seas server build (1468/1470/1471 grids for the new rows + Draenor via
  `place_server.py`, whose `PLACES_CSV` must point at the new registry); Map/rules SQL on Live; a test client.
  `make_ocean_maps.py install` writes straight to Dev and Live: stage instead (see the session's `stage_seas.py`).
- **Installed 2026-12-14 ~00:10-01:00 (user-approved; the "still to do" above is done except pathing):**
  - Backup first: `E:/EsteriaBackups/draenor-zephras-20261214-000705` (the Dev files replaced below, a tar of Live's
    1466/1468/1470 maps/vmaps/mmaps and 1471 maps, the list of Live's .vmo files, a dump of `seamless_ocean_boundary`).
  - `make_ocean_maps.py install 1468 1470 1471`: install now takes map ids and leaves the other seas (and their place
    grids) alone. Output identical to the staged patches and SQL. Rules SQL applied to `housing_dev_world`: 10161.
  - Dev: SeamlessPlaces-10/-11 moved in from `draenor/mpq` (sha256 as in its receipt), registry
    `Registries/great-sea-places-2c3b6cb59b8d` (= `draenor/places.csv`) named in `RetailCasc.ini`,
    `make_place_maps.py install` (WorldMapAreas, 237 MB, also Zephras's minimaps and areas),
    `make_world_art.py install wowdecomp/docs/great-sea-world-map/great-sea-151-wow.png` (the user's 168:151 painting).
  - Live terrain via `place_server.py install G:/RetroportWork/great-sea/install-20261214` (junctions): 1466 from
    `server4` (Zephras; grids + collision, its partial pathing moved to `server4/1466/mmaps-partial-84pct`, Live's 930
    old 1466 mmtiles kept), 1468/1470 from `server3` (unchanged places; reinstalled because the ocean install resets
    grids; md5-identical to what Live had), 1471 built new (`draenor/work`, `extract ... no-pathing`, 16 min: 750
    grids, 468 vmtiles, 2138 new models). `place_server.py`: `PLACES_CSV` -> `draenor/places.csv`, `extract` takes
    `no-pathing`, `install` keeps Live's pathing for a sea built without it. `housing-stage` and `stage-chat-forward`
    restarted, "loaded 10161 boundary tiles".
  - **Not built: pathing (mmaps) for Draenor and Zephras Isle.** Only creatures need it; neither has any yet. Build later
    per sea (`extract` without `no-pathing`) or per tile (`mmaps_generator <map> --tile x,y`).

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
- **Place minimaps, zone names and zone maps** (2026-12-13, `tools/make_place_maps.py` -> `Patch-` + 40 Z +
  `WorldMapAreas.MPQ`, sorts between the island patch and WorldMapArt). Each Retail place's own minimap tiles (from T:,
  never downloaded), AreaTable rows for its Retail area IDs (copies of The Great Sea's row 214, so the chunks keep the
  IDs and show zone text), one zone map per Retail zone area (art from UiMapArtTile), City of Karma's rendered minimap
  and zone map. It carries whole copies of `AreaTable`, `WorldMapArea`, `WorldMapTransforms` and `md5translate.trs`:
  rebuild it after the island patch, `make_sea_map_ui.py` or any patch that changes AreaTable, then rebuild
  WorldMapArt. Rollback: delete it and rebuild WorldMapArt (old WorldMapArt in
  E:/EsteriaBackups/place-maps-20261213-160251). **Place area IDs live at Retail ID + 100000** (wowdecomp
  `RetailTerrain.h` `kPlaceAreaBase`, applied by CascSource to place tiles only; the tool's `AREA_BASE` must match),
  because 44 Retail IDs (Pandaria's 6001-6039 etc.) are our own IDs for other areas. That exe + data went to Dev
  2026-12-13 16:30; previous Wow.exe and both patches in E:/EsteriaBackups/place-areas-20261213-162851. A floating
  place (Zephras Isle, Forever) needs its own range or a check that its IDs don't collide with Retail's in 100000+.
  Isle of Thunder straddles 1462/1466, and its zone map shows the arrow only on 1466.
- **2026-12-14: maps fully explored, city maps, Draenor minimap** (`make_place_maps.py`). Each zone's art has its
  unconditional Retail exploration overlays (WorldMapOverlay/WorldMapOverlayTile, read from T: CASC; Zephras's from
  Forever via `place_server.py forever-maps`) drawn in, since 3.3.5 reveals only its own WorldMapOverlay rows. Dungeon,
  micro and orphan UiMaps with an area of their own now get maps (Dalaran 627, Suramar, Boralus, Dazar'alor, Dornogal,
  Valdrakken, Stormshield, Warspear, Lunarfall, Frostwall, Thunder Totem, ...); building-only micro maps (caves, no
  area) can't be picked by 3.3.5 and are left out. City areas are made top-level **in the client AreaTable only** so
  the client picks their map (zone text then names the city). `point_trs` now adds missing md5translate lines: the
  South-West Sea's stopped at row 29, so Draenor (rows 27-51) had no minimap. Backup before:
  E:/EsteriaBackups/place-maps-cities-*.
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
- Karma's sand may not blend perfectly with the original ground. (Its minimap is rendered since 2026-12-13.)
- Small water-shade jumps at tile edges: Experience Island 19 points (faint), Fading Island 90 points (some large).
- About two thirds of Fading Island's land is named "Helyas revenge (general area)" (area 10111).
- On Fading Island, Hardluck town has no pathing (map 907 had none either) and 30 placeholder quest NPCs have no quests.
- Many landmasses in the connected world are missing from the in-game world map; `docs/azeroth-map.png` shows them all.
- Character guid 560 was last seen logged out on standalone map 1412 and was left there.
