# Per-frame render measurements

`[CHOSEN, not recovered]` The client can write, for every frame, the processor time, the graphics card
time and the number of draws and triangles. It is a measuring tool for renderer changes and is off by
default: without the environment variable `BF2_MEASURE`, the frame loop only tests a flag. No console
command is added, so mods and network play are unaffected.

The retail timedemo (`demo.timedemo 1`) measures whole frames and stays available. It cannot tell the
processor from the graphics card, and a display limit (vertical sync, a driver frame limiter) hides
any gain. `BF2_FRAME_TRACE` prints per-second averages of the main loop.

## Use

`BF2_MEASURE` names a text file with one setting per line. Empty lines and lines starting with `#` are
ignored; a line that is not understood is reported in the renderer's log and skipped.

| Line | Meaning | Default |
| --- | --- | --- |
| `output <path>` | Table to write. Required: nothing is measured without it | none |
| `stop <tick>` | Write the table and stop measuring at the first frame drawn after that world tick | when the renderer shuts down |
| `seconds <n>` | The same, `n` seconds after the first frame. For a match: only a demo has these ticks | no such end |
| `present <n>` | Show one frame in `n`. The others are drawn but never displayed, so a display limit applies `n` times less often | `1` |
| `gpu <0 or 1>` | `1` isolates the graphics card time, see below | `0` |
| `steps <0 or 1>` | `1` also takes the time of each stage of a frame, see below | `0` |
| `capture <tick> <name>` | Write `Screenshots/<name>.png` in the profile directory from the first frame drawn at that world tick or later. List captures in tick order | none |
| `command <tick> <line>` | Run a console command at the first frame drawn at that world tick or later, such as a change of the weather. List commands in tick order | none |

While a demo plays with `BF2_MEASURE` set, the client also leaves the loaded-map screen by itself, as if
the player had pressed JOIN GAME. A measured run therefore needs no input: the retail playback
(`+demo <config>`) starts, follows its camera track and closes the game at its end.

Play the same demo with the same `demo.renderfps` to compare two builds. The frame times vary between
runs, but the sequence of frames, ticks and camera positions does not.

Keep the smallest time of each frame over about five runs. Other programs can only slow a frame down, and
not the same one every time, while a hitch caused by the engine comes back in each run. Single runs of one
build differed by up to 30 % with other programs busy; the smallest times agreed within 2 %.

## Output

The table is a semicolon-separated text file with a header line, one line per rendered frame. The last
frame is left out because nothing marks its end.

| Column | Meaning |
| --- | --- |
| `tick` | World tick the frame was drawn at, `-1` before the first frame of a game |
| `frame_ms` | From the start of this frame's rendering to the start of the next: rendering, game update and waits |
| `render_ms` | Inside `Renderer::renderFrame`, waits included |
| `present_ms` | Inside the display call |
| `fence_ms` | Waiting for the card to finish an earlier frame |
| `gpu_ms` | Card time between the first and the last command of the frame, `-1` when unknown |
| `slack_ms` | `gpu 1` only: how much longer than the processor the filler kept the card busy, otherwise `-1` |
| `draws`, `triangles` | Draw calls and primitives issued |
| `presented` | `1` when the frame was displayed |

The processor's own work is `frame_ms - present_ms - fence_ms`.

With `steps 1` two columns follow for each stage, `cpu_<stage>` for the processor (waits not taken out) and `gpu_<stage>` for the card, 0
when a frame did not have it. The stages in their order: `shadows` (everything before the picture itself: updates, shadow maps, reflections),
`depth` (the clear and the depth-only queue), `ground` (the terrain's first part), `objects` (distant trees and the queues of the world),
`grass`, `terrain` (its last part and the roads), `sky` (sky, fog and the passes over the picture's depth), `effects` (decals, particles,
water, transparent objects, weather), `picture` (post-processing), `weapon` (the first person), `interface` and `finish`. Use it with `gpu 1`:
otherwise the card may have waited for the processor within a stage. What the display call itself does, such as putting the samples together,
comes after the last timestamp and is in no column.

## Graphics card time

The processor and the card work in parallel. When the processor is the slower one, the card waits for
the next batch in the middle of the frame, and the interval between two timestamps measures the
processor. With `gpu 1`, each frame starts with copies between two large surfaces that last longer than
the processor needs to issue the whole frame. The card then draws the frame without interruption, and the
first timestamp is taken after the copies. Their number adapts to keep about two milliseconds of margin;
a frame with a `slack_ms` near zero was not isolated and should be discarded.

`gpu 1` makes the processor wait for the card in every frame. Use one run for the card and another, with
`gpu 0`, for the processor.

## Limits

- `draws` and `triangles` come from the renderer's statistics block. `RaShader::draw` bypasses it, as in
  the original, and is counted separately.
- The timestamp queries exist on Windows and under DXVK. Where the device refuses them, the log says so and
  `gpu_ms` stays at `-1`; the other columns are still written.
- A demo replays recorded network traffic. Bots, server collisions and game logic are not recomputed, so a
  playback does not measure them.
- The table is written in one go at the end. A crash before the `stop` tick loses the run.
- The client slows down when its window loses the focus. Leave the keyboard and the mouse alone during a run.
