// [CHOSEN, not recovered] docs/weather.md. A block of colours made darker without unpacking it shows what the same block shows when it is
// unpacked first, and how bright a picture or a puff is comes out as from its texels: BF2/Geom/Weather/DimTexels.h against a decoder that does
// nothing clever.
#include "../BF2/Geom/Weather/DimTexels.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>

using namespace dice::hfe::geom::weatherfx;

namespace {

struct Texel { float c[3]; bool clear; };

Texel choose(const unsigned char* block, bool ordered, int i)
{
    const unsigned pair[2] = { unsigned(block[0] | block[1] << 8), unsigned(block[2] | block[3] << 8) };
    float c[2][3];
    for (int k = 0; k < 2; ++k)
    {
        c[k][0] = (pair[k] >> 11) / 31.0f;
        c[k][1] = ((pair[k] >> 5) & 63) / 63.0f;
        c[k][2] = (pair[k] & 31) / 31.0f;
    }
    const int which = (block[4 + i / 4] >> (2 * (i % 4))) & 3;
    const bool four = !ordered || pair[0] > pair[1];
    Texel texel = {};
    texel.clear = !four && which == 3;
    for (int k = 0; k < 3; ++k)
        texel.c[k] = which == 0 ? c[0][k] : which == 1 ? c[1][k] : four ? (which == 2 ? (2 * c[0][k] + c[1][k]) / 3 : (c[0][k] + 2 * c[1][k]) / 3)
                   : which == 2 ? (c[0][k] + c[1][k]) / 2 : 0.0f;
    return texel;
}

// How much is seen of a texel: the eight bytes before the colours in DXT3 and DXT5.
float alphaOf(int kind, const unsigned char* block, int i)
{
    if (kind == 3)
        return (block[i / 2] >> 4 * (i % 2) & 15) / 15.0f;
    int code = 0;
    for (int bit = 0; bit < 3; ++bit)
        code |= (block[2 + (3 * i + bit) / 8] >> (3 * i + bit) % 8 & 1) << bit;
    const float a = block[0] / 255.0f, b = block[1] / 255.0f;
    if (code < 2)
        return code ? b : a;
    if (block[0] > block[1])
        return ((8 - code) * a + (code - 1) * b) / 7;
    return code == 6 ? 0.0f : code == 7 ? 1.0f : ((6 - code) * a + (code - 1) * b) / 5;
}

// The lower end of a puff of snow: as bright as a whole as with the white that is cut off, and no change where nothing is.
int puffs(std::mt19937& random)
{
    std::uniform_real_distribution<float> share(0.0f, 1.0f);
    int failed = 0;
    for (int i = 0; i < 20000; ++i)
    {
        const float strength = 6.0f * share(random), high = 0.2f + 0.8f * share(random), low = high * share(random);
        const float lower = lowerEnd(strength, high, low);
        double seen = 0.0;
        for (int k = 0; k < 500; ++k)
            seen += std::min(strength * (low + (high - low) * (k + 0.5f) / 500.0f), 1.0f) / 500.0;
        const double now = 0.5 * std::min(strength * high, 1.0f) * (1.0 + lower / high);
        const bool cut = strength * high > 1.0f;
        if (std::fabs(seen - now) > 0.002 || lower < low - 0.0001f || lower > high + 0.0001f || (!cut && lower != low))
            ++failed;
        const float black = lowerEnd(strength, high, 0.0f), under = lowerEnd(strength, high, -low);        // black is as dark as it gets
        failed += cut ? under != black || under < 0.0f : under != -low;
    }
    if (failed)
        std::printf("puffs of snow: %d of 20000 have another brightness\n", failed);
    return failed ? 1 : 0;
}

int bright(std::mt19937& random)
{
    int failed = 0;
    for (int run = 0; run < 100000; ++run)
    {
        const int kind = run % 3 == 0 ? 1 : run % 3 == 1 ? 3 : 5;
        unsigned char block[16];
        for (unsigned char& byte : block)
            byte = static_cast<unsigned char>(random());
        const unsigned char* const colours = kind == 1 ? block : block + 8;
        float light = 0.0f, weight = 0.0f;
        for (int i = 0; i < 16; ++i)
        {
            const Texel texel = choose(colours, kind == 1, i);
            const float alpha = kind == 1 ? (texel.clear ? 0.0f : 1.0f) : alphaOf(kind, block, i);
            light += alpha * (0.299f * texel.c[0] + 0.587f * texel.c[1] + 0.114f * texel.c[2]);
            weight += alpha;
        }
        Seen seen = { 0.0f, 0.0f };
        seeBlock(kind, block, seen);
        failed += std::fabs(seen.light - light) > 1e-3f || std::fabs(seen.weight - weight) > 1e-3f;
    }
    Seen seen = { 0.0f, 0.0f };
    const unsigned char white[4] = { 255, 255, 255, 51 }, red[4] = { 0, 0, 255, 0 };
    seePlain(white, seen);
    seePlain(red, seen);                                         // nothing of it is seen
    failed += std::fabs(seen.light - 0.2f) > 1e-4f || std::fabs(seen.weight - 0.2f) > 1e-4f;
    return failed;
}

} // namespace

int main()
{
    std::mt19937 random(14);
    int failed = 0, turned = 0, equal = 0, three = 0;
    for (int run = 0; run < 400000; ++run)
    {
        unsigned char block[8], dimmed[8], same[8];
        for (unsigned char& byte : block)
            byte = static_cast<unsigned char>(random());
        if (run % 5 == 0)                                        // two colours that are close, as most blocks have them
            block[2] = block[0] ^ (random() & 3), block[3] = block[1];
        const bool ordered = run % 2 == 0;
        const Dimming how = { (random() % 101) / 100.0f, (random() % 101) / 100.0f }, none = { 0.0f, 1.0f };
        dimBlock(how, ordered, block, dimmed);
        dimBlock(none, ordered, block, same);
        const unsigned a = dimmed[0] | dimmed[1] << 8, b = dimmed[2] | dimmed[3] << 8;
        turned += ordered && std::memcmp(dimmed + 4, block + 4, 4) != 0;
        equal += a == b;
        for (int i = 0; i < 16; ++i)
        {
            Texel was = choose(block, ordered, i);
            const Texel is = choose(dimmed, ordered, i), kept = choose(same, ordered, i);
            three += was.clear;
            for (int k = 0; k < 3; ++k)
                failed += std::fabs(kept.c[k] - was.c[k]) > 1e-6f;
            dimColour(how, was.c[0], was.c[1], was.c[2]);
            failed += was.clear != is.clear;
            for (int k = 0; k < 3; ++k)
                failed += std::fabs(is.c[k] - was.c[k]) > (k == 1 ? 0.5f / 63 : 0.5f / 31) + 1e-4f;
        }
    }
    const unsigned char blue[4] = { 200, 100, 0, 77 };
    unsigned char out[4];
    const Dimming half = { 0.0f, 0.5f };
    dimPlain(half, blue, out);
    failed += out[0] != 100 || out[1] != 50 || out[2] != 0 || out[3] != 77;
    failed += turned == 0 || equal == 0 || three == 0;           // each of the cases has been there
    failed += bright(random);
    failed += puffs(random);
    std::printf("weather mirrors: %s, %d blocks changed the order of their colours, %d have one colour left\n", failed ? "FAILED" : "all passed", turned, equal);
    return failed ? 1 : 0;
}
