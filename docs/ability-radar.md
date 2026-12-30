# Optional Ability radar

[CHOSEN, not recovered] Ryan1490/OpenBF2#13, #14, #18 and [#20](https://github.com/Ryan1490/OpenBF2/issues/20). Experimental feature branch.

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
| radarRestSpeed | 0.3 | Maximum absolute speed in m/s for Rest, inclusive |
| radarRestTime | 0.5 | Consecutive seconds at rest, reset by impact |
| radarMaxDeployed | 0 | 1–8 per player and model, zero keeps the safety cap of eight. Each recognized launch counts immediately. |
| radarStartupTime | 0 | Simulation seconds after activation conditions are met |
| radarActiveTime | 0 | Simulation seconds after startup, zero follows carrier lifetime |
| radarMode | Rotating | Continuous, Pulse, Rotating, Sector, Fixed |
| radarShape | Cylinder | Cylinder, Sphere, Cone or Sector. Sector uses the horizontal and vertical angles independently. Cone additionally limits the 3D angle from the forward axis to half the horizontal opening, capped at 90 degrees. |
| radarRangeMode | shape dependent | Horizontal (XZ) by default for Cylinder and Sector, Spherical (XYZ) for Sphere and Cone. An explicit setting wins in either order. |
| radarBeamWidth | 15 | Full width in degrees in (0,360] for Fixed, Rotating and Sector sweeps. Never extends past the aperture. |
| radarSweepTime | 3 | Positive seconds per cycle |
| radarHorizontalAngle | 360 | Total azimuth in (0,360] degrees |
| radarVerticalAngle | 180 | Total elevation in (0,180] degrees |
| radarContactTime | 5 | Seconds since observation, zero keeps only the current sample |
| radarTargets | infantry and vehicles | Space-separated selection, quote long lists as one argument |
| radarExcludeTarget | empty | Repeated exclusions take precedence |
| radarDetectProne | 1 | 0 skips prone infantry even in motion |
| radarMinSpeed | 0 | Optional class followed by minimum m/s |
| radarDirection | Moving | Optional class followed by None, Moving or Facing: which way the sign of whom it finds points on the maps. Moving: where he goes, from two findings two metres apart. Facing: where he looks, as the drone of the original game. None: a dot. Of a mission the default is Facing. |
| radarMinAltitude, radarMaxAltitude | unbounded | Optional class followed by an inclusive limit in metres. Negative values allowed. |
| radarAltitudeMode | Ground | Ground above the higher of terrain and water, Relative above the antenna, SeaLevel above the local water level. A missing required surface prevents acquisition. |
| radarMapTexture | optional | Layer or class followed by a local HUD texture |
| radarMapEffect | see below | Effect name followed by seconds |
| radarSound | silent | Existing one-shot HUD sound name |
| radarLoopSound | unchanged | Existing S_<projectile>_Looping projectile sound |
| radarAITarget | 0 | Allow bot perception to consider the physical, deployed, destructible projectile |
| radarOcclusion | None | None, Terrain, Static, Full or Optical |
| radarRequiresEngine | 0 | Require a running engine on the carrier |
| radarRequiresPower | 0 | Require an operational Electric rule in the functional damage system |
| radarDamagePart | unset | Armor, Engine, Electric, Rotation, Elevation, Steering, Transmission or Aero |
| radarDamagedRangeFactor | 1 | Range multiplier during degradation, from zero to one |
| radarDamagedSweepFactor | 1 | Positive period multiplier during degradation |

Terrain tests the heightmap. Static adds physical world collisions, Full adds
moving objects, and Optical also checks the smoke service. These are server
queries after selection and beam tests. A missing required service denies
measurements. Checks are limited to 64 per sensor and 256 per sample.
Unchecked targets never refresh a track. A later scan resumes with the next
sources and targets. Existing readings expire according to their normal memory.

Armor uses critical damage on the root. Other part names require a functional
profile. The standalone branch does not provide functional damage or smoke.
Only enable the corresponding options on builds with those services. A failed
part or lost supply resets startup. Changes of degradation discard old readings.
The low three bits of each existing channel flags byte indicate root, active
and degraded. No new fields or events. A reader ignoring the third bit still
receives only server-authorized measurements but cannot reflect the changed
range and period. The instrumented version is for matching clients and servers.

