// [CHOSEN, not recovered] docs/steady-image.md, "Fine colours". The picture of the world, drawn with 16 bits for each colour in
// place of 8: fog, smoke and lights over one another keep steps that are too small to see. It is laid in the back buffer with a
// grain of less than one step of that. Direct3D alone, no engine types; Code/Tests/deep_picture.cpp draws it too.
#ifndef BF2_RENDDX9_DEEPPICTURE_H
#define BF2_RENDDX9_DEEPPICTURE_H

struct IDirect3DDevice9;
struct IDirect3DSurface9;

namespace dice {
namespace hfe {
namespace dx9rend {
namespace deep {

// What stands for `back` until it is shown: of its size, with its samples. 0 when the device has none; it is asked once for each size.
IDirect3DSurface9* target(IDirect3DDevice9* device, IDirect3DSurface9* back);

// Lays what was drawn there over `back`, which is the render target from then on. Between BeginScene and EndScene; leaves the
// rest of the device's state as it was. After a false, target() has nothing more for this size.
bool show(IDirect3DDevice9* device, IDirect3DSurface9* back);

// Before every reset, before the device goes, and as soon as nothing is drawn there: 360 MB at 3440 x 1440 with eight samples.
void release();
// Something else that the picture needs has found no room: target() has nothing more for this size.
void leave();

} // namespace deep
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_RENDDX9_DEEPPICTURE_H
