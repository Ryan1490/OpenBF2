// [CHOSEN, not recovered] docs/smoke-volume.md
#include "SmokeLight.h"

#include <algorithm>
#include <cmath>

namespace dice {
namespace hfe {
namespace world {
namespace smoke {

namespace {

const int kCells = kLightAcross * kLightHigh * kLightAcross;
// Light goes farther into smoke than one sees: most of it is thrown on and not lost.
const float kSunLoss = 0.28f, kSkyLoss = 0.22f;

int cellAt(int x, int y, int z) { return x + (y + z * kLightHigh) * kLightAcross; }

float smooth(float share)
{
    share = (std::min)((std::max)(share, 0.0f), 1.0f);
    return share * share * (3.0f - 2.0f * share);
}

unsigned char byteOf(float share) { return static_cast<unsigned char>((std::min)((std::max)(share, 0.0f), 1.0f) * 255.0f + 0.5f); }

// Layer after layer away from the sun, from the one before as far to the side as the light goes.
void sweep(const std::vector<float>& left, const Vec3& toSun, std::vector<float>& gets)
{
    const float way[3] = { toSun.x, toSun.y, toSun.z };
    const int   sizes[3] = { kLightAcross, kLightHigh, kLightAcross }, steps[3] = { 1, kLightAcross, kLightAcross * kLightHigh };
    int         axis = 0;
    for (int i = 1; i < 3; ++i)
        if (std::fabs(way[i]) > std::fabs(way[axis])) axis = i;
    const int   u = (axis + 1) % 3, v = (axis + 2) % 3, side = way[axis] > 0.0f ? 1 : -1, first = side > 0 ? sizes[axis] - 1 : 0;
    const float overU = way[u] / std::fabs(way[axis]), overV = way[v] / std::fabs(way[axis]);
    const int   toU = static_cast<int>(std::floor(overU)), toV = static_cast<int>(std::floor(overV));
    const float partU = overU - toU, partV = overV - toV;
    gets.assign(kCells, 1.0f);
    for (int layer = 1; layer < sizes[axis]; ++layer)
    {
        const int here = (first - side * layer) * steps[axis], before = here + side * steps[axis];
        for (int b = 0; b < sizes[v]; ++b)
            for (int a = 0; a < sizes[u]; ++a)
            {
                float sum = 0.0f;
                for (int k = 0; k < 4; ++k)
                {
                    const int   i = a + toU + (k & 1), j = b + toV + (k >> 1);
                    const float share = (k & 1 ? partU : 1.0f - partU) * (k >> 1 ? partV : 1.0f - partV);
                    const int   cell = before + i * steps[u] + j * steps[v];
                    sum += i < 0 || i >= sizes[u] || j < 0 || j >= sizes[v] ? share : share * gets[cell] * left[cell];
                }
                const int cell = here + a * steps[u] + b * steps[v];
                gets[cell] = sum * left[cell];
            }
    }
}

// From above, and a little from all around.
void fall(const std::vector<float>& left, std::vector<float>& gets)
{
    gets.assign(kCells, 1.0f);
    for (int y = kLightHigh - 2; y >= 0; --y)
        for (int z = 0; z < kLightAcross; ++z)
            for (int x = 0; x < kLightAcross; ++x)
            {
                const auto over = [&](int i, int k) {
                    if (i < 0 || i >= kLightAcross || k < 0 || k >= kLightAcross) return 1.0f;
                    const int cell = cellAt(i, y + 1, k);
                    return gets[cell] * left[cell];
                };
                const int cell = cellAt(x, y, z);
                gets[cell] = (0.4f * over(x, z) + 0.15f * (over(x - 1, z) + over(x + 1, z) + over(x, z - 1) + over(x, z + 1))) * left[cell];
            }
}

} // namespace

void lightIn(const Cells& cells, const Moment& now, const Vec3& toSun, float clear, std::vector<unsigned char>& texels)
{
    std::vector<float> thick(kCells, 0.0f);
    float              byWay[256];
    const float        edge = edgeOf(now.front);
    for (int i = 0; i < 256; ++i) byWay[i] = smooth((now.front - i * kWayStep) / edge) * now.thick * cells.full / 8.0f;
    bool any = false;
    for (int z = 0; z < kAcross; ++z)
        for (int y = 0; y < kHigh; ++y)
        {
            const unsigned char* texel = cells.texels + (static_cast<std::size_t>(z) * kHigh + y) * kAcross * kBytes;
            float* const         to = &thick[cellAt(0, y / 2, z / 2)];
            for (int x = 0; x < kAcross; ++x, texel += kBytes)
                if (texel[1] && byWay[texel[0]] > 0.0f)
                {
                    to[x / 2] += byWay[texel[0]];
                    any = true;
                }
        }
    if (any && now.holeCount)
        for (int z = 0; z < kLightAcross; ++z)
            for (int y = 0; y < kLightHigh; ++y)
                for (int x = 0; x < kLightAcross; ++x)
                {
                    float& one = thick[cellAt(x, y, z)];
                    if (one > 0.0f)
                        one *= leftByHoles(Vec3{ cells.low.x + (2 * x + 1) * kCell, cells.low.y + (2 * y + 1) * kCell, cells.low.z + (2 * z + 1) * kCell }, now);
                }
    texels.assign(static_cast<std::size_t>(kCells) * 4, 255);
    if (!any)
        return;

    // Half of what a cell takes is taken before its middle, and half behind it.
    const float loss = 3.0f / (std::max)(clear, 0.1f), main = (std::max)(std::fabs(toSun.x), (std::max)(std::fabs(toSun.y), std::fabs(toSun.z)));
    std::vector<float> left(kCells), gets;
    const float sun = -loss * kSunLoss * kCell / (std::max)(main, 0.1f), sky = -loss * kSkyLoss * kCell;
    for (int i = 0; i < kCells; ++i) left[i] = thick[i] > 0.0f ? std::exp(sun * thick[i]) : 1.0f;
    sweep(left, toSun, gets);
    for (int i = 0; i < kCells; ++i) texels[i * 4] = byteOf(gets[i]);
    for (int i = 0; i < kCells; ++i) left[i] = thick[i] > 0.0f ? std::exp(sky * thick[i]) : 1.0f;
    fall(left, gets);
    for (int i = 0; i < kCells; ++i) texels[i * 4 + 1] = byteOf(gets[i]);
}

} // namespace smoke
} // namespace world
} // namespace hfe
} // namespace dice
