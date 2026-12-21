# Sun shadows

The retail renderer draws one shadow map for moving objects up to 40 metres and leaves the rest to the
lightmaps. OpenBF2 draws the sun's shadows of the whole level in three depth maps.
`[CHOSEN, not recovered]` Client only; `Geom/SunShadows.cpp`, `Code/Shaders/openbf2_sunshadows.fxh`.

| Map | Covers | Drawn | Holds |
|---|---|---|---|
| Near | `nearRange` ahead of the camera | every frame | the level and moving objects |
| Far | `farRange` ahead | every `farInterval` frames | the level and moving objects |
| Level | everything | once, and when something was destroyed | the level |

| Console property | Default | Effect |
|---|---|---|
| `openbf2.sunShadows.enabled` | 1 | 0: the lightmaps alone; moving objects cast none |
| `openbf2.sunShadows.size` | 4096 | Side of each map: 1024, 2048, 4096 or 8192 texels (12, 48, 192 or 768 MB for the three) |
| `openbf2.sunShadows.nearRange` | 80 | Metres, 20 to 200 |
| `openbf2.sunShadows.farRange` | 300 | Metres, up to 1000 |
| `openbf2.sunShadows.soldierRange` | 100 | How far soldiers cast one; at most 40 on somebody else's server |
| `openbf2.sunShadows.farInterval` | 3 | 1 to 10 |
| `openbf2.sunShadows.lightmapGate` | 4 | A lightmap darker than 1 / gate keeps its shadow; 0 ignores the sun in lightmaps |

## Conditions

The maps are drawn while the shaders in use can read them, that is while
`shaders/openbf2_sunshadows.fxh` is among them ([Engine shaders](engine-shaders.md)), and the card can
read a depth texture. Otherwise the shipped pass runs, unchanged. The editor's lightmap generation
does not use them.

## How it works

- At the first frame of a level its static meshes, plants and a coarse copy of the ground go into one
  vertex buffer, sorted by texture and place, so a map takes few draws. The copy lies slightly under
  the ground: hills shade what is behind them and no ground shades itself.
- Destroyable objects are in the buffers with all their geometries; the one shown is drawn.
- A map's centre moves by whole texels, so the edges of shadows stand still while the camera moves.
- Every effect with a `SunData` parameter gets the placement of the maps once per frame
  (`sunshadows::applyTo`). The maps are on samplers 13 to 15.
- A surface with a lightmap takes the sun from the maps and falls back to the lightmap beyond them.
  Sky and lamps still come from the lightmap.
- Shaders written for the shipped map read the near one in its place.

## In a mod's own shader

```hlsl
#include "shaders/openbf2_sunshadows.fxh"
// vertex shader: output.sun = SunSpace(worldPosition);
// pixel shader:  float sun = SunVisibility(input.sun);            anything
//                float sun = SunVisibility(input.sun, lightmap.g); a surface with a lightmap
```
