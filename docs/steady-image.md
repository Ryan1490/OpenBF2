# Steady image

Three things keep the image from shimmering and jumping while the camera moves; a fourth keeps bands out of its slopes.
`[CHOSEN, not recovered]` Client only; nothing here is sent over the network.

| Console property | Default | Effect |
|---|---|---|
| `openbf2.image.textureMips` | 1 | Makes the smaller levels of a texture whose file holds one. Read when a texture is loaded |
| `openbf2.image.softCutouts` | 1 | Soft edges on fences and leaves of static meshes. Needs anti-aliasing |
| `openbf2.image.detailFade` | 0.25 | Seconds a mesh takes to change its level of detail; 0 changes at once. Needs anti-aliasing |
| `openbf2.image.detailDistance` | 1 | Multiplies the distances at which every mesh changes its level of detail, 0.25 to 4, on top of the player's quality level |
| `openbf2.image.fineColors` | 0 | 16 bits for each colour of the world in place of 8 |

## Smaller texture levels

`RendDX9/TextureMips.cpp` halves the image and writes it back in the file's own format (DXT1, DXT3,
DXT5 and the uncompressed 16- and 32-bit ones). Other threads do it while the level loads;
`steady::finishMipLevels` puts the levels in place at the end of the loading, or before the next frame
for a texture loaded later. The texture's mip class says what it is for: only the ground's detail,
plants and meshes get levels, never the interface, lightmaps or charts. A normal map's vectors are not
made whole again, so a shader can read from their length how rough the surface is.

`Code/Tests/texture_mips.cpp` checks every format.

## Soft cut-outs

The shipped renderer turns on alpha to coverage for plants and grass. The queues of static meshes with
an alpha test now get it too (`RaShader::begin`).

## Detail fade

While a static or bundled mesh changes its level of detail, both levels are queued. Each draw writes
its own share of the samples of a pixel (`D3DRS_MULTISAMPLEMASK`), and the shares move from one level
to the other, so no shader needs to know. Skinned meshes switch at once: their levels share one set of
bone palettes per frame.

## Fine colours

Haze, sky, smoke and lamps lie over one another in the back buffer, and with 8 bits for each colour every one of them rounds again. A
slow slope, such as fog towards the horizon or a night sky, then has steps wide enough to see. With `openbf2.image.fineColors 1` the world of a frame is
drawn in a surface of its own with 16 bits (`D3DFMT_A16B16G16R16`, `RendDX9/DeepPicture.cpp`). For that long it is the renderer's back buffer, so nothing that draws
knows of it. The HUD is drawn there too; then it is laid in the device's back buffer, before the pages and the console of this
engine. Colours still end at 1, as in retail, so nothing gets brighter or darker.

A grain that stands still hides the steps of the screen itself. It stays within half a step of 8 bits, so a colour that 8 bits can hold comes
out as it was. The two textures that the back buffer is copied to have the same 16 bits, as Direct3D asks for that when there are
samples; they are made again when the setting changes, and the terrain is told so: it hands its effect the one with the light on the ground
only then. Where the card has no such surface the picture is drawn as before.

With samples, each of them is squared before they are put together and the root is taken after: drivers smooth the edges of 8 bits in the light
that they stand for, but not those of other formats, and thin things against the sky would lose a part of themselves.

`Code/Tests/deep_picture.cmd` draws and shows it without the game.
