// [CHOSEN, not recovered] docs/hud-extended.md, "On a screen in the world". A layer of the HUD is drawn onto the texture of an object, the display of a cockpit for
// example. The QuadDrawer answers with this when it is asked for it; it is no interface, and only this engine knows it.
#ifndef GEOMMISC_MENUREND_HUDSCREENS_H
#define GEOMMISC_MENUREND_HUDSCREENS_H

namespace dice {
namespace hfe {
namespace geom {

const unsigned int kScreensQuery = 0x4F425353u;

struct Screens
{
    // All quads go onto that texture from now on, width by height dots of it. False: nothing that is loaded now has it.
    bool (*begin)(const char* texture, int width, int height);
    void (*end)();                              // and onto the screen again
    void (*restore)(const char* texture);       // as its file has it; null: all of them
};

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOMMISC_MENUREND_HUDSCREENS_H
