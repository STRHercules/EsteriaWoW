# Battlemon play-test guide

Everything here is deployed to **Housing Dev** (container `housing-stage`) and the **Dev client**
(`G:\3.3.5a - Dev`). None of it has been played by a person. Work top to bottom; each section says what to do and
what you should see. Tick a box when it behaves, and note anything odd next to it (a screenshot helps most for UI).

The bot fuzzer has already run about 4,000 random battles through the duel engine with no crash and no broken
HP / stat stage / PP bounds, so this guide spends its time on what only a person can judge: the screens, the models,
the prompts, the world, and whether the effects *feel* right.

## 0. Setup and the commands you will use

Log in to Housing Dev with a GM account (security 2+; ZACHGM works). Open the addon with `/bm` and the GM panel with
`/bm admin` (or the GM PANEL row at the bottom of the rail).

| What | How |
| --- | --- |
| GM mode, fly, speed | `.gm on`, `.gm fly on`, `.modify speed 5` |
| Teleport to an NPC by name | `.go creature name Marshal Corwin Hale` (any gym leader, steward or League name below) |
| Teleport to the test Center | `.go creature name Center Attendant` (Elwynn; heal, shop, Day Care, ball sealing) |
| Where am I | `.gps` |
| Start a wild battle now | `.battlemon wild` (or Home > FIGHT) |
| Spawn a world Pokemon here | `.bmo spawn <formId> [1 for shiny]`, then click it (form ids in section 13) |
| Inspect / remorph the world Pokemon you target | `.bmo inspect`, `.bmo remorph` |
| Follower | `.battlemon follow`, `.battlemon follow 3` (party slot), `.battlemon follow off` |
| Your Battlemon state | `.battlemon status`, `.bmo status` |
| Duel a player or bot near you | `.bmb duel` (target them), `.bmb accept`, `.bmb decline`, `.bmb forfeit` |
| Run the battle fuzzer | `.bmb simulate 200 singles 50` / `.bmb simulate 200 doubles 50` (administrators) |
| Reload the catalog | `.battlemon reload` (administrators) |
| Make a Battlemon WoW item directly | `.additem 965408 5` (965000 + catalog id; 408 is the Poke Ball, 406 Ultra Ball) |

The **GM panel** does the rest:

- **PLAYERS** (type ME): heal all, make FIGHT ready (skips the encounter cooldown), end a stuck battle, give points,
  give items (internal name and count, see section 13), give a Pokemon (name, Dex number or
  `#formId`, level, shiny), set the party level, grant / take / clear badges.
- **TUNING**: every live option. For testing set `Battlemon.EncounterCooldown` to 0 and, when you get to section 3,
  `Battlemon.WildDoubleChance` to 100. **Put both back afterwards** (RESET).
- **SPAWNS**: this zone's rule and PREVIEW of the likeliest spawns. **WORLD**: online list, test encounter, announce,
  shop prices, reload. **LOG**: the last GM changes.

Before you start: PLAYERS > give yourself 50000 points, grant all eight badges (so the level cap is 100 and nothing
disobeys), and give a few Pokemon at level 50 (suggestions in each section).

---

## 1. The addon screens (restyle)

Open each page from the rail. For every page: nothing overlaps, no text is cut off, the 3D models are centred in
their boxes and turn, type badges are readable.

- [ ] **Home**: lead model above (not over) its name and types; the party as six models; badge case and level cap.
- [ ] **Party**: 9-row collection list, search box, Sort, `< ALL BOXES >` browser (right-click renames a box), six
      party cards with icon / name / level; footer SAVE PARTY, STATS, MOVES, ITEM, FOLLOW, TRADE, MORE.
- [ ] **Party > MORE**: NICKNAME, TO <box name>, FAVORITE, MEGA LOOK (section 4), BALL UP (section 9).
- [ ] **Summary (STATS)**: stats page columns line up (base / IV / EV), moves tab with PP and PP Ups, ITEM and FOLLOW.
- [ ] **Moves**: preview model centred; moves show type, category and power (no "NORMAL - - Pow 80" gaps).
- [ ] **Dex**: models turn. ENTRY / DATA / WILD tabs over the text: DATA has abilities (hidden one marked), gender,
      catch rate, growth, egg groups and steps, EV yield and the evolutions both ways (Eevee lists its stones); WILD
      has "Found in", time (Hoothoot: mornings and nights), weather (Snorunt: snow), wild held items (Shellder: Pearl
      50%, Big Pearl 5%) and a legendary note (Mewtwo). Mega forms say "only in battle" and are left out of the
      totals; the header shows "Shiny Charm X / Y". Long lists may not fit the card: say which species.
- [ ] **Bag**: seven pocket tabs (count beside each), FROM WOW BAGS top right, TAKE OUT 1 / TAKE ALL on the
      SELECTED card; nothing overlaps the Bottle Cap / PP Up pickers.
- [ ] **Shop**, **Teams**: lists scroll, buttons fit.
- [ ] **Learn prompt** (level a Pokemon with four moves, section 8): "Forget X" buttons with a stats line, Don't learn.
- [ ] **Evolve prompt** (section 8): Evolve! / Not now, the models.
- [ ] Battle screen (section 2): your Pokemon stands on its platform and does not cover "What will ... do?".

## 2. Wild single battles and catching

- [ ] `.battlemon wild`: the battle opens, the foe appears, moves show PP; use a move, switch, use a bag item.
- [ ] Click a world Pokemon (`.bmo spawn 37` makes a Pikachu next to you): the same battle starts and the world
      Pokemon can't be clicked again until it ends.
