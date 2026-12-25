// [CHOSEN, not recovered] docs/hud-extended.md, "Glass and light", "When he is hit". What the HUD does to the whole picture, in one shader file that a mod can bring itself
// (Code/Shaders/openbf2_hud.fx, in openbf2_shaders.zip). The QuadDrawer answers with this when it is asked for it; it is no interface, and only this engine knows it.
#ifndef GEOMMISC_MENUREND_HUDIMAGE_H
#define GEOMMISC_MENUREND_HUDIMAGE_H

namespace dice {
namespace hfe {
namespace geom {

const unsigned int kImageQuery = 0x4F424948u;

struct HudScene                                 // of the world, before the HUD is drawn over it
{
    float blur = 0.0f, grey = 0.0f, heat = 0.0f, dark = 0.0f;                   // 0 to 1
    float tint[4] = { 0.0f, 0.0f, 0.0f, 0.0f };                                 // a colour, and how much of it
    float drops = 0.0f, dust = 0.0f;                                            // on the visor, 0 to 1
    float time = 0.0f;
    bool  any() const { return blur > 0.002f || grey > 0.002f || heat > 0.002f || dark > 0.002f || tint[3] > 0.002f || drops > 0.002f || dust > 0.002f; }
};

struct HudPlate                                 // a sheet of glass behind a part: what lies behind it is out of focus and darker
{
    float left = 0.0f, top = 0.0f, right = 0.0f, foot = 0.0f;                   // of the screen, 0 to 1
    float radius = 0.0f;                                                        // of its corners, in its height of the screen
    float strong = 1.0f, dark = 0.45f, border = 0.2f;                           // 0 to 1
    float tint[3] = { 0.05f, 0.07f, 0.1f };
};

struct HudLook                                  // of all that the HUD has drawn, laid over the world as one picture
{
    float curve = 0.0f, glow = 0.0f, fringe = 0.0f, shadow = 0.0f;              // 0 to 1
    float time = 0.0f;
    bool  any() const { return curve > 0.002f || glow > 0.002f || fringe > 0.002f || shadow > 0.002f; }
};

// The flags, names and orders that the game itself draws into the world (Geom/NametagManager.cpp), for a HUD that has its own.
enum HudSigns { kSignPlayers = 1, kSignOrders = 2, kSignFlags = 4, kSignThings = 8 };

struct HudImage
{
    bool (*scene)(const HudScene& look);
    bool (*plates)(const HudPlate* all, int count);
    bool (*begin)();                            // the HUD goes onto a picture of its own from now on; false: it does not
    void (*end)(const HudLook& look);           // and that over the world
    void (*hide)(unsigned int signs);           // these of the game's are not there from now on, the others are
};

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOMMISC_MENUREND_HUDIMAGE_H
