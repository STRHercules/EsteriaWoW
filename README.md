# EsteriaWoW

A self-hosted World of Warcraft 3.3.5a (WotLK, client build `12340`) server built on
AzerothCore with the PlayerBots fork, standard Eluna, Docker Compose and MySQL. Esteria
extends the stock game with dozens of new playable races, a third player faction, a
rebuilt client interface, a classless character system with every Conquest of Azeroth ability and talent, and account progression, player-built homes and a connected ocean with player-owned ships.

It is the server half of a matched pair. The client half is the
[wowdecomp Esteria fork](https://github.com/STRHercules/wowdecomp/tree/Esteria), which supplies the
native extensions (extended race IDs, Retail-style appearance, digital inventory) that
this server's packets and data assume.

This guide inventories the code and content tools. Check [module status](docs/status/Modules.md) and
the active configuration for a particular realm. **Installed** means the source is present. **Staged**
means the data is prepared and gameplay checks are outstanding. **Manual** features need separate setup.
Even an **enabled** module can depend on client packages or external services.

**Jump to:** [Features](#what-esteria-adds) · [Quick start](#running) · [Repository map](#repository-map) · [Where to look](#where-to-look) · [Status](#status)

| Section | Contents |
| --- | --- |
| [Playable races](#playable-races) | extended race IDs, registry, server support |
| [Freeborn](#freeborn-a-third-faction) | Third faction |
| [Great Sea](#the-great-sea-and-player-ships) | Ships, naval combat, world geography, fishing and salvage |
| [Progression and PvP](#account-progression-and-world-pvp) | Legacy, perks, character swap, bounties and Wilderness |
| [Activities](#collections-activities-and-alternate-progression) | Raids, Manastorm, challenges, Skate, casino, arcade and collections |
| [Housing](#housing) | Plots, houses, decor, shops, collections, pets |
| [Client interface](#client-interface-and-customization) | Character select, Glue, inventory, satchel |
| [Gameplay modules](#content-and-gameplay-modules) | Battlemon, Dream Path, Mythic+, Nemesis and more |
| [Admin and tooling](#admin-and-tooling) | GM Tool Chest, launcher API, chat bridge |
| [Core changes](#core-changes) | What needed the core instead of a module |
| [Planned work](#planned-and-design-stage-work) | Design documents, not shipped |
| [Requirements](#requirements) and [Running](#running) | Docker setup, commands, SQL rules |

---

## What Esteria adds

### Playable races

The server registry lists **61 playable entries** with IDs through **78**. Some species have separate
entries per faction. Creator visibility, race IDs and legacy eligibility masks are separate concerns.
The registry is
[`race_registry.json`](modules/mod-custom-server/data/races/race_registry.json). Each row
records faction, start zone, asset owner, and the stock race it borrows for legacy
eligibility masks (there are no free 32-bit mask bits left).

| Family | Race IDs | Notes |
| --- | --- | --- |
| Original ten | 1-8, 10, 11 | Plus 435 skin, 56 face and 220 hair-color additions from the Ascension customization pack |
| Worgoblin baseline | 9 Goblin, 12 Worgen, 13 High Elf | Worgen and Dracthyr use saved alternate forms |
| Custom races | 14/24/27 Broken, 15/62 Sethrak, 25 Forsaken | Broken has its own racial runtime effects |
| Imported player models | 16 Eredar, 17 Nightborne, 18/26 Pandaren, 19 Void Elf, 21 Lightforged, 22 Zandalari, 23 Dark Iron, 28 Dracthyr | |
| Darkfallen | 43 Alliance, 44 Horde | Own identity; shares the high mask bit |
| Retail ports | 20 Vulpera, 45 Mag'har, 46 Highmountain, 47 Mechagnome, 48/49 Earthen, 50/51 Haranir, 52/53 Skyborne | Expanded creator controls for six families |
| Creature and Wrath ports | 54 Naga, 55 Tuskarr, 56/57 Vrykul, 58/59 Forgotten, 60/61 Ogre | Female Vrykul and Alliance Ogre included |
| Newer additions | 63 Gnoll, 64 Saberon, 65 Jinyu, 66 Drakkin, 68 Arakkoa, 69/70 Drakonid, 72 Slime Giant, 73 Centaur, 75 Kyrian, 76 Venthyr, 77/78 Ethereal | Several are hidden in the creator |
| Registry reservations | 32–42, 67, 71, 74 | Listed under `npc_only` in the registry |

**Compatibility note.** [SharedDefines.h](src/server/shared/SharedDefines.h) also names faction variants
for Drakkin (67), Slime Giant (71) and Centaur (74). IDs 29–31 have client or core references but no
playable registry rows. Check the creator and the realm's actual data before enabling additional variants.

Server-side support for this lives in:

| Piece | What it does |
| --- | --- |
| `RaceMgr` and `SharedDefines.h` | Bounded race helpers; masks come from `GetRaceMaskForRace`, never an unchecked shift |
| Appearance codecs | `Highmountain`, `Earthen`, `Haranir`, `Vulpera` and `CreatureAppearance` headers validate and carry extra appearance bytes through create, save, enumerate and login |
| Character wire extensions | Extra appearance bytes ride in `HXE1` / `HXE2` roster trailers and `HRC1` create trailers that the client strips before stock parsing |
| `mod-custom-server` racials | Racial spells and cast visuals per race: `race_racials`, `drakkin`, `drakonid`, `darkfallen`, `slime_centaur` and `donor` racials, plus Centaur travel |
| Retail look save and broadcast | Body sliders and the full Retail look are stored per character and sent to nearby players |
| Playable-bot policy | PlayerBots follow the same race, visibility and appearance rules |

The developer handoff in [RaceGuide/](RaceGuide/) covers the pipeline, per-race recipes,
runtime DLLs, server changes and the validation checklist. Start at
[RaceGuide/README.md](RaceGuide/README.md). Race racial design is in
[RACIALS.md](docs/design/RACIALS.md).

### Freeborn: a third faction

`TEAM_FREEBORN` is a persistent third `TeamId`, not an alignment layer on top of
Alliance and Horde. It is specified in
[Freeborn_Third_TeamId_Implementation_Specification.md](docs/design/Freeborn_Third_TeamId_Implementation_Specification.md),
with core hooks, a classless wildcard path and unit tests in
`src/test/server/game/Combat/FreebornTeamTest.cpp`.

### The Great Sea and player ships

[mod-seamless-ocean](modules/mod-seamless-ocean/) joins Eastern Kingdoms, Kalimdor and Northrend to ten
sea maps (`1461–1468`, `1470`, `1471`). Tile rules determine when a player, ship and passengers cross into
another map. A matching client keeps the crossing in the world view and draws a continuous horizon.

| Region | Destinations in the map and asset pipeline |
|---|---|
| Main seas | Broken Isles, Kul Tiras, Zandalar, Pandaria, Dragon Isles, surface Khaz Algar including Dornogal and the Isle of Dorn, and Draenor |
| Smaller landmasses | Isle of Thunder, Siren Isle, Exile's Reach, Wandering Isle, Zephras Isle and expedition islands including Jorundall, Molten Cay and Rotting Mire |
| Underwater | Native Vashj'ir terrain, coastal reefs and quest locations, with a generated floor for empty ocean. The server checks the local submerged ground before applying void damage. |

The [places registry](modules/mod-seamless-ocean/tools/make_places.py) describes geography. A place can span
multiple sea maps, so original Retail map IDs and teleport coordinates do not transfer directly.
Population, quests and instances require separate content. The surface of Khaz Algar does not include
the Ringing Deeps, Hallowfall or Azj-Kahet.

#### Life aboard

- **Ports.** Find Shipwrights at Stormwind Harbor, Booty Bay, Ratchet, Valiance Keep and Vengeance Landing.
  For GM testing, the [teleport seeds](modules/mod-seamless-ocean/data/sql/db-world/seamless_shipwright_tele.sql)
  include `.tele Shipwright` for Stormwind.
- **Ownership.** A Shipwright sells individual hull appearances, repairs, Salvaged Timber and a Ship Hearth.
  Hulls have different level requirements, durability, capacities and weapon support. Plating, rigging,
  cargo, cannon and powder upgrades are shared within a tier. Use `/ship` to name a ship, inspect
  its hold and logbook, or check repairs and upgrades.
- **Deployment.** Use the Ship's Whistle in deep water to deploy or pack the vessel. A deployed ship
  persists while its owner is online and returns at its saved berth after login. The ten-second Ship Hearth
  returns its owner to the deployed deck. Captains can locate a distant ship on the map and minimap.
- **Crew.** Leave the helm to walk on deck, engage autopilot to keep the ship moving, or board your own
  or a party vessel from the water. Passenger positions move with the ship through map handoffs.
- **Shipyard.** `/shipyard` places persistent nautical furnishings and movable gun mounts on individual hulls.
  Other players see the same layout. Editing starts with sloops, plus the Vrykul Longboat, Longship and
  Ghostship. GM fitting tools set global helm, stance and dismount offsets by hull.
- **Combat.** The captain can fire aimed shots and broadsides using eligible built-in guns and free cannon
  mounts. Crew can operate placed cannons independently. Dotted paths preview projectile travel.
  Ship damage follows naval rules, with opt-in player combat, hull and shore collision, repairs and sinking.
- **Exploration.** Eight pirate variants, pirate attacks and roaming pirate, Alliance and Horde fleets share
  the seas with three kinds of salvage nodes. Defeated ships leave temporary wrecks. Salvage opens a
  loot choice and unclaimed cargo sinks. Fishing uses local catches where available and Great Sea loot
  and skill rules elsewhere on the new seas.

#### What a realm needs for sailing

| Component | Source and deployment notes |
|---|---|
| Maps and handoffs | [Map generator](modules/mod-seamless-ocean/tools/make_ocean_maps.py), [server terrain for places](modules/mod-seamless-ocean/tools/place_server.py) and [island notes](modules/mod-seamless-ocean/ISLANDS_HANDOFF.md). Pair the server grids and boundary SQL with the same client registries, terrain and world map art. To build the server terrain from your own client, follow [Great Sea terrain](docs/server-install.md#great-sea-terrain). |
| Ships and encounters | [Ship rules](modules/mod-seamless-ocean/src/SeamlessShips.cpp), [Shipyard](modules/mod-seamless-ocean/src/Shipyard.inc), [fleet generation](modules/mod-seamless-ocean/tools/make_ocean_fleets.py), [ship assets](modules/mod-seamless-ocean/tools/stage_ships.py) and [ship addon](https://github.com/STRHercules/wowdecomp/tree/Esteria/Addons/EsteriaShips). The character database holds ownership and layouts. The world database supplies templates, encounters and spells. |
| Seabed regeneration | [make_seabed.py](modules/mod-seamless-ocean/tools/make_seabed.py) reads the original map archive and configured world database. It reserves named regions and checks creature, object and teleport positions before emitting matching client and server shelf masks. After extraction, [restore_deep_water.py](modules/mod-seamless-ocean/tools/restore_deep_water.py) rebuilds clipped server heights from matching client terrain. Back up the affected grids and deploy the staged files with both builds. |

### Account progression and world PvP

| System | Rules and configuration |
|---|---|
| [Legacy](modules/mod-esteria-legacy/) | Account-wide XP, ranks, milestones, branch activity and shared talent points. The default XP share is 10% with a daily soft cap. Branch affinity rewards themed activity and repeat respec costs decay over time. Max-level characters can contribute. The main and PvP trees have separate activation rules. Convenience perks stay active. PvE combat bonuses switch off in PvP. The PvP tree applies when flagged, in free-for-all areas or in the Wilderness, and switches off in battlegrounds, arenas and duels. See the [talent catalog](https://github.com/STRHercules/wowdecomp/blob/Esteria/docs/legacy-talents.md). |
| Paths of Fate | `Esteria.Perks.Enable` enables the Perk Codex (`/fate`). Combat, Survival, Exploration, Industry, Influence and Companions have purchasable perks, server effects and respecs. |
| Character swap | `Esteria.Swap.Enable` enables the client favorites wheel (`/swap`). The realm checks access and safe conditions and applies a configurable cooldown. |
| [World PvP and crime](modules/mod-esteria-world-pvp/) | `Esteria.WorldPvP.Enable` allows voluntary free-for-all combat with capital sanctuaries. Crime UI, notoriety, wanted sightings, bounty targets and escrow, pickpocket rules and optional ear trophies have implementations. [Crime & Justice](CRIME.md) also describes proposals for later work. |
| [Wilderness](src/server/game/Combat/WorldPvpWilderness.cpp) | `Esteria.Wilderness.ZoneCount` selects rotating zones from Zul'Drak, the Storm Peaks, Icecrown and Sholazar Basin. Gold, gear and inventory pouches, death XP loss and item pickpocketing have separate switches. |

The [Legacy configuration](modules/mod-esteria-legacy/conf/mod_esteria_legacy.conf.dist) enables Legacy by default.
The [worldserver defaults](src/server/apps/worldserver/worldserver.conf.dist) leave world PvP, Wilderness,
character swap and perks off. Check the deployment's configuration before advertising any of them.

### Housing

`mod-esteria-housing` adds player housing with a matching client addon
(`Addons/EsteriaHousing` in wowdecomp). Server rules, SQL order and known limits are in
[modules/mod-esteria-housing/README.md](modules/mod-esteria-housing/README.md). Set
`EsteriaHousing.Enable = 1` to enable the module. The client also needs the housing extension and catalog.

| Feature | What it does |
| --- | --- |
| Houses and plots | Claim a house from the Housing Steward. Each house is its own instance of map 35; group members can visit, only the owner edits. Restyle or move a house, including retail exteriors such as the Grimtide Manse |
| Neighborhoods | Account and guild neighborhoods in Founder's Point, multiple homes, and a first-time map choice per account. Founder's Point and the house interior have world map tiles, loading screens and zone names |
| Growth | Buy more floors, a larger decor budget and a higher room limit with gold. Decor can go outdoors on your plot, with wall and roof spots for towers, dormers and chimneys |
| Decor catalog | Thousands of retail decor pieces with retail names, thumbnails and WMO pieces, placed with scale, height and rotation. Edits are validated server-side and persisted in one transaction |
| Shops and commissions | Player shops with merchants that keep a customizable look, labelled cases, shelves, racks, counters and signs, and commissions. A shop with goods for sale cannot be removed |
| Adventure pieces | Training hall dummies (tank and boss), portals, meeting stones, and Teleport/Portal: Home spells. Decor can be bought outside the house too |
| Collections and display | 16 pieces in a Collections category: achievement and item trophies, mount stalls, paddocks and pedestals, mannequins with saved outfits, a four-tab library (books, exploration, achievements, storylines) and a pet sanctuary with beds, toys and feeding stations. Nothing on display is taken from your collection |
| World homes | An account can place a new home or mirror an existing house in the open world. Shared exteriors lead to instanced interiors. Style categories, optional foundations, floating houses, upkeep, map markers and GM apartment tools are in [HousingWorldHome.inc](modules/mod-esteria-housing/src/HousingWorldHome.inc) |
| Household services | Place storage chests, mailboxes, banks, crafting and repair stations, or customize service NPCs including trainers and auctioneers. See [HousingHousehold.inc](modules/mod-esteria-housing/src/HousingHousehold.inc) |

**[Draenor garrisons](modules/mod-esteria-garrison/README.md)** have their own maps, data and packet handlers.
Lunarfall and Frostwall each have three tiers. The housing window or `/garr` opens the landing page, architect
and missions. Enable `EsteriaGarrison.Enable` and supply the matching DB2 tables, client art and maps.

Mounts and pets that move are capped at 12 per house or neighborhood
(`EsteriaHousing.MaxAnimatedDisplays`). The collections checklist is
`docs/housing/collections-checklist.md` in the wowdecomp repository.

### Client interface and customization

| Feature | What it does |
| --- | --- |
| Esteria Character Select (ECS) | Virtualised roster with race portraits, search, drag reorder, notes and a detail tooltip. See [docs/CHARACTER_SELECT.md](docs/CHARACTER_SELECT.md) |
| Retail-style Glue | Login screen, race creator, expanded race buttons and portraits from [UI.md](docs/design/UI.md) and [tools/](tools/) |
| Digital inventory | Carried inventory window with server-side search and pagination, negotiated by an `ESTERIADI` handshake so older cores keep normal bags. See [client-customization/EsteriaInventory/](client-customization/EsteriaInventory/README.md) |
| Quest log | The [core](src/server/game/Quests/QuestDef.h) has 1,000 active slots. Match the client's extended quest descriptors and update masks. The replacement UI supports search and filters. |
| Interface shell | Character sheet, spellbook, achievements, professions, collections, micro menu, inventory and the combined finder are in the [client addons](https://github.com/STRHercules/wowdecomp/tree/Esteria/Addons). |
| Social | Character friends, ignores, Who and guild features work with the core. Account friends, private messages and community channels depend on linked accounts and the separate social service. |
| Grand Satchel | 237-slot bag support. See [client-customization/EsteriaSatchel/](client-customization/EsteriaSatchel/README.md) |
| Native appearance | Hair, skin, geoset, cosmetic wing and material handling in [client-customization/](client-customization/README.md) |
| Barber and creator limits | Race-capacity and archive-capacity patches, with tests under `client-customization/Test*.cpp` |

All barbers still use the legacy combined-value interface. Expanded creator controls do
not imply an expanded barber.

### Content and gameplay modules

| System | Status | Summary |
| --- | --- | --- |
| Battlemon (`mod-battlemon`) | Enabled | Pokemon-style collection, wild encounters, world pet battles, human and bot duels, breeding with a Day Care and eggs, Pokemon trading, held items, following Pokemon, mainline move learning, and zone-aware wild spawns with an admin panel. 980 converted 3D models. See [Battlemon.md](docs/status/Battlemon.md) and [modules/mod-battlemon/README.md](modules/mod-battlemon/README.md) |
| `mod-wxl-dbc` | Enabled | Server DBC continuation files, so large custom tables (Battlemon, Freeborn) load without replacing base DBCs |
| Echoes of the Worldsoul | Staged | Permanent attunement and stat bridge, in `mod-custom-server/src/mod_attunement_plus.cpp` |
| Prestige and Draft | Staged | Character replay, ranks and draft choices through Eluna |
| Dream Path (`mod-seasonpass`) | Staged | Seasonal tiers, weekly goals, chests, Dream Renown. Reward tables are in [Season.md](docs/status/Season.md) |
| Mythic+ (`mod-mythic-plus`) | Staged | Keystones, timers, affixes and rankings |
| Dungeon Master (`mod-dungeon-master`) | Staged | Procedural dungeons with six tiers, nine themes and Roguelike mode |
| Instance ownership | Enabled | `InstanceMode` keeps Mythic+, Dungeon Master and Roguelike scaling from stacking with AutoBalance |
| Nemesis (`mod-nemesis-system`) | Staged | Persistent revenge targets with ranks, affixes and the `NemesisTracker` addon |
| Loyal Steed (`mod-loyal-steed`) | Staged | Persistent companion with saddlebags and fast travel |
| Transmog (`mod-transmog`) | Enabled | Rewritten service, collection UI and protocol bridge |
| Mounts | Staged | About 111 novelty and car mounts, packed by `tools/cars_mount_pack.py` and `mount_pack_batch2.py` |
| Faction-Free (`mod-Faction-Free`) | Manual | Cross-faction player-to-NPC behavior with replacement faction DBCs |
| Fly Anywhere (`mod-fly-anywhere`) | Enabled | Flying in Eastern Kingdoms and Kalimdor, with a matching `AreaTable.dbc` |
| Loot Beam (`mod-loot-beam`) | Installed | Server half of the `wxl-loot-beam` client extension. Writes the best item quality in a corpse's loot into an update field, so the loot beacon is the right colour before the loot window opens |
| Mana Speedflying (`mod-mana-speedflying`) | Installed | Flying mount speed follows how it flies: 220% climbing, 320% level, 600% diving, blended smoothly. Companion to the client's `wxl-mana-speedflying` |
| Mana Loot Pet (`mod-mana-loot-pet`) | Installed | Your vanity companion walks to a fresh solo kill and loots it. Group loot rules and rolls are never bypassed; overflow is mailed |
| Adaptive Auto-Attack (`mod-adaptive-autoattack`) | Installed | Automatically switches between melee and ranged basic attacks, so Auto Shot need not cost an ability pick in Free Pick or Wildcard systems |
| Classless Wildcard (`mod-classless-wildcard`) | Installed | **Esteria is classless.** Character creation offers races only, and every character is a Hero whose abilities and talents come from the whole game, including all of the Conquest of Azeroth abilities and talents. A Hero spends essence currencies on chosen abilities or lets the dice decide. Has a client addon |
| AzerothPlex (`mod-azeroth-plex`) | Installed | Server half of a client extension that plays a Plex stream in a world-space screen and broadcasts it to nearby players over its own TCP port |

For earlier installation and configuration records, see [Modules.md](docs/status/Modules.md) and [ModuleStatus.md](docs/status/ModuleStatus.md).

### Collections, activities and alternate progression

These systems have source in this checkout. Each needs its own configuration, data and matching client features.
The links point to the module or implementation that owns the rules.

| System | Player features and dependencies |
|---|---|
| [Battlemon](modules/mod-battlemon/POKEMON_PARITY.md) | DexNav, trainers, gyms, League, Battle Tower, ranked play, challenge rules, doubles, field effects, evolution and Mega Evolution. Collection activities include riding, eggs, Wonder Trade, auctions and housing features such as pens, berries, ponds and healing. |
| [Legendary raids](modules/mod-battlemon/src/BattlemonRaid.cpp) | Scheduled Battlemon bosses, group lobby, partner choices, timed shield phases, faint limits and a capture chance. Tune `Battlemon.Raid.*` in the module configuration. |
| [Manastorm](modules/mod-manastorm-endless/README.md) | Scalable runs with normal and endgame depths, four gadget slots, affixes, objectives, heart drops, shared party progression and cache rewards. Weekly cache limits and release stages are configurable. Client mode 2 uses the integrated finder. |
| [Challenge modes](modules/mod-challenge-modes/) | Hardcore, semi-hardcore, self-crafted equipment, item quality and slower XP rules, with individual switches. |
| [Skate](modules/mod-esteria-skate/README.md) | The Skateboard item starts a cancellable riding aura. Collections offers the board for gold. The server records riding activity and awards achievements. The client supplies physics, animations and helper assets. |
| [Arcade](modules/mod-esteria-arcade/README.md) | Cabinets offer free or paid sessions, with per-character save and resume data. Clients need the configured core and game files. |
| [Casino](modules/mod-esteria-casino/README.md) | Gold wagers on blackjack, slots, Goblin Dice, chess, checkers, Texas Hold'em and the lottery. The distributed config leaves `EsteriaCasino.Enable` off. |
| [Duels](modules/mod-esteria-duels/README.md) | Friendly, Gold and Blood Duels with rules, statistics and a rematch. Gold Duels hold both stakes on the server. Blood Duels are to the death and rank for the seasonal title the Bloody. |
| [Crates](modules/mod-esteria-crates/) | Purchasable crates and keys, displayed odds and a server-controlled roll. Repeated requests replay the saved result. Rewards can go to bags, digital storage or mail. |
| [Emotes](modules/mod-esteria-emotes/) and [Incarnations](src/server/game/Entities/Player/Incarnations.cpp) | Collect dances and emote spells for the client wheels. Save appearances for shapeshift forms and summoned demons. |
| [Mounts](modules/mod-account-mounts/) | Account mount access and the Lionheart Limousine's day and night lantern displays. The matching client adds customization for supported drakes and vehicles. |

### Other optional modules

| Area | Included options |
|---|---|
| Group and solo play | PlayerBots, AutoBalance, solo LFG, dungeon clearing, instance reset and custom XP rates |
| Economy and loot | Auction house bot, area loot, improved bank, item upgrades, random enchants, played-time rewards, premium and reward shop modules |
| Character services | Account achievements, profession XP, profession limit removal, starter guild and pet, Beastmaster, NPC services, guild houses and optional Hearthstone cooldown removal |
| Community and operations | World chat, chat transmitter, level congratulations, two-part names, development menu, template reloading and corpse respawn settings |

### Admin and tooling

| Module | What it does |
| --- | --- |
| GM Tool Chest (`mod-esteria-toolchest`) | Addon interface for searching and editing creature and game object templates, spawn data and related rows, with cloning, lookups and applying changes to the running server. `EsteriaToolChest.MinSecurity` sets the lowest account level allowed (default 2) |
| Launcher API (`mod-launcher-api`) | HTTP API for a game launcher: account creation and management, character list and services, a read-only armory and world database, and presence. See [its README](modules/mod-launcher-api/README.md) |
| Chat bridge (`mod-esteria-chat`) | Bridges in-game chat to an external API. Disabled until linked accounts and a private API are configured |

### Core changes

Esteria prefers module hooks. Some things need the core:

| Area | Change |
| --- | --- |
| Eluna | Standard Eluna integrated as core callbacks, with spell and aura hooks and quest-reward prevention |
| Races | Extended race handling, legacy-mask aliasing and race/faction compatibility in `Player` and `Unit` |
| Persistence | `extraAppearance BIGINT UNSIGNED` on characters, plus per-character Retail look and slider storage |
| Handlers | `CharacterHandler` create and enumerate extensions, digital inventory packets |
| DBC | `DBCStore` continuation support used by `mod-wxl-dbc` |
| Teams | Third `TeamId` and the code paths that read it |
| Housing | Opcodes `0x537`-`0x53E`, a packet handler and instance picker hook, and `MapInstanced::CreateInstanceForPlayer` asking the picker first. No-ops unless the module sets its hooks |
| Ships and terrain | Vehicle deck passengers, transport movement, naval damage checks, map handoffs, deep-water collision and fishing |
| Character systems | Perk effects, character swap, incarnations, garrison packets, Wilderness pouches and bounty rules |

The earlier race-related core changes are documented in
[RaceGuide/05-SERVER.md](RaceGuide/05-SERVER.md).

### Planned and design-stage work

These documents include proposals and unfinished work. Check the implementations above for features that have since landed.

| Document | Scope |
| --- | --- |
| [ConquestOfEsteria.md](docs/design/ConquestOfEsteria.md) | Separate class IDs for the Ascension classes remain a proposal. The Hero system already exposes abilities and talents through classless advancement |
| [ESTERIA_LIVING_WORLD_IMPLEMENTATION.md](docs/design/ESTERIA_LIVING_WORLD_IMPLEMENTATION.md) | Broader simulation of towns, businesses, trade and government. Current crime mechanics are covered under [world PvP](#account-progression-and-world-pvp) |
| [EsteriaGameplayExpansion.md](docs/design/EsteriaGameplayExpansion.md) | Expanded hunter taming (drake, dragonkin, elemental, undead, mechanical), animal companion, custom Hearthstone |
| [FORSAKEN_TAUNKA.md](docs/design/FORSAKEN_TAUNKA.md), [HALFELVES.md](docs/design/HALFELVES.md) | Race implementation plans |
| [WODMODELS.md](docs/design/WODMODELS.md) | Analysis of Warlords of Draenor character models |
| [IDEAS.md](docs/design/IDEAS.md) | Backlog |

---

## Requirements

- Docker Desktop with Compose.
- A separately obtained 3.3.5a build `12340` client. The repository does not ship or
  redistribute it.
- The matching wowdecomp Esteria client build, for the native race, appearance and
  inventory extensions.
- Blizzard-derived converted assets (MPQs, DBCs, textures) are not in Git. The
  repository stores manifests, generators, tests, SQL and docs.

## Running

For a fresh server installation, follow [the server installation guide](docs/server-install.md).
It uses an isolated Compose project, builds every application from this checkout,
installs custom schemas/catalogues and supplies matching server DBCs. The client is
distributed separately.

Docker Desktop must be running. On a fresh checkout, initialize submodules and check the
[extended quest log patch](#extended-quest-logs-and-eluna) before building.

```powershell
git submodule update --init --recursive
```

For a new database, run the following once from the repository root in PowerShell.

```powershell
Set-Content -Encoding ascii .env.server ('ESTERIA_DB_PASSWORD=' + [guid]::NewGuid().ToString('N'))
docker compose --env-file .env.server -f compose.server.yml build db-import data-init
docker compose --env-file .env.server -f compose.server.yml up -d --no-build
docker compose --env-file .env.server -f compose.server.yml ps -a
```

Keep `.env.server`; do not regenerate its password for an existing database.
The upstream `docker-compose.yml` and machine-local overrides are intended for
existing development installations. See the guide for updates, logs, realm
configuration and module/data limitations.

### Extended quest logs and Eluna

The pinned Eluna submodule has a separate [quest slot width patch](patches/eluna-quest-log-slot-width.patch).
For extended quest logs, check the submodule for the wider loop counter before building. A fresh checkout
can check and apply the patch from the repository root.

```powershell
git -C src/server/game/LuaEngine apply --check ../../../../patches/eluna-quest-log-slot-width.patch
if ($LASTEXITCODE -eq 0) { git -C src/server/game/LuaEngine apply ../../../../patches/eluna-quest-log-slot-width.patch }
```

### Existing development stack

For the persistent incremental builder, first sync the changed sources into the configured builder.
The [build helper](apps/docker/build-server.ps1) targets `worldserver` in `housing-build` by default.

```powershell
powershell -NoProfile -File apps/docker/build-server.ps1 -DryRun
powershell -NoProfile -File apps/docker/build-server.ps1
```

This compiles the target only. Deploying binaries, applying SQL, installing terrain and restarting the
realm are separate steps. The development Compose stack also supports a full rebuild.

```powershell
docker compose up -d --build
```

| Service | Purpose |
| --- | --- |
| `ac-database` | MySQL 8.4 and persistent database volume |
| `ac-db-import` | Applies AzerothCore and module database updates |
| `ac-client-data-init` | Initializes the persistent extracted client-data volume |
| `ac-authserver` | Login service |
| `ac-worldserver` | Worldserver, Eluna, PlayerBots and gameplay modules |
| `ac-tools` | Optional client-data extraction profile |

`docker-compose.override.yml` publishes auth (`3724`) and world (`8085`) and keeps
MySQL on loopback (`127.0.0.1:3306`). For remote players, the realm address, firewall
and client `realmlist.wtf` must all use the same reachable host. Do not expose MySQL.

```powershell
docker compose logs --tail 100 ac-worldserver
docker compose restart ac-worldserver ac-authserver
docker compose down
```

`docker compose down` keeps the database volume; `down -v` discards it. Attach to the
worldserver console with `docker attach ac-worldserver` and detach with `Ctrl+P`,
`Ctrl+Q`. Create an administrator interactively:

```text
account create <username> <password>
account set gmlevel <username> 3 -1
```

Never commit or print database or account passwords. More commands are in
`COMMANDS.md` (not yet written).

### SQL rules

Put new local SQL in `data/sql/updates/pending_db_*` or the owning module's database
directory. Do not edit `data/sql/base/`, `data/sql/archive/` or merged
`data/sql/updates/db_*/`. Back up the database before changing live data.

## Repository map

```text
EsteriaWoW/
|-- src/                     AzerothCore core, with Esteria changes
|-- modules/                 55 modules; mod-custom-server holds Esteria's own C++, SQL, race registry
|                            (Eluna scripts are mounted from mod-worgoblin-high-elf/lua_scripts)
|-- data/
|   |-- sql/                 base, merged and pending database updates
|   `-- retroported-races/   per-race manifests used by the packers
|-- conf/                    configuration templates (dist)
|-- env/                     generated runtime config and logs (mostly ignored)
|-- apps/  bin/  deps/       upstream build helpers, scripts and vendored dependencies
|-- docker-compose*.yml      stack definition, local override, Two Forms image pin
|
|-- tools/                   race packers, deploy scripts, UI patchers, tests, loose SQL (tools/sql/)
|-- client-customization/    native client appearance, digital inventory, satchel (sources and tests)
|-- wxl-races-patcher/       character-select DLL source; build-artifacts/ holds stray .obj/.lib
|-- e2e/                     protocol-level live-stack tests
|
|-- RaceGuide/               race and custom-content developer handoff, with evidence and indexes
|-- Harvested/               extracted donor models and race material
|-- exports/                 generated deliverables and packaged race exports
|
|-- docs/
|   |-- design/              specs and plans: races, Freeborn, Living World, classes, taming, UI
|   |-- status/              module inventory, progression, Dream Path, Battlemon status
|   |-- images/              reference screenshots used by the design docs
|   `-- (guides)             character select, retroported races, 100-character support
|-- assets/
|   |-- Arakkoa-race/  SlimeSkeleton/  Vehicles/  CustomModules/
|   |-- archives/            race zips and the patch-Z MPQ copies
|   `-- dbc/                 reference Spell, ItemSet and SpellItemEnchantment DBCs
`-- reference/
    `-- azerothcore-wotlk-coa/   donor class tree used by the Conquest audit
```

### Where to look

| Looking for | Go to |
| --- | --- |
| Ocean setup and map tools | [Great Sea sources](modules/mod-seamless-ocean/) and [terrain deployment](#what-a-realm-needs-for-sailing) |
| Client build and feature dependencies | [Esteria client guide](https://github.com/STRHercules/wowdecomp/tree/Esteria#matching-the-esteria-realm) |
| Which races exist and their IDs | `modules/mod-custom-server/data/races/race_registry.json` |
| How a race is built | [RaceGuide/](RaceGuide/README.md) and `tools/*_race_pack.py` |
| What a module does and whether it is on | [docs/status/Modules.md](docs/status/Modules.md) |
| Progression ownership and acceptance | [docs/status/PROGRESSION.md](docs/status/PROGRESSION.md) |
| A planned feature | [docs/design/](docs/design/) |
| Server SQL to apply | `data/sql/updates/pending_db_*` or a module's `data/sql/` |
| Housing rules, SQL order, tools | [modules/mod-esteria-housing/README.md](modules/mod-esteria-housing/README.md) |
| Client-side addon or native code | `client-customization/`, `modules/*/addon/` |

Local-only folders such as `BinaryWork/`, `DBCs/`, `NewModels/`, `VulperaDBC/` and `var/`
are git-ignored working directories, not part of the repository.

## Status

Server build, database import and worldserver readiness are recorded. Great Sea checks include
matching client and server shelf data, a terrain audit against underwater spawns and teleports,
and startup with restored deep-water grids. Swimming through the deepest areas, underwater quest access
and multiplayer ship transfers still need in-game checks. Several races,
the creator, the digital inventory and the Vrykul and Ogre ports have been checked in
game by the developer. Live validation of the progression modules, PlayerBots with
every race, restart recovery and multiplayer is not complete. See
[PROGRESSION.md](docs/status/PROGRESSION.md) and [RaceGuide/10-VALIDATION.md](RaceGuide/10-VALIDATION.md).

## License

Server and module licensing follows the repository and each upstream module's license.
AzerothCore is AGPL-licensed; see [LICENSE](LICENSE). World of Warcraft client files,
MPQs, DBCs and extracted data are not distributed here.
