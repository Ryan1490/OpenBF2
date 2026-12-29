// [CHOSEN, not recovered] docs/screens.md. A small picture of the world from another place, that of a camera of the map or of a vehicle, and the screens in the world that show
// one. The renderer asks for both in each picture of the game (category 11, as RendMisc/OverlayFrame.h) and draws one second view at most.
#ifndef RENDMISC_SECONDVIEW_H
#define RENDMISC_SECONDVIEW_H

#include "ShownThing.h"
#include "VisionLook.h"

namespace dice {
namespace hfe {

namespace geom { class IMemeTexture; }

const unsigned int kSecondViewEvent = 45;
const unsigned int kWorldScreensEvent = 46;

struct SecondView
{
    geom::IMemeTexture* onto = 0;       // a picture made for it (IMemeTexture.h, MemePixels::target); null: none is wanted now
    int                 width = 512, height = 288;
    float               place[16];      // rows: right, up, forward, the eye, as the camera of the game has them
    float               field = 1.0f;   // from the top of the picture to its foot, radians
    float               reach = 400.0f; // metres that it draws
    bool                trees = true, effects = true;
    bool                looks = false;  // what a camera makes of it follows
    Feed                look;
    VisionLook          sees;           // it sees at night or by warmth (docs/visions.md); its things are the game's until the next one
};

struct WorldScreen
{
    float               corners[4][3];  // left top, right top, left foot, right foot, as one sees it from before it
    geom::IMemeTexture* picture = 0;    // null: it has none yet
    float               light = 1.0f;   // 1: as bright as the picture
    float               noise = 0.0f, torn = 0.0f;      // 0 to 1: how bad the signal is; noise 1: nothing but noise
};

struct WorldScreens
{
    const WorldScreen* all = 0;
    int                count = 0;
    float              time = 0.0f;     // seconds
};

} // namespace hfe
} // namespace dice

#endif // RENDMISC_SECONDVIEW_H
