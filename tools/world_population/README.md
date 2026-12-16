# Esteria world population — donor acquisition

Started 2026-12-14. Scope: civilian/service NPCs, guards, monsters, rare creatures, critters and aquatic life
for newly added continents and islands. Do not import expansion quest progression or server implementations.

## Source acquisition

- `sources.json`: pinned Git commit/blob IDs and release archive sizes, selected WHE population tables,
  LegionCore base world SQL and Zephras-specific ForeverCore updates.
- `regions.json`: candidate donor priority and source terrain map IDs. These are not verified spawn counts.
- `cache/`: ignored raw source files only; never a database update directory. Source license/provenance
  must be reviewed before distributing data or derived outputs.
- `acquire_sources.py`: default mode verifies existing files; explicit `--download` downloads into cache
  atomically. No extraction, SQL execution, server access, or live database changes.

From the repository root, using Python 3.10+:

```sh
python tools/world_population/acquire_sources.py
python tools/world_population/acquire_sources.py --source whe --download
python tools/world_population/acquire_sources.py --source forever --source forever_updates --download
python tools/world_population/acquire_sources.py --source dynasty --source legion --source ashamane --download
python tools/world_population/acquire_sources.py --source tdb_1127 --source tdb_1210 --download
```

About 1.2 GB of donor downloads plus extraction space is required. Git files are checked against their
Git blob SHA-1 and byte size. Release archives are checked against the published byte size only;
record local SHA-256 and verify an upstream digest when available. Full dumps must be unpacked and
inspected in a disposable, unprivileged scratch database, not the live or dev Esteria database.
Never run untrusted dump statements without review; do not import auth, characters or stored routines.
The Zephras update manifest is a starting subset, not a complete dependency chain; audit all subsequent
Forever updates touching map 2991 and associated entry IDs before deriving a final snapshot.

## Next gate: census

For each donor snapshot and region, count spawn rows, distinct entries, creature types (including critters
and wild battle pets), visible base-phase rows, unique display IDs, movement paths and missing joins.
Report per zone where supported. Compare overlaps and reject phase duplicates, quest summons, transport
passengers, instance maps and invisible/script helpers. Preserve ordinary neutral, friendly and hostile
creatures. A region with no documented or verified spawns remains a gap, not an empty successful import.

## Integration requirements

Use current `modules/mod-seamless-ocean/tools/make_places.py`, `places_round2.json`,
`make_ocean_maps.py` and the actual deployed terrain registry as authority. Route each source tile
to its owning host frame, accounting for both wrap axes and the source tile mask. World coordinates
follow the existing move_islands_sql.py convention: X decreases along tile rows, Y along columns.
Shift absolute waypoints with their spawn, reject paths crossing host maps until supported, validate Z
against the correct terrain or WMO floor (including floating Zephras), and require pathing where needed.
Do not assume WHE map IDs or 3.3.5 display IDs are compatible. Resolve collision-free entry/GUID/display
IDs against actual Esteria data, preserve existing templates, and report unresolved assets.

WHE F-158 writes Isle of Thunder spawns on map 870, not the local source map 1064.
WHE F-134 uses map 860, while local Wandering Isle terrain uses map 2794. Verify terrain matching.
Draenor's current terrain is map 1116, not the separate 6.2 Tanaan map. Harandar is removed from the
current sea registry. Argus/Nazjatar are conditional future regions, not current live sea imports.

Only after source census, collision checks and coordinate validation should generated, reversible
Esteria SQL be staged under data/sql/updates/pending_db_world per repository guidelines. No
deployment or build is authorized by this acquisition step.
