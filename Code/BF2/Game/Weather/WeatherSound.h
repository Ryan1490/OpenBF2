// [CHOSEN, not recovered] docs/weather.md. The thunder, as late as it is far away. Of the client alone.

#ifndef GAME_WEATHER_WEATHERSOUND_H
#define GAME_WEATHER_WEATHERSOUND_H

namespace dice {
namespace hfe {
namespace weather {

class Weather;

namespace thunder {

void levelBegins();                     // before the sounds of the level are loaded
void step(const Weather& weather, float area);

} // namespace thunder

// Metres from the middle of the map to where lightning strikes at most; 0 as long as there is no ground.
float areaOfLevel();

} // namespace weather
} // namespace hfe
} // namespace dice

#endif // GAME_WEATHER_WEATHERSOUND_H
