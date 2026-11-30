# Pokémon parity tracker

How close Battlemon is to a mainline Pokémon game (single-player loop, Gen 1-9 rules). This is the living list:
update it in the same change that adds, fixes or removes a feature, and re-run the measurements below when
the numbers move.

Status: ✅ done · 🟡 partial · ❌ missing · ❓ unverified in game (code exists, never played)

Last full audit: **2026-11-25**, followed by passes on stats, evolution, field effects, abilities and doubles (11-25) and,
on 2026-11-26, the complete move catalog, the battle fuzzer, the last moves and abilities, the Gen 8-9 held items, wild
double battles, Mega Evolution and the Mega follower look, then every item as a WoW item (Bag pockets, TAKE OUT,
sealed Pokemon in their own ball with a full-data tooltip, Pixelmon icons) and original trainer / origin records.
On 2026-11-27 came the battle-flow rounds (shakes, running, wagers, the overworld throw and orb) and the fixes from the
first play sessions (see "Play-test fixes"); this list was re-checked against the code on **2026-11-28**.

**What has been played** (first in-game passes, 2026-11-26/27, bugs found were fixed): wild single and double battles in
the overworld HUD, throwing balls mid-fight and after a faint, the overworld throw, running, switching, held-item give and
take, the follower, roaming trainers in the world, the Bag, the catch toasts and the battle transition. Everything else is
still "implemented, compiles, and unit-tested where the code could be tested on its own", not "played". The battle fuzzer
(`.bmb simulate`, README "Battle fuzzer") runs 300 singles and 300 doubles on every deploy (about 10,000 bot battles so far)
with no crash and no broken HP / stage / PP bounds, which covers the engine's stability but not whether effects are right or
how anything looks. **The play-test checklist is `TEST_GUIDE.md`.**

## Scorecard

| Area | Parity | Note |
| --- | --- | --- |
| Species / forms / stats data | ~95% | 1,029 species, 2,422 forms, EV yields, catch rates, 3D models |
| Stats and stat mechanics | ~98% | See "Stats" below; missing only friendship-driven evolution, Wonder Room, Stockpile, ability stat rules |
| Moves: data | 100% | 848 moves: every mainline move except the Z-Moves and Max / G-Max moves (they need those gimmicks), with Gen 9 numbers and Showdown learnsets (2026-11-26) |
| Moves: working battle effects | ~100% | Every one of the 848 has code (2026-11-26); a few keep documented shortcuts, see "The last moves" |
| Abilities: working battle effects | 100% | All 303 have code (Illusion, Commander and Symbiosis since 2026-11-29) |
| Held items in battle | ~95% | 214 table entries: boosters, Plates, Memories, Drives, Gems, Choice items, 46 berries, the Gen 8-9 items, 47 Mega Stones, EV, stat and evolution items; left: Z-Crystals |
| Field effects (hazards, screens, terrain, rooms) | ~80% | Singles and doubles; see "Field effects" |
| Battle formats | ~70% | Singles everywhere; four-trainer legendary raids (2026-11-30); doubles in trainer, bot and player duels (see "Doubles") and, by chance (`Battlemon.WildDoubleChance`, 10%), against two wild Pokemon, always in the overworld HUD; wagers on player duels; no triples/rotation |
| Catching / balls | ~90% | 26 ball-pocket entries incl. specials; each Pokemon remembers the ball it was caught in; thrown mid-fight with the Gen 3-4 formula, four shake checks and Gen 5 critical capture, aimed at one foe in doubles, from the overworld before a battle, plus a Battlemon after-faint throw (see "Battle flow"); special balls follow their own rules since 2026-11-29 |
| Battle presentation | ~80% | Overworld 3D battles on the terrain, a compact HUD with docked chat, the rest of the WoW UI hidden during a battle, a transition in and out, catch toasts with Pokemon and ball art; no move animations beyond WoW spell visuals (see "Play-test fixes") |
| Evolution | ~85% | Level, stone, trade, friendship, time-of-day, gender, move, party, location methods; prompt after battle. See "Evolution" |
| Breeding / eggs | ~80% | Rules, egg moves, hatch by steps, Destiny Knot, Everstone, Masuda Method and the Shiny Charm; eggs are tradeable items with a hatch tooltip and an Egg Box (2026-11-29); no Day Care NPC flow checked |
| Trading | ~90% | One-for-one, both confirm, remote option; Wonder Trade (random swap with another trainer or a server reserve); trade evolutions queue an evolution offer; every item and any boxed Pokemon (as its ball) is a WoW item: trade window, mail, auction house; Battlemon Auction House: sales, trades for a wanted Pokemon with offers, gold bounties, escrow and mailed gold (2026-11-26, unplayed) |
| Storage / care | ~75% | Unlimited collection + 6-slot party, nicknames, eight named boxes, search, Pokérus on the Party list, PP Ups, OT and "Met" data, a pocketed Bag, eggs hatched by steps, friendship from walking; no Day Care UI check |
| World / progression | ~80% | Zone spawns and habitats, day / night and weather spawns and wild held items from the games, mass outbreaks, DexNav, achievements and daily / weekly quests; swimmers on and under lakes and seas and about 150 Pokemon per million square yards in every zone (2026-11-28); wild Pokemon keep their species while players interact with them; 8 gyms (Alliance and Horde), badges with level caps and obedience, 382 roaming trainers (unique names and looks, at graveyards, inns and in the wild), rivals, the Elite Four and Champion with a Hall of Fame; no story or field moves |
| Battle gimmicks | ~35% | Mega Evolution (48 Megas, automatic, holding the stone); Terastallization dropped; Z-Moves and Dynamax undecided |
| Overall (single-player loop) | **~90%** | Nearly all moves, abilities and held items, Mega Evolution, wild and trainer doubles, the progression loop, TMs and storage exist. The wild loop (battle, catch, run, follower) has been played and fixed; the rest still needs `TEST_GUIDE.md` |

## What exists

**Data and stats**
- ✅ National Dex 1-1025 (+ extras), forms, base stats, types, catch rate, growth rate, base EXP, gender ratio, egg groups
- ✅ IVs 0-31 on every owned, wild, trainer and bot Pokémon; 25 natures; ability slots incl. 1/20 hidden
- ✅ EVs 252/stat, 510 total; yield per species (`battlemon_species_ev`); participants share, fainted ones don't
- ✅ EV items: vitamins, feathers, EV-lowering berries, Macho Brace, Power items (shop rows applied on Housing Dev)
- ✅ Real stat formula (`BattlemonStats::Calc`), exp curves, level cap tied to trainer progression
- ✅ Shiny, gender, original-trainer id
- ✅ Summary page (stats, IV/EV, nature), Party page, Pokédex with "Found in" (generated habitats)

**Battle engine (`BattlemonBattle.cpp`)**
- ✅ Damage formula: level, STAB (Adaptability 2x), type chart (18 types incl. Fairy), crits (stages), 85-100% roll,
  burn halving, stat stages, weather (rain/sun damage), multi-hit, recoil, drain, OHKO, protect, two-turn,
  recharge, switch-out moves
- ✅ Status: burn, paralysis, sleep, poison, toxic, freeze, confusion, flinch
- ✅ Weather: rain, sun, sand, hail/snow with chip damage and weather abilities
- ✅ Held items: Leftovers, Life Orb, Choice items, Focus Sash, Expert Belt, type-boost items, berries
- ✅ Wild fights, trainer fights, bot duels, human duels, double battles in duels, catching with 26 ball entries, bag items, running
- ❌ Not in the engine at all: see "Missing" below

**World**
- ✅ Zone spawn tables, rarity by catch rate, evolution-stage level gate, and (since 2026-11-25) per-species home zones
  across Eastern Kingdoms, Kalimdor, Outland and Northrend (62 zones, `tools/gen_habitats.py`)
- ✅ Overworld critters and a follower that walks on the ground
- ✅ Shop (Battlemon Points), Center/Nurse healing, held-item give/take, move relearn and tutor moves
- ✅ Trading, breeding and eggs, Ditto handling, sealing a Pokémon into a ball item (2026-11-26: Party > MORE > BALL
  UP, in the ball it was caught in, see "Items")
- ❓ Battlemon Auction House (`/bm ah`, `src/BattlemonAuction.cpp`, 2026-11-26): Pokemon for gold, Pokemon for a wanted
  species (level / shiny / form conditions, offers the lister accepts) and gold bounties for a wanted Pokemon. Listed and
  offered Pokemon are held at guid 0 like sealed balls; listings last 48 hours; gold is mailed from a payout queue that
  survives restarts. Built and deployed to Housing Dev, not played yet.
- ✅ (2026-11-26, built and deployed, not played) **Wonder Trade**, as in Gen 6+: offer one Pokemon, get a random one.
  Two trainers wonder-trading at once swap; otherwise it comes from a server reserve that keeps everything players put
  in (seeded once with a Dex-wide spread, levels 5-60, no legendaries or mythicals). OT and met data travel with the
  Pokemon; trade evolutions trigger. Differences from the games: the wait for a partner is short (about 10-25 s) before
  the reserve answers, and the reserve is shared server-wide instead of the global online pool.
- ✅ (2026-11-26, unplayed) Original trainer and origin: every Pokemon caught, hatched, given as the starter or by a GM
  records its OT's name at the time, the ball, how, at what level, where (zone) and when. The Summary's INFO page
  shows them ("Met"). Older rows keep their OT (from `ot_guid`) and show "met before records were kept".
- ✅ Trainers (2026-11-25, deployed to Housing Dev; the roaming ones seen in game): 8 gyms with a WoW-modelled Alliance
  and Horde leader each, badges earned in order that raise the level cap (20 -> 100), 382 roaming trainers whose teams
  come from their zone, smarter trainer AI, trainer EXP (1.5x) and points, rematch cooldowns, Battlemon Stewards at every
  gym. See README. Since 2026-11-27 the roaming trainers (`tools/gen_trainers.py`, templates 952000-952999) are each
  unique: ten archetypes with titles (Bug Catcher, Hiker, Ace Trainer...), names drawn by race with no repeats and no
  famous names, a different dressed townsfolk model each, and spread over graveyards (each once, two a zone at most),
  inns (next to the stable master) and the wild (near critters, away from towns), never closer than 40 yards to each
  other (`tests/test_trainers_sql.py`). The old duplicated templates 951101-951110 are gone. The 21 legacy Kanto-model
  templates (950100-950122) still exist and are unplaced.

## Stats (2026-11-25 pass)

✅ done and unit-tested (`tests/test_stats.py`, `test_statrules.py`, `test_helditems.py`); none played in game yet.

- ✅ Stat formula, IVs 0-31 everywhere (legacy rows re-rolled on Housing Dev), 25 natures, EVs 252/510, Shedinja's fixed 1 HP
- ✅ EV gain on win (foe yield, Macho Brace, Power items, participants only); vitamins, feathers, EV berries (bag UI now lists them)
- ✅ Mints change nature (21 mints, Serious is neutral); Rare Candy and Exp. Candies S-XL level up out of battle (level-capped, learn moves)
- ✅ Experience: Gen 5+ scaled formula (foe level vs winner level), split among fighters, Lucky Egg 1.5x, traded 1.5x, Exp. Share holder
  shares the other half. No trainer-foe 1.5x yet because trainer fights award no EXP.
