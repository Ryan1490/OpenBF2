// [CHOSEN, not recovered] docs/smoke-volume.md. The noise that smoke is torn with (openbf2_smokelook.fxh): a cube that goes on at its other side. Plain arithmetic, a second of one core.
#ifndef BF2_RENDDX9_SMOKENOISE_H
#define BF2_RENDDX9_SMOKENOISE_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace dice {
namespace hfe {
namespace dx9rend {
namespace smokenoise {

inline unsigned scattered(int x, int y, int z, unsigned seed)
{
    unsigned h = static_cast<unsigned>(x) * 0x8DA6B343u ^ static_cast<unsigned>(y) * 0xD8163841u ^ static_cast<unsigned>(z) * 0xCB1AB31Fu;
    h += seed * 0x9E3779B9u; h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u;
    return h ^ h >> 15;
}
inline int around(int v, int n) { v %= n; return v < 0 ? v + n : v; }

// K. Perlin's, that repeats after `n`.
inline float soft(float x, float y, float z, int n, unsigned seed)
{
    const int   ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y)), iz = static_cast<int>(std::floor(z));
    const float fx = x - ix, fy = y - iy, fz = z - iz;
    float       corner[8];
    for (int k = 0; k < 8; ++k)
    {
        const int      dx = k & 1, dy = k >> 1 & 1, dz = k >> 2;
        const unsigned edge = scattered(around(ix + dx, n), around(iy + dy, n), around(iz + dz, n), seed) & 15u;
        const float    a = fx - dx, b = fy - dy, c = fz - dz, one = edge < 8 ? a : b, two = edge < 4 ? b : edge == 12 || edge == 14 ? a : c;
        corner[k] = (edge & 1 ? -one : one) + (edge & 2 ? -two : two);
    }
    const auto ease = [](float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); };
    const auto mix = [](float a, float b, float t) { return a + (b - a) * t; };
    const float u = ease(fx), v = ease(fy), w = ease(fz);
    return mix(mix(mix(corner[0], corner[1], u), mix(corner[2], corner[3], u), v), mix(mix(corner[4], corner[5], u), mix(corner[6], corner[7], u), v), w);
}

// Round heaps of unequal height, of which the two highest contend for a place: no straight walls between them.
inline float heaped(float x, float y, float z, int n, unsigned seed)
{
    const int ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y)), iz = static_cast<int>(std::floor(z));
    float     highest = 0.0f, next = 0.0f;
    for (int dz = -1; dz <= 1; ++dz)
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
            {
                const unsigned h = scattered(around(ix + dx, n), around(iy + dy, n), around(iz + dz, n), seed);
                const float    px = ix + dx + (h & 1023u) / 1024.0f - x, py = iy + dy + (h >> 10 & 1023u) / 1024.0f - y, pz = iz + dz + (h >> 20 & 1023u) / 1024.0f - z;
                const float    away = px * px + py * py + pz * pz;
                if (away >= 1.0f)
                    continue;
                const float t = 1.0f - std::sqrt(away);
                const float high = t * t * (3.0f - 2.0f * t) * (0.35f + 0.65f * (scattered(static_cast<int>(h >> 7), static_cast<int>(h & 0xFFFFu), 5, seed + 77u) & 1023u) / 1024.0f);
                if (high > highest) { next = highest; highest = high; }
                else if (high > next) next = high;
            }
    return highest - next;
}

// Every value as often as any other.
inline void even(std::vector<float>& values, std::vector<unsigned char>& texels, int channel)
{
    std::vector<unsigned> order(values.size());
    for (unsigned i = 0; i < order.size(); ++i) order[i] = i;
    std::sort(order.begin(), order.end(), [&](unsigned a, unsigned b) { return values[a] < values[b]; });
    for (std::size_t i = 0; i < order.size(); ++i) texels[order[i] * std::size_t(4) + channel] = static_cast<unsigned char>(255.0f * i / (order.size() - 1) + 0.5f);
}

// Four bytes each, x first, then y, then z. b: heaps on heaps, bent by eddies; g: wisps; r: something soft.
inline void make(int n, std::vector<unsigned char>& texels)
{
    const std::size_t all = static_cast<std::size_t>(n) * n * n;
    texels.assign(all * 4, 255);
    // The eddies: a flow that goes round and round, from the slopes of three soft noises.
    std::vector<float> slope[3];
    for (int k = 0; k < 3; ++k)
    {
        slope[k].resize(all);
        std::size_t i = 0;
        for (int z = 0; z < n; ++z)
            for (int y = 0; y < n; ++y)
                for (int x = 0; x < n; ++x, ++i)
                {
                    const float u = 4.0f * (x + 0.5f) / n, v = 4.0f * (y + 0.5f) / n, w = 4.0f * (z + 0.5f) / n;
                    slope[k][i] = soft(u, v, w, 4, 3u + 2u * k) + 0.5f * soft(2.0f * u, 2.0f * v, 2.0f * w, 8, 4u + 2u * k);
                }
    }
    std::vector<float> heaps(all), wisps(all), plain(all);
    const int          by = (std::max)(n / 64, 1);
    std::size_t        i = 0;
    for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x, ++i)
            {
                const auto turn = [&](int which, int axis) {
                    int a[3] = { x, y, z }, b[3] = { x, y, z };
                    a[axis] = around(a[axis] + by, n); b[axis] = around(b[axis] - by, n);
                    return slope[which][(static_cast<std::size_t>(a[2]) * n + a[1]) * n + a[0]] - slope[which][(static_cast<std::size_t>(b[2]) * n + b[1]) * n + b[0]];
                };
                const float bend[3] = { turn(0, 1) - turn(1, 2), turn(2, 2) - turn(0, 0), turn(1, 0) - turn(2, 1) }, at[3] = { (x + 0.5f) / n, (y + 0.5f) / n, (z + 0.5f) / n };
                float       u = at[0] + 0.055f * bend[0], v = at[1] + 0.055f * bend[1], w = at[2] + 0.055f * bend[2];
                const auto  pile = [&](int many, unsigned seed) { return heaped(u * many, v * many, w * many, many, seed); };
                heaps[i] = 0.50f * pile(5, 11) + 0.27f * pile(11, 12) + 0.15f * pile(23, 13) + 0.08f * pile(41, 14);
                u = at[0] + 0.11f * bend[0]; v = at[1] + 0.11f * bend[1]; w = at[2] + 0.11f * bend[2];
                float sum = 0.0f, high = 0.5f;
                for (int many = 6, k = 0; k < 4; ++k, many *= 2, high *= 0.55f) sum += high * (1.0f - 1.6f * std::fabs(soft(u * many, v * many, w * many, many, 31u + k)));
                wisps[i] = sum;
                plain[i] = soft(4.0f * at[0], 4.0f * at[1], 4.0f * at[2], 4, 51) + 0.5f * soft(8.0f * at[0], 8.0f * at[1], 8.0f * at[2], 8, 52) + 0.25f * soft(16.0f * at[0], 16.0f * at[1], 16.0f * at[2], 16, 53);
            }
    even(heaps, texels, 0);
    even(wisps, texels, 1);
    even(plain, texels, 2);
}

} // namespace smokenoise
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_RENDDX9_SMOKENOISE_H
