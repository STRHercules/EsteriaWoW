# Esteria world content importer

Brings the open world of Esteria's imported continents and islands to life: people, monsters, wildlife, objects, loot and
quests, taken from pinned public databases and rebuilt for Esteria's maps, client and rules. Started 2026-12-14 as donor
acquisition; quests were added to the scope on 2026-12-25.

**Live since 2026-12-26.** These tools still only build and test, in private containers (`world-test*`; another set with
`WORLD_TEST_NAME`). Installing on Live is a release of its own and needs approval. `generated/` holds exactly what was
released: the SQL in the order it loads, `sql/undo` (run in reverse, `90_quest_zones.sql` last) and the client patch. Its
sources and their licences, two of them unstated, are in `sources.json`. The server never loads this folder by itself, and
must read `quest_template.QuestSortID` as int32. What is done and what is missing: `COVERAGE.md`, `blocked_quests.tsv`.
Levels and rewards that follow the player: `SCALING.md`.

## How it works

```sh
sh build.sh                                        # donors in, checked SQL out, loaded into the private database
python -m unittest test_world_population           # numbers, references, same result twice
python disposable.py boot [worldserver]            # does the real worldserver accept it
python disposable.py play "Zephras Isle" --race 1,2,28 --relog --clients 3  # real sessions play the quests; each client takes the next race
python disposable.py scale --clients 2             # level 20 and level 80 at the same creature
python report.py                                   # COVERAGE.md and blocked_quests.tsv
python client.py plan FOLDER                       # the client patch on top of the current client; `install FOLDER` publishes it
```

| Step | What it does |
|---|---|
| `acquire_sources.py`, `adapter_*.py` | download pinned donors, read their SQL as data (never execute it) |
| `ibd.py`, `packages.py` | read raw MySQL table files and Retail's reward packages; no foreign server or program is run |
| `snapshot.py` | read-only copy of what Live has, to check every number against |
| `fill.py` | givers, targets, loot and whole quests the main donor lacks, from the other donors and Retail's objectives |
| `transform.py`, `terrain.py`, `floors.py` | move everything to the sea maps, onto real ground; new numbers in `idmap.json` |
| `displays.py`, `items.py`, `gear.py` | looks from Esteria's client, original items with 3.3.5 statistics |
| `repair.py`, `quests.py` | fix or drop broken rows; prove each quest can be finished, else disable it with a reason |
| `grow.py` | quest gear that grows with its owner; needs `ScalingStatDistribution.dbc` in the client. Also caps vendor prices |
| `zones.py`, `collide.py`, `export.py` | map zones, no collision with Live, SQL with an undo file |

Rules: `idmap.json` is only ever added to. A quest that cannot be finished stays disabled. "Stand-in" in a script comment marks an
objective met by speaking or by reaching Retail's map marker, where the original event is not rebuilt.

## Source acquisition

- `sources.json`: pinned Git commit/blob IDs and release archive sizes, selected WHE population tables,
  LegionCore base world SQL and Zephras-specific ForeverCore updates.
- `regions.json`: candidate donor priority and source terrain map IDs. These are not verified spawn counts.
- Donors fetched by hand are under `manual_sources` in `sources.json`: `bfa` and `draconic`, unpacked in `<work>/donors`.
  Neither states a licence. The owner chose on 2026-12-26 to publish what is derived from them in `generated/`.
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

## Rules for the census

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
Esteria SQL be staged. No deployment is authorized by a finished build.
