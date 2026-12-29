#pragma once
// [CHOSEN, not recovered] docs/bot-soldiers.md: rules for what a soldier carries besides his gun, that need nothing from the
// engine. Tested by Code/Tests/bot_soldier_rules.cpp.

#include "BrainRules.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

// ---- where to lay a mine

struct MineSpot
{
    float width = 8.0f;                     // metres from side to side where whoever comes has to pass
    float before = 20.0f;                   // metres of their way left from there to the place that is kept
    float walk = 10.0f;                     // metres he has to go
    float other = 100.0f;                   // metres to the nearest mine of his side
    bool seen = false;                      // somebody they know of looks at it
};

struct MineRules
{
    float narrow = 3.0f, wide = 14.0f;      // of a passage: the best there is, and where nobody is sure to step on it
    float nearest = 8.0f, furthest = 45.0f; // metres before the place
    float apart = 6.0f;
    float walks = 60.0f;                    // metres he goes for it at most
};

inline MineRules mineRules(bool vehicles, float apart)
{
    MineRules rules;
    if (vehicles)
    {
        rules.narrow = 5.0f;
        rules.wide = 22.0f;
        rules.nearest = 22.0f;
        rules.furthest = 80.0f;
        rules.walks = 80.0f;
    }
    rules.apart = apart;
    return rules;
}

// 0..1; 0 = not there.
inline float mineSpotScore(const MineSpot& spot, const MineRules& rules)
{
    if (spot.other < rules.apart || spot.before < rules.nearest || spot.before > rules.furthest || spot.walk > rules.walks || spot.seen)
        return 0.0f;
    const float narrow = 0.15f + 0.85f * curve(spot.width, rules.wide, rules.narrow);
    // Not at the door of the place, not a street away from it.
    const float middle = rules.nearest + (rules.furthest - rules.nearest) * 0.3f;
    const float depth = 0.5f + 0.5f * (spot.before < middle ? curve(spot.before, rules.nearest * 0.5f, middle)
                                                            : curve(spot.before, rules.furthest * 1.2f, middle));
    const float near = 0.4f + 0.6f * curve(spot.walk, rules.walks, 5.0f);
    const float s[] = {narrow, depth, near};
    return together(s);
}

// ---- a charge that waits for somebody

struct AmbushFacts
{
    float enemy = 1000.0f;                  // metres from the charge to the nearest enemy he or his squad sees now
    float friendly = 1000.0f;               // to the nearest of his own, himself not counted
    float own = 1000.0f;                    // to himself
    bool hidden = false;                    // something stands between it and him
    int enemies = 0;                        // within reach of it
    float waited = 0.0f;                    // seconds one has been within reach
};

// Whether he sets it off: they are on it, nobody of his is, and he does not go with them. A second or so for more of them.
inline bool setsOff(const AmbushFacts& facts, float reach)
{
    if (facts.enemies < 1 || facts.enemy > reach || facts.friendly < reach * 1.5f || facts.own < reach * (facts.hidden ? 1.4f : 2.2f))
        return false;
    return facts.enemies > 1 || facts.waited > 0.7f || facts.enemy < reach * 0.45f;
}

// ---- a key that is pressed for a moment, then let go for another

struct KeyPress
{
    double since = -1000.0;
    bool down = false;
    int count = 0;

    // Whether it is down now; `may` false lets go and begins anew.
    bool at(double time, bool may, double holds, double rests)
    {
        if (!may || time < since - 1.0)
        {
            down = false;
            since = time - rests;
            return false;
        }
        if (time - since >= (down ? holds : rests))
        {
            down = !down;
            since = time;
            count += down ? 1 : 0;
        }
        return down;
    }
};

// ---- fire at where somebody was last seen

struct SuppressFacts
{
    float unseen = 1000.0f;                 // seconds since anybody of the squad saw him
    float away = 1000.0f;                   // metres
    bool sure = true;                       // somebody saw him there; false: his fire came from there
    bool covers = false;                    // the others move, or one of them lies there: that is what the fire is for
    bool flanked = false;                   // one of them goes round to him: as long as that takes (HuntBrain.h)
    bool clear = true;                      // his rounds get there, or into what the man hides behind
    bool blocked = false;                   // one of his own is in the way
    float left = 1.0f;                      // rounds in the gun and in his pouches, in magazines
    float heat = 0.0f;
};

struct SuppressGun
{
    bool fit = false;                       // for this at all: neither a launcher nor a scope nor a pistol
    bool belt = false;                      // what is made for it
    float range = 100.0f;
};

// A thing that lies there, which the mod points out: how well he is on it before he pulls, as the cosine. Within its size, no finer than a rifle is held.
inline float onThing(float radius, float metres)
{
    const float size = std::min(std::max(radius, 0.08f), 0.5f) / std::max(metres, 1.0f);
    return std::cos(std::min(std::max(size, 0.005f), 0.07f));
}

// When he leaves it alone: bursts he fired that did nothing to it, seconds since it last lost something.
inline bool leavesThing(int bursts, double seconds) { return bursts >= 6 || seconds > 12.0; }

// Seconds of fire he gives it, 0 = none.
inline float suppressFor(const SuppressFacts& facts, const SuppressGun& gun, float shortest, float longest, float discipline)
{
    if (!gun.fit || !facts.clear || facts.blocked || facts.away > gun.range || facts.away < 6.0f || facts.heat > 0.85f)
        return 0.0f;
    if (facts.left < (gun.belt ? 0.5f : facts.covers ? 1.3f : 1.8f))
        return 0.0f;                        // the last magazine is for whom he sees
    if (!facts.sure && !gun.belt && !facts.covers)
        return 0.0f;
    const float remembers = facts.flanked ? 45.0f : facts.covers ? 9.0f : gun.belt ? 7.0f : 4.0f;
    if (facts.unseen > remembers)
        return 0.0f;
    const float lasts = facts.covers || gun.belt ? longest : shortest + (longest - shortest) * 0.35f * (1.0f - discipline);
    return lasts * (0.6f + 0.4f * curve(facts.unseen, remembers, 0.0f));
}

// How much a round that passes presses, by what fires it: 1 for a rifle.
inline float roundWeight(float againstLight, float againstHeavy, float blast, int magazine, float reach)
{
    if (blast > 0.5f || againstHeavy >= 2.0f)
        return 2.4f;                        // a cannon
    if (againstHeavy > 0.0f && magazine >= 40)
        return 2.0f;                        // a heavy machine gun
    if (reach >= 170.0f && magazine <= 20)
        return 1.7f;                        // one round, but somebody has aimed it
    if (magazine >= 60)
        return 1.25f;
    return reach <= 40.0f ? 0.6f : againstLight > 0.0f ? 1.0f : 0.8f;
}

// ---- blinded

// Seconds a flash blinds at `away` metres of its `radius`; 0 = it does not. As it does a player: from `shortest` at the edge.
inline float blindFor(float away, float radius, float shortest, float longest)
{
    if (!(radius > 0.0f) || away >= radius)
        return 0.0f;
    return shortest + (longest - shortest) * (1.0f - away / radius);
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
