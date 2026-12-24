# Armor regeneration

[CHOSEN, not recovered] [Design #2](https://github.com/Ryan1490/OpenBF2/issues/2).
Optional server-side simulation for soldiers and vehicles. No change to network fields.
Only clients and servers with this extension recognize these new console names.
The simulation is off for an unconfigured model unless the server supplies the soldier fallback.

## Per-template settings

Use after creating the armor component. Example for a vehicle with partial repairs:

```text
ObjectTemplate.armor.regenEnabled 1
ObjectTemplate.armor.regenRateIsPercentage 1
ObjectTemplate.armor.regenRate 2
ObjectTemplate.armor.regenInterval 0.5
ObjectTemplate.armor.regenDelay 15
ObjectTemplate.armor.regenMaxHealth 0.75
ObjectTemplate.armor.regenStopOnCriticalDamage 1
ObjectTemplate.armor.regenForAI 1
```

All names below have the ObjectTemplate.armor prefix. Setting any valid property defines
a policy for the model. Include regenEnabled 1 to activate it. A disabled model overrides
the soldier fallback. Queries do not create an override.

| Name | Default | Meaning |
| --- | --- | --- |
| regenEnabled | 0 | Enable on this model |
| regenRate | 5 | HP per simulation second |
| regenRateIsPercentage | 0 | Interpret the rate as percent of maximum per second |
| regenInterval | 0.2 | Seconds per step, minimum 0.001 |
| regenDelay | 8 | Seconds after damage |
| regenResetOnDamage | 1 | Discard elapsed time and pending fractional steps after damage |
| regenDamageThreshold | 0 | Minimum actual loss in HP that resets the delay |
| regenMinHealth | 0 | Inclusive lower bound as a fraction of maximum |
| regenMaxHealth | 1 | Healing cap as a fraction of maximum, never reduces current HP |
| regenStopOnCriticalDamage | 0 | Block at or below criticalDamage and restart the delay after external repair |
| regenForPlayers | 1 | Human player or driver |
| regenForAI | 0 | AI player or driver |
| regenDelayAfterRevive | 0 | Delay after a successful revive, if health is missing |
| regenInsideVehicle | 1 | Allow an embarked soldier to heal |
| regenWhenEmpty | 0 | Allow the vehicle when the driver seat is empty |
| regenWhileMoving | 1 | Allow movement above 0.1 m/s, measured from successive positions |
| regenWhileEngineRunning | 1 | Allow running engine descendants |

In the critical state a model can lose HP by itself (hpLostWhileCriticalDamage). That loss is
not a hit: with regenStopOnCriticalDamage 0 it does not restart the delay, and the vehicle heals
or goes on burning depending on which of the two rates is higher. A hit restarts it as usual.

A destroyed object, a downed soldier or a dead player cannot receive regeneration.
Normal external healing remains independent. The engine restores full health on a normal
soldier revive. A subsequent qualifying hit starts the regular delay. A vehicle configured
to require rest must first supply a position sample. Loss of eligibility discards timer credit.

## Server settings

Use gameLogic.regenEnabled (default 1) and gameLogic.regenAIEnabled (default 1) as
master gates. gameLogic.regenRateMultiplier and gameLogic.regenDelayMultiplier default to 1.
gameLogic.regenSoldierDefault (default 0) opts otherwise unconfigured soldiers into the
human-only policy above with regenEnabled set. Set it to 1 at cooperative mode startup and
back to 0 at shutdown. Remove any scripted healing loop before enabling it.
Only the server applies HP changes. No game assets or scripts are included here.

## Checks

Compile Code/Tests/armor_regen.cpp with C++14 and assertions enabled. Check a human
and bot with the same model on a local server. Confirm that taking damage interrupts
recovery, external repairs above the cap persist, and a vehicle at criticalDamage must
be repaired strictly above the threshold before the full delay starts. Test empty,
moving and running vehicles separately. The extension does not alter damage effect selection.
