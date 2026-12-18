# Bot brain

[CHOSEN, not recovered] A second decision system for the bots, next to the shipped one. It is off by
default: without the lines below a mod behaves as it always did.

```text
rem ai\AIDefault.ai
aiSettings.squadSystem Advanced
aiSettings.botSystem Advanced
rem optional: Debutant, Normal, Veteran, Elite, Impitoyable; a team number limits it to that team
aiSettings.botDifficulty Veteran
aiSettings.botDifficulty Impitoyable 2
```

`aiSettings.commanderSystem Legacy|Advanced` exists too; nothing is behind it yet, and `Advanced` changes
nothing.

## Why

The shipped bot lets 29 behaviours compete on urgencies, each with its own modifiers. Nothing in that
competition knows that a soldier is under fire in the open, so he walks on, upright. The brain keeps the body
(senses, path finding, steering, aiming, weapon handling) and replaces who decides.

## Layers

| Layer | Files (`Code/BF2/AI/AIDLL/AI/Brain`) | Job |
|---|---|---|
| Squad | `SquadBrain` | turns the strategic order into tasks: travel, bounds, capture, hold |
| Soldier | `SoldierBrain` | an arbiter with levels: survive > task > opportunity > rest |
| Shared | `BrainWorld`, `CoverMap` | contacts told by voice, danger of fire, places that hide from known threats |
| Rules | `BrainRules.h`, `BrainContracts.h` | pure functions and the contracts; tested by `Code/Tests/bot_brain_rules.cpp` |
| Settings | `BrainSettings` | `aiSettings.setBrain`, difficulty, personalities, logs |
| Measures | `BrainObserver` | `BotStats.log`, the same figures under either system |

The arbiter takes the highest level that has an option worth doing, then the best score in that level; what runs
already gets a bonus (`Arbiter.inertia`). Where a shipped behaviour does the job (firing, healing, capturing,
boarding), the choice names it and it builds its own plan. Cover, dive, bounds and hold are plans of the brain,
made of the shipped plan statements.

A soldier in a vehicle is left to the shipped system for now.

## What the bots know

Nothing the team does not: an enemy counts once the shipped senses saw or heard him, for `Danger.contactAge`
seconds, at the place where he was last noticed. Comrades learn it within `Danger.voice` metres, the squad always.
An enemy in a clear line of sight is noticed after a while, depending on distance, posture and movement
(`Sight.*`); this can only delay what the shipped senses would have reported.

## Difficulty

One level sets reaction, accuracy, perception, judgement and coordination together. Without
`aiSettings.botDifficulty` the level follows `aiSettings.setBotSkill` and shots keep the shipped rule.

In `gpm_coop` the shipped game replaces the deviation of every bot's shot by `(100 - sv.coopBotDifficulty) / 10`,
whatever the weapon, the posture or the AI said. A team whose level was chosen keeps the deviation its bots aim
with instead (`world::setBotsAimByLevel`).

## Settings

`aiSettings.setBrain <Group.name> <value>`, in `ai\Brain\{Difficulte,Personnalites,Postures,Armes,Escouade,Vehicules,Commandant,Kits}.ai`
then `<level>\ai\Brain.ai`. All files are optional. Every value has a default and limits (`BRAIN_TUNING` in
`BrainSettings.h`); an unknown name or a bad value is written to `BotBrain.log` and ignored.
`aiSettings.reloadBrain` reads the files again during a round.

`Arbiter.active 0` runs the layers but lets them decide nothing: a round is then identical to `Legacy`.
`Arbiter.side 1|2` gives the brain to one team only, to compare.

## Logs

| File | Content |
|---|---|
| `BotBrain.log` | each choice of a soldier with its level, score and reason; places taken; refusals; settings |
| `Squad.log` | tactics of each squad, bounds, flags secured |
| `BotStats.log` | `Observer.active 1`: per team, time in sight, postures, stretches in the open, reaction to shells |
| `Vehicle.log`, `Commander.log` | declared skills; nothing runs them yet |

`Log.every 0` keeps only tasks and refusals; `Log.follow <bot>` writes every decision of one bot.

## Not done yet

Vehicles, the commander, suppressive fire, choice of weapon by situation, regrouping of soldiers who spawn far
from their squad. The contracts (`VehicleSkill`, `WeaponProfile`, `Fuel`, `INavigator`) are in place for them.
