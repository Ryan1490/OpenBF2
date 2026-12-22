// [CHOSEN, not recovered] docs/weather.md. Makes the texels of a compressed or plain picture greyer and darker without
// unpacking it: a DXT block is two colours and a choice between them for each of its sixteen texels.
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

} // namespace weatherfx
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOM_WEATHER_DIMTEXELS_H
