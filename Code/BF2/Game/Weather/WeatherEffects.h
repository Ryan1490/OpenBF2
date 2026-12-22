// [CHOSEN, not recovered] docs/weather.md. The effects that a mod gives a kind of weather: EffectBundles of its own that stay with the
// camera while it lasts. Of the client alone.

#ifndef GAME_WEATHER_WEATHEREFFECTS_H
#define GAME_WEATHER_WEATHEREFFECTS_H

namespace dice {
namespace hfe {
namespace weather {

class Weather;

namespace effects {

void step(const Weather& weather, float half);      // `half` of the map's width in metres; 0: not known yet
void levelEnds();

} // namespace effects
} // namespace weather
} // namespace hfe
} // namespace dice

#endif // GAME_WEATHER_WEATHEREFFECTS_H
