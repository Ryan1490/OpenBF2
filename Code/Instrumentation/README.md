# OpenBF2 Monitor v1

Windows x64, .NET Framework 4.8. [Design discussion](https://github.com/Ryan1490/OpenBF2/issues/1).
The ordinary build excludes instrumentation. No network service, remote commands, screenshots, sound or video.
Use on a local test game. The monitor only sees the client it launches.

## Build and run

From a configured Windows developer shell at the repository root, with the prerequisites in docs/building.md:

```bat
cmake --preset msvc-x64 -B out\build\monitor-x64 -DOPENBF2_INSTRUMENTATION=ON
cmake --build out\build\monitor-x64 --target bf2_client obf2_monitor_probe
Code\Instrumentation\Monitor\build.cmd out\monitor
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
before sharing. To distribute the collector, copy Monitor.exe, Diagnostics.con (disabled) and this file.
Each user needs their own compatible client and local data.

## Transport

The launcher creates a random session-local mapping, passes the name to the child via OBF2_MONITOR
and owns the reader. A matching client opens it once. There is no game command channel.
The 32-byte header contains little-endian uint32 magic 0x314d424f, version 1, capacity 8192,
mask (1 frames, 2 HUD), int64 published sequence and contention losses. Records are 32 bytes:
int64 sequence and QPC ticks, uint32 completed frames and kind, float32 value, uint32 flags.
Kinds 1–5 represent frame, health (bits 0 blink and 1 killed), hit visibility, spawn and death.
The writer marks a slot negative, fills it, then publishes a positive sequence. The reader checks
the sequence before and after the copy. A concurrent writer drops its event rather than waiting.
The local history also caps at 200,000 rows. Export is synchronous in the separate collector;
a slow disk can cause a reported overrun. Use the same scene with and without monitoring to measure cost.
