# Contact shadows

The soft shade where things touch the ground or a wall: under vehicles and eaves, at the foot of houses and trees, in corners.
`[CHOSEN, not recovered]` Client only; `RendDX9/ContactShadows.cpp`, `Code/Shaders/openbf2_contactshadows.fx`. Off by default.

The shader is the work of Andreas Lauvhjell for [OpenBF2CE](https://github.com/AndreasLauvhjell/OpenBF2CE) (branch `wip/maple`,
ccc0d034c, GPL-3.0), after Jimenez et al., "Practical Real-Time Strategies for Accurate Indirect Occlusion", 2016. Changed here: the
second pass multiplies the picture instead of writing it anew, so that an antialiased picture stays one.

| Console property | Default | Effect |
|---|---|---|
| `openbf2.contactShadows.enabled` | 0 | 1: drawn |
| `openbf2.contactShadows.strength` | 0.8 | 0 to 1 |

It darkens ambient light only: what is bright and faces the sun keeps most of its light, grass and leaves keep theirs, and a soldier
does not get darker than before. It ends at 60 metres, and the fog is not darkened.

## Conditions

- The renderer can read the depth buffer. Direct3D 11 and 12 can (`+dx11 1`, `+dx12 1`, [Direct3D 11 and 12](direct3d-12.md)),
  Direct3D 9 cannot. Where it cannot, one line says so in the renderer's log and nothing is drawn.
- Not under water, and not on the screens of cameras.
- Drawn over the solid world and the sky, before particles, water, glass and the first person weapon.
