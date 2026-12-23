# Engine shaders

OpenBF2 brings its own shaders for buildings, vehicles and weapons, soldiers, the ground, roads, trees,
grass and water. They are written from scratch for this engine, in `Code/Shaders`, and packed at build
time into `openbf2_shaders.zip` beside `BF2.exe`. `[CHOSEN, not recovered]` Client only.

The archive is mounted at `shaders` before the archives of the mod, so a file in it takes the place of
the mod's file of the same name. Everything else still comes from the mod. Start with
`+engineShaders 0`, set `OPENBF2_SHADERS=0`, or remove the archive, to use the mod's shaders alone.
Smoke, fire, decals, the sky and the interface keep the shaders of the mod.

## Shaders of a mod

A mod that wants others brings them in **`openbf2_shaders.zip` in its own folder**: changed copies of files of
`Code/Shaders`, at the top of the zip, and `openbf2_version.txt` as it is there. They come before the engine's. What is not in the zip
stays the engine's, so a mod can change one function in `openbf2_weather.fxh` for all of them. No script of the mod
has to name the archive, and the original game never opens it.

`openbf2_version.txt` has one number. It grows when a parameter or a function gets another meaning; an archive with another number, or
without one, is left out, and stderr says so. When one of its shaders does not compile, all of them are left out from then on for the engine's
own; `RendDX9Rebuilt.log` says why it does not. Keep the first line of each file: it says which compiler it is written for. Copies are
under the licence of the engine.

## What a shader here may rely on

- **Names.** Parameters, semantics, vertex elements, pass numbers and the switches of the
  permutation files (`RaShaderSTM.mfx` and so on, still the mod's) are the engine's interface.
- **`OPENBF2_LOG_DEPTH`** is 1 when the mod's shaders write a logarithmic depth, and
  **`OPENBF2_THERMAL`** when a fog without red means a thermal sight. The engine reads both from the
  mod's files (`modShaderRules`, `RendDX9/ShaderManager.cpp`). Surfaces drawn here share a depth
  buffer and a fog with the mod's own, so they must follow its rules: use `PixelOut`, `WRITE_DEPTH`,
  `AirDepth` and `ThroughAir(color, distance, world)` of `openbf2_common.fxh`: the fog of the level, then the mist
  of the [weather](weather.md). The game counts its fog by the depth and lights a surface by the plain
  cosine; mods with a logarithmic depth count it by the distance to the eye.
- **`OPENBF2_SHORT_SHADERS`** is 1 on a card that says it takes less than 1,536 instructions of a pixel shader; shader model 3
  promises 512; a GeForce RTX 4070 Ti says 4,096, the Radeon of a Ryzen 9 5900HX 32,768; no Intel was asked yet. Windows refuses what is longer
  than the card says. The longest shaders here take 1,518 with the weather on surfaces. A card without that room gets them without it and shows
  no weather at all ([Weather](weather.md#in-the-picture); `shortShaders`, `RendDX9/ShaderManager.cpp`). So does a computer without the compiler
  of Windows (below): with those of the game the first loading of a level would take minutes on a fast processor and half an hour on a slow one. Whoever would rather wait sets `OPENBF2_SHORT_SHADERS=0` in the environment. No shader may be
  longer than 1,536, and then 512: `Code/Tests/engine_shaders.py` counts. One that needs more raises the first number in both places.
- **Where the settings come from.** An effect made from a permutation file gets them, and the
  texture filters the player chose, by `#include "shaders/RaDefines.fx"` alone: the engine answers
  that name itself. The other effects get them as macros. An effect that does not compile is not
  drawn, and `RendDX9Rebuilt.log` says why.
- **The compiler.** Files that begin with `// OpenBF2 engine shaders` go to `d3dcompiler_47.dll`, which comes with
  Windows, for the target `fx_2_0` (`RendDX9/EngineShaderCompiler.h`): up to a hundred times faster than the two
  of the game. It defines `OPENBF2_COMPILER`. Without it (an old Windows, Wine, whose own of that name is not taken: `winetricks d3dcompiler_47`
  puts that of Microsoft there; `OPENBF2_SHADER_COMPILER=0`) they go to
  `d3dx9_24.dll`, for the effects made from a permutation file, or `d3dx9_25.dll`, as all shaders of a mod do.
- **What both understand.** Outside of `#if defined(OPENBF2_COMPILER)`: no attributes on branches, no `VPOS`, no `return`
  within an `if`, no `const` in a function (the old one stops with an internal error), `ddx`, `ddy` and `tex2D` outside of branches with `tex2Dlod` or `tex2Dgrad` in them. A function and a
  technique never share a name: the new compiler refuses that, and the old one is used without a word.
  What the old one would take minutes for (relief, puddles and patches of snow) is left out for it.
- **`Declaration`.** The techniques of `undergrowth.fx` and `roadcompiled.fx` need the annotation that the
  engine reads their vertices by (`RendDX9/Effect.cpp`).

## Tests

- `python Code/Tests/engine_shaders.py` compiles every combination as the client does, with both compilers.
- `Code/Tests/shader_match.cmd <folder with the shaders of a mod> <1: it writes a logarithmic depth>` draws trees, grass, roads and water with the
  mod's shaders and with these, and compares the pictures: without a weather they are the same but for rounding. Two differences are
  meant. Grass under the shadows of soldiers and vehicles keeps the light of lamps, which the shader of 2005 drops there;
  and mods that light by a rule of their own are lit by the plain cosine.

Colours come from the level (`Sky.con`, lightmaps, textures) and stay as the level was made for.

See [Sun shadows](sun-shadows.md) for the light they add, and [Weather](weather.md) for water and snow on them.
