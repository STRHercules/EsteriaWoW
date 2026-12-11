# Legacy — Account-wide Talent Tree

*Many lives. One destiny.*

Legacy is one talent tree shared by the whole account. Every character on the account earns Legacy XP
for it, and every character gets the same Legacy talents.

## Decisions so far (2026-12-11)

| Question | Decision |
|---|---|
| Branches | All 8 themes: Warfare, Exploration, Artisanry, Survival, Commerce, Homesteading, Companionship, Infamy |
| Legacy XP sources | All three: a share of normal XP, milestones, and theme activity |
| Power level | Main tree is mostly convenience, plus PvE combat nodes. Those switch off in every PvP context |
| PvP tree | A separate, unique Legacy tree for PvP power. Active only in Wilderness zones and while world-PvP flagged, never in BGs or arenas. Spends the same Legacy Points |
| Build scope | One shared build. You spend points once and every character gets the same talents |
| Launch backfill | One-time grant worth 25–50% of the Legacy XP old progress would have earned at normal rates (config, default 35%) |
| Respec | Full reset for gold; cost rises with each respec and decays back down over time |
| Rank cap | None. Ranks are endless on a rising curve |
| Client UI | Bespoke Esteria window matching Incarnations / Collections / Adventure Finder |
| Infamy for now | Feeds from pickpocketing and murder (any friendly-faction NPC, guards included) until the CRIME.md system lands |
| World PvP | Any PvP-flagged character in the open world, capitals included |
| PvP tree gate | Deep PvP tiers need PvP Affinity (player kills, Wilderness activity) |
| Backfill scope | Legacy XP only. Branch and PvP Affinity are never backfilled |

## Terms

| Name | What it is |
|---|---|
| **Legacy XP** | Account-wide experience. Every character adds to it |
| **Legacy Rank** | Level reached from Legacy XP. Each rank gives 1 Legacy Point |
| **Legacy Points** | Currency spent on nodes in the tree |
| **Legacy Talents** | The nodes. They apply to every character on the account |
| **Branch Affinity** | Per-branch counter fed only by that branch's theme activity. It gates the deeper tiers of that branch |

## How progress works

```
any character's activity ──► Legacy XP ──► Legacy Rank ──► Legacy Points ──► spend in any branch
            │
            └─ theme activity also ──► Branch Affinity (per branch) ──► unlocks tier 3 / capstone of that branch
```

The shared XP pool means any play counts. Branch Affinity means the deep end of a branch has to be earned
by doing that branch's thing. You can't buy the Infamy capstone by crafting.

### 1. Share of normal XP

- A configurable share of XP earned (start at **10%**) goes to Legacy XP: kills, quests, exploration, all sources.
- **Max-level characters:** AzerothCore gives no XP at the level cap, so the share is never called. The module
  works out the XP the kill or quest *would* give (`Acore::XP::Gain`, quest XP at the cap) and credits the share of that.
- Hook: `OnPlayerGiveXP` (below the cap), plus kill-credit and quest-reward hooks at the cap.

### 2. Milestones

| Milestone | Scope | Notes |
|---|---|---|
| Character reaches level 10, 20 … 80 | **Per character** | Rewards levelling alts: the core of "all characters count" |
| Achievement earned | **Account-first only** | Same achievement on an alt gives nothing again |
| First dungeon / raid boss kill | Account-first per boss and difficulty | |
| First time max level on a new class / race | Account-first | |

Account-firsts go in a milestone table with a unique key, so they pay once.

### 3. Theme activity (Legacy XP + Branch Affinity)

| Branch | Counted activity | Hook / source |
|---|---|---|
| Warfare | Elite and boss kills, honorable kills, dungeon clears | creature kill, `OnPlayerPVPKill`, encounter credit |
| Exploration | New areas discovered, flight paths learned, new zones/maps entered | area explore, taxi learn, seamless-ocean frames |
| Artisanry | Profession and gathering skill-ups, first crafts of a recipe | crafting / gathering skill-up hooks |
| Survival | Fishing, cooking, first aid, camping, surviving sickness / hazards | skill-ups + Esteria survival systems as they land |
| Commerce | AH sales, vendor trade volume, reputation gained | AH hooks, `OnPlayerReputationChange` |
| Homesteading | Decor placed, rooms / homes built, world-home upkeep paid | `mod-esteria-housing` calls `LegacyMgr::Credit` |
| Companionship | Mounts, pets, mount looks and Battlemon collected | spell learn, `mod-esteria-*` mount customizer, `mod-battlemon` |
| Infamy | Pickpocketing and murder (killing friendly / civilian NPCs) now; shoplifting, burglary and bounties when CRIME.md lands | pickpocket loot, creature kill on friendly-faction NPCs; later the Crime manager |

