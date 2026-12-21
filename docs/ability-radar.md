# Optional Ability radar

[CHOSEN, not recovered] Ryan1490/OpenBF2#13. Experimental feature branch.

A positive `ObjectTemplate.Ability.radarRadius` alone retains the existing vehicle path.
Any extended setting selects server measurements for that component. Healing, repair and
ammunition flags remain independent. A bad option disables that radar for the model.
Keep all commands on the active template, after creating the Ability component.

```con
ObjectTemplate.createComponent Ability
ObjectTemplate.Ability.radarRadius 160
ObjectTemplate.Ability.radarShare Crew
ObjectTemplate.Ability.radarSeats Passengers
ObjectTemplate.Ability.radarMode Continuous
ObjectTemplate.Ability.radarTargets Infantry Tank APC
ObjectTemplate.Ability.radarMinSpeed Infantry 0.5
ObjectTemplate.Ability.radarDetectProne 0
```

| Ability property | Default | Values |
|---|---|---|
| radarId | empty | Local source label for later display selection |
| radarShare | Local | Local, Crew, Squad, Team, Commander, None |
| radarSeats | All | All, Driver, Passengers or comma-separated nonnegative pcoId values |
| radarActivation | Auto | Occupied (root), SeatOccupied (child), Driver, Always (living soldier), Equipped (active item), Deployed (projectile) |
| radarDeployOn | Auto | Sticky when a sticky component is present, otherwise Launch. Explicit Launch, Impact, Rest or Sticky |
| radarStartupTime | 0 | Simulation seconds after activation conditions are met |
| radarActiveTime | 0 | Simulation seconds after startup, zero follows carrier lifetime |
| radarMode | Rotating | Continuous, Pulse, Rotating, Sector, Fixed |
| radarSweepTime | 3 | Positive seconds per cycle |
| radarHorizontalAngle | 360 | Total azimuth in (0,360] degrees |
| radarVerticalAngle | 180 | Total elevation in (0,180] degrees |
| radarContactTime | 5 | Seconds since observation, zero keeps only the current sample |
| radarTargets | infantry and vehicles | Space-separated selection, quote long lists as one argument |
| radarExcludeTarget | empty | Repeated exclusions take precedence |
| radarDetectProne | 1 | 0 skips prone infantry even in motion |
| radarMinSpeed | 0 | Optional class followed by minimum m/s |
| radarMinAltitude, radarMaxAltitude | unbounded | Optional class followed by metres above terrain or water |

Selections accept Ground, Air, Naval, Vehicles, Infantry, Tank, APC, LightVehicle,
Artillery, MobileAA, StationaryWeapon, Helicopter, Aircraft, Boat, Ship and exact root
template names. Unknown vehicles can still match their category or model. The seven HUD
type values 0 through 6 map to Tank, APC, Helicopter, LightVehicle, Aircraft, MobileAA and Boat.
Class thresholds replace global ones. The cylindrical range uses horizontal distance.
The beam is 15 degrees wide in the antenna frame. A projectile needs a server launch
and a player owner. Rest requires speed below 0.3 m/s for half a second. Only the
eight latest sensors per owner and model can remain live.

## Data flow and limits

The simulation visits player roots in occupied 256 m cells at up to 10 Hz. It filters
each source before merging last measured positions. Seats restrict only people on board,
even under Team. A driverless root has no Local operator. An empty seat cannot inherit a
departed player's rights. The local host reads the filtered view without a network trip.

A remote eligible human gets a private 12-byte version offer in a DataBlockEvent.
Only an acknowledgement from the same connection opens delivery. Legacy OpenBF2
receivers ignore unknown block IDs. No extension traffic is requested for radius-only mods.
The RAD1 protocol uses little-endian fields, a session and a sequence. Each replacement
fits three 63-byte chunks, with up to 20 points at quarter-metre resolution, absolute
coordinates in (-8192,8192) m, no live target handles. Snapshots are rate limited to
four per second per recipient, one outstanding at a time. Empty revocations bypass
the interval. Points expire within one second unless renewed. Transport relies on
the engine's ordered delivery. A stalled acknowledgement stops further snapshots.

An optional server-only setBotReader callback receives a replacement list of measured
positions for each bot, including empty replacements. It is unset by default and cleared
at unload. It cannot resolve a target from the opaque reading key.
The map uses the existing spotted icon. No additional HUD, sound, spotting, missile or
bot behaviour is provided here. No terrain masking or motion prediction. Fast crossings
between samples, zero-memory pulses over a delayed connection, maps beyond the coordinate
range, model-specific HUD classifications, authority changes under loss and mixed binaries
need live validation. An old binary cannot enforce a new radar setting in a modified mod.
Do not rely on mixed versions for private radar games.
