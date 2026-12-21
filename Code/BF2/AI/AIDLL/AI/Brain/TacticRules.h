#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md: how the leader of a squad goes about its mission; nothing here needs the engine.
// Tested by Code/Tests/bot_brain_rules.cpp.

#include <cmath>
#include <vector>

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

// ---- how it takes a place that is defended

enum Tactic
{
    TacticStraight,                         // there is nobody: at once, by the shortest way
    TacticGather,                           // to a place to start from, then all of them together
    TacticSupport,                          // the same, and half of them shoot from there while the others go
    kTactics
};

inline const char* tacticName(int tactic)
{
    static const char* const names[kTactics] = {"straight on", "gathers, then goes", "one half covers the other"};
    return tactic >= 0 && tactic < kTactics ? names[tactic] : "?";
}

struct TacticFacts
{
    int members = 0;                        // on foot and together
    bool defended = false;                  // it is theirs, or some of them have been seen there
    float left = 0.0f;                      // metres to it
};

inline Tactic tacticFor(const TacticFacts& in)
{
    if (!in.defended || in.members < 2 || in.left < 40.0f)
        return TacticStraight;
    return in.members >= 4 ? TacticSupport : TacticGather;
}

// ---- where it starts from

// The angle between two directions, 0 to pi.
inline float apartBy(float a, float b)
{
    const float pi = 3.14159265f;
    float off = std::fmod(std::fabs(a - b), 2.0f * pi);
    return off > pi ? 2.0f * pi - off : off;
}

struct DoorFacts
{
    float metres = 0.0f;                    // to it, and on to the place
    float straight = 0.0f;                  // by the shortest way
    bool seen = false;                      // from the place, or by one of them who is known
    float repelled = 4.0f;                  // the angle from where one of our squads was beaten back lately; > pi: nowhere
    float others = 4.0f;                    // from where another squad of ours is starting
};

// Seconds it costs: the lowest is the best. A way round of more than two thirds is none.
inline float doorCost(const DoorFacts& in)
{
    const float runs = 4.0f, more = in.metres - in.straight;
    if (more > 40.0f && more > in.straight * 0.66f)
        return 1e6f;
    return more / runs + (in.seen ? 10.0f : 0.0f) + (in.repelled < 0.9f ? 25.0f : 0.0f) + (in.others < 0.7f ? 8.0f : 0.0f);
}

// ---- when it goes

struct StartFacts
{
    int members = 0, there = 0;             // there: at the place it starts from
    float waited = 0.0f;                    // seconds since the first one got there
    bool pressed = false;                   // somebody shoots at them there
    float armour = -1.0f;                   // seconds until one of ours with armour is there too, < 0: none comes
};

struct StartRules
{
    float share = 0.7f, longest = 12.0f;    // of them, and seconds
    float forArmour = 20.0f;                // seconds it waits for a tank at most
};

inline bool starts(const StartFacts& in, const StartRules& rules)
{
    if (!in.there)
        return false;
    if (in.pressed && in.waited > 2.0f)
        return true;
    if (in.armour > 1.0f && in.waited < rules.forArmour)
        return false;
    return in.there >= static_cast<int>(std::ceil(rules.share * in.members)) || in.waited > rules.longest;
}

// ---- what he has to fetch

struct SupplyNeed
{
    float ammo = 1.0f, health = 1.0f;       // 0..1
    float lowAmmo = 0.25f, lowHealth = 0.4f;
};

// Whether that much out of his way is worth it: further the worse off he is.
inline bool worthSupply(const SupplyNeed& in, bool hasAmmo, bool heals, float out)
{
    float most = 0.0f;
    if (hasAmmo && in.ammo < in.lowAmmo)
        most = 40.0f + 80.0f * (1.0f - in.ammo / in.lowAmmo);
    if (heals && in.health < in.lowHealth)
    {
        const float reach = 30.0f + 60.0f * (1.0f - in.health / in.lowHealth);
        most = reach > most ? reach : most;
    }
    return most > 0.0f && out <= most;
}

// ---- what is on top of the mission

enum OrderKind
{
    OrderSecure,                            // the flag just taken, for a moment
    OrderGather,                            // at the place it starts from
    OrderSupply,                            // ammunition, or somebody who heals
    kOrders
};

inline const char* orderName(int kind)
{
    static const char* const names[kOrders] = {"secures the flag", "gathers", "resupplies"};
    return kind >= 0 && kind < kOrders ? names[kind] : "?";
}

struct Order
{
    OrderKind kind = OrderSecure;
    double since = 0.0, until = 0.0;        // each of them ends by itself
};

// The mission comes back once what was on top of it is over. The last one given counts; one of a kind at most.
class Orders
{
public:
    void push(OrderKind kind, double time, double seconds)
    {
        drop(kind);
        const Order order = {kind, time, time + seconds};
        m_all.push_back(order);
    }
    void drop(OrderKind kind)
    {
        for (std::size_t i = m_all.size(); i-- > 0;)
            if (m_all[i].kind == kind)
                m_all.erase(m_all.begin() + i);
    }
    // What counts now; 0: the mission itself.
    const Order* top(double time)
    {
        for (std::size_t i = m_all.size(); i-- > 0;)
            if (time >= m_all[i].until || time < m_all[i].since)
                m_all.erase(m_all.begin() + i);
        return m_all.empty() ? 0 : &m_all.back();
    }
    bool has(OrderKind kind) const
    {
        for (std::size_t i = 0; i < m_all.size(); ++i)
            if (m_all[i].kind == kind)
                return true;
        return false;
    }
    void clear() { m_all.clear(); }

private:
    std::vector<Order> m_all;
};

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