- [ ] Win: EXP message, then the catch prompt (throws left); catch it -> "Gotcha!", it is in the Party list.
- [ ] Skip the catch: the battle ends, the world Pokemon despawns.
- [ ] Run away; lose a battle (everything faints) -> "You blacked out", fainted Pokemon stay down until healed.
- [ ] **Ball Fetch**: give yourself a Yamper (Dex 835; check the Summary says Ball Fetch, give another if it rolled Rattled)
      holding nothing, in the party. Fail a catch
      -> "<Yamper> fetched the Poke Ball!" and the ball is back in the bag (once per encounter).
- [ ] Wild levels follow the zone (Elwynn low, Northrend high), not your lead.
- [ ] No **Mega** form ever appears in the wild (watch for "Mega ..." names over a few dozen encounters; SPAWNS >
      PREVIEW should never list one).

### 2b. Catching, running and items (round 3, deployed 2026-11-27)

- [ ] Mid-fight ball: the ball wobbles 0-3 times with a pause each, then "Gotcha!" or a near-miss line; a miss gives
      the foe its turn. Now and then a critical capture: one wobble and caught (more likely the more you have caught).
- [ ] RUN from a faster wild Pokemon: sometimes "Can't escape!" and the foe attacks; each try gets easier.
- [ ] RUN with a shiny standing: a popup asks first; Cancel keeps the battle.
- [ ] Trainer, gym and player battles: RUN / the HUD leave button refuses ("Can't run").
- [ ] Wild doubles: use a potion on either of your Pokemon; throw a ball at the left or right foe; a caught foe
      leaves and the battle goes on against the other.
