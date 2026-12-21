# Capture zones

Shipped, whoever is within `radius` metres of a flag counts, a tank as much as a soldier: one ball, or its upper half
(`isHemisphere`). A flag on a wall is then out of a vehicle's reach although the road runs right below it, and a square
or a street has to be covered by a ball that reaches into the houses.

These commands go below `ObjectTemplate.create ControlPoint` in the level's `GamePlayObjects.con`, next to `radius`. All
are optional; a flag without them is as shipped, to the last query.

| Command | Default | What it does |
|---|---|---|
| `ObjectTemplate.radiusVehicle 25` | `radius` | metres for vehicles, whoever sits in them; 0: they never count |
| `ObjectTemplate.radiusBot 15` | `radius` | metres for bots on foot; 0: they never count |
| `ObjectTemplate.captureBox 40/12/25` | none | a box in place of the ball: metres across, up and along; its middle is the flag's foot moved by `radiusOffset`, and it turns with the flag |
| `ObjectTemplate.captureBoxVehicle 60/20/40` | `captureBox` | the same for vehicles |
| `ObjectTemplate.captureOffsetVehicle 0/-10/0` | `radiusOffset` | the middle of the zone of vehicles, from the flag's foot along the axes of the level |

- `captureBoxVehicle` goes before `radiusVehicle`; `radiusVehicle` and `radiusBot` go before `captureBox`.
- `isHemisphere` cuts balls, not boxes.
- How many men a vehicle counts for is decided by the game mode: in `gpm_cq.py` and `gpm_coop.py` its first one.
- Only the server looks at them. Clients need nothing: they show the progress of the flag their player is told he is at.
- Bots stand where they count: within `radiusBot`, or the largest circle inside `captureBox`.
- The shipped BF2Editor does not know these lines and drops them when it saves the level.

## Where

`Game/Objects/Game/CaptureZone.h` has the rules and is tested by `Code/Tests/capture_zone.cpp`. `PythonHost::updateTriggers`
looks for each kind in its own zone when the control point has one (`findInCaptureZones`); the scripts ask for the same
trigger as ever. `ControlPointTemplate` keeps the settings and writes them out with the others.
