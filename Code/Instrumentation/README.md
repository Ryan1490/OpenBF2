# OpenBF2 Monitor v5

Windows x64, .NET Framework 4.8. [Design discussion](https://github.com/Ryan1490/OpenBF2/issues/1).
The ordinary build excludes general instrumentation. Video is optional. No network service or audio recording.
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

### Optional sound diagnostics

The Windows x64 client and BF2Audio.dll also support a separate local sound channel in
ordinary builds. Use matching binaries and Monitor.exe. Set both `diagnostics.enabled 1`
and `diagnostics.sound 1` in Diagnostics.con. Launch as above and press F10, or exit.
No mod changes or sound logging flags are required. The dedicated server has no writer.
Use `diagnostics.soundObject m134` for a substring of the template, owner or file,
and/or `diagnostics.soundFamily heavy` for an exact class. Omit both to see everything.
Set `diagnostics.sound 0` to disable the channel.

The archive contains SoundClasses.csv (loaded templates, choices, alternatives, counts),
SoundEvents.csv (requests, scheduling, culling, allocation and sampled source levels)
and SoundWarnings.log (conflicts and review hints by cause). Positive levels are before
device output. A hint alone is insufficient to reclassify a sound. The channel holds
up to 24,576 templates (subject to a shared 4.56 MiB string pool) and 8,192 event
slots. The monitor retains up to 32,768 matching events
in the configured history, scoped to the latest classification. Check the header of
SoundWarnings.log for omissions, losses and generation changes before interpreting silence.
Keep the console open while collecting. Stop by closing the game normally. Closing only the collector
discards unsaved history. The game never waits for the reader.

## Registry profiles (5.0)

Enable diagnostics.enabled, diagnostics.hud and diagnostics.watchEnabled locally.
Use diagnostics.catalog 1 to discover numeric and boolean bindings without sampling
their values. A selection also enables discovery. Text bindings are excluded.
Append the following to Diagnostics.con or pass a separate file with
`--profile HitDirection.con`. Profiles accept the five registry directives below and diagnostics.armor.
It replaces the local variable list for this launch and cannot enable the recorder,
MCP, video or a locally disabled HUD. Share the profile alone.

```text
diagnostics.catalog 1
diagnostics.watchHz 60
diagnostics.changesOnly 1
diagnostics.watchHUD PlayerAngle
diagnostics.watchHUD HitDirectionAngle
diagnostics.watchHUD HitDirectionShow
diagnostics.watch player.hitFromDirection
```

Up to 16 distinct case-sensitive names, 63 ASCII identifier characters including
dots. Rates 1–120 Hz are upper bounds limited by HUD updates with a local player.
Changes-only compares exact values at sample time. Shorter transitions can be missed.
Names resolve against the active registry when its owner or size changes. The
collector never receives an address. The player bearing is a separate explicit
adapter in radians. Other private C++ values require a new adapter.

F10 includes variables.csv (catalog, type, selection, unknown requests) and
watch.csv (session time, frame, qualified name, value, initial). A carried value
at the window boundary has initial=1 and an empty frame. This is the HUD update
sample, not a guarantee of the final pixel or the original damage source.
Use the existing camera, control, visibility, bots and events streams alongside it.
Monitoring a large number of rapidly changing values increases ring pressure.
Check the manifest drop counts. Use diagnostics.watchEnabled 0 to disable the registry.

## Video and focus

Use the x64 VS 2022 shell and Windows SDK 10.0.26100 for the optional video helper.
Use the matching v5 instrumented client. Enable both diagnostics.enabled and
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

Set `diagnostics.visibility 1` and `diagnostics.camera 1` for local tests. Up to five times per second while a local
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
are control, spatial, terrain and early rejection. The visibility switch covers spatial
and rejections. Enable control and terrain separately.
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

## QuadTree observations (4.1)

Set diagnostics.quadtree to 1. This works independently of diagnostics.visibility.
Enable camera, control and visibility too for before/after comparisons. A detected
control transition requests a sample on the next view if the current one is unsampled.
Join rows by frame f, pass and collision selector. Use t for video alignment.

- quadtree.csv reports root availability, registered objects, placements (one object
  can occupy several cells), projected plane count, filter mode, tested cells, pruned
  cells, fully contained cells, duplicates, predicate and flag skips, direct outputs
  and candidates for a 3D retest. Tested counts only actual 2D tests, not descendants
  accepted in bulk. An empty plane set accepts the root. Check clipped and the
  manifest's quadClipped before interpreting incomplete branch evidence.
- frustum.csv records the actual source edge per plane and the cornersDirty flag
  without refreshing the corners. A plane index of -1 indicates no projected plane.
  planes.csv gives the projected normals, offsets, rejected cell counts and root bounds.
- tracked.csv follows up to 16 nearby root player-control objects accepted within
  250 world units for 15 seconds after observation. This is a bounded sample biased
  towards nearby objects. IDs may be reused. last_template is from the prior observation.
  missing means registry lookup failed, no_handle means no grid link, other_tree means
  a different culler (normal for the opposite collision pass). selected means past
  this tree only. Check downstream frustum and fade results separately. predicate,
  hidden and duplicate are individual filters. pruned requires a recorded rejected
  ancestor for every placement. plane, margin and node describe the last such match.
  Margin is signed plane distance minus node radius, in the engine's plane scale.
  unvisited is inconclusive. The lookup retains at most 256 branch rejections per
  pass and checks at most 16 placements and 32 ancestors each. No game pointers
  persist between queries. Selection is unchanged.

## Switches and bot observations

Use diagnostics.enabled as the master switch and 1 or 0 per channel in Diagnostics.con.
Restart the monitored session after changes. Frames, HUD, process, logs, focus, hotkey,
video.enabled, camera, control, visibility, terrain, bots and mcp are separate options
under diagnostics. Disabling focus omits focus changes and includes all frame intervals.
The foreground check for F10 and video privacy still applies.

With diagnostics.bots enabled, bots.csv samples up to 128 AI players twice per second
while rendering a loaded level. The root controlled object is found by following at most
16 parent links. Speed is displacement per second, only between consecutive live samples
of the same player, team, object and template up to 1.5 s apart. No human player names.
diagnostics.bots.behaviour additionally reads the local instrumented AI module's last
observed behaviour index at decision time for player IDs 0–255. Minus one means no
active behaviour. Blank means unavailable, dead or over one second old. Check
behaviour_age_ms. IDs may be reused and this cannot reveal remote server decisions.

## Local MCP reader

V5 adds list_variables(id, prefix?, offset?), watch(id, variable) and
get_history(id, variable, start, end, offset?, limit?). Use the exact name,
for example hud.PlayerAngle. watch returns status and a suggested configuration
line only. get_history filters watch.csv before pagination. read_window also
supports the watch stream. Older captures remain readable via their original
streams and do not have a registry. For the registry tests use the watch case
ZIP as MONITOR_FIXTURE and set MONITOR_WATCH=1.

Set diagnostics.mcp and diagnostics.enabled to 1. Register MonitorMcp.exe as a stdio
server in your assistant using its absolute path. It reads Diagnostics.con and sessions
beside the executable. It checks both switches on every request. Restart the server
after enabling it. This separate process has no game control or network listener.

- list_captures returns up to 50 completed archive IDs, newest first.
- capture_info takes id and returns the manifest with session start and end times.
- read_window takes id, stream, start and end in session seconds (up to 60 s).
  Streams are events, frames, process, visibility, stages, rejections, bots,
  quadtree, frustum, planes, tracked and video
  (time index only). Use next as offset for subsequent pages. Up to 200 rows per call.
  ZIP limit 512 MiB, stream limit 32 MiB. Use trusted local captures only. No raw
  video, arbitrary files, live game state or commands. An assistant can send returned
  rows to its model provider. Check what is shared before enabling the integration.

For the standalone tests, set MONITOR_MCP to the executable and MONITOR_FIXTURE to
the synthetic visibility case ZIP printed under the test data directory. Run
`node --test Code\Tests\monitor_mcp.test.cjs`. Node is only required for this test.

## Transport

The launcher creates a random session-local mapping, passes the name to the child via OBF2_MONITOR
and owns the reader. A matching client opens it once. There is no game command channel.
The 32-byte header contains little-endian uint32 magic 0x314d424f, version 3, capacity 8192,
mask (1 frames, 2 HUD, 4 visibility, 8 control, 16 terrain, 32 bots, 64 behaviour,
128 camera, 256 quadtree), int64 published sequence and contention losses. Records are 128 bytes.
Kinds 23–26 are tree totals, projected plane, tracked object and source edge.
Kind 22 carries bot samples. Use the matching collector, client and AI module.
int64 sequence and QPC ticks, uint32 completed frames and kind, float32 value, uint32 flags.
Kinds 1–5 represent frame, health (bits 0 blink and 1 killed), hit visibility, spawn and death.
The extension contains 16 floats and a 32-byte name for kinds 14–17 (camera, grid, vehicle,
omissions). With mask bit 512 the launcher passes the sampling parameters and bounded
name list to the child via OBF2_HUD_WATCH. Kinds 27–30 use the first 64 extension
bytes for a zero-terminated ASCII key. Kind 27 flags are 1 bool, 2 int or 3 float.
Kinds 28 and 29 carry the boolean or signed integer bits in flags, kind 30 uses
the float value. The record size is unchanged. Use a matching V5 collector and client.
The writer marks a slot negative, fills it, then publishes a positive sequence. The reader checks
the sequence before and after the copy. A concurrent writer drops its event rather than waiting.
The local history also caps at 200,000 rows. Export is synchronous in the separate collector;
a slow disk can cause a reported overrun. Use the same scene with and without monitoring to measure cost.

### Vehicle destruction profile (5.1)

[CHOSEN, not recovered] Ryan1490/OpenBF2#1. Start the instrumented client
with Monitor.exe and --profile ArmorComponent.con. Requires diagnostics.enabled
and diagnostics.watchEnabled. Set diagnostics.allowArmor 0 locally to veto
this stream even with a profile. No HUD or video dependency. Default off.
Mask bit 1024 enables kind 31 in the existing ring. Name is a bounded ASCII
label. Slot 3 and 4 carry low and high halves of the unsigned effect ID.

Use read_window with stream armor, or read armor.csv in publication order.
Filter by object_id, then tick and t. f counts completed frames. Mobile roots
except soldiers only. before_wreck captures the previous HP and the new HP
before the state change. before_message and after_message surround message 24.
step samples the first two seconds of wreck updates. Small sub-unit wreck
decay changes are omitted outside transitions. The select row carries the
threshold (101 means not applicable elsewhere). Effect rows name the effect
instead of the owner. started confirms start dispatch, not visible particles.
stop_request covers tracked effects. remove_request is a request to destroy
or reset, not confirmation of disposal. sleeping=-1 means no physics node.
v and w are raw linear and angular velocity. server indicates a locally
authoritative simulation. Check drops before diagnosing missing events.

### Motion samples (5.1.1)

The same ArmorComponent profile also records motion.csv (kind 32, read_window
stream motion). Match object_id and tick to armor.csv. For the wreck tick and
three subsequent ticks, awake rigid roots log entering drag, after drag, after
pending linear impulse, after acceleration and friction, and after damping.
v is current velocity, a is accumulated acceleration, f-prefixed axes are
friction, i-prefixed axes are pending linear speed, contact is the engine
contact flag. Impulse values remain in the accumulator until the end of the
step. Compare velocities between rows rather than adding the impulse twice.
The bounded 256-slot ID cache replaces an older entry on collision. Missing
samples do not prove a stop. This does not change physics or the wire protocol
between game clients and servers.
