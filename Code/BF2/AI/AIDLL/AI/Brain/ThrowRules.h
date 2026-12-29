#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md, "What he throws". Where something that is thrown or lobbed is when it goes off, with what
// it bounces off on the way, and which way it has to leave for that to be where he wants it. The flight is the engine's own
// (PointPhysicsNode, RotationalPointResponsePhysics); `yard(from, to, first)` tells what is in the way. Code/Tests/throw_rules.cpp.

#include <algorithm>
#include <cmath>

#include "../../../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

struct Flight
{
    float speed;                            // m/s as it leaves
    float gravity;                          // m/s2, negative
    float drag;                             // of its speed, each second
    float life;                             // seconds until it goes off by itself
    bool bounces;                           // or it goes off at the first thing it touches
    float elasticity, friction;             // its own
    float builds;                           // seconds he holds it back for all that speed; 0: it always leaves that fast
};

struct Surface
{
    Vec3 at = {0.0f, 0.0f, 0.0f}, normal = {0.0f, 1.0f, 0.0f};
    float elasticity = 0.0f, friction = 1.0f;
    bool water = false;
};

struct Landing
{
    Vec3 at = {0.0f, 0.0f, 0.0f};           // where it goes off
    float time = 0.0f;                      // seconds after it left
    float top = 0.0f;                       // metres above where it left
    int bounces = 0;                        // what it touched
    bool inAir = false;                     // it touched nothing at all
    bool rests = false;                     // it lay still by then
};

namespace throwing {

inline float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 along(const Vec3& a, const Vec3& way, float by)
{
    const Vec3 r = {a.x + way.x * by, a.y + way.y * by, a.z + way.z * by};
    return r;
}
inline float distance(const Vec3& a, const Vec3& b)
{
    const Vec3 d = along(a, b, -1.0f);
    return std::sqrt(dot(d, d));
}

// How high it is once it has gone `far` metres over the ground, with that elevation. Far below where it never gets that far.
inline float heightAt(const Flight& flight, float far, float elevation)
{
    const float over = std::cos(elevation) * flight.speed, up = std::sin(elevation) * flight.speed;
    if (over < 0.01f)
        return -1e6f;
    if (flight.drag < 0.001f)
    {
        const float time = far / over;
        return up * time + 0.5f * flight.gravity * time * time;
    }
    const float left = 1.0f - far * flight.drag / over;
    if (left < 0.0001f)
        return -1e6f;
    const float time = -std::log(left) / flight.drag;
    return (up - flight.gravity / flight.drag) / flight.drag * (1.0f - left) + flight.gravity * time / flight.drag;
}

} // namespace throwing

// The two elevations that get it `far` metres away and `up` metres higher, in radians, if nothing is in the way. False: out of reach.
inline bool elevations(const Flight& flight, float far, float up, float& low, float& high)
{
    using throwing::heightAt;
    if (flight.speed < 1.0f || far < 0.1f)
        return false;
    float from = -1.4f, to = 1.55f;         // it gets highest there at one elevation, and less and less on either side
    for (int i = 0; i < 40; ++i)
    {
        const float a = from + (to - from) * 0.382f, b = from + (to - from) * 0.618f;
        if (heightAt(flight, far, a) < heightAt(flight, far, b))
            from = a;
        else
            to = b;
    }
    const float best = (from + to) * 0.5f;
    if (heightAt(flight, far, best) < up)
        return false;
    for (int side = 0; side < 2; ++side)
    {
        float in = best, out = side ? 1.565f : -1.5f;
        for (int i = 0; i < 24; ++i)
        {
            const float middle = (in + out) * 0.5f;
            (heightAt(flight, far, middle) >= up ? in : out) = middle;
        }
        (side ? high : low) = in;
    }
    return true;
}

// `heading`: flat, of length one.
inline Vec3 leaves(const Vec3& heading, float elevation, float speed)
{
    const float over = std::cos(elevation) * speed;
    const Vec3 r = {heading.x * over, std::sin(elevation) * speed, heading.z * over};
    return r;
}