- ✅ Stat stages -6..+6 for Atk/Def/SpA/SpD/Spe and separate Accuracy and **Evasion**; accuracy uses acc stage minus eva stage
- ✅ Crits: Gen 7+ stages (1/24, 1/8, 1/2, always), Focus Energy, Scope Lens, Razor Claw, Super Luck, Laser Focus; a crit ignores the
  attacker's negative and the defender's positive stages
- ✅ Stat items: Eviolite, Assault Vest (stat only), Light Ball, Thick Club, Deep Sea Tooth/Scale, Metal Powder, Quick Powder, Soul Dew
- ✅ Stat-borrowing moves: Foul Play, Body Press, Psyshock family; stage-ignoring Sacred Sword / Chip Away
- ✅ Stage moves: Haze, Clear Smog, Psych Up, Topsy-Turvy, Heart/Power/Guard Swap, Spectral Thief, Belly Drum, Clangorous Soul,
  Acupressure, Shell Smash, Shift Gear, Minimize, Double Team, Sweet Scent, Swagger and Flatter magnitudes (the old parser read
  "Spd" as Sp. Def and dropped multi-stat codes; fixed). Power/Guard Split, Power Trick, Speed Swap, Pain Split.
- ✅ Variable power by stats: Eruption/Water Spout, Flail/Reversal, Crush Grip/Wring Out, Stored Power/Power Trip, Punishment,
  Electro Ball, Gyro Ball; Facade, Hex, Venoshock, Brine, Acrobatics doubling
- ✅ Fixed damage: Sonic Boom, Dragon Rage, Seismic Toss/Night Shade, Psywave, Super Fang, Endeavor, Final Gambit, Counter, Mirror Coat,
  Metal Burst
- ✅ Hidden Power (type from IVs, power 60), Weather Ball, Revelation Dance type
- ✅ Summary page shows the Characteristic (the Judge-style line already existed as "Potential")
- ✅ Species weight (the DB already had it; loaded into the species) drives Low Kick, Grass Knot, Heavy Slam, Heat Crash; Autotomize
  takes 100 kg off until switch-out; Heavy Metal doubles and Light Metal halves weight
- ✅ Friendship (0-255, new `friendship` column): starts at the species' base happiness, eggs hatch at 120; level-ups +5/+4/+3
  (Soothe Bell +50%, Rare Candy counts); fainting -1; vitamins -5/-10; EV-lowering berries +10/+5/+2; Return and Frustration use it;
  Summary page shows it with a mood word
- ✅ Pokérus (`pokerus`, `pokerus_until`): 1 in `Battlemon.PokerusOdds` (21845) wild Pokémon carry it; infected for 1-4 real days,
  double EVs while infected (stacks with Macho Brace), 1-in-3 spread to party neighbours after a win, then cured; badge on Summary
- ✅ Hyper Training (`hyper_mask`): Bottle Cap (pick a stat in the Bag screen) and Gold Bottle Cap (all stats) make a stat count as a
  31 IV in battle from level `Battlemon.HyperTrainLevel` (50); the real IV stays for breeding and Hidden Power; Summary shows "x>31 HT"
- ❌ Soul Dew's Gen 7 form, Gen 1-2 stat rules (not planned). (Wonder Room, Stockpile, Mist, Pokérus on the Party list
  and friendship from walking are done.)
- Shop: Rare Candy 400, Exp. Candies 20-1500, mints 250, stat items 100-300 (`2026_11_25_02_battlemon_shop_stats.sql`)

## Measured gaps

### Moves (848 in catalog, 2026-11-26)
`tools/import_moves_complete.py <showdown checkout> <catalog name list>` added the 92 mainline moves the catalog lacked
(72 current ones such as Make It Rain, Rage Fist, Salt Cure, Shed Tail, Revival Blessing, Population Bomb; the 13 Let's Go
partner moves; the five Starmobile torques, Power Shift and Nihil Light; Struggle as a real, typeless move), set the Gen 9
numbers on 15 existing moves (the recovery moves' PP 5, Swords Dance PP 20, Mist Ball / Luster Purge 95, Glacial Lance 120,
Grassy Glide 55, Wicked Blow 75, Powder +1 and Wonder Room 0 priority) and wrote who learns them from Showdown's learnsets
(114 level-up, 1,865 TM / tutor, 8 egg and 65 Alolan / Galarian form rows). Left out on purpose: 34 Z-Moves and 52 Max /
G-Max moves (they only exist with those gimmicks) and the 16 typed Hidden Powers (one Hidden Power takes its type from
the IVs). Every new move has an engine effect; the new codes live in `src/BattlemonMovesExtra.cpp`. Known shortcuts:
Thunderclap and Upper Hand fail when the target already moved rather than checking the move it chose; Order Up, Tera
Blast and Tera Starstorm are plain attacks (no Commander, no Terastallization); Population Bomb rolls accuracy once.
`tools/refresh_addon_catalog.py "<addon dir>"` brings the addon's move, species, form and item lists level with the
database (it was 108 moves and 77 forms behind).

#### First audit baseline (756 moves)
The table is the **baseline from the first audit**; the field-effect, stat and doubles passes have since closed most of the
status-move and rider gaps (about 660 of 756 now have code for their effect, by the same literal-match measure).

| Bucket | Count (baseline) | Meaning |
| --- | --- | --- |
| Damage or status move fully handled | 458 | Matches a handled function-code family |
| Status move that does nothing | 139 | Only prints; examples: Taunt, Torment, Leech Seed, Spikes, Aurora Veil, Belly Drum, Baton Pass, Tailwind, Roost, Destiny Bond, Attract, terrains |
| Damaging move missing its extra effect | 159 | Deals damage, loses the rider (Bind/Wrap trapping, weight- and HP-scaled power, Knock Off style item moves, Hidden Power typing, Weather Ball) |

Handled families: stat raise/lower (user/target), burn/poison/toxic/paralyze/sleep/freeze/confuse/flinch,
weather starters, protect, OHKO, two-turn, recharge, multi-hit, recoil, drain, half-HP heal, always-crit, U-turn style
switch-out. Everything else is a gap. ~165 mainline moves are not in the catalog at all.

### Doubles (2026-11-25)
Built and deployed to Housing Dev; wild doubles have been played (2026-11-27), trainer and player doubles not yet. Rules
for aiming and ordering are unit-tested (`tests/test_doubles.py`, `src/BattlemonDoublesRules.h`); the HUD flow is tested
with the Lua harness (`tests/test_addon.py`).

- ✅ (2026-11-26, played 2026-11-27) Wild double battles: `Battlemon.WildDoubleChance` percent (default 10, GM panel) of
  wild encounters bring two wild Pokemon (the one met plus a second from the zone) when the party has two that can fight.
  They run on the duel engine (doubles HUD titled "Wild Pokemon", Run away ends it with no reward). A win pays EXP and
  EVs for both (shortcut: every Pokemon still standing shares, as if all had fought), then each fainted foe gets its own
  after-faint catch prompt; a loss is a blackout as in singles. A battle that started in the overworld never moves to the
  classic window: the catch prompts come in the overworld HUD, held until the last turn's animations finish
  (`BattlemonBattles::Finish` defers the result), and are skipped if a new encounter has already started.
- ✅ (2026-11-27) The four battlers stand on the terrain: a position inside a hill is lifted to the ground height when
  that spot is in sight (`ShowSceneN`). After a forced switch the party list closes as soon as the pick is sent.
- ✅ Start: the Pokémon Trainer gossip has "Challenge … to a double battle"; `/bmb doubles` or the lobby button challenges the selected
  player or bot (a human gets an invitation that says it is a double battle). Needs two conscious Pokémon a side.
- ✅ Four battlers on the field (slot = side x 2 + position), each side picks two actions a turn; order is switches, priority, speed
  (Trick Room reverses it), then luck; After You and Quash move a battler up or back; Ally Switch trades places
- ✅ Targeting from the move's target text: one chosen foe or the ally, both foes (spread), everything else (Earthquake hits your ally),
  the user and its ally (Life Dew, Howl, Gear Up), the ally only (Helping Hand, Aromatic Mist, Coaching), a random foe, the field
- ✅ Spread moves do 3/4 damage to each target when they hit more than one; a fainted chosen target is replaced by the other foe
- ✅ Follow Me, Rage Powder, Spotlight; Lightning Rod and Storm Drain pull Electric and Water moves; Wide Guard, Quick Guard,
  Helping Hand, Flame Burst splash, Pollen Puff heals an ally
- ✅ Ally abilities: Friend Guard, Battery, Power Spot, Steely Spirit, Healer, Plus/Minus, Dazzling and Queenly Majesty (priority blocked), Intimidate hits both foes
- ✅ Fainted Pokémon are replaced at the end of the turn (one reserve means one position stays empty); U-turn style moves ask for a replacement;
  a side loses when nothing is left out or in reserve
- ✅ Bots and NPC trainers choose a move and a target for each Pokémon (damage, type matchup, finishing blows, hurt ally for support moves)
- ✅ HUD: four health bars, a prompt per Pokémon, a target menu for single-target moves, the field line (terrain, Trick Room, Gravity);
  the 3D scene now holds up to four actors
- ❌ Triple and rotation battles, 2v2 with two human trainers per side, multi-battles
- ❌ Not done: Commander and Symbiosis, the extra ally rules for Sky Drop and Fling; the scene shows empty positions as
  no model. (Instruct, Mat Block, Crafty Shield, the Pledges, Beat Up, Dancer, Costar, Receiver, Hospitality and Mirror
  Armor have code since the 2026-11-25/26 passes.)
- ⚠ Untested edges: Perish Song counting across four battlers, Wish and Future Sight use each side's first Pokémon, Leech Seed drains into the
  opposite slot, `BmEndOfRoundMulti` mapping when a position is empty

### Field effects (2026-11-25 pass)
Built and deployed to Housing Dev, **not played yet**; compiles, no unit tests (the engine needs core types). State lives on
`BattlemonEncounter` (`BmSideState` per team, terrain, rooms) and on each battler; `src/BattlemonField.cpp` holds the rules.

