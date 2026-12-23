// [CHOSEN, not recovered] docs/graphics-settings.md, "The page". The picture behind an open page: out of focus, pale and
// darker, so that the page is easy to read. Direct3D alone, no engine types; Code/Tests/ModernMenu draws it too.
#ifndef BF2_RENDDX9_SOFTBACKGROUND_H
#define BF2_RENDDX9_SOFTBACKGROUND_H

struct IDirect3DDevice9;
struct IDirect3DSurface9;

namespace dice {
namespace hfe {
struct Feed;
struct Still;
namespace dx9rend {
namespace soft {

// Lays the softened picture of `target` over it, `strength` 0 to 1, and wholly inside `sheet` (left, top, right, bottom in
// pixels) if there is one. Between BeginScene and EndScene; leaves the device's state as it was. False, and nothing is
// drawn, when the device cannot.
// `light`: how much of the light is left; below 0: as behind a page.
bool draw(IDirect3DDevice9* device, IDirect3DSurface9* target, float strength, const float* sheet, float light = -1.0f);

// The picture of `target` as a camera would show it (RendMisc/ShownThing.h). The same conditions; false: it is left as it is.
bool feed(IDirect3DDevice9* device, IDirect3DSurface9* target, const Feed& look);

// A small copy of a part of the target for later (Still in RendMisc/ShownThing.h), and those that there are, each where it is wanted. One that has never been
// kept, or was lost with the device, is not drawn.
bool keep(IDirect3DDevice9* device, IDirect3DSurface9* target, int place, const float* part);
bool stills(IDirect3DDevice9* device, IDirect3DSurface9* target, const Still* all, int count);
void forget();                              // with the device: release() leaves them

// Before every reset, before the device goes, and as soon as no page is open: the copies are in the default pool.
void release();

} // namespace soft
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_RENDDX9_SOFTBACKGROUND_H
