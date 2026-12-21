// [CHOSEN, not recovered] docs/modern-menu.md. The film of the running mod's main menu over the whole screen, whatever its
// shape: Movies/menu.bik, else Movies/menu_loggedin.bik, which every mod has or takes from bf2.
#ifndef BF2_RENDDX9_MENUFILM_H
#define BF2_RENDDX9_MENUFILM_H

struct IDirect3DDevice9;
struct IDirect3DSurface9;

namespace dice {
namespace hfe {
namespace dx9rend {
namespace film {

// Its next picture over `target`. False when there is no film; the target is black then. Leaves the device's state as it was.
bool draw(IDirect3DDevice9* device, IDirect3DSurface9* target);

// Before a reset, before the device goes, and as soon as no menu shows it.
void release();

} // namespace film
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_RENDDX9_MENUFILM_H
