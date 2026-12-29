# Battlemon

One AzerothCore module containing the Pokemon collection and battle engine, overworld encounters,
classic battle UI support, world pet battles, human duels, Playerbot duels and the optional sidecar API.
The active 3D catalog includes all 980 converted Extras. Both client addons live under `addon/`.

## Installation and upgrades

Keep only `modules/mod-battlemon` for Battlemon server code. The former `mod-battlemon-overworld`
and `mod-battlemon-battles` directories have been merged into this module and must not remain enabled
from an older checkout. Commit the moved/new files **and** old-path deletions together. Retain
`mod-playerbots` for bot integration. Build remotely using your normal process; CMake must regenerate
its module/source list after the directory changes. No local configure/build was performed.

See [3D deployment](3D-DEPLOYMENT.md) for the catalog SQL and paired eDBC installer. Module SQL keeps
its original filenames and contents, so previously applied module migrations are still recognized.
Do not reimport base SQL just because the files moved. No consolidation-specific SQL is needed.

## Configuration

All **56 existing options**, their names and defaults remain available. The single module registers
all three original config filenames, so existing server settings require no rename or merge:

| File in the server's modules config directory | Options |
| --- | --- |
| `mod_battlemon.conf` | `Battlemon.*`: enable, starters, captures, encounters, rewards, revival, sidecar |
| `mod_battlemon_overworld.conf` | `BattlemonOverworld.*`: enable, critter morphing, rerolls, scale, hover, nudges |
| `mod_battlemon_battles.conf` | `BattlemonBattles.*`: enable, classic mode, duels, bot teams, timers, distance, actors, effects |

The matching `.conf.dist` templates are in `conf/`. Keep your existing `.conf` files; templates are
references for missing settings, not replacements for customized values. Disable features through
`BattlemonOverworld.Enable`, `BattlemonBattles.Enable`, `BattlemonBattles.EnableDuels` and
`BattlemonBattles.EnableBotDuels` instead of the retired per-module CMake switches. Disabling the
single `mod-battlemon` module disables the entire server integration.

## Client and tools

- `addon/Battlemon`: collection, moves, bag, classic UI and 3D previews.
- `addon/BattlemonBattles`: world battle HUD, switching/capture menus and duels.
- `tools/install_addon.py`: existing companion installer and packet hook, with backups.
- `tools/install_3d_dbcs.py`: guarded paired eDBC deployment.
- `tools/pixelmon/`: model/texture conversion and validation tools.
- `assets/battle-effects/`: preserved effect assets and delivery evidence.
- [Battle presentation and duel guide](docs/BATTLES.md).
- [Overworld guide](docs/OVERWORLD.md).

## Individual Pokemon

Each `battlemon_owned` row carries IVs, EVs, nature, ability slot and original trainer
(`2026_11_05_00_battlemon_individual.sql`; existing rows keep their exact stats). Stat maths is in
`src/BattlemonStats.h`; check it with `tests/test_stats.cpp`. Wins add the foe species' EV yield (`battlemon_species_ev`, covering all 1025 dex species; custom species such as
MissingNo fall back to 1 EV in their best base stat). Reference data comes from pokeemerald-expansion, Pokemon
Showdown and PKHeX via the importers in `tools/`: `import_ev_yields.py`, `import_learnsets.py` (egg moves; level-up
differences are reported, not applied) and `import_showdown.py` (Gen 9 moves the engine can already express).
Wild, caught and starter Pokemon roll random IVs and nature; trainer/duel teams keep IV 31.