Other Esteria modules credit Legacy with one call, `sLegacyMgr->Credit(player, branch, amount)`, or
`sLegacyMgr->CreditAccount(accountId, branch, amount)` when the player may be offline. Legacy doesn't need to know their internals.

**Built in phase 4** (affinity per event; each point also pays `Legacy.ThemeXpPerAffinity` = 10 Legacy XP, daily-capped):

| Branch | Event | Affinity |
|---|---|---|
| Warfare | Elite kill / dungeon or world boss / honorable kill (same victim once per 10 min) | 3 / 25 / 5 |
| Exploration | New area discovered / flight path learned | 5 / 10 |
| Artisanry | Profession skill point | 2 |
| Survival | Fishing, cooking or first aid skill point | 2 |
| Commerce | Reputation gained / auction sold (credited even while offline) | rep ÷ 10, min 1 / 1 per gold, max 50 |
| Companionship | Mount or companion learned, once per account per spell | 15 |
| Companionship | Battlemon caught: a new species (once per account) / any other | 10 / 1 |
| Homesteading | House room built or upgrade bought / plot bought | 15 / 50 |
| Homesteading | Decor placed, first of each kind per account / first world home raised | 5 / 50 |
| Homesteading | A world home's weekly upkeep paid (credited even while offline) | 10 |
| Infamy | Friendly-faction NPC killed (guard) / pickpocket | 10 (20) / 3 |
| PvP Affinity | Honorable kill | 5 |

Gray targets give nothing. Tier III needs `Legacy.AffinityTier1` (250) Branch Affinity, the capstone `Legacy.AffinityTier2` (1000).
Housing and Battlemon call `sLegacyMgr->Credit` / `CreditOnce` themselves (phase 5); milestone kinds are in
`LegacyMilestone` (LegacyMgr.h).

### Anti-abuse

- **Daily soft cap** on Legacy XP per account (full rate up to a cap, then 25%). It stops one farm loop from filling the tree.
- **Playerbot accounts excluded.** Use the same bot-account prefix check `mod-seasonpass` already has.
- Gray kills and trivial-content milestones give nothing.
- Only one character per account can be online, so there are no concurrent-write races. Gains are buffered and saved on a timer and on logout.

## The tree

The mockup layout, widened: the Legacy root at the top, 8 branch nodes below it, then 3 tiers and a capstone per branch.

```
                                  [ LEGACY ]          root: unlocks at Rank 1, small all-round bonus
   ┌───────┬────────┬────────┬────────┼────────┬────────┬────────┐
Warfare Explor. Artisan. Survival Commerce Homestd. Compan. Infamy   branch heading (no cost)
  T1      T1      T1       T1       T1       T1       T1      T1     need the root
  T2      T2      T2       T2       T2       T2       T2      T2     2 nodes, need 5 pts in branch
  T3      T3      T3       T3       T3       T3       T3      T3     1–2 nodes, need Affinity tier 1
  ★       ★       ★        ★        ★        ★        ★       ★      capstone, needs Affinity tier 2
```

Nodes can have several ranks. Ranks are endless, but the curve rises so the full tree takes years;
for a long time the choices matter. Example nodes (numbers are placeholders):

| Branch | Tier 1–2 examples | Tier 3 / capstone examples |
|---|---|---|
| **Warfare** ⚔ | +1–3% weapon skill gain; +2% stamina; faster out-of-combat regen | Capstone: +3% damage / healing **(PvE only)** |
| **Exploration** | +5–10% ground mount speed; flight paths 10% faster; hearth cooldown −5 min | Account-wide discovered flight paths; capstone: extra hearth slot |
| **Artisanry** | +skill-up chance; +gathering yield; faster crafting cast | Capstone: chance to craft one extra |
| **Survival** | Reduced fall damage; slower hunger / sickness; longer breath | Capstone: resist environmental hazards |
| **Commerce** | −5% vendor prices; +5% reputation gain; lower AH deposit | Capstone: +5% gold looted |
| **Homesteading** | −10% world-home upkeep; extra decor slots; build-time reduction | Capstone: extra home plot |
| **Companionship** | Mount summon 50% faster; pet happiness / XP; Battlemon XP | Capstone: summon a random favourite mount free |
| **Infamy** | Better pickpocket loot; reduced heat decay time | Capstone: one free warrant clear per week |

