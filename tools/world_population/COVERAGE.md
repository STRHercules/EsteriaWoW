# Coverage

Made by `report.py`.

The passed quests were done by 20 races of both factions, Esteria's own included; 828 of 828 with a logout in between.

**Quests.** Ready: every objective as in Retail. Simplified: finishable, but an objective is met by speaking or by reaching Retail's map marker, or some were dropped. Blocked: disabled, with a reason. Played: accepted, done and handed in over the network by a real session on the private realm.

| Region | Ready | Simplified | Blocked | Played through | Failed in play |
|---|--:|--:|--:|--:|--:|
| Pandaria | 737 | 535 | 169 | 0 | 0 |
| Broken Isles | 1,070 | 450 | 50 | 0 | 0 |
| Isle of Thunder | 111 | 45 | 10 | 105 | 13 |
| The Wandering Isle | 61 | 31 | 24 | 71 | 8 |
| Exile's Reach | 60 | 27 | 15 | 81 | 4 |
| Draenor | 816 | 271 | 205 | 0 | 0 |
| Kul Tiras | 592 | 299 | 19 | 0 | 0 |
| Zandalar | 510 | 262 | 23 | 0 | 0 |
| Dragon Isles | 678 | 366 | 49 | 419 | 66 |
| Khaz Algar | 107 | 77 | 36 | 50 | 6 |
| Zephras Isle | 86 | 17 | 11 | 101 | 2 |
| Siren Isle | 16 | 7 | 4 | 1 | 0 |
| Whispering Reef | 0 | 0 | 0 | 0 | 0 |
| **All** | **4,844** | **2,387** | **615** | **828** | **99** |

**World.** Found: rows in the main donor's export plus what the other donors added. Placed: in the world after every check.

| Region | Creatures found | placed | kinds | Objects found | placed | Merchants | Gathering nodes | Patrols |
|---|--:|--:|--:|--:|--:|--:|--:|--:|
| Pandaria | 33,805 | 34,169 | 3,871 | 7,634 | 7,540 | 201 | 3,982 | 0 |
| Broken Isles | 37,705 | 38,323 | 5,313 | 11,320 | 11,211 | 162 | 6,016 | 1,218 |
| Isle of Thunder | 3,566 | 3,534 | 345 | 526 | 526 | 9 | 79 | 0 |
| The Wandering Isle | 2,326 | 2,366 | 294 | 1,041 | 967 | 2 | 454 | 66 |
| Exile's Reach | 1,186 | 941 | 181 | 94 | 68 | 0 | 24 | 54 |
| Draenor | 44,291 | 44,329 | 4,964 | 8,174 | 7,953 | 147 | 2,279 | 829 |
| Kul Tiras | 32,678 | 33,053 | 3,255 | 8,395 | 8,350 | 149 | 2,136 | 44 |
| Zandalar | 31,173 | 31,385 | 3,438 | 3,620 | 3,596 | 140 | 1,228 | 2 |
| Dragon Isles | 35,297 | 35,581 | 4,905 | 1,333 | 1,329 | 96 | 430 | 21 |
| Khaz Algar | 5,160 | 5,272 | 833 | 1,181 | 1,088 | 20 | 91 | 0 |
| Zephras Isle | 2,303 | 2,307 | 309 | 1,135 | 1,124 | 19 | 314 | 0 |
| Siren Isle | 1,422 | 1,415 | 170 | 66 | 66 | 0 | 7 | 0 |
| Whispering Reef | 131 | 128 | 55 | 7 | 7 | 0 | 0 | 0 |

**Without any content in any donor:** Jorundall, Rotting Mire, Verdant Wilds, Un'gol Ruins, Dread Chain, Molten Cay, Skittering Hollow, Harandar, Argus, Nazjatar. The land exists in Esteria; none of the seven databases has a single spawn on it.

## Blocked quests

| Reason | Quests | What would close it |
|---|--:|---|
| creature N stands nowhere and nothing gives its credit | 185 | A donor with that spawn. In Retail most of these appear by script or phase: rebuild with SmartAI summons. |
| no donor says who ends it | 107 | Name the giver or ender; mostly quests Retail starts by itself (map pop-ups) or in a scenario. |
| no donor says who gives it | 94 | Name the giver or ender; mostly quests Retail starts by itself (map pop-ups) or in a scenario. |
| item N does not exist | 62 | Name who carries the item (a donor with that loot, or by hand). |
| item N drops nowhere | 53 | Name who carries the item (a donor with that loot, or by hand). |
| nobody in the world ends it | 46 | Name the giver or ender; mostly quests Retail starts by itself (map pop-ups) or in a scenario. |
| waits for an event no script gives | 37 | Write the event with SmartAI, or turn it into a visit. |
| object N cannot be used | 18 | Make the object usable: a goober with a SmartAI credit. |
| its giver stands nowhere | 9 | A donor with that spawn. In Retail most of these appear by script or phase: rebuild with SmartAI summons. |
| object N to use stands nowhere | 4 | A donor with that spawn. In Retail most of these appear by script or phase: rebuild with SmartAI summons. |

## Quests known to a donor and not imported

