# mod-esteria-skate

The Skateboard (item 914800) starts Skate: using it casts the Skateboard aura (spell 914800, +100% run speed,
cancellable, removed on mounting). wowdecomp's Skate extension drives the board while the player has that aura; the
EsteriaSkate addon shows a vehicle-style Leave button that cancels it.

- **Buying:** Collections > Skate, 500 gold (`PRICE` in `src/EsteriaSkate.cpp`). The gold leaves the economy. The board
  goes to the bags, else to Esteria storage. Addon whispers: client `ESK8\tstate` / `ESK8\tbuy\t<price>`, server
  `ESK8S\tstate\t<owned>\t<guid>\t<in storage>\t<yards>\t<seconds>\t<price>` or `ESK8S\terr\t<text>`.
- **Seeing each other:** riding clients whisper themselves their board and rider pose (`WRSP5`, `WRRP5`, ten times a
  second); the module passes them to every player within 100 yards. Format: wowdecomp `docs/SKATE_GROUP_PEERS.md`.
- **Achievements:** category 15301 "Skate", ids 9650-9663, completed by the module (no criteria). The aura's time,
  yards (at most 40 a second, never on flight paths or across maps), capitals, continents, 3 s airtime and skating
  within 30 yards of two skating group members. Titles 178 "the Shredder" (9655) and 179 "Skate Legend" (9663),
  bits 143/144. Progress is in `esteria_skate_stats` (characters DB).

## Data

`tools/stage_skate.py sql` writes `data/sql/db-world/esteria_skate.sql` from the server's Spell.dbc (the aura is a copy of
Sprint). `tools/stage_skate.py install` (WoW closed) adds the item, display, spell and icon to a new client registry
revision and builds `Patch-<30 Z>SkateAchievements.MPQ` (icon, Achievement, Achievement_Category, CharTitles) on top of
the copies the client reads. That archive outranks Battlemon's: rerun it after Battlemon's
`stage_achievements.py install`. Icon art: `tools/art/skateboard.webp`.