Selections accept Ground, Air, Naval, Vehicles, Infantry, Tank, APC, LightVehicle,
Artillery, MobileAA, StationaryWeapon, Helicopter, Aircraft, Boat, Ship and exact root
template names. Unknown vehicles can still match their category or model. The seven HUD
type values 0 through 6 map to Tank, APC, Helicopter, LightVehicle, Aircraft, MobileAA and Boat.
Class thresholds replace global ones. Without overrides the cylindrical range uses
horizontal distance and the beam is 15 degrees wide in the antenna frame. A partial
rotating sweep jumps back to its start without sensing both edges at once unless
the measurement interval crosses that reset. A projectile needs a server launch
and a player owner. A disconnect or team change retires its radar. A new activation
of a reused projectile starts again without inheriting the last launch or contacts.
A man on a ladder, a rope or a zipline, or below his parachute, is Infantry: what carries him there is no vehicle.

## Map and HUD

The map uses the source settings directly. No new map declaration is required.
On the maps of our pages a vehicle of the own side with a radar has a thin circle, as far as it reaches. The beam turns in it only for whoever is told what it finds
(`radar::tells`: the crew, and whom `radarShare` names); without a line of the mod that is the crew alone, as in the original game.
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
  BScan plots azimuth left to right and distance bottom to top. Compass is
  a bearing strip. Tactical is a north-up local plot with a mod-supplied
  background. Proximity places contacts at the perimeter with an open centre.
* setRadarNodeRange takes metres (0 inherits the source). setRadarNodeOrientation
  accepts Auto, North, Camera and Vehicle. setRadarNodeShowSweep, ShowContacts,
  ShowHeading and ShowOffscreen take booleans with the same setRadarNode prefix.
  Offscreen requires artwork. No setting changes server detection.
* Map and HUD accept independent Range, Center, Sweep, Pulse, Contact, Border,
  Trail, ContactGlow, Mask, Selected, Offscreen and class images. Background
  and Grid are HUD-only. Mask is projected into the clip rectangle, with the
  original map mask taking priority. Selected surrounds the nearest authorized
  mark in the filtered set. Offscreen points to an authorized mark beyond
  the edge. Both overlays are optional and cannot create a spot or a lock.
  Supply a transparent Border around the instrument or sensor range and
  ContactGlow behind a mark. Trail falls back to Sweep. Use HUD-relative paths.
  The beam texture points up. Missing Sweep and Pulse use geometric strokes.
  No stock texture path is required for extended radar. Defaults in seconds are
  ContactFlash 0.15, ContactFade 0.5, SweepTrail 0.25 and Pulse 0.4. Zero disables
  the effect. Trail cost is capped at three extra draws per antenna.

The Auto source provides RadarAvailable, RadarActive, RadarStarting, RadarDamaged, RadarRange
(metres), RadarSweepAngle (radians), RadarSweepProgress and RadarStartupProgress
(fractions). All authorized measurements contribute to RadarContact, RadarNewContact,
RadarContactCount and RadarContactString. RadarTargetDistance (horizontal metres),
RadarTargetBearing and RadarTargetElevation (radians) and RadarTargetAltitude (relative metres) describe
the nearest point relative to the occupied station.

For #20, RadarTargetAvailable, RadarTargetVisible and RadarTargetLost indicate
selection, camera projection (not line of sight) and one update on loss.
RadarTargetX/Y are normalized from the upper left when visible. RadarTargetClass
is the Kind ordinal (0 unknown). RadarTargetAge and RadarTargetTimeLeft describe
this sample in seconds, including the remote lease cap. RadarTargetSpeed and
RadarTargetDirection are estimated in m/s and radians clockwise from north after
two samples on the same authorized channel. Test RadarTargetSpeedKnown first.
RadarTargetClosingSpeed uses the local vehicle velocity, positive for approach,
and requires RadarTargetClosingSpeedKnown. RadarHullHeading and RadarTurretHeading
are root and occupied object yaw in radians. RadarStrength is the effective range
fraction. RadarTimeLeft is in seconds when RadarTimed is true.

HUD_RADAR_CONTACT and HUD_RADAR_CONTACT_AGE accept #D# (metres), #H# (clock
bearing) and, on aged measurements, #T# (seconds). English and French use
the same default notation. Mods can translate the full line. Bind
RadarContactWideString for Unicode or RadarContactString for legacy labels.

radarSoundCooldown sets the minimum acquisition interval in seconds (default
0.5). Simultaneous acquisitions share one alert. When several policies use the
same sound, the longest cooldown applies. radarPowerSound, radarPulseSound,
radarLostSound and radarFailureSound optionally bind local HUD events on the
automatic panel to mod-defined 2D sounds. No names are supplied by the engine.
A new reading may play radarSound after the initial
snapshot. A token selects a locally configured name. Missing sounds stay silent.
The optional projectile setting gates the default projectile loop on deployment,
startup and lifetime. It does not create another sound. Remote audio uses replicated
projectile events and may be late or absent under loss or on late join.