### Combat contexts

Legacy has two trees that spend the same points: the **main tree** above and the **PvP tree** below.
Which combat nodes are live depends on where the character is:

| Context | Main tree PvE combat nodes | PvP tree | Convenience nodes |
|---|---|---|---|
| Normal world, dungeons, raids | **On** | Off | On |
| Wilderness zone | Off | **On** | On |
| PvP-flagged anywhere in the open world | Off | **On** | On |
| Battleground / arena | Off | Off | On |

BGs and arenas get no Legacy combat power at all, so instanced PvP stays even.

Main tree nodes carry a `pve_combat` flag (stats, damage, healing, combat regen). One function,
`LegacyMgr::RefreshContext(player)`, works out the context and swaps the aura sets. It runs on map change,
zone update and PvP-flag change (`OnPlayerUpdateZone`, map change, and the PvP-flag toggle hook). Swapping is
blocked while in combat and retried when combat drops, so nobody can flip their flag mid-fight to swap power sets.

## The PvP tree

A different tree with its own look and branches, not a copy of the main one. It shares Legacy Points with the
main tree, so every point is a choice between PvE comfort and PvP power. Placeholder branches:

| Branch | Theme | Examples |
|---|---|---|
| **Vanguard** | Offense | +damage vs players, faster first strike out of stealth, execute bonus below 20% health |
| **Bulwark** | Defense | resilience-style damage reduction vs players, shorter CC durations, healing received bonus |
| **Skirmish** | Mobility | out-of-combat speed in Wilderness, shorter dismount cooldown after combat, escape tools |
| **Bloodprice** | Rewards | more honor / bounty payouts from player kills, better Wilderness loot, ears (see CRIME.md) |

Tiers 3 and the capstone of each PvP branch need **PvP Affinity**, earned from honorable kills and
Wilderness activity, so a pure-PvE account can only buy the top of the PvP tree.

The PvP tree has its own respec, separate from the main tree's, so a PvP rebuild doesn't wipe the main build.

## Server implementation

New module: **`modules/mod-esteria-legacy`**, the same layout as the other `mod-esteria-*` modules.

### Data

**characters DB** (account-wide, keyed by account id):

```sql
CREATE TABLE account_legacy (
  account_id   INT UNSIGNED PRIMARY KEY,
  xp           BIGINT UNSIGNED NOT NULL DEFAULT 0,
  `rank`       SMALLINT UNSIGNED NOT NULL DEFAULT 0,
  daily_xp     INT UNSIGNED NOT NULL DEFAULT 0,
  daily_reset  INT UNSIGNED NOT NULL DEFAULT 0,
  respecs      INT UNSIGNED NOT NULL DEFAULT 0,
  pvp_respecs  INT UNSIGNED NOT NULL DEFAULT 0
);
CREATE TABLE account_legacy_affinity (
  account_id INT UNSIGNED, branch TINYINT UNSIGNED, value BIGINT UNSIGNED NOT NULL DEFAULT 0,
  PRIMARY KEY (account_id, branch)   -- branch 0-7 main, 8 = PvP Affinity
);
CREATE TABLE account_legacy_talent (
  account_id INT UNSIGNED, node_id SMALLINT UNSIGNED, node_rank TINYINT UNSIGNED NOT NULL,
  PRIMARY KEY (account_id, node_id)
);
CREATE TABLE account_legacy_milestone (
  account_id INT UNSIGNED, kind TINYINT UNSIGNED, ref INT UNSIGNED,
  PRIMARY KEY (account_id, kind, ref)
);
```

Points available = `rank − SUM(ranks spent)`. That is worked out each time, not stored, so it can't drift.

The rank curve is config, not a table: XP from rank r-1 to r = `Legacy.RankBaseXp × r ^ Legacy.RankExponent`.

**world DB** (definitions, editable without a rebuild):

