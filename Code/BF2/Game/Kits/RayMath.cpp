// [CHOSEN, not recovered] See RayMath.h.
#include "RayMath.h"

#include <algorithm>
#include <cmath>

namespace dice {
namespace hfe {
namespace kits {
namespace raymath {

namespace {

const float kDegree = 57.29577951f;
const float kStillSpeed = 2.0f;                         // degrees a second: he breathes, but does nothing
const float kFirst = 0.12f, kAgain = 0.3f;              // seconds without moving, before that is how he holds it
const float kSettles = 0.35f;                           // seconds

} // anonymous namespace

void Rest::follow(const float (&ahead)[3], float step, bool holds, float (&way)[3])
{
    const float yaw = std::atan2(ahead[0], ahead[2]) * kDegree;
    const float pitch = std::asin((std::max)(-1.0f, (std::min)(1.0f, ahead[1]))) * kDegree;
    const float moved = std::sqrt((yaw - m_lastYaw) * (yaw - m_lastYaw) + (pitch - m_lastPitch) * (pitch - m_lastPitch));
    const bool  still = holds && m_seen && step > 0.0f && moved < kStillSpeed * step;
    m_seen = true;
    m_lastYaw = yaw;
    m_lastPitch = pitch;
    m_still = still ? m_still + step : 0.0f;
    if (!m_known && m_still > kFirst)
    {
        m_known = true;
        m_yaw = yaw;
        m_pitch = pitch;
    }
    else if (m_known && m_still > kAgain)
    {
        const float part = 1.0f - std::exp(-step / kSettles);
        m_yaw += (yaw - m_yaw) * part;
        m_pitch += (pitch - m_pitch) * part;
    }
    const float side = m_known ? (yaw - m_yaw) / kDegree : 0.0f, up = m_known ? (pitch - m_pitch) / kDegree : 0.0f;
    way[0] = std::sin(side) * std::cos(up);
    way[1] = std::sin(up);
    way[2] = std::cos(side) * std::cos(up);
}

Spot spotOf(float distance, float reach, float cone)
{
    Spot spot = { 0.0f, 0.0f, 0.0f };
    if (!(distance >= 0.0f) || !(reach > 0.0f) || distance >= reach)
        return spot;
    const float wide = distance * std::tan(0.5f * cone / kDegree), used = distance / reach;
    spot.before = (std::min)(0.4f * distance, 1.5f);
    spot.range = (std::max)(1.0f, (std::min)(18.0f, spot.before + 1.5f * wide));
    spot.strength = (1.0f - used * used) * (1.0f - used * used);
    return spot;
}

float glare(float cosine, float cone)
{
    const float edge = std::cos(0.5f * cone / kDegree);
    if (!(cosine > 0.0f))
        return 0.0f;
    return cosine >= edge ? 1.0f : 0.35f * std::pow(cosine / edge, 8.0f);
}

float dotSize(float distance) { return 0.004f + 0.0006f * (std::max)(0.0f, distance); }

float goodFor(float distance) { return 0.05f + 0.002f * (std::max)(0.0f, distance); }

float along(const float (&from)[3], const float (&way)[3], const float (&place)[3], const float (&normal)[3], float last)
{
    float into = 0.0f, apart = 0.0f;
    for (int i = 0; i < 3; ++i)
    {
        into += normal[i] * way[i];
        apart += normal[i] * (place[i] - from[i]);
    }
    if (std::fabs(into) < 0.02f)
        return last;
    const float far = apart / into;
    return far > 0.0f && far < 2.0f * last + 1.0f ? far : last;
}

bool inPicture(const float (&a)[3], const float (&b)[3], float wide, float high, float room)
{
    if (a[2] < -room && b[2] < -room)
        return false;
    const float across = room * std::sqrt(1.0f + wide * wide), over = room * std::sqrt(1.0f + high * high);
    for (const float side : { 1.0f, -1.0f })
        if ((side * a[0] - wide * a[2] > across && side * b[0] - wide * b[2] > across) || (side * a[1] - high * a[2] > over && side * b[1] - high * b[2] > over))
            return false;
    return true;
}

std::vector<std::size_t> nextOnes(const std::vector<float>& waits, std::size_t most)
{
    std::vector<std::size_t> due;
    for (std::size_t i = 0; i < waits.size(); ++i)
        if (waits[i] >= 1.0f)
            due.push_back(i);
    const std::size_t count = (std::min)(most, due.size());
    std::partial_sort(due.begin(), due.begin() + count, due.end(), [&waits](std::size_t a, std::size_t b) { return waits[a] > waits[b] || (waits[a] == waits[b] && a < b); });
    due.resize(count);
    return due;
}

} // namespace raymath
} // namespace kits
} // namespace hfe
} // namespace dice
