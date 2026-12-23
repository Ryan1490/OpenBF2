// [CHOSEN, not recovered] docs/kits.md, "The thing in three dimensions".
#ifndef RENDMISC_SHOWNTHING_H
#define RENDMISC_SHOWNTHING_H

namespace dice {
namespace hfe {

// How high the view is in which a thing stands on a page, radians: that of a weapon in hand, 0.82, but for a hair. No weapon has this very number, so the
// renderer knows the thing by it and gives it lamps of its own: the place behind the page may be dark, or have the sun behind the thing.
const float kShownField = 0.8203125f;

// docs/arsenal.md. What is behind such a thing. The renderer posts this in every picture of the game (category 11, as RendMisc/OverlayFrame.h), after the
// world and before what is in the hands, and does what comes back.
const unsigned int kBackdropEvent = 43;

// docs/cameras.md. The picture of a camera: that on the helmet of a mate, or a satellite over the map of the commander.
struct Feed
{
    float lens = 0.0f, fringe = 0.0f, corners = 0.0f;           // how much the edges bend, how far the colours part there, how dark it is there
    float grey = 0.0f, grain = 0.0f, lines = 0.0f, light = 1.0f;
    float torn = 0.0f;                      // 0 to 1: rows that jump, of a bad signal
    float tint[4] = { 1.0f, 1.0f, 1.0f, 0.0f };                 // a colour for all that is bright; the last one: how much of it
    float time = 0.0f;                      // seconds: it is another noise in each picture
};

// A small picture of what the screen showed some time ago, in its place behind a page: docs/cameras.md.
const int kStills = 10;
struct Still
{
    int   place = 0;                        // which one, below kStills
    float left = 0.0f, top = 0.0f, right = 0.0f, bottom = 0.0f;         // pixels
};

struct Backdrop
{
    float soft = 0.0f;                      // 0 to 1: out of focus and pale; 0: nothing is done
    float light = 1.0f;                     // how much of the light is left
    bool  feeds = false;                    // the picture of a camera
    Feed  feed;
    int   keep = -1;                        // the picture as it is now goes to that place
    float part[4] = { 0.0f, 0.0f, 1.0f, 1.0f };                 // what of the screen: left, top, right, bottom, 0 to 1
    int   stills = 0;
    Still still[kStills];
};

} // namespace hfe
} // namespace dice

#endif // RENDMISC_SHOWNTHING_H
