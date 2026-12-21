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

### Compiling on several threads

On Windows, the effects of the meshes that are not in the cache are compiled on several threads. A level
needs about a thousand of them after the first start or a change of the video settings.
`staticMeshBuildTechniqueMasks` names the shaders of a mesh type (`Ra::announceShaders`) before it asks
for them one by one. From the first missing one on, `Ra/EffectCompileAhead.h` compiles the missing ones
in that order, while the main thread creates and validates the finished ones.

- **Same bytecode.** The workers make the same D3DX calls as `compileEffect`, with the same macros,
  flags and sources, and try the shader models in the same order. The main thread still tries an effect
  on the adapter before it is cached, and takes the next shader model when there is no valid technique.
  It compiles an effect itself, as before, when a worker had no clear answer (a lack of memory, a
  missing file).
- **A compiler for each thread.** D3DX compiles under one lock for each loaded library, so threads that
  share `d3dx9_24.dll` take turns. Each worker loads a copy of the file from the temporary folder and
  deletes it at the end (`Ra/EffectCompilerCopy.h`). Copies that stay because the game was ended while
  it compiled are deleted by the next batch. A game that runs as administrator makes no copies, because
  the user's other programs can write to that folder; it compiles on the main thread.
- **Threads.** The processor's threads less one, at most 15, or four in a 32-bit build. Each takes about
  10 MB.
- **Device resets.** A result is used only under the key it was compiled for, which covers the settings
  and the sources. A batch outlives a reset that changes neither, such as minimizing the game.

`RendDX9Rebuilt.log` has one line for each batch:

```text
EffectManager: 769 effects compiled ahead by 15 compilers; 746 ready, 23 waited for (2.85 s), 0 left
```

`left` counts the effects that no worker had started when the main thread had to compile them.

## First use

The first draw with a managed texture or buffer sends it to the video memory, and the main thread waits for
the driver, 7 to 12 ms each time. The first draw that asks an effect for another technique than its default
one validates them all, which builds their shaders (`RaShader::selectTechnique`). Retail sends some geometry
ahead, 25 m around the view (`Renderer::geometryStreamTick`): of weapons and vehicles their outside view
only, of soldiers, arms and the level's trees nothing. The frames that show a new place waited for all the
rest, most of all the player's first one on the ground.

`ResourceManager::postLoadLevel` now ends with that work, behind the loading screen: `Ra::findTechniques`,
then `PreLoad` for every managed buffer and texture of the level, as long as they fit in half of the memory
that the adapter reports (256 MB at most in a 32-bit process, because the driver's copies take address
space). The buffers come from the resource tracker, which has those of the trees too; the textures of the HUD
that are read while playing still wait for their first draw. `RendDX9Rebuilt.log` has the count and the time.
What is drawn does not change. `BF2_PRELOAD=0` leaves it all to the first draw.

A reset of the device drops its copies of the managed resources (coming back to a full screen game, changing a video
setting), so the buffers and textures are sent again after the next frame. The reset itself only notes it: while the window
is not active, `Renderer::waitWhileAppInactive` resets the device every 100 ms.

## LoadTime.log

The client appends one entry per level load to `LoadTime.log` in its working directory:

```text
2026-01-31 20:15:00 Levels/strike_at_karkand/: 9.84 s
  Start 0.31 | Objects 2.42 | Terrain 0.35 | Templates 1.20 | Sounds 0.90 | Geometries 1.83 | Textures 1.02 | - 0.76 | Effects 1.05
  Loading screen: 61 repaints in 0.43 s, 1042 left out
  Read ahead: 1480 files, 212 MB, 8 threads; 1391 ready, 77 waited for (0.08 s), 12 not reached
```

- The first line has the level and the whole time, or `interrupted` for a load that was abandoned; that
  entry is written when the next load starts or the game closes.
- The second line has the parts of the load in order, in seconds. The names are those of the progress
  events (`ECCore` 4 and `ECHud` 7): `Objects` runs the object scripts, `Geometries` loads the meshes
  and creates their effects, `Effects` validates them, and `-` has no name of its own.
- `Read ahead` appears once per batch: sounds, meshes, textures. `not reached` counts the files that the
  main thread asked for before a worker got to them.

## Checks

`bf2_loading_repaint_check`, `bf2_effect_sources_check`, `bf2_effect_compile_ahead_check`,
`bf2_archive_read_ahead_check` and `bf2_zip_archive_read_ahead_check` need no game file.
`bf2_archive_read_ahead_check <archive>...` compares every entry of the given archives with a plain read
and prints the time of both.
