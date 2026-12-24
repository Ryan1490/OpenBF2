# Vehicle critical damage: design

Ryan1490/OpenBF2#4. Approved in conversation on 2026-12-18. Not retail: every addition is
`[CHOSEN, not recovered]`. Branch `feat/vehicle-critical-damage`, based on `feat/armor-functional`.
No merge into `OpenBF2Enhanced` until Ryan says so.

## Goal

Vehicles lose functions (engine, turret, elevation, weapon, any named part) progressively with their
health, or at once through a critical hit. Works alone, hosted, on a dedicated server, for players and bots.

## Rules

- Nothing written in the `.tweak` = retail behaviour. `armor.enableFunctionalDamage` (default 0) is the
  master switch; each function has its own one-line 0/1 switch, so it can be cut without deleting its lines.
- The server alone decides. Clients display and predict from the state they receive.
- A mod that does not use these commands, a retail client or a retail server must keep working.
- A refused value keeps the previous one and logs one line. Never `Error`.

## Parts and critical hits

```
ObjectTemplate.armor.addPart Canon
ObjectTemplate.armor.partHitObject ch_tnk_type98_Barrel      struck object (several lines allowed)
ObjectTemplate.armor.partHitMaterial Armor_3_tank_back       struck material (several lines allowed)
ObjectTemplate.armor.partDisableWeapon ch_tnk_type98_Barrel  weapon that no longer fires
ObjectTemplate.armor.partDisableSystem Engine                system that stops
ObjectTemplate.armor.partCriticalHit 100 0.2                 one hit: least damage, chance
ObjectTemplate.armor.partCriticalBurst 250 3 0.5             total damage within 3 s, chance
ObjectTemplate.armor.partSelfRepair 20                       seconds; 0 = must be repaired
ObjectTemplate.armor.partRepairShare 0.2                     share of full health to repair
ObjectTemplate.armor.partSplashDamage 0                      1 = nearby explosions count too
```

- Without `partHitObject` or `partHitMaterial`, any direct hit on the vehicle counts.
- The damage counted is the health really lost.
- The burst chance is drawn once per completed burst, then the count starts again.
- A wrench or a supply depot repairs a part, even when the vehicle has all its health. Health
  regeneration does not. Self repair and wrench repair can be combined.
- A weapon that is out of order refuses the shot at the one place players and bots share.

## Switches (all on `ObjectTemplate.armor.`)

`enableFunctionalDamage` 0 (master), `enableDamageStages` 1, `enableCriticalHits` 1,
`enableCriticalBursts` 1, `enablePartSelfRepair` 1 (0 = every part must be repaired),
`enableDamageSounds` 1, `enableDamageEffects` 1, `functionalDamageAI` 1. Engine:
`ObjectTemplate.enginePowerDelay` 0 and `ObjectTemplate.enginePowerRampUp` 0 (0 = off).

## Sounds

One line per sound in the `.tweak`; no `create Sound` in the `.con`:
`ObjectTemplate.armor.damageSound <system or part> <event> "<file>" <outside 0/1> <volume> <loop 0/1> [<min>/<half>]`.
A lone number is the volume (first form: crew only, once; outside for the starter).
Events: `OnDamaged`, `OnCritical`, `OnDisabled`, `OnRecovered`, `FailureAttempt`. A repair only
says `OnRecovered`: when a stopped function works again, and when no damage is left.

- Outside 0: 2D, for the local occupant in interior view only, one alert and one loop at a time, the most
  serious first. Outside 1: 3D, for everybody around, at the engine for `Engine`, else at the vehicle's origin.
  One line of each kind can share an event.
- Loop: `OnDamaged`, `OnCritical`, `OnDisabled` last as long as the stage, `OnRestarting` as long as the
  starter. The other events play once whatever the number. Loops follow the state on every tick, not its
  changes: a player who joins, climbs in or changes view hears what is true now. The starter silences the
  engine's loop.
- Distances: those of the engine's `Idle` sound unless the line gives them.
- A stereo file is refused outside: OpenAL does not place it, it would be heard all over the map.

Engine failure plays the engine's own stop sequence; destruction cuts at once; tracks stay audible
while coasting. Engine, tracks, stop and restart are heard inside and outside.

## Engine restart

`enginePowerDelay` seconds without power after the engine starts, then a linear rise over
`enginePowerRampUp` seconds. Applies to a normal start as well as a restart.

### Starter

`damageEngineRestartDelay` is the time a driver spends on the starter. An empty vehicle whose engine was
repaired stays ready and waits for its next driver; bots see it as usable. Without an engine object, or with a
delay of 0, nothing waits.

`damageSound Engine OnRestarting "<mono file>" 1 <volume> 0` is played for that time, in 3D at the engine, with the
position, distances and volume group of its `Idle` sound, for everybody around. It is cut when the engine fails
again, the driver leaves or the vehicle is destroyed. A successful start lets it ring out: retail
`*_start_idle_stop` clips open with a short starter of their own, which the end of this one covers.

On the wire: bit 6 of byte 9, valid only with a stopped engine. HUD: `VehicleEngineState` 4.

## Network

OpenBF2 extension channel, event category 7, taken from AndreasLauvhjell/OpenBF2CE c35fc40b (GPL-3.0).
Retail drops that category unread. A server that filters what its clients may post must let the hello through
(category 7, event 0); it is answered once a second at most.

Who is told what (`Book`, `audience`, `outside` and `seenFrom`, tested in `functional_audience.cpp`):

- The crew, passengers included: the whole state, at the step they climb in.
- Within `armor.functionalDamageRange` metres (300; 0 = the crew only; 10 % more before it stops): what moves the
  vehicle and its lights, because the game of whoever watches computes its motion between two messages; another
  system or a part only with an outside sound or an effect of its own. No health, power in eighths. That a wrench
  would help, only for the same side.
- Further away: nothing. A player who leaves is told once to forget the vehicle.

A misfire (`damageIntermittent`) is computed on both sides from the tick and the network id, never sent.

A retail client can play: it sees driving jitter and shots that do not leave. `enginePowerDelay`,
`enginePowerRampUp` and `ignoreParentRotation` change how a vehicle moves for its own driver, who foresees that
motion: capability bit 25 says that a side knows them, and without it on the other side they do not count for what
that player holds. Bots, the host and empty vehicles keep them; an EA server never has them.

## Bots

An engineer goes to a broken part or a worn system also when the vehicle has all its health
(`bf2FunctionalCondition`), but not to a part that comes back by itself within 20 seconds.
A weapon out of order reports no ammunition, which the weapon choice already handles. Partial loss of
mobility counts at once even when `aiWaitForRepair` is 1; a full stop still waits for the timeout.

## Later, not here

Aircraft, helicopters and boats tuning, the new bot brain, 2142 parts with their own health (same
failures), merge.
