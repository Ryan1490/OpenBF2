# Optional Ability radar

[CHOSEN, not recovered] Ryan1490/OpenBF2#13 and #14. Experimental feature branch.

A positive `ObjectTemplate.Ability.radarRadius` alone retains the existing vehicle path.
Any extended setting selects server measurements for that component. Healing, repair and
ammunition flags remain independent. An invalid simulation option disables that radar
for the model. Invalid presentation settings are ignored.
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
| radarId | empty | Unique local source label, excluding Auto, Root and All |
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
| radarMapTexture | default art | Layer or class followed by a local HUD texture |
| radarMapEffect | see below | Effect name followed by seconds |
| radarSound | silent | Existing one-shot HUD sound name |
| radarLoopSound | unchanged | Existing S_<projectile>_Looping projectile sound |

Selections accept Ground, Air, Naval, Vehicles, Infantry, Tank, APC, LightVehicle,
Artillery, MobileAA, StationaryWeapon, Helicopter, Aircraft, Boat, Ship and exact root
template names. Unknown vehicles can still match their category or model. The seven HUD
type values 0 through 6 map to Tank, APC, Helicopter, LightVehicle, Aircraft, MobileAA and Boat.
Class thresholds replace global ones. The cylindrical range uses horizontal distance.
The beam is 15 degrees wide in the antenna frame. A projectile needs a server launch
and a player owner. Rest requires speed below 0.3 m/s for half a second. Only the
eight latest sensors per owner and model can remain live.

## Map and HUD

The map uses the source settings directly. No new map declaration is required.
It respects filters 32 (antenna) and 24 (contacts). An external reading gets a
generic icon, never the source location. No public spot is generated.

```con
ObjectTemplate.Ability.radarId AirSearch
ObjectTemplate.Ability.radarMapTexture Sweep "Ingame/Radar/beam.dds"
ObjectTemplate.Ability.radarMapEffect ContactFade 0.5
ObjectTemplate.Ability.radarSound HUD_Satellite_target
```

In the HUD script, use an existing parent and local assets. The node only reads
authorized samples. A single text node can instead bind to RadarContactString.

```con
hudBuilder.createRadarNode VehicleHud AirScreen 30 380 160 160
hudBuilder.setRadarNodeSource AirSearch
hudBuilder.setRadarNodeContacts Own
hudBuilder.setRadarNodeMode PPI
hudBuilder.setRadarNodeTexture Aircraft "Ingame/Radar/plane.dds"
hudBuilder.setRadarNodeEffect SweepTrail 0.25
```

* Source defaults to Auto (occupied station, then root). Root, All or a case-insensitive
  unique label select onboard sensors. An ambiguous label shows nothing.
* Contacts defaults to All. Own selects only the chosen onboard readings. Shared
  selects external readings. Select before merging repeated keys.
* Mode defaults to PPI. Sector clips to the forward aperture. World projects
  measured positions into the HUD rectangle without following live targets.
* Map and HUD accept independent Range, Center, Sweep, Pulse, Contact and class
  images. Background and Grid are HUD-only. Use HUD-relative paths. The beam
  texture points up. Supply Pulse for an expanding ring. Defaults in seconds are
  ContactFlash 0.15, ContactFade 0.5, SweepTrail 0.25 and Pulse 0.4. Zero disables
  the effect. Trail cost is capped at three extra draws per antenna.

The Auto source provides RadarAvailable, RadarActive, RadarStarting, RadarRange
(metres), RadarSweepAngle (radians), RadarSweepProgress and RadarStartupProgress
(fractions). All authorized measurements contribute to RadarContact, RadarNewContact,
RadarContactCount and RadarContactString. RadarTargetDistance (horizontal metres),
RadarTargetBearing (radians) and RadarTargetAltitude (relative metres) describe
the nearest point relative to the occupied station.

New readings may play one existing 2D sound per half second after the initial
snapshot. A token selects a locally configured name. Missing sounds stay silent.
The optional projectile setting gates the default projectile loop on deployment,
startup and lifetime. It does not create another sound. Remote audio uses replicated
projectile events and may be late or absent under loss or on late join.

## Data flow and limits

The simulation visits player roots in occupied 256 m cells at up to 10 Hz. It filters
each source before merging last measured positions. Seats restrict only people on board,
even under Team. A driverless root has no Local operator. An empty seat cannot inherit a
departed player's rights. The local host reads the filtered view without a network trip.

A remote eligible human gets a private 12-byte version offer in a DataBlockEvent.
Only an acknowledgement from the same connection opens delivery. Legacy OpenBF2
receivers ignore unknown block IDs. No extension traffic is requested for radius-only mods.
The RAD2 protocol uses little-endian fields, a session and a sequence. The 28-byte
header distinguishes empty authorized frames from revocations. Up to four onboard
descriptors (13 bytes each) and 20 readings (17 bytes each) fit seven 63-byte chunks
(420 bytes maximum payload). Extra sources use the shared pool. The sender prioritizes
recent distinct points over duplicate readings. Positions use quarter-metre resolution, absolute
coordinates in (-8192,8192) m, no live target handles. Snapshots are rate limited to
four per second per recipient, one outstanding at a time. Empty revocations bypass
the interval. Points expire within one second unless renewed. Transport relies on
the engine's ordered delivery. A stalled acknowledgement stops further snapshots.

An optional server-only setBotReader callback receives a replacement list of measured
positions for each bot, including empty replacements. It is unset by default and cleared
at unload. It cannot resolve a target from the opaque reading key.
No missile or bot behaviour is provided here. No terrain masking or motion prediction. Fast crossings
between samples, zero-memory pulses over a delayed connection, maps beyond the coordinate
range, model-specific HUD classifications, authority changes under loss and mixed binaries
need live validation. An old binary cannot enforce a new radar setting in a modified mod.
Do not rely on mixed versions for private radar games.
