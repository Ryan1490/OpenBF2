// The icons of the map made larger, GeomMisc/MenuRend/SharpIcons.h. No engine. With a file of raw ARGB dots, its width and its height it writes the larger one beside it.
#include <string>
#include "../BF2/GeomMisc/MenuRend/SharpIcons.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <vector>

using namespace dice::hfe::geom::sharpicons;

namespace {
int s_failed = 0;
void check(bool right, const char* what)
{
    if (right)
        return;
    ++s_failed;
    std::printf("FAILED: %s\n", what);
}
}

int main(int count, char** words)
{
    if (count == 5)
    {
        const int width = std::atoi(words[3]), height = std::atoi(words[4]);
        std::vector<unsigned int> dots(static_cast<size_t>(width) * height);
        std::ifstream(words[1], std::ios::binary).read(reinterpret_cast<char*>(dots.data()), dots.size() * 4);
        const std::vector<unsigned int> made = larger(dots, width, height);
        std::ofstream(words[2], std::ios::binary).write(reinterpret_cast<const char*>(made.data()), made.size() * 4);
        return 0;
    }
    const unsigned int kWhite = 0xFFFFFFFFu, kClear = 0x00000000u;
    const std::vector<unsigned int> plain(64, 0xFF3060C0u);
    bool same = true;
    for (int y = 8; y < 24; ++y)
        for (int x = 8; x < 24; ++x)
            same = same && larger(plain, 8, 8)[y * 32 + x] == 0xFF3060C0u;
    check(same, "one colour stays that colour");

    // A slope of 45 degrees: along its edge the larger one has no steps of four any more.
    std::vector<unsigned int> slope(256, kClear);
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 16; ++x)
            if (x >= y)
                slope[y * 16 + x] = kWhite;
    const std::vector<unsigned int> made = larger(slope, 16, 16);
    int longest = 0;
    for (int y = 16; y < 47; ++y)
    {
        int first = 0, next = 0;
        while (made[y * 64 + first] >> 24 < 128) ++first;
        while (made[(y + 1) * 64 + next] >> 24 < 128) ++next;
        longest = std::abs(next - first) > longest ? std::abs(next - first) : longest;
    }
    check(longest <= 2, "a slope is a slope");
    bool white = true, none = true;
    for (const unsigned int one : made)
    {
        white = white && ((one >> 24) == 0 || (one & 0xFFFFFFu) == 0xFFFFFFu);
        none = none && (one >> 24 || !(one & 0xFFFFFFu));
    }
    check(white && none, "its edge is white and half seen, not grey");

    std::vector<unsigned int> straight(256, kClear);
    for (int y = 0; y < 16; ++y)
        for (int x = 8; x < 16; ++x)
            straight[y * 16 + x] = kWhite;
    const std::vector<unsigned int> wall = larger(straight, 16, 16);
    bool upright = true;
    for (int y = 8; y < 56; ++y)
        upright = upright && wall[y * 64 + 31] == kClear && wall[y * 64 + 32] == kWhite;
    check(upright, "a straight edge stays where it was");

    std::vector<unsigned int> turned(256);
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 16; ++x)
            turned[x * 16 + 15 - y] = slope[y * 16 + x];
    const std::vector<unsigned int> other = larger(turned, 16, 16);
    bool even = true;
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x)
            even = even && other[x * 64 + 63 - y] == made[y * 64 + x];
    check(even, "all four corners alike");
    check(isMapIcon("menu/hud/texture/ingame/vehicles/icons/minimap/mini_tank") && isMapIcon("menu/hud/texture/ingame/minimap/icons/ordermove")
              && !isMapIcon("menu/hud/texture/ingame/minimap/map_mask") && !isMapIcon("fonts/hudfontlocalbold_9"), "the icons of the map, and nothing else");

    std::printf(s_failed ? "%d failed\n" : "sharp icons: all right\n", s_failed);
    return s_failed != 0;
}
