# The new continents scale to each player

Live since 2026-12-26 through `modules/mod-esteria-worldscale`; `WorldScale.Enable = 0` turns it off. Tested on the private
realm only, not beside the other combat modules.

## What players get

- On the ten sea maps every creature, rares and elites included, has the level of whoever looks at it, from level 10 on. A
  level 20 and a level 80 player fight the same wolf together: each sees their own level on it, and each takes the same
  share of its health with a hit of their strength.
- Quests can be started from level 10, count as the player's own level, and pay experience and money to match.
- Nothing changes in Azeroth, Outland, Northrend, dungeons, Manastorm or housing. World bosses keep their own rule.

## How

A creature keeps one real level and one real health pool on the server. Only what crosses between it and a player is
converted.

| Crossing | Where | Conversion |
|---|---|---|
| Player hurts creature | module, `OnDamage` | x real health / health at the player's level |
| Creature hurts player or pet | module, `ModifyMeleeDamage`, `ModifySpellDamageTaken`, `ModifyPeriodicDamageAurasTick` | x damage at the player's level / damage at the real level |
| What the player sees | module, `OnPatchValuesUpdate` | level, health and maximum health per viewer |
| Looted gold | module, `OnPlayerBeforeLootMoney` | like quest money: `quest_money_reward` at the player's level / at 80 |
| Hit, crit, armor, resistance, experience, honor | core, `Creature::getLevelForTarget`, `Unit::GetLevelAgainst` | the player's level |
| Quests | data | `QuestLevel` -1, `MinLevel` 10, `RewardMoneyDifficulty` |

The module is `modules/mod-esteria-worldscale` (settings: on/off, maps, lowest level). The core part is about 30 added lines in
seven files. The proposal said two small changes; armor, resistance and the grey-level check on kill rewards turned out to
read the real level too. Off the sea maps `GetLevelAgainst` is `GetLevel`.

A player attacking such a creature is weighed against its armor at the creature's real level, because that is the level its
armor belongs to.

## Rewards that grow

Quest armor and weapons use 3.3.5's own heirloom mechanism (`grow.py`): wearable from level 10, at level 80 the statistics
`gear.py` gave them, in between the pace of `ScalingStatValues`. Shields, off-hand items without a budget column and items
without statistics keep their level. The server reads the new `scalingstatdistribution_dbc` rows from the database; the
client needs the matching `ScalingStatDistribution.dbc`, which is only staged in `<work>/client`. Without it the server still
applies the right numbers, but the tooltip shows none.

## Test

```sh
python disposable.py boot <worldserver built from this branch>
python disposable.py scale --clients 2
```

A level 20 and a level 80 session stand at the same creature, an ordinary one and an elite. Checked: level and health each
sees, damage shown against health lost, equal shares, how hard it hits each, a level gained in its sight, experience, and a
Northrend creature that must stay the same.

## Known limits

- `mod-esteria-ascendant`, `mod-attunement-plus`, `mod-mythic-plus`, `mod-nemesis-system` and `mod-autobalance` also change
  damage or creature health. Their order together with this module is not tested.
- Percentages of a creature's health (Execute) work. Fixed amounts on the creature's own side (its heals, absorbs) stay at
  its real level.
- A game master's `.die` deals the creature's own health as damage, so a creature scaled up to them survives it. `.damage` with a
  large number kills.
- The money window shows a creature's gold before it is sized to the player.