- [ ] Trainer doubles: the bag works; a player duel never shows the bag.
- [ ] Right-click a Poke Ball item in your WoW bags (TAKE OUT from the Bag screen makes some) with a wild Pokemon
      targeted: one ball is used and thrown, the same as `/bm throw`. If the client says EsteriaRetailUI was blocked,
      you were flagged in combat (the Esteria Inventory's right-click is not secure); wait a few seconds or use the
      ball from an action bar slot. With nothing targeted it goes into the
      Battlemon bag as before.
- [ ] The catch toast (a small card under the top of the screen, not a wide banner) follows every throw, in battle or
      out: "Throwing Great Ball..." with the ball's icon, a pip lights per wobble, then green "Gotcha!" or orange
      "... broke free!". A battle opening or closing plays a short letterbox cut, and the HUD fades in.
- [ ] `/bm throw` with a wild Pokemon targeted (30 yards), all in the world before any battle: your character throws,
      the red-and-gold orb flies to it, the Pokemon vanishes into the orb, the orb rocks once per wobble with the
      lines in chat. "Gotcha!" ends it there (no battle, the Pokemon is in your collection); on a miss it pops back
      out and the battle starts ("noticed you"), with balls less likely to work for the rest of that battle.
- [ ] Wager duel (two characters): in the duel lobby cycle Wager to Gold, type 100, duel; the other accepts. The
      winner gains 200 gold, the loser is down 100. Pink slip: the other side picks one of their boxed Pokemon on
      accepting; the winner keeps both. Items: the stake count of that item moves. Attack the other in WoW mid-duel:
      draw, stakes back.

## 3. Wild double battles

TUNING: `Battlemon.WildDoubleChance` = 100, `Battlemon.EncounterCooldown` = 0. Have at least two healthy Pokemon in
the party.

- [ ] `.battlemon wild` (and clicking a world Pokemon): "A wild X and a wild Y appeared!", the doubles HUD titled
      **Wild Pokemon** with **Run away**, four models on the field (two of yours, two wild).
- [ ] Pick a move and a target for each of your two Pokemon; spread moves (Earthquake, Surf) hit both foes.
- [ ] One of yours faints with a reserve left -> you are asked to send one in; with none left the spot stays empty.
- [ ] Win: EXP for both foes; once the last move has played, the catch prompt for the first uncaught foe opens in the
      overworld HUD (pet-battle mode; never the classic window), then for the second. Then the battle ends (points, a
      ball) and the HUD closes.
- [ ] A Pokemon faints and you pick its replacement: the Change Pokemon list closes on its own.
- [ ] On a slope, all four models stand on the ground, none sunk into the hill.
- [ ] Run away from a double: "Got away safely!", no rewards, the world Pokemon can be clicked again.
- [ ] Lose a double: blackout as in singles.
- [ ] With only one healthy Pokemon in the party you always get a single battle.
- [ ] Reset both options afterwards.

## 4. Mega Evolution and the Mega follower

PLAYERS: give `Charizard` (or `#8`) level 50 and give the item `CHARIZARDITEY` x1; Party > ITEM > give it the stone.
Also try Gengar (`#160` + `GENGARITE`), Kangaskhan (`#190` + `KANGASKHANITE`) and Rayquaza (`#590`, it needs to know
Dragon Ascent: set it in the move manager if its pool has it).

- [ ] Shop lists all 47 Mega Stones (500 points each); they can be given to a Pokemon (the item picker lists them).
- [ ] In a battle, on the first round it attacks: "Charizard's Charizardite Y is reacting!" then "Charizard has Mega
      Evolved into Mega Charizard Y!". **The model changes to the Mega model** (world actors and the HUD portrait).
- [ ] Mega Charizard Y's Drought starts sun right away (an ability that fires on Mega Evolving).
- [ ] It hits harder / is faster as the Mega (stats), and its type matches the Mega (Mega Charizard X is Fire/Dragon).
- [ ] Switch it out and back in: still Mega. Only **one** Mega per side per battle (a second stone holder stays normal).
- [ ] After the battle it is the normal form again in the Party list and Summary.
- [ ] A Galarian Slowbro holding Slowbronite does **not** Mega Evolve.
- [ ] Trainers: Mega Evolution also works in a trainer battle and a double battle.
- [ ] **Mega follower**: select the Charizard, MORE > MEGA LOOK -> "Charizard will follow you as Mega Charizard Y."
      If it is your follower it re-appears as Mega Charizard Y right away; FOLLOW it otherwise. MEGA LOOK again ->
      "usual form" and it changes back. Holding Charizardite X shows Mega Charizard X instead.
- [ ] MEGA LOOK on a Pokemon without a Mega (Pikachu) -> "has no Mega form to show."

## 5. Held items

Buy from the Shop (Held items) and give with Party > ITEM. Battle a trainer or wild Pokemon to see each work.

- [ ] Item picker lists every holdable item you own (Gen 8-9 items, Gems and Mega Stones included); TAKE gives it back.
- [ ] **Booster Energy** on a Paradox Pokemon (Great Tusk `#1525`, Iron Treads `#1531`): "used its Booster Energy to
      activate its Protosynthesis!" with no sun.
- [ ] **Covert Cloak**: moves' added effects (burn, flinch, stat drops from damaging moves) never land on the holder.
- [ ] **Loaded Dice**: Bullet Seed / Rock Blast / Icicle Spear "Hit 4 times" or 5, never 2-3.
- [ ] **Clear Amulet**: Intimidate and Growl don't lower the holder's stats.
- [ ] **Mirror Herb**: when the foe uses Swords Dance, "used its Mirror Herb..." and the holder gets +2 Attack too.
- [ ] **Punching Glove**: punches (Mach Punch, Ice Punch) hit a bit harder and don't trigger Rocky Helmet / Rough Skin.
- [ ] **Ability Shield**: a foe's Skill Swap / Gastro Acid fails against the holder.
- [ ] **Quick Claw**: sometimes "Quick Claw let it move first!" and the slower holder acts first.
- [ ] **Gems** (Fire Gem on a Fire move): "The Fire Gem strengthened Flamethrower's power!", then it is gone.
- [ ] Earlier items still behave: Choice Band locks the move, Life Orb costs HP, Leftovers heals, Focus Sash holds on,
      berries are eaten at the right moment.

## 6. Moves and abilities worth eyeballing

These are new or changed. The fuzzer already shows they run; you are checking they read and feel right. Use moves
your test Pokemon can learn (the move manager shows the pool), or watch trainers use them.

- [ ] **Beak Blast**: "started heating up its beak!" at the start of the round; a contact hit on it burns the attacker.
- [ ] **Sucker Punch / Thunderclap**: fail against a foe that uses a status move or switches; work against an attack.
- [ ] **Upper Hand**: only works when the foe is about to use a priority attack.
- [ ] **Me First**: copies the foe's coming attack at 1.5x; fails if the foe already moved or is using a status move.
- [ ] **Uproar**: three turns locked in; nobody can fall asleep meanwhile (Spore fails); sleepers wake.
- [ ] **Sky Drop**: carries the foe up ("held in the sky", it can't act), drops it next turn; fails on 200 kg+.
- [ ] **Mat Block** (first turn out only), **Crafty Shield**, **Wide Guard**, **Quick Guard**: they protect the side
      (Wide Guard used to act as a plain Protect).
- [ ] **Teatime** (everyone eats their berry), **Natural Gift** (type and power from the berry, the berry is used),
      **Grudge**, **Rage**, **Conversion 2**, **Retaliate** (doubles after a teammate fainted last turn), **Round**.
- [ ] **Relic Song** on Meloetta (`#970`): it changes to Pirouette Forme and back.
- [ ] **Water Shuriken** on Ash-Greninja (`#988`): hits exactly 3 times.
- [ ] **Abilities**: Quick Draw, Delta Stream (Mega Rayquaza: Flying weaknesses gone), Battle Bond (+1 Atk/SpA/Spe after
      a knockout), Illuminate / Keen Eye (accuracy can't drop), Receiver (doubles: takes a fainted ally's ability).
- [ ] Anything else that looks wrong in a battle log: note the move, the Pokemon and the message.

## 7. Trainers, gyms, badges, rival and the League

Clear your badges first (PLAYERS > clear badges) to test the progression from zero.

- [ ] Roaming trainers: one per graveyard (Wetlands has a single one), one beside inn stable masters (Goldshire), and
      some out in the wild; no two share a name or a look.
- [ ] A **roaming trainer** near a graveyard (e.g. Elwynn, Northshire): talk, challenge to a single battle and to a
      double battle; it fights back sensibly; a win pays points and 1.5x EXP; a rematch is refused for an hour.
- [ ] **Gym 1**: `.go creature name Marshal Corwin Hale` (Alliance, Goldshire) or `Brakka the Unbroken` (Horde, Razor
      Hill). The double battle option is not offered. Win -> Hearthstone Badge, cap rises to 25 (Home shows it).
- [ ] Badges go in order: gym 3 refuses you without badge 2.
- [ ] **Obedience**: a Pokemon above your cap sometimes "won't obey" / "is loafing around", and gains no EXP.
- [ ] **Rival**: after a new badge, Elise Hartwell / Jin'zo Swiftspear appears beside you for five minutes and battles
      only you (GM panel: SUMMON RIVAL for a quick test).
- [ ] Gym leaders 2-8 (table in the README "Trainers, gyms and badges"); a **Steward** stands beside each (heal, shop,
      party, Day Care).
- [ ] **League** (grant all badges): `.go creature name Frostwarden Kaelira` (Argent Tournament Grounds). Stages in
      order, damage carries over between battles, losing restarts at stage 1, beating Grand Champion Sorrelia
      Brightwind -> Hall of Fame, Master Ball, server announcement, Champion title on Home.

## 8. Growth: EXP, EVs, friendship, items, evolution

- [ ] Wins give EXP and EVs (Summary EV column rises); Macho Brace / Power items speed EVs; Exp. Share holders share.
- [ ] Shop items from the Bag: Rare Candy and Exp. Candies (level up, learn prompt, evolve prompt), mints (nature
      stat colours change), Bottle Caps (Hyper Training at level 50+), vitamins / EV-lowering berries, PP Up / PP Max
      (Summary shows the PP Ups), Ethers / Elixirs in battle.
- [ ] **TMs**: use TM26 Earthquake from the Bag on a Pokemon that can learn it -> learn prompt; the TM is not used up.
- [ ] **Evolution**: by level (prompt after the battle; Not now asks again later), by stone from the Bag (at once),
      by trade (section 10), by friendship (Soothe Bell helps); Everstone blocks it.
- [ ] **Friendship / Pokerus**: Pokerus shows `PKRS` on the Party list; it spreads in the party after battles.

## 9. Storage and the collection

- [ ] Search by name, nickname, species, type and held item; Sort.
- [ ] NICKNAME (12 characters, empty clears it); the nickname is the battle name too.
- [ ] TO BOX moves a Pokemon to the box being viewed; rename a box (right-click its name); FAVORITE stars it.
- [ ] **OT and Met** (Summary, INFO page): catch something new, the Original Trainer is you and Met reads like
      "Ultra Ball · caught at Lv.12 · Elwynn Forest · 2026-11-26". A hatched egg says hatched; the GM panel's gift says
      from a GM; an old Pokemon says "met before records were kept".
- [ ] **BALL UP** (Party > MORE, a Pokemon that is not in the party): it leaves the collection and a ball appears in
      your WoW bags, named after the ball it was caught in ("Ultra Ball: Pikachu", "Shiny ..." for a shiny). A party
      member is refused ("Take it out of your party first"), and so is anything mid-battle.
- [ ] Ball two of the same species: two separate ball items that do not stack. Hover each one: under the item text
      (a moment after the first hover) the name / nickname, shiny, level, gender, nature, ability, held item, the six
      stats with IV / EV (31s in green), moves, OT and "Caught in <ball> at Lv. N, <date>".
- [ ] The same details on the ball in the trade window (both sides), in a mail attachment, on an auction house
      listing, in the bank, and on a shift-clicked chat link of it.
- [ ] Right-click a ball: the Pokemon is back in the collection with its moves, IVs, nickname, held item and OT.

## 9b. Bag items as WoW items

- [ ] Bag > MEDICINE > Potion > TAKE OUT 1: a "Potion" item in your WoW bags, the Battlemon bag count goes down by one.
      TAKE ALL moves the stack (as many as fit; the rest stay).
- [ ] Right-click the WoW item: it goes back into the Battlemon bag. Take several kinds out, then FROM WOW BAGS:
      all of them go back in one go.
- [ ] Trade window: hand a Battlemon item to another character; mail one; list one on the auction house and find it
      under its category (Potion under Consumable > Potion, an Oran Berry under Food & Drink, a TM under Scroll, a
      sealed Pokemon under Miscellaneous > Pet), buy it on the other character, right-click it in.
- [ ] Vendors refuse them (no sell price); a sealed ball cannot be destroyed from the bags.
- [ ] Icons: Battlemon items in the WoW bags show their Pixelmon picture (not a red "?"), a sealed Pokemon shows its
      ball, the Bag screen lists items with their icons, and a Pokemon holding an item has the small held-item badge
      on its portrait (Party list, party cards, Teams).
- [ ] Mid-battle, TAKE OUT and right-click are refused ("Finish your battle first.").

## 10. Trading (needs a second character, can be a second client)

- [ ] `/bm trade <player>` (or Party > TRADE with them targeted): invite, both offer, both confirm, swap happens.
- [ ] Changing an offer clears both confirmations; you can't trade away your last Pokemon.
- [ ] A trade-evolution Pokemon (Haunter, Kadabra; or holding Metal Coat for Onix) offers to evolve on arrival.
- [ ] After a trade the Summary still shows the first trainer as Original Trainer.
- [ ] The WoW route: BALL UP a Pokemon, trade (or mail, or auction) the ball, the other character right-clicks it and
      owns it, OT unchanged.

### 10b. Wonder Trade (deployed 2026-11-27)

- [ ] The WONDER TRADE row in the main window's rail (or `/bm wonder`, or Party > TRADE with no player targeted)
      opens Wonder Trade with your collection.
- [ ] Alone: pick a Pokemon, WONDER TRADE. "Looking for another trainer" shows; within about 10-25 seconds a Pokemon
      arrives from the reserve. The result card shows it, its level, moves, `OT:` and `From: the Wonder Trade reserve`.
- [ ] The first reserve Pokemon are the server's seed: OT "Wonder Trade", levels 5-60, never a legendary or mythical.
- [ ] STOP WAITING before the reserve answers: "Wonder Trade cancelled." and you keep your Pokemon.
- [ ] Two characters press WONDER TRADE within a few seconds of each other: they swap with each other (`From:` is the
      other character, `OT:` is whoever first caught it), not with the reserve.
- [ ] The Pokemon you gave is gone from your party/box; one from the party leaves its slot to the newcomer.
- [ ] A trade-evolution Pokemon received this way offers to evolve; a following Pokemon you gave away stops following.
- [ ] You never get back a Pokemon you put in yourself. Starting a battle while waiting cancels the Wonder Trade.
- [ ] GM panel: `Battlemon.Trade.Wonder` 0 turns it off ("Wonder Trade is turned off on this server.").

### 10c. Battlemon Auction House (deployed 2026-11-27; needs two characters)

Character A lists, character B answers. Gold is delivered by mail (check a mailbox); Pokemon land in storage.

- [ ] The AUCTION HOUSE row in the main window's rail (or `/bm ah`) opens the house: BROWSE, SELL, MY LISTINGS, DELIVERIES. Search filters by name or seller; the kind
      button cycles all / for sale / for trade / bounty.
- [ ] SELL lists only Pokemon in storage, never party ones. A: pick one, type a price (e.g. `1.5` gold), POST
      LISTING. It vanishes from A's Party/box, can't be traded, sealed or released, and stops following.
- [ ] B: BROWSE, pick it, BUY FOR ... B's gold drops, the Pokemon is in B's storage. Within about 10 seconds A gets a
      "Battlemon auction: sold" mail with the gold (A can be offline; they get it at next login).
- [ ] B without enough gold: "You need ..." and nothing changes. Two quick clicks on BUY buy it once.
- [ ] A: SELL > FOR TRADE, type a species (and optionally a level, shiny, form), post. B: pick it, only matching
      storage Pokemon appear, OFFER SELECTED. B's offer is held (gone from B's box); B can WITHDRAW OFFER to get it back.
- [ ] A: MY LISTINGS, pick the trade listing, pick an offer, ACCEPT OFFER: the two Pokemon swap; any other offers
      go back to their owners, who are told in chat.
- [ ] A: SELL > BOUNTY, species + reward, POST: A's gold drops at once. B hands over a matching storage Pokemon
      (HAND OVER): A has it, B gets the reward by mail. A Pokemon that does not match is refused.
- [ ] CANCEL LISTING returns the Pokemon (and any offers), or mails a bounty's reward back.
- [ ] Expiry (48 hours; to test quickly, `UPDATE battlemon_auction SET expires_at = 1 WHERE state = 0;` in
      housing_dev_characters, then wait 10 seconds): the Pokemon and offers go home, bounty gold is mailed back.
- [ ] DELIVERIES lists the last week: sold / bought / traded / expired, with "on its way by mail" or "mailed".
- [ ] Restart the worldserver with listings up: they are all still there; a sale bought just before the restart
      still pays out (one mail, not two).

## 11. Breeding and the Day Care

- [ ] Center Attendant > "Visit the Pokemon Day Care": leave two compatible Pokemon (or one with a Ditto, `#220`).
- [ ] Come back later (TUNING `Battlemon.Breeding.EggIntervalSeconds` low makes it quick): an egg; hatch it from the
      same menu; the baby has egg moves and inherited IVs; Everstone / Destiny Knot work.

## 11b. Wild rules: day / night, weather, held items, outbreaks, Shiny Charm

Server time decides the period: morning 04-10, day 10-20, night 20-04. GM panel > SPAWNS has the knobs
(`time_rules`, `weather_boost`, `outbreak_*`; hover a box for what it does).

- [ ] At night, FIGHT a few times in a zone with Normal/Flying/Bug types: night Pokemon (Hoothoot, Spinarak) can turn
      up; by day they don't. Set `time_rules` to 0 and they appear at any time.
- [ ] In a zone with weather (Dun Morogh snow, Elwynn rain), set `weather_boost` to 10: snow brings Ice types
      (Snorunt) more often. Put it back to 3.
- [ ] Held items: catch a few Pokemon that hold things in the games (Chansey, Pikachu, Shellder, Snorlax); now and
      then the catch says "<name> was holding <item>." and the item is on the Summary.
- [ ] Outbreaks: `.battlemon outbreak Pidgey` in your zone: a world announcement; FIGHT a few times, Pidgey is about
      40% of encounters and of the world creatures there; `.battlemon outbreak` shows the minutes left;
      `.battlemon outbreak stop` ends it with an announcement. With `outbreak_every` at 120 one starts on its own.
- [ ] `.battlemon status` shows "Pokedex: X of Y species". Give yourself `SHINYCHARM` (GM panel > items) and the
      Bag's KEY ITEMS shows it; shinies get likelier (hard to see at the default odds).
- [ ] Masuda Method: breed two Pokemon whose OTs differ (one traded from another character, or bought from the
      auction house); nothing to see unless a shiny hatches, but the Day Care must work as before.

## 11c. Achievements, quests, eggs by steps, friendship from walking

- [ ] Achievements (needs the client install, `tools/stage_achievements.py`): press Y, a **Battlemon** category with
      23 achievements in series. On login you get the ones your progress already earned (a catch, badges...). Catch
      a Pokemon: "Gotcha!" if you didn't have it.
- [ ] Quests: the Center Attendant (and a gym Steward) has a yellow "!": two Battlemon Daily quests, one type quest
      and two Battlemon Weekly quests. Accept, catch / win / walk: the quest log counts ("Pokemon caught: 2/5"); turn
      in for the item (a WoW item; FROM WOW BAGS puts it in the Battlemon bag), gold and Battlemon Points.
- [ ] Walk quest: with a follower out, walk or ride 100 yards: "Hundreds of yards walked with your follower: 1/20".
- [ ] Eggs: get an egg at the Day Care, then walk / ride (a Magikarp egg is about 1,300 yards). `.battlemon status`
      shows the steps left. It hatches on its own ("Oh? Your egg is hatching!"); not on a flight path, not mid-battle.
      A Pokemon with Flame Body in the party halves it. TUNING `Battlemon.Breeding.YardsPerStep` 0.1 makes it quick.
- [ ] Friendship: the follower's Friendship (Summary) goes up a point every 128 yards walked together.

## 11d. DexNav

Needs the world and characters SQL `2026_11_26_10_battlemon_dexnav.sql` and a relog.

- [ ] After login a **DexNav** is in your bags (Poke Radar icon). Destroy it and relog: it comes back.
- [ ] Right-click it (or put it on the action bar and press it): the DEXNAV page opens with the zone name and the
      Pokemon that can appear here now, each with a chance. Ones you caught are gold, ones you searched for blue, the
      rest "???". In another zone, or at night, the list changes.
- [ ] `/bm dexnav` opens the same window without the item. It is its own window, not a page of the main one; its
      `-` button folds it into the small radar (DEXNAV on the radar unfolds it, the radar's X puts it away).
- [ ] Pick one, SEARCH (or double-click the row): chat says "<name> Lv.N: 38 yd left" and a red flag shows on the
      minimap and world map. The page folds away into a small radar at the top of the screen (drag it anywhere): the
      dot and the text follow as you turn and walk. DEXNAV on it reopens the page, STOP ends the search.
- [ ] Walk to it: only you see it (a second character standing next to you does not). Click it: a wild battle at
      the level it showed. After the battle the page says "Battled! Search the same Pokemon again...".
- [ ] Search the same species again: the chain at the bottom goes up by one; pick another species and it starts over.
      The row's "Search Lv." counts every search and survives a relog.
- [ ] STOP takes the find and the flag away. An untouched find disappears after five minutes ("It wandered off").
- [ ] Refused: in a dungeon ("only works out in the open world"), mid-battle or in combat ("Finish your battle
      first").

## 11e. Water spots and the emptier zones

- [ ] Stand at a lake or coast (Elwynn's Crystal Lake, Loch Modan's lake, Wetlands, Azshara or Stranglethorn coast):
      Pokemon float in the water near the shore, and they are swimmers or amphibians (Magikarp, Tentacool, Goldeen,
      Psyduck), never Pikachu. None hovers high over the water, none sits on the bed. `.go creature 9833277` takes you
      to one on Crystal Lake.
- [ ] Water Pokemon swim about (a few yards around their spot) and never climb out onto the shore.
- [ ] Swim further out and dive: Pokemon swim a few yards under the surface, and next to underwater murlocs and naga
      (Zangarmarsh, Darkshore, Azshara coasts).
- [ ] Swim up to one and battle it: both Pokemon stand on the surface, not under it; catching works as on land.
- [ ] On land, wild fish no longer turn up (no Magikarp on a hill); amphibians still can.
- [ ] Blasted Lands, Badlands, Tanaris, Hellfire Peninsula, Shadowmoon Valley, Eastern Plaguelands and Silithus have
      wild Pokemon every hundred yards or so now (they had almost none); none stands in a town, on a cliff face or
      inside a rock. A zone feels about like Elwynn Forest.
- [ ] Wait for a world Pokemon to change species (8-15 minutes): one in water stays a swimmer.

## 11f. Size, Breeding Pen, weather, Options (built 2026-11-28)

- [ ] True size: stand next to wild Pokemon. A Pikachu (0.4 m) comes up to your knee, a Snorlax or Onix towers over
      you (at most about three times your height), a Joltik is small but still clickable. Two of the same species
      differ a little in size. Battle one: it is the same size in battle as it was in the world.
- [ ] Catch it and open its Summary: Height / Weight shows its own numbers (not the Dex's), sometimes with XS or XL.
- [ ] Your follower is its true height too, but never taller than about you.
- [ ] Low Kick / Grass Knot hit a heavy Pokemon harder than a light one of the same species list (weight drives them).
- [ ] Weather: in a zone where it is raining (or snowing, or a sandstorm), start a wild battle: the log says "It is
      raining." and Water moves are stronger. A trainer battle and a duel there start with it too. In clear weather
      nothing changes.
- [ ] Catching: knock out a wild Pokemon and keep throwing: there is no "x/3 throws left" any more; it ends when you
      leave or run out of balls.
- [ ] Level up in a battle: a box on the right shows "+2 Attack" style gains for a moment, then the new totals; a click
      skips ahead. A Rare Candy shows it too.
- [ ] Exp. Share (Options, on by default): a party member that sat out gets about half the EXP of the fighter. Switch it
      off: only the fighter (and a held Exp. Share) gets EXP.
- [ ] OPTIONS page (left rail): every button changes its value and the change does something: Battle speed Fast
      shortens the pauses between attacks; Battle transition off skips the curtain; Catch toasts off hides the cards;
      Follower off sends your follower away, on brings your lead; World announcements off hides outbreak lines; New
      moves "Never learn" skips the forget-a-move prompt; Evolution "Always" evolves without asking; Battle music off is
      silent; UI sounds off stops the clicks; Window scale changes the window size; Reduce motion stops the slides;
      Separate windows splits the pages; Window positions recentres them. Settings survive /reload and relog.
- [ ] Nickname after catch: catching a Pokemon offers a name box; a name shows in the Party list, "No thanks" skips it.
- [ ] Breeding Pen: in your house, place "Breeding Pen" (Collections) and use it. Leave two compatible stored Pokemon
      (say two Magikarp of each gender): both appear walking at the pen. "How are they doing?" says how they get along
      and when the next egg comes (about an hour for Magikarp). Come back later (or log out): eggs are waiting, up to
      three; "Collect" moves them to your eggs. Taking a parent back also collects. An incompatible pair (two males)
      says why and makes nothing.

## 11g. Round 4: Trainer Card, cries, Shift, Alphas, Mega, rods, housing (deployed 2026-11-28)

Restart WoW (the client exe changed for the Healing Machine preview). PLAYERS > give yourself points first.

- [ ] Trainer Card (Battlemon window): your character model, badges, Dex seen / caught; change the theme, title, motto
      and showcase, LINK IN CHAT; another player clicks the link. Right-click a player's portrait > Battlemon.
- [ ] Cries: a wild Pokemon appearing, yours being sent out, a faint, the Pokedex CRY button; Options toggle mutes them.
- [ ] Options > battle style Shift: in a trainer battle, a faint announces the next Pokemon; switch or Keep.
- [ ] Alphas (red, huge) and Bosses (very large) in the world; their battles are harder and catches rarer. Hordes:
      several of one species together.
- [ ] MEGA: buy a Mega Ring and a Mega Stone in the shop, give the stone to its Pokemon. In battle "Mega Evolve" shows
      above the moves; turn it on, pick a move: it Mega Evolves first. Without the ring, or after one Mega, no button.
- [ ] Rods: buy an Old Rod, face a lake, `/bm fish` (or TAKE OUT the rod and right-click it): cast animation, bobber,
      "Oh! A bite!", a battle with a water Pokemon. Facing land: "Face some water to fish in."
- [ ] Housing (Collections tab): place Berry Soil, plant a berry; it shows a sapling after an hour and a berry bush
      after four (use it to refresh the model); pick the berries. A guest can look but not plant or pick.
- [ ] Place a Pokemon Fishing Pond; use it with a rod in the Battlemon bag: a battle with one of its hidden stock.
- [ ] Place a Healing Machine (preview shows while placing); use it with a hurt party: a ball sits in an imprint for
      each Pokemon, they flash, then "Your party has been treated".

## 11h. Round 5: pen pair, egg items and Egg Box, Trainer Card, Options (deployed 2026-11-29)

- [ ] Breeding Pen: walk up to your pen without using it (also after a server restart): the pair is already walking
      there. Swap a parent: the pair at the pen changes.
- [ ] Eggs: Collect at the pen: "N in your bags, M in your Egg Box"; Pokemon Egg items appear in the WoW bags (egg icon).
      Hover one: a hatch line ("It moves around inside sometimes...") and yards / minutes left. Walk: the yards drop.
- [ ] EGG BOX page (Battlemon window, or right-click an egg item): eggs collected before today are in the box. Carry
      one (an item appears) and Store one (the item goes); a full box refuses. Only carried eggs hatch.
- [ ] Trade or mail an egg item to an alt: its tooltip still works there, and it hatches for the alt.
- [ ] Trainer Card: Save card twice in a row: the showcase stays what you picked (it used to flip between two sets).
      Try Theme (12), Band (Solid / Fade / Glow), < > to turn your model, Partner (shown big at your feet); relog.
- [ ] Options: no row overlaps another and nothing runs past the bottom, at 100% and 120% window scale.

## 11i. Round 6: the last mainline gaps (deployed 2026-11-29)

GM tools help: PLAYERS > give items (balls, nectars, key items) and Pokemon; TUNING for anything slow.

- [ ] Escape: in a wild single and a wild double battle, use a Poke Doll / Fluffy Tail from the bag: "You used the
      Poke Doll!" and the battle ends. A Hardcore Nuzlocke refuses it.
- [ ] Special balls: the HUD lists them (the catch prompt pages when there are many). Quick Ball on turn one, Timer
      Ball late, Net Ball on a Water type, Dusk Ball at night, Dive / Lure Ball after `/bm fish` catch more often; a
      Friend Ball catch shows high friendship on its Summary.
- [ ] Abilities: Zoroark with Illusion comes in looking like your last Pokemon until hit; in a double battle a
      Tatsugiri beside Dondozo goes in its mouth (Dondozo +2 everything); Symbiosis passes its item to an ally that ate
      a berry.
- [ ] Lead abilities: a Synchronize lead makes wild Pokemon share its nature (check a catch's Summary); Static lead
      and the Fight button: more Electric types.
- [ ] DexNav: water species say "Water"; searching one by a lake puts it on the water, away from water it tells you
      to go to water. The Fight button while swimming gives swimmers. The DexNav is now a 50-species milestone.
- [ ] Blackout: lose a wild battle and a trainer battle: "In the panic you dropped Xg Ys and N Battlemon Points."
- [ ] Day Care (Center attendant): leave a party Pokemon (not your last), walk a few thousand yards, take it back:
      the fee, and "It grew by N levels", with its new moves.
- [ ] Gift trainers / traders: talk to roaming trainers until one offers a gift (once each) or a trade (daily, wants a
      species from its zone; pick a boxed one). The traded Pokemon shows the trainer as OT.
- [ ] Milestones: catching your 10th / 25th / 50th species pays out (Great Balls, Ultra Balls, DexNav).
- [ ] Forms: give a Rotom and a Rotom Catalog: Party > MORE > FORM cycles Heat / Wash / Frost / Fan / Mow (types change
      in battle). Kyurem + Reshiram in the boxes + DNA Splicers: fuses, then separates on the next press.
- [ ] Trainer Card: after becoming Champion, CHAMPION on the band; Hall of Fame shows the winning team.
- [ ] Challenge: on a new character, Options > Challenge mode > Nuzlocke > Start. A second encounter in the same zone
      cannot be caught; a Pokemon that faints is gone (graveyard in the window); a blackout ends the run. On an old
      character the window says it is too late.
- [ ] Riding: Party > MORE > RIDE on an Arcanine (land), a Lapras at the shore (walk on water, off at land, 3 badges),
      a Pidgeot (fly, 5 badges). Check how the model sits under you; combat dismounts.
- [ ] Ride buttons (Party page, by the search): drag Land, Water, Air and Random to an action bar, relog, press them.
      MORE > SET RIDE on a boxed Rapidash: Land always summons it. Press again in the air: you float down.
- [ ] Battle Tower (BATTLE FRONTIER page, after Champion): Enter: an opponent appears, Lv. 50 three-on-three, no bag;
      wins raise the streak and pay points; a loss resets it.
- [ ] Ranked: two players, one targets the other and presses Challenge target (ranked): the invite says ranked; both
      teams are Lv. 50; the ratings change and the top ten fills.

## 11j. Legendary raids (built 2026-11-30, not deployed)

GM: `.battlemon raid start Mewtwo` puts it on the wild spot nearest you (`.battlemon raid` shows it, `stop` ends it).
A lead of level 40+ (`Battlemon.Raid.MinLevel`); for a quick solo run set `Battlemon.Raid.LobbySeconds` low.

- [ ] The legendary stands at three times its size on the spot, with the server-wide announcement; after
      `.battlemon raid stop` the spot turns back into an ordinary wild Pokemon within a few seconds.
- [ ] In the boss's zone a red tower marks it on the map and minimap within 15 s; it goes when you leave the zone or
      the raid ends.
- [ ] Click it alone: the lobby window lists your party (under-level ones greyed out); pick another Pokemon, press
      Ready, and the battle starts at once ("Raid: Mewtwo", three NPC partners in the strip). In a WoW group, members
      within 40 yards join with you and it starts when all are ready or the countdown ends.
- [ ] Each round you pick a move (Pokemon and Bag are greyed out); partners and the boss act; the log reads well with
      four attackers. The boss acts twice a round below half HP; at half HP "aura flared" and your boosts are gone.
- [ ] A fainted Pokemon shows "recovering" in the strip, sits out a round and comes back at full HP; the phase line's
      faints count down; at zero, or when the timer runs out, the raid is lost.
- [ ] Win: "... defeated the legendary" to the server, then a catch prompt with 1-6 throws (more for more damage) and
      that many Poke Balls added; a Master Ball always catches. Clicking the legendary again: "already beaten".
- [ ] Leave raid asks first; leaving ends the battle for you and the others fight on. Walking 100+ yards away or WoW
      combat also takes you out.
- [ ] Scene: everyone sees the same scene, the four raiders' Pokemon in a line facing the boss on its spot; each
      move animates from the right Pokemon. A boss spread move (Earthquake, Hyper Voice) shows "used" once and hits all
      four.
- [ ] Shields: at 60% HP "raised a shield", the phase line shows Shield 8/8, hits do little and crack it (two points
      when super effective); breaking it: "shattered the shield", a chunk of HP and no more boss moves that round.
      Again at 30%. A Sheer Cold / Super Fang on the boss takes at most a normal Pokemon's HP.

## 12. Followers

- [ ] FOLLOW (Party or Summary): it walks behind you, titled "<Your name>'s Follower", hides while riding or in a
      battle and comes back, survives zoning and relog.
- [ ] Size: small, a Dragonite does not tower over you; flyers don't float at head height.
- [ ] Mega look: see section 4.

## 13. Handy form ids and items

Form ids for `.bmo spawn` and the panel's `#formId`: Pikachu 37, Charizard 8, Gengar 160, Kangaskhan 190, Slowbro 139,
Magikarp 214, Ditto 220, Eevee 221, Snorlax 232, Dragonite 241, Mewtwo 243, Blaziken 419, Rayquaza 590,
Lucario 686, Abomasnow 707, Zorua 869, Amoonguss 898, Meloetta 970, Greninja 987, Ash-Greninja 988, Toxapex 1156,
Great Tusk 1525, Iron Treads 1531.

Item internal names follow the item name in capitals without spaces: `CHARIZARDITEX`, `GENGARITE`, `BOOSTERENERGY`,
`COVERTCLOAK`, `LOADEDDICE`, `CLEARAMULET`, `MIRRORHERB`, `PUNCHINGGLOVE`, `ABILITYSHIELD`, `QUICKCLAW`, `FIREGEM`,
`RARECANDY`, `TM26`.

## 14. When something breaks

- A battle that will not move on: GM panel PLAYERS > END BATTLE.
- Server-side detail: the stage log is inside the container, `docker exec housing-stage grep -a "Battlemon" /proc/1/cwd/Server.log`.
- Roll back the last server build: `python G:\housing-build\stage\battlemon-20261125\deploy-follow.py --rollback`
  (each `deploy-*.py` there restores the one before it).
- Report: what you did, what you expected, what happened, and a screenshot for anything on screen.
