// [CHOSEN, not recovered] docs/hud-extended.md, "On a screen in the world". A layer of the HUD is drawn onto the texture of an object, the display of a cockpit for
// example. The QuadDrawer answers with this when it is asked for it; it is no interface, and only this engine knows it.
#ifndef GEOMMISC_MENUREND_HUDSCREENS_H
#define GEOMMISC_MENUREND_HUDSCREENS_H

namespace dice {
namespace hfe {
namespace geom {

class IMemeTexture;
const unsigned int kScreensQuery = 0x4F425353u;

// A part of the picture in the file, in its own dots from its left top; no width: all of it.
struct ScreenZone { int left, top, width, height; };

struct Screens
{
    // All quads go onto that zone of the texture from now on, width by height dots of it; the rest of the picture stays as it is. False: nothing that is loaded now has it.
    bool (*begin)(const char* texture, int width, int height, const ScreenZone& zone);
    bool (*beginOn)(IMemeTexture* picture);     // or onto a picture that the game has made for it: IMemeTexture.h, MemePixels::target
    void (*end)();                              // and onto the screen again
    void (*restore)(const char* texture);       // as its file has it; null: all of them
};

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOMMISC_MENUREND_HUDSCREENS_H