// The whole flight. Steps of a tick, a look at what is in the way every third.
template <class Yard>
Landing fly(const Flight& flight, const Vec3& from, Vec3 speed, Yard& yard)
{
    using namespace throwing;
    const float kTick = 1.0f / 30.0f;
    const float kBounces = 2.0f;            // m/s into what it touches: slower than that it stays there (kBounceSpeed)
    Landing end;
    Vec3 at = from, seen = from, ground = {0.0f, 1.0f, 0.0f};
    float grip = 1.0f;
    bool rolls = false;
    const int ticks = static_cast<int>(std::min(flight.life, 20.0f) / kTick + 0.5f);
    for (int tick = 1; tick <= ticks; ++tick)
    {
        end.time = tick * kTick;
        const Vec3 was = speed;
        if (rolls)
        {
            // Down the slope it lies on, and slower for what it rolls over (kRollFactor, kRollMinimum).
            const float into = flight.gravity * ground.y;
            const Vec3 pull = {-ground.x * into, flight.gravity - ground.y * into, -ground.z * into};
            speed = along(speed, pull, kTick);
            const float fast = std::sqrt(dot(speed, speed)), slower = std::max(0.3f * grip, 0.02f) * -into * kTick;
            if (fast <= slower)
            {
                end.rests = true;
                end.time = flight.life;     // there it lies until then
                break;
            }
            speed = along(speed, speed, -slower / fast);
        }
        else
        {
            speed = along(speed, speed, -flight.drag * kTick);
            speed.y += flight.gravity * kTick;
        }
        at = along(at, along(was, speed, 1.0f), 0.5f * kTick);
        end.top = std::max(end.top, at.y - from.y);
        if (tick % 3 && tick != ticks)
            continue;
        Surface first;
        if (yard(seen, at, first))
        {
            ++end.bounces;
            // As fast as it was when it touched, not as it would be by now: else each little hop gives it something.
            const float whole = distance(seen, at), late = whole > 0.0f ? (1.0f - std::min(1.0f, distance(seen, first.at) / whole)) * 3.0f * kTick : 0.0f;
            if (!rolls)
                speed.y -= flight.gravity * late;
            if (dot(first.normal, speed) > 0.0f)
                first.normal = along(Vec3{0.0f, 0.0f, 0.0f}, first.normal, -1.0f);
            at = along(first.at, first.normal, 0.02f);
            if (!flight.bounces || first.water)
            {
                end.time -= kTick;
                break;
            }
            const float into = dot(speed, first.normal);
            const float friction = std::max(0.0f, std::min(1.0f, 0.5f * (flight.friction + first.friction)));
            const Vec3 flat = along(speed, first.normal, -into);
            const Vec3 kept = along(flat, flat, -friction);
            if (into < -kBounces)
            {
                speed = along(kept, first.normal, -into * 0.5f * (flight.elasticity + first.elasticity));
                rolls = false;
            }
            else if (first.normal.y > 0.5f)
            {
                speed = rolls ? flat : kept;
                ground = first.normal;
                grip = friction;
                rolls = true;
            }
            else
                speed = kept;
        }
        else if (rolls)
        {
            Surface under;
            if (yard(along(at, ground, 0.05f), along(at, ground, -0.25f), under) && under.normal.y > 0.5f)
            {
                at = along(under.at, under.normal, 0.02f);
                speed = along(speed, under.normal, -dot(speed, under.normal));
                ground = under.normal;
            }
            else
                rolls = false;              // over an edge
        }
        seen = at;
    }
    end.at = at;
    end.inAir = end.bounces == 0;
    return end;
}

// Which way to throw, and how hard. He takes the arc that is most like what a man would do, and the next when something is in its
// way or it does not end there; each is made shorter by as much as it goes on after it came down. Off a wall when no arc gets there.
// One flight at a time, so that it costs little in any one tick.
class ThrowSearch
{
public:
    // `good`: metres beside the place that will do. `clear`: metres it has to go off away from himself.
    void start(const Flight& flight, const Vec3& from, const Vec3& at, float good, float clear)
    {
        *this = ThrowSearch();
        m_flight = flight;
        m_from = from;
        m_at = at;
        m_good = good;
        m_clear = clear;
        m_far = std::sqrt((at.x - from.x) * (at.x - from.x) + (at.z - from.z) * (at.z - from.z));
        m_done = m_far < 0.5f;
        if (!m_done)
            list();
        m_done = m_done || m_arcs == 0;
        begin();
    }