```sql
CREATE TABLE legacy_node (
  id SMALLINT UNSIGNED PRIMARY KEY, branch TINYINT UNSIGNED, tier TINYINT UNSIGNED,
  max_rank TINYINT UNSIGNED, cost TINYINT UNSIGNED DEFAULT 1, requires_node SMALLINT UNSIGNED DEFAULT 0,
  requires_affinity TINYINT UNSIGNED DEFAULT 0,
  effect_type TINYINT UNSIGNED,   -- 0 = aura spell, 1 = server modifier
  effect_spell INT UNSIGNED DEFAULT 0,   -- rank n uses spell_rank chain or effect_value * n
  effect_key   VARCHAR(32) DEFAULT '',   -- e.g. 'rep_gain', 'vendor_discount'
  effect_value FLOAT DEFAULT 0,
  tree TINYINT UNSIGNED DEFAULT 0,        -- 0 = main, 1 = PvP
  pve_combat TINYINT UNSIGNED DEFAULT 0,  -- main-tree combat node: off in all PvP contexts
  name VARCHAR(64), description VARCHAR(255), icon VARCHAR(128)
);
```

### Effects: two kinds

1. **Aura nodes**: stats, speed, regen. A hidden passive spell, added through `spell_dbc` or the custom DBC
   pipeline, is applied on login and when the node is bought. The client shows it in the buff bar under a single
   "Legacy" aura if wanted. This is the easy path for anything a spell effect can already do.
2. **Modifier nodes**: rep gain, vendor prices, gold loot, skill-up chance, upkeep, hearth cooldown. C++ reads
   `LegacyMgr::Get(player, "rep_gain")` inside the existing hooks: `OnPlayerReputationChange`, `OnLootMoney`,
   `OnGetVendorItemPrice`-style hooks, the housing upkeep calculation, and so on. A modifier with no hook
   available gets a small core hook, added the way `mod-esteria-*` already adds them.

`LegacyMgr` keeps one cached struct per online account (talents, totals per `effect_key`). It is rebuilt only on purchase or respec.

### Respec

Full reset only, for gold. Cost = base × 2^(respecs), capped, and `respecs` drops by 1 every N days
(configurable) so the price decays back. There is no per-node refund.

## Client UI

- **Window:** `wowdecomp/Addons/EsteriaLegacy`, built like the other Esteria windows (Incarnations, Collections,
  Adventure Finder): the shared `esteria_style.lua` kit (ink panel, gold borders and gradients, `ES.Tween`).
  - Left rail: Legacy Rank emblem with a breathing halo, animated XP bar with spark and floating "+XP", points to
    spend, today's soft-cap bar, branch legend (hover lights the column), Reset Tree with its gold cost.
  - Centre: the tree. Root, bus, 8 coloured branch headings, tier bands I–IV; nodes show rank badges, pulse when
    learnable, desaturate when locked; lit trunks carry a travelling pulse; drifting motes; sealed slots mark what
    later phases add. Tabs switch to the PvP tree (empty for now, with a note).
  - Right: selected talent: icon, branch and tier, rank pips, description, requirement checklist, Learn button.
  - Celebrations: learn burst and flash, rank-up banner while open, toast when closed.
- **Entry point:** a Legacy button on the DragonUI micro strip (art drawn in `Tools/EsteriaShell/build_shell_mpq.py`)
  and `/legacy`. Packed into `Patch-ZzzzzzzzzzzEsteriaShell.MPQ`.
- **Transport:** addon whispers like the other Esteria windows, not custom opcodes: client -> server `ELGC`, server ->
  client `ELGS` (message list in `LegacyScripts.cpp`). **The server validates everything**; the window mirrors the
  rules only to explain why a node is locked.
- **Affinity in the window:** each branch row has an Affinity bar (full at the capstone gate, a tick at tier III) with
  a tooltip; gated talents list "Warfare Affinity 120 / 250"; "+N" floats off the row as it grows; opening a gate
  raises a banner (or a toast when the window is closed).
- **Character select:** a Legacy button beside Options opens the same window. No addon channel exists there, so:
  - The realm appends the account's Legacy to `SMSG_CHAR_ENUM` (text lines in the window's own format + u32 length +
    `LGE1`) through the new `AccountScript::OnBeforeSendCharEnum` hook.
  - Learn sends the next `CMSG_CHAR_ENUM` with a footer (u16 node + `LGB1`), read by `AccountScript::OnCharEnumRequest`;
    the refreshed list carries the answer.
  - Client: `EsteriaEnumExtra` strips `LGE1`; glue natives `GetLegacyGlueData()` / `LegacyGlueLearn(id)`
    (`WoW/Source/Glue/CharacterSelection_Scripts.cpp`). `Tools/RetailAssets/glue/patch_character_select.py` appends
    the style kit and `EsteriaLegacy.lua` to `CharacterSelect.lua`. Reset Tree stays in game (it costs gold).
