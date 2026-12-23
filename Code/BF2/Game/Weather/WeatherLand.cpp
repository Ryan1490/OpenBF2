// [CHOSEN, not recovered] docs/weather.md
#include "WeatherLand.h"

#include <algorithm>
#include <cmath>

namespace dice {
namespace hfe {
namespace weather {

namespace {

const float kBeside = 24.0f;              // metres to each side that a hollow is told from
const float kAround = 60.0f;              // and the level
const float kDeep = 1.2f;               // metres under what is around: a whole hollow

int reach(float metres, float half)
{
    const float step = 2.0f * half / kLandSide;
    return std::max(1, std::min(kLandSide / 4, static_cast<int>(metres / step + 0.5f)));
}

inline int inside(int row) { return row < 0 ? 0 : row >= kLandSide ? kLandSide - 1 : row; }

} // namespace

void Land::begin(float half)
{
    forget();
    if (!(half > 1.0f))
        return;
    m_half = half;
    m_heights.assign(kLandSide * kLandSide, 0.0f);
}

void Land::forget()
{
    m_half = m_highest = 0.0f;
    m_row = 0;
    m_ready = false;
    std::vector<float>().swap(m_heights);
    std::vector<float>().swap(m_texels);
    std::vector<double>().swap(m_near);
    std::vector<double>().swap(m_far);
}

bool Land::step(HeightAt heightAt, void* context, int rows)
{
    if (!begun() || m_ready)
        return false;
    const float metres = 2.0f * m_half / kLandSide;
    for (; rows > 0 && m_row < 2 * kLandSide; --rows, ++m_row)
        if (m_row < kLandSide)
        {
            float* const row = &m_heights[m_row * kLandSide];
            const float z = (m_row + 0.5f) * metres - m_half;
            for (int i = 0; i < kLandSide; ++i)
            {
                const float height = heightAt(context, (i + 0.5f) * metres - m_half, z);
                row[i] = std::fabs(height) < 100000.0f ? height : 0.0f;         // a hole in the map says anything
            }
        }
        else
            sumRow(m_row - kLandSide);
    if (m_row < 2 * kLandSide)
        return false;
    m_ready = true;
    ++m_number;
    m_highest = m_texels[1];
    for (size_t i = 1; i < m_texels.size(); i += 2)
        m_highest = std::max(m_highest, m_texels[i]);
    std::vector<float>().swap(m_heights);
    std::vector<double>().swap(m_near);
    std::vector<double>().swap(m_far);
    return true;
}

// The means over two squares around each place of a row, from sums that go along: down the map, then across it. What lies beyond the
// edge of the map is as its edge.
void Land::sumRow(int row)
{
    const int radius[2] = { reach(kBeside, m_half), reach(kAround, m_half) };
    std::vector<double>* const columns[2] = { &m_near, &m_far };
    if (row == 0)
        m_texels.resize(2 * kLandSide * kLandSide);
    float mean[2][kLandSide];
    for (int which = 0; which < 2; ++which)
    {
        const int r = radius[which];
        std::vector<double>& sums = *columns[which];
        if (row == 0)
        {
            sums.assign(kLandSide, 0.0);
            for (int k = -r; k <= r; ++k)
                for (int i = 0; i < kLandSide; ++i)
                    sums[i] += m_heights[inside(k) * kLandSide + i];
        }
        else
        {
            const float* const comes = &m_heights[inside(row + r) * kLandSide];
            const float* const goes = &m_heights[inside(row - r - 1) * kLandSide];
            for (int i = 0; i < kLandSide; ++i)
                sums[i] += static_cast<double>(comes[i]) - goes[i];
        }
        double along = 0.0;
        for (int k = -r; k <= r; ++k)
            along += sums[inside(k)];
        const double all = 1.0 / ((2.0 * r + 1.0) * (2.0 * r + 1.0));
        for (int i = 0; i < kLandSide; ++i)
        {
            mean[which][i] = static_cast<float>(along * all);
            along += sums[inside(i + r + 1)] - sums[inside(i - r)];
        }
    }
    for (int i = 0; i < kLandSide; ++i)
    {
        float* const texel = &m_texels[2 * (row * kLandSide + i)];
        const float lower = (mean[0][i] - m_heights[row * kLandSide + i]) / kDeep;
        texel[0] = lower < 0.0f ? 0.0f : lower > 1.0f ? 1.0f : lower;
        texel[1] = mean[1][i];
    }
}

float Land::at(int which, float x, float z) const
{
    if (!m_ready)
        return 0.0f;
    const float scale = kLandSide / (2.0f * m_half);
    const float u = std::max(0.0f, std::min(kLandSide - 1.0f, (x + m_half) * scale - 0.5f));
    const float v = std::max(0.0f, std::min(kLandSide - 1.0f, (z + m_half) * scale - 0.5f));
    const int left = static_cast<int>(u), low = static_cast<int>(v);
    const int right = inside(left + 1), high = inside(low + 1);
    const auto one = [&](int column, int row) { return m_texels[2 * (row * kLandSide + column) + which]; };
    const float a = one(left, low) + (one(right, low) - one(left, low)) * (u - left);
    const float b = one(left, high) + (one(right, high) - one(left, high)) * (u - left);
    return a + (b - a) * (v - low);
}

} // namespace weather
} // namespace hfe
} // namespace dice
