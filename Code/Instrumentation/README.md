# OpenBF2 Monitor v3.1

Windows x64, .NET Framework 4.8. [Design discussion](https://github.com/Ryan1490/OpenBF2/issues/1).
The ordinary build excludes instrumentation. Video is optional. No network service or audio recording.
Use on a local test game. The monitor only sees the client it launches.

## Build and run

From a configured Windows developer shell at the repository root, with the prerequisites in docs/building.md:

```bat
cmake --preset msvc-x64 -B out\build\monitor-x64 -DOPENBF2_INSTRUMENTATION=ON
cmake --build out\build\monitor-x64 --target bf2_client obf2_monitor_probe
Code\Instrumentation\Monitor\build.cmd out\monitor
Code\Instrumentation\Monitor\build_video.cmd out\monitor
powershell -NoProfile -File Code\Tests\monitor_checks.ps1 -Monitor out\monitor\Monitor.exe -Probe out\build\monitor-x64\obf2_monitor_probe.exe
```

Use a client directory with the usual x64 runtime dependencies. Set `diagnostics.enabled 1` in
`out\monitor\Diagnostics.con`. Replace the data directory below with your own directory containing mods.
For the original game data use `--mod bf2`. Add `--windowed` for 1920 × 1080.

```bat
out\monitor\Monitor.exe --game out\build\monitor-x64\bin_client\BF2.exe --data "D:\OpenBF2Data" --mod Aix_Extended
```

Use `--config <file>` for another local configuration. Options are read once before launching the client.
When disabled, the launcher starts the game and exits without creating the channel or writing a session.
Keep the console open while collecting. Stop by closing the game normally. Closing only the collector
discards unsaved history. The game never waits for the reader.

## Video and focus

Use the x64 VS 2022 shell and Windows SDK 10.0.26100 for the optional video helper.
Use the matching v3 instrumented client. Enable both diagnostics.enabled and
diagnostics.video.enabled in Diagnostics.con. Capture.exe targets the foreground BF2 window
of the launched process through Windows Graphics Capture. No desktop fallback. On focus loss
capture stops and the last picture may remain visible in playback until the game returns.
Video can contain names, chat, menus and other visible information. Review before sharing.

Hardware H.264 is required. Defaults are 1280 × 720, 30 fps target and 5000 kbps.
Even dimensions 320–1920 by 180–1080, 5–60 fps and 500–20000 kbps are supported.
The GPU scales with aspect ratio preserved. Compressed packets stay in memory (128 MiB cap).
The export starts at the first keyframe in the window. Temporary MP4 and CSV files are
created at export and removed after packaging. The manifest reports missing frames or
an unavailable worker. The telemetry channel continues without video.

Schema 3 keeps raw intervals. Only rows with included=1 count toward activeFps and
maxActiveMs. Both endpoints must be in the same foreground period. The collector samples
focus approximately every 40 ms, so very brief switches can go unnoticed.
video.csv maps video_s to the session clock t. Use the marker timestamp in events.jsonl.
To test the video path, append -Video to the test command above. Capture.exe --test
in a fresh temporary directory encodes and decodes a synthetic clip. It creates capture.mp4
and video.csv in the current directory. Neither test captures real windows.

## Record an incident

Press F10 while the game has focus. It is polled every 40 ms without taking the key away from the game.
Hold briefly. No further marker is accepted during the post-event interval. A ZIP appears in
`sessions` beside the configuration, with 30 seconds before and 5 seconds after by default.
History accepts 5–300 seconds, post-event time 0–30. An exit snapshot is also written, even on
abnormal process exit if the monitor survives. A pending marker is then included in the exit snapshot.
Archives are never uploaded or automatically removed.

- `manifest.json`: schema, UTC export time, elapsed window, source, executable SHA-256, process exit code and session-wide loss counters.
- `events.jsonl`: elapsed seconds t, completed render count f (null for local observations), category c and event e. HUD state is sampled on change. Initial values are carried from before the window when known. Health is a ratio. Hit means the HUD direction indicator, not necessarily a new damage event.
- `frames.csv`: successful render calls, not physical display refreshes. Intervals include loading stalls and gaps after drops. HUD updates can precede the corresponding render.
- `process.csv`: resident MiB and percent CPU across all logical processors, sampled once a second.
- `summary.md`: human-readable overview. A missing engine stream does not prove a quiet game.

The optional log reader classifies new warning, error, assertion and crash lines from OpenBF2Client.log
and RendDX9Rebuilt.log once per second. It reads at most the last 64 KiB per poll per file. Rotation,
truncation and partial lines can lose entries. It never includes free-form log text. Review archives
before sharing. To distribute the collector, include Monitor.exe, Capture.exe, Diagnostics.con
(disabled), this file, the corresponding Monitor sources and the repository license.
Each user needs their own compatible client and local data.

## Visibility

Set `diagnostics.visibility 1` for local tests. Up to five times per second while a local
camera supplies a view, the client samples the rendering thread. Correlate visibility.csv
with video.csv using t (session seconds). The frame f is the upcoming successful render
number, so a failed render may share a number with a retry. The CSV is absent without samples.

- camera records matrix translation, Z axis, player FOV, configured view distance and scaled
  far plane. The optional x/y/z and distance describe the controlled object. Empty fields
  mean the player has no controlled object. A detached camera alone does not identify its mode.
- grid records each observed frustum origin, far plane, collision selector and candidate
  count after spatial filtering. Multiple passes can differ within one frame.
- vehicle identifies a root PlayerControlObject by runtime ID and sanitized template
  (31 bytes maximum). Distance is from that grid origin to the object centre. Only accepted
  and fade_zero have a measured fade, scaled radius and computed squared threshold.
  The engine compares squared distance minus squared radius. Disabled and predicate
  indicate early exits. No_geometry means the hierarchy continues without a root fade test.
  Acceptance does not guarantee pixels. Absence can also mean earlier filtering or a pass
  outside the sampled thread. Terrain and final GPU output are outside this probe.

Each sample allows eight grids and 64 vehicle decisions total. visibilityOmitted counts
excess grids and decisions in recorded grids. Transport losses are separate.

## Selection stages (3.1)

Use the matching reader. The mapping retains the V3 record size. New kinds 18–21
are control, spatial, terrain and early rejection. The visibility switch covers all.
Join stages.csv and rejections.csv to visibility.csv by f and pass, then object_id.

- control records the local controlled object on sampled views and also when its
  presence or ID changes between rendered views. An empty ID means no object.
  Templates are sanitized. No player names or addresses are emitted.
- spatial reports binary tree and quadtree result sizes before the individual
  frustum test, outside counts its rejections and bypass indicates no fade pass.
- terrain reports the renderer's per-frame terrain batch counter after a successful
  render. This includes auxiliary and shadow work. It cannot prove visible terrain.
- rejections.csv lists the first 64 early object rejections per sampled view by
  tree predicate or individual frustum test. The limit is independent of the 64
  vehicle decisions. Excess records add to visibilityOmitted. A whole subtree
  rejected without visiting its leaves cannot provide individual IDs.

## Transport

The launcher creates a random session-local mapping, passes the name to the child via OBF2_MONITOR
and owns the reader. A matching client opens it once. There is no game command channel.
The 32-byte header contains little-endian uint32 magic 0x314d424f, version 3, capacity 8192,
mask (1 frames, 2 HUD, 4 visibility), int64 published sequence and contention losses. Records are 128 bytes:
int64 sequence and QPC ticks, uint32 completed frames and kind, float32 value, uint32 flags.
Kinds 1–5 represent frame, health (bits 0 blink and 1 killed), hit visibility, spawn and death.
The extension contains 16 floats and a 32-byte name for kinds 14–17 (camera, grid, vehicle,
omissions). Ignore it for other kinds. Older clients and readers reject the changed layout.
The writer marks a slot negative, fills it, then publishes a positive sequence. The reader checks
the sequence before and after the copy. A concurrent writer drops its event rather than waiting.
The local history also caps at 200,000 rows. Export is synchronous in the separate collector;
a slow disk can cause a reported overrun. Use the same scene with and without monitoring to measure cost.
