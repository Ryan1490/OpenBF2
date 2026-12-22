// [CHOSEN, not recovered] docs/weather.md. What one hears of the weather: thunder as late as it is far away, rain outside, on a roof and
// on sheet metal, wind, sand, what a mod adds to its own kinds, steps in snow for a mod that has none, and what snow and mist take
// from other sounds. Of the client alone.

#ifndef GAME_WEATHER_WEATHERSOUND_H
#define GAME_WEATHER_WEATHERSOUND_H

namespace dice {
namespace hfe {

class ISound;
namespace world { class IObject; }

namespace weather {

class Weather;

namespace sounds {

void levelBegins();                     // its files may be others than those of the level before
void silence();                         // the level goes
// `half`: of the map's width; `area`: from its middle to where lightning strikes at most, both in metres; 0: not known yet.
void step(const Weather& weather, float half, float area, float seconds);
// The step of a pose, in the order of SoldierSound: standing, crouched, prone, sprinting. 0: none, as long as its files are not read.
ISound* stepInSnow(int pose, world::IObject* soldier);
bool    hasStepInSnow(int pose);
// Snow on the ground and thick air swallow what comes from far away. How much of the obstruction that BfSound finds is left for them:
// 0 nothing, 0.6 at most.
float   muffled(float distance);

} // namespace sounds

} // namespace weather
} // namespace hfe
} // namespace dice

#endif // GAME_WEATHER_WEATHERSOUND_H