## The radars of the original game

One line turns all of the settings off and on again, in `openbf2.con`, in `GameLogicInit.con` or in the `Init.con` of a level (for that level alone):

    openbf2.radar.system Legacy

- **Legacy**: no line `ObjectTemplate.Ability.radar...` counts but `radarRadius`. Every vehicle and every projectile has the radar of the original game: a beam that turns once in 1.57 s, for who is aboard,
  drawn and measured by each client itself.
- **Advanced**: the lines count.
- **No line**: they count as soon as there is one in a `.tweak`. That line says it by itself.

Who makes a match can choose as well (`Radars` in [match-rules.md](match-rules.md)). It is fixed when the scripts of a level have run, and holds until its end. The drone of a commander is an asset and has its
own lines: it is measured either way.

A client goes by its server. The offer has it in its third byte: 0, the radars are measured; 1, they are those of the original game. A server that offers nothing, one of EA, leaves
every radar to the client, or one with settings would find nobody there. (`radar::levelScriptsRan`, `serverMeasures`)

## Missions

A mission tells where a man looks unless its settings say otherwise (radarDirection). Whom an antenna has found as well keeps that direction, whoever has measured him last.

A commander has sensors without a carrier: his drone, and what a mod adds to it (`docs/command-assets.md`, *Drones*). `radar::beginMission` takes a side, a place, a radius, an end and the same settings as
`ObjectTemplate.Ability`; `moveMission` and `endMission` do what they say. A mission measures, forgets and is sent like any other sensor and has no panel. As delivered it is a beam that turns once in 1.57 s, for the whole
side, and forgets after 1.5 s: what the drone of the original game showed. The page of the commander can restrict it to him or to a squad.

`radar::setJams` lets the rest of the game say what a sensor cannot see (`hides`), who is told nothing (`deaf`) and which men are not there (`ghosts`). Decoys are marks like any other: the client gets no
reference to an object with either of them, and so cannot tell them apart.

`radar::delivered(player)` is true for a client that has answered the offer: only then may the server stop sending the enemies themselves for his drone.

## Data flow and limits

The simulation visits player roots in occupied 256 m cells at up to 10 Hz. It filters
each source before merging last measured positions. Seats restrict only people on board,
even under Team. A driverless root has no Local operator. An empty seat cannot inherit a
departed player's rights. The local host reads the filtered view without a network trip.

Only clients identified by the existing OpenBF2 weather marker (6e46bd914)
are eligible for a private 12-byte version offer in a DataBlockEvent. The
identity uses the same seven padding bits following VoIP, without changing
ClientInfo size. Preserve the weather implementation on integration. Neither
identity is an authorization. Clients do not initiate RAD2 with EA servers.
Only an acknowledgement from the same connection opens delivery. Legacy OpenBF2
receivers ignore unknown block IDs. No extension traffic is requested for radius-only mods.
The RAD2 protocol uses little-endian fields, a session and a sequence. The 28-byte
header distinguishes empty authorized frames from revocations. Up to four onboard
descriptors (13 bytes each) and 20 readings (18 bytes each) fit seven 63-byte chunks
(440 bytes maximum payload). Version 4: the high bit of the life says that the direction
is where he looks, the bit above the kind that an antenna has him. Extra sources use the shared pool. The sender prioritizes
recent distinct points over duplicate readings. Positions use quarter-metre resolution, absolute
coordinates in (-8192,8192) m, no live target handles. Snapshots are rate limited to
four per second per recipient, one outstanding at a time. Empty revocations bypass
the interval. Points expire within one second unless renewed. Transport relies on
the engine's ordered delivery. A stalled acknowledgement stops further snapshots.

An optional server-only setBotReader callback receives a replacement list of measured
positions for each bot, including empty replacements. It is unset by default and cleared
at unload. It cannot resolve a target from the opaque reading key.
For #18, call beaconCandidate(observer, object, metres) on the server simulation
thread for an object found independently by normal perception. The check rejects
friendly, non-deployed, unarmored, dead, retired and out-of-range objects.
It never enumerates beacons or confirms sight. Check visibility and firing
rules separately and recheck eligibility before acting on a reused projectile.
No missile or bot behaviour or motion prediction is provided here. Fast crossings
between samples, zero-memory pulses over a delayed connection, maps beyond the coordinate
range, model-specific HUD classifications, authority changes under loss and mixed binaries
need live validation. An old binary cannot enforce a new radar setting in a modified mod.
Do not rely on mixed versions for private radar games.
