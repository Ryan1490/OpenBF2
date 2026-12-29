// [CHOSEN, not recovered] See GroundColour.h.

#ifdef BF2_IMAGE_RENDDX9

#include "../../../RendDX9Abi/PluginAbi.h"
#include "GroundColour.h"

#include "../../../RendDX9Abi/EngineFile.h"

#include <algorithm>
#include <cstring>
#include <vector>

#undef min
#undef max

namespace dice {
namespace hfe {
namespace geom {
namespace groundcolour {
namespace {

const int kSide = 32;                   // colours of one patch, each way

struct Patch
{
    std::string map;
    float x, z, wide, deep;
    bool  read;
    std::vector<unsigned char> colours;     // kSide by kSide, three each; empty: none
};
std::vector<Patch> g_patches;

unsigned int word(const unsigned char* at) { unsigned int out; std::memcpy(&out, at, 4); return out; }

// The mean of the sixteen texels of a block of DXT.
void mean(const unsigned char* block, unsigned char* colour)
{
    const unsigned int first = block[0] | block[1] << 8, second = block[2] | block[3] << 8, picks = word(block + 4);
    const int one[3] = { static_cast<int>(first >> 11) * 255 / 31, static_cast<int>(first >> 5 & 63) * 255 / 63, static_cast<int>(first & 31) * 255 / 31 };
    const int two[3] = { static_cast<int>(second >> 11) * 255 / 31, static_cast<int>(second >> 5 & 63) * 255 / 63, static_cast<int>(second & 31) * 255 / 31 };
    int share = 0;                      // of the first one, in sixths
    static const int kFour[4] = { 6, 0, 4, 2 }, kThree[4] = { 6, 0, 3, 3 };
    for (int i = 0; i < 16; ++i) share += (first > second ? kFour : kThree)[picks >> (2 * i) & 3];
    for (int k = 0; k < 3; ++k) colour[k] = static_cast<unsigned char>((one[k] * share + two[k] * (96 - share)) / 96);
}

void read(Patch& patch)
{
    patch.read = true;
    ::renddx9abi::EngineFileData file = ::renddx9abi::readEngineFile((patch.map + ".dds").c_str());
    if (!file.ok())
        return;
    const unsigned char* const bytes = file.data;
    if (file.size > 128 && std::memcmp(bytes, "DDS ", 4) == 0 && (word(bytes + 84) == 0x31545844u || word(bytes + 84) == 0x33545844u || word(bytes + 84) == 0x35545844u))
    {
        const bool plain = word(bytes + 84) == 0x31545844u;         // DXT1; the others have eight bytes of alpha in front
        const unsigned int size = plain ? 8u : 16u;
        unsigned int high = word(bytes + 12), wide = word(bytes + 16), levels = std::max(word(bytes + 28), 1u);
        size_t from = 128;
        while (levels > 1 && std::max(wide, high) > 4u * kSide)     // the picture whose blocks are the colours
        {
            from += static_cast<size_t>((wide + 3) / 4) * ((high + 3) / 4) * size;
            wide = std::max(wide / 2, 1u);
            high = std::max(high / 2, 1u);
            --levels;
        }
        const unsigned int across = (wide + 3) / 4, down = (high + 3) / 4;
        if (across && down && from + static_cast<size_t>(across) * down * size <= file.size)
        {
            patch.colours.resize(kSide * kSide * 3);
            for (int y = 0; y < kSide; ++y)
                for (int x = 0; x < kSide; ++x)
                    mean(bytes + from + (static_cast<size_t>(y) * down / kSide * across + static_cast<size_t>(x) * across / kSide) * size + (plain ? 0 : 8), &patch.colours[(y * kSide + x) * 3]);
        }
    }
    ::renddx9abi::freeEngineFile(file);
}

} // anonymous namespace

void patch(const std::string& colourMap, float x, float z, float wide, float deep)
{
    if (!(wide > 0.0f) || !(deep > 0.0f))
        return;
    for (Patch& one : g_patches)
        if (one.map == colourMap)
            return;
    const Patch one = { colourMap, x, z, wide, deep, false, std::vector<unsigned char>() };
    g_patches.push_back(one);
}

void prepare()
{
    if (g_patches.size() <= 100)                        // of a very large level each one when it is wanted
        for (Patch& one : g_patches)
            if (!one.read) read(one);
}

bool at(float x, float z, float* colour)
{
    for (Patch& one : g_patches)
    {
        const float u = (x - one.x) / one.wide, v = (z - one.z) / one.deep;
        if (!(u >= 0.0f && u < 1.0f && v >= 0.0f && v < 1.0f))
            continue;
        if (!one.read)
            read(one);
        if (one.colours.empty())
            return false;
        const float across = std::min(std::max(u * kSide - 0.5f, 0.0f), kSide - 1.001f), down = std::min(std::max(v * kSide - 0.5f, 0.0f), kSide - 1.001f);
        const int i = static_cast<int>(across), j = static_cast<int>(down);
        const float f = across - static_cast<float>(i), g = down - static_cast<float>(j);
        for (int k = 0; k < 3; ++k)
        {
            const unsigned char* const c = &one.colours[(j * kSide + i) * 3 + k];
            colour[k] = ((c[0] * (1.0f - f) + c[3] * f) * (1.0f - g) + (c[kSide * 3] * (1.0f - f) + c[kSide * 3 + 3] * f) * g) * (1.0f / 255.0f);
        }
        return true;
    }
    return false;
}

void forget() { g_patches.clear(); }

} // namespace groundcolour
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