- ✅ Hazards: Stealth Rock, Spikes (3 layers), Toxic Spikes (2, poison types absorb), Sticky Web; Rapid Spin, Defog and Steel Roller clear them
- ✅ Screens: Reflect, Light Screen, Aurora Veil (hail), Brick Break / Psychic Fangs shatter them, crits ignore them; Mist, Safeguard
- ✅ Tailwind, Trick Room (reverses move order), Gravity (grounds everything, accuracy x5/3), Magnet Rise, Mud Sport / Water Sport
- ✅ Terrains (Electric, Grassy, Misty, Psychic) and the four Surge abilities: damage boosts, sleep/status blocks, Grassy healing, Psychic blocks priority
- ✅ Wish, Future Sight / Doom Desire (damage fixed when used), Perish Song, Leech Seed, binding moves (Wrap, Fire Spin...), Nightmare, Ingrain, Aqua Ring
- ✅ Substitute (absorbs hits, blocks status moves), Taunt, Torment, Encore, Disable, Attract, Destiny Bond, Endure, Lock-On, Magic Coat, Charge
- ✅ Outrage / Thrash / Petal Dance lock-in then confusion, Fake Out and First Impression (first turn only), Sucker Punch, Focus Punch, Counter family,
  Explosion / Self-Destruct (Damp stops it), Mind Blown, False Swipe, Stockpile / Swallow / Spit Up, Rest, Refresh, Heal Bell, Roost, Heal Pulse,
  Draining Kiss, Pollen Puff aside, Metronome, Copycat, Mirror Move, Sleep Talk, Skill Swap, Role Play, Worry Seed, Simple Beam, Entrainment,
  Gastro Acid, Psycho Shift, Spite
- ✅ Move priority now counts Prankster, Gale Wings, Triage, Grassy Glide; Stall moves last
- ✅ (2026-11-25, unplayed) Trapping: Mean Look, Block, Spider Web, Anchor Shot, Spirit Shackle, Thousand Waves, Jaw Lock,
  Octolock (and its Defense / Sp. Def drain), Fairy Lock, binding moves, and the Shadow Tag / Arena Trap / Magnet Pull
  abilities. A trapped Pokemon can't switch by choice or flee; Ghost types, Shed Shell, and for fleeing Run Away or Smoke
  Ball escape. Forced switches: Roar, Whirlwind, Dragon Tail and Circle Throw replace the foe with a random team member
  (and end a wild battle); Ingrain and Suction Cups hold on. Baton Pass (passes stages, Substitute, Focus Energy,
  confusion, Leech Seed, Ingrain, Aqua Ring, Magnet Rise, Perish count, Lock-On, traps), Teleport, Parting Shot,
  Pursuit (double power on a Pokemon switching out). Item moves: Trick, Switcheroo, Knock Off (1.5x on a held item),
  Thief, Covet, Fling (power and effect by item), Bestow, Pluck, Bug Bite, Incinerate, Corrosive Gas; Sticky Hold
  blocks them. Taken or swapped items come back after the battle, while an item stolen into an empty hand from a wild
  Pokemon is kept. Shared code: `src/BattlemonSwitchItems.cpp`; works in wild battles, singles and doubles.
- ✅ (2026-11-25, unplayed; `src/BattlemonMovesExtra.cpp`) Transform (stats, stages, types, ability and moves at 5 PP,
  undone on switch-out; Imposter uses it), Mimic (for the battle), Sketch (for good: saved), Beat Up (one hit per
  healthy team member at 5 + base Attack / 10), Bide, Present, Snatch, Recycle, Magic Room, Wonder Room, Heal Block,
  Embargo, Imprison, Instruct, Powder, Ion Deluge / Plasma Fists, Electrify, the Pledges (combined in doubles: sea of fire,
  rainbow, swamp), Healing Wish / Lunar Dance (heal the next arrival), Memento's faint, Rollout / Ice Ball (5 turns,
  doubled by Defense Curl), Triple Kick / Triple Axel, Foresight / Odor Sleuth / Miracle Eye, Smack Down / Thousand
  Arrows, Gust / Twister / Thunder / Hurricane / Sky Uppercut against a flying target, Earthquake / Magnitude / Fissure
  against a digging one, Surf / Whirlpool against a diving one, Sheer Cold 20% from a non-Ice user and OHKO accuracy
  30% + level gap, Jump Kick / High Jump Kick crash damage, Gravity-banned moves, Fusion Bolt / Flare, Rising Voltage,
  Expanding Force, Misty Explosion, Grav Apple, Bulldoze / Earthquake halved on Grassy Terrain, Terrain Pulse, Stomping
  Tantrum, Lash Out, Burning Jealousy (it used to always burn), Tri Attack (it used to always burn), Trump Card, Last
  Resort, Shell Trap, Throat Chop, Burn Up, Curse (Ghost), Trick-or-Treat / Forest's Curse (third type), Soak, Magic
  Powder, Conversion, Reflect Type, Camouflage, Court Change, Lucky Chant, Telekinesis, Core Enforcer, Secret Power,
  Nature Power, Assist, No Retreat, Strength Sap, Stuff Cheeks, Defog clearing, Growth in sun, Dream Eater and Snore
  checks, Synchronoise, Belch, Flying Press, Freeze-Dry, Tar Shot, Photon Geyser / Shell Side Arm category, Sunsteel
  Strike / Moongeist Beam (ignore abilities), Feint / Hyperspace Hole / Shadow Force (break protection), Judgment /
  Multi-Attack / Techno Blast typing, and the Spiky Shield / King's Shield / Baneful Bunker / Obstruct contact penalties.
  Also fixed: Gastro Acid and Core Enforcer were undone at the end of the move by the Mold Breaker guard.

### The last moves (2026-11-26, unplayed)
All of the earlier list now has code. A start-of-round hook (`BmRoundStart`, BattlemonMovesExtra.cpp) records each
battler's chosen move: it drives Beak Blast's heating, Quick Claw / Quick Draw, Me First, and the "target must be
attacking" checks of Sucker Punch, Thunderclap and Upper Hand (no longer approximations). Also done: Teatime, Uproar (no
sleep while it lasts), Grudge, Rage, Conversion 2, Retaliate, Round, Natural Gift (berry type and power table), Sky
Drop's hold (fails on 200 kg+), Mat Block, Crafty Shield, Captivate's gender check, Relic Song's Meloetta form change,
Ash-Greninja's Water Shuriken (3 hits of 20), Snipe Shot's redirect immunity.
Also fixed: Wide Guard, Quick Guard, Mat Block and Crafty Shield all contain "ProtectUser" and were run as a plain
Protect on the user; they now guard the side (Quick Guard also in single battles).
Shortcuts: Round doubles after an ally's Round but does not jump the queue; Uproar's sleep block lasts three rounds
even if the user leaves; Delta Stream ends only when another weather starts.

### Abilities (303 defined, all with code since Round 6)
Added this pass: Blaze, Overgrow, Torrent, Swarm; Moxie, Beast Boost, Chilling/Grim Neigh, Soul Heart; Contrary, Simple, Defiant, Competitive,
Unaware, Mold Breaker / Teravolt / Turboblaze (target ability off for the move), Scrappy, Skill Link, No Guard, Victory Star, Tangled Feet; Pixilate,
Refrigerate, Aerilate, Galvanize, Normalize, Liquid Voice, Protean, Libero; Tough Claws, Strong Jaw, Mega Launcher, Sharpness, Punk Rock, Steelworker,
Dragon's Maw, Transistor, Water Bubble, Gorilla Tactics, Flare / Toxic Boost, Defeatist, Slow Start, Truant, Stall, Unburden, Prankster, Gale Wings,
Triage; Fur Coat, Heat Proof, Purifying Salt, Earth Eater, Well-Baked Body, Weak Armor, Steam Engine, Water Compaction, Stamina, Justified, Rattled,
Anger Point, Berserk, Anger Shell, Cotton Down, Sand Spit, Seed Sower, Toxic Debris, Gooey, Tangling Hair, Mummy, Lingering Aroma, Wandering Spirit,
Cute Charm, Cursed Body, Perish Body, Poison Touch, Aftermath, Innards Out, Disguise, Poison Heal, Regenerator, Magic Bounce, Good as Gold, Download,
Dauntless Shield, Intrepid Sword, Screen Cleaner, Sweet / Pastel Veil, Keen Eye, Hyper Cutter, Big Pecks, Leaf Guard, Magic Guard family as before.
Also fixed: Thick Fat, Ice Scales and Fluffy were backwards (they raised the damage taken).

Doubles added Friend Guard, Battery, Power Spot, Steely Spirit, Healer, Dazzling and Queenly Majesty.

