// [CHOSEN, not recovered] docs/lamps.md. Many lamps at once with Direct3D 12: every lamp, flash and fire of the level goes into one list with each picture, and every surface
// reads from it which of them reach it. The original game draws each mesh once more for each of its three nearest lamps, and lets a flash go out after two pictures.
#ifndef GEOM_LAMPS_LAMPS_H
#define GEOM_LAMPS_LAMPS_H

#include "../../Math/Vec3.h"
#include <string>

namespace dice {
namespace hfe {
namespace geom {
namespace lamps {

// The value of OPENBF2_LAMPS for the shaders of the engine: 0, or a number that changes with the text of openbf2_lamps.hlsl. Not 0 where the mod has openbf2.lamps.many and the graphics card
// can do it. On the main thread, whenever the shaders are told what they are compiled for.
unsigned int shadersKnow();

// Once a picture, after LightManager::update and before anything is drawn.
void frame(float seconds);

// The passes of the original for lamps are left out: the list has them.
bool shown();                           // the shaders of the surfaces have a list to read in this picture: they want to know where they are
bool draw();

// The ones that light something at a place most, brightest first, with flashes that burn down as they do above. With both renderers, and without the function of the mod: for smoke, dust and mist,
// which have to be asked for themselves. `within`: metres about the place that it takes up; less than 0: however far they are. Returns how many.
struct Shine
{
    float place[4];                     // w: 1 / metres that it reaches
    float colour[4];
};
int brightest(const Vec3& at, float within, Shine* to, int most);

struct Settings
{
    bool  enabled = true;               // openbf2.lamps.enabled: the player wants them
    float flash = 1.0f;                 // openbf2.lamps.flash: how strong flashes are
    float reach = 1.0f;                 // openbf2.lamps.reach: and how far they go
    bool  walls = true;                 // openbf2.lamps.walls: walls hold them back
    bool  movers = true;                // openbf2.lamps.movers: soldiers and vehicles, too
    bool  dynamic = false;              // openbf2.lamps.dynamic: no light maps, the sky comes from the probes and the lamps of the level are worked out as all others
    float bounce = 1.0f;                // openbf2.lamps.bounce of the player: how much of the light that walls throw back is shown
    float brighter = 1.25f;             // openbf2.lamps.brighter: so many times as bright at most as the light map has it, under the open sky
    float brighterInside = 1.03f;       // openbf2.lamps.brighterInside: under a roof. A warmer light on a warm wall adds two hundredths to that
    int   log = 0;                      // openbf2.lamps.log
};
Settings& settings();
std::string state();                    // openbf2.lamps.state: what there is now, for the console

void forgetLevel();
void releaseDeviceObjects();

} // namespace lamps
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOM_LAMPS_LAMPS_H
