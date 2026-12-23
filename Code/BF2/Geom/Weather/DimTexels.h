// [CHOSEN, not recovered] docs/weather.md. Makes the texels of a compressed or plain picture greyer and darker without
// unpacking it: a DXT block is two colours and a choice between them for each of its sixteen texels. And how bright a picture is, or a puff
// that is drawn with one.
// Free of the game and of Direct3D: Tests/weather_mirrors.cpp.

#ifndef GEOM_WEATHER_DIMTEXELS_H
#define GEOM_WEATHER_DIMTEXELS_H

#include <cstdint>
#include <cstring>

namespace dice {
namespace hfe {
namespace geom {
namespace weatherfx {

struct Dimming
{
    float grey;                         // the share of a colour that goes to its brightness
    float left;                         // what is left of its strength
};

inline void dimColour(const Dimming& how, float& r, float& g, float& b)
{
    const float grey = 0.299f * r + 0.587f * g + 0.114f * b;
    r = (r + (grey - r) * how.grey) * how.left;
    g = (g + (grey - g) * how.grey) * how.left;
    b = (b + (grey - b) * how.grey) * how.left;
}

inline unsigned dim565(const Dimming& how, unsigned colour)
{
    float r = static_cast<float>(colour >> 11) / 31.0f, g = static_cast<float>((colour >> 5) & 63) / 63.0f,
          b = static_cast<float>(colour & 31) / 31.0f;
    dimColour(how, r, g, b);
    return static_cast<unsigned>(r * 31.0f + 0.5f) << 11 | static_cast<unsigned>(g * 63.0f + 0.5f) << 5 | static_cast<unsigned>(b * 31.0f + 0.5f);
}

// The eight bytes of colours of a block. `ordered` (DXT1): which of the two colours is the greater number says whether the other
// choices are two mixtures, or one and black, so a pair that changes places takes its choices along.
inline void dimBlock(const Dimming& how, bool ordered, const unsigned char* from, unsigned char* to)
{
    unsigned a = from[0] | from[1] << 8, b = from[2] | from[3] << 8;
    std::uint32_t choice;
    std::memcpy(&choice, from + 4, 4);
    const bool four = a > b;
    a = dim565(how, a);
    b = dim565(how, b);
    if (ordered && four && a == b)
        choice = 0;                                             // equal means the other kind, with its black
    else if (ordered && (four ? a < b : a > b))
    {
        const unsigned kept = a;
        a = b;
        b = kept;
        choice ^= four ? 0x55555555u : ~(choice >> 1) & 0x55555555u;
    }
    to[0] = static_cast<unsigned char>(a);
    to[1] = static_cast<unsigned char>(a >> 8);
    to[2] = static_cast<unsigned char>(b);
    to[3] = static_cast<unsigned char>(b >> 8);
    std::memcpy(to + 4, &choice, 4);
}

// Blue, green, red and a byte that stays.
inline void dimPlain(const Dimming& how, const unsigned char* from, unsigned char* to)
{
    float b = from[0], g = from[1], r = from[2];
    dimColour(how, r, g, b);
    to[0] = static_cast<unsigned char>(b + 0.5f);
    to[1] = static_cast<unsigned char>(g + 0.5f);
    to[2] = static_cast<unsigned char>(r + 0.5f);
    to[3] = from[3];
}

// The game draws a puff of smoke brighter at its upper end (`high`) than at the lower one (`low`), both times `strength`, and what gets
// brighter than 1 is cut off. What the lower end has to be when nothing is cut, for a puff that is as bright as a whole. Less than 0 is black too.
inline float lowerEnd(float strength, float high, float low)
{
    const float top = strength * high, bottom = strength * (low > 0.0f ? low : 0.0f);
    if (top <= 1.0f || low >= high)
        return low;
    const float cut = bottom < 1.0f ? 1.0f - bottom : 0.0f;
    return high * (1.0f - cut * cut / (top - bottom));
}

// What a shader multiplies the colour of smoke with, for a light and the `part` that the effect asks for of it. The rest is white.
inline float lightFor(float light, float part) { return 1.0f + (light - 1.0f) * part; }

// How bright what is seen of a picture is: light / weight, where each texel counts by its alpha.
struct Seen { float light, weight; };

inline float brightnessOf(float r, float g, float b) { return 0.299f * r + 0.587f * g + 0.114f * b; }
inline float brightness565(unsigned colour)
{
    return brightnessOf(static_cast<float>(colour >> 11) / 31.0f, static_cast<float>((colour >> 5) & 63) / 63.0f, static_cast<float>(colour & 31) / 31.0f);
}

// A block of DXT1, DXT3 or DXT5: `kind` 1, 3 or 5.
inline void seeBlock(int kind, const unsigned char* block, Seen& seen)
{
    const unsigned char* const colours = kind == 1 ? block : block + 8;
    const unsigned a = colours[0] | colours[1] << 8, b = colours[2] | colours[3] << 8;
    std::uint32_t choice;
    std::memcpy(&choice, colours + 4, 4);
    const float one = brightness565(a), other = brightness565(b);
    const bool four = kind != 1 || a > b;
    const float light[4] = { one, other, four ? (2.0f * one + other) / 3.0f : 0.5f * (one + other), four ? (one + 2.0f * other) / 3.0f : 0.0f };

    float alpha[8] = { block[0] / 255.0f, block[1] / 255.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f };      // of DXT5
    const int steps = block[0] > block[1] ? 7 : 5;
    for (int i = 1; i < steps; ++i)
        alpha[i + 1] = ((steps - i) * alpha[0] + i * alpha[1]) / steps;
    std::uint64_t codes = 0;
    if (kind != 1)
        std::memcpy(&codes, kind == 5 ? block + 2 : block, kind == 5 ? 6 : 8);
    for (int i = 0; i < 16; ++i)
    {
        const unsigned pick = choice >> 2 * i & 3u;
        const float weight = kind == 1 ? (four || pick != 3u ? 1.0f : 0.0f) : kind == 3 ? (codes >> 4 * i & 15u) / 15.0f : alpha[codes >> 3 * i & 7u];
        seen.light += weight * light[pick];
        seen.weight += weight;
    }
}

// Blue, green, red and alpha.
inline void seePlain(const unsigned char* texel, Seen& seen)
{
    const float weight = texel[3] / 255.0f;
    seen.light += weight * brightnessOf(texel[2] / 255.0f, texel[1] / 255.0f, texel[0] / 255.0f);
    seen.weight += weight;
}

} // namespace weatherfx
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOM_WEATHER_DIMTEXELS_H
