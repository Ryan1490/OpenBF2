# Split step

`[CHOSEN, not recovered]` In a local game the retail client runs the whole simulation step of the server inside
one frame, 30 times a second. With 64 bots a step costs more than a frame at 144 Hz, so one frame in five
comes late and the picture stutters at 30 Hz. The client now runs the step in four parts, at most one a frame.
The step itself does not change: same parts, same order, same 30 Hz, same input.

## Parts

| Part | What it holds (`GameServer`) | When it runs |
|---|---|---|
| Rules | received packets, game logic, bots | at the head of the last frame before the step is due |
| World | the player's input, events, players, weapons, objects, physics | when the step is due, right after the input is read |
| Collisions | collisions, end of the physics frame, sound | at the head of the next frame |
| Services | demo recording, connections, votes, statistics, then the Python update | at the head of the frame after |

The head of a frame comes before the frame reads the simulation clock and the input. A part that runs there
delays no input: it takes the place of the time the frame would have waited for the display.

`Game/Main/StepSchedule.h` chooses the part from the length of the last frames and the time left. Below 67
frames a second, or when fewer frames than parts are left before the next step, parts share a frame or the
step stays whole. A step always ends before the next one starts.

## What the player sees

The player's own shot shows earlier than with whole steps: the frame that fires it no longer runs the rules
and the collisions first. What collisions decide (an impact, a hit marker) shows one frame later.

Frames drawn between the world and its collisions must not show a half-done step:

- Gravity pulls a soldier down before the collisions push him back to the ground, 1.6 cm a step. The objects in view
  are drawn where a push like the last one will put them, and put back after the frame. Whatever exceeds the push
  before it by more than 2 cm is a shock, which does not come back.
- The world takes the wheels of every vehicle that is awake to the end of their suspension; the collisions push them back
  up from there, and give the wheels of a tracked vehicle the rest of their turn. Wheels are drawn where the last step left
  them on their vehicle. Without that, wheels and tracks sink into the ground for one frame of every step.
- The movement of a soldier forgets the ground under his feet, and the collisions find it again. The animations
  see the footing of the last step meanwhile, or he would land again at every step.
- The rules count the new tick. The frames drawn before the world moves still read the last one, as they would
  between two whole steps.
- If the rules make a soldier appear, die or change seat in view, or touch the local player, the rest of the step
  follows at once, in the same frame.

## What the step finds

The frames drawn between two parts leave the step alone:

- `Soldier::getCollisionSkeleton` poses a soldier once a step to test shots against him, and knows it by the tick of
  his last pose. A pose drawn between the rules and the collisions does not write that tick.
- A frame moves the body of a fallen soldier along with his rag doll. The next part finds him back where the last one
  left him.
- A command can start the round over after the rules are done. The tick count starts again, and the rules run anew for
  the new round.

Weapons in hand, cameras and effects do keep the place they were drawn at. Nothing in the collisions reads it.

## When the step stays whole

A dedicated server, a game with a remote player, a menu, the console, a movie, a paused or inactive window, a
demo played back, any simulation rate but 100, and anything but a round in play: level changes, round starts and
round ends happen in whole steps, as shipped. A console command queued by the HUD first ends the step.

## Settings

| Setting | Effect |
|---|---|
| `game.splitStep 0` (console, also typed in the game) | whole steps from the next one on; `1` goes back to parts, no value shows the setting. Default `1` |
| `BF2_SPLIT_STEP=0` (environment) | the same, from the start |

## Checks

`bf2_step_schedule_check` needs no game file: it plays made-up frames at 25 to 240 a second and checks that parts
keep their order, end before the next step and share no frame when there is room.

| Variable | `SplitStep.log` |
|---|---|
| `BF2_SPLIT_LOG=1` | every two seconds: the longest frame between two steps, the cost of each part |
| `BF2_SPLIT_LOG=2` | the same, four seconds in parts and four seconds whole, in turn |
| `BF2_SPLIT_CHECK=1` | what the frames drawn between two parts changed in the world (position, speed, hit points, flags, bot orders of every object), and how far from its place each object was drawn while its collisions waited. Whole objects only, not their wheels |

| Variable | `SplitWheels.log` |
|---|---|
| `BF2_SPLIT_WHEELS=1` | for every frame, the height and the turn of the wheels of up to six vehicles, as drawn on their vehicle |
| `BF2_SPLIT_WHEELS=2` | the same, four seconds as they should be, four as the step has them while its collisions wait and four in whole steps, in turn (`mode` 0, 1 and 2; `PARTS`, `LEFT` and `WHOLE` in `SplitStep.log`) |

Measured on two mod maps with 64 bots, in a small window at 144 frames a second (6.9 ms each), parts and whole steps in
turn within the same battle: the longest frame between two steps goes from 8.5 and 8.3 ms to 7.0 ms, and the time from
reading the fire button to showing the shot from 8.5 and 8.2 ms to 6.9 ms.
