// The minimap that the game makes itself (Game/MinimapFile.h): squares of the world, and the .dds they become.
// cl /std:c++14 /EHsc minimap_file.cpp ..\BF2\Game\MinimapFile.cpp && minimap_file
#include "../BF2/Game/MinimapFile.h"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <thread>
#include <utility>

using namespace dice::hfe::minimap;

static int s_failed = 0;
static void check(bool good, const char* what)
{
    if (!good)
    {
        ++s_failed;
        std::printf("FAILED: %s\n", what);
    }
}

static unsigned word(const unsigned char* at) { return at[0] | at[1] << 8 | at[2] << 16 | static_cast<unsigned>(at[3]) << 24; }

// As a graphics card reads a block.
static void read(const unsigned char* block, unsigned* points)
{
    const unsigned ends[2] = { block[0] | static_cast<unsigned>(block[1]) << 8, block[2] | static_cast<unsigned>(block[3]) << 8 };
    int c[4][3];
    for (int i = 0; i < 2; ++i)
    {
        const int r = ends[i] >> 11, g = ends[i] >> 5 & 63, b = ends[i] & 31;
        c[i][0] = r << 3 | r >> 2;
        c[i][1] = g << 2 | g >> 4;
        c[i][2] = b << 3 | b >> 2;
    }
    for (int k = 0; k < 3; ++k)
    {
        c[2][k] = ends[0] > ends[1] ? (2 * c[0][k] + c[1][k]) / 3 : (c[0][k] + c[1][k]) / 2;
        c[3][k] = ends[0] > ends[1] ? (c[0][k] + 2 * c[1][k]) / 3 : 0;
    }
    const unsigned places = word(block + 4);
    for (int i = 0; i < 16; ++i)
    {
        const int* const one = c[places >> (2 * i) & 3];
        points[i] = one[0] << 16 | one[1] << 8 | one[2];
    }
}

static int apart(unsigned a, unsigned b)
{
    int most = 0;
    for (int shift = 0; shift < 24; shift += 8)
    {
        const int d = std::abs(static_cast<int>(a >> shift & 255) - static_cast<int>(b >> shift & 255));
        most = d > most ? d : most;
    }
    return most;
}

