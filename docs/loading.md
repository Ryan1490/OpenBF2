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

The page of the [modern menu](modern-menu.md) moves, so it has a pace of its own: up to 60 repaints a second, for at most a
twelfth of the load's time (`LoadingBudget` in `Core/LoadingRepaint.h`). What was not used is saved up, 0.15 s of it: the page goes on
through a moment in which every core is busy and a repaint is dear. The original movie is not run behind it. The page is drawn from every file that the load opens
(`setLoadPaint` in `Core/LoadStat.h`), and in between the parts of the long steps that open none: `paintLoad` in the game (the
objects that are stored in advance, the rows of the water bake), `ECMenu` 6 in the renderer (the patches of the terrain, the second look
for textures, the effects that are validated or sent ahead). A new long step needs one of the two, or the page stands still.

Its bar shows time and not steps. `Core/LoadForecast.h` compares the load with the last one of the same level, and the bar
glides to the place this gives: it does not jump after a step without a repaint.

## Between two levels

A level is taken down before the loading screen of the next one opens: its objects, its templates, the bots, a second for a full level of 64 and more on a slow disk. Retail has no
picture for that, so the last one of the finished round stands still. With the modern menu the page of the next load is there first, fades in over the page of the round, and is drawn
again after each part (`GameLogic::unload`, `modern::levelEnds`). A client learns only later which level comes: it is told that the next one does. `OPENBF2_MENU_TRACE` writes what each
part takes (`Leaving: 0.66 s, objects`).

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

### The terrain's effect

The renderer compiles sixty effects of its own (`compileEffectFromFile`) from their source each time that it needs them. All take a few hundredths of a
second, except `TerrainShader.fx`: it has grown with the shadows of the sun and with the weather, and took 1.1 s at every load of a level. During
that time the loading screen could not be drawn.

It is now kept compiled in `Documents\Battlefield 2\mods\<mod>\cache\OpenBF2_files`, and so are the engine's own effects
([Engine shaders](engine-shaders.md)): the clouds of the [weather](weather.md) take 1.8 s. The name of the file is that of the effect and a hash of all
that the compiler is given: the source, the files that it includes, the macros, the flags, and which of the compilers it is. A shader changed in
the mod, another quality or another graphics card therefore finds no file and compiles it again. A file that is damaged or that Direct3D refuses
is ignored, and written again.

`RendDX9Rebuilt.log` says `KEPT` or `COMPILED` for each load.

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

### At the menu

These effects do not depend on the level: the three kinds of meshes build every combination of their shaders at the first load
(`meshShaderNames`). So the engine makes them while the player is at the menu (`Ra/ShaderPreparation.cpp`):

- **The list**, a moment after the menu is up, then a few names in each frame that are looked for in the cache. When all of them are there,
  nothing more happens, and nothing is shown.
- **The compilation** of the missing ones, by the threads of the batch above, half as many as the processor has and at the lowest priority. Each
  frame tries what they have finished on the adapter and puts it into the cache, for at most 3 ms.
- **A level goes before.** When one begins to load, the threads end what they have begun, and the level compiles what is still missing. The rest is
  made when the player is at the menu again.
- Other video settings are another set of effects: the list is made again when they change.

| Console | |
|---|---|
| `openbf2.shaderCache.state` | `idle`, `listing`, `running`, `paused` (a level came between), `done` or `failed` |
| `openbf2.shaderCache.done`, `.total` | effects that are ready, and all of them; 0 while there is no list |
| `openbf2.shaderCache.rebuild` | at the menu only: deletes the compiled effects of this mod for the renderer in use, with Direct3D 11 and 12 also its shaders and pipelines, and makes them again. The caches of the original game are not touched |

A mod leaves all of it to the first level with `SettingsManager.boolSet GSShadersAtMenu 0` in its `Settings/Usersettings.con`, the one script of a
mod that is read before the menu. The original game does not know the name and leaves the line out when it writes the file. The console does with `openbf2.shaderCache.atMenu 0`, and `BF2_SHADER_PREPARATION=0` in the environment. A game that runs as administrator does too: it has no compilers of its own to
give to the threads.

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
  Loading screen: 271 repaints in 1.15 s, the longest 0.041 s, 21205 left out; 9 times more than 0.05 s without one, 0.15 s at most (Effects)
  Still: 0.15 s at 9.41, Effects (minimap_cpbase to openbf2_suncaster) | 0.11 s at 3.62, Templates (mainroad to RealityGraphics)
  Files: Objects 812 | Sounds 356 | Textures 1204
  Read ahead: 1480 files, 212 MB, 8 threads; 1391 ready, 77 waited for (0.08 s), 12 not reached
```

- The first line has the level and the whole time, or `interrupted` for a load that was abandoned; that
  entry is written when the next load starts or the game closes.
- The second line has the parts of the load in order, in seconds. The names are those of the progress
  events (`ECCore` 4 and `ECHud` 7): `Objects` runs the object scripts, `Geometries` loads the meshes
  and creates their effects, `Effects` validates them, and `-` has no name of its own.
- `Loading screen` counts the repaints and the events that made none, and says how long the screen stood still. `Still` has the
  longest of these times, those of more than a tenth of a second, with the second of the load at which they began, their part and the
  files opened before and after.
- `Files` counts the files of each part. The next load of the level shows its own count against it.
- `Read ahead` appears once per batch: sounds, meshes, textures. `not reached` counts the files that the
  main thread asked for before a worker got to them.

A mesh for the bots that is made during the load ([navigation mesh](navmesh.md)) has a part of its own, `Navmesh`. The loading page
says that it is being made and how far it is, and the time that is left counts it (`LoadForecast::aside`). The next load reads it
from the disk, so that part is left out of its forecast.

## Checks

`bf2_loading_repaint_check`, `bf2_effect_sources_check`, `bf2_effect_compile_ahead_check`,
`bf2_archive_read_ahead_check` and `bf2_zip_archive_read_ahead_check` need no game file.
`bf2_archive_read_ahead_check <archive>...` compares every entry of the given archives with a plain read
and prints the time of both.