2026-11-25 parity round (unplayed; `src/BattlemonAbilitiesExtra.cpp` plus hooks): form changes with their real base stats
(Zen Mode incl. Galarian, Schooling, Shields Down, Stance Change, Power Construct, Ice Face with hail restore, Zero to Hero,
Tera Shift, Hunger Switch with Aura Wheel's type, Forecast, Mimicry, Multitype / RKS System by held item), Neutralizing Gas
and Unnerve (flags refreshed every round), the four Ruin abilities, Fairy / Dark Aura and Aura Break, Protosynthesis / Quark
Drive, Moody, Bad Dreams, Harvest, Cud Chew, Cheek Pouch, Gluttony, Ripen, Early Bird, Analytic, Rivalry, Stakeout, Supreme
Overlord, Rocky Payload, Flower Gift, Grass Pelt, Merciless, Infiltrator, Long Reach, Unseen Fist, Mirror Armor, Opportunist,
Dancer, Pickpocket, Magician, Emergency Exit / Wimp Out, Gulp Missile, Toxic Chain, Poison Puppeteer, Corrosion, Wind Rider,
Wind Power, Thermal Exchange, Wonder Skin, Stench, Imposter, Supersweet Syrup, Hospitality, Costar, Curious Medicine, Guard Dog,
Armor Tail, Flower Veil, Comatose, Prism Armor, Shadow Shield, Mycelium Might (ignores abilities only), Telepathy, Surge Surfer,
Parental Bond, Klutz, Primordial Sea / Desolate Land (as permanent rain / sun), Pickup and Honey Gather (items after a win).

2026-11-26 (unplayed): Quick Draw, Delta Stream (strong winds), Battle Bond (Gen 9 stat version), Receiver / Power of
Alchemy, Stalwart / Propeller Tail, Ball Fetch (the first failed ball comes back), Illuminate (Gen 9: no accuracy drops,
ignores evasion; Keen Eye and Mind's Eye now ignore evasion too).

Illusion, Commander and Symbiosis followed in Round 6 (2026-11-29): none missing.
Stakeout counts the first round of the battle as "just switched in".

### Evolution
2026-11-25: built, deployed to Housing Dev, **not played yet**. Rules live in `src/BattlemonEvolution.h` (unit-tested by
`tests/test_evolution.py`), actions in `src/BattlemonEvolve.cpp`.

- ✅ Level (incl. day/night, male/female), happiness (any time, day, night, move type), has-move, hold-item (day/night/any),
  Tyrogue's Attack/Defense split, Wurmple's cocoon (by id), Nincada (+ a Shedinja if you carry a Poké Ball), Mantyke (Remoraid in
  party), Pancham (Dark type in party), Eevee's Leafeon/Glaceon and Magneton-line location methods (WoW zones stand in for the
  rocks, `FlagsFor` in BattlemonEvolve.cpp), Feebas (stand-in: friendship 220)
- ✅ Evolution items used from the Bag (10 stones, apples, Cracked Pot; male/female variants): evolve at once
- ✅ Trade evolutions: plain, with a held item (King's Rock, Metal Coat...), for a particular species (Shelmet/Karrablast)
- ✅ Level-ups (battle, Rare Candy, Exp. Candy) and trades queue an offer in `battlemon_evolve_offer`; the addon asks after the
  battle (Evolve! / Not now) and again next time if ignored; Everstone blocks everything except stones
- ✅ On evolving: new form (Alolan stays Alolan), same IVs/EVs/nature/friendship, ability slot kept, HP refilled, held item used up
  when the method needs it, evolution-time moves and the move for the current level are offered, the follower is re-summoned
- ✅ Shop sells stones, apples, Cracked Pot and the trade items (`2026_11_25_04_battlemon_shop_evolution.sql`)
- ✅ Spawn gating now sees happiness-method evolutions (a parser bug had dropped them), so Pikachu no longer appears at level 1
- ❌ Level-up in rain (Sliggoo), Event (Kubfu), the "None" methods (regional forms such as Perrserker), Alcremie spinning, Galarian
  and Hisuian evolution conditions beyond the above, Spiritomb-style special cases, evolving in the middle of a battle, cancelling
  with B during the animation (there is no animation, only the prompt), Shedinja without a Poké Ball

### Items
- 693 catalog entries plus Bottle Caps; about 380 sold in the shop. The held-item table has 214 entries (see README "Held
  items"); what is left in mainline is the Z-Crystals, Utility Umbrella's accuracy part and the Incenses' breeding role.
- ✅ (2026-11-27, played) Taking a held item back refreshes the Summary's held-item badge at once and returns the item to
  the Battlemon bag (it had looked lost until the tab was changed).
- ✅ Now exist: Rare Candy and Exp. Candies, mints, Bottle Caps, evolution stones, Exp. Share, Soothe Bell
- ✅ (2026-11-25, unplayed) PP Up / PP Max (saved per move, follow the move when moves are rearranged; Summary shows them),
  Ethers / Max Ethers / Elixirs / Max Elixirs from the battle bag (an Ether restores the move lowest on PP), a held Leppa
  Berry, all sold in the shop with Shed Shell and Smoke Ball.
- ✅ (2026-11-25, unplayed) TMs and HMs: our own table (`src/BattlemonTms.h`, Gen 4 TM01-92 + eight later moves + six HMs),
  named and described after their moves, sold, taught from the Bag through the learn prompt, never used up.
- ✅ (2026-11-25, unplayed) Resist, pinch, Figy-family and Persim berries; Plates, Memories, Drives; Amulet Coin; about 40
  battle items; Pickup.
- ✅ (2026-11-26, unplayed) Booster Energy, Covert Cloak, Loaded Dice, Clear Amulet, Mirror Herb, Punching Glove,
  Ability Shield (also blocks Mold Breaker, Gastro Acid, Neutralizing Gas, Skill Swap, Mummy), Quick Claw, the 18
  Gems (first hit x1.3); all sold (`2026_11_26_02_battlemon_items_gen9.sql`, which also adds the seven new items).
- ✅ (2026-11-26, unplayed) the 47 Mega Stones (holdable, sold, see Mega Evolution)
- ✅ (2026-11-26, unplayed) **Every Battlemon item is a WoW item** (`2026_11_26_04_battlemon_wow_items.sql`, built from
  the catalog): bag items are 965000 + item id, filed under the auction house category of their pocket (Medicine as
  potions, Berries as food, TMs as scrolls, Battle Items as elixirs, the rest under Miscellaneous). The Bag's TAKE OUT 1
  / TAKE ALL makes them; right-clicking one, or FROM WOW BAGS, puts them back. The Battlemon bag stays the one the
  battle, shop and Party screens use. The Bag now has a tab per pocket (Medicine, Balls, Battle Items, Berries, TMs &
  HMs, Items, Key Items) and lists everything.
- ✅ (2026-11-26, unplayed) **Sealed Pokemon are their own ball**: one item per ball, species and shiny state
  ("Shiny Ultra Ball: Charizard", 53,508 templates, Miscellaneous > Pet), and each item instance is exactly one
  Pokemon (`characters.battlemon_ball_item`), so two Charizard never stack or swap. Entries are 4935000 + ((ball id -
  405) * 2 + shiny) * 1100 + species: the dev client refuses added item rows above 5000000 (a first numbering above it
  stopped the client starting; fixed before anything was sealed). Balls sealed before this keep working (the old
  one-per-species templates, now with their names fixed).
- ✅ (2026-11-26, unplayed) **A ball's tooltip shows the Pokemon inside, everywhere**: bags, bank, trade window, mail,
  the auction house and chat links. BALL UP tags the item with permanent enchant 1000000000 + the Pokemon's id (the
  client skips enchant ids it has no record for; real ones end at 700033), so every link to it names the Pokemon; the
  addon's `OnTooltipSetItem` hook asks `MONINFO` once (cached a minute) and adds name or nickname, shiny, level,
  gender, nature, ability, held item, the six stats with IVs (31 in green) and EVs, moves, OT and how / where / when it
  was met. Only Pokemon sealed in a ball answer, never one in someone's collection. Untagged balls (sealed before
  this, none on Housing Dev) show only their name.
- ✅ (2026-11-26, unplayed) Item icons: every item has its Pixelmon texture as its WoW icon (client registry rows and
  `Patch-ZZZ...ZBattlemonIcons.MPQ`, `tools/stage_item_icons.py`), shown in the Bag list too; the held-item badge
  marks Pokemon holding an item.
- ❌ Z-Crystals, TRs, the Incenses' breeding role

### Wild rules from the games (2026-11-26, unplayed)

All from PokeAPI's data, which is taken from the games (`tools/gen_wild_data.py` -> world `battlemon_species_wild`,
732 species with a rule; `src/BattlemonWild.h` holds the rules and `tests/test_wild.cpp` tests them):

- ✅ **Day and night**: 77 species keep to the times they have in Gold/Silver/Crystal, HeartGold/SoulSilver and
  Diamond/Pearl/Platinum (morning 04-10, day 10-20, night 20-04, server time). Hoothoot, Spinarak and Noctowl come out
  at night; Ledyba, Pidgey and Caterpie by morning and day. Out of their time they do not appear in the wild (as in
  the games); trainers' teams are not affected. GM knob `time_rules`.
