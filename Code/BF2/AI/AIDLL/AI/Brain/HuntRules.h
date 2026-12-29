#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md, "Whoever does not show himself any more". Plain arithmetic: Code/Tests/bot_soldier_rules.cpp.

#include <algorithm>
#include <cmath>

#include "BrainRules.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

struct HuntFacts
{
    float away = 1000.0f;                   // metres to where he was seen last
    float unseen = 0.0f;                    // seconds since any of us saw him
    float idle = 0.0f;                      // seconds since he had anybody in sight himself
    float pressure = 0.0f;
    int mates = 0;                          // of his squad around him
    int after = 0;                          // of ours who go after the same man already
    bool contested = false;                 // he keeps them from taking the flag
};

struct HuntRules
{
    float within = 45.0f;                   // metres
    float after = 6.0f, longest = 40.0f;    // seconds
    int most = 2;
};

// Whether one goes after him: the bold sooner than the careful, and alone if need be; else about half of those who are there. `drive` 0..1.
inline bool goesAfter(const HuntFacts& in, const HuntRules& rules, float drive)
{
    const float patience = rules.after * (in.contested ? 0.6f : 1.5f - clamp01(drive));
    if (in.away < 3.0f || in.away > rules.within || in.unseen < patience || in.unseen > rules.longest || in.idle < patience * 0.5f || in.pressure > 0.45f)
        return false;
    const int spare = in.contested || drive > 0.7f ? std::max(in.mates, 1) : in.mates;
    return in.after < std::min(rules.most, (spare + 1) / 2);
}

// Where something is `time` seconds after it has left `from` that way with that speed; `gravity` is negative.
inline Vec3 onArc(const Vec3& from, const Vec3& way, float speed, float gravity, float time)
{
    const Vec3 at = {from.x + way.x * speed * time, from.y + way.y * speed * time + 0.5f * gravity * time * time, from.z + way.z * speed * time};
    return at;
}

// Whether that is the place for a grenade, by what it touches first: `away` metres from who throws it, `miss` from what it is meant for.
inline bool landsWell(float away, float miss, float blast)
{
    return away > blast + 1.5f && miss < std::max(4.0f, blast * 0.65f);
}

// Whether somebody who goes straight from `from` to `to` comes within `radius` of `point` in the next `metres` of his way.
inline bool comesBy(const Vec3& from, const Vec3& to, const Vec3& point, float radius, float metres)
{
    const float x = to.x - from.x, z = to.z - from.z, way = std::sqrt(x * x + z * z);
    float along = way > 0.1f ? ((point.x - from.x) * x + (point.z - from.z) * z) / way : 0.0f;
    along = std::max(0.0f, std::min(along, std::min(way, metres)));
    const float share = way > 0.1f ? along / way : 0.0f, dx = from.x + x * share - point.x, dz = from.z + z * share - point.z;
    return dx * dx + dz * dz < radius * radius;
}

// Whether a flag goes the way of `side`: `counter` 0..1 as the game counts it, `change` since the last look, `owner` 0 for nobody's. When it does
// not although some of them are at it, somebody else is there too, seen or not.
inline bool goesWell(int owner, int side, float counter, float change)
{
    if (owner == side)
        return change > 0.0f || (counter > 0.999f && change >= 0.0f);
    return owner ? change < 0.0f : change != 0.0f;
}

// Whether they look for one nobody has seen, `still` seconds after the flag went their way last; `after`: Hunt.search.
inline bool looksNow(float still, float after)
{
    return after > 0.0f && still >= after && std::fmod(still - after, 120.0f) < 60.0f;
}

// A grenade at where he hides, `after` seconds (0: never) after he was seen: later than that he is somewhere else. `least` and `most`: how
// far the weapon goes, `blast` its radius.
inline bool lobs(float away, float unseen, float least, float most, float blast, float after)
{
    return after > 0.0f && unseen >= after && unseen <= after + 10.0f && away >= std::max(least, blast + 1.0f) && away <= most;
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
