// [CHOSEN, not recovered] docs/weather.md
#ifdef BF2_IMAGE_RENDDX9

#include "SurfacePictures.h"

#include "../../Game/Weather/WeatherPattern.h"

#include <d3d9.h>

#include <algorithm>
#include <cmath>
#include <vector>

#undef min
#undef max

namespace dice {
namespace hfe {
namespace geom {
namespace surfaces {

namespace {

const int kDropSide = 256;
const int kSnowSide = 512;

float bounded(float value) { return std::max(0.0f, std::min(1.0f, value)); }
unsigned char byteOf(float value) { return static_cast<unsigned char>(bounded(value) * 255.0f + 0.5f); }

// 0 to 1, the next of a row that is always the same.
float chance(unsigned& seed)
{
    seed = seed * 1664525u + 1013904223u;
    return static_cast<float>(seed >> 8 & 0xFFFFu) / 65536.0f;
}

float lattice(int x, int y, int cells, unsigned layer)
{
    x = (x % cells + cells) % cells;
    y = (y % cells + cells) % cells;
    unsigned int n = static_cast<unsigned int>(x) * 374761393u + static_cast<unsigned int>(y) * 668265263u + (static_cast<unsigned int>(cells) + layer * 7919u) * 69069u;
    n = (n ^ (n >> 13)) * 1274126177u;
    return static_cast<float>((n ^ (n >> 16)) & 0xFFFFu) / 65535.0f;
}

// Without a seam, 0 to 1.
float smooth(float u, float v, int across, int down, unsigned layer)
{
    const float x = u * across, y = v * down;
    const int cx = static_cast<int>(std::floor(x)), cy = static_cast<int>(std::floor(y));
    float fx = x - cx, fy = y - cy;
    fx = fx * fx * (3.0f - 2.0f * fx);
    fy = fy * fy * (3.0f - 2.0f * fy);
    // One lattice for both ways: it goes on after `across` cells one way and after `down` the other.
    const auto at = [&](int i, int j) {
        return lattice((i % across + across) % across, (j % down + down) % down, 4096, layer + 31u * across + 1009u * down);
    };
    const float low = at(cx, cy) + (at(cx + 1, cy) - at(cx, cy)) * fx, high = at(cx, cy + 1) + (at(cx + 1, cy + 1) - at(cx, cy + 1)) * fx;
    return low + (high - low) * fy;
}

// Red, green, blue, alpha for each texel, and the smaller levels.
IDirect3DTexture9* textureOf(IDirect3DDevice9* device, int side, std::vector<unsigned char> texels)
{
    IDirect3DTexture9* kept = 0;
    IDirect3DTexture9* staging = 0;
    bool good = SUCCEEDED(device->CreateTexture(side, side, 0, 0, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &staging, 0))
             && SUCCEEDED(device->CreateTexture(side, side, 0, 0, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &kept, 0));
    for (DWORD level = 0; good && level < staging->GetLevelCount(); ++level)
    {
        D3DLOCKED_RECT locked;
        good = SUCCEEDED(staging->LockRect(level, &locked, 0, 0));
        if (!good)
            break;
        for (int y = 0; y < side; ++y)
            for (int x = 0; x < side; ++x)
            {
                const unsigned char* const one = &texels[(y * side + x) * 4];
                reinterpret_cast<D3DCOLOR*>(static_cast<char*>(locked.pBits) + y * locked.Pitch)[x] = D3DCOLOR_RGBA(one[0], one[1], one[2], one[3]);
            }
        staging->UnlockRect(level);
        if (side == 1)
            break;
        const int half = side / 2;
        std::vector<unsigned char> smaller(half * half * 4);
        for (int y = 0; y < half; ++y)
            for (int x = 0; x < half; ++x)
                for (int c = 0; c < 4; ++c)
                {
                    const unsigned char* const from = &texels[(2 * y * side + 2 * x) * 4 + c];
                    smaller[(y * half + x) * 4 + c] = static_cast<unsigned char>((from[0] + from[4] + from[side * 4] + from[side * 4 + 4] + 2) / 4);
                }
        texels.swap(smaller);
        side = half;
    }
    good = good && SUCCEEDED(device->UpdateTexture(staging, kept));
    if (staging)
        staging->Release();
    if (!good && kept)
    {
        kept->Release();
        kept = 0;
    }
    return kept;
}

} // namespace

IDirect3DTexture9* makeDrops(IDirect3DDevice9* device)
{
    std::vector<unsigned char> texels(kDropSide * kDropSide * 4);
    for (int y = 0; y < kDropSide; ++y)
        for (int x = 0; x < kDropSide; ++x)
        {
            const float u = static_cast<float>(x) / kDropSide, v = static_cast<float>(y) / kDropSide;
            float sum = 0.0f, all = 0.0f, share = 1.0f;
            for (int cells = 4; cells <= 64; cells *= 2, share *= 0.55f)
            {
                sum += share * smooth(u, v, cells, cells, 1);
                all += share;
            }
            unsigned char* const one = &texels[(y * kDropSide + x) * 4];
            one[0] = one[1] = 128;
            one[3] = byteOf((sum / all - 0.5f) * 1.7f + 0.5f);
        }
    unsigned int seed = 14;
    for (int i = 0; i < 420; ++i)
    {
        const float cx = chance(seed) * kDropSide, cy = chance(seed) * kDropSide;
        const float size = chance(seed);
        const float radius = 1.6f + 7.0f * size * size * size;
        const int reach = static_cast<int>(radius) + 1;
        for (int dy = -reach; dy <= reach; ++dy)
            for (int dx = -reach; dx <= reach; ++dx)
            {
                const int px = static_cast<int>(cx) + dx, py = static_cast<int>(cy) + dy;
                const float ax = (px + 0.5f - cx) / radius, ay = (py + 0.5f - cy) / radius;
                const float away = std::sqrt(ax * ax + ay * ay);
                if (away >= 1.0f)
                    continue;
                unsigned char* const one = &texels[((py + kDropSide) % kDropSide * kDropSide + (px + kDropSide) % kDropSide) * 4];
                one[0] = byteOf(ax * 0.5f + 0.5f);
                one[1] = byteOf(ay * 0.5f + 0.5f);
                one[2] = byteOf((1.0f - away) * 3.0f);
            }
    }
    return textureOf(device, kDropSide, texels);
}

IDirect3DTexture9* makePattern(IDirect3DDevice9* device)
{
    return textureOf(device, weather::pattern::kSide, weather::pattern::texels());
}

// Lumps as wide as a hand, longer across the wind that laid them, the crests that it leaves, and grains; a little bluer where it is low.
IDirect3DTexture9* makeSnow(IDirect3DDevice9* device)
{
    std::vector<unsigned char> texels(kSnowSide * kSnowSide * 4);
    for (int y = 0; y < kSnowSide; ++y)
        for (int x = 0; x < kSnowSide; ++x)
        {
            const float u = (x + 0.5f) / kSnowSide, v = (y + 0.5f) / kSnowSide;
            float lumps = 0.0f, all = 0.0f, share = 1.0f;
            for (int cells = 5; cells <= 80; cells *= 2, share *= 0.55f)
            {
                lumps += share * smooth(u, v, cells, 2 * cells, 2);
                all += share;
            }
            lumps = (lumps / all - 0.5f) * 1.8f + 0.5f;
            // Bent by the lumps, or they would show the lattice that they come from.
            const float bentU = u + 0.05f * lumps, bentV = v + 0.03f * lumps;
            const float wide = 1.0f - std::fabs(2.0f * smooth(bentU, bentV, 9, 27, 5) - 1.0f), narrow = 1.0f - std::fabs(2.0f * smooth(bentU, bentV, 21, 58, 6) - 1.0f);
            const float crests = 0.6f * wide * wide + 0.4f * narrow * narrow;
            const float grains = 0.35f * lattice(x, y, kSnowSide, 3) + 0.65f * smooth(u, v, 128, 128, 4);
            const float height = bounded(0.62f * lumps + 0.27f * crests + 0.1f * grains), shade = 0.88f + 0.12f * height;
            unsigned char* const one = &texels[(y * kSnowSide + x) * 4];
            one[0] = byteOf(shade - 0.03f * (1.0f - height));
            one[1] = byteOf(shade - 0.012f * (1.0f - height));
            one[2] = byteOf(shade);
            one[3] = byteOf(height);
        }
    return textureOf(device, kSnowSide, texels);
}

} // namespace surfaces
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
