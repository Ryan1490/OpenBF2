// [CHOSEN, not recovered] docs/weather.md
#include "WeatherPattern.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace dice {
namespace hfe {
namespace weather {
namespace pattern {

namespace {

float lattice(int x, int z, uint32_t seed)              // 0 to 1
{
    uint32_t h = static_cast<uint32_t>(x) * 0x8DA6B343u + static_cast<uint32_t>(z) * 0xD8163841u + seed * 0xCB1AB31Fu;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    h *= 0x297A2D39u;
    h ^= h >> 15;
    return static_cast<float>(h >> 8) / 16777216.0f;
}

// Smooth noise with `cells` of them on a side; it goes on over the edge.
float noise(float u, float v, int cells, uint32_t seed)
{
    const float x = u * cells, z = v * cells;
    const int ix = static_cast<int>(std::floor(x)), iz = static_cast<int>(std::floor(z));
    float fx = x - ix, fz = z - iz;
    fx = fx * fx * fx * (fx * (fx * 6.0f - 15.0f) + 10.0f);
    fz = fz * fz * fz * (fz * (fz * 6.0f - 15.0f) + 10.0f);
    const int x0 = ((ix % cells) + cells) % cells, z0 = ((iz % cells) + cells) % cells;
    const int x1 = (x0 + 1) % cells, z1 = (z0 + 1) % cells;
    const float a = lattice(x0, z0, seed) + (lattice(x1, z0, seed) - lattice(x0, z0, seed)) * fx;
    const float b = lattice(x0, z1, seed) + (lattice(x1, z1, seed) - lattice(x0, z1, seed)) * fx;
    return a + (b - a) * fz;
}

struct Octaves
{
    int   first, count;                 // cells on a side of the broadest one; each next one has twice as many
    float keep;                         // its share against the one before
    float bend;                         // metres that the whole is pushed about, for shores that are not round
};
const Octaves kOctaves[ChannelCount] = {
    { 34, 3, 0.45f, 2.6f },             // puddles of two or three metres
    { 9, 5, 0.62f, 7.0f },              // patches of snow of ten metres with ragged edges
    { 96, 1, 0.5f, 0.0f },              // grain of a step
    { 3, 3, 0.5f, 12.0f },              // broad: half of a football field
};

std::vector<unsigned char> made()
{
    std::vector<unsigned char> result(kSide * kSide * ChannelCount);
    std::vector<float> values(kSide * kSide), sorted;
    for (int channel = 0; channel < ChannelCount; ++channel)
    {
        const Octaves& of = kOctaves[channel];
        const uint32_t seed = 71u + 13u * channel;
        for (int z = 0; z < kSide; ++z)
            for (int x = 0; x < kSide; ++x)
            {
                float u = (x + 0.5f) / kSide, v = (z + 0.5f) / kSide;
                const float bend = of.bend / kMetres;
                const float du = noise(u, v, 11, seed + 101u) - 0.5f, dv = noise(u, v, 11, seed + 202u) - 0.5f;
                u += 2.0f * bend * du;
                v += 2.0f * bend * dv;
                float sum = 0.0f, share = 1.0f;
                for (int i = 0, cells = of.first; i < of.count; ++i, cells *= 2, share *= of.keep)
                    sum += share * noise(u, v, cells, seed + i);
                values[z * kSide + x] = sum;
            }
        // By rank: every value equally often.
        sorted = values;
        std::sort(sorted.begin(), sorted.end());
        for (size_t i = 0; i < values.size(); ++i)
        {
            const size_t rank = std::lower_bound(sorted.begin(), sorted.end(), values[i]) - sorted.begin();
            result[i * ChannelCount + channel] = static_cast<unsigned char>(rank * 255u / (sorted.size() - 1));
        }
    }
    return result;
}

} // namespace

const std::vector<unsigned char>& texels()
{
    static const std::vector<unsigned char> made_ = made();
    return made_;
}

float at(Channel channel, float x, float z)
{
    const std::vector<unsigned char>& all = texels();
    const float u = x / kMetres * kSide - 0.5f, v = z / kMetres * kSide - 0.5f;
    const int ix = static_cast<int>(std::floor(u)), iz = static_cast<int>(std::floor(v));
    const float fx = u - ix, fz = v - iz;
    const auto one = [&](int tx, int tz) { return all[(((tz & (kSide - 1)) * kSide) + (tx & (kSide - 1))) * ChannelCount + channel] / 255.0f; };
    const float a = one(ix, iz) + (one(ix + 1, iz) - one(ix, iz)) * fx;
    const float b = one(ix, iz + 1) + (one(ix + 1, iz + 1) - one(ix, iz + 1)) * fx;
    return a + (b - a) * fz;
}

} // namespace pattern
} // namespace weather
} // namespace hfe
} // namespace dice