**Size** (`height_scalar`, `weight_scalar`, 0-255, `2026_11_28_02_battlemon_owned_size.sql`): rolled like Scarlet /
Violet (two rolls added, so most are near 128). Height is the species height x 0.8-1.2, and the weight follows it,
+-10% (`BattlemonStats::HeightMul` / `WeightMul`); the weight is what Low Kick, Grass Knot, Heavy Slam, Heat Crash and
Sky Drop use. Models are built 1 yard tall, so with `BattlemonOverworld.TrueScale` a Pokemon is drawn at its height
next to a 1.80 m (5'11") human whose model is `HumanYards` (2.03) tall, kept within `MinMeters`-`MaxMeters` (0.3-6 m):
in the wild, in battle, as a follower (`Battlemon.Follower.Scale` 1, capped at `MaxScale` yards) and at the Breeding
Pen. A wild sprite's size comes from its guid (`BattlemonOverworld::WildSize`), so the battle and the catch keep it.
The Summary shows the Pokemon's own height and weight, with XS / XL / XXS / XXL at the ends.

## Poke Ball items

Talk to a Center attendant and pick "Seal a stored Pokemon in a Poke Ball" to turn a Pokemon that is not in your
party into a real item. Balls can be traded, mailed and auctioned (search the species name); right-clicking one
releases the Pokemon into the user's collection. Item templates are generated per species and shiny state by
`tools/export_ball_items.py` (entries 960000+). The Pokemon stays in `battlemon_owned` with `guid = 0`, linked by
`battlemon_ball_item`; the item and the Pokemon change in one transaction. Orphan-recovery SQL is in
`data/sql/db-characters/base/2026_11_05_01_battlemon_ball_item.sql`. Custom species (id above 1025) have no ball yet.
The icon (Hearthstone's display id) and the "Use:" tooltip (a placeholder spell) are set at the top of the tool.

## Items, berries and the menu shop

The Center attendant also has a gossip shop ("Buy supplies with Battlemon Points (menu)"), so buying works
without the addon: pick a category, pick an item, type a quantity. It sells whatever `battlemon_shop` lists
(balls, medicine, drinks, berries). Oran (10 HP) and Sitrus (a quarter of max HP) berries are now usable.
X items (+2 stage for the Pokemon that is out, one battle) are sold in the Battle items category; the addon's battle
bag lists them (`UI/BattleFrame.lua` `X_ITEMS`, kept in step with the server by `tests/test_xitems_addon.py`) and now
scrolls with the mouse wheel when it holds more than six kinds of item. Check shop data with `python tests/test_shop_sql.py`.

## Following Pokemon

`.battlemon follow` makes your lead Pokemon walk behind you (`.battlemon follow 3` picks party slot 3, `... off`
stops it). It is a cosmetic creature using the Pokemon's overworld template, so it needs the overworld SQL; the
choice persists in `battlemon_follower`. It hides while you ride, fly, are in a battleground or in a Battlemon
battle and returns on its own, including after zoning. Config: `Battlemon.Follower.Enable` / `.Distance`.
It is separate from the Pokemon Trainer profession's Ditto companion, so both can be out at once.
Its name carries a title, "Pikachu" over "<Zach's Follower>". The client caches a creature's name and title by
template entry, so every followed Pokemon (per form; an evolution gets a new one) takes its own template from a pool
of 4096 (`creature_template` 1100000-1104095, claims in `world.battlemon_follower_title`,
`data/sql/db-world/base/2026_11_25_08_battlemon_follower_titles.sql`). Slots are never reused, so no client ever
shows a stale name. When the pool is used up, followers come out untitled and the server log says so. A traded
Pokemon or a renamed owner claims a new slot, so the title always names the current owner.
Size and place: a follower is `Battlemon.Follower.Scale` (default half) of the same Pokemon's wild size, capped at `MaxScale`, and its hover is capped, so a Dragonite does not tower over you or float at head height. It walks at least `Distance` yards away, more for big models (both bodies plus a yard of air), at `Angle` degrees from your facing (default 135, behind and to the left, so a following camera does not put it in front of you). One that ends up standing inside you is put back at its place; changing these options and reloading replaces followers already out.
In the addon, open the Party screen, select any Pokemon you own (it does not need a party slot) and press FOLLOW
(STOP FOLLOW when it is already the follower); the server confirms with `BM	FOLLOW	<id>`. The addon source is not in
this repository: verify the button with `python tests/test_follow_addon.py "<Battlemon addon dir>"`.

## Zone-aware spawns and the admin panel

Wild Pokemon now depend on where you are. Each WoW zone can list the Pokemon types that live there and a level
range (`battlemon_spawn_zone`, seeded for the standard Azeroth, Outland and Northrend zones; add your custom
zones). On top of the zone, every species is weighted by rarity (catch rate) and held back until its natural
level: the real evolution levels, plus a few levels for evolutions by stone, trade or friendship. A species is
picked before a form, so a species with many forms is no more common than one with a single form. Overworld
critters pick by their own zone when they morph. A zone with no row still gets the rarity and level rules.

The knobs live in `battlemon_spawn_setting` and apply immediately: `enable`, `level_mode` (0 follow your lead as
before, 1 roll inside the zone's range, 2 keep your level inside it), `rarity_exponent`, `stage_step`, `leak`
(how likely a type the zone does not list is) and the legendary/starter/normal class weights. Per-species
multipliers (0 bans) go in `battlemon_spawn_species`. Defaults leave levels exactly as they were.

GMs edit all of it on the GM panel's SPAWNS tab: change a knob and press Enter or APPLY ALL, edit the levels and
types of the zone you are standing in and SAVE ZONE, and PREVIEW to see the likeliest spawns there at the resulting
level. Check the maths with `python tests/test_spawns.py` and the seed with `python tests/test_spawn_sql.py`.

### Water spots and extra spots

A world Pokemon standing in water deep enough to swim in (a lake, river or the sea; not lava, slime or a puddle) is
picked from swimmers and amphibians only, and on land fish never appear (`BattlemonWild::AquaticOf`: Water 2 egg group
and Water 3 Water types swim, with lists for the crabs and fossils that walk and the Water 1 swimmers; Water types and
Water 1 / 3 go both ways; `tests/test_wild.py`). A water spot whose zone has no swimmer at its level takes one from
anywhere. In water nothing hovers, and a battle there stands on the surface (`ShowSceneN`).

`tools/gen_wild_spawns.py --maps <dir>` writes `data/sql/db-world/base/2026_11_28_00_battlemon_wild_spots.sql` from
the server's terrain tiles (`tools/maptiles.py` reads the `.map` files; the docstring has the copy command). In every
spawn-rule zone, densities in spots per million square yards (Elwynn has about 110 critters; `--land`, `--water`,
`--deep` change them):
- land: dry, walkable ground up to 150, counting the critters already there;
- water: 2 yards under the surface (as far up as the core lets a swimmer go), within about 30 yards of the shore (the search reaches into the next tile), 150;
- deep: under the surface (half the depth, at most 4 yards down), up to about 125 yards out, 40;
- anchor: one beside every creature that stands underwater (murlocs, naga, sharks).

Spots keep 20-35 yards apart, 80 yards from towns, and clear of critters and trainers. Every spot wanders (5 yards
on land, 6 in water); water spots get a `creature_movement_override` row with `Ground` 0, so the random movement never
picks a dry point and they never leave the water. Two Esteria core edits keep swimmers level: random movement
(`RandomMovementGenerator.cpp`) keeps them at their spawn depth (upstream rises 0-3 yards each move), and a swimming
creature's path is sent as flying (`MoveSplineInit.cpp`), or the client pulls it down mid-path and it snaps back. They are critter template 60002
(`WildSpotEntry`, guids 9810000-9899999) and morph like any critter; a land spot steps up onto a rock or bridge the
terrain data does not know. The current run: 30,050 spots (23,109 land, 3,186 water, 1,198 deep, 2,557 anchor;
`tests/test_wild_spots_sql.py`; `--report` prints every zone). Re-run it after changing `battlemon_spawn_zone`.

## Trainers, gyms and badges

Eight gyms, each with an Alliance and a Horde leader in a town of the right level range. Every NPC wears a WoW model
(the display of a dressed NPC of a playable race); no Pokémon-franchise characters are used.

| Gym | Type | Badge (level cap after) | Alliance | Horde |
| --- | --- | --- | --- | --- |
| 1 | Normal | Hearthstone (25) | Marshal Corwin Hale, Goldshire | Brakka the Unbroken, Razor Hill |
| 2 | Grass | Verdant (33) | Sylvara Moonbrook, Darnassus | Hama Mistwalker, Thunder Bluff |
| 3 | Electric | Dynamo (40) | Fizzwick Sparkcog, Ironforge | Far Seer Drakka Stormhowl, Orgrimmar |
| 4 | Water | Tidecaller (48) | Captain Maren Saltreef, Menethil Harbor | Zan'jira Wavebinder, Grom'gol |
| 5 | Fire | Blackrock (56) | Thane Borin Emberforge, Morgan's Vigil | Warcaller Krazz Blazefist, Kargath |
| 6 | Ghost | Shroud (64) | Inquisitor Morwen Blackmoore, Darkshire | Apothecary Ilsa Graves, Undercity |
| 7 | Psychic | Astral (74) | Anchorite Talen, The Exodar | Magistrix Aelinore Dawnspire, Silvermoon |
| 8 | Dragon | Wyrmrest (100) | Lord Commander Aldric Frostmane, Valiance Keep | Wyrmcaller Tahu Thunderhoof, Warsong Hold |

- **Badges** are earned in order, and either faction's leader of a gym gives the same badge. With no badge a
  trainer's Pokémon may reach level 20. Each badge raises that cap, and a Pokémon above it can't battle or gain EXP
  (`Battlemon.Badges.LevelCap`, live-tunable).
- **Gym battles are singles only**: the double-battle option is hidden for gym leaders, and the server refuses one.
- **Gym leaders** field an authored team at authored levels, the same for every challenger. Their Pokémon have
  perfect IVs, focused EVs, a helpful nature, a type booster on the ace, and four moves picked from level-up and tutor
  moves (both STABs, a coverage move, then a setup or status move). A first win pays 150 points × the gym number;
  a rematch pays 25 × the gym number.
- **Roaming trainers** (382, entries 952000+) stand at graveyards (each graveyard once), beside inn stable masters
  and out in the wild across Eastern Kingdoms, Kalimdor, Outland and Northrend, never within 40 yards of another
  trainer. Each has its own name (in its model's race) and a model no other trainer wears; at a graveyard it favours
  the types its zone lists, elsewhere one of 10 archetypes. Its team comes from the
  zone at the top of the zone's level range plus up to two: 2 Pokémon below level 15, up to 6 from level 55.
  A beaten roaming trainer waits `Battlemon.Trainers.RematchMinutes` (default 60) before a rematch.
- **The AI**: trainer bots weigh real attacking and defending stats, take knockouts (using priority moves to land
  them), set up while healthy, and status a healthy target. Gym leaders also switch out of a matchup they can't win.
- **Rewards**: trainer wins give EXP at the mainline 1.5× to every Pokémon still standing (level-up moves and
  evolution offers follow), plus Battlemon Points.
- **Battlemon Stewards** (heal, shop, party, Day Care) stand beside every gym leader.

### The Battlemon League

The Elite Four and the Champion hold the Argent Tournament Grounds in Icecrown, neutral to both factions. They're a
circuit of the pavilions, with a Battlemon Steward at each end:

| Stage | Opponent | Type | Levels |
| --- | --- | --- | --- |
| 1 | Frostwarden Kaelira (Ebon Blade pavilion) | Ice | 74-77 |
| 2 | Deathlord Varimar Coldheart (Alliance tents) | Dark | 75-78 |
| 3 | Thane Brannoc Ironjaw (Horde tents) | Steel | 76-79 |
| 4 | Crusader Aldren Brightblade (Argent quartermaster) | Fighting | 77-80 |
| 5 | Grand Champion Sorrelia Brightwind (beside Eadric the Pure) | Mixed, every Pokémon holds an item | 80-84 |

- **Entry**: all eight badges. Talking to the first Elite starts a run.
- **Order**: the stages are fought in order, singles only, within two hours.
- **No rest**: damage and fainting carry from one battle to the next; PP is restored (`Battlemon.League.CarryDamage`).
- **Losing** any battle ends the run; you begin again with the first Elite.
- **Champion**: beating the Champion records a Hall of Fame entry (`characters.battlemon_hall_of_fame`), counts the
  title in `battlemon_league`, gives a Master Ball the first time and announces it server-wide. Home shows the
  League progress and the Champion title.
- **Rewards**: first wins pay 400 points per Elite and 5,000 for the Champion; rematches pay 80 and 1,000.

### Rival, obedience, trainer EVs

- **Rival**: Elise Hartwell (Alliance) or Jin'zo Swiftspear (Horde) is summoned beside you for five minutes after each
  new badge. They only battle you, with a team for your badge count that grows with it (Glaceon or Tyranitar
  lines). Each team fights just below the next gym's ace. The GM panel's SUMMON RIVAL calls them for testing.
- **Obedience** (`Battlemon.Badges.Obedience`, on by default): a Pokémon above the badge cap still battles, but it
  obeys only when random(0..255) × (level + cap) / 256 is below the cap, as in the main games. Otherwise it is "loafing
  around" or "won't obey". With the option off it can't battle at all, as before. Either way it gains no EXP above
  the cap.
- **EVs**: trainer, gym, League and rival wins now give EVs to every Pokémon still standing, with Macho Brace, Power
  items and Pokérus applied as in wild battles.

Home shows the badge case and the current cap; the GM panel's PLAYERS tab grants, takes or clears badges.
Regenerate the world with `python tools/gen_trainers.py [--report]` (it reads anchor NPCs and graveyards from
housing_dev_world). It writes `data/sql/db-world/base/2026_11_25_07_battlemon_trainers.sql`; the characters tables
are in `data/sql/db-characters/base/2026_11_25_02_battlemon_badges.sql`. Check the data with
`python tests/test_trainers_sql.py`.

## Switching Battlemon off

Options > Battlemon ON/OFF hides everything Battlemon for that player only: Pokemon, followers, trainers and Centers,
the housing furniture, windows, sounds and chat. Nothing changes on the server. The client does the hiding
(`EsteriaBattlemon_SetOff`, wowdecomp `HiddenObjects.h`: add new creature or furniture entries there), and the add-on
drops system lines that carry `BATTLEMON_CHAT_TAG`, so every new `SendSysMessage` needs it. `/bm` reopens the page.

## GM panel

GM accounts (security 2 or higher) get a GM PANEL row on the addon rail and `/bm admin`. Nobody else sees either:
the server tells the client about GM rights after `HELLO` (`BM\tGM\t<level>`), and it checks every `ADMIN` request
itself. A player's request gets no answer, and the server log notes the attempt. Pocketmon sessions are refused.
The tabs:

- **TUNING**: about 50 `.conf` options (economy, catching, shinies, Pokérus, breeding, followers, trading, overworld
  spawns, duels), each changeable live. A change is saved in `world.battlemon_admin_option` and applied by re-running
  that subsystem's loader (`BattlemonTuning::Option` layers the override on the `.conf`), so it survives restarts and
  `.reload config`. RESET returns an option to its `.conf` value. The whitelist and ranges are in `KNOBS` in
  `src/BattlemonAdmin.cpp`; startup-only options (ports, actor entries) are left out.
- **SPAWNS**: the zone-aware spawn knobs, this zone's rule and the preview described above.
- **PLAYERS**: look up an online trainer by name, ME or TARGET. You can heal all their Pokémon, make FIGHT ready,
  end a stuck wild battle, give or take points and items, give a Pokémon (name, Dex number or `#formId`, level,
  shiny; it goes into the first free party slot), or set the whole party's level.
- **WORLD**: who is online and fighting, a test encounter for yourself, a server-wide announcement, shop prices
  (0 takes an item off the shelf), and a catalog reload (administrators only).
- **LOG**: the last 15 GM changes from `world.battlemon_admin_log`. Every change is also logged under
  `module.battlemon.admin`.

The tables come from `data/sql/db-world/base/2026_11_25_06_battlemon_admin.sql`. Test the panel with
`python tests/test_admin_addon.py "<Battlemon addon dir>"`.

## TMs and HMs

The 106 machine items (TM01-TM100, HM01-HM06) teach the moves in `src/BattlemonTms.h`: TM01-TM92 follow the
Generation 4 list, TM93-TM100 are Wild Charge, Scald, Snarl, Volt Switch, Dazzling Gleam, Bulldoze, Low Sweep and Nasty
Plot, and the HMs are Cut, Fly, Surf, Strength, Defog and Rock Smash. `tools/gen_tm_items.py` writes
`2026_11_25_10_battlemon_tms.sql`, which names every machine after its move ("TM26 Earthquake"), gives it the move's
description and sells it (TMs 400 / 600 points, HMs 300). Use one from the Bag on a Pokemon whose level-up or tutor pool has
the move: it is marked taught (free in the move manager from then on) and offered through the learn prompt. Machines are
never used up. After changing the table, refresh the addon's `Data/csv/items.csv` and run `tools/export_addon_data.py`.

## Storage: nicknames and boxes

The Party page has a search field (name, nickname, species, type or held item), a box browser on the COLLECTION title
(`< ALL BOXES >`, eight boxes; right-click the name to rename a box), NICKNAME (12 characters; empty clears it) and TO BOX
(stores the selected Pokemon in the box being viewed). Rows show the box (`B2`) and Pokerus (`PKRS` while infected, a
smiley once cured), and the party cards show Pokerus too. Nicknames are the battle name as well. The server cleans names
(letters, digits, spaces and a few marks, no `|` codes). Columns `nickname` and `box` on `battlemon_owned`, box names in
`battlemon_box` (`db-characters/base/2026_11_25_05_battlemon_storage.sql`, needed before the build runs). The addon test:
`python tests/test_storage_addon.py "<Battlemon addon dir>"`.

## Move learning

Level-ups follow mainline. With fewer than four moves a Pokemon simply learns the new move; with four it queues an
offer (`battlemon_learn_offer`) and, once the battle screen closes (or at login, or when the Party screen opens),
the addon asks "Bulbasaur wants to learn Vine Whip! Forget which move?" with the four moves, their stats, and a
"Don't learn" button. The server answers only for offers it queued, only outside a battle, and only for your own
Pokemon. Closing the window leaves the offer waiting; a declined move can still be relearned for free from the move
manager, as before. Regional forms use their own level-up list. Slot logic: `python tests/test_moveslots.py`; the
prompt: `python tests/test_learn_addon.py "<Battlemon addon dir>"`.

## Trading Pokemon

Two online trainers swap Pokemon one for one: `/bm trade <player>` (or target a player and press TRADE on the Party
screen). The other side gets an invite, both put a Pokemon up (any they own, party or box), and both must confirm.
Changing an offer cancels both confirmations. The server re-checks everything at the last click and then changes both
owners in one all-or-nothing statement; the newcomer takes the traded Pokemon's party slot, a trainer can never give
away their last Pokemon, a gift is allowed when one side offers nothing, and the original trainer (`ot_guid`) is kept.
Completed trades are logged in `battlemon_trade_log`. Options: `Battlemon.Trade.Enable`, `.Remote` (1 = from
anywhere, 0 = within `.Distance` yards). Sealed Poke Balls remain the way to use WoW's own trade, mail and auction
house. Rules: `python tests/test_traderules.py`; the window: `python tests/test_trade_addon.py "<Battlemon addon dir>"`.

**Wonder Trade** (`/bm wonder`, or TRADE with nobody targeted): put one Pokemon up and get a random one back. Two
trainers wonder-trading at the same time swap with each other; a trainer nobody pairs with within
`Battlemon.Trade.WonderWait` seconds (checked every 15 s) gets one from the server's reserve stash
(`battlemon_wonder_stash`, `data/sql/db-characters/base/2026_11_26_03_battlemon_wonder_trade.sql`) and theirs goes in.
Stash Pokemon are ordinary `battlemon_owned` rows at guid 0, so OT, met data, IVs and moves travel with them; nobody is
ever handed back a Pokemon they put in. The worldserver seeds an empty stash once with `Battlemon.Trade.WonderSeed`
Pokemon (default 200, levels 5-60, spread across the Dex, no legendaries or mythicals). Same eligibility as a normal
trade (yours, out of battle, never your last); logged in `battlemon_trade_log` with `guid_b` 0 for the stash.
`Battlemon.Trade.Wonder` turns it off. Window test: `python tests/test_wonder_addon.py "<Battlemon addon dir>"`.

## Breeding and the Day Care

Talk to a Center attendant and choose "Visit the Pokemon Day Care". Leave up to two Pokemon from your box (they sit
out of your collection while there) and come back later: pick "Check on my Pokemon and eggs". Compatibility follows
the mainline games: a shared egg group and opposite genders, or a Ditto with anything that can breed; babies and
legendaries ("Undiscovered") never breed, and a genderless Pokemon needs a Ditto. Once per
`Battlemon.Breeding.EggIntervalSeconds` of waiting, a compatible pair rolls for an egg (70% same species from
different trainers, 50% for either different species or same-trainer same species, 20% different species from the same trainer),
and you can hold `MaxEggs`. The baby is the first stage of the mother's line (the non-Ditto parent's with a Ditto),
rolled when the egg is made: 3 IVs from the parents, a random nature, the mother's ability slot usually, its own
level-1 moves plus egg moves a parent knows and level-up/TM moves both parents know, shiny at the normal spawn
chance. An egg hatches after its species' hatch cycles (`HatchSecondsPer256Steps` seconds each) and hatching is on
demand from the same menu, so eggs also hatch while you are logged out. Menu only: no addon changes. Rules:
`python tests/test_breedingrules.py`; the data they rely on: `python tests/test_breeding_data.py`.

**Breeding Pen** (housing decor 40400 "Breeding Pen", Collections; `src/BattlemonPen.cpp`,
`2026_11_28_03_battlemon_pen.sql`, `db-world/updates/rev_20261128040000000_battlemon_breeding_pen.sql`). World SQL that
uses the housing catalog belongs in `db-world/updates`: files in `base` run before the housing tables exist. Place it in your house and use it: leave two stored Pokemon, take them
back, collect eggs, or ask how they are doing. The same compatibility rules apply; a compatible pair leaves an egg
every `Battlemon.Breeding.PenMinHours`-`PenMaxHours` (1-6) hours, set by the baby's egg cycles (Magikarp quickest,
Dratini and longer slowest) and how well they get along (`BattlemonBreedingRules::PenIntervalSeconds`), and up to
`PenMaxEggs` (3) wait at the pen, also while you are offline, until collected (you can still only carry `MaxEggs`).
Taking a parent back collects the waiting eggs first. The pair walks about the pen while you use it. The pen belongs to
the character: every Breeding Pen they use shows the same pair.

## Held items

Each Pokemon can hold one item (Party screen -> ITEM). The picker lists the holdable items in your bag; giving one takes
it from the bag and returns whatever was held, and TAKE ITEM BACK returns it. Nothing changes during a battle. Effects,
all from `src/BattlemonHeldItems.h`: type-boosting items (Charcoal, Mystic Water, ... Silk Scarf) +20% for their type;
Choice Band/Specs/Scarf (+50% physical / special / speed) lock the holder into the first move it uses until it leaves
the field (wild fights and duels both enforce it); Life Orb +30% damage at 10% max HP per attack; Muscle Band and Wise
Glasses +10%; Expert Belt +20% on super effective hits; Focus Sash survives one knockout from full HP and is used up;
Leftovers (+1/16 HP a round) and Black Sludge (the same for Poison types, otherwise -1/8); Oran and Sitrus Berries eaten at
half HP, the status berries and Lum Berry eaten when the status lands (a berry or sash that is used is gone for good);
Lucky Egg +50% experience; Everstone passes its holder's nature to an egg and Destiny Knot makes it inherit five IVs. All are sold in the
Center menu's "Held items" category.

Since 2026-11-25 (deployed to Housing Dev, not played yet) the table also has the type-resist berries (Occa ... Chilan:
half damage from one super-effective hit of their type), the pinch berries (Liechi, Ganlon, Petaya, Apicot, Salac, Lansat,
Starf at a quarter HP), the Figy family (a third of max HP at a quarter), Persim (confusion; Lum now cures it too), the 17
Plates (+20% to their type and Judgment's type), the Memories and Drives (Multi-Attack / Techno Blast type), the Amulet Coin
(double points from a win) and the battle items whose effects live in the engine (`Kind::Battle`): Air Balloon, Flame and
Toxic Orbs, Rocky Helmet, White and Mental Herbs, Power Herb, Bright Powder, Wide and Zoom Lens, Metronome, Shell Bell, Big
Root, Light Clay, the four weather rocks, Grip Claw, Binding Band, Red Card, Eject Button, Weakness Policy, Heavy-Duty Boots,
Safety Goggles, Protective Pads, Sticky Barb, Iron Ball, Lagging Tail, Full Incense, Lucky Punch, Leek, Throat Spray,
Blunder Policy, Room Service, Adrenaline Orb, plus Leppa Berry, Shed Shell and Smoke Ball (sold last round but not
holdable until now). Embargo, Klutz and Magic Room switch an item off (`BmHeld`). Gluttony, Ripen, Cheek Pouch, Unnerve,
Harvest and Cud Chew act on berries. All of them are in the shop (`2026_11_25_11_battlemon_shop_held.sql`). Pickup (10% per
win, level-banded list) and Honey Gather put items in the bag after a win. Rules: `python tests/test_helditems.py`; the catalog and shop:
`python tests/test_helditems_data.py ["<Battlemon addon dir>"]`; the picker: `python tests/test_item_addon.py "<addon dir>"`.

## The Pokémon summary and the Esteria look

`STATS` on the Party screen (and the SUMMARY row of the rail) opens one Pokémon's summary: a portrait you can drag to
turn, name, level, gender, types, HP and experience bars, and three pages. INFO: Pokédex number and category, original
trainer, nature with what it raises and lowers, the ability with its description, the held item, size, egg groups and
the Pokédex entry. STATS: the six computed stats (the numbers battles use), base stats as bars, IVs out of 31, EVs out
of 252, totals and an overall-potential line. MOVES: each known move with its type, category, power, accuracy, PP and
description. The arrows move through your collection; ITEM and FOLLOW work from here too. The server answers an
`INFO <id>` request (own Pokémon only) with `INFO` and `INFOSTAT` messages.

The window now follows the Esteria house style (the palette and flat solid/border helpers of the Incarnations and
Classless screens, copied into `Core/Style.lua` so the addon needs no other addon): ink panels with 1px dim-gold
edges, flat buttons whose border lights on hover, a left rail of pages with a gold bar on the open one, and a short fade
between pages. Every page picks up the window and button look from the shared helpers; the pages themselves
(Home, Party, Teams, Moves, Pokédex, Bag, Shop, the battle scene) are laid out as before and are the next to rebuild.

## Legendary raids

Every `Battlemon.Raid.EveryMinutes` a legendary or mythical (any of them, random) takes over one generated wild spot
(entry 60002) in a zone whose spawn rule lists one of its types, at `Battlemon.Raid.Scale` times its size, for
`Battlemon.Raid.Minutes`; the server is told where, and players in that zone get a red tower on their map and
minimap (it shares the one gossip marker with the DexNav flag). GMs: `.battlemon raid start [name]` (the spot nearest them),
`.battlemon raid stop`, `.battlemon raid`.

Clicking it opens a lobby (a WoW group within 40 yards joins together) where each trainer picks which party Pokemon
to bring (level `MinLevel`+) and presses Ready; it starts when all are ready or after `LobbySeconds`, NPC partners
taking empty places. It is one battle, drawn as one scene the four share (the raiders in a line before the boss on its
spot): each trainer's pick against a boss at
`Level` with perfect IVs and `HpMultiplier` times its HP; no single hit takes more than a normal Pokemon's full HP
(OHKO moves and Super Fang do not end it). Moves only, no switching, bag or running; the boss's spread moves are one
action that hits all four; it acts
twice a round below half HP and flares its aura once at half HP (raised stats wiped, its status cured, +1 Def / Sp.
Def). At 60% and 30% HP it raises a Scarlet / Violet style shield of `ShieldPoints`: hits do
`ShieldDamagePercent` of their damage and break a point (two if super effective); breaking it costs the boss
`ShieldBreakPercent` of its HP and stuns it for the rest of the round. A fainted Pokemon sits out a round and comes back at full HP; `Faints` of those or `Seconds` of battle and the
raid is lost. A win gives each trainer EXP and EVs for the lead, 1-6 Poke Balls by their share of the damage and that
many throws at `CatchPercent` times the ball's bonus (Master Ball sure) at a copy with three perfect IVs; once per
character per legendary.

Code: `src/BattlemonRaid.cpp` (the world boss, the reward), `src/BattlemonRaidBattle.cpp` (the battle: it re-binds
the double-battle engine's four slots per action), `src/BattlemonRaidRules.h` (`tests/test_raidrules.py`). Protocol:
lobby `RAIDLOBBY <boss> <seconds> <trainers> <ready> <min level> <you ready>` (or `CLOSE`), `RAIDTEAM <slot> <name>
<level> <hp> <maxhp> <chosen> <allowed>`, answered by `RAIDPICK <slot>` / `RAIDREADY`; then `START DUEL <boss> RAID`,
the singles lines plus `RAID <seconds> <faints left> <faints max> <shield> <shield max>` and
`RALLY <seat> <trainer> <pokemon> <level> <hp> <maxhp> <recovering> <you>`. Spread moves use the engine's raid waves
(`BmCtx::waveCount` / `bindWave`).

## Addon source and checks

The Battlemon addon's Lua source (`addon/Battlemon/Core`, `UI`, `Battlemon.lua`, `Battlemon.toc`) is kept in this
repository; the generated `Data/*.lua` tables, models and music stay in the 3d-version package. Edit here, then push to
the package with `python tools/sync_addon.py <package root> --to-package` (it copies into both package copies and
refreshes their manifest hashes), or pull a package edit back with `--from-package`.
`python tests/test_addon_copies.py <package root>` fails if the three copies drift apart.
The addon tests need the generated `Data/` that only the package has, so build a testable copy first:
`python tools/sync_addon.py --stage <package root> <scratch dir>`, then pass that directory to the `test_*_addon.py`
scripts and `tools/smoke_ui.py`. `python tools/sync_addon.py --install <client>/Interface/AddOns/Battlemon` copies the
repo's source into a client, keeping what it replaces in a timestamped backup beside it.

Everything that can be checked without a build is: the pure rules are compiled and run on their own (`test_*.py` that
wrap `test_*.cpp`), the addon is run in Lua 5.1 against the UI mocks, and `python tests/test_sql_in_mysql.py` starts a
throwaway container from the local `mysql:8.4` image, applies every module SQL file twice to fresh schemas and runs
each SQL statement found in `src/*.cpp` against them, which catches wrong table and column names in the C++.

## Completing the move catalog

`python tools/import_moves_complete.py "<pokemon-showdown checkout>" <file of catalog move names>` writes
`2026_11_26_00_battlemon_moves_complete.sql` (new moves with their engine function codes, Gen 9 fixes) and
`2026_11_26_01_battlemon_learnsets_new_moves.sql` (level-up, TM / tutor, egg and regional-form learners). The name list
is `SELECT internal_name FROM battlemon_moves` from the catalog before the import; every new move must have an entry in
the tool's `EFFECTS` table, or it stops. Then run `python tools/refresh_addon_catalog.py "<Battlemon addon dir>"` so the
client knows the new moves.

## Layout check

`python tools/layout_check.py "<Battlemon addon dir>"` opens every page (and the Summary pages, the GM panel tabs, the
battle and the prompts) with sample data, resolves each widget's real position and reports OVERLAP (controls or texts
covering each other), CRAMPED (different controls under 2 px apart), CROSSES (a divider through a control or text),
OUTSIDE (sticking out of its window) and TRUNC (text longer than its box). Text width is estimated at 0.5 em per
character (the client font measures about 0.48). It cannot see whether a 3D model rendered; that needs the game.

## Battlemon items in the WoW world

Every catalog item is also a WoW item (`data/sql/db-world/base/2026_11_26_04_battlemon_wow_items.sql`, built from
`battlemon_items` and `battlemon_species`, so re-run it after catalog changes):

- **Bag items** are 965000 + `battlemon_items.id`, stack to 999, and sit in the auction house category of their pocket.
  The Bag's TAKE OUT 1 / TAKE ALL (`BAGOUT item,count`) turns Battlemon bag items into them; right-clicking one
  (`item_battlemon_bag`) or FROM WOW BAGS (`BAGIN`) puts them back, up to `Battlemon.BagMaxStack`. Battles, the shop
  and the Party screen only ever use the Battlemon bag.
- **Sealed Pokemon** (Party > MORE > BALL UP, `SEAL id`, or the Center's storage menu) become one item per ball, species
  and shiny state: 4935000 + ((ball item id - 405) * 2 + shiny) * 1100 + species id (the dev client refuses added
  item rows above 5000000), named "Ultra Ball: Charizard". The ball
  is the one it was caught in (`battlemon_owned.ball`). Each item instance is one Pokemon (`battlemon_ball_item`), so
  identical-looking balls never stack. BALL UP tags the item with permanent enchant 1000000000 + the Pokemon's id
  (`BattlemonBall::TagEnchant`), which travels in every item link, so any tooltip of it (bags, bank, trade, mail,
  auction house, chat links) asks `MONINFO id` and shows the Pokemon's stats, IVs, EVs, moves, nature, ability, held
  item, OT and origin (`BM MON1-3`; only Pokemon sealed in a ball answer). Right-click to take it back.
- Both use spell 18282 ("Dummy Spell", no tooltip text) only so the client allows right-click; the item scripts
  claim the click.
- **Icons** are the Pixelmon item textures (`tools/match_item_icons.py` picks one per item, by name plus a short alias
  list; all 702 match). The client reads a bag icon from its own Item.dbc and ItemDisplayInfo.dbc, so
  `tools/stage_item_icons.py stage` clones the registry overlay (`RetailCasc.ini` `tables=`), adds display 965000 +
  item id (icon `BM_<INTERNAL>`) and an Item.dbc row for every Battlemon WoW item, and builds
  `Patch-ZZZ...ZBattlemonIcons.MPQ` with the icons and the held-item badge; `install` (WoW closed) puts both in. Run
  both again after catalog changes. The addon uses the same files for the Bag list and the held-item badge.

**Original trainer and origin** (`characters` SQL `2026_11_26_01_battlemon_origin`): `battlemon_owned` keeps the ball,
the OT's name when met (`ot_name`, kept through renames and trades), `met_how` (1 caught, 2 hatched, 3 starter, 4 GM),
`met_level`, `met_at` and `met_zone`. The Summary's INFO page shows them (`BM ORIGIN`).

## Wild rules from the games

`tools/gen_wild_data.py <PokeAPI csv dir>` writes `data/sql/db-world/base/2026_11_26_05_battlemon_species_wild.sql`
from PokeAPI's data (github.com/PokeAPI/pokeapi, `data/v2/csv`): per species its morning / day / night mask (Gen 2 and
Gen 4 games), the Sword/Shield weathers it is seen in, what it holds in the wild (newest game, with odds) and whether it
is legendary or mythical. `BattlemonSpawns` applies them in wild picks (`PickWildForm(zone, level, map)`; trainer
teams pass `wildRules = false`): out of its times a species is absent, in a matching zone weather it is
`weather_boost` times likelier. Wild battles roll the held item (`RollHeldItem`), and a catch keeps it.

Mass outbreaks run on a clock (`BattlemonSpawns::Update`, from the world script every 15 s): spawn settings
`outbreak_every`, `outbreak_minutes`, `outbreak_share`, `outbreak_shiny_rolls`, all live in the GM panel; GMs use
`.battlemon outbreak <species> | stop`. Shiny odds count in rolls (`RollShinyRolls`): +5 for a Masuda Method egg
(parents with different OTs), +2 with the Shiny Charm, plus the outbreak's rolls. The Shiny Charm comes with the catch
or hatch that completes the Pokedex (`DexProgress`: every species that spawns, legendaries and mythicals aside).

## Achievements, quests and walking

`tools/gen_progress.py` holds the achievement list and the quest catalogue and writes `src/BattlemonProgress.h` and
world SQL `2026_11_26_06_battlemon_progress.sql`: the achievements (`achievement_dbc`, category 15300), invisible
quest-credit creatures (967001-967030), the quests (96000-96036) with their pools, and the givers (Center Attendant
900598, Stewards 951201 / 951202, now quest givers; the Center script adds the quest list to its gossip and pays the
Battlemon Points in `OnQuestReward`). The server credits quests with `QuestCredit` (`KilledMonsterCredit`) on catches
(`CatchCredit`: any, type, night, outbreak), wild wins, trainer wins, hatches, evolutions, duels won against players
and every 100 yards walked with a follower, and completes achievements in `CheckAchievements`.
`tools/stage_achievements.py stage|install` gives the client the rows (Achievement.dbc / Achievement_Category.dbc in
their own archive, SpellIcon rows in the registry overlay).

Walking (`WalkTick`, every player update): yards moved per second (at most 40, never on a flight path) count eggs
down (`battlemon_egg.steps_left`, the species' steps from the games times `HatchTimePercent`, one step per
`Battlemon.Breeding.YardsPerStep`, double with Flame Body / Magma Armor / Steam Engine in the party; done eggs hatch
on their own) and give the follower friendship every `Battlemon.WalkFriendshipYards`.

## Mega Evolution

A Pokemon holding its own Mega Stone Mega Evolves at the start of the first round it attacks, once per trainer per
battle (wild battles, trainers, duels, singles and doubles; the trainer bots too). Rayquaza needs Dragon Ascent instead
of a stone. For the rest of the battle, switching included, it has the Mega form's types, base stats and ability, and
its battle model becomes the Mega form's; the ability fires as on a switch-in (Mega Charizard Y's Drought). Nothing is
saved: after the battle it is its normal form again. `src/BattlemonMega.h` holds the 48 Megas the catalog has forms
for, generated by `python tools/gen_mega.py <showdown checkout>`; the 47 stones are sold for 500 points
(`2026_11_26_03_battlemon_shop_mega.sql`). Mega forms (and the "(Mega, ...)" skins) never spawn in the world, are
never a random team member and are never an evolution result.
Outside battle, Party > MORE > MEGA LOOK lets a follower show its Mega form (the held stone's Mega, else the species'
first; regional forms have none). The choice is per Pokemon in `characters.battlemon_follow_mega`
(`db-characters/base/2026_11_26_00_battlemon_follow_mega.sql`, needed before the build runs) and changes a follower
that is out at once.

## Battle fuzzer

`.bmb simulate [count=200] [singles|doubles] [level=50]` (administrators, also from the console) runs bot-vs-bot battles
through the real duel code (`BattlemonBattles`: turn order, switching, forced replacements, doubles targeting). Each
team gets random forms, ability slots, four random moves from the whole catalog and, half the time, a random held item
(`BattlemonMgr::BuildFuzzTeam`). After every step it checks HP, stat stages and PP stay in bounds, and it flags a battle
where no side can act or that runs past 1000 steps. The chat gets a summary; every battle's teams (logged before it
starts, so a crash points at the culprit) and each problem's last log lines go to `Server.log` as "Battlemon fuzz".
Realms without a console can set `BattlemonBattles.FuzzOnStartup = <count>` to run singles and doubles once at boot.
`BattlemonBattles.FuzzVerbose = 1` also logs every battle line ("Battlemon fuzz log"), to count which effects fired.
`docker logs` can drop lines during a run; read `Server.log`.

## Verification

Run `python tests/test_module_layout.py`, `python tools/test_3d_catalog.py` and
`python tests/test_addon.py addon/Battlemon`. Installer regression tests are under `tests/`. The real-MySQL migration regression is
`tests/test_3d_migration_mysql.py`; it requires a MySQL client/connection file and creates only
disposable test databases. It covers full migration, partial-failure retry, collision/schema guards,
precise ownership cleanup and rollback.
No model reconversion or asset changes are needed for the consolidation. The frozen 2D distribution
remains unchanged. Historical generated conversion evidence was moved byte-for-byte into `generated/`;
its original absolute paths can be translated using `generated/module-consolidation/receipt.json`.
Do not rewrite old proof hashes or rerun historical install scripts merely to change their path strings.