    bool done() const { return m_done; }
    bool found() const { return m_done && m_miss <= m_good; }
    const Landing& landing() const { return m_best; }
    float miss() const { return m_miss; }
    const Vec3& goal() const { return m_at; }
    const Vec3& from() const { return m_from; }
    const Flight& flight() const { return m_flight; }
    float share() const { return m_arc.share; }     // of its speed
    float held() const { return m_arc.share < 1.0f ? m_arc.share * m_flight.builds : 0.0f; }    // seconds
    bool steep() const { return m_arc.steep; }
    bool aside() const { return m_turn != 0.0f; }
    int flights() const { return m_flights; }

    // Which way it leaves from where he stands now. While he still looks: the first arc he thinks of. `share`: with how much of its speed,
    // when it has turned out otherwise than he meant; 0: as he meant.
    bool way(const Vec3& from, Vec3& out, float share = 0.0f) const
    {
        const bool knows = m_miss < 1e8f;
        const Vec3 aim = knows ? m_aim : m_at;
        const float x = aim.x - from.x, z = aim.z - from.z, far = std::sqrt(x * x + z * z);
        float low = 0.0f, high = 0.0f;
        if (far < 0.1f || !elevations(at(share > 0.0f ? share : knows ? m_arc.share : m_list[0].share), far, aim.y - from.y, low, high))
            return share > 0.0f && way(from, out);
        const Vec3 heading = {x / far, 0.0f, z / far};
        out = leaves(heading, (knows ? m_arc.steep : m_list[0].steep) ? high : low, 1.0f);
        return true;
    }

    // `most` flights further.
    template <class Yard>
    void step(int most, Yard& yard)
    {
        for (; most > 0 && !m_done; --most)
            tryOne(yard);
    }

private:
    enum { kMostArcs = 8, kArcTries = 4, kTurns = 10, kReaches = 3, kWide = kTurns * kReaches, kNear = 8 };
    struct Arc { float share; bool steep; float odd; };

    Flight at(float share) const
    {
        Flight slower = m_flight;
        slower.speed *= share;
        return slower;
    }

    // The arcs that get that far, the one that leaves about thirty degrees up first.
    void list()
    {
        static const float kShares[] = {1.0f, 0.85f, 0.7f, 0.6f, 0.5f, 0.4f, 0.3f};
        Arc all[2 * sizeof(kShares) / sizeof(kShares[0])];
        int count = 0;
        for (std::size_t i = 0; i < sizeof(kShares) / sizeof(kShares[0]) && (i == 0 || m_flight.builds > 0.0f); ++i)
        {
            float up[2] = {0.0f, 0.0f};
            if (!elevations(at(kShares[i]), m_far, m_at.y - m_from.y, up[0], up[1]))
                continue;
            for (int steep = 0; steep < 2; ++steep)
            {
                // What is still up when it goes off is no use to him, and he is never that exact: down with time to spare.
                const float over = std::cos(up[steep]) * m_flight.speed * kShares[i];
                // Nor does anybody send it up as high as a tower to get it over a wall.
                const float climbs = std::sin(up[steep]) * m_flight.speed * kShares[i], top = up[steep] > 0.0f ? climbs * climbs * -0.5f / m_flight.gravity : 0.0f;
                if (up[steep] > 1.45f || up[steep] < -1.1f || m_far > over * m_flight.life * (steep ? 0.85f : 1.0f) || (steep && top > 7.0f + m_far * 0.3f))
                    continue;
                all[count].share = kShares[i];
                all[count].steep = steep != 0;
                all[count++].odd = std::fabs(up[steep] - 0.5f);
            }
        }
        std::sort(all, all + count, [](const Arc& a, const Arc& b) { return a.odd < b.odd; });
        m_arcs = std::min(count, static_cast<int>(kMostArcs));
        std::copy(all, all + m_arcs, m_list);
    }

    void begin()
    {
        m_try = 0;
        m_reach = m_far * (m_flight.bounces ? 0.8f : 1.0f);
    }