- ✅ **Weather**: 475 species have the Sword/Shield Wild Area weathers they are seen in; in a matching WoW zone weather
  they are `weather_boost` (3) times likelier (Snorunt in snow, Vulpix in clear sun). Most of them also live on routes
  in any weather, so weather never removes a species. Only the 35 zones with WoW weather data have weather; wild
  battles read it, world-creature spawns do not (they spawn outside a player's map context).
- ✅ **Wild held items**: 381 species can hold what they hold in the newest game that lists them, at its odds
  (Shellder 50% Pearl, 5% Big Pearl; Snorlax 5% Leftovers; Pikachu 5% Light Ball). A caught Pokemon keeps it (the catch message says so); Thief and Covet
  already keep a stolen item, and Pickup already finds items.
- ✅ **Mass outbreaks**: every `outbreak_every` (120) minutes a zone with trainers in it (or any zone with a rule)
  gets an outbreak of an ordinary species that lives there at that time of day, announced to the world. For
  `outbreak_minutes` (60) it is `outbreak_share` (40%) of that zone's wild Pokemon and has `outbreak_shiny_rolls` (3)
  extra shiny rolls, in battles and on world creatures. GM: `.battlemon outbreak <species>` in the current zone,
  `.battlemon outbreak stop`, `.battlemon outbreak` for what is running.
- ✅ **Shiny Charm and Masuda Method**: shiny odds count in rolls, as in the games. An egg whose parents have
  different original trainers (one traded, mailed or bought on the auction house) gets five extra rolls; the Shiny
  Charm two more on eggs and wild battles. The Charm (`SHINYCHARM`, a key item) is handed out on the catch or hatch
  that completes the Pokedex: one of every species that spawns, legendaries and mythicals aside (PokeAPI's flags).
  `.battlemon status` shows the count.
- ✅ The Pokedex shows all of it (ENTRY / DATA / WILD tabs): abilities, gender, catch rate, growth, egg groups and
  steps, EV yield, evolutions both ways, "Found in", time, weather, wild held items, legendary / mythical, Mega forms
  (listed, not counted), and the Shiny Charm count (`BM DEXCHARM`). `tools/gen_wild_data.py` also writes
  `addon/Battlemon/Data/Wild.lua`; copy it to the client by hand like `Habitat.lua` (`tests/test_dex_addon.py`).
- 🟡 Outbreaks have no zone marker on the map, and the GM panel's spawn PREVIEW does not include time, weather or
  outbreaks.

### Achievements, quests and walking (2026-11-26, unplayed)

One list, `tools/gen_progress.py`, writes `src/BattlemonProgress.h` and world SQL `2026_11_26_06_battlemon_progress`.

- ✅ **WoW achievements**: a "Battlemon" category (15300) with 23 achievements (9600-9648) in series: catches (1, 25,
  100, 250, 500, 1,000), shinies caught (1, 10, 50), eggs hatched (1, 10, 50), badges (1, 4, 8), Champion, different
  trainers beaten (10, 50, 150) and Pokedex species (50, 150, 400, all). One-shot: the server counts and completes them
  (`CheckAchievements`, on catch, hatch, trainer win and login, so earlier progress counts), no progress bar (the
  core keeps criteria progress private). Icons are the Pixelmon item icons plus badges. The client needs
  `tools/stage_achievements.py stage` + `install` (WoW and its crash dialog closed): Achievement.dbc and
  Achievement_Category.dbc go in `Patch-ZZZ...ZBattlemonAchievements.MPQ`, the icons' SpellIcon rows in the registry.
- ✅ **Daily and weekly quests in the WoW quest log** (96000-96036): the Center Attendant and the gym Stewards give and
  take them; pools rotate two general dailies (catch 5, win 5 wild battles, beat 2 trainers, hatch an egg, walk 2,000
  yards with a follower, catch 2 at night, evolve one), one type daily (catch 3 of a type, 18 of them) and two weeklies
  (catch 30, beat 10 trainers, hatch 5, win 3 duels against players, catch 5 outbreak Pokemon, walk 20,000 yards,
  evolve 5). Objectives are kill credit on invisible creatures (967001-967030) the server hands out on those events;
  rewards are a Battlemon WoW item, some gold and 100 / 500 Battlemon Points.
- ✅ **Eggs hatch by steps**: each egg has its species' steps from the games (`steps_left`, characters SQL
  `2026_11_26_02_battlemon_egg_steps`), counted down by yards walked, ridden or flown (flight paths and teleports do
  not count; `Battlemon.Breeding.YardsPerStep`, `HatchTimePercent`), halved with Flame Body, Magma Armor or Steam
  Engine in the party, and the egg hatches on its own once out of battle. `.battlemon status` shows the closest.
- ✅ **Follower friendship from walking**: a point every `Battlemon.WalkFriendshipYards` (128) yards with a follower
  out, one more with a Soothe Bell, one more if it was caught in a Luxury Ball.

### Battle flow (first play-test feedback, 2026-11-26; fixed in code, unplayed)

What the user saw in game, and what changed (built but not yet compiled or played):

- ✅ **Turns look simultaneous.** The server already resolved a wild turn in order (priority, then Speed via
  `BmOrderSpeed`, a coin flip on a tie). The classic battle screen (`UI/BattleFrame.lua`) queued the messages but
  applied each `P` / `E` HP update the moment it arrived, so both hits landed before the text. Now a battler
  update waits in the queue behind the messages before it (`inTurnOrder`), with a pause while the HP bar drains, so
  a turn plays one action at a time (tests/test_battle_playback.py). The pet-battle HUD was already paced: the
  server holds each action's packets until the move animation before it finishes (`BattlemonBattles::OnPacket`).
  Left: `AIL` (status) updates still show at once.
- ✅ **Catching mid-fight.** A ball is now the turn's action while the wild Pokemon stands (`ThrowBall`), with the
  Gen 3-4 formula (`BattlemonWild::CatchOdds`, tests/test_wild.cpp): catch rate x (3 x max HP - 2 x HP) / (3 x max
  HP) x ball bonus x status bonus (sleep and freeze 2.5, the others 1.5), the four shake checks giving a / 255. A
  failed throw gives the foe its turn (`WildFoeTurn`). Both battle screens list the balls in the bag. The throw after
  a faint stays as a Battlemon extra (its own `Battlemon.CatchChance` odds and throw limit). Catching gives EXP, as in
  Gen 5+. Special balls (Quick, Dusk, Net...) still only count as a plain ball.
- ✅ **Items in battle.** One shared helper (`BattlemonMgr::BattleItem`) now runs medicine, X items and PP restorers
  in wild and trainer battles:
  - medicine names its target in both screens: a Revive any fainted member, a potion or cure anyone standing,
    benched or out;
  - trainer battles have an Item action (`ACTION <rev> ITEM <slot> <item>`), resolved before moves like a switch;
    the server tags trainer singles `START DUEL <name> TRAINER` so the HUD opens the bag. Never against players,
    as in the games;
  - the pet HUD looked items up by internal name in `ItemsById` (keyed by id), so it never saw names or types; it
    uses `Battlemon.Items` now.
  - ~~Left: no items in double battles~~ done in round 3 below.
- Nobody has played any of this; it needs a worldserver build, an addon redeploy and a run through.

### Battle flow round 3 (2026-11-27, built and deployed to Housing Dev, unplayed)

- ✅ **Shakes and critical capture** (`BattlemonWild::RollCatch`, tests/test_wild.cpp): four shake checks at
  (a/255)^(1/4), the ball wobbling once per passed check with a pause between (`BM HOLD <ms>`, never shown); the Gen 5
  critical capture (one shake, a species-caught multiplier 0 / 0.5 / 1 / 1.5 / 2 / 2.5 at 30 / 150 / 300 / 450 / 600
  caught). Near-miss lines as in the games ("Aargh! Almost had it!"). One helper (`BattlemonMgr::ThrowAt`) does every
  throw: wild singles, wild doubles and the overworld.
- ✅ **Running.** Wild: the Gen 3-4 escape formula, F = speed x 128 / foe speed + 30 x attempts against 0-255, sure when
  at least as fast, with Run Away or a Smoke Ball; a failed try costs the turn ("Can't escape!"). Trainer, gym and
  player battles refuse ("No! There's no running from a trainer battle!"); the HUD's leave button reads "Can't run".
  Running from a standing shiny asks first. Shortcut: wild doubles roll the escape against the faster foe once per turn.
- ✅ **Items and aimed balls in doubles.** `DACTION ... ITEM <slot> -1 <item>` (trainer and wild doubles) and `BALL 0
  <2|3> <ball>` (wild doubles: pick which foe; one ball a turn; a caught foe leaves the field).
- ✅ **Wagers on player duels** (`CHALLENGE [SINGLES|DOUBLES] [GOLD n | PINK id | ITEM item count]`): gold (up to
  100,000), a pink slip (each side stakes a boxed Pokemon, the winner keeps both) or bag items. Stakes are held in
  escrow (`battlemon_wager_stake`) before the battle and refunded at startup if the server stopped mid-battle; a draw
  refunds; WoW combat during a wagered duel ends it as a draw; bots refuse wagers.
- ✅ **Overworld throw** (`/bm throw [great|ultra|master]`, `BattlemonMgr::ThrowOverworld`): at the targeted wild
  Pokemon within 30 yards and in sight, with the AttackThrown emote; a quarter of the full-HP odds (Master Ball
  exempt). A catch ends there; a miss starts the battle with the Pokemon wary (balls at half odds). The thrown orb is
  the Meshy "Arcane Capture Orb" (display 311000, about 3000 triangles, unlit, spinning), built and installed with
  `tools/build_capture_orb.py` (client registry overlay + Patch-Z...ZBattlemonOrb.MPQ; server
  mod-custom-server CreatureDisplayInfo/CreatureModelData).
- Wonder Trade, Auction House and DexNav: see Trading above and "DexNav" below; deployed in the same build.

### Play-test fixes (2026-11-27, deployed to Housing Dev, played)

From the first play sessions; the HUD changes are in `addon/BattlemonBattles/BattlemonBattles.lua` and covered by
`tests/test_addon.py`.

- ✅ **Pacing and the after-faint catch.** The server holds each action's packets until the animation before it ends
  (`BM HOLD`, playback); a wild doubles result now waits for the last held delivery (15 s at most) instead of cutting the
  playback off.
- ✅ **Switch list closes** after a forced switch or a voluntary one, as soon as the pick is sent; it reopens only if the
  server asks again or refuses.
- ✅ **Compact, modern HUD**: a 660-wide top bar (two health blocks, four in doubles), a 600 x 140 command deck (2 x 2
  moves with type tints, Pokemon / Bag / Run beside them), the battle log to its left and the choices drawer above it.
  It scales down on narrow screens.
- ✅ **Battle log keeps what came before**: Battlemon lines from the 30 s before the battle (up to 12: "You threw a Poke
  Ball!", "broke free", "noticed you!") open the log in grey ahead of "A wild ... appeared!".
- ✅ **The WoW UI steps aside**: during a battle the unit frames, action bars, micro menu, bag button, Dream Path bars and
  everything else on UIParent are hidden, except the minimap, quest tracker, error text, world map, raid frames, popups,
  tooltips and Battlemon's own frames. Protected frames that cannot be hidden in combat go transparent and are hidden once
  combat ends. Everything comes back after the battle, or on logout.
- ✅ **Chat docked beside the battle**: the real chat frame (all its tabs and the edit box) moves to the right of the
  command deck on a matching panel; its scroll, menu, friends and channel buttons are hidden so nothing shows behind the
  HUD. Its old position and size come back afterwards.
- ✅ **Transition**: a letterbox curtain closes and opens on the way in and out, and the HUD fades in.
- ✅ **Catch toasts**: a small card that slides in at the top with the Pokemon's model portrait, the ball's icon as a
  badge and three wobble pips, for throws, shakes, critical captures, near misses, catches, break-outs and new wild
  Pokemon. It replaced the large text banners.
- ✅ **Wild Pokemon keep their species** while players interact with them: a creature in a battle (not selectable) does
  not tick its respawn timer, and every battle that ends resets it to at least `BattlemonOverworld.InteractHold` (900 s).
  Only one left alone that long may come back as another species. Before, running away could turn a Wooper into
  something else.
- ✅ **Follower** re-appears as the right Pokemon after a battle (the template's model is set before the summon, so the
  pool model never flashes).
- ✅ **Bag header**: the hint lines no longer overlap the pocket tabs.
- ✅ **Outbreak crash**: the outbreak and Pokedex-complete announcements were sent to a null session, which crashed the
  world server when an outbreak started (2026-11-27, exit 139, two crashes). They use the global broadcast now.

### Water spots and fuller zones (2026-11-28, deployed to Housing Dev, unplayed)

- ✅ **Swimmers in water**: a world Pokemon in swimming-depth water (lakes, rivers, the sea) is a swimmer or an
  amphibian; fish never appear on land (`BattlemonWild::AquaticOf`, `tests/test_wild.py`: Water 2 and Water 3 Water
  types swim, crabs and fossils walk, Water 1 and other Water types go both ways). Nothing hovers over water, and a
  battle in water stands on the surface.
- ✅ **30,050 generated spots** (README "Water spots and extra spots"): 23,109 on land, bringing every spawn-rule zone
  to 150 per million square yards, a little above Elwynn (Badlands, Blasted Lands, Tanaris, Hellfire Peninsula,
  Shadowmoon Valley and Eastern Plaguelands had next to none); 3,186 on the water near the shore; 1,198 under the
  surface further out; 2,557 beside creatures that live underwater. The first round (1,826 land and 527 water spots
  at the median density) was too thin to find in game.
- 🟡 Shortcuts: DexNav finds and the battle-button encounters still ignore water; water in WMOs (city canals, caves)
  is not in the terrain tiles and gets no spots.
- ✅ Swimmers wander level at their spawn depth: two Esteria core edits (`RandomMovementGenerator.cpp` keeps the spawn
  depth, `MoveSplineInit.cpp` sends a swimming creature's path as flying so the client does not pull it down mid-path).

### Size, Breeding Pen, Options (2026-11-28, built, unplayed)

- ✅ **True size and individual height / weight**: see "Not tracked before". Old Pokemon got a random size when the
  columns were added (`2026_11_28_02_battlemon_owned_size.sql`).
- ✅ **Breeding Pen**: housing decor 40400 (Collections, the Lush Garden Stable's model). Leave two stored Pokemon; a
  compatible pair leaves an egg every 1-6 hours by the baby's egg cycles (Magikarp 1 h, Dratini and longer 6 h), quicker
  for a pair that gets along well, and up to three wait at the pen, also while you are away
  (`BattlemonBreedingRules::PenIntervalSeconds`, `tests/test_breedingrules.py`). The pair walks about the pen while you
  use it; taking one back collects the eggs first. One pen per character: every pen they use shows the same pair.
- ✅ **No catch-throw limit**: after a wild Pokemon faints you may throw for as long as you have balls
  (`Battlemon.CatchThrows = 0`; a number brings a limit back).
- ✅ **Options page** in the Battlemon window: Exp. Share and battle speed (Normal / Fast / Fastest, saved on the
  server), the battle transition, level-up window, catch toasts, follower, world announcements, nickname after a catch
  (a new prompt), new moves (ask / never), evolution (ask / always / never), battle music, UI sounds, window scale,
  reduce motion, separate windows and resetting window positions.
- ❌ Left out: text speed (battle text appears at once). (Cries and Shift / Set are in the next section.)

### Round 4 (2026-11-28, built and deployed to Housing Dev, unplayed)

- ✅ **Trainer Card** (`UI/TrainerCardFrame.lua`, `src/BattlemonCard.cpp`): the WoW character model, badges, Dex seen /
  caught, shinies and start date; 6 themes, an earned title, a motto and 6 showcase Pokemon; "Link in chat" posts a
  clickable `[Battlemon Card: Name]`; a Battlemon submenu (Trainer Card, Trade, Battle) on player portraits.
- ✅ **Pokemon cries** (`tools/build_cries.py`, from Pixelmon's sounds; the converted files live only in the client's
  addon folder): on appearing / being sent out, on fainting and in the Pokedex (with a CRY button); 889 species, 140
  silent. Options toggle.
- ✅ **Shift / Set** (Options, Set by default): with Shift, a trainer's next Pokemon is announced and you may switch.
- ✅ **Alpha, Boss and hordes**: Alphas (1%: red glow, twice the size, +10 levels, 3 perfect IVs, half the catch rate),
  Bosses (about 1 spot in 200: three times the size, +20 levels, perfect IVs, double HP, a tenth of the catch rate, the
  spot stays ordinary for 3 hours after), hordes (2.5% of land spawns come with 2-4 of their kind).
- ✅ **Followers at true size**: no cap (`Battlemon.Follower.MaxScale = 0`).
- ✅ **MEGA button and Key Stone**: a player's own Pokemon Mega Evolves only when MEGA is on for the move (battle HUD,
  above the command deck) and the trainer carries a **Mega Ring** (the Key Stone, 1500 points in the shop). NPC trainers,
  wild Pokemon and bots still Mega Evolve on their own. Wild singles `MOVE <slot> MEGA`, duels `ACTION ... MEGAMOVE`.
- ✅ **Pokemon rods** (Old 50 / Good 250 / Super 1000 points): `/bm fish [old|good|super]` or right-click a rod in the WoW
  bags while facing water: the cast and loop animations and a bobber, then a bite and a battle with a water Pokemon of
  that zone (Old Rod up to Lv.20, Good up to Lv.40, Super the zone's levels +3). Rods hook nothing but Pokemon.
- ✅ **Housing** (Collections tab, `src/BattlemonHousing.cpp`):
  - **Berry Soil** (decor 40401): plant a berry from the Battlemon bag; it sprouts after an hour (Starseed Sapling) and
    is a berry tree after four (Nagrand Blueberry Bush) with 3 berries, then one more every 2 hours up to 5, for as
    long as it stands (`BattlemonGardenRules.h`, tests/test_gardenrules.cpp). The house owner's account tends it.
  - **Pokemon Fishing Pond** (decor 40402): cast a rod into it; it hooks one of 5 hidden water Pokemon, a new stock every
    6 hours, different for each pond.
  - **Healing Machine** (decor 40403, its own model from the Meshy "Arcane Vault Door"): sets a ball for each party
    Pokemon into its six imprints, they flash, and the party is healed as at a Center.

### Round 5 (2026-11-29, built and deployed to Housing Dev, unplayed)

From the first look at the Round 4 pages:

- ✅ **Breeding Pen pair always on show**: the pen's own AI keeps the pair walking about at it (the house owner's
  character that last used it; after a restart, the owner's character whose pen was most recently active), not only for
  a few minutes after someone uses it. A deposit or take redraws every pen (`src/BattlemonPen.cpp`).
- ✅ **Eggs as WoW items + Egg Box** (`src/BattlemonEggs.cpp`, `UI/EggFrame.lua`): eggs collected from a pen or the Day
  Care were rows nobody could see. Now each egg is a **Pokemon Egg** item (964002, the stock egg icon), its egg id in
  the item link like sealed balls, so it can be traded, mailed or auctioned; its tooltip anywhere shows the games'
  Summary line ("It moves around inside sometimes...") plus yards left and the time on foot / mounted (EGGINFO). Only
  eggs in the bags hatch as you walk. New eggs fill the bags up to `Battlemon.Breeding.MaxEggs` (now 6), the rest go to
  the **Egg Box** (30), a new EGG BOX page in the Battlemon window: progress bar per egg, Carry / Store, right-clicking
  an egg item opens it. Eggs collected before this are in the Egg Box. Characters SQL
  `2026_11_29_00_battlemon_egg_items`, world SQL `2026_11_29_00_battlemon_egg_item`; client icon row via
  `tools/stage_item_icons.py`.
- ✅ **Trainer Card**: fixed **Save card** showing the card as it was one save earlier (it saved asynchronously and read
  back at once, so two showcases alternated). Added 12 themes (was 6), a band style (Solid / Fade / Glow), turning the
  character model (< >) and a **partner** Pokemon drawn large at the trainer's feet. Characters SQL
  `2026_11_29_01_battlemon_trainer_card_style`.
- ✅ **Options page layout**: rows no longer run into each other or past the bottom of the window (one-line hints,
  rebalanced columns: Battle + Sound | Overworld + Prompts + Window).

### Round 6 (2026-11-29, built and deployed to Housing Dev, unplayed)

The last mainline gaps the user picked before balancing:

- ✅ **Escape items**: Poke Doll, Fluffy Tail and Poke Toy end a wild single or double battle at once (trainers: no).
- ✅ **Special balls** follow their own rules (Gen 7-9): Net (Water / Bug 3.5x), Dive (in water or fished 3.5x), Nest
  (low level, up to 4x), Repeat (species caught 3.5x), Timer (up to 4x by turns), Dusk (night or under a roof 3x), Quick
  (first turn 5x), Fast (base Speed 100+ 4x), Level (by level ratio up to 8x), Lure (fished 4x), Moon (Moon Stone line
  4x), Love (same species, other gender 8x), Heavy (catch rate +-30 by weight), Dream (asleep 4x), Beast (Ultra Beasts
  5x, others 0.1x), Sport / Safari 1.5x; a Friend Ball catch starts at 150 friendship. The overworld HUD lists every
  ball in the bag (paged at the catch prompt); the classic window shows the first four.
- ✅ **Illusion** (disguised as the team's last Pokemon until a damaging hit or switching out), **Commander** (Tatsugiri
  goes inside an allied Dondozo: Dondozo +2 to every stat, Tatsugiri cannot act or be hit until Dondozo leaves) and
  **Symbiosis** (passes its item to an ally who used theirs up; shortcut: at the end of that round). All 303 abilities
  have code now.
- ✅ **Lead abilities on wild Pokemon** (party slot 1, fainted or not): Synchronize (nature), Cute Charm (2/3 other
  gender), Compound Eyes / Super Luck (a second held-item roll) on every wild Pokemon; on encounters the server picks
  (Fight button, rods): Static / Magnet Pull (half the time an Electric / Steel one if the area has it), Intimidate /
  Keen Eye (a much lower one re-rolled half the time), Hustle / Pressure / Vital Spirit (half the time the top of the
  range). A Pokemon clicked in the world keeps its species and level.
- ✅ **Water**: the Fight button picks swimmers when you are in water and no fish on land; the DexNav marks water species
  and puts its find on the water (or says to search by water), land species on dry ground.
- ✅ **Blacking out costs**: the Gen 4+ prize money (badge base x highest level x `Battlemon.Blackout.MoneyMultiplier`,
  10 by default: 12 gold at 8 badges and Lv.100) and `Battlemon.Blackout.PointsPercent` (5%) of Battlemon Points,
  against wild Pokemon and trainers.
- ✅ **Day Care** like the games: leave a party Pokemon (not the last one) or a boxed one; every step walked is a point
  of EXP for it (Gen 4); taking it back costs 100 copper + 100 per level gained, and it learns its new level-up moves,
  the oldest making way.
- ✅ **Gift trainers and traders**: one roaming trainer in ten gives each character a gift (Togepi, Riolu, Happiny,
  Larvesta, Munchlax-style eggs; Eevee, Lapras, Castform, Porygon, the Hitmons, Dratini, Beldum, fossils, starters...),
  one in ten wants a Pokemon of its zone and trades another for it (both change daily; its Pokemon has the trader as OT,
  so traded EXP).
- ✅ **Milestones** by species caught: 10 Great Balls (10), Ultra Balls (25), the **DexNav** and Timer Balls (50; no
  longer given to everyone at login), Rare Candies (75, 150), Master Balls (100, 200, 300).
- ✅ **Form changes outside battle** (Party > MORE > FORM): Rotom (Rotom Catalog), Giratina (Griseous Orb), Shaymin
  (Gracidea), Tornadus / Thundurus / Landorus / Enamorus (Reveal Glass), Zygarde 50% / 10% (Zygarde Cube), Hoopa (Prison
  Bottle), Oricorio (nectars, used up), Deoxys and Furfrou freely, and the fusions Kyurem + Reshiram / Zekrom (DNA
  Splicers), Necrozma + Solgaleo / Lunala (N-Solarizer / N-Lunarizer), Calyrex + Glastrier / Spectrier (Reins of Unity).
  Each form fights with its own types, stats and abilities (`src/BattlemonForms.h` from `tools/gen_forms.py`, Showdown
  data). No Rotom form moves yet.
- ✅ **Trainer Card Hall of Fame**: CHAMPION (x times) on the band and a Hall of Fame button that shows the winning teams
  (five newest) in the showcase row.
- ✅ **Challenge modes** (Options > Challenge mode): Nuzlocke (first encounter per zone, shiny and dupes clauses, fainted
  Pokemon go to a graveyard for good, blacking out ends the run), Hardcore Nuzlocke (plus no bag items in battle),
  Monotype (one type caught and in the party; the starter excepted). Only startable while the character owns just its
  starter at its starting level; the starter gift says so, and the window explains it.
- ✅ **Riding Pokemon** (Party > MORE > RIDE, `/bm ride`): about 100 species as mounts with their own model: land
  (Arcanine, Rapidash, Mudsdale...), surf (Lapras, Gyarados, Wailord...: walks on water, off at the shore, 3 badges),
  fly (Pidgeot, Charizard, Dragonite...: 280% flying, also over the old continents, 5 badges). Built on the Swift White
  Steed aura, so combat and indoors dismount as usual. Unchecked: how each model sits under the rider.
- ✅ **Battle Tower** (BATTLE FRONTIER page, after 8 badges and the Champion): level-50 three-on-three battles against
  random teams, no bag, win streaks with Battlemon Points (more as it grows, a bonus every seventh win).
- ✅ **Ranked ladder** (same page): CHALLENGE RANKED to a targeted player; both teams at Lv. 50 with the Species Clause;
  Elo from 1000 (K 32), a season per month, the season's top ten.

### Legendary raids (2026-11-30, built, not compiled, deployed or played)

Roadmap #1, the four-trainer battle the user chose. README "Legendary raids" has the rules; TEST_GUIDE 11j the checks.

- ✅ A scheduled world boss: every 180 minutes a random legendary or mythical (all 90+ in the catalog) takes over a
  generated wild spot in a zone that fits its types for an hour, three times its size, announced; GM start / stop.
- ✅ One battle for up to four trainers (a WoW group joins together, a 20 s lobby, NPC partners fill the rest), each with
  their lead; the boss has perfect IVs, 8x HP, two actions below half HP and a once-only aura; fainted Pokemon recover
  after a round, four faints or ten minutes lose. Engine: the double-battle code with the four slots re-bound per action.
- ✅ Everyone who wins gets 1-6 throws (and Poke Balls) by damage share at 20% x ball bonus; once per character per spawn.
- ✅ HUD: "Raid:" title, partner strip, timer and faints, Leave instead of Run (`tests/test_addon.py`); rules in
  `tests/test_raidrules.py`.
- ✅ (2026-11-30, second pass, not compiled) One scene the four share with every raider's Pokemon and the boss; boss
  spread moves as one action across all four (announced and rolled once); Scarlet / Violet shields at 60% and 30% HP
  (softened hits, points broken per hit, two if super effective, a stun and HP burst when broken); a hit cap so OHKO
  moves and Super Fang cannot end the boss; a red tower on the map and minimap in the boss's zone; a lobby where each
  trainer picks the Pokemon to bring and presses Ready.
- ❌ Still out: cheers, raid-only rewards (Raid Balls are ordinary Poke Balls). The map marker shares the client's one
  gossip marker with the DexNav flag.

### DexNav (2026-11-26, unplayed)

As in Omega Ruby / Alpha Sapphire, adapted to an open world. Code: `src/BattlemonDexNav.cpp` (protocol in its header),
rules `src/BattlemonDexNavRules.h`, page `addon/Battlemon/UI/DexNavFrame.lua`; SQL `2026_11_26_10_battlemon_dexnav.sql`
(world: item 964001; characters: `battlemon_dexnav`). Tests: `tests/test_dexnav.py`, `tests/test_dexnav_addon.py`.

- ✅ A real WoW key item, **DexNav** (964001, Poke Radar icon), given to every Battlemon trainer at login (again if
  lost); right-click or an action-bar slot opens the page.
- ✅ Lists the species that can appear in the zone **now** (zone types, habitats, level gate, time of day, weather, a
  running outbreak), likeliest first with their chance; caught (gold), seen (blue) and not seen ("???").
  A zone without a spawn rule would list the whole catalog, so the list stops at the 60 likeliest.
- ✅ SEARCH puts one of that species 25-45 yards away: a private overworld Pokemon only its finder sees, gone after
  five minutes. A red flag marks it on the world map and minimap; the page's radar and a once-a-second update give
  yards and direction (also with the page closed). Click it to battle; it fights at the level it shows.
- ✅ Search level (times searched, per species, saved) and chain (finds of one species battled in a row) add shiny
  rolls: one per 4 links (up to 10), one per 50 searches (up to 4), 20 more on every 50th link; on top of the Shiny
  Charm and outbreak rolls.
- ❌ Left out of the games' DexNav: better IVs, egg moves and hidden abilities on finds (they need the wild-battle code
  in `StartWild`), sneaking up on a find, the "seen" mark coming from battles (here it comes from searching), held
  items shown before the battle.

## Missing (not started)

Ordered roughly by how much a player notices. Done and waiting for a play-through: evolution, field effects, most abilities,
the stat systems, doubles in duels, the League, trading, the auction house, DexNav, quests and achievements.

1. **Progression:** story and region content. Legendary encounters are the raids (2026-11-30, see "Legendary raids"). The Battle Tower and ranked ladder are done
   (Round 6). Field moves stay out (2026-11-26); riding Pokemon (Round 6) takes their place in the world. Done 2026-11-25, unplayed: the Elite Four and Champion, rivals, obedience, trainer EVs.
2. **Play-testing and bug-fixing** (first results 2026-11-26 and 11-27, fixed: see "Battle flow" and "Play-test
   fixes") of everything built since 2026-11-25: the wild loop has been played, the rest has not.
   The battle fuzzer (README "Battle fuzzer", 2026-11-26) first ran 1,800 bot-vs-bot battles through the real duel code with
   random teams from the whole catalog: no crash and no HP / stage / PP out of bounds. It found three turn-freezing bugs,
   now fixed: bots picked moves a Choice item locked them out of; a replacement knocked out by entry hazards was never
   replaced; in doubles two U-turners (or a U-turner and a fainted partner) with one reserve both waited for it. A fourth (2026-11-26): a
   Choice-locked bot whose only move scored below zero (Boomburst hitting its partner) chose Struggle, which is refused
   while a move is usable; fixed in both bots. Every deploy since runs 300 singles and 300 doubles; all clean. Still needs a person: trainer and player doubles, gyms and the League, trades and the auction house, evolution, breeding.
3. **Battle engine leftovers:** triples and rotation. (Illusion, Commander and Symbiosis: Round 6.)
4. **Items:** Z-Crystals only, which wait on the Z-Move decision in 5. (Moves and the Gen 8-9 held items are done.)
5. **Battle gimmicks:** Mega Evolution done (2026-11-26, unplayed; README "Mega Evolution"): holding its own stone,
   48 Megas; the MEGA button and Mega Ring since Round 4. Terastallization dropped. Z-Moves
   and Dynamax not decided. The new Legends Z-A Megas wait for their forms and models in the catalog. Followers can
   show their Mega form (Party > MORE > MEGA LOOK, `characters.battlemon_follow_mega`): the held stone's Mega, else the
   species' first; regional forms never.
6. **Storage and care:** Contests / Pokéathlon, Safari-style areas. (The Day Care is checked and complete, Round 6.) (Nicknames,
   named boxes with search, Pokérus on the Party list and friendship from walking are done, unplayed.)
7. **UI polish:** item icons are Pixelmon's 16x16 art on a dark tile (fine in bags, small on the Summary);
   the follower still shows the species name, not the nickname; MEGA LOOK does not show whether it is on (the
   server's reply says).
   The restyle itself is done (2026-11-25, **not seen in game yet**): every page uses the Esteria house style
   (`Core/Style.lua`: cards, headers, type stripes, gliding bars, fades, 3D turntables). Home has the lead's model over
   its habitat and the party as six models; Dex, Moves, Summary and the evolve prompt turn their models; the classic
   battle has house-style plates with an EXP bar, accent command buttons, type-tinted move buttons with tooltips, and
   entrance, hit-shake and faint animations; the pet-battle HUD (`BattlemonBattles`) has flat ink panels, easing health
   bars that flash on a hit, model portraits and an ease-in on start, and since 2026-11-27 the compact layout, docked
   chat and toasts (see "Play-test fixes"). Closing the classic battle mid-fight no longer stops with a Lua error (smoke
   test covers it).

### Not tracked before (code sweep, 2026-11-28)

Mainline features that were in no list above, each checked against the code (grep of `src/` and `addon/`). Items already
listed elsewhere (fishing, raids, Battle Tower, ranked clauses, Contests, berries, Safari, Z-Moves, Dynamax, Illusion,
evolution animation) are left out.

**Field and encounters**
- ❌ **Repel, Max Repel, Escape Rope** do nothing: they exist only as catalog items (Pickup can even hand them out).
- ✅ (2026-11-28) **Overworld weather in battle**: rain, snow or a sandstorm in the zone is on the field when a wild,
  trainer or PvP battle starts ("It is raining."), as from Gen 4, until a move or ability replaces it
  (`BattlemonMgr::CarryOverworldWeather`). Unplayed.
- ✅ (2026-11-29, Round 6) **Abilities' field effects**: Synchronize (wild nature), Static / Magnet Pull (Electric / Steel encounters more
  likely), Intimidate / Keen Eye (fewer weak encounters), Hustle / Pressure / Vital Spirit (higher levels), Cute Charm
  (opposite gender), Compound Eyes / Super Luck (wild held-item odds). Only Pickup, Honey Gather and the hatching
  abilities work outside battle.
- ❌ **Other encounter types** (hordes and Alpha / Boss wilds are done, see "Round 4"): SOS chains (Gen 7, calling
  allies for shiny and IV odds), Headbutt trees, Rock Smash and Sweet Scent in the field, Honey trees,
  roaming legendaries.
- ✅ (2026-11-29, Round 6) **Escape items in battle**: Poke Doll and Fluffy Tail.
- ✅ (2026-11-29, Round 6) **NPC in-game trades and gift Pokemon**, plus milestone rewards.
- ✅ (2026-11-29, Round 6, money and points; you still stay where you fell) **Blacking out** costs nothing and keeps you where you fell; the games take prize money and return you to the last
  Center (may be on purpose in an MMO, worth deciding).

**Pokemon and care**
- ❌ **Ability Capsule and Ability Patch** (switch between the two normal abilities; switch to the hidden one).
- ❌ **Affection** (Amie / Refresh / Camp / Picnic): petting, feeding and its battle perks (hanging on with 1 HP, shaking
  off a status, more crits, extra EXP).
- ❌ **Charms besides the Shiny Charm**: Oval Charm (eggs more often), Catching Charm (more critical captures), Exp. Charm.
- ❌ **Ribbons and marks** (Gen 8-9 marks that give a title).
- ✅ (2026-11-28) **Size**: every Pokemon has Scarlet/Violet height and weight scalars (0-255, a bell curve; height x0.8-1.2,
  weight follows it +-10%). The weight drives Low Kick, Grass Knot, Heavy Slam, Heat Crash and Sky Drop; the Summary
  shows its own height and weight and XS / XL / XXS / XXL. Models stand at true height next to a 1.80 m (5'11") human
  (`BattlemonOverworld.TrueScale`, kept within 0.3-6 m), in the wild, in battle, as a follower and at the pen; a wild
  sprite keeps its size into the battle and the catch. Unplayed.
- ✅ (2026-11-29, Round 6) **Form changes outside battle**: Rotom's appliances, Deoxys' meteorites, Shaymin's Gracidea, Giratina's Griseous
  Orb / Core, Kyurem's DNA Splicers, Necrozma's N-Solarizer / N-Lunarizer, Hoopa's Prison Bottle, the Reveal Glass,
  Zygarde's Cube, Oricorio's nectars, Furfrou's trims. The forms exist in the catalog; no item or NPC switches to them.
  (Battle forms, Megas and Relic Song are done.)
- ✅ (2026-11-28) **Gen 6+ party-wide Exp. Share**, on by default and switched in Options: everyone that fought gets the
  full EXP and the rest of the party half, with EVs for all; off, the Gen 1-5 split and held Exp. Share. Wild singles
  and doubles and trainer battles. Unplayed.
- ✅ (2026-11-28) **Pokemon cries**: see "Round 4".

**Battle screen**
- ✅ (2026-11-28) **Shift style**: see "Round 4".
- ✅ (2026-11-28) **Level-up stat gains**: a box on the right shows each stat's gain (+3), then the new totals, for
  battle, trainer and candy level-ups (`BM LEVELUP`, `UI/LevelUpToast.lua`). Unplayed.
- ✅ (2026-11-28) **Trainer card**: see "Round 4"; the Hall of Fame since Round 6 (no play time yet).
- ❌ **Battle videos and rental teams / Battle Box** (save a battle to watch; lock a team for link battles).

## Roadmap: MMO features (chosen 2026-11-26)

Features that make Battlemon a Pokémon game in an MMO world, beyond mainline parity. Sizes: S about a day, M a few
days, L a week or more. Update the status column as each one lands.

| # | Feature | Why it fits an MMO | Size | Status |
| --- | --- | --- | --- | --- |
| 1 | **Legendary raids**: a world-boss legendary that several players fight together in one battle, with a catch chance for everyone afterwards | Uses WoW raid groups; the strongest "MMO Pokémon" moment | L | ✅ 2026-11-30, built, not compiled or played (see "Legendary raids") |
| 2 | **Mass outbreaks**: a zone announces a swarm of one species for an hour, with higher shiny odds | Gets players gathering in the world; reuses spawns | S | ✅ 2026-11-26, unplayed (see "Wild rules from the games") |
| 3 | **Fishing encounters**: WoW fishing hooks water Pokémon by zone, with better rods as items | Hooks into a system players already use | M | ✅ 2026-11-28, unplayed: Pokemon rods instead of WoW fishing (see "Round 4") |
| 4 | **Day, night and weather spawns** from WoW's game time and weather | Makes the world feel alive; the spawn code already has zone rules | S–M | ✅ 2026-11-26, unplayed (see "Wild rules from the games") |
| 5 | **Masuda method and Shiny Charm**: higher shiny odds when the breeding parents have different OTs, and a Shiny Charm for completing the Dex | Builds on the new OT data and auction-house trading | S | ✅ 2026-11-26, unplayed (see "Wild rules from the games") |
| 6 | **Ranked PvP ladder** with seasons, level-50 flattening and standard clauses | A long-term goal for players | M | ✅ 2026-11-29, unplayed (Round 6) |
| 7 | **Battle Tower**: win-streak trainer battles that earn Battle Points to spend | Post-game for everyone | M | ✅ 2026-11-29, unplayed (Round 6; pays Battlemon Points) |
| 8 | **Wild Pokémon carry held items**, so Thief, Covet and Pickup matter and items feed the auction house | Fits the new WoW items | S | ✅ 2026-11-26, unplayed (see "Wild rules from the games") |
| 9 | **Daily and weekly Battlemon quests** (catch 5 Water types, beat 3 trainers) through the WoW quest log | A daily login loop | M | ✅ 2026-11-26, unplayed (see "Achievements, quests and walking") |
| 10 | **Berry farming in player housing**: plant, water and harvest berries | Uses the Housing systems | M–L | ✅ 2026-11-28, unplayed: Berry Soil, no watering (see "Round 4") |
| 11 | **WoW achievements** for catches, badges, Dex totals and shinies | Cheap, visible progress | S | ✅ 2026-11-26, unplayed (see "Achievements, quests and walking") |
| 12 | **Hatching by steps walked** instead of a timer, plus follower friendship from walking | Classic feel | S | ✅ 2026-11-26, unplayed (see "Achievements, quests and walking") |
| 13 | **Mega button and Key Stone**: choose when to Mega Evolve instead of it being automatic | Closes a known gap (Missing 5 and 7) | S | ✅ 2026-11-28, unplayed (Mega Ring as the Key Stone; see "Round 4") |
| 14 | **Breeding Pen in housing**: a plot where the player breeds Pokémon | Brings the Day Care home | S | ✅ 2026-11-28, unplayed (decor 40400 "Breeding Pen"; `src/BattlemonPen.cpp`) |
| 15 | **Fishing Pond in housing**: a permanent plot to fish up a rotating set of Pokémon | A reason to visit home every day | S | ✅ 2026-11-28, unplayed (decor 40402; see "Round 4") |
| 16 | **Pokémon item icons** through the client's icon pipeline | Polish for the new WoW items | M | ✅ 2026-11-26 (Pixelmon art, `tools/stage_item_icons.py`, see "Items"); unplayed |
| 17 | **DexNav**: list a zone's Pokémon, search one out, chains for shinies | Gives a reason to roam a zone hunting one species | S | ✅ 2026-11-26, unplayed (see "DexNav") |

Overlaps: 7 and 9 cover the post-game part of Missing 1; 13 closes the Mega button gap in Missing 5 and 7; 10, 14 and
15 depend on the housing plot system; 14 can reuse the breeding rules and egg flow (`BattlemonBreeding.cpp`), and 15 the
fishing encounters of 3.

## Housekeeping items

- **Never played in game** (each has a section in `TEST_GUIDE.md`): most restyled screens and their model framing, Mega
  Evolution and the Mega follower look, the held items in battle (Gen 8-9, Gems, Mega Stones), most move and ability
  effects, field effects, trainer battles / gyms / badges / obedience / rival / League, trainer and player doubles,
  wagers, EV gain, shop and bag items (EV items, mints, candies, Bottle Caps, stones, PP Ups, TMs), evolution prompts,
  friendship, Pokérus, storage (nicknames, boxes, search), trading, Wonder Trade, the auction house, breeding, DexNav,
  quests and achievements, the GM panel. Engine stability alone is covered by the fuzzer. Played: see the top of this
  file.
- **Housing Dev only.** Everything above is deployed to the Housing Dev realm (container `housing-stage`) and nowhere else. The deploy
  chain is in `G:\housing-build\stage\battlemon-20261125`: follower5 -> ev -> habitat -> stats -> hyper -> evo -> field -> field2 -> doubles
  (`deploy-<name>.py`; `--rollback` restores the previous binary; each deploy asserts the previous one is what is running),
  continued by admin, trainers, titles, league, switching, pp, extra, moves, fuzz (3 builds), items (2), wild, mega (2)
  follow, wowitems (4 builds: the TAKE OUT crash fix, the client-safe numbering) moninfo (the ball tooltip), wild (the wild rules), progress (achievements, quests, walking), dex,
  title, battleflow, round3, pacing, ballthrow, throwfx, orbfix, worldfix, catchhud (the doubles catch in the overworld
  HUD), follower2, hold (species hold, trainers), outbreak (the outbreak crash fix) and waterspots (water and extra spots, 2026-11-28;
  `deploy-waterspots.py --rollback` goes back to outbreak and deletes the spots), then `deploy-morespots.py` (SQL
  only: the 30,050-spot run). The 2026-11-26 deploy scripts
  take `--fuzz=N` (and `--verbose`) to run the fuzzer once at boot and read the report from the container's Server.log.
  The newer ones run 300 singles and 300 doubles on every deploy and roll back on a problem; they need WoW closed and
  nobody online (`--ignore-online=<guid>` for a character left flagged online by a crash).
- **Crash dumps:** a world server crash leaves a 3-5 GB core in `%TEMP%\wsl-crashes` on C:. It is the only stack trace
  (Server.log restarts empty); read it with gdb in a copy of the `housing-stage` image (`docker commit`, then
  `apt-get install gdb` as root) before deleting it. Several of them filled C: once and took Docker down.
- **SQL to apply on any other realm**, in this order. World (`data/sql/db-world/base`): `2026_11_25_00` to `_11`
  (shop_ev, habitats, shop_stats, shop_hyper, shop_evolution, level_mode, admin, trainers, follower_titles, shop_pp,
  tms, shop_held), then `2026_11_26_00_battlemon_moves_complete`, `_01_battlemon_learnsets_new_moves`,
  `_02_battlemon_items_gen9`, `_03_battlemon_shop_mega`. Characters (`data/sql/db-characters/base`): `2026_11_25_00`
  to `_05` (friendship_hyper_pokerus, evolve_offer, badges, league, pp_ups, storage) and
  `2026_11_26_00_battlemon_follow_mega`, `_01_battlemon_origin`; world also `2026_11_26_04_battlemon_wow_items`,
  `_05_battlemon_species_wild`, `_06_battlemon_progress`, `_10_battlemon_dexnav`, `2026_11_27_00_battlemon_capture_orb`, `2026_11_28_00_battlemon_wild_spots`;
  characters also `2026_11_26_02_battlemon_egg_steps`, `_03_battlemon_wonder_trade`, `_04_battlemon_auction`,
  `_10_battlemon_dexnav`, `_11_battlemon_wager_stake`. The roaming trainers in `2026_11_25_07_battlemon_trainers` were
  regenerated on 2026-11-27 (`tools/gen_trainers.py`); re-apply it. The
  characters changes must be in before the build runs. Housing Dev has all
  of them. Each client also needs `tools/stage_item_icons.py stage` + `install` (WoW closed) for the item icons; the
  dev client has them (`Registries/battlemon-icons-10af6efac764`).
- **WoW-item lessons (2026-11-26):** saving the inventory (`SaveInventoryAndGoldToDB`) inside a transaction
  committed with `DirectCommitTransaction` crashes the world server (item statements exist only on the async
  connection); `BattlemonMgr::CommitThen` commits async and refreshes afterwards. The client's registry overlay
  takes added rows only with ids 1-5000000 that stock does not use; `stage_item_icons.py` checks this before writing.
- **Wild levels** now come from the zone (`level_mode` 1, set by `_05_battlemon_level_mode`); before that every wild Pokémon followed the
  player's lead Pokémon and sat at level 1 for a new trainer. Zones with no rule in `battlemon_spawn_zone` still follow the party.
- **First play-test fixes (2026-11-25):** Summary stats page columns overlapped (base-stat number sat on the IV column), the Moves page cards
  covered the Change Moves button, "STOP FOLLOW" overflowed its button (now UNFOLLOW), and the gender glyphs showed as "?" (now Male/Female).
  Double battles ran in the first test. Hub, Teams, Dex, Bag, Shop, Moves and both battle HUDs were then rebuilt in the
  house style; they need an in-game look for overlap and model framing.
- Legacy owned Pokémon were re-rolled on Housing Dev (231 rows); any other realm still has all-31/Hardy rows.
- **GM panel** (2026-11-25): GM accounts get a GM PANEL rail row with live tuning of about 50 `.conf` options (saved in
  `world.battlemon_admin_option`), spawn rules, player tools (heal, ready, end battle, points, items, Pokémon, party
  level), world tools (who is online, test encounter, announce, shop prices, reload) and an audit log. See the README
  "GM panel" section. World SQL `2026_11_25_06_battlemon_admin` must be applied before the build runs.
- New config options (documented in `conf/mod_battlemon.conf.dist`): `Battlemon.PokerusOdds`, `Battlemon.HyperTrainLevel`,
  `Battlemon.Follower.Debug`.
- The `BattlemonBattles` addon source now lives in `addon/BattlemonBattles` (copied in from the package, with the doubles HUD); the package
  copies (client and server) and the dev client are in sync with it, and the package `manifest.json` entries were updated (the file was
  rewritten, so its formatting changed). `tests/test_addon.py` runs again and covers doubles.
- Dev client install: `python tools/sync_addon.py --install "<client>/Interface/AddOns/Battlemon"`, then copy `Data/Habitat.lua` by hand
  (the installer only copies source files).
- `tests/test_module_layout.py` now gets past the addon folder check but fails on a missing `assets/battle-effects/manifest.json`
  (assets that are not in this repo; pre-existing, unrelated to these passes).

## How to re-measure

- Moves/abilities: compare `battlemon_moves.function_code` and `battlemon_abilities.internal_name` against the literals
  in `src/BattlemonBattle.cpp`, `BattlemonMoveEffects.cpp`, `BattlemonAbilities.cpp`, `BattlemonHeldItems.h`.
- Habitats: `python tools/gen_habitats.py --report`.
- Rules that compile alone: `python tests/test_stats.py`, `test_statrules.py`, `test_helditems.py`, `test_evolution.py`, `test_doubles.py`.
- Addon flows: `python tests/test_addon.py <staged addon dir>` (stage with `tools/sync_addon.py --stage`).
- The battle engine itself (field effects, abilities, doubles resolution) cannot be compiled outside the server; it is checked by building
  the worldserver and, eventually, by playing.
