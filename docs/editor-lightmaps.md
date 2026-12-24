# Fast lightmap trace of the editor

`[CHOSEN, not recovered]`. The 2006 editor needed hours for a level's lightmaps: for every sample and every light it
drew a 16 x 16 view of the scene and counted the pixels left. `EditorLighting.lightmaps` now traces the same
samples, lit by the same lights, into the same files in less than a minute. The reconstructed generator
(`LightmapGeneration.cpp`) is unchanged and runs where the fast trace declines.

The code is in `Code/BF2/Geom/LightmapGeneration/`, compiled into the editor's renderer only (`BF2_IMAGE_EDITOR`). The
game and the server contain none of it, and the files it writes are read by the 1.50 client.

| File | Part |
| --- | --- |
| `DirectionTracer` | visibility of samples in a set of directions, distances around a point; Direct3D 11, engine-free |
| `LightmapLamp` | light of a point or spot lamp on a sample |
| `LightmapMesh` | a mesh's samples from its lightmap coordinates, or spread over its surface; casters from its triangles |
| `LightmapImage` | lightmap pixels: gutters, mip levels, DXT1 |
| `LightmapChanges` | the scene of a trace as text, and what a difference between two scenes reaches |
| `FastLightmapTrace` | the engine side: objects, terrain, lights, files |

## Method

A light's view cone becomes a set of directions. For each one the whole scene is rasterised once, orthographically, into
per-pixel lists of fragments, and each sample is tested against the list of its pixel. No ray tracing hardware is needed:
feature level 11_0 is enough. The renderer keeps its own Direct3D 9 device; the trace makes a Direct3D 11 one and
releases it. `d3d11.dll` and `d3dcompiler_47.dll` are loaded at run time.

Lamps use six distance maps of 512 x 512 around the lamp and a sphere of 0.1 m as their size.

Red holds the lamps' light, or the water depth over 3 m under the sea; green the sun; blue the sky.

## Use

