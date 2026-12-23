// [CHOSEN, not recovered] docs/weather.md
#ifdef BF2_IMAGE_RENDDX9

#include "SurfacePictures.h"

#include "../../Game/Weather/WeatherPattern.h"

#include <d3d9.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

#undef min
#undef max

namespace dice {
namespace hfe {
namespace geom {
namespace surfaces {

namespace {

const int kDropSide = 256;
// How far from its mean the brightness of snow is, as a rule: in patches wider than a hand, and in the lumps and grains within them.
const float kPatches = 0.06f, kGrains = 0.07f;
const float kMostGrain = 1.5f;          // what a soft picture gets of its own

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

IDirect3DTexture9* makeSnow(IDirect3DDevice9* device, int side, const std::vector<unsigned char>& texels)
{
    return textureOf(device, side, texels);
}

namespace {

// The mean of all that is up to `reach` texels away, across and down. The picture goes on at its edges.
void soften(std::vector<float>& values, int side, int reach)
{
    std::vector<float> line(side);
    std::vector<float> across(values.size());
    const float share = 1.0f / (2 * reach + 1);
    for (int y = 0; y < side; ++y)
    {
        const float* const from = &values[static_cast<size_t>(y) * side];
        float sum = 0.0f;
        for (int x = -reach; x <= reach; ++x)
            sum += from[(x + side) % side];
        for (int x = 0; x < side; ++x)
        {
            across[static_cast<size_t>(y) * side + x] = sum * share;
            sum += from[(x + reach + 1) % side] - from[(x - reach + side) % side];
        }
    }
    for (int y = -reach; y <= reach; ++y)
        for (int x = 0; x < side; ++x)
            line[x] += across[static_cast<size_t>((y + side) % side) * side + x];
    for (int y = 0; y < side; ++y)
    {
        const float* const comes = &across[static_cast<size_t>((y + reach + 1) % side) * side];
        const float* const goes = &across[static_cast<size_t>((y - reach + side) % side) * side];
        for (int x = 0; x < side; ++x)
        {
            values[static_cast<size_t>(y) * side + x] = line[x] * share;
            line[x] += comes[x] - goes[x];
        }
    }
}

} // namespace

void whiten(std::vector<unsigned char>& texels, float strength)
{
    const size_t count = texels.size() / 4;
    double sums[4] = { 0.0, 0.0, 0.0, 0.0 }, squares = 0.0, colours = 0.0;
    int low = 255, high = 0;
    for (size_t i = 0; i < count; ++i)
    {
        const unsigned char* const one = &texels[4 * i];
        for (int k = 0; k < 4; ++k)
            sums[k] += one[k];
        const double bright = one[0] + one[1] + one[2];
        squares += bright * bright;
        colours += std::abs(one[0] - one[1]) + std::abs(one[2] - one[1]);
        low = std::min<int>(low, one[3]);
        high = std::max<int>(high, one[3]);
    }
    if (!count)
        return;
    float usual[4];
    for (int k = 0; k < 4; ++k)
        usual[k] = std::max(1.0f, static_cast<float>(sums[k] / count));
    const double bright = (sums[0] + sums[1] + sums[2]) / count;
    const float spread = static_cast<float>(std::sqrt(std::max(1.0, squares / count - bright * bright)));
    // Out of a dark picture a white one would come with patches as strong as on a cow: more than on snow they are not. But its grains are
    // what makes it sharp, and those stay.
    const auto brightness = [&](size_t i) {
        return static_cast<float>((texels[4 * i] + texels[4 * i + 1] + texels[4 * i + 2]) / std::max(3.0, bright) - 1.0);
    };
    const int side = static_cast<int>(std::sqrt(static_cast<double>(count)) + 0.5);
    std::vector<float> patches(count), heights(count);
    // The alpha of most textures is something else, or nothing: what shines, or 255 everywhere.
    const bool says = high - low >= 128 && usual[3] > 32.0f && usual[3] < 223.0f;
    for (size_t i = 0; i < count; ++i)
    {
        patches[i] = brightness(i);
        heights[i] = says ? (texels[4 * i + 3] - usual[3]) / 255.0f : patches[i] * static_cast<float>(bright) / (6.0f * spread);
    }
    if (static_cast<size_t>(side) * side == count && side >= 64)
    {
        soften(patches, side, side / 64);
        soften(heights, side, 1);       // or the light on them would show the blocks that the picture was compressed in, like a weave
    }
    double inPatches = 0.0, inGrains = 0.0;
    for (size_t i = 0; i < count; ++i)
    {
        const double grain = brightness(i) - patches[i];
        inPatches += patches[i] * patches[i];
        inGrains += grain * grain;
    }
    const float ofPatches = strength * std::min(1.0f, kPatches / static_cast<float>(std::sqrt(std::max(1.0e-6, inPatches / count))));
    const float ofGrains = strength * std::min(kMostGrain, kGrains / static_cast<float>(std::sqrt(std::max(1.0e-6, inGrains / count))));
    // What is grey gets the blue that the sky leaves in hollows.
    const float shares[3] = { 1.25f, 1.0f, 0.65f };
    const bool grey = colours < 4.0 * count;
    for (size_t i = 0; i < count; ++i)
    {
        unsigned char* const one = &texels[4 * i];
        // Of its colours a half: compressed pictures have more of them than snow has.
        const float here = brightness(i), lit = ofPatches * patches[i] + ofGrains * (here - patches[i]);
        for (int k = 0; k < 3; ++k)
            one[k] = byteOf(kSnowWhite * (1.0f + (grey ? shares[k] * lit : lit + 0.5f * ofPatches * (one[k] / usual[k] - 1.0f - here))));
        one[3] = byteOf(0.5f + strength * heights[i]);
    }
}

} // namespace surfaces
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
