// [TEMP] Checks RendDX9/TextureMips.cpp: every format written and read back, against the mean of the source.
//   cl /EHsc /O2 /DBF2_TEXTURE_MIPS_CHECK Code\Tests\texture_mips.cpp Code\BF2\RendDX9\TextureMips.cpp
#include "../BF2/RendDX9/TextureMips.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace dice::hfe::dx9rend;

static int failures = 0;

static void expect(bool ok, const char* what)
{
    if (!ok)
        ++failures;
    std::printf("%s %s\n", ok ? "ok    " : "FAILED", what);
}

// An image of 32-bit texels in blue, green, red, alpha order.
static std::vector<unsigned char> picture(unsigned int side, bool holes)
{
    std::vector<unsigned char> data(side * side * 4);
    for (unsigned int y = 0; y < side; ++y)
        for (unsigned int x = 0; x < side; ++x)
        {
            unsigned char* const t = &data[4 * (y * side + x)];
            t[0] = static_cast<unsigned char>(x * 255 / (side - 1));
            t[1] = static_cast<unsigned char>(y * 255 / (side - 1));
            t[2] = static_cast<unsigned char>(128 + 100 * std::sin(0.05 * x) * std::cos(0.04 * y));
            t[3] = holes ? ((x / 16 + y / 16) % 2 ? 255 : 0) : static_cast<unsigned char>((x + y) * 255 / (2 * side - 2));
        }
    return data;
}

// Level 1 of `wide` in `format`, read back as 32-bit texels through the maker itself: a texture of the same side
// whose level 1 is asked for, compared with the 32-bit road's level 2.
static double error(unsigned int format, const std::vector<unsigned char>& source, unsigned int side, bool alpha)
{
    std::vector<MipLevel> exact, packed, again;
    makeMipLevels(21, side, side, 3, source.data(), exact);
    // 32-bit to `format`: the maker writes only smaller levels, so feed it a doubled image.
    std::vector<unsigned char> doubled(16 * static_cast<size_t>(side) * side);
    for (unsigned int y = 0; y < 2 * side; ++y)
        for (unsigned int x = 0; x < 2 * side; ++x)
            for (int k = 0; k < 4; ++k)
                doubled[4 * (static_cast<size_t>(y) * 2 * side + x) + k] = source[4 * ((y / 2) * side + x / 2) + k];
    makeMipLevelsAs(21, format, 2 * side, 2 * side, 2, doubled.data(), packed);
    makeMipLevelsAs(format, 21, side, side, 2, packed[0].data(), again);
    double sum = 0.0;
    size_t count = 0;
    for (size_t i = 0; i < exact[0].size(); ++i)
        if (alpha || i % 4 != 3)
        {
            const double d = static_cast<double>(exact[0][i]) - again[0][i];
            sum += d * d;
            ++count;
        }
    return std::sqrt(sum / static_cast<double>(count));
}

int main()
{
    expect(mipLevelCount(256, 256, 8) == 6, "256 x 256 has six levels down to eight texels");
    expect(mipLevelCount(512, 128, 8) == 5, "the shorter side decides");
    expect(mipLevelCount(8, 8, 8) == 1, "nothing below the smallest side");
    expect(canMakeMipLevels(0x31545844u, 256, 256) && !canMakeMipLevels(0x31545844u, 300, 256), "powers of two only");
    expect(!canMakeMipLevels(113u, 256, 256), "no half-float textures");

    const unsigned int formats[] = { 0x31545844u, 0x33545844u, 0x35545844u, 21, 22, 23, 26 };
    const char* const names[] = { "DXT1", "DXT3", "DXT5", "A8R8G8B8", "X8R8G8B8", "R5G6B5", "A4R4G4B4" };
    const std::vector<unsigned char> smooth = picture(256, false);
    for (int i = 0; i < 7; ++i)
    {
        std::vector<unsigned char> source = smooth;
        if (i == 0)
            for (size_t k = 3; k < source.size(); k += 4)
                source[k] = 255;
        const bool alpha = i == 1 || i == 2 || i == 3 || i == 6;
        const double e = error(formats[i], source, 256, alpha);
        char text[96];
        std::snprintf(text, sizeof(text), "%s: %.2f levels of 255 off on the mean", names[i], e);
        expect(e < (i == 6 ? 6.0 : 4.0), text);
    }

    // A cut-out DXT1 texture keeps its holes.
    std::vector<MipLevel> cut, back;
    const std::vector<unsigned char> holes = picture(256, true);
    makeMipLevelsAs(21, formats[0], 256, 256, 2, holes.data(), cut);
    makeMipLevelsAs(formats[0], 21, 128, 128, 2, cut[0].data(), back);
    int open = 0, solid = 0;
    for (size_t i = 3; i < back[0].size(); i += 4)
        (back[0][i] < 128 ? open : solid)++;
    expect(open == solid && open == 64 * 64 / 2, "half of a chequered DXT1 texture stays open");

    // A plain colour stays that colour in every level.
    std::vector<unsigned char> plain(64 * 64 * 4);
    for (size_t i = 0; i < plain.size(); i += 4)
    {
        plain[i] = 33; plain[i + 1] = 130; plain[i + 2] = 222; plain[i + 3] = 255;
    }
    makeMipLevels(21, 64, 64, 4, plain.data(), cut);
    expect(cut.size() == 3 && cut[2].size() == 8 * 8 * 4 && cut[2][0] == 33 && cut[2][1] == 130 && cut[2][2] == 222,
           "a plain colour stays the same down the levels");

    std::vector<unsigned char> large(2048 * 2048 / 2, 0x5A);
    const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    makeMipLevels(formats[0], 2048, 2048, mipLevelCount(2048, 2048, 8), large.data(), cut);
    std::printf("       2048 x 2048 DXT1: %.0f ms\n",
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
    std::printf(failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
