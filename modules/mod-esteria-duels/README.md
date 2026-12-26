# mod-esteria-duels

Three duels from the portrait menu: **Friendly**, **Gold** (matched stakes, winner takes both) and **Blood** (to the
death, ranked). Everyone sees the rules before they accept.

- Server: `src/EsteriaDuels.cpp` (messages documented at the top), seasons, limits and every query in `src/DuelRules.h`.
  How each duel ends is in the core: `DuelInfo::Type`, `Player::DuelComplete`, `Unit::DealDamage` and `Unit::Kill`.
- Client: `wowdecomp/Addons/EsteriaWanted/Duels.lua`, and the menu entries in `Tools/EsteriaShell/build_shell_mpq.py`.

## Rules

| | Friendly | Gold | Blood |
|---|---|---|---|
| Loses at | 1 health | 1 health | death |
| `/forfeit`, 10 seconds out of bounds, logout | loss (logout: no result) | loss | loss |
| Another player hurts or heals a duellist | ignored | void, stakes returned | void |
| Killed by a monster | no result | void, stakes returned | void |
| Killed by a fall, drowning or one's own hand | no result | loss | loss |
| Server restart or crash | no result | stakes returned | void |
| Playerbots, two characters on one account | allowed | refused | refused |
| Active Wilderness, Hardcore characters | allowed | allowed | refused |

A Blood Duel death is not a murder, a lawful kill or an honorable kill. It gives no Ear, clears no Wanted status, settles
no bounty and drops nothing.

Leaderboards count a win only against someone whose level is not gray to the winner. Blood wins count once per
opposing account and day. A second account on the same connection is not detected: the live realm's port forwarding
hides player addresses. To strike a staged win, set `ranked = 0` on its `esteria_duel` row; the title follows at the
next restart. A season is a calendar quarter (UTC). Its leader holds the title **the Bloody** and keeps it on a tie. A
new season starts without a holder.

## Install

1. Apply `data/sql/db-characters/esteria_duels.sql` to the characters DB and `data/sql/db-world/esteria_duels.sql` to
   the world DB (module SQL is not auto-applied on Esteria images). Without them Gold and Blood Duels stay closed.
2. Optional: copy `conf/mod_esteria_duels.conf.dist` as `mod_esteria_duels.conf` to change the stake limits. Gold Duels
   need `CharacterDatabase.WorkerThreads = 1`.
3. Client: `python tools/stage_duels.py <folder>` builds one archive with the menu, the addon files and the title. Copy
   it into the client's `Data` folder with WoW closed.

Update the server and the client together: the new menu starts Gold and Blood Duels only on a realm with this module.

## Tests

- `tests/duel_rules_test.cpp`: seasons and stake limits (unit test build).
- `python modules/mod-esteria-duels/tests/duels_mysql.py`: schema, ranking and history queries on an isolated MySQL.
- `python Tools/EsteriaShell/test_crime_ui.py` in wowdecomp: the windows and the Duels tab.