int main()
{
    check(planFor(2048.0f, 1440).side == 4096 && planFor(2048.0f, 1440).tile == 1024 && planFor(2048.0f, 1440).count() == 16, "2 km, 1440 lines");
    check(planFor(4096.0f, 1080).side == 8192 && planFor(8192.0f, 720).count() == 256, "4 km and more");
    check(planFor(512.0f, 1080).side == 2048 && planFor(1024.0f, 1080).side == 4096, "small levels");
    check(planFor(2048.0f, 480).tile == 0 && planFor(2048.0f, 480).count() == 0, "a window that is too small");

    const Plan plan = planFor(2048.0f, 1440);
    std::set<std::pair<int, int> > seen;
    Square before = squareOf(plan, 0);
    check(before.x == -768.0f && before.z == 768.0f && before.edge == 512.0f, "the first is in the north west");
    bool beside = true;
    for (int i = 0; i < plan.count(); ++i)
    {
        const Square now = squareOf(plan, i);
        seen.insert(std::make_pair(now.column, now.row));
        beside = beside && std::fabs(now.x - before.x) + std::fabs(now.z - before.z) <= 512.0f;
        before = now;
    }
    check(seen.size() == 16 && beside, "each square once, and beside the last");

    // A hill was drawn larger than the valley around it: a line across both is straight again, and nothing else moves. Its slopes
    // are even from one place to the next, as the function takes them to be.
    {
        const int side = 64, across = 9;
        const auto shareAt = [](float x, float y) { return x > 40.0f || y > 40.0f ? 0.9f : 0.9f + 0.05f * (1.0f - x / 40.0f) * (1.0f - y / 40.0f); };
        std::vector<float> shares;
        for (int row = 0; row < across; ++row)
            for (int column = 0; column < across; ++column)
                shares.push_back(shareAt(column * 8.0f, row * 8.0f));
        std::vector<unsigned> drawn(side * side, 0u);
        // As the card draws it: the point of the ground at x is found at middle + (x - middle) * share.
        for (int y = 0; y < side; ++y)
            for (int step = 0; step < side * 16; ++step)
            {
                const float x = 12.5f, down = step / 16.0f, share = shareAt(x, down);
                const int px = static_cast<int>(32.0f + (x - 32.0f) * share), py = static_cast<int>(32.0f + (down - 32.0f) * share);
                drawn[py * side + px - 1] = drawn[py * side + px] = drawn[py * side + px + 1] = 0xFFFFFFu;
            }
        const std::vector<unsigned> now = straightened(drawn, side, shares, across);
        bool straight = true;
        for (int y = 2; y < side - 2; ++y)
        {
            float sum = 0.0f, all = 0.0f;
            for (int x = 0; x < side; ++x)
            {
                sum += (x + 0.5f) * (now[y * side + x] & 255u);
                all += static_cast<float>(now[y * side + x] & 255u);
            }
            straight = straight && all > 0.0f && std::fabs(sum / all - 12.5f) <= 0.6f;
        }
        check(straight, "a line over a hill is straight again");
        const std::vector<unsigned> plain(side * side, 0x4A6B2Du);
        check(straightened(plain, side, shares, across) == plain, "one colour stays that colour");
        const std::vector<float> flat(across * across, 1.0f);
        check(straightened(drawn, side, flat, across) == drawn, "flat ground stays where it is");
    }

    unsigned points[16], back[16];
    unsigned char block[8];
    for (const unsigned colour : { 0x000000u, 0xFFFFFFu, 0x4A6B2Du, 0x123456u })
    {
        for (unsigned& one : points)
            one = colour;
        compress(points, block);
        read(block, back);
        bool same = true;
        for (int i = 0; i < 16; ++i)
            same = same && apart(back[i], colour) <= 5;
        check(same, "one colour");
    }
    for (int i = 0; i < 16; ++i)
        points[i] = i % 4 < 2 ? 0xE0D0A0u : 0x203040u;
    compress(points, block);
    read(block, back);
    bool same = true;
    for (int i = 0; i < 16; ++i)
        same = same && apart(back[i], points[i]) <= 8;
    check(same, "two colours, an edge between them");
    for (int i = 0; i < 16; ++i)
        points[i] = static_cast<unsigned>(200 - i * 10) << 16 | static_cast<unsigned>(40 + i * 8) << 8 | 90u;    // one falls, one climbs
    compress(points, block);
    read(block, back);
    same = true;
    for (int i = 0; i < 16; ++i)
        same = same && apart(back[i], points[i]) <= 30;
    check(same, "colours that change against each other");

    // A small one, whole: a different colour for each square.
    Plan small;
    small.world = 512.0f;
    small.side = 64;
    small.tile = 16;
    File file(small);
    for (int i = 0; i < small.count(); ++i)
    {
        const Square at = squareOf(small, i);
        file.put(i, std::vector<unsigned>(256, static_cast<unsigned>(at.column * 60 + 20) << 16 | static_cast<unsigned>(at.row * 60 + 20) << 8));
    }
    const std::vector<unsigned char>& bytes = file.finish();
    std::size_t size = 128;
    for (int side = 64; side > 0; side /= 2)
        size += (side / 4 > 1 ? side / 4 : 1) * (side / 4 > 1 ? side / 4 : 1) * 8;
    check(bytes.size() == size && !std::memcmp(&bytes[0], "DDS ", 4) && !std::memcmp(&bytes[84], "DXT1", 4), "the file and its size");
    check(word(&bytes[12]) == 64 && word(&bytes[16]) == 64 && word(&bytes[28]) == 7 && word(&bytes[4]) == 124 && word(&bytes[76]) == 32, "its header");
    std::size_t at = 128;
    bool right = true;
    for (int side = 64; side >= 16; at += static_cast<std::size_t>(side / 4) * (side / 4) * 8, side /= 2)
        for (int row = 0; row < 4; ++row)
            for (int column = 0; column < 4; ++column)
            {
                const int each = side / 16;             // blocks to a square
                read(&bytes[at + (row * each * (side / 4) + column * each) * 8], back);
                right = right && apart(back[5], static_cast<unsigned>(column * 60 + 20) << 16 | static_cast<unsigned>(row * 60 + 20) << 8) <= 8;
            }
    check(right, "every square in its place, in the first three sizes");
    read(&bytes[bytes.size() - 8], back);
    check(apart(back[0], 0x6E6E00u) <= 8, "the last point is the mean of all");
    check(file.blackShare() == 0.0, "nothing is missing");
    file.put(0, std::vector<unsigned>(256, 0u));
    check(file.blackShare() > 0.05 && file.blackShare() < 0.07, "what is missing is noticed");
    file.put(0, std::vector<unsigned>(5, 0u));

    // The outermost points of a level are seen half beside it, in whatever colour is there: they get the one of the ground next to
    // them. The points between two squares stay.
    {
        const unsigned ground = 0x808080u, beside = 0x00FF00u;
        File edged(small);
        for (int i = 0; i < small.count(); ++i)
        {
            std::vector<unsigned> picture(256, ground);
            for (int k = 0; k < 16; ++k)
                picture[k] = picture[240 + k] = picture[16 * k] = picture[16 * k + 15] = beside;
            edged.put(i, picture);
        }
        const std::vector<unsigned char>& all = edged.finish();
        const auto at = [&all](int x, int y)
        {
            unsigned block[16];
            read(&all[128 + (y / 4 * 16 + x / 4) * 8], block);
            return block[y % 4 * 4 + x % 4];
        };
        bool plain = true;
        for (int k = 0; k < 64; ++k)
            if (k % 16 > 1 && k % 16 < 14)
                for (const unsigned one : { at(k, 0), at(k, 63), at(0, k), at(63, k) })
                    plain = plain && apart(one, ground) <= 8;
        plain = plain && apart(at(0, 0), ground) <= 8 && apart(at(63, 63), ground) <= 8;
        const bool kept = apart(at(15, 24), beside) <= 8 && apart(at(24, 16), beside) <= 8 && apart(at(24, 24), ground) <= 8;
        check(plain, "the edge of the level has the colour of its ground");
        check(kept, "the points between two squares stay");
    }

    // As the game puts them there: several squares at once, in any order, and the same file.
    {
        const Plan big = planFor(2048.0f, 512);
        const auto pictureOf = [&big](int number)
        {
            std::vector<unsigned> picture(static_cast<std::size_t>(big.tile) * big.tile);
            for (std::size_t i = 0; i < picture.size(); ++i)
                picture[i] = i % 97 ? static_cast<unsigned>((i * 2654435761u) ^ (number * 40503u)) & 0xFFFFFFu : 0u;
            return picture;
        };
        File alone(big), together(big);
        for (int i = 0; i < big.count(); ++i)
            alone.put(i, pictureOf(i));
        std::atomic<int> next(0);
        std::vector<std::thread> threads;
        for (int t = 0; t < 4; ++t)
            threads.emplace_back([&]
            {
                for (int i = next++; i < big.count(); i = next++)
                    together.put(big.count() - 1 - i, pictureOf(big.count() - 1 - i));
            });
        for (std::thread& one : threads)
            one.join();
        check(alone.blackShare() > 0.0 && alone.blackShare() == together.blackShare(), "four threads: what is missing");
        check(alone.finish() == together.finish(), "four threads: the same file");
    }

    if (s_failed)
        return 1;
    std::printf("minimap file: all checks passed\n");
    return 0;
}