    template <class Yard>
    void tryOne(Yard& yard)
    {
        static const float kTurn[kTurns] = {0.2f, -0.2f, 0.45f, -0.45f, 0.7f, -0.7f, 0.95f, -0.95f, 1.2f, -1.2f};
        static const float kReach[kReaches] = {1.2f, 1.8f, 2.5f};
        const bool aside = m_stage >= m_arcs;
        float turn = 0.0f;
        if (aside && m_try < kWide)
        {
            turn = kTurn[m_try / kReaches];
            m_reach = m_far * kReach[m_try % kReaches];
        }
        else if (aside)                         // closer and closer around the best of these
        {
            static const float kAround[4][2] = {{1.0f, 0.0f}, {-1.0f, 0.0f}, {0.0f, 1.0f}, {0.0f, -1.0f}};
            const float* const around = kAround[(m_try - kWide) % 4];
            const float by = m_try - kWide < 4 ? 1.0f : 0.5f;
            turn = m_turn + around[0] * 0.1f * by;
            m_reach = throwing::distance(m_aim, Vec3{m_from.x, m_aim.y, m_from.z}) + around[1] * 0.2f * m_far * by;
        }
        static const Arc kHard = {1.0f, false, 0.0f};      // a wall takes most of it away
        const Arc arc = aside ? kHard : m_list[m_stage];
        const Flight flight = at(arc.share);
        const float ox = (m_at.x - m_from.x) / m_far, oz = (m_at.z - m_from.z) / m_far, c = std::cos(turn), s = std::sin(turn);
        const Vec3 heading = {ox * c - oz * s, 0.0f, ox * s + oz * c};
        const Vec3 aim = {m_from.x + heading.x * m_reach, m_at.y, m_from.z + heading.z * m_reach};
        float low = 0.0f, high = 0.0f;
        if (!elevations(flight, m_reach, aim.y - m_from.y, low, high))
        {
            next(true);
            return;
        }
        ++m_flights;
        const Landing end = fly(flight, m_from, leaves(heading, arc.steep ? high : low, flight.speed), yard);
        const float miss = missOf(end, yard);
        if (miss < m_miss)
        {
            m_miss = miss;
            m_best = end;
            m_aim = aim;
            m_arc = arc;
            m_turn = turn;
        }
        if (miss <= m_good * 0.5f)
        {
            m_done = true;
            return;
        }
        // As much shorter as it went too far, or the other way round.
        const float went = (end.at.x - m_from.x) * heading.x + (end.at.z - m_from.z) * heading.z;
        const float reach = std::max(1.0f, std::min(m_reach - (went - m_far) * 0.8f, m_far * 2.0f));
        const bool stuck = std::fabs(reach - m_reach) < 0.3f;
        if (!aside)
            m_reach = reach;
        next(stuck);
    }

    void next(bool stuck)
    {
        ++m_try;
        const bool aside = m_stage >= m_arcs;
        if (aside ? m_try < kWide || (m_turn != 0.0f && m_miss < m_good * 3.0f && m_try < kWide + kNear) : !stuck && m_try < kArcTries)
            return;
        // Something that will do is thrown as it is; a wall is for when there is no other way, and for what comes back from it.
        if (m_miss <= m_good || aside || (m_stage + 1 == m_arcs && !m_flight.bounces))
        {
            m_done = true;
            return;
        }
        ++m_stage;
        begin();
    }

    // How far beside it. What goes off too close to who threw it, or with something between it and the place, will not do.
    template <class Yard>
    float missOf(const Landing& end, Yard& yard) const
    {
        if (throwing::distance(end.at, m_from) < m_clear)
            return 1e9f;
        const float miss = throwing::distance(end.at, m_at);
        Surface between;
        const Vec3 a = {end.at.x, end.at.y + 0.3f, end.at.z}, b = {m_at.x, m_at.y + 0.6f, m_at.z};
        return miss <= m_good && miss > 0.5f && yard(a, b, between) ? m_good + miss : miss;
    }

    Flight m_flight = {0.0f, 0.0f, 0.0f, 0.0f, false, 0.0f, 0.0f, 0.0f};
    Vec3 m_from = {0.0f, 0.0f, 0.0f}, m_at = {0.0f, 0.0f, 0.0f}, m_aim = {0.0f, 0.0f, 0.0f};
    Landing m_best;
    Arc m_list[kMostArcs] = {}, m_arc = {1.0f, false, 0.0f};
    float m_good = 0.0f, m_clear = 0.0f, m_far = 0.0f, m_reach = 0.0f, m_miss = 1e9f, m_turn = 0.0f;
    int m_arcs = 0, m_stage = 0, m_try = 0, m_flights = 0;
    bool m_done = true;
};

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
