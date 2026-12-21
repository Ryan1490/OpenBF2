# Sun shadows

The retail renderer draws one shadow map for moving objects up to 40 metres and leaves the rest to the
lightmaps. OpenBF2 draws the sun's shadows of the whole level in three depth maps.
`[CHOSEN, not recovered]` Client only; `Geom/SunShadows.cpp`, `Code/Shaders/openbf2_sunshadows.fxh`.

| Map | Covers | Drawn | Holds |
|---|---|---|---|
| Near | `nearRange` ahead of the camera | every frame | the level and moving objects |
| Far | `farRange` ahead | every `farInterval` frames | the level and moving objects |
| Level | everything that stands on the ground | once; where something was destroyed, that part again | the level |

| Console property | Default | Effect |
|---|---|---|
| `openbf2.sunShadows.enabled` | 1 | 0: the shadows of the retail game, moving objects alone up to the level's own range (40 m), in the near map; everything else from the lightmaps |
| `openbf2.sunShadows.size` | 4096 | Side of each map: 1024, 2048, 4096 or 8192 texels (12, 48, 192 or 768 MB for the three) |
| `openbf2.sunShadows.nearRange` | 80 | Metres, 20 to 200 |
| `openbf2.sunShadows.farRange` | 300 | Metres, up to 1000, in a level whose fog closes at 600 metres or nearer |
| `openbf2.sunShadows.growsWithView` | 1 | 1: where the fog closes further away, farRange grows as much, in steps of a quarter: 525 metres at 1020 |
| `openbf2.sunShadows.soldierRange` | 100 | How far soldiers cast one; at most 40 on somebody else's server |
| `openbf2.sunShadows.farInterval` | 3 | 1 to 10 |
| `openbf2.sunShadows.lightmapGate` | 8 | Where eight texels around a point of a lightmap are darker than 1 / gate, the inside of a house for example, it stays dark; 0 ignores the sun in lightmaps |
| `openbf2.sunShadows.groundCasts` | 0 | 1: the hills cast a shadow too, read when a level starts |

## Conditions

The maps are drawn while the shaders in use can read them, that is while
`shaders/openbf2_sunshadows.fxh` is among them ([Engine shaders](engine-shaders.md)), and the card can
read a depth texture. Otherwise the shipped pass runs, unchanged. The editor's lightmap generation
does not use them.

## How it works

- Behind the loading screen (`prepareLevel`, at `CEResourcesLoaded`) the maps are made, and the static meshes and
  plants of the level go into one vertex buffer, sorted by texture and place, so a map takes few draws. That copies a mesh to every place it stands at, which a
  level of 47,801 plants cannot afford: the meshes that take the least are copied, up to 48 MB, and the
  others are kept once and drawn by instances (`SetStreamSourceFreq`), from the list of their places. Most
  levels of the game fit in the 48 MB and have no instances.
- The places a map holds are found by cells of 64 metres, then one by one, and go into one dynamic buffer.
- Should the meshes of a mod take more than 256 MB even so, the plants are taken from their coarsest level
  of detail, then left out, then the objects are taken from theirs; past 512 MB the maps stay off.
  `RendDX9Rebuilt.log` says which, and what the level takes. Off Windows nothing is drawn by instances, so
  this comes earlier there.
- The maps are as deep along the light as the ground, what stands on it, 1000 metres of sky above and
  1000 metres around it require. What stands outside the ground neither counts for that nor for what the map
  of the level covers: one object 16 kilometres away would leave nothing of it for the rest.
- A card without room for three maps of the wanted size gets them half as large, down to 1024, until the next level.
- With `enabled 0` the shaders multiply the lightmap by the near map (`SunData[3].w` is 2), and the hemisphere maps
  darken vehicles and soldiers in the shade of buildings again.
- The shadows of the hills come from the lightmaps. A hill can cast one into the maps as well, from a
  coarse copy that lies slightly under the ground so that no ground shades itself, but in some levels
  the ground or the sun was changed after the lightmaps were made, and the edge of such a shadow would
  then move as the camera comes near.
- Destroyable objects are in the buffers with all their geometries; the one shown is drawn.
- A map's centre moves by whole texels, so the edges of shadows stand still while the camera moves.
- Every effect with a `SunData` parameter gets the placement of the maps once per frame
  (`sunshadows::applyTo`). The maps are on samplers 13 to 15.
- A surface with a lightmap takes the sun from the maps and falls back to the lightmap beyond them.
  Sky and lamps still come from the lightmap.
- The maps hold every static mesh at its finest level of detail. A coarser one lies partly inside it, so
  it is compared a quarter of its radius nearer to the sun (1 to 12 metres), and its lightmap, mixed in,
  gives the shadows this hides.
- In first person the player's own soldier or vehicle casts nothing, as in the retail game: what it shows
  is arms and a weapon alone. Arms, weapon and cockpit take one answer for the whole of them, from the
  metre around the eye (`SunAround`), so that the shadow of a railing does not sweep over them.
- The lightmap of the ground holds the sun already
  lessened by the slope, so the ground goes through `SunOnGround`; it is fine enough to be mixed with
  the maps, which keeps the shadow of a bank.
- The leaves of a plant are drawn by the share of their texture that is solid around each texel, so that a
  crown has a soft outline instead of teeth; one seen from its edge casts nothing. That share is read once, from
  the smaller levels of a copy of the texture's alpha, at most 256 texels wide, which is made with the level's
  geometry (`outlineOf`). The levels a texture ships with do not do: those of some mods are all or nothing at every
  size, and the teeth come back. Averaging sixteen reads instead took five times as long on a level with 48,000 trees.
- Grass reads the near map in place of the shipped one, and water the far one. Their shaders take 0.003 off the depth,
  so the matrix they get gives it back.

## In a mod's own shader

```hlsl
#include "shaders/openbf2_sunshadows.fxh"
// vertex shader: output.sun = SunSpace(worldPosition);
// pixel shader:  float sun = SunVisibility(input.sun);            anything
//                a surface with a lightmap, whose third argument is the lightmap around the point:
//                float around = tex2Dlod(LightmapSampler, float4(uv, 0.0, SUN_AROUND_LEVEL)).g;
//                float sun = SunVisibility(input.sun, lightmap.g, SunHeldNear(around));
```
