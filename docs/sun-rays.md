# Sun rays

The fog of a level takes the light of the sun where nothing stands in its way, and stays darker in the
shadow of houses and trees, so that beams show between them. `[CHOSEN, not recovered]` Client only;
`RendDX9/SunRays.cpp`, `RendDX9/SceneDepth.cpp`, `Code/Shaders/openbf2_sunrays.fx`. Off by default.

| Console property | Default | Effect |
|---|---|---|
| `openbf2.sunRays.enabled` | 0 | 1: drawn |
| `openbf2.sunRays.strength` | 1 | How much of the haze shows the light, 0 to 10 |
| `openbf2.sunRays.shade` | 0.35 | How much darker the haze is in a shadow, 0 to 1 |
| `openbf2.sunRays.dust` | 0.02 | Haze that the fog of the level leaves out: the share of the view it takes in 100 metres, 0 to 0.9 |
| `openbf2.sunRays.range` | 600 | Metres in front of the camera, 50 to 4000 |

## Conditions

- The sun shadows of the whole level are on (`openbf2.sunShadows.enabled 1`) and supported ([Sun shadows](sun-shadows.md)).
- The renderer can read the depth buffer. Direct3D 11 and 12 can (`+dx11 1`, `+dx12 1`, [Direct3D 11 and 12](direct3d-12.md)),
  Direct3D 9 cannot. Where it cannot, one line says so in the renderer's log and nothing is drawn.
- Not under water, and not on the screens of cameras.

## How it works

1. The depth buffer is copied into a texture, the nearest sample of each pixel.
2. At half the width and height, 18 points along the way of each pixel are looked up in the far and the level map of
   the sun's shadows. Each point counts for the haze that the fog of the level has around it (`AirClarity`), so the amount
   of fog does not change, only its light.
3. Two passes smooth the result along edges, and it is laid over the solid world and the sky, before particles, water and glass. The
   fog of the level has the colour of lit air already, so the picture is mixed with the light instead of getting it on top: towards the
   sun much, elsewhere next to nothing. The colour lies halfway between that of the fog and that of the sun as bright as the fog, so
   nothing burns out. Where the sun does not get, the haze gets darker.
