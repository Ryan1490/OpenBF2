# Level loading

`[CHOSEN, not recovered]` The rebuilt client loads the same files as retail, in the same order, with
the same result. This guide describes where it spends less time, and the log that shows it.

## Loading screen

Retail repaints the loading screen on every progress event (`ECMenu` 4, `ModuleGame::handleEvent`):
from the load callback at most every 1/30 s, and once for each effect loaded. Each repaint ends in a
present, so a frame limiter or vertical sync holds every one of them for a whole frame. A level with
1,000 effects then waits for 1,000 frames ([issue #41](https://github.com/kr4uzi/OpenBF2/issues/41)).

`Core/LoadingRepaint.h` picks the events that repaint: the first one, the first one at 100 percent,
and any other 0.1 s after the last repaint ended. Activating the window and opening a loading screen
start over. Progress, the movie's content and the events themselves are unchanged. The idea of
spacing the repaints comes from jussimir's [pull request #43](https://github.com/kr4uzi/OpenBF2/pull/43)
(GPL-3.0). On macOS the host is still serviced on every event ([macOS port](macos-port.md)).

## LoadTime.log

The client appends one entry per level load to `LoadTime.log` in its working directory:

```text
2026-01-31 20:15:00 Levels/strike_at_karkand/: 9.84 s
  Start 0.31 | Objects 2.42 | Terrain 0.35 | Templates 1.20 | Sounds 0.90 | Geometries 1.83 | Textures 1.02 | - 1.81
  Loading screen: 61 repaints in 0.43 s, 1042 left out
```

- The first line has the level and the whole time, or `interrupted` for a load that was abandoned; that
  entry is written when the next load starts.
- The second line has the parts of the load in order, in seconds. The names are those of the progress
  events (`ECCore` 4 and `ECHud` 7): `Objects` runs the object scripts, `Geometries` loads the meshes
  and their effects, and `-` has no name of its own.

## Checks

`bf2_loading_repaint_check` needs no game file.