- **Test:** `Addons/EsteriaLegacy/test_legacy.py` drives the window headless with WoW API mocks (lupa), in game and at
  character select.

## Build order

1. **Core:** module skeleton, DB tables, `LegacyMgr` load/save/cache, rank curve, XP share and level milestones, GM commands (`.legacy info / addxp / reset`).
2. **Tree data (written, not yet run):** root + tier 1–2 nodes for Warfare, Exploration, Artisanry, Survival and Commerce
   (14 nodes, all server modifiers: XP, mount speed, skill-up chance, repair and vendor prices, reputation, gold).
   Purchase and per-tree respec with server checks; `.legacy tree / buy / respec` player commands until the window exists.
   Homesteading, Companionship and Infamy nodes wait for their modules' hooks (step 5); main-tree combat-stat nodes
   wait for combat-context swapping (step 6).
3. **Client (written, not yet run in game):** Legacy window (main + PvP tabs), micro button, addon-whisper sync.
4. **Theme activity + affinity (written, not yet run):** activity hooks for every branch but Homesteading, Branch and
   PvP Affinity, a fourth tier-II talent plus tier III and a capstone for Warfare, Exploration, Artisanry and Commerce
   (capstones add `legacy_xp_pct`, Commerce's adds gold), Affinity in the window, and the window at character select.
5. **Cross-module credit (written, not yet run):** housing and Battlemon credit Homesteading and Companionship; tiers
   I–IV for Survival, Homesteading, Companionship and Infamy (49 talents). New effect keys: `env_damage_pct` (falls,
   lava, slime, drowning, fatigue), `survival_skill_chance` (cooking, first aid), `room_discount_pct` (rooms,
   upgrades), `decor_discount_pct`, `plot_discount_pct`, `upkeep_discount_pct` (offline-safe via `ModAccount`),
   `battlemon_xp_pct`, `battlemon_catch_pct`, `pickpocket_gold_pct`, `rep_loss_pct`. Housing shows full prices and
   charges the discounted one. Still waiting: player pickpocketing and bounties (in core `WorldPvp*`, need a hook),
   Survival's camping and sickness (systems not built), CRIME.md heat.
6. **PvP tree + combat contexts (written, not yet run):** three sets of totals per account — always-on, `pve_combat`
   main-tree talents, and the PvP tree. `LegacyMgr::Context` picks the live set: Off in battlegrounds, arenas and
   duels; PvP in Wilderness, PvP-flagged or FFA; otherwise PvE. `Mod()` asks on every call, so nothing is swapped;
   a once-a-second watcher only refreshes run speed and tells the window (`CX\t0|1|2`, a badge in the header).
   PvE combat talents (107, 407, 707: damage, damage taken, healing) count only against creatures; the PvP tree
   (Vanguard, Bulwark, Skirmish, Bloodprice; 1101–1406) only against players and their pets. Keys:
   `pve_damage_pct`, `pve_damage_taken_pct`, `pve_healing_pct`, `pvp_damage_pct`, `pvp_damage_taken_pct`,
   `pvp_healing_pct`, `pvp_speed_pct`, `pvp_mount_speed_pct`, `pvp_affinity_pct`, `pvp_kill_heal_pct`.
   PvP respec already ran per tree (phase 3).
7. **Launch backfill (written, not yet run):** `LegacyMgr::Backfill`, on the first login of an account's character
   after it loads: `Legacy.BackfillPct` (35, max 50, 0 = off) of the XP share of every character's levels, the level
   milestones, and the theme XP for explored areas (5 each), flight paths (10) and profession / secondary skill points
   (2), all times `ThemeXpPerAffinity`. No Affinity. Milestone kind 6 is written before the grant, so a crash loses it
   rather than paying twice. The window shows a "YOUR LEGACY REMEMBERS" banner (`BF\t<xp>`). Achievements are not
   counted (no achievement credit exists to price them).

## Open questions

None right now. Talent numbers and PvP branch contents are placeholders for the tuning pass.
