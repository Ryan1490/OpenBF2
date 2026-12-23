// [CHOSEN, not recovered] See MapHatching.h.

#include "MapHatching.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace dice {
namespace hfe {
namespace mapinfo {

namespace {

double toSegment(double x, double z, const Place& a, const Place& b)
{
    const double dx = b.x - a.x, dz = b.z - a.z, length = dx * dx + dz * dz;
    const double at = length > 0.0 ? (std::min)(1.0, (std::max)(0.0, ((x - a.x) * dx + (z - a.z) * dz) / length)) : 0.0;
    return std::sqrt((x - a.x - at * dx) * (x - a.x - at * dx) + (z - a.z - at * dz) * (z - a.z - at * dz));
}

// Positive outside of the corners, negative inside.
double toArea(double x, double z, const std::vector<Place>& corners)
{
    double nearest = 1e30;
    bool inside = false;
    for (std::size_t i = 0, k = corners.size() - 1; i < corners.size(); k = i++)
    {
        const Place& a = corners[i];
        const Place& b = corners[k];
        nearest = (std::min)(nearest, toSegment(x, z, a, b));
        if ((a.z > z) != (b.z > z) && x < (b.x - a.x) * (z - a.z) / (b.z - a.z) + a.x)
            inside = !inside;
    }
    return inside ? -nearest : nearest;
}

double within(double value) { return (std::min)(1.0, (std::max)(0.0, value)); }

struct Colour
{
    double red, green, blue, cover;

    void lay(double r, double g, double b, double c)        // over what is there
    {
        const double all = c + cover * (1.0 - c);
        if (all <= 0.0)
            return;
        red = (r * c + red * cover * (1.0 - c)) / all;
        green = (g * c + green * cover * (1.0 - c)) / all;
        blue = (b * c + blue * cover * (1.0 - c)) / all;
        cover = all;
    }
};

} // anonymous namespace

int squareOf(const std::string& path, const std::string& card, Plan& plan)
{
    int east = 0, south = 0;
    if (path == card + ".tga")
        return 1024;
    if (path.compare(0, card.size(), card) != 0 || std::sscanf(path.c_str() + card.size(), ".%d.%d.tga", &east, &south) != 2)
        return 0;
    plan.middle.x += east * plan.side;
    plan.middle.z -= south * plan.side;
    return 512;
}

std::string hatchingOf(const Plan& plan, const std::vector<Leg>& legs, int pixels, bool stripes)
{
    const bool area = plan.area.size() > 2;
    if (pixels < 16 || pixels > 4096 || plan.side <= 0.0 || (!area && legs.empty()))
        return std::string();
    const double step = plan.side / pixels, west = plan.middle.x - plan.side / 2.0, north = plan.middle.z + plan.side / 2.0;

    // The distance changes evenly: every fourth point is enough, those between follow.
    const int kEach = 4, across = pixels / kEach + 2;
    std::vector<double> coarse(area ? static_cast<std::size_t>(across) * across : 0);
    for (int y = 0; area && y < across; ++y)
        for (int x = 0; x < across; ++x)
            coarse[static_cast<std::size_t>(y) * across + x] = toArea(west + x * kEach * step, north - y * kEach * step, plan.area) / step;

    std::string file(18 + static_cast<std::size_t>(pixels) * pixels * 4, '\0');
    file[2] = 2;                            // plain colours
    file[12] = file[14] = static_cast<char>(pixels & 255);
    file[13] = file[15] = static_cast<char>(pixels >> 8);
    file[16] = 32;
    file[17] = 0x28;                        // 8 bits of cover, the first line is the upper one
    const double unit = pixels / 1024.0;
    for (int y = 0; y < pixels; ++y)
        for (int x = 0; x < pixels; ++x)
        {
            Colour colour = { 0.0, 0.0, 0.0, 0.0 };
            if (area)
            {
                const double* const at = &coarse[static_cast<std::size_t>(y / kEach) * across + x / kEach];
                const double fx = (x % kEach) / static_cast<double>(kEach), fy = (y % kEach) / static_cast<double>(kEach);
                const double distance = ((at[0] * (1 - fx) + at[1] * fx) * (1 - fy) + (at[across] * (1 - fx) + at[across + 1] * fx) * fy) / unit;
                const double outside = within(distance + 0.5), red = std::exp(-(std::max)(0.0, distance) / 150.0);
                if (outside > 0.0 && !stripes)
                    colour.lay(0.016, 0.024, 0.036, 0.64 * outside);
                else if (outside > 0.0)
                {
                    colour.lay(0.02, 0.03, 0.05, 0.50 * outside);
                    // 34 stripes on each side of the square, so that they go on in the one beside it
                    const double period = 1024.0 * 0.70710678 / 34.0, across45 = std::fmod((x - y) / unit * 0.70710678 + 8192.0 * period, period);
                    const double stripe = within(5.0 - std::fabs(across45 - period / 2.0) + 0.5);
                    colour.lay(0.44 + 0.38 * red, 0.45 - 0.35 * red, 0.45 - 0.35 * red, stripe * outside * (0.42 + 0.40 * red));
                }
                if (stripes)
                    colour.lay(0.88, 0.16, 0.14, 0.9 * within(2.0 - std::fabs(distance)));
                else
                    colour.lay(1.0, 0.54, 0.50, 0.9 * within(1.6 - std::fabs(distance)));
            }
            const double east = west + x * step, up = north - y * step;
            for (std::size_t i = 0; i < legs.size(); ++i)
            {
                const double distance = toSegment(east, up, legs[i].from, legs[i].to) / step / unit;
                if (distance > 5.0)
                    continue;
                colour.lay(0.0, 0.0, 0.0, 0.55 * within(4.5 - distance));
                const int team = legs[i].team;
                colour.lay(team == 2 ? 0.35 : 1.0, team == 1 ? 0.42 : team == 2 ? 0.66 : 1.0, team == 1 ? 0.37 : 1.0, 0.95 * within(2.8 - distance));
            }
            char* const out = &file[18 + (static_cast<std::size_t>(y) * pixels + x) * 4];
            out[0] = static_cast<char>(static_cast<int>(colour.blue * 255.0 + 0.5));
            out[1] = static_cast<char>(static_cast<int>(colour.green * 255.0 + 0.5));
            out[2] = static_cast<char>(static_cast<int>(colour.red * 255.0 + 0.5));
            out[3] = static_cast<char>(static_cast<int>(colour.cover * 255.0 + 0.5));
        }
    return file;
}

} // namespace mapinfo
} // namespace hfe
} // namespace dice
