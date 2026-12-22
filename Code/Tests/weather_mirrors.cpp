// [CHOSEN, not recovered] docs/weather.md. A block of colours made darker without unpacking it shows what the same block shows when it is
// unpacked first: BF2/Geom/Weather/DimTexels.h against a decoder that does nothing clever.
#include "../BF2/Geom/Weather/DimTexels.h"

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
    std::printf("weather mirrors: %s, %d blocks changed the order of their colours, %d have one colour left\n", failed ? "FAILED" : "all passed", turned, equal);
    return failed ? 1 : 0;
}
