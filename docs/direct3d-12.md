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
| `+renderer dx9`, `dx11` or `dx12` | | that one, whatever the options say: also Direct3D 9 for who has chosen another one there |

Where Direct3D 12 does not start, 11 is used, and where 11 does not, Direct3D 9. Both libraries are loaded only when asked for.

## Shaders

Effects are compiled to shader model 5 with `d3dcompiler_47.dll`, on all threads ([Loading](loading.md)), and those of the meshes already at the
menu ([At the menu](loading.md#at-the-menu)). The results are kept in the profile, one set for each mod: `mods/<mod>/cache/OpenBF2dx_*` for the
effects, `mods/<mod>/cache/dx11-shaders` or `dx12-shaders` for their shaders. Nothing is written beside the executable.

A pixel shader is linked to its vertex shader, alpha test, fog and shadow maps at the first draw that needs the combination. The
links that the passes of an effect ask for are made ahead, so that a level does not stop for them the first time it is played: by the
threads that compile the effect, or, for the ground, the roads, the grass and the smoke, which the game's thread compiles, by threads of
their own while the map loads. A pass whose alpha test comes from a parameter, or from the pass before it, gets both links.
`BF2_DX_LINKLOG=1` writes one line per link made ahead, one per link that a draw asks for, and two per new pipeline: the time that the draw
spent on it, and that of the driver.

## Changes to the layer

| What | Why |
|---|---|
| A depth texture (`D16`, `D24X8`, `D24S8`) is compared, not read (`fx/DepthSamplers.cpp`) | Direct3D 9 drivers do so. The effects of the game count on it on NVIDIA cards, and so do the sun shadows. `INTZ`, `DF24` and `DF16` return the depth |
| Instancing, the `NULL` colour format, `D3DRS_MULTISAMPLEMASK` | sun shadows and the fade between levels of detail |
| `D3DRS_MULTISAMPLEANTIALIAS` off: the pixel centre decides for all samples of a pixel | the HUD, the menus and the last full-screen passes are drawn so; the edges of their pictures were covered by half, and a line of the picture below showed through at the top and at the left of the screen |
| Direct3D 12: a multisampled target stays a target between passes, and depth buffers name the value they are cleared to | every write to a static buffer ends a pass; the card expanded the whole compressed picture each time |
| A target without an alpha (`X8R8G8B8`) is read with an alpha of 1, whatever a copy has left in it (Direct3D 11 writes the 1). `Code/Tests/opaque_target.cpp`, linked with the objects of the layer, compares it with the Direct3D 9 of Windows | it is kept with an alpha, to be copied from the screen; drawn as glass, the copy let through what lay behind it |
| `StretchRect` of a multisampled depth buffer, the nearest sample of each pixel | effects that read the depth of the scene ([Sun rays](sun-rays.md)) |
| Only the vertices of a draw are converted, and of a buffer that stays only those that were written since | smoke and other particles converted their whole buffer for each draw; undergrowth and trees made a new one for each write |
| What is written to a buffer goes to the card before the draws of the list in progress (`Device::sendEarly`), in pieces of 2 MB; `BF2_DX_NOEARLY=1` puts it back between them | a copy ends the pass, and Direct3D 12 draws nothing outside a pass: grass and trees were missing from the image in which their vertices were converted, 2,062 draws in one minute of `pogostje` |
| A draw sends what it reads of a dynamic buffer | the engine locks such a buffer whole and fills a part of it: 2 MB were copied twice for each image, for 50 KB of particles |
| A texture that is read from a file keeps no copy in memory (`bf2gfx11::keepNoCopy`); who opens it all the same gets it back from the card. The small levels of each stay, and whole ones: those of the level, for the undergrowth, which reads the ground while it plants, atlases and cubes, which the weather looks at or paints. `BF2_DX_KEEPCOPIES=1` for all | the 890 MB of textures of Dalian and the 600 of Pogostje were held twice |
| Textures go to the card in pieces of 8 MB while a level loads (`Device::sendUploads`), the pages that carry them are used again after 64 MB, and a long list gives its memory back | they stood in one list until the next picture, the largest list of a level kept its place until the end, and so did the pages, 256 MB for each frame under way |
| Buffers of up to 1 MB share heaps of 16 MB; `BF2_DX_OWNHEAPS=1` gives each its own | to make one stopped the game for some 60 microseconds, for every tree that came into sight |
| The parameters of a mesh go straight into the constants of its shaders (`RendDX9/Ra/RaDirect.cpp`, `DirectPass.h`); `BF2_DX_NODIRECT=1` sends them through the effect, `BF2_DX_DIRECTCHECK=1` compares the two | forty parameters for each draw, copied twice. After the idea of `RaDirect` in OpenBF2CE, which writes the registers of Direct3D 9 |
| A draw that differs from the one before by constants, textures and buffers alone sends those and nothing else; `BF2_DX_NOKEPT=1` works out every draw, `BF2_DX_KEPTCHECK=1` compares | shaders, states, targets and layout were looked at again for each |
| The thread that made the device takes the lock of the layer without an exchange between processors; `BF2_DX_OLDLOCK=1` for the mutex | some ten thousand calls in a frame |
| Float parameters are copied, and a write that changes nothing leaves the constants alone | setting parameters took more time than drawing |
| The compiled pass plan is on; `BF2_DX_NOPASSPLAN=1` turns it off, `BF2_DX_PLANCHECK=1` compares it with the walk it replaces, `2` checks the constants that are written in pieces | the same |
| The plan holds preshaders (made ready once, `Runtime::preshaderOf`), samplers that are named in brackets, `Sampler[0] = (DiffuseMapSampler);`, asm blocks, which have no constants of their own, and shaders that a parameter chooses, one plan for each choice | leaves, soldiers, ground and water of the original effects, and most of the effects of FH2, were interpreted for each draw |
| The card gets a frame in parts while the rest of it is recorded; `BF2_DX_AHEAD=<draws>` (150) sets their size, 0 sends it in one piece | the engine waits for the card at the end of a frame, and waited for all of its work: the two times added up |
| With Direct3D 12 a second thread gives these parts to the card; `BF2_DX_ASYNCSUBMIT=0` turns it off, `1` turns it on with Direct3D 11 as well | the calls cost the thread that makes them what a driver of Direct3D 9 or 11 does on one of its own |
| A query that is asked for without `D3DGETDATA_FLUSH` sends nothing by itself | to know whether the sun is hidden, the scene was cut in two in every frame |
| A draw finds its pipeline by the values it is made from | the whole description was made again for each draw |
| `SetStreamSource` of nothing to a stream above 7 succeeds | the game empties the 16 streams of its caps at the end |
| Direct3D 12: the pipelines of earlier sessions are made ahead (`PipelineCache::open`). They stand in `pipelines-<mod>.bin` in the folder of the shaders, with their byte code; threads of their own make them from the start of the game, and the file is written every 20 seconds while it grows. One that 30 matches did not use leaves it. `BF2_DX_PIPELINEFILE=0` turns it off | a pipeline is compiled for the card when it is made, 5 to 150 ms the first time: at the first draw of a weapon, a vehicle or an explosion the game stopped for it |
| Direct3D 12: up to eight threads make the pipelines that no earlier session has left (`createPipelineSoon`). A draw is recorded with one that is under way, and the submit thread waits for it when it comes to that draw; one that the card refuses leaves its draws out. `BF2_DX_PIPELINESNOW=1` makes them one after the other on the game's thread, as before | the first session of a map: five hundred of them, 6.4 s in all. The first picture of Karkand took 5.2 s, now 0.6 with the links above; 0.7 with Direct3D 9 |
| Direct3D 12: the driver gets the vertex and the pixel shader of every link made ahead (`PipelineCache::warm`). The threads of the archive, a quarter of the processors, make a pipeline with the two and let it go. Not on a processor with fewer than eight threads: an Intel HD 520 takes a second for a pair, minutes into the match, and NVIDIA 388 on a GeForce 940MX compiles for each pipeline all the same. `BF2_DX_WARM=0` or `1` decides | the driver takes 5 to 150 ms for two shaders, whatever else belongs to the pipeline, and keeps what it has made of them: the pipelines that the draws ask for take a third of a millisecond then. The first match of a new profile, Dalian (AIX) with 64 bots: ten stops of 27 to 109 ms before, one of 31 now |
| The card is the strongest one Windows names (`rhi/DrawingCard.h`), and the first one before version 1803 of Windows 10; `BF2_DX_ADAPTER=<n>` takes the n-th of DXGI's list | a laptop has two, and the first one may be the graphics of the processor |
| The engine is told the maker, the name and the driver of that card, not of the one the screen hangs on; `BF2_DX_VENDOR=1002` (AMD) or `8086` (Intel) tells it another maker, for checks | the maker decides how the engine draws its shadow maps: into a depth texture on NVIDIA cards, into a colour texture on the others. The menu told the player to install a newer driver |
| The engine's own shaders ([Engine shaders](engine-shaders.md)) are made by the layer, and a pixel shader outside of an effect brings its text beside its byte code (`RendDX9/OwnPixelShader.h`): no `CreatePixelShader` without that | the layer takes no byte code of Direct3D 9; rain, snow, clouds, fine colours and the pictures behind the pages would be missing |
| `CheckDeviceFormat` answers for `ATOC` as the drivers of Direct3D 9 do, yes but for AMD, and the alpha test of a draw that asks for it is made into coverage, not done as well (`Device::alphaCovers`); `BF2_DX_A2C=0` leaves the test | leaves, grass and fences had hard edges and covered more than with Direct3D 9: on the snow of Pogostje the picture was 0.6 % darker |
| The samples of a pixel are put together in the light that their 8 bits stand for (`TextureDesc::light`): a resolve told to be sRGB, into an image of its own, and a copy of that. `BF2_DX_RESOLVE=plain` takes the average of the numbers, as DXVK does | the drivers of Direct3D 9 do so: half white and half black is 188 of 255, not 127. On an RTX 4070 Ti every share of 2, 4 and 8 samples now comes out the same, to the digit. Edges were too dark. The copy costs the card 0.03 ms at 3440x1440 |
| `GetDesc` tells the samples of a target; `CreateRenderTarget` and `CreateDepthStencilSurface` make as many as they are asked for, or none at all | fine colours ([Steady image](steady-image.md)) had a target of one sample beside a depth buffer of eight: every draw was refused, and the picture was black |
| A shader is compiled from what it reads of the text of its effect (`fx/EffectText.cpp`, `bf2_effect_text_check`), once where several threads ask for it, and without optimisation where it is only asked for its constants; `BF2_DX_WHOLETEXT=1` for the whole text | every variant of an effect brings all of its file, and most of its shaders are those of other variants: 1,217 to compile for `bf2` instead of 5,795. The first loading of a level on a Core i5-6200U took 427 s and takes 160; Direct3D 9 takes 262 there. The constants of a shader lie together, too, and are less to write for each draw |
| The constants of pixel shaders 1.1 to 1.4 are held between -1 and 1 (`fx/VersionOne.cpp`, and `Ps1Translate.cpp` for asm blocks; `bf2_effect_version_one_check`); `BF2_DX_LIMITS=0` leaves it out | Direct3D 9 does so. xpack still draws with these versions, and its night vision sets lights of 3 and 4: every lamp dazzled, 1.6 % of the picture was far too bright. What is left: a 2 that such a shader has written in itself counts as 1 there, which halves the light of shots and explosions on the sown trees of xpack |
| Vertices without a shader hand all their texture coordinates to a pixel shader (`d9/D9Fixed.cpp`) | only those of the stages that are on came through, and a pixel shader knows no stages |
| Direct3D 12: every texture has one place in the heap that shaders read, and a draw names the places (`ViewPlaces`) | tables put together for each set of textures had the same one in many places, and a card looks up each place anew: 0.17 us of the card for a draw that changed its set on an RTX 4070 Ti, 1.4 us on a GeForce 940MX, half of it now |
| Direct3D 12: the pipeline is set after the targets, also when it stays the same | the driver of NVIDIA draws an antialiased picture tile by tile only then |
| Direct3D 12: answers to queries are copied at the end of a list and read from memory that stays mapped, by any thread (`Device::queryAnswer`) | a copy where they were asked stopped the card, and whoever asked waited for the submit thread |
| Pixel shaders are compiled without the strict rules of IEEE; vertex shaders keep them, for the passes over one object have to come to the same depth | 13 % fewer instructions, 2.4 % less time on a GeForce 940MX |
| Our D3DX unpacks a DXT picture a block at a time (`D3DXPixels.cpp`, `bf2_d3dx_pixels_check`) | the outline of leaves for the sun's shadows stopped the game for a tenth of a second |
| Full screen: the thread of the window answers while it waits for the thread that presents; when another program gets the focus, the window goes away and the device is lost until it is back, as on Direct3D 9 | Alt+Tab stopped the game for good: DXGI changes the window on the thread that presents and waits for the thread of the window |
| No object of the card is held by a static or by a thread: the last pipeline of each thread, 2,048 replaced vertex buffers | the last of them went when this library was unloaded; the driver then waits for its own threads for ever, and the game did not close |
| `BF2_DX_WATCHDOG=1` for the line about a picture that does not come; its thread is not started otherwise | it wrote one during every loading |

## Depth

Direct3D 9 keeps the depth in whole numbers of 24 bits, 0 at the eye and 1 far away, and with a near plane of 4 cm the first metres take
nearly all of them: two surfaces get different ones when they are 13 cm apart at 300 m, 1.5 m at 1,000 m. What is closer flickers. With
Direct3D 11 and 12 the depth buffers of the world hold it the other way round, 1 at the eye and 0 far away, in 32 bits of floating point:
a tenth of a millimetre at 1,000 m. The projection, the format and the turned compare are from OpenBF2CE (f218fb06e). A mod goes back to the
depth of Direct3D 9 with `SettingsManager.boolSet GSReversedDepth 0` in its `Settings/Usersettings.con`; `BF2_DX_REVDEPTH`, 0 or 1 in the
environment, comes before that.

- **The projection** gives the reversed depth itself (`RenderView`, `Core/DepthMode.h`): turned round behind it, the large numbers would
  have lost what is wanted. Everything else, the engine and the shaders, goes on giving the depths of Direct3D 9.
- **The layer turns round** what is cleared and compared, the slope of the bias, the range of the viewport, and a depth that a pixel shader
  writes (`PostProcess::turnDepth`).
- **Vertex shaders** go on in the depth of Direct3D 9. What one does with it shows in its compiled code (`depthUse`, `fx/Sm5Link.h`). Most only pass
  the z of the projection on. The others are compiled again inside a function that sets it right (`mendDepth`), and kept with the rest in the
  folder of the compiled shaders. The pass tells them whether its depth is reversed (`VertexTarget`); into a shadow map they give what they
  always gave:
  - One that makes more of that z than a position sees the straight one. The marks of every mod fade by it, and the expansion pack takes the
    fog of its vehicles, its roads and its far terrain from it. Only the position keeps the reversed z, with whatever the shader adds to it.
  - One that gives a corner on the screen turns it round. A range of the viewport from 1 to 0 would do that too, but Direct3D 11 refuses one, and
    with 12 it is up to the driver.
- **The constant bias** goes into the range of the viewport (`depthRangeFor`). In a buffer of floating point the one of the rasterizer is a
  share of the depth it meets; a road a kilometre away would not come forward any more.
- **A stencil** stands in a second image (`Image::other`), made when it is first drawn to: with both in one, four bytes more for each sample, every
  draw costs the card a fifth more. The masks of the menus want the stencil alone and get that image. A mod that draws with a stencil and
  a depth together gets a buffer with both, from the next clear on and as long as it goes on (`Device::chooseDepth`; stderr says so).
  The engine does without: the sky is as far away as there is, so the clouds of the [weather](weather.md) know it by its depth, and the grass that was drawn
  into the depth first is known by its own.
- **Shadow maps** keep their depth: `D16` and `D24X8`, with projections of their own.
- **Code that works with the depth of the projection** takes `projectionOfDirect3D9` (`RendMisc/IRenderView.h`). The game divides by that
  depth, not by w, in three places: the marks of the HUD, the tags over friends and supplies, and the text in the world.
- **The quads of the HUD and the menus** get the projection of Direct3D 9 (`QuadDrawer::uploadStateParams`). `PortedMenuShader.fx`, the same in every
  mod, multiplies its three matrices term by term, and what moves the z is lost: reversed, the outline of a text, a thousandth behind its
  letters, lay outside the picture and was not drawn. None of these quads compares or writes a depth.

Mods made for a **logarithmic depth**, AIX and Project Reality, solve the same thing with Direct3D 9: every pixel shader writes the depth of its
pixel. The card then cannot leave out what is hidden before it has worked on it. Here it has no use, so the line of `SettingsDefines.fxh` that asks
for it is left out while the shaders are read (`fitReversedDepth`, `RendDX9/ShaderManager.cpp`). Roads and marks of such a mod get no bias either:
with Direct3D 9 a written depth is not moved by one.

Time of the card for one picture, 3440x1440 with 8 samples, GeForce RTX 4070 Ti, median of a replayed demo, straight and reversed: a level of AIX 2.33 and
1.10 ms, Karkand 0.95 and 0.83, `pogostje` of Forgotten Hope 2 1.32 and 1.28.

## Speed

A replayed demo, 3440x1440, 8 samples, everything at its highest, on a GeForce RTX 4070 Ti ([Render measure](render-measure.md)), milliseconds. "Shown" are the
frames that reach the screen, one in eight here: showing one takes Direct3D 9 0.3 to 0.5 ms of the game's thread, and Direct3D 12 none of it.

| | | A frame | Slowest 5 % | Slowest 1 % | A frame that is shown |
|---|---|---|---|---|---|
| Dalian (AIX) | Direct3D 9 | 2.89 | 4.69 | 6.57 | 3.11 |
| | Direct3D 12 | 2.73 | 4.77 | 6.31 | 2.81 |
| Karkand | Direct3D 9 | 1.55 | 1.99 | 2.54 | 1.75 |
| | Direct3D 12 | 1.40 | 2.01 | 2.62 | 1.39 |
| Pogostje (FH2) | Direct3D 9 | 2.36 | 2.92 | 4.51 | 2.63 |
| | Direct3D 12 | 2.37 | 3.18 | 4.98 | 2.22 |

With 8 samples the first pass over the whole depth buffer costs the card 0.2 ms with the drivers of NVIDIA for Direct3D 11 and 12, 0.1 ms with the one for
Direct3D 9; the other stages of a frame are level or faster. Direct3D 11 costs the render thread more than 12.
The time of the card that a measure shows with Direct3D 12 holds the waits for the next part of the frame (`BF2_DX_AHEAD=0` for its work alone).

## In the menu

*Renderer* in the options is Direct3D 9 or Direct3D 12, from the next start on ([Renderer and shaders](graphics-settings.md#renderer-and-shaders)).
The command line and the environment go before it. `openbf2.renderer.inUse` is what draws: `d3d9`, `dx11` or `dx12`. A card that cannot do Direct3D 12 draws with Direct3D 11 (`BF2_DX_NOD3D12=1` to see it).

## Not taken from OpenBF2CE

Its render thread and its drawing contexts. `BF2_DX_SPLIT=1` still moves the translation and the submission of draws to two threads of the
layer's own.
