// [CHOSEN, not recovered] docs/weather.md
#include "WeatherSplashes.h"

#include <algorithm>
#include <cmath>

namespace dice {
namespace hfe {
namespace weather {

namespace {

const float kLasts  = 0.14f;            // seconds
const float kNear   = 0.7f, kFar = 15.0f;       // metres from the eye
const float kAtOnce = 1200.0f;          // in the heaviest rain
const float kAbove  = 9.0f;             // metres: from higher up nobody sees them
const float kSeen   = 2.1f;             // the part of a round that a camera sees, with some room

float chance(unsigned& seed)
{
    seed = seed * 1664525u + 1013904223u;
    return static_cast<float>(seed >> 8 & 0xFFFFu) / 65536.0f;
}

} // namespace

Splashes::Splashes() : m_first(0), m_count(0), m_seed(5), m_owed(0.0f) {}

void Splashes::forget()
{
    m_count = 0;
    m_owed = 0.0f;
}

void Splashes::step(float seconds, float rain, const Vec3& eye, float aheadX, float aheadZ, HeightAt height, void* from)
{
    if (!(seconds > 0.0f))
        return;
    const float gone = seconds / kLasts;
    for (int i = 0; i < m_count; ++i)
        m_ring[slot(i)].left -= gone;
    while (m_count && m_ring[m_first].left <= 0.0f)
    {
        m_first = (m_first + 1) % kMost;
        --m_count;
    }
    if (!(rain > 0.0f) || !height || std::fabs(eye.y - height(from, eye.x, eye.z)) > kAbove)
    {
        m_owed = 0.0f;
        return;
    }
    // Who looks straight up or down sees all around.
    const float flat = std::sqrt(aheadX * aheadX + aheadZ * aheadZ), round = flat > 0.5f ? kSeen : 6.2832f;
    const float ahead = flat > 0.5f ? std::atan2(aheadZ, aheadX) : 0.0f;
    const float share = std::min(gone, 1.0f);
    for (m_owed += std::min(rain, 1.0f) * kAtOnce * share; m_owed >= 1.0f; m_owed -= 1.0f)
    {
        const float turn = ahead + (chance(m_seed) - 0.5f) * round;
        const float away = std::sqrt(kNear * kNear + chance(m_seed) * (kFar * kFar - kNear * kNear));
        const float left = 1.0f - chance(m_seed) * share, size = 0.6f + 0.8f * chance(m_seed);
        if (m_count >= kMost)
            continue;
        Splash& one = m_ring[slot(m_count)];
        one.place.x = eye.x + std::cos(turn) * away;
        one.place.z = eye.z + std::sin(turn) * away;
        one.place.y = height(from, one.place.x, one.place.z);
        one.left = left;
        one.size = size;
        ++m_count;
    }
}

} // namespace weather
} // namespace hfe
} // namespace dice
