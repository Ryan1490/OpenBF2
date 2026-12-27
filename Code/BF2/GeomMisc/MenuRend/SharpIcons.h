// [CHOSEN, not recovered] docs/mod-functions.md, openbf2.hud.sharpIcons. The icons of the map have 16 dots from edge to edge, and are drawn over 40 on a screen of 1440
// lines: a blur. Here they are made four times as large, and an edge that was a staircase is a slope: the rule for it is the one that Hyllian found and called xBR
// (2011), written anew for colours with transparency. No engine: Code/Tests/sharp_icons.cpp.
#ifndef GEOMMISC_MENUREND_SHARPICONS_H
#define GEOMMISC_MENUREND_SHARPICONS_H

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace geom {
namespace sharpicons {

const int kTimes = 4;
const int kLargest = 64;                // an icon with more dots than that is sharp enough

struct Dot { float a, r, g, b; };       // colours times their transparency: what cannot be seen has none

inline Dot dotOf(unsigned int argb)
{
    const float a = static_cast<float>(argb >> 24) / 255.0f;
    return { a, a * static_cast<float>(argb >> 16 & 255u) / 255.0f, a * static_cast<float>(argb >> 8 & 255u) / 255.0f, a * static_cast<float>(argb & 255u) / 255.0f };
}

inline unsigned int argbOf(const Dot& dot)
{
    const auto part = [](float value) { return static_cast<unsigned int>((std::max)(0.0f, (std::min)(1.0f, value)) * 255.0f + 0.5f); };
    const float by = dot.a > 0.0f ? 1.0f / dot.a : 0.0f;
    return part(dot.a) << 24 | part(dot.r * by) << 16 | part(dot.g * by) << 8 | part(dot.b * by);
}

// How far two of them are from each other for the eye: light first, then what can be seen of it.
inline float apart(const Dot& one, const Dot& two)
{
    const float r = one.r - two.r, g = one.g - two.g, b = one.b - two.b;
    return 48.0f * std::fabs(0.299f * r + 0.587f * g + 0.114f * b) + 7.0f * std::fabs(-0.169f * r - 0.331f * g + 0.5f * b) + 6.0f * std::fabs(0.5f * r - 0.419f * g - 0.081f * b)
         + 40.0f * std::fabs(one.a - two.a);
}
inline bool alike(const Dot& one, const Dot& two) { return apart(one, two) < 0.61f; }

inline Dot mixed(const Dot& one, const Dot& two, float share)
{
    return { one.a + (two.a - one.a) * share, one.r + (two.r - one.r) * share, one.g + (two.g - one.g) * share, one.b + (two.b - one.b) * share };
}

// `dots`: ARGB, line by line. The answer has four times as many to each side.
inline std::vector<unsigned int> larger(const std::vector<unsigned int>& dots, int width, int height)
{
    std::vector<Dot> from(dots.size());
    std::transform(dots.begin(), dots.end(), from.begin(), dotOf);
    std::vector<unsigned int> to(dots.size() * kTimes * kTimes);
    const Dot none = { 0.0f, 0.0f, 0.0f, 0.0f };
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
        {
            const Dot middle = from[y * width + x];
            Dot block[kTimes][kTimes];
            for (auto& line : block)
                for (Dot& one : line)
                    one = middle;
            // Each corner by itself, as if it were the lower right one: `turn` quarters are turned.
            for (int turn = 0; turn < 4; ++turn)
            {
                const auto at = [&](int right, int down) -> const Dot& {
                    for (int i = 0; i < turn; ++i)
                    {
                        const int was = right;
                        right = -down;
                        down = was;
                    }
                    const int column = x + right, line = y + down;
                    return column < 0 || line < 0 || column >= width || line >= height ? none : from[line * width + column];
                };
                const auto dot = [&](int right, int down) -> Dot& {       // of the block
                    for (int i = 0; i < turn; ++i)
                    {
                        const int was = right;
                        right = kTimes - 1 - down;
                        down = was;
                    }
                    return block[down][right];
                };
                const Dot &e = at(0, 0), &f = at(1, 0), &h = at(0, 1), &i = at(1, 1), &b = at(0, -1), &c = at(1, -1), &d = at(-1, 0), &g = at(-1, 1), &f4 = at(2, 0), &i4 = at(2, 1),
                          &h5 = at(0, 2), &i5 = at(1, 2);
                if (apart(e, f) == 0.0f || apart(e, h) == 0.0f)
                    continue;
                // Whether the edge goes from the lower left to the upper right through this corner, or the other way.
                const float across = apart(e, c) + apart(e, g) + apart(i, h5) + apart(i, f4) + 4.0f * apart(h, f);
                const float along = apart(h, d) + apart(h, i5) + apart(f, i4) + apart(f, b) + 4.0f * apart(e, i);
                if (across > along)
                    continue;
                const Dot beyond = apart(e, f) <= apart(e, h) ? f : h;
                const auto lay = [&](int right, int down, float share) { Dot& one = dot(right, down); one = mixed(one, beyond, share); };
                const bool certain = across < along
                    && ((!alike(f, b) && !alike(h, d)) || (alike(e, i) && !alike(f, i4) && !alike(h, i5)) || alike(e, g) || alike(e, c));
                if (!certain)
                {
                    lay(3, 3, 0.5f);
                    continue;
                }
                const float flat = apart(f, g), steep = apart(h, c);
                const bool left = 2.0f * flat <= steep && apart(e, g) > 0.0f && apart(d, g) > 0.0f, up = flat >= 2.0f * steep && apart(e, c) > 0.0f && apart(b, c) > 0.0f;
                lay(3, 3, 1.0f);
                if (left && up)
                {
                    lay(2, 3, 1.0f); lay(3, 2, 1.0f);
                    lay(1, 3, 0.75f); lay(3, 1, 0.75f);
                    lay(0, 3, 0.25f); lay(3, 0, 0.25f); lay(2, 2, 0.25f);
                }
                else if (left)
                {
                    lay(2, 3, 1.0f);
                    lay(1, 3, 0.75f); lay(3, 2, 0.75f);
                    lay(0, 3, 0.25f); lay(2, 2, 0.25f);
                }
                else if (up)
                {
                    lay(3, 2, 1.0f);
                    lay(3, 1, 0.75f); lay(2, 3, 0.75f);
                    lay(3, 0, 0.25f); lay(2, 2, 0.25f);
                }
                else
                {
                    lay(2, 3, 0.5f); lay(3, 2, 0.5f);
                }
            }
            for (int down = 0; down < kTimes; ++down)
                for (int right = 0; right < kTimes; ++right)
                    to[static_cast<size_t>(y * kTimes + down) * width * kTimes + x * kTimes + right] = argbOf(block[down][right]);
        }
    return to;
}

// Whether it is one of those that this is for: an icon of the map, by its place among the pictures of a HUD ("ingame/vehicles/icons/minimap/mini_tank").
inline bool isMapIcon(const std::string& path)
{
    return path.find("/icons/minimap/") != std::string::npos || path.find("/minimap/icons/") != std::string::npos;
}

bool on();
void turn(bool on);

} // namespace sharpicons
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOMMISC_MENUREND_SHARPICONS_H
