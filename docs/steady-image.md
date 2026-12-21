# Steady image

Three things keep the image from shimmering and jumping while the camera moves.
`[CHOSEN, not recovered]` Client only; nothing here is sent over the network.

| Console property | Default | Effect |
|---|---|---|
| `openbf2.image.textureMips` | 1 | Makes the smaller levels of a texture whose file holds one. Read when a texture is loaded |
| `openbf2.image.softCutouts` | 1 | Soft edges on fences and leaves of static meshes. Needs anti-aliasing |
| `openbf2.image.detailFade` | 0.25 | Seconds a mesh takes to change its level of detail; 0 changes at once. Needs anti-aliasing |
| `openbf2.image.detailDistance` | 1 | Multiplies the distances at which every mesh changes its level of detail, 0.25 to 4, on top of the player's quality level |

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
