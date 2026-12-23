// [CHOSEN, not recovered] docs/weather.md. The effects that a mod gives a kind of weather: EffectBundles of its own that stay with the
// camera while it lasts, and one where its lightning hits the ground. Of the client alone.

#ifndef GAME_WEATHER_WEATHEREFFECTS_H
#define GAME_WEATHER_WEATHEREFFECTS_H

namespace dice {
namespace hfe {
namespace weather {

class Weather;

namespace effects {

// `half`: of the map's width; `area`: from its middle to where lightning strikes at most, both in metres; 0: not known yet.
void step(const Weather& weather, float half, float area);
void levelEnds();

} // namespace effects
} // namespace weather
} // namespace hfe
} // namespace dice

#endif // GAME_WEATHER_WEATHEREFFECTS_H
