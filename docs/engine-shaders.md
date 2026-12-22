# Engine shaders

OpenBF2 brings its own shaders for buildings, vehicles and weapons, soldiers and the ground. They are
written from scratch for this engine, in `Code/Shaders`, and packed at build time into
`openbf2_shaders.zip` beside `BF2.exe`. `[CHOSEN, not recovered]` Client only.

The archive is mounted at `shaders` before the archives of the mod, so a file in it takes the place of
the mod's file of the same name. Everything else still comes from the mod. Start with
`+engineShaders 0`, set `OPENBF2_SHADERS=0`, or remove the archive, to use the mod's shaders alone.

## What a shader here may rely on

- **Names.** Parameters, semantics, vertex elements, pass numbers and the switches of the
  permutation files (`RaShaderSTM.mfx` and so on, still the mod's) are the engine's interface.
- **`OPENBF2_LOG_DEPTH`** is 1 when the mod's shaders write a logarithmic depth, and
  **`OPENBF2_THERMAL`** when a fog without red means a thermal sight. The engine reads both from the
  mod's files (`modShaderRules`, `RendDX9/ShaderManager.cpp`). Surfaces drawn here share a depth
  buffer and a fog with the mod's own, so they must follow its rules: use `PixelOut`, `WRITE_DEPTH`,
  `AirDepth` and `ThroughAir` of `openbf2_common.fxh`. The game counts its fog by the depth and lights
  a surface by the plain cosine; mods with a logarithmic depth count it by the distance to the eye.
- **Where the settings come from.** An effect made from a permutation file gets them, and the
  texture filters the player chose, by `#include "shaders/RaDefines.fx"` alone: the engine answers
  that name itself. The other effects get them as macros. An effect that does not compile is not
  drawn, and `RendDX9Rebuilt.log` says why.
- **The compiler** is the client's: `d3dx9_24.dll` for the effects made from a permutation file,
  `d3dx9_25.dll` for the others. No attributes on branches, no newer intrinsics, no `VPOS`.
  `python Code/Tests/engine_shaders.py` compiles every combination as the client does.

Colours come from the level (`Sky.con`, lightmaps, textures) and stay as the level was made for.

See [Sun shadows](sun-shadows.md) for the light they add, and [Weather](weather.md) for water and snow on them.
