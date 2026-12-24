// [CHOSEN, not recovered] docs/retail-fixes.md: A vehicle keeps its place on a slope.

#ifndef PHYSICS_STANDINGHOLD_H
#define PHYSICS_STANDINGHOLD_H

#include "../Math/Vec3.h"

#include <cmath>

namespace dice {
namespace hfe {
namespace world {

// What the wheels of a vehicle that nobody drives on tell its hull in one step, and what keeps the hull where it stands.
// Only the hull knows all that pushes it: its own share of gravity, which the friction of the wheels leaves out, and its springs,
// which on uneven ground push along the slope as well.
class StandingHold
{
public:
    // A wheel on the ground: the normal and the friction there, how that ground moves itself (the deck of a ship), and whether the
    // wheel, or its track, stands still.
    void wheel(const Vec3& normal, const Vec3& ground, float friction, bool blocked)
    {
        m_normal = sum(m_normal, normal, 1.0f);
        m_ground = sum(m_ground, ground, 1.0f);
        m_friction += friction;
        m_blocked = m_blocked && blocked;
        ++m_wheels;
    }

    bool any() const { return m_wheels > 0; }

    // The friction to add to that of the wheels, so that the hull stands after this step. pushes: all other accelerations; left:
    // the gravity among them that the wheels leave out. One that slides on wheels that stand still gets that much, until it is slow
    // enough to be held. One that rolls gets nothing. Never more than what tracks hold in the shipped game.
    Vec3 holds(const Vec3& speed, const Vec3& pushes, const Vec3& left, const Vec3& friction, float dt) const
    {
        const Vec3 none = {0.0f, 0.0f, 0.0f};
        const float length = std::sqrt(dot(m_normal, m_normal));
        if (m_wheels < 1 || !(length > 1e-3f) || !(dt > 0.0f))
            return none;
        const float each = 1.0f / static_cast<float>(m_wheels);
        const Vec3 normal = sum(none, m_normal, 1.0f / length);
        const Vec3 slides = along(sum(speed, m_ground, -each), normal);
        const float fast = std::sqrt(dot(slides, slides));
        if (!(fast < kRolls) && !m_blocked)
            return none;
        const float stands = fast < 0.5f * kRolls ? 1.0f : fast < kRolls ? 2.0f * (1.0f - fast / kRolls) : 0.0f;
        const Vec3 next = sum(slides, along(sum(pushes, friction, 1.0f), normal), dt);
        const Vec3 own = along(friction, normal);
        Vec3 whole = sum(own, next, -stands / dt);
        if (m_blocked)
            whole = sum(whole, along(left, normal), stands - 1.0f);
        const float most = std::fmax(2.25f * 9.82f * m_friction * each * std::fmax(normal.y, 0.0f), std::sqrt(dot(own, own)));
        const float asks = std::sqrt(dot(whole, whole));
        if (!(asks < 1e6f))
            return none;
        if (asks > most)
            whole = sum(none, whole, most / asks);
        return sum(whole, own, -1.0f);
    }

private:
    static constexpr float kRolls = 0.3f;       // m/s: faster than any vehicle creeps, slower than any is driven

    static float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    static Vec3 sum(const Vec3& a, const Vec3& b, float share) { return {a.x + b.x * share, a.y + b.y * share, a.z + b.z * share}; }
    static Vec3 along(const Vec3& a, const Vec3& normal) { return sum(a, normal, -dot(a, normal)); }

    Vec3  m_normal = {0.0f, 0.0f, 0.0f}, m_ground = {0.0f, 0.0f, 0.0f};
    float m_friction = 0.0f;
    int   m_wheels = 0;
    bool  m_blocked = true;
};

} // namespace world
} // namespace hfe
} // namespace dice

#endif // PHYSICS_STANDINGHOLD_H