| Reason | Quests | What would close it |
|---|--:|---|
| creature N stands nowhere in any donor | 426 | A donor with that spawn. In Retail most of these appear by script or phase: rebuild with SmartAI summons. |
| item N drops nowhere in any donor | 330 | Name who carries the item (a donor with that loot, or by hand). |
| asks for a scenario or hidden criteria | 295 | The client of 3.3.5 has no such objective: rewrite as kill, collect or visit by hand. |
| asks for currency | 181 | The client of 3.3.5 has no such objective: rewrite as kill, collect or visit by hand. |
| asks for a progress bar | 85 | The client of 3.3.5 has no such objective: rewrite as kill, collect or visit by hand. |
| has N targets and N items; N.N.N shows N and N | 76 |  |
| object N stands nowhere in any donor | 25 | A donor with that spawn. In Retail most of these appear by script or phase: rebuild with SmartAI summons. |
| asks for a pet battle | 24 | Mod-battlemon could take these; needs its own credit hook. |
| asks for reputation | 21 | The client of 3.3.5 has no such objective: rewrite as kill, collect or visit by hand. |
| asks for player kills | 4 | The client of 3.3.5 has no such objective: rewrite as kill, collect or visit by hand. |
| asks for a scenario or hidden criteria and currency | 4 | The client of 3.3.5 has no such objective: rewrite as kill, collect or visit by hand. |
| place N to reach is not known | 3 | Give the place by hand; Retail publishes no marker for it. |
| asks for a scenario or hidden criteria and reputation | 2 | The client of 3.3.5 has no such objective: rewrite as kill, collect or visit by hand. |

## Failed in play

| Reason | Quests |
|---|--:|
| the giver was not found | 20 |
| complete, but the reward was refused | 20 |
| objective N : N of N; tried kill | 13 |
| accepted, but not in the quest log | 12 |
| objective N : N of N; tried talk | 11 |
| objective N : N of N; tried spell | 6 |
| all steps done, but the server does not call it complete | 4 |
| the one who ends it was not found | 3 |
| the giver does not offer it, only [] | 3 |
| objective N : N of N; tried near | 3 |
| objective N : N of N; tried kill, kill, kill | 2 |
| objective N : N of N; tried escort | 1 |
| the giver does not offer it, only [N] | 1 |

## Creatures, objects and scripts left out

| What | Reason | Rows | What would close it |
|---|---|--:|---|
| item | its helmet or shoulder model is not shown when worn | 903 |  |
| creature | holds an item that is not on Esteria yet | 831 |  |
| creature | under the ground | 785 | The cave or building has no collision in Esteria's map: export it with the maps, then import again. |
| creature | wanders where there is no walkable mesh: stands still | 573 |  |
| creature | on the garrison plots, which belong to mod-esteria-garrison | 321 | Belongs to mod-esteria-garrison; left alone on purpose. |
| gameobject | under the ground | 279 | The cave or building has no collision in Esteria's map: export it with the maps, then import again. |
| quest | given or ended by one of Live's own creatures or objects, which stays as it is | 264 |  |
| creature | outside the terrain Esteria shows | 218 | The cave or building has no collision in Esteria's map: export it with the maps, then import again. |
| gameobject | a lock Esteria's client does not have | 214 |  |
| script | names a creature no donor knows | 197 |  |
| gameobject | on the garrison plots, which belong to mod-esteria-garrison | 178 | Belongs to mod-esteria-garrison; left alone on purpose. |
| item | Retail N.N.N has no such item | 175 |  |
| creature | no donor knows this creature | 125 |  |
| creature | on another map than the region's | 123 |  |
| creature | a vehicle Esteria's client does not have | 109 | Needs a vehicle record in the client and server tables. |
| gameobject | a spell or crafting focus Esteria's client does not have: decoration only | 107 | Rewrite the behaviour with a spell and SmartAI actions 3.3.5 has. |
| gameobject | on another map than the region's | 95 |  |
| gameobject | a spell Esteria's client does not have | 84 | Rewrite the behaviour with a spell and SmartAI actions 3.3.5 has. |
| gameobject | its text is in no donor | 81 |  |
| gameobject | no donor says what is inside | 81 |  |
| creature | no ground here | 74 | The cave or building has no collision in Esteria's map: export it with the maps, then import again. |
| gameobject | in a phase no player is in | 74 | Other phases of the same place. Rebuild as a separate stage of the story if wanted. |
| creature | a donor server script | 59 | Rewrite the behaviour with a spell and SmartAI actions 3.3.5 has. |
| creature_loot_template | an item Retail does not know either | 54 |  |
| script | a spell Esteria's client does not have | 47 | Rewrite the behaviour with a spell and SmartAI actions 3.3.5 has. |
| item | Retail has no icon for it | 46 |  |
| gameobject_questitem | an item Retail does not know either | 37 |  |
| creature | its patrol path is missing or on another sea | 36 |  |
| gameobject_loot_template | an item Retail does not know either | 34 |  |
| gameobject | no ground here | 28 | The cave or building has no collision in Esteria's map: export it with the maps, then import again. |
| item | an item spell Esteria's client does not have | 25 | Rewrite the behaviour with a spell and SmartAI actions 3.3.5 has. |
| gameobject | its record is missing | 24 |  |
| gameobject | outside the terrain Esteria shows | 23 | The cave or building has no collision in Esteria's map: export it with the maps, then import again. |
| condition | a phase or zone rule: the sea has no zones | 21 | Other phases of the same place. Rebuild as a separate stage of the story if wanted. |
| path | the path leaves its sea or the terrain | 19 |  |
| item | its text is in no donor | 17 |  |
| quest | rewards a spell Esteria's client does not have | 15 | Rewrite the behaviour with a spell and SmartAI actions 3.3.5 has. |
| creature | in a phase no player is in | 11 | Other phases of the same place. Rebuild as a separate stage of the story if wanted. |
| script | its step list is missing | 10 | Rewrite the behaviour with a spell and SmartAI actions 3.3.5 has. |
| trigger | an exploration trigger outside the terrain | 9 | The cave or building has no collision in Esteria's map: export it with the maps, then import again. |
