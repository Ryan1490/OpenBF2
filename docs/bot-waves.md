# Bots come back in waves

`[CHOSEN, not recovered]`. Retail lets each dead soldier back after his own wait (`sv.spawnTime`), so a side trickles
back man by man. With waves, the dead bots of a side come back together at a fixed interval.

```
rem ai\AIDefault.ai of a mod, or a script of a level
aiSettings.spawnWaves 20
```

| Value | |
|---|---|
| `0` | the default: each bot after his own wait, as retail |
| seconds, up to 300 | the time between two waves; both sides have the same clock |

- **The least wait stays.** A wave takes who may come back by then, or within a second. Who died just before it waits for
  the next one, so with `sv.spawnTime 15` and waves of 15 s a bot is gone for 15 to 30 s.
- **Who is down** waits for a medic as before; no wave takes him before he is dead.
- **Not held back:** players, a bot who joins, the start of a round, and the bot at the post of commander
  ([bot-commander.md](bot-commander.md)).
- **Where they come back** is chosen as before: under `aiSettings.botSystem Advanced` a squad returns to one place, the
  original bots choose one by one. A spawn point that is taken makes the next one wait for a moment.
- The value belongs to the level: it is `0` again when the next one loads, unless its scripts or the mod say otherwise.
- `Squad.log` has a line for each wave: `side 1: a wave of 6 comes back, 2 wait for the next one`.
- `gameLogic.defaultTimeToNextAIWave`, which some levels set, is not used: nothing in the original reads it, and those
  levels would change.

Code: `AI/Brain/SpawnWaves.h` (rules, tested by `Code/Tests/bot_waves.cpp`), `AIStrategic/SAI.cpp` (`prepareUpdate`).