In the editor: Compile > Generate lightmaps. As a console command: `EditorLighting.lightmaps`
([Editor console](editor-console.md#lighting-and-effects)).

| `lightmapGeneration` property | Default | Meaning |
| --- | --- | --- |
| `fastTrace` | 1 | 0 runs the reconstructed generator |
| `fastTraceKeepLampLight` | 0 | 1 keeps an object's old lamp light where it is the brighter, for a level that has lost the lamps it was lit with |
| `fastTraceReport` | | what the last trace did, the time of each step, the objects left out, or why it declined |
| `fastTraceSceneBefore`, `fastTraceSceneAfter`, `fastTraceOldLightmaps` | empty | paths `EditorLighting.lightmaps` sets around a trace |

The fast trace declines, and the reconstructed generator runs, for colour lightmaps, DXT5 lightmaps, `nearest`, shadows
limited to the camera's surroundings, and a computer without Direct3D 11.

### Only what changed

A trace of everything writes its scene beside the lightmaps: `Editor/LightmapSceneTerrain.txt` and
`Editor/LightmapSceneObjects.txt`, a line per object and lamp with its placement and its box. With the option `changed`
the trace compares that scene with the present one. It traces again the lightmaps that the objects moved, added or taken
away could shade (their boxes swept away from the sun, the sky's reach around them, the lamps near them), and leaves the
others. If the lights, the terrain, the resolution or another setting changed, or the level has no scene yet, it traces
everything. The reconstructed generator never stands in for a `changed` trace.

Lightmaps of objects that are gone move into `Editor/Lightmaps/Objects/Unused`.

## Objects without an unwrap

The engine reads an object's lightmap with the last texture coordinates of its mesh, whatever they are. Ladders, cranes,
pipes and the like are often made without an unwrap: their last set is that of a detail or dirt map, tiled, and a
lightmap traced on it shows as stripes and black patches. A `.samples` file does not help, since the coordinates are those
of the mesh. DICE left such objects out, and the engine lights an object without a lightmap as if it stood under the open
sky, with no lamp on it, also inside a building.

The trace gives them **one light for the whole object** instead (`lightmapUvsApart`, `oneLight`), and so it does with the
meshes whose author set the lightmap size of the first level of detail to 0 (`setLightmapSizeAll 0 0 0`):

- A mesh has no unwrap when a fifth of its coordinates overlap or lie off the picture, or half of its faces have no area
  on it. The first level of detail decides for all. Of the 835 meshes that shipped lightmaps belong to, 815 keep theirs.
- 1024 samples are spread evenly over the surface. What lies under the ground does not count.
- Red is the mean of the lamps' light. Green says whether the sun gets there at all: full as soon as a twentieth of the
  faces turned to it is lit. The dynamic shadows then draw the shade on the object, and the game's own renderer lights it
  as it did before.
- Blue is the sky that arrives over what the same faces would get in the open, above `skyWhite`. Out in the open an object
  thus keeps the look it has without a lightmap; in a shaft, a hold or under a roof it is as dark as what is around it.
- The file is a lightmap of 32 x 32 texels of one colour, the same for every level of detail. In `LightmapAtlas.tai` its
  width and height are 0 and its place is the middle of those texels: the engine multiplies the mesh's coordinates by
  the first two and adds the other two (`LightMapOffset`), so every point of the mesh reads that place. Equal lights
  share it. This is the format of 1.50: no mesh, shader or engine changes, and no client needs an update.

One light can not follow a shadow of the sky along a tall object: the foot of a crane between two houses is as bright as
its top. An object that needs more has to get an unwrap in its mesh.

## Differences from the reconstructed generator

- **Sample files.** The reconstructed generator needs `Meshes/<mesh>.samples`, which no game archive holds. The fast
  trace makes the samples from the mesh's lightmap coordinates, so every static mesh that has them is traced; one without
  an unwrap gets one light (above).
- **Overgrowth.** Planted trees cast shadows, as in DICE's lightmaps. The reconstructed generator leaves them out.
- **Cut-out textures.** Foliage and fences shade through their alpha, at the shipped silhouette shader's threshold.
- **Dynamic lamps.** `houselight_big` is dynamic, and the reconstructed generator skips it; DICE's lightmaps of
  `Dalian_plant` contain its light. The fast trace counts it.
- **Sample position.** Samples are at texel centres. DICE's are at texel corners, and neither the atlas nor the shaders
  make up for it, so their object shadows sit half a texel (about 5 cm) aside. This is the largest part of the difference
  measured below: with samples at the corners it falls to 2.7 % (sun) and 2.6 % (sky).
- **Terrain.** Shades from above only, as the shipped views drew it. Sky lights do not draw it.

## Presets

`Editor/TerrainLight.con` and `Editor/ObjectLight.con` hold a level's settings. No stock level ships them. Object lightmaps
match DICE's with the new-level preset of the retail editor. For the terrain, the settings below were found by fitting
DICE's lightmaps of `Dalian_plant`; they also reproduce `Strike_at_Karkand`:

```text
LightMapGeneration.init
LightMapGeneration.GILightsBaseDir 0/0.33/-0.66
LightMapGeneration.GILightsIntensity 0.33
LightMapGeneration.GILightsShadowIntensity 1
LightMapGeneration.GILightsFov 45
LightMapGeneration.UseGITopLight 1
LightMapGeneration.GITopLightIntensity 0.66
LightMapGeneration.GILightsViewDistance 10
LightMapGeneration.skyWhite 0.5
LightMapGeneration.numberOfGILights 1
LightMapGeneration.sunLightShadowIntensity 1
LightMapGeneration.sunLightFov 2
LightMapGeneration.sunLightIntensity 1
```

A level lit with other settings needs its own file: `Berezan_Island`, made by the community, has a brighter sky on its
ground (11.5 % apart with these).

## Measured

Windows 11, high quality (resolution 2 for the terrain, 1 for objects), mean absolute difference from the shipped
lightmaps over the texels both have, starting the editor included in the time:

| Level | Time | Ground, sun / sky | Objects, sun / sky |
| --- | --- | --- | --- |
| `Dalian_plant` (AIX, 1279 casters, 1273 object lightmaps) | 40 s | 1.5 % / 0.8 % | 3.9 % / 3.2 % |
| `Strike_at_Karkand` (1.50, 1596 casters, 2279 object lightmaps) | 48 s | 2.1 % / 2.4 % | 4.4 % / 3.2 % |

Moving the largest building of `Dalian_plant` and tracing `both changed` then `objects changed` takes 4.0 to 4.6 s in
the open editor, 5.1 s right after a whole trace. The result differs from a whole trace by 0.02 of 255 on average.

## Limits

- Windows only, like the editor.
- Two objects of one template within the same metre share one lightmap file, as in the shipped format: the last one
  traced keeps it.
- Undergrowth, roads, and objects that are not static meshes cast no shadow. `fastTraceReport` lists them.
- A mod's level named as a stock one (`Dalian_plant`): the editor mounts the archives of the level in `mods/bf2` over the
  mod's loose files, and would trace the stock level. Open an extracted copy of the mod's level from a root whose
  `mods/bf2/Levels` does not hold that name.

## Checks

`bf2_lightmap_direction_tracer_check` compares small scenes with their exact answers (argument `software`: the software
device). `bf2_lightmap_files_check` covers meshes, unwraps, samples, images and scenes. `bf2_editor_run_checks` covers the atlas
and the command's options. None needs game files.
