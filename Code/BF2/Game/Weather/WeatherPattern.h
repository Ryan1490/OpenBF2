// [CHOSEN, not recovered] docs/weather.md. Where water stands and where snow lies first: a pattern made of numbers, the same for every
// player, for the picture (openbf2_weather.fxh reads it as a texture) and for the ear (WeatherGround.cpp). A puddle that one sees is
// one that one steps into.

#ifndef GAME_WEATHER_WEATHERPATTERN_H
#define GAME_WEATHER_WEATHERPATTERN_H

#include <vector>

namespace dice {
namespace hfe {
namespace weather {
namespace pattern {

enum Channel { Puddles, Patches, Grain, Broad, ChannelCount };      // red, green, blue, alpha
const int   kSide = 256;                // texels, and it goes on without a seam
const float kMetres = 128.0f;           // that it covers

// kSide * kSide times red, green, blue, alpha. Each channel has every value equally often: below 0.2 lies a fifth of the ground.
const std::vector<unsigned char>& texels();
// Between the texels, as a sampler reads it; 0 to 1.
float at(Channel channel, float x, float z);

// --- the same two in openbf2_weather.fxh ---
// The share of flat ground under water. `wet`: of the state; `hollow`: 0 to 1, how much the ground is lower than around.
inline float puddleShare(float wet, float hollow)
{
    const float much = 1.25f * wet - 0.15f;
    return (much < 0.0f ? 0.0f : much > 1.0f ? 1.0f : much) * (0.14f + 0.4f * hollow);
}
// How thick the snow is, 0 to 1: from there on it hides the ground. `cover`: of the state.
inline float snowOn(float cover, float patch)
{
    const float much = 2.0f * (1.5f * cover - 0.5f * patch);
    return much < 0.0f ? 0.0f : much > 1.0f ? 1.0f : much;
}

} // namespace pattern
} // namespace weather
} // namespace hfe
} // namespace dice

#endif // GAME_WEATHER_WEATHERPATTERN_H
