// [CHOSEN, not recovered] docs/weather.md. The snow, the mud and the puddles of the weather for the ear and the eye: which sound a step
// has, what a wheel, a rotor, a bullet or an explosion throws up. Of the client alone, and of nothing but sounds, effects and decals:
// damage, grip, penetration and the bots go by the material that the map has there.

#ifndef GAME_WEATHER_WEATHERGROUND_H
#define GAME_WEATHER_WEATHERGROUND_H

#include "../../Math/Vec3.h"

#include <string>

namespace dice {
namespace hfe {
namespace weather {

enum Sense { Heard, Seen, Marked };     // the sound, the effect, the decal of a pair of materials
const unsigned int kFootSteps = 5500u;  // the material of soles: SoldierSound
// Where a mod has no snow of its own the engine has steps in it: what groundAs answers for them, in place of a material.
const int kOwnSnow = -1000;

#if DEDICATED
inline int  groundAs(Sense, unsigned int, int material, int, const Vec3&, float = 1.0f) { return material; }
inline bool groundChanges() { return false; }
inline bool snowLies() { return false; }
inline std::string groundNames() { return std::string(); }
#else
// The material that `other` meets where the map has `material`: this one again, unless the weather lies on it and this mod has a sound,
// an effect or a decal (`index`, as MaterialManager takes it) for `other` on that. `up`: of the surface's normal.
int  groundAs(Sense sense, unsigned int other, int material, int index, const Vec3& place, float up = 1.0f);
// Whether it may answer anything else than what it was asked with, now.
bool groundChanges();
// Whether there is snow on the ground of this level, and whether it lies in this place.
bool snowLies();
bool snowAt(int material, const Vec3& place, float up);
// Whether the sky is open over this place: a line of 60 metres, not drawn twice for the same spot within half a minute.
bool openAbove(const Vec3& place);
// A line from there that ends where `way` does. False: something is on it, `at` metres away, and `metal` says whether it is made of that.
bool lineIsOpen(const Vec3& from, const Vec3& way, float& at, bool& metal);
void groundBegins();                    // another level
// Which materials of this mod it answers with: "snow is material 114 snow, mud is …"; empty before there is a level.
std::string groundNames();
#endif

} // namespace weather
} // namespace hfe
} // namespace dice

#endif // GAME_WEATHER_WEATHERGROUND_H
