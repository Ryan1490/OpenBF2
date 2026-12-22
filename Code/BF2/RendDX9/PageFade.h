// [CHOSEN, not recovered] docs/modern-menu.md, "Movement". The last picture of a page, kept for a moment and laid over what
// comes after it, so that one gives way to the other. Direct3D alone, no engine types; Code/Tests/ModernMenu draws it too.
#ifndef BF2_RENDDX9_PAGEFADE_H
#define BF2_RENDDX9_PAGEFADE_H

struct IDirect3DDevice9;
struct IDirect3DSurface9;

namespace dice {
namespace hfe {
namespace dx9rend {
namespace fade {

// Keeps what `target` shows now. False when the device cannot.
bool keep(IDirect3DDevice9* device, IDirect3DSurface9* target);

// Lays the kept picture over `target`, the render target, `strength` 0 to 1: moved by `across` of the width of the screen, and
// `larger` than it by that part, about its middle. False when there is none of its size. Between BeginScene and EndScene;
// leaves the device's state as it was.
bool draw(IDirect3DDevice9* device, IDirect3DSurface9* target, float strength, float across = 0.0f, float larger = 0.0f);

// Before every reset, before the device goes, and as soon as nothing fades: the picture takes 20 MB at 3440 x 1440.
void release();

} // namespace fade
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_RENDDX9_PAGEFADE_H
