# Direct3D 11 and 12

The renderer speaks Direct3D 9. On Windows a layer with the same interface can translate its calls to Direct3D 11 or 12, so that
nothing of the renderer changes and the `.fx` files of the game and of mods are read as they are. `[CHOSEN, not recovered]` Client
only, x64; `Code/BF2/Platform/Gfx11`, `Platform/Gfx/Effect`, `Platform/Gfx/Metal`. The layer is the work of Andreas Lauvhjell
([OpenBF2CE](https://github.com/AndreasLauvhjell/OpenBF2CE), branch `wip/cedar`, 3ab11134c, GPL-3.0).

| Command line | Environment | Renderer |
|---|---|---|
| nothing | nothing | Direct3D 9 |
| `+dx11 1` | `BF2_GFX_DX11=1` | Direct3D 11 |
| `+dx12 1` | `BF2_GFX_DX12=1` | Direct3D 12 |

Where Direct3D 12 does not start, 11 is used, and where 11 does not, Direct3D 9. Both libraries are loaded only when asked for.

## Shaders

Effects are compiled to shader model 5 with `d3dcompiler_47.dll`, on all threads ([Loading](loading.md)). The results are kept in
`dx11-shader-cache` or `dx12-shader-cache` beside the executable, and in `mods/<mod>/cache/OpenBF2dx_*` of the profile.

A pixel shader is linked to its vertex shader, alpha test, fog and shadow maps at the first draw that needs the combination. The
threads that compile effects ahead make the links that the passes of an effect ask for, so that a level does not stop for them the
first time it is played; a pass whose alpha test comes from a parameter gets both links. `BF2_DX_LINKLOG=1` writes one line per link, and one per pipeline the driver had to make, with the time it
took.

## Changes to the layer

| What | Why |
|---|---|
| A depth texture (`D16`, `D24X8`, `D24S8`) is compared, not read (`fx/DepthSamplers.cpp`) | Direct3D 9 drivers do so. The effects of the game count on it on NVIDIA cards, and so do the sun shadows. `INTZ`, `DF24` and `DF16` return the depth |
| Instancing, the `NULL` colour format, `D3DRS_MULTISAMPLEMASK` | sun shadows and the fade between levels of detail |
| `D3DRS_MULTISAMPLEANTIALIAS` off: the pixel centre decides for all samples of a pixel | the HUD, the menus and the last full-screen passes are drawn so; the edges of their pictures were covered by half, and a line of the picture below showed through at the top and at the left of the screen |
| Direct3D 12: a multisampled target stays a target between passes, and depth buffers name the value they are cleared to | every write to a static buffer ends a pass; the card expanded the whole compressed picture each time |
| `StretchRect` of a multisampled depth buffer, the nearest sample of each pixel | effects that read the depth of the scene ([Sun rays](sun-rays.md)) |
| Only the vertices of a draw are converted, and of a buffer that stays only those that were written since | smoke and other particles converted their whole buffer for each draw; undergrowth and trees made a new one for each write |
| Float parameters are copied, and a write that changes nothing leaves the constants alone | setting parameters took more time than drawing |
| The compiled pass plan is on; `BF2_DX_NOPASSPLAN=1` turns it off, `BF2_DX_PLANCHECK=1` compares it with the walk it replaces, `2` checks the constants that are written in pieces | the same |
| The plan holds preshaders (made ready once, `Runtime::preshaderOf`), samplers that are named in brackets, `Sampler[0] = (DiffuseMapSampler);`, and asm blocks, which have no constants of their own | leaves, soldiers, ground and water of the original effects, and most of the effects of FH2, were interpreted for each draw |
| The card gets a frame in parts while the rest of it is recorded; `BF2_DX_AHEAD=<draws>` (150) sets their size, 0 sends it in one piece | the engine waits for the card at the end of a frame, and waited for all of its work: the two times added up |
| With Direct3D 12 a second thread gives these parts to the card; `BF2_DX_ASYNCSUBMIT=0` turns it off, `1` turns it on with Direct3D 11 as well | the calls cost the thread that makes them what a driver of Direct3D 9 or 11 does on one of its own |
| The pages that carry textures and buffers to the card go again after a level is loaded | every one that loading had needed stayed until the end |
| A query that is asked for without `D3DGETDATA_FLUSH` sends nothing by itself | to know whether the sun is hidden, the scene was cut in two in every frame |
| A draw finds its pipeline by the values it is made from | the whole description was made again for each draw |
| `SetStreamSource` of nothing to a stream above 7 succeeds | the game empties the 16 streams of its caps at the end |
| Direct3D 12: the pipelines of earlier sessions are made ahead (`PipelineCache::open`). They stand in `pipelines-<mod>.bin` in the shader cache folder, with their byte code; threads of low priority make them from the start of the game, and the file is written every 20 seconds while it grows. One that 30 matches did not use leaves it. `BF2_DX_PIPELINEFILE=0` turns it off | a pipeline is compiled for the card when it is made, 5 to 150 ms the first time: at the first draw of a weapon, a vehicle or an explosion the game stopped for it |
| The version of the driver is the real one, asked of DXGI | the menu told the player to install a newer driver |
| Full screen: the thread of the window answers while it waits for the thread that presents; when another program gets the focus, the window goes away and the device is lost until it is back, as on Direct3D 9 | Alt+Tab stopped the game for good: DXGI changes the window on the thread that presents and waits for the thread of the window |
| No object of the card is held by a static or by a thread: the last pipeline of each thread, 2,048 replaced vertex buffers | the last of them went when this library was unloaded; the driver then waits for its own threads for ever, and the game did not close |
| `BF2_DX_WATCHDOG=1` for the line about a picture that does not come; its thread is not started otherwise | it wrote one during every loading |

## Speed

A replayed demo, 3440x1440, 8 samples, everything at its highest, on a GeForce RTX 4070 Ti ([Render measure](render-measure.md)), milliseconds:

| | | A frame | Slowest 5 % | Slowest 1 % | Render thread |
|---|---|---|---|---|---|
| Dalian (AIX) | Direct3D 9 | 2.6 | 5.3 | 6.8 | 2.2 |
| | Direct3D 12 | 3.2 | 5.9 | 7.3 | 3.0 |
| Karkand | Direct3D 9 | 1.4 | 2.3 | 2.7 | 1.3 |
| | Direct3D 12 | 2.0 | 3.3 | 3.9 | 1.9 |
| Pogostje (FH2) | Direct3D 9 | 2.9 | 4.7 | 5.6 | 2.9 |
| | Direct3D 12 | 4.0 | 6.2 | 7.3 | 3.9 |

Direct3D 9 is ahead everywhere: the render thread does what its driver has on threads of its own. Direct3D 11 costs the render thread more than 12.
The time of the card that a measure shows with Direct3D 12 holds the waits for the next part of the frame (`BF2_DX_AHEAD=0` for its work alone).

## Not taken from OpenBF2CE

Its render thread and its drawing contexts. `BF2_DX_SPLIT=1` still moves the translation and the submission of draws to two threads of the
layer's own.
