# Esteria — Crime & Justice

The single home for Esteria's crime design: wanted levels, theft, shoplifting, burglary, guards, bounties, prison and the criminal career.

- **Part 1** is the working direction agreed in design discussion on 2026-12-11. Start here.
- **Part 2** carries over the existing crime sections of `# Decomped 64 Bit Ideas.md` verbatim, so the full original design stays in one place. Where Part 1 and Part 2 differ, Part 1 is the current direction.
- **Part 3** lists open questions.

Nothing here is implemented unless it says so. File paths in Part 1 marked *proposed* do not exist yet.

## Contents

1. [Part 1 — Working Direction](#part-1--working-direction)
   1. [What exists today](#what-exists-today)
   2. [Approach: one complete loop first](#approach-one-complete-loop-first)
   3. [What can actually be stolen in WoW](#what-can-actually-be-stolen-in-wow)
   4. [Shoplifting](#shoplifting)
   5. [The Lift minigame](#the-lift-minigame)
   6. [Heat, warrants and hot goods](#heat-warrants-and-hot-goods)
   7. [Other ideas](#other-ideas)
   8. [World Home burglary](#world-home-burglary)
   9. [Revised build order](#revised-build-order)
2. [Part 2 — Existing Design (from the ideas backlog)](#part-2--existing-design-from-the-ideas-backlog)
3. [Part 3 — Open Questions](#part-3--open-questions)

---

## Part 1 — Working Direction

### What exists today

Checked in EsteriaWoW source on 2026-12-11 (source only, not runtime):

| Area | State |
| --- | --- |
| World-PvP crime core | `src/server/game/Combat/WorldPvp*`: `WorldPvpRules.h` (hostility, murder, minimum bounty, pickpocket gold), `WorldPvpPickpocket.cpp`, `WorldPvpEar.cpp`, `WorldPvpBountyTargets.cpp`, `WorldPvpWilderness.cpp` |
| Wanted state | Player settings `Notoriety` and `WantedUntil` (`WorldPvpRules.h`), wanted/thief auras 955080/955083 |
| Module | `modules/mod-esteria-world-pvp` (crime UI messages, bounty escrow, pickpocket dev command) |
| Client | `Addons/EsteriaWanted/CrimeWindow.lua`, `/crime`, `/notoriety`, `EsteriaCrime` addon-message protocol |
| Not present | `src/server/game/Crime/`, `CrimeMgr`, jurisdictions, witnesses, guards, prison, shoplifting, owned-object theft |

World homes (`modules/mod-esteria-housing/src/HousingWorldHome.inc`) already have an access check (`MayEnter`), a gold coffer that pays weekly upkeep, and a `WhLocked` state meaning *upkeep unpaid*.

### Approach: one complete loop first

Do not build down the eight-phase list in Part 2. Build one complete crime loop in one city, play it, then widen it.

**The first loop (Stormwind):** a player shoplifts from a Trade District vendor → a nearby NPC witnesses it → a guard confronts the thief → the thief pays a fine, surrenders, or runs → stolen goods are sold to a fence in Cutthroat Alley.

That single loop exercises every hard part: jurisdiction, witnesses, guard behaviour, wanted points, settlement and the client UI.

- **Wanted points, not one Notoriety number.** Points per character per jurisdiction derive levels 0–6 (thresholds in Part 2). The existing auras become a display of the level.
- **Jurisdictions are data.** `crime_jurisdiction_area` maps area ID → jurisdiction. Start with Stormwind and one lawless area.
- **Witnesses are checked when a crime happens.** At the offense, search a bounded radius for eligible NPCs with line of sight. Nothing polls every tick.
- **Guards keep their stock AI.** Add one confrontation gossip (Pay Fine / Surrender / Resist), and attack-on-sight only for the local warrant level. Never change the criminal's faction.
- **Server code** goes in a new `mod-esteria-crime` module (*proposed*). Start on the existing `EsteriaCrime` addon-message channel, following the existing pickpocket opcode where a custom opcode is needed.

### What can actually be stolen in WoW

WoW has almost no stealable "displayed items". Shelves, weapon racks and bottles are baked into the building model (WMO) or are decorative doodads that cannot be clicked. Ranked by how naturally they fit:

1. **Shoplifting from vendors** — every vendor is already a shop; nothing new to place in the world. **Chosen as the primary theft mechanic.**
2. **Pickpocketing NPCs** — rogue pickpocketing already uses loot tables. Open it to everyone at lower odds; give city NPCs real pockets (nobles: jewelry, merchants: coin purses, guards: keys that open #3).
3. **Lockboxes and strongboxes** — clickable chests and crates are normal WoW objects, so a strongbox under a shop counter or a cashbox in the bank looks right. Owned, locked GameObjects with a loot table and respawn, placed by hand in a few dozen shops.
4. **Player homes** — housing decor is made of real objects, so homes are the one place where clickable displayed items already exist. See [World Home burglary](#world-home-burglary).

**Stretch (needs the source-built client):** place a clickable GameObject exactly over a baked doodad; when it is stolen, the server tells the client to hide that one doodad until it respawns. Every spot is hand-placed, so this is polish for later. Unverified: whether the client can hide a single doodad inside a WMO without rebuilding it.

### Shoplifting

**What can be stolen is its own table, never the vendor's trade stock.** Mounts, quartermaster rewards and other sale items can never be shoplifted.

- **Only vendors with a shoplift entry can be robbed.** No fallback to the sale list. Mount, reputation quartermaster, emblem/heirloom and tabard vendors simply have no entry.
- **Loot uses AC's existing `reference_loot_template`**, not a new loot store. A small table points vendors at a shared loot group:

  ```text
  crime_shoplift (proposed, world DB)
      creature_entry   vendor that can be robbed
      reference_loot   reference_loot_template group
      restock_secs     shared shelf restock time
      difficulty       sweet-spot width / item tier
  ```

  Write a handful of groups once (blacksmith, weapons, trade goods, innkeeper, jeweler, alchemist, general goods) and point many vendors at each.
- **Loot is themed junk with fence value, plus rare hooks.** A blacksmith yields whetstones, ingots, a "Smith's Signet"; an innkeeper yields bottles, cheese, a coin purse. Mostly fence fodder, with a small chance of shoplift-only collectibles (toy, pet, cosmetic) to give a reason to keep doing it.
- **Everything taken is hot** (see below): only a fence buys it while hot.
- **Start:** pick "Steal" in the vendor's gossip menu (or a Steal button on the merchant window). The server rolls 3–6 items from the vendor's group and opens the minigame.

**Consequences and limits:**

- **Caught:** the vendor shouts (feeds the witness → guard loop), +15 wanted points in that jurisdiction, banned from that shop for a few hours.
- **Shared shelf:** stock depletes across all players and restocks on `restock_secs`. A hit-too-often shop says it "has been cleaned out". This also caps farming.
- **Caps:** cooldown per vendor per player; daily cap on shoplifting income.

### The Lift minigame

A finesse minigame in the style of Skyrim lockpicking.

**Screen:** a close-up of the counter with one item and your hand beside it. The vendor's attention is a meter (or their portrait turning toward/away from you). The item is shown with a 3D model frame so it visibly wobbles and lifts.

**Controls:**

- **Mouse** moves your hand around the item to choose the grip angle (Skyrim's pick angle).
- **Hold a key** to lift (Skyrim's turning the lock).

**Feedback:**

- At the right angle the item slides cleanly into your sleeve.
- The further off the angle, the less it lifts before it wobbles — "close but not there", like a lock that turns partway.
- Forcing a wobbling item makes it clatter. Each clatter fills a **noise meter** (replacing breaking lockpicks). Full noise = caught.

**Pressure:** you may only lift while the vendor is looking away. If their gaze returns mid-lift, let go and freeze; still holding = caught. Steady hand plus timing.

**Difficulty:**

- Cheap goods have a wide sweet spot; rare collectibles a narrow one.
- Stealth/agility, a future Thievery skill, and **Sticky Gloves** (fence item, less noise per clatter) widen the margin. Gloves are the "more lockpicks" equivalent and a gold sink.
- **Co-op distraction:** a party member talking to the vendor at the same time stretches the look-away windows. Two-player heist play with no new content.

**Flow:** 3–6 items on the counter, worked one at a time. Noise carries between items, so greed is the risk. Walk away any time and keep what you got.

**Server authority:**

- The server picks each sweet spot and never sends it, and owns the gaze schedule.
- Each lift is a request ("lift at angle A"); the server answers how far it lifts from the distance to the sweet spot. 100% = pocketed, decided by the server.
- Forcing a wobble is a separate request; the server rolls the clatter.
- Attempts are rate-limited (about 4/s) and each costs a little noise, so a bot cannot sweep every angle for free — the same trade as Skyrim.
- One round trip per discrete press is fine at normal ping; there is no continuous input to sync.

**Client:** an addon frame in `EsteriaWanted` first (mouse angle from `GetCursorPosition` around the frame centre — untested on 3.3.5), native extension later only if the feel needs it.

### Heat, warrants and hot goods

Simpler versions of the Part 2 suspicion/heat/provenance model:

- **Heat cools, warrants do not.** Heat is the immediate pursuit and fades once you break line of sight. The warrant stays until it is paid, served or cleared. Covers most of what the suspicion/heat split in Part 2 is for.
- **Hot goods instead of full provenance tracking.** Stolen item instances carry a hot timer (e.g. 24h). Only fences take hot goods; once it cools the item is clean. Far less work than tracking stolen status through trade, mail and the Auction House — laundering is just waiting.

### Other ideas

- **Lay low at a hideout.** Logging out inside your world home, or a rented underworld room, decays heat faster. Ties housing to crime for free.
- **Masks and disguises** lower the witness recognition roll. Sold by fences.
- **Bribe or silence the witness.** A witness NPC runs toward the nearest guard. Catch them first and pay them off, or the report lands.
- **Wanted posters** on city boards: name, model portrait, bounty. Cheap, and makes crime visible.
- **Scripted heists** — e.g. the Stormwind Bank vault as a 3–5 player instanced event with authored loot. PvE content so the criminal career does not depend on hurting other players.
- **Ears as fence currency** — the existing ear trophies become part of fence prices.

### World Home burglary

**Yes, with one firm rule: a burglary never takes what the owner built or bought.** Decor, storage, the coffer and cosmetics are protected. Taking the coffer could make the home lock for unpaid upkeep, which is griefing.

1. **Something to steal.** A home slowly accrues system-generated *valuables* in a strongbox, capped at a small amount. The burglar takes the strongbox contents plus a **trophy copy** of a decor piece ("Stolen Painting from \<owner\>'s Home") that a fence buys. The owner loses only the accrued strongbox; owners with good security get part of it back through insurance.
2. **Getting in.** Pick the front door lock (the Lift minigame or a lock variant of it). That opens the normal instanced interior through a burglary path beside the existing `MayEnter` check.
3. **Defence is owner progression.** Upgradeable locks, guard dogs, traps, alarm runes, hired guard NPCs that count as witnesses. An alarm alerts the owner and friends with access and gives a one-time "rush home" teleport.
4. **Location sets the risk.** Consistent with the existing "PvP outside is fine" world-home rule: homes in Wilderness or lawless areas can always be burgled and get cheaper upkeep; homes in guarded areas have a much lower burglary chance and a heavy crime penalty. Apartments have a doorman witness.
5. **Crime hooks.** Burglary is 30 points in the jurisdiction where the home stands. The owner gets evidence (the burglar's name if an alarm or guard saw them) and can put a bounty on that warrant.
6. **Abuse limits.** Per-home lockout after a burglary (e.g. 24h); per burglar→home cooldown; no burglary within the same account, guild, or friends with access; diminishing returns for repeated pairs so alts cannot farm the strongbox.

**Naming:** `WhLocked` already means *upkeep unpaid*. The burglary lock tier needs a different name in code and UI.

### Revised build order

Replaces the start of the Part 2 sequence; later phases stand.

| Step | Scope |
| --- | --- |
| 1 | Wanted points per jurisdiction replace `Notoriety`/`WantedUntil` as the authority; auras become a view; migrate existing ledgers |
| 2 | `mod-esteria-crime`: `crime_shoplift`, two reference loot groups, Steal gossip, Lift minigame (addon), hot flag, one fence |
| 3 | Stormwind jurisdiction: witness check at the offense, guard confront gossip, fines, shop ban |
| 4 | Play it. Tune sweet spots, noise, caps, points |
| 5 | Widen: more vendor groups and cities, NPC pickpocketing, strongboxes, wanted posters, heat decay at hideouts |
| 6 | World Home burglary (needs step 1–3 plus housing strongbox/valuables) |
| 7 | Part 2 phases 5+ (prison, bounty hunting profession, careers, maritime) |

---

## Part 2 — Existing Design (from the ideas backlog)

Copied verbatim from `# Decomped 64 Bit Ideas.md` on 2026-12-11. Section numbers in the text ("Section 3", "Section 5") refer to that document.

### Crime, Notoriety & Player Bounties

Introduce an **outlaw/criminal system** layered over open-world PvP, with escalating notoriety, public manhunts, criminal-only vendors, and player-funded bounties.

#### Crime & Justice Source Baseline

> **Source assessment — November 24, 2026:** Inspection of the EsteriaWoW `main` and wowdecomp `Esteria` repositories found substantial existing world-PvP crime infrastructure. This is source-level evidence, not confirmation of a build, deployment, live behavior or complete implementation. The following design extends those systems instead of replacing them. The originally linked Gist was not directly retrievable during the assessment; the expanded backlog and repository files were used instead.

| Feature | Existing source evidence / proposed work |
| --- | --- |
| Player pickpocketing and gold theft | Core implementation exists; extend player-facing interactions and balance |
| Wilderness item theft | Conditional implementation exists; verify protected items, settlement and ownership behavior |
| Murder classification | `WorldPvpRules.h` contains murder and hostility rules; extend to new offense types |
| Notoriety and wanted status | `core.world_pvp_crime` player settings (`Notoriety`, `WantedUntil`) and existing wanted/thief auras (955080/955083) |
| Player-funded bounty | Escrow, claims, refunds, wallet capacity and account checks exist; expand eligibility without breaking settlement |
| Automatic bounty | Existing bounty infrastructure distinguishes system and sponsored contributions in the board; verify generation and settlement behavior before extending |
| Crime records | Existing murder/pickpocket ledgers, lifetime statistics, wanted overview and leaderboard queries |
| Ear trophies, fences and Wilderness pouches | Existing core functionality and Bloody Auction House integration; expand criminal economy |
| Client crime window | Existing `EsteriaWanted/CrimeWindow.lua`, addon-message requests and UI tests; extend rather than duplicate |
| Witnesses, regional guards, arrest/prison, owned-property theft and maritime crime | New development proposed; no implementation claim |

**Relevant existing source:**

- [EsteriaWoW server](https://github.com/STRHercules/EsteriaWoW) and [wowdecomp Esteria branch](https://github.com/STRHercules/wowdecomp/tree/Esteria).
- [`src/server/game/Combat/WorldPvpRules.h`](https://github.com/STRHercules/EsteriaWoW/blob/main/src/server/game/Combat/WorldPvpRules.h): current capital classification, ordinary hostility, bounty attack overrides, murder exemptions, minimum bounty and pickpocket gold calculation.
- [`src/server/game/Combat/WorldPvpPickpocket.cpp`](https://github.com/STRHercules/EsteriaWoW/blob/main/src/server/game/Combat/WorldPvpPickpocket.cpp): authoritative theft eligibility, settlement, optional Wilderness items and custom opcode. Existing formula caps gold at the minimum of 5g, 1% of victim wallet and thief wallet room; source uses 60%/70% success rolls without/with eligible tool. These are existing source values, not new balance requirements.
- [`src/server/game/Combat/WorldPvpEar.cpp`](https://github.com/STRHercules/EsteriaWoW/blob/main/src/server/game/Combat/WorldPvpEar.cpp): ear trophies, spendable receipts, fence sales and rewards, including pickpocket tools and stun powder.
- `src/server/game/Combat/WorldPvpBountyTargets.cpp`, `WorldPvpWilderness.cpp`, `WildernessPouch.cpp`, player settings/storage/updates and related prepared statements: existing integration points for bounty authorization, rotating Wilderness, item settlement and persistence.
- [`modules/mod-esteria-world-pvp/src/WorldPvpCrimeUi.cpp`](https://github.com/STRHercules/EsteriaWoW/blob/main/modules/mod-esteria-world-pvp/src/WorldPvpCrimeUi.cpp): `EsteriaCrime` status, board, log, leaderboard, claims, Wilderness and auction operations.
- [`modules/mod-esteria-world-pvp/src/WorldPvpEscrowCommands.cpp`](https://github.com/STRHercules/EsteriaWoW/blob/main/modules/mod-esteria-world-pvp/src/WorldPvpEscrowCommands.cpp): shared bounty escrow posting/collecting and related commands. The existing preview requires one character DB worker and a non-clustered realm; current minimum player contribution is 100g and posting describes up to seven days. Treat these as existing implementation constraints, not permanent design commitments.
- `modules/mod-esteria-world-pvp/src/WorldPvpPickpocket.cpp`: developer command wrapper (distinct from the core implementation).
- [`Addons/EsteriaWanted/CrimeWindow.lua`](https://github.com/STRHercules/wowdecomp/blob/Esteria/Addons/EsteriaWanted/CrimeWindow.lua) and `Tools/EsteriaShell/test_crime_ui.py`: existing crime window and UI test precedent.

#### Unified Crime Manager & Server Architecture

> **Core concept:** Combine Skyrim/ESO-style regional justice and witnesses, ArcheAge-style criminal progression and GTA-style escalating wanted levels into a Warcraft-native alternative career. Make law-abiding adventuring, law enforcement and criminal play equally legitimate progression paths.

Use a server-authoritative `CrimeMgr` rather than separate wanted systems for PvP, housing, the economy and ships. Combat, inventory, property, NPC interactions, commerce and sailing report validated events to one policy owner. Its services resolve jurisdiction, offense classification, witnesses, notoriety, warrants, enforcement and sentence status. Persist results and distribute permitted presentation data to the client.

```text
src/server/game/Crime/
    CrimeMgr.h / CrimeMgr.cpp
    CrimeDefines.h
    CrimeWitness.cpp
    CrimeJurisdiction.cpp
    CrimeNotoriety.cpp
    CrimeEnforcement.cpp
    CrimeProperty.cpp
    CrimeArrest.cpp
    CrimePrison.cpp
    CrimePersistence.cpp
modules/mod-esteria-world-pvp/
    Existing PvP integrations
modules/mod-esteria-crime/
    Guard and NPC scripts, criminal vendors, prison quests
    Bounty contracts, criminal world events, configuration and SQL
```

- Proposed files, not existing paths. Keep authoritative rules and persistence in the core where required; keep NPC scripts and content in configurable modules. Gradually adapt `Acore::WorldPvp` to call `CrimeMgr`; retain existing transaction and anti-exploit guarantees.
- A server-generated offense event should contain stable event ID, actor/controlling player, victim/owner, offense type, map/area, jurisdiction, time, combat/consent context, property/cargo references and authoritative evidence. Classify first; only confirmed offenses affect legal state. Prevent duplicate processing for damage, kill, spell, loot or map callbacks.
- Maintain one canonical active legal state per character/jurisdiction; adapt legacy player settings and aura indicators as compatibility views rather than parallel authorities. Migrate existing murder/theft/bounty histories without double counting or erasing lifetime records.
- Integrate housing, commerce, NPCs, combat, contracts and future ships via typed adapters. Modules should not independently mutate wanted scores, award bounties or move stolen assets.
- Enforce combat permission, zone rules, ownership, victim protections, arrest and service restrictions in authoritative handlers, not merely UI or chat commands. Preserve existing sanctuary/capital, Freeborn, Wilderness, self-defense and authorized bounty attack semantics until deliberately revised.
- Provide feature gates per offense and jurisdiction, default-safe migration, administrator audit/repair tools, telemetry, and testable pure classification rules.

#### Pickpocketing & Theft

- Let players attempt to **pickpocket gold from another player**, with a success calculation, restrictions, and a **per-target cooldown** to prevent repeat harassment of the same victim.
- **Original proposed penalty:** A pickpocket attempt forcibly enables the thief's PvP flag and **locks it on for 30 real-world days**. Keep this rule as an explicit design proposal; determine exceptions and whether such a long lock is workable before implementation.
- Notify the victim when theft succeeds or fails; place a visible marker over the thief to expose them to witnesses or pursuers.
- Inside active **Wilderness zones**, successful pickpockets also have a small chance to steal eligible **inventory items**, in addition to gold.
- Specify protected items, no-steal conditions, transfer caps, cooldowns, inventory constraints, failure behavior, and server-side ownership validation.

#### Crimes, Murder & Notoriety

- Raise a character's criminal notoriety as qualifying crimes accumulate; the first detected qualifying crime grants Wanted Level 1. Continued offenses stack until the criminal clears or reduces their active record, rather than refreshing a binary debuff.
- Count kills of other players in open-world PvP as murder by default; exclude Battlegrounds, Arenas and mutually sanctioned Blood Duels. Clarify self-defense, other consensual duels, faction wars, Wilderness rules, repeated kills and group participation before enforcing penalties.
- Track severity and optionally jurisdiction (e.g. Stormwind versus Booty Bay). Show wanted status on nameplates/inspection and qualifying criminals on world map/minimap under disclosure and refresh rules; prefer approximate recent sightings over unrestricted live tracking.

| Wanted level | Proposed designation | Effect |
| ---: | --- | --- |
| 0 | Law-Abiding | Normal access |
| 1 | Suspect | Minor bounty and scrutiny |
| 2 | Delinquent | Fences and black market access |
| 3 | Criminal | Criminal contracts and licensed bounty hunting |
| 4 | Outlaw | Restricted city services; advanced criminal vendors |
| 5 | Fugitive | Guard patrols actively pursue |
| 6 | Public Enemy | Maximum Wanted level; city guards attack on sight |

- Certain levels are deliberately beneficial to the criminal playstyle, others detrimental. Thresholds, guard behavior, regional scope, bounty growth and decay are configurable proposals.
- Possible offense severities: trespassing/pickpocketing (minor); theft (minor–moderate); smuggling/illegal trading (moderate); prison escape (moderate–high); civilian assault/murder (high); killing guards, repeated murder or attacking officials (severe); aiding criminals (variable).
- Optional witness system: NPCs can report eligible crimes, guards may recognize repeat offenders, disguises temporarily reduce recognition, remote areas have fewer witnesses, and investigations can uncover prior offenses. Player reports must have server-verified evidence; never allow arbitrary false reports to create penalties.
- Keep **Wanted level** (active legal threat), **criminal reputation** (long-term underworld standing), **bounty** (capture reward) and **criminal record** (lifetime history) separate. Criminal reputation may require an explicit exception to account-wide reputation or a separate character-level active record; decide scope deliberately.
- Add a Criminal Record panel: current level/bounty, lifetime bounty, crimes and recent offenses, murders, arrests, escapes, regional standing, criminal reputation, active eligible bounty hunters, highest level and fugitive time. Clearing active charges must not erase lifetime history.

#### Offense Catalog & Wanted Points

Use accumulating severity points to derive the seven wanted levels, not a binary debuff refreshed after every crime. Keep first detected qualifying crime at least Level 1. The following numbers are illustrative balancing proposals and are not current AC configuration.

| Wanted level | Example threshold | Name |
| ---: | ---: | --- |
| 0 | 0 | Law-Abiding |
| 1 | 10 | Suspect |
| 2 | 30 | Delinquent |
| 3 | 75 | Criminal |
| 4 | 150 | Outlaw |
| 5 | 300 | Fugitive |
| 6 | 500 | Public Enemy |

| Offense | Suggested points (examples) | AC integration / relative complexity |
| --- | ---: | --- |
| Trespassing | 10 | Area/property authorization and grace periods; medium |
| Player or NPC pickpocketing | 15 | Existing player pickpocket code or standard NPC spell/loot handling; low |
| Shoplifting / owned object theft | TBD | Owned GameObject and loot validation; medium |
| Burglary | 30 | Housing permission and protected loot containers; medium |
| Smuggling | 40 | Cargo/item classification and scripted inspections; medium |
| Illegal trading / contraband possession | TBD | Vendor/transaction and jurisdiction rules; low |
| Civilian assault | TBD | Combat permission and damage attribution; medium |
| Player murder | 75 | Existing PvP classification; low for extension |
| Killing a guard | 100 | Creature death attribution and jurisdiction; medium |
| Prison escape | 150 | Persistent custody state; medium after prison foundation |
| Bank robbery | 200 | Authored multiplayer NPC heist; medium/high depending on scope |
| Aiding criminals / attacking officials / repeated murder | TBD | Evidence and participation rules; variable |
| Mount or horse theft | TBD | Temporary controlled creature with recovery rules; high |
| Ship theft / piracy | TBD | Ship ownership, boarding, naval combat, cargo; high and sailing-dependent |

- Example progression: a 15-point pickpocket reaches Suspect; a subsequent 30-point burglary reaches Delinquent; a 75-point murder then reaches Criminal. Illustrative settlement options: pay a fine to reduce points by 50 or serve a sentence to clear eligible active charges. Final weights, caps, reduction rates, jurisdiction scope and death rules remain TBD.
- Track active wanted points, permanent criminal reputation, bounty reward, lifetime record, **suspicion** (short-term detection risk) and **heat** (current pursuit intensity) separately. Ending a chase need not clear a warrant; paying a fine need not erase underworld standing.
- Provide configurable decay and escalation; define whether points or warrants expire online/offline, and protect against relogging, alternate-character use, repeated victim farming and staged crime. Never grant automatic rewards simply for raising a wanted level.
- Keep the proposed Level 3 criminal-contract unlock separate from actual bounty hunter license eligibility: a law-abiding hunter must not be required to commit crimes. Define whether wanted players can hold or use licenses in a given jurisdiction.
- Preserve the original 30-day PvP exposure proposal as unresolved; compare it with existing exposure persistence and assess whether its length is workable. Do not silently replace it.

#### Regional Jurisdictions & Local Laws

Use existing map, zone, area and faction IDs to resolve a separate legal jurisdiction (with explicit area override priority). A local Stormwind warrant does not automatically mean hostility in every settlement; serious offenses can issue shared or international warrants. Keep an overall notoriety summary for the HUD while using the local applicable warrant for enforcement.

| Jurisdiction | Example laws / gameplay |
| --- | --- |
| Kingdom of Stormwind | Strict property and civilian protection, city guards, fines and Stockade prison |
| Orgrimmar | Horde city enforcement, local warrants and holding cells |
| Booty Bay | Goblin commercial laws, port customs, illicit merchants and optional scripted bribery |
| Dalaran | Sanctuary and magical enforcement; preserve ordinary sanctuary protection |
| Ratchet | Trade and smuggling opportunities with different contraband rules |
| Lawless territories / pirate coves | Fewer local guards, outlaw services, piracy and limited enforcement; not automatically unrestricted PvP |

Proposed world database tables: `crime_jurisdiction`, `crime_jurisdiction_area`, `crime_jurisdiction_law`, `crime_offense_template`, `crime_guard_template`, `crime_prison_template`, `crime_contraband`. Store penalties, thresholds, legal services, shared authority, guard types and disclosure rules as data. Add new jurisdictions without requiring a new core branch.

#### Witnesses, Detection & Reports

- Use AC creature/grid queries, distance, line of sight, facing, visibility, stealth detection and NPC eligibility when an offense occurs. Avoid every NPC polling every player every tick. Query only relevant nearby witnesses with bounded radius/count and deduplicate the report by offense ID.
- Distinguish victims, civilians, guards and witnesses who cannot see through walls. NPCs who recognize a crime may react verbally, flee, notify guards, generate a last-known-location report and confirm a regional offense.
- Support hidden theft, repeat-offender recognition, optional disguises and subsequent investigations. Severe offenses may have different detection rules from minor offenses; victim reports and direct guard observations should be explicit evidence sources. Retain the existing victim notification for successful or failed player pickpocketing regardless of NPC detection.
- Use server-verified player reports only; no arbitrary accusations can produce a legal penalty. Keep evidence records for audits and appeals; apply privacy-safe disclosure and expiry to sightings.
- Avoid revealing hidden player locations from client-only information or making every NPC omniscient. Guard searches should use authorized evidence and current visibility rather than global tracking.

#### Owned World Objects & Stolen Property

WoW decorative WMO/M2 props generally are not individually interactive. Author owned, lootable GameObjects or equivalent server-backed objects at eligible locations; do not promise that every rendered bottle, book, sword or piece of furniture is automatically stealable.

- Example owned object: `Displayed Steel Sword`, owner `Local Blacksmith`, jurisdiction `Stormwind`, item entry `123456` (placeholder), severity `15`, respawn `60 minutes` (illustrative). Display a contextual red `Steal` interaction and ownership warning before attempting it.
- Populate shops, taverns and scripted heist locations with eligible food, weapons, books, artwork, jewelry, potions, furniture and materials. Use persistent ownership, range/LOS validation, loot templates, respawn limits, lock state and exactly-once claim handling.
- NPC-owned property should be the initial theft sandbox. For player-owned housing and businesses, only expose explicitly eligible, consented/risk-zone or authored challenge assets. Keep essential gear, private storage, unique quest items, purchased cosmetics and irreplaceable assets protected unless separately approved. Provide recovery/grievance paths.
- Track stolen property per **item instance**, not item template, especially with removal of Soulbound restrictions. Proposed `item_crime_provenance` fields: `item_guid`, `original_owner_type`, `original_owner_guid`, `jurisdiction_id`, `offense_id`, `stolen_at`, `stolen_quantity`, `legal_status`.
- Preserve provenance through the Digital Inventory system, trade, mail, Auction House, stacking, splitting, merging, consumption, crafting, destruction and recovery. Either prohibit incompatible stack merges or retain exact quantity provenance. Normal movement cannot launder a stolen item.
- Legitimate vendors may reject stolen items; fences can buy eligible goods or offer an explicitly priced in-game laundering transaction. Guards may confiscate stolen property during lawful arrest. Validate original-owner recovery, escrow, legal-status changes and economic sinks in the same authoritative transaction.

#### Automatic & Player-Funded Bounties

- Generate an **automatic bounty** after a sufficient amount of crime; scale it with the seriousness or accumulated severity of the criminal's actions.
- Let other players post additional gold bounties on specified characters. **Automatic and player-funded bounties stack** to form the advertised total.
- Award the bounty to the player credited with the **killing blow** against the criminal, preserving that explicit design goal.
- Escrow player-funded bounty gold before listing; prevent repeated self-claims, alts/collusion, staged kills, and cross-account payout exploits.
- Define whether bounties persist across logout, whether criminal death clears notoriety, and how a failed/expired player bounty is refunded.

- **Proposed refinement:** Player-funded additions attach to existing legitimate warrants by default to prevent targeting innocent players. The earlier broader posting concept remains a design option requiring explicit safeguards.
- Display the advertised total on public bounty boards alongside Wanted level, reward, jurisdiction and last reported region. Track eligibility and disclosure rules.
- Killing-blow payout remains the original default. If optional non-lethal capture is enabled, define when it substitutes for a kill and settle each warrant only once.

#### Bounty Settlement & Authorization Details

- Build on existing escrow receipts and system/sponsored contribution distinctions. Maintain exactly-once state transitions for funding, expiry, refund, claim and redemption; the reward is not a duplicate of the criminal's fine. Decide the system-bounty budget and cap to prevent unlimited currency generation.
- Retain killing-blow settlement as the default, including clear pet/controlled-unit attribution and eligibility for lawful targets. Non-lethal capture is a separately enabled settlement route; a warrant claimed through one route cannot pay the other.
- Reconcile death-cleared notoriety with persistent warrants and prior contributions; determine whether guard arrest, bounty kill, rehabilitation or fine closes only local charges or a shared warrant. Preserve lifetime history and existing escrow claims during migration.
- Reuse existing checks for wallet room, same-account targets and receipt persistence. Add rate limits, repeat-pair/collusion review, no arbitrary live tracking, protected-zone rules and a recovery path when a transaction's outcome is unknown.

#### Fences & Criminal Markets

- Add **Fences**: vendors that serve wanted players or those with sufficient criminal standing.
- Sell specialized pickpocketing tools and **stun consumables** (such as an on-use Kidney Shot–style effect), subject to cooldowns and PvP protections.
- Buy collected **player ears** at better-than-normal value, linking crime to the existing Ears trophy/currency system.
- Consider distinctive criminal mounts, armor, contracts, and cosmetic unlocks while preserving fair counterplay for law-abiding players.

- Require at least Wanted Level 2 to interact with the basic wanted vendor; higher tiers can grant access to additional vendors, restricted services and underworld merchandise.
- Potential stock: lockpicks, forged in-game travel papers, illegal portal devices, disguises, smuggled crafting materials, contraband decor, criminal cosmetics, fictional poisons, secret techniques, hidden deeds, mounts, stolen artwork/relics, NPC contract leads and prison-escape equipment.
- Establish hidden sewer entrances, remote outlaw settlements, smuggler caves, pirate coves, underground fighting pits, inns, transport networks and a criminal-only marketplace distinct from the existing general Black Market Auction House. Consider criminal property deeds gated by reputation.
- Repeatable criminal contracts: recover stolen goods, smuggle cargo, retrieve confiscated contraband, rescue an NPC prisoner, infiltrate restricted NPC spaces, recover artifacts, deliver undetected packages, fight in underground tournaments or collect fictional NPC debts. Award underworld reputation and escalating access.

#### Underworld Locations & Criminal Careers

| Example location | Proposed role |
| --- | --- |
| Dalaran Underbelly | Forbidden magical goods, underground gambling, enchantments and contracts |
| Stormwind Cutthroat Alley | Basic fences, secret merchants, stolen art and entry-level NPC criminal opportunities |
| Bloodsail hideouts | Pirate contracts, cargo, ship upgrades, smuggling and maritime recovery |
| Ravenholdt | Advanced stealth training, criminal expertise and clandestine contracts |

- Offer escalating criminal reputation ranks, outlaw-only settlements, secret entrances, inns, illicit markets, hidden property deeds, cosmetics, transmog, titles, mounts, furniture, special training and repeatable criminal contracts. Level 2 opens basic fences; higher active wanted levels can unlock specialized services, but permanent reputation should retain meaningful progression after legal clearance.
- Connect fictional chems and jurisdiction-specific contraband to underworld vendors and NPC contracts; add criminal organizations and optional player-run outlaw businesses. Do not make criminal gameplay dependent on harming unwilling players.
- Include NPC-based burglary, heists, smuggling, prisoner rescue, artifact recovery and underground tournaments as a complete PvE career. For bank robberies, start with a bounded scripted encounter with authored rewards, not actual theft from the global player bank or arbitrary inventories.

> **Safety and economy boundary:** Actual theft of in-game assets can easily become abusive. Treat consent/PvP-zone rules, protected inventories, exploit resistance, and grievance recovery as first-class design decisions without quietly removing the intended outlaw fantasy.

---

### Bounty Hunting, Arrests & Prison

#### Licensed Bounty Hunting

- Add a Bounty Hunting skill/progression track, licenses, public bounty boards, eligible player/NPC contracts, cooperative pursuit, personal capture records, reputation, equipment, cosmetics and titles.
- Expertise examples: **Tracker** (approximate sightings), **Investigator** (contract information), **Manhunter** (higher tiers), **Apprehension** (optional non-lethal capture), **Persistent Pursuit** (longer tracking window), **Dead or Alive** (additional eligible high-tier rewards).
- Use regional reports and delayed/approximate map markers instead of a permanent exact live location; preserve the original map/minimap concept while limiting harassment.
- Use escrow for contributed bounties and enforce restrictions on self-claims, affiliated accounts, collusion, repeated payouts and staged kills. Reconcile with the original killing-blow rule and optional capture mode.

#### Bounty Hunting Profession / Expertise

Bounty Hunting may be a secondary profession or a track under the Ascendant/Expertise framework (Section 3). Offer licenses, progression, NPC and player contracts, cooperative pursuit, personal statistics, reputation, equipment, achievements, cosmetics and titles. License eligibility and criminal standing are separate; lawful hunters need not commit offenses.

| Example rank / specialization | Unlock |
| --- | --- |
| I — Tracker | Approximate authorized sightings |
| II — Investigator | Additional contract information and evidence |
| III — Manhunter | Higher-tier wanted contracts |
| IV — Apprehension | Optional authorized non-lethal capture |
| V — Dead or Alive | Elite eligible contracts |
| Persistent Pursuit (optional perk) | Longer valid tracking window, with privacy/refresh limits |

- Award XP for meaningful validated captures/contracts, not repeated kills of the same target. Provide NPC warrants so hunters can progress on low-population realms. Consider player-run bounty agencies, cooperative hunts and leaderboard titles such as `the Hunter`.
- Keep public board information limited and server-authorized; disclose approximate recent sightings only to eligible hunters. Contract acceptance does not override sanctuary, duel or other protected combat rules unless explicitly designed and tested.

#### Guard AI & Pursuit

Use existing AC Creature AI, waypoint movement, threat, pathfinding, scripted spells and gossip. Add a dedicated enforcement state machine and jurisdiction-scoped hostility rather than globally replacing a criminal's faction (which would break quests, ordinary faction relationships and vendors).

| Guard state | Behavior |
| --- | --- |
| Patrolling | Normal patrol, context-aware recognition |
| Investigating | React to a verified report, search near last known location |
| Confronting | Warn, challenge, offer surrender or fine if eligible |
| Pursuing | Chase resisting criminals using pathfinding, line of sight and bounded reinforcements |
| Arresting | Secure eligible target; process custody, charge settlement or release |
| Returning | End pursuit after valid escape, surrender, timeout or invalid path; return to ordinary patrol |

| Wanted level | Example enforcement |
| --- | --- |
| 1–2 | City watch scrutiny and fines |
| 3 | Experienced guards and authorized hunter response |
| 4 | Mounted patrols and selected service restrictions |
| 5 | Active elite manhunters and pursuit |
| 6 | Royal guard, elite captains and attack-on-sight where applicable |

- Escalate guard response without infinite spawns, omniscience or unavoidable combat. Cap pursuit radius, simultaneous reinforcement units and event frequency; support map/phase transitions and failed pathfinding.
- Use local applicable warrants for NPC attack and service authorization. Separate guard-vs-criminal reaction from ordinary PvP flags, cross-faction relationships and bounty attack overrides. Handle pets, area effects, innocent allies, neutral NPCs, sanctuary boundaries and faction wars explicitly.
- Allow player-run guards/investigators as a future licensed job, with no authority to fabricate offenses or seize assets outside validated encounters.

#### Arrest & Prison Gameplay

- Eligible criminals defeated by guards or licensed bounty hunters may be arrested rather than entering the ordinary death flow. Specify consent/zone rules and the effect on bounty settlement.
- Options: pay fines, serve a bounded sentence, perform community service, accept rehabilitation contracts or attempt an in-game prison escape.
- Prison content may include jobs, criminal NPCs/reputation, hidden contraband, underground vendors, fighting tournaments, smuggling quests, escape puzzles and secret passages.
- If equipment is temporarily confiscated, escrow it securely with guaranteed recovery; prevent item loss or duplication. Prison must not trap players for excessive periods or block essential play indefinitely.
- Reduce Wanted level by fines, sentences, rehabilitation, community service, pardons, crime-free intervals or costly underworld services. Escape increases bounty and Wanted level. Preserve lifetime criminal records.

#### Arrest State, Stockade Prison & Rehabilitation

- Prototype a separate Stockade-themed prison instance or phase for Stormwind (and later jurisdiction-specific prisons). Preserve the original Stockade dungeon, quests and normal entrance. Arrest is an authoritative gameplay transition, not just a visual teleport or death aura.
- Example state flow: eligible guard/hunter defeat or surrender → validate arrest authorization → reserve unique arrest receipt → settle eligible warrant/fine or custody → transfer to prison → sentence/service/escape → release/recovery. Intercept only approved lethal-damage outcomes before ordinary death processing; do not fire both normal death rewards and arrest payout. Support cancellation and recovery after failed transfers.
- Example arrest interface: `You Have Been Arrested — Stormwind City Watch — Outstanding bounty 150g — Wanted level 4 (Outlaw) — Prison sentence 20 minutes`. Options include Pay Fine, Serve Sentence and Community Service; Resist Arrest is available during confrontation before custody is finalized. Values and availability are illustrative.
- Provide actual optional prison gameplay: mining, woodworking, cooking, prison jobs, underground fighting, inmate reputation, hidden contraband/vendors, rehabilitation tasks, secret passages and authored escape puzzles. Escape escalates wanted status rather than deleting the sentence.
- Use bounded sentences and clear real-time/online-time policy. Persist custody, prison ID, remaining time/release timestamp, eligible charges, confiscation receipts, and recovery location across logout, relog, server restart and character switching. Do not trap players indefinitely.
- Validate hearthstones, pocket portals, summon spells, teleport abilities, dungeon queues, character transfers, death/Spirit World, mounts and other exit paths against custody policy. Allow intended escape content, release and admin recovery. Reconnect at the correct location/state without bypassing sentence or duplicating rewards.
- Initially avoid confiscating ordinary equipped gear. Add stolen-property confiscation or secure temporary gear escrow only after the inventory/persistence foundation is proven; make receipt-based recovery guaranteed and test crash, mail, full bags and currency caps.
- Fines, sentences, rehabilitation, community service, pardons, crime-free intervals and optional costly criminal services may reduce active charges. Do not erase lifetime records or earned underworld reputation.

#### Crime Persistence, Transactions & Testing

Proposed character database schema (names illustrative; integrate with existing ledgers instead of duplicating ownership):

| Table | Purpose |
| --- | --- |
| `character_crime_state` | Active wanted points, heat, suspicion and derived level per jurisdiction |
| `character_crime_record` | Append-only lifetime offenses, attribution, severity and settlement history |
| `character_crime_warrant` | Regional warrants, authority, status and bounty references |
| `character_crime_witness` | Verified reports/evidence and disclosure expiry |
| `character_crime_reputation` | Long-term underworld progression |
| `character_crime_sentence` | Arrest, custody, sentence timing and release |
| `character_crime_confiscated` | Secure custody/return receipts for property |
| `character_bounty_license` | Hunter qualifications and progression |
| `character_bounty_contract` | Accepted warrants, NPC contracts and settlement |
| `item_crime_provenance` | Instance-level stolen item identity and quantities |
| `ship_crime_record` | Future vessel warrants and maritime offenses |

- Preserve current `character_world_pvp_murder_log`, `character_world_pvp_pickpocket`, `character_world_pvp_bounty` and other existing receipts/ledgers through a migration or authoritative adapter. Define backfill, indexes, unique event IDs, state versions and rollback/recovery.
- Apply item ownership, gold, escrow, offense and reward updates atomically or with an explicit recoverable transaction state. Require idempotent retries, durable receipts and server-side eligibility checks; handle offline actors, full inventory, wallet overflow, deleted characters, failed queries, concurrency and restarts.
- Existing escrow uses synchronous waits and requires one character DB worker/non-clustered operation. Investigate safe async settlement and serialization before adding further blocking waits or claiming distributed-world support. Cache active legal state with bounded invalidation; never scan all players or query the database on every combat/visibility tick.
- Test ordinary PvP, faction hostility, Freeborn, sanctuaries, Wilderness rotations, friendly/Gold/Blood duels, self-defense, pets, group kills, area effects, pickpocket failure/success, item split/merge/mail/auction, concurrent claims/refunds, guard line-of-sight, pursuit, escape, relog, restart and prison transfer failures. Test public visibility, stale client packets, rate limits, abuse reports and settlement integrity. Verify source builds and multiplayer runtime before promoting any feature to implemented status.

---

### Native Crime & Justice Client Integration

Use the source-built 64-bit WotLK client to make crime a native gameplay experience, not a collection of unrelated addon windows. Preserve the existing `Addons/EsteriaWanted/CrimeWindow.lua` interface and `/crime` / `/notoriety` entry points while extending its functionality. See Section 5 for the authoritative server rules.

| Native surface | Proposed functionality |
| --- | --- |
| Wanted HUD | Six progressively illuminated stars beside the minimap; regional jurisdiction, designation, bounty, immediate pursuit/heat and remaining exposure where appropriate |
| Nameplates and inspection | Wanted icon, permitted criminal standing, contextual color and public record; separate criminal indicators from purchased custom name colors/titles |
| World map / minimap | Delayed, approximate last-known region or search area for eligible contracts; never unrestricted real-time tracking of hidden or offline characters |
| Criminal Record | Active charges, severity, regional standing, highest level, lifetime bounty, murders, thefts, arrests, escapes, fugitive time, criminal reputation and eligible hunters |
| Bounty Board | System and player-funded components, total, jurisdiction, contract eligibility, claim history, funded contributions and collection |
| Interaction prompts | Contextual `Steal`, `Pickpocket`, `Investigate`, `Surrender`, `Pay Fine`, `Accept Warrant`, `Apprehend` and authorized fence/property actions; an optional keybind such as E for contextual interaction |
| Inventory and tooltips | Instance-level stolen-property flag, original owner, jurisdiction, sale restrictions, estimated value, fence eligibility and filters |
| Arrest / prison | Arrest reason, fine, sentence, release conditions, service options, rehabilitation, escape consequences and custody receipts |
| Criminal career | Underworld reputation, vendors, unlocks, contracts, expertise, titles, progression and permanent achievements |
| Bounty hunting | License, accepted warrants, NPC contracts, progression perks, sightings, capture eligibility and settlement status |
| Audio and visual cues | Wanted escalation, guard warnings, pursuit alerts, surrender prompts and optional animations; scalable UI, controller navigation and reduced-motion settings |

**Illustrative UI states:** `Stormwind City — Warrant active · ★★★★☆☆ Outlaw · Bounty: 150g · Guards are searching…`; an owned sword tooltip could read `Steel Longsword — Owned — Stealing is a crime — Property of the local blacksmith`. A stolen `Merchant's Ruby Necklace` could show `Stolen Property`, `Item Level 80`, `Neck`, `Original owner: Stormwind Jeweler`, `Jurisdiction: Stormwind`, `Cannot be sold to legitimate vendors`, `A fence may be interested in this item`, and an estimated 25g value. Names and values are examples, not committed item data.

#### Proposed Native Extension Layout

```text
Extensions/Crime/
    src/
        CrimeExtension.cpp
        CrimeClientState.cpp
        CrimeNetwork.cpp
        CrimeNameplates.cpp
        CrimeMapMarkers.cpp
        CrimeInteraction.cpp
        CrimeLua.cpp

Addons/EsteriaWanted/
    CrimeWindow.lua (existing)
    Extended criminal records
    Jurisdiction interface
    Bounty hunter interface
    Prison interface
    Criminal reputation interface
```

- The [native feature integration notes](https://github.com/STRHercules/wowdecomp/blob/Esteria/docs/ESTERIA_NATIVE_FEATURE_INTEGRATION.md) describe the compiled extension framework, custom message registration, Lua functions/events, CVars and world/object/unit callbacks. Reuse `Extensions/CMakeLists.txt`, `WoW/Source/Extension/ExtensionMgr.h` and existing addon packaging. Implement only missing typed engine seams; do not port unrelated binary hooks or replace FrameXML wholesale.
- Keep the current `EsteriaCrime` addon-message protocol working during migration. Add versioned native requests, snapshots and deltas for warrants, jurisdiction, visible target status, owned objects, pursuit and custody. Existing `WorldSession::HandleEsteriaPlayerPickpocketOpcode` is a precedent for custom actions.
- Define protocol capability negotiation, bounds, request IDs, result codes, map/session reset and reconnect recovery. Scope observer-visible data to legitimate visibility/contract rights; do not reveal invisible characters, private inventories or precise coordinates without authorization.
- Extend the existing window (Overview, Battlegrounds, Arena, Bounties, Log, Leaders, Laws, Wilderness) rather than creating conflicting duplicate PvP interfaces. All preview interactions remain requests; the server alone decides crime success, rewards, legality, hostility, custody and ownership.

---

### Ears

- Ala Diablo, killing an enemy player in open world pvp awards the one who landed the killing blow a physical item that is the 'Ear' of the slain player.
- Ears will show the time and date of when the ear was claimed, and who it belongs to
- Ears can be used as currency, or reagents for future crafting systems
- Vendor who sells exclusive armors/mounts, etc for ears

---

### RuneScape-style Wilderness Zones

- Randomly choose **`X` high-level zones** and designate them as Wilderness zones for **`Y` hours**.
- During that window:
  - Force PvP on for anyone inside the zone.
  - Make all players hostile to one another **regardless of faction** (e.g., Alliance vs. Alliance).
  - On death, spawn a loot pouch at the player's corpse containing some of their gold, equipped gear, and inventory items.
    - The owner can loot the pouch immediately.
    - Other players can loot it after **`X` seconds/minutes**.
    - Unrecovered pouch contents get put into a unique Bloody Auction House, where unrecovered bag contents are placed for a cost
  - Increase XP, gold, reputation, and honor gains.
  - Award a small amount of arena points alongside honor for honorable kills.
  - Increase enemy power in the zone.
  - Give **Freeborn** higher honor/arena-point payouts and cause their player kills to drop more gold than those of other factions.
  - **Disable corpse-site revival** while inside the Wilderness zone.

---

### Blood Duels (crime exemption)

- A mutually agreed **duel to the death**; combat ends on death or a formal forfeit. Both players must explicitly consent and understand the consequences.
- A sanctioned Blood Duel death does **not** count as murder, does not increase Wanted level and should not create an automatic criminal bounty. Normal resurrection remains available; define interaction with Wilderness loot and Ears before enabling overlapping rules.
- Add a Blood Duel leaderboard on the **Honor/PvP screen**, with seasonal/lifetime records, repeat-opponent restrictions and anti-collusion measures.
- The current leader automatically receives and displays the **dark-red title `the Bloody`**. Revoke it automatically when leadership changes. See Dynamic Titles in Section 2 for title priority, ties and optional cosmetic recognition.

---

### Crime & Justice Development Sequence

A separate, source-informed proposed sequence for the expanded Crime & Justice career. Relative complexity is qualitative, not a delivery estimate, and no build or runtime audit was performed. Retain the earlier general roadmap below as a separate brainstorming snapshot.

| Phase | Scope | Relative complexity |
| --- | --- | --- |
| 1 — Unify current crime | Audit existing PvP settings/ledgers and migrations; introduce `CrimeMgr`, accumulating wanted levels, unified records, config and regression tests | Low–Medium |
| 2 — Regional justice | Jurisdictions, NPC crime events, event-driven witnesses, guard enforcement, fines and criminal vendors | Medium |
| 3 — Native client | Expand existing crime window; wanted HUD, nameplates, authorized map sightings, versioned messages and interaction prompts | Medium |
| 4 — Theft and criminal economy | Owned objects, shoplifting, provenance through Digital Inventory, fences, contraband, smuggling and reputation | Medium–High |
| 5 — Arrests and prison | State machine, prison instance/phase, sentence persistence, rehabilitation, escape and secure optional confiscation | High |
| 6 — Bounty Hunting profession | Licenses, Expertise, NPC contracts, authorized player pursuit, capture and settlement | Medium–High |
| 7 — Expanded criminal careers | Housing crime, scripted heists, criminal organizations, outlaw settlements, player jobs and businesses | High |
| 8 — Maritime crime | Piracy, privateering, customs, ship warrants, naval patrols, cargo theft and impoundment after sailing foundation | Very high |

| Gameplay ambition | Qualitative feasibility with Esteria |
| --- | --- |
| GTA-style wanted progression, Skyrim-style regional crime, existing player bounty hunting, persistent criminal careers | Very high; primarily server rules, persistence and UI |
| ESO-style owned-object theft/fencing, NPC witnesses, prison, scripted multiplayer robberies, player-run criminal organizations and law enforcement | High, with significant content, authorization and transaction work |
| Player housing burglary | High with explicit safeguards, protected assets and consent/risk policies |
| Fully simulated city police | Possible, substantial AI and performance work |
| Open-ocean piracy | Dependent on successful sailing/ship/cargo implementation; no promise of stock AC support |

- The central dependency is a reliable common transaction/ownership system; prioritize existing ledgers, Digital Inventory, combat authorization and visibility before adding high-risk asset theft. Prototype a small Stormwind/Booty Bay scenario with an NPC-owned object, a witness, a local warrant, a guard and a fine before scaling to all Azeroth.
- Define an acceptance gate per phase: compile server/client, run automated policy/persistence/UI tests, verify migration and crash recovery, and perform multiplayer tests with protected-zone and abuse scenarios. Keep modules behind feature gates until proven.
- Cross-system dependencies: housing/property permissions and furniture provenance; player contract escrow; job/role permissions; reputation and Expertise; fictional chems and casinos; portal/Spirit World restrictions; world-PvP and Wilderness rules; sailing transport, cargo and map handoff. Avoid building competing systems for each domain.
- The desired end state is three equally legitimate routes: **law-abiding** adventurers, merchants, crafters, homeowners and explorers; **law enforcement** guards, investigators, bounty hunters and privateers; **criminal** thieves, smugglers, outlaws, pirates and underground merchants. Give each route its own progression, vendors, contracts, rewards and counterplay without forcing all players into crime or PvP.

> **Engineering conclusion:** The source-built 64-bit client makes native presentation practical, but the hard problems are server-authoritative combat permissions, persistent ownership, atomic settlements, AI, performance, content authoring and anti-abuse. The system is feasible in principle; proposed paths, thresholds, SQL, policy and sequencing are not committed requirements or verified implementation.

---

## Part 3 — Open Questions

Decisions still needed before or during the first loop:

1. **Per character or per account?** Wanted points and warrants per character (Part 2 assumes so), but world homes are per account. Does burglary of an account's home put the warrant on the burglar's character only?
2. **Does death clear anything?** Does dying to a guard or bounty hunter reduce wanted points, or only fines/sentences?
3. **The 30-day PvP lock** on pickpocketing (Part 2, original proposal) — keep, shorten, or replace with the wanted-point system?
4. **Cross-faction shoplifting** — can Horde shoplift in Stormwind (they would be attacked by guards anyway), or is shoplifting same-faction/neutral-town only?
5. **Shoplift rewards** — junk, fence fodder and collectibles only, or ever usable gear?
6. **Burglary while the owner is offline?** Allowed with capped loss (the Rust problem), or only while the owner is online and can respond?
7. **Burglary opt-in** — are homes in guarded areas burglable by default (low chance), or only if the owner opts in?
8. **Prison time** — real time or online time?
9. **Ideas doc** — replace the crime sections in `# Decomped 64 Bit Ideas.md` with a pointer to this file, or keep both?
