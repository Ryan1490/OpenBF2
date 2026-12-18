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

## Start-up

Two queries whose answers nothing needs are left out:

- **DxDiag** (Windows). Retail asks the DxDiag provider for the installed DirectX version, then refuses to
  start under 9.0c. `Direct3DCreate9` already returns null there, so the provider is asked only to
  name the version in that refusal. The display memory that retail reads from the same provider comes
  from `IDirect3DDevice9::GetAvailableTextureMem`, as on the native ports. Both count shared memory, and
  the only reader compares the figure with 240 MB.
- **Quality benchmark.** `videoOptionsInitialize` ran the quality heuristic and dropped its result.
  The heuristic pins the process to one core and sleeps for a second. `VideoSettings` still runs it
  where the result is used.

## Scripts

A level runs several hundred thousand script lines. `OldConsole` builds one string stream per line, for
its arguments, where retail builds up to three and reads the same first word from each; `firstWord`
reads that word by the same rules. `ConsoleObjects::findInMultiMap` searches the command table once per
command instead of twice. The dedicated server gains as much as the client.

## Reading ahead

Three parts of a load know their files in advance: the sounds (`BfSound`), the meshes
(`GeometryTemplateManager::loadUsedTemplates`) and the textures (`textureManagerSweep`). They announce
them through `io::IFileReadAhead` (`FileManager::queryInterface`, `IID_IFileReadAhead`), and
`IO/File/ArchiveReadAhead` reads and decompresses them on other threads while the main thread goes on
opening them one by one.

- **Same bytes.** `ZipArchive::open` and `readFile` use an entry that was read ahead when its size and
  checksum are right. In every other case (not announced, not reached yet, damaged) they read it
  themselves, as before. Names resolve through the mounted archives in the same order.
- **Threads.** The processor's threads less two, at most eight. The workers open the archives on their
  own and touch no engine object, so nothing else has to be thread-safe.
- **Memory.** At most 256 MB wait to be used (64 MB in a 32-bit build), or one larger file.
- **Optional.** A caller gets null from `queryInterface` when the file manager has no read-ahead, as
  in a dedicated server, and loads as before. A retail `BF2Audio.dll` answers no names and loads as
  before.

## Sound rework

The sound rework gives the heavy sounds a low end, and explosions a low layer, when their files load
([Sound rework](retail-fixes.md#sound-rework-aix-build-featsound-impact)). `SoundFile::load` has three steps for it: `read` and `finish` belong to
the main thread, and `shape` computes on the PCM of its own file. `BfSoundEngine::loadAllFiles` takes the
files 128 at a time and shares their `shape` out between at most eight threads, its own included. OpenAL
gets the same samples, in the same order, as from one thread.

## Compiled effects

Compiled effects are cached per mod, and follow the shader files and the video settings:
[Compiled effects follow the shaders and the video settings in use](retail-fixes.md#compiled-effects-follow-the-shaders-and-the-video-settings-in-use).
The first load with another combination compiles the effects it needs once.

Retail looks for a valid technique as soon as it has read an effect from the cache, and again when the
shader is built. The first search makes the driver build the effect's shaders and waits for them. An
effect is only cached once its technique is valid, under a key that names the adapter and its driver, so
an effect with a single technique needs neither search. `EffectManager::validateEffects` validates all
of them together at the end of `ResourceManager::postLoadLevel`: the driver takes about half as long
that way, and the first draw of an effect still finds its shaders built.

An effect that is first needed while playing is not validated; its first draw builds its shaders, in the
frame where retail would have validated it. Effects with several techniques are searched as in retail.

## LoadTime.log

The client appends one entry per level load to `LoadTime.log` in its working directory:

```text
2026-01-31 20:15:00 Levels/strike_at_karkand/: 9.84 s
  Start 0.31 | Objects 2.42 | Terrain 0.35 | Templates 1.20 | Sounds 0.90 | Geometries 1.83 | Textures 1.02 | - 0.76 | Effects 1.05
  Loading screen: 61 repaints in 0.43 s, 1042 left out
  Read ahead: 1480 files, 212 MB, 8 threads; 1391 ready, 77 waited for (0.08 s), 12 not reached
```

- The first line has the level and the whole time, or `interrupted` for a load that was abandoned; that
  entry is written when the next load starts.
- The second line has the parts of the load in order, in seconds. The names are those of the progress
  events (`ECCore` 4 and `ECHud` 7): `Objects` runs the object scripts, `Geometries` loads the meshes
  and creates their effects, `Effects` validates them, and `-` has no name of its own.
- `Read ahead` appears once per batch: sounds, meshes, textures. `not reached` counts the files that the
  main thread asked for before a worker got to them.

## Checks

`bf2_loading_repaint_check`, `bf2_effect_sources_check`, `bf2_archive_read_ahead_check` and
`bf2_zip_archive_read_ahead_check` need no game file. `bf2_archive_read_ahead_check <archive>...`
compares every entry of the given archives with a plain read and prints the time of both.
