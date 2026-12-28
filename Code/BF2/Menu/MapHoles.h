// [CHOSEN, not recovered] docs/command-assets.md, "How it looks". Where the enemy blinds somebody's side, on the map of the original game: whatever draws there,
// nothing of it is seen. It comes in its place and goes in a moment, and glides along with a craft that follows a squad. No engine in it: Code/Tests/map_holes.cpp.
#ifndef MENU_MAPHOLES_H
#define MENU_MAPHOLES_H

#include <algorithm>
#include <cmath>
#include <vector>

namespace dice {
namespace hfe {
namespace holes {

const double kComes = 0.6, kGoes = 0.45, kFollows = 0.2;        // seconds

struct Told { int id; double x, z, radius; int left; };         // as the server says it; left: seconds

struct Hole
{
    int    id = 0;
    double x = 0.0, z = 0.0, radius = 0.0;
    double alpha = 0.0;
    int    left = 0;
    bool   there = true;
};

// Once a picture; seconds: since the last one.
inline void look(std::vector<Hole>& all, const std::vector<Told>& told, double seconds)
{
    seconds = (std::max)(0.0, seconds);
    const double part = 1.0 - std::exp(-seconds / kFollows);
    for (Hole& one : all)
        one.there = false;
    for (const Told& is : told)
    {
        std::vector<Hole>::iterator at = std::find_if(all.begin(), all.end(), [&is](const Hole& one) { return one.id == is.id; });
        if (at == all.end())
        {
            Hole fresh;
            fresh.id = is.id;
            fresh.x = is.x;
            fresh.z = is.z;
            fresh.radius = is.radius;
            at = all.insert(all.end(), fresh);
        }
        at->there = true;
        at->left = is.left;
        at->x += (is.x - at->x) * part;
        at->z += (is.z - at->z) * part;
        at->radius += (is.radius - at->radius) * part;
    }
    for (Hole& one : all)
        one.alpha = (std::max)(0.0, (std::min)(1.0, one.alpha + (one.there ? seconds / kComes : -seconds / kGoes)));
    all.erase(std::remove_if(all.begin(), all.end(), [](const Hole& one) { return !one.there && one.alpha <= 0.0; }), all.end());
}

// Whether nothing is seen of what stands there.
inline bool hides(const std::vector<Hole>& all, double x, double z)
{
    return std::any_of(all.begin(), all.end(), [x, z](const Hole& one) { return one.alpha > 0.5 && std::hypot(x - one.x, z - one.z) < one.radius; });
}

struct Box { double x, y, wide, high; };

enum Part { Ground, Streak };

// The circle in rows, and short lines in it that jump fourteen times a second: put(left, top, wide, high, part, light), all on the map.
template<class Put> void rows(double x, double y, double reach, const Box& map, double time, const Put& put)
{
    const auto row = [&](double top, double high, double from, double to, Part part, float light) {
        const double off = top + 0.5 * high - y, half = off * off < reach * reach ? std::sqrt(reach * reach - off * off) : 0.0;
        const double left = (std::max)((std::max)(x + from * half, x - half), map.x), right = (std::min)((std::min)(x + to * half, x + half), map.x + map.wide);
        if (half > 0.0 && right > left)
            put(left, top, right - left, high, part, light);
    };
    const double top = (std::max)(y - reach, map.y), bottom = (std::min)(y + reach, map.y + map.high), step = (std::max)(1.0, reach / 90.0);
    for (double at = top; at < bottom; at += step)
        row(at, (std::min)(step, bottom - at), -1.0, 1.0, Ground, 1.0f);
    unsigned int lot = static_cast<unsigned int>(static_cast<long long>(time * 14.0)) * 2654435761u + 12345u;
    const auto next = [&lot]() { lot = lot * 1664525u + 1013904223u; return static_cast<double>((lot >> 8) & 0xFFFFu) / 65535.0; };
    const int lines = (std::max)(10, (std::min)(150, static_cast<int>(1.9 * reach)));
    for (int i = 0; i < lines; ++i)
    {
        const double at = y + (2.0 * next() - 1.0) * (reach - 1.0), from = 2.0 * next() - 1.0, wide = (std::min)(1.6, (2.0 + 16.0 * next() * next()) / reach), light = next();
        if (at >= map.y && at + 0.8 <= map.y + map.high)
            row(at, 0.8, from, from + wide, Streak, static_cast<float>(0.16 + 0.55 * light * light));
    }
}

// Its edge in short pieces: put(x, y, wide, angle), each around its own middle and turned by that angle.
template<class Put> void ring(double x, double y, double reach, const Box& map, const Put& put)
{
    const int pieces = (std::max)(24, (std::min)(140, static_cast<int>(1.4 * reach)));
    const double part = 6.283185307179586 / pieces;
    for (int i = 0; i < pieces; ++i)
    {
        const double angle = part * i, at = x + reach * std::cos(angle), down = y + reach * std::sin(angle);
        if (at >= map.x && at <= map.x + map.wide && down >= map.y && down <= map.y + map.high)
            put(at, down, reach * part * 1.08, angle + 1.5707963267948966);
    }
}

} // namespace holes
} // namespace hfe
} // namespace dice

#endif
