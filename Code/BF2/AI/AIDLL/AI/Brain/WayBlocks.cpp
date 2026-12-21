// [CHOSEN, not recovered] docs/bot-brain.md

#include "WayBlocks.h"

#include <algorithm>
#include <cmath>
#include <map>

#include "BrainLog.h"
#include "BrainRules.h"
#include "../Navmesh/NavmeshSystem.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

namespace {

const double kSettles = 3.0;                // seconds until the mesh goes round what has come to stand there
const int kRays = 24;
const unsigned int kAsksFor = 0x30000;      // the ways looked for here; those of the rides are below
const float kKeeps[3] = {1.2f, 1.6f, 2.0f}; // metres each body keeps from a wall: jeep, armour, tank

struct Judged
{
    Vec3 at = {0.0f, 0.0f, 0.0f}, forward = {0.0f, 0.0f, 1.0f};
    double since = 0.0;
    int body = BodyTank;                    // each of them for itself: what is too narrow for a tank anyway may be a way for a jeep
    bool asks = false, done = false;
    Vec3 sides[2] = {{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}};
    WayBlock block;
};

std::map<unsigned int, Judged> judged;      // by object
std::vector<WayBlock> known;

Vec3 middleOf(const NavmeshVehicle& one)
{
    const float along = (one.high.z + one.low.z) * 0.5f, across = (one.high.x + one.low.x) * 0.5f;
    const Vec3 at = {one.at.x + one.forward.x * along + one.right.x * across, one.at.y + one.forward.y * along + one.right.y * across,
                     one.at.z + one.forward.z * along + one.right.z * across};
    return at;
}

bool standsStill(const NavmeshVehicle& one)
{
    return one.driver < 0 && std::fabs(one.speed.x) + std::fabs(one.speed.z) < 0.3f;
}

// Whether one gets from there right up to it: behind the wall of an archway there is ground too, but it leads nowhere near.
bool touches(const WayBlock& block, const Vec3& forward, int body, const NavmeshSpot& from)
{
    const float x = from.at.x - block.at.x, z = from.at.z - block.at.z, away = std::max(0.1f, std::sqrt(x * x + z * z));
    const float along = std::fabs(x * forward.x + z * forward.z) / away, across = std::fabs(x * forward.z - z * forward.x) / away;
    const float hull = std::min(block.reach / std::max(along, 0.01f), block.half / std::max(across, 0.01f));
    NavmeshSpot end;
    const Vec3 middle = {block.at.x, from.at.y, block.at.z};
    return NavmeshSystem::instance().ways(body).straight(from, middle, false, end) || flat(end.at, block.at) < hull + kKeeps[body - BodyJeep] + 1.2f;
}

// The ground round it, in parts that hang together: true with two of them, and the middles of the two that lie furthest apart.
bool splits(const WayBlock& block, const Vec3& forward, int body, Vec3 (&sides)[2])
{
    const NavmeshStore& store = NavmeshSystem::instance().store(body);
    const NavmeshWays& ways = NavmeshSystem::instance().ways(body);
    const float ring = std::sqrt(block.half * block.half + block.reach * block.reach) + kKeeps[body - BodyJeep] + 0.8f;
    NavmeshSpot spots[kRays];
    bool on[kRays], joined[kRays];          // `joined`: with the next one
    for (int i = 0; i < kRays; ++i)
    {
        const float angle = 6.2831853f * i / kRays;
        const Vec3 at = {block.at.x + std::sin(angle) * ring, block.at.y, block.at.z + std::cos(angle) * ring};
        on[i] = store.find(at, 0.8f, 3.0f, 3.0f, -1, spots[i]) && touches(block, forward, body, spots[i]);
    }
    int breaks = 0, first = 0;
    for (int i = 0; i < kRays; ++i)
    {
        const int next = (i + 1) % kRays;
        NavmeshSpot end;
        joined[i] = on[i] && on[next] && ways.straight(spots[i], spots[next].at, false, end);
        if (!joined[i])
        {
            ++breaks;
            first = next;
        }
    }
    if (breaks < 2)
        return false;
    std::vector<int> middles;               // of the parts
    for (int i = 0; i < kRays;)
    {
        int length = 1;
        const int start = (first + i) % kRays;
        while (i + length < kRays && joined[(start + length - 1) % kRays])
            ++length;
        if (on[start] && length >= 2)
            middles.push_back((start + length / 2) % kRays);
        i += length;
    }
    int apart = 0;
    for (std::size_t i = 0; i < middles.size(); ++i)
        for (std::size_t j = i + 1; j < middles.size(); ++j)
        {
            const int turn = std::abs(middles[i] - middles[j]), away = std::min(turn, kRays - turn);
            if (away <= apart)
                continue;
            apart = away;
            sides[0] = spots[middles[i]].at;
            sides[1] = spots[middles[j]].at;
        }
    return apart >= kRays / 4;
}

// One more step with it; false while there is nothing to wait for.
bool judge(unsigned int object, Judged& one)
{
    NavmeshWays& ways = NavmeshSystem::instance().ways(one.body);
    if (!one.asks)
    {
        if (!splits(one.block, one.forward, one.body, one.sides))
        {
            one.done = --one.body < BodyJeep;
            return false;
        }
        one.asks = true;
    }
    std::vector<WayPoint> way;
    const NavmeshWays::Answer answer = ways.ask(kAsksFor + object % 0x10000, one.sides[0], one.sides[1], way);
    if (answer == NavmeshWays::Searching)
        return true;
    one.asks = false;
    float length = 0.0f;
    for (std::size_t i = 1; i < way.size(); ++i)
        length += flat(way[i - 1].at, way[i].at);
    const float direct = flat(one.sides[0], one.sides[1]);
    // What does not get there ends at the nearest place to it.
    const bool there = answer == NavmeshWays::Found && !way.empty() && flat(way.back().at, one.sides[1]) < 1.5f;
    if (there && length < std::max(direct * 3.0f, direct + 40.0f))
    {
        one.done = --one.body < BodyJeep;   // there is room beside it
        return false;
    }
    if (!one.block.bodies)
    {
        one.block.sides[0] = one.sides[0];
        one.block.sides[1] = one.sides[1];
    }
    one.block.bodies |= 1 << one.body;
    one.done = --one.body < BodyJeep;
    return false;
}

void publish()
{
    std::vector<WayBlock> now;
    for (std::map<unsigned int, Judged>::const_iterator it = judged.begin(); it != judged.end(); ++it)
        if (it->second.done && it->second.block.bodies)
            now.push_back(it->second.block);
    for (std::size_t i = 0; i < now.size(); ++i)
    {
        const WayBlock* const before = wayBlock(now[i].object);
        if (!before || flat(before->at, now[i].at) > 0.5f)
            say(LogSquad, "%s %s (%.0f kg) stops the way up at %.1f/%.1f, from %.0f/%.0f to %.0f/%.0f, for %s", now[i].wreck ? "wreck of" : "empty",
                now[i].name.c_str(), now[i].mass, now[i].at.x, now[i].at.z, now[i].sides[0].x, now[i].sides[0].z, now[i].sides[1].x,
                now[i].sides[1].z, now[i].bodies & (1 << BodyJeep) ? "everybody" : now[i].bodies & (1 << BodyArmour) ? "armour and tanks" : "tanks");
    }
    for (std::size_t i = 0; i < known.size(); ++i)
    {
        bool still = false;
        for (std::size_t j = 0; j < now.size(); ++j)
            still = still || now[j].object == known[i].object;
        if (!still)
            say(LogSquad, "%s no longer stops the way up at %.1f/%.1f", known[i].name.c_str(), known[i].at.x, known[i].at.z);
    }
    known.swap(now);
}

} // namespace

void lookForBlocks(double time)
{
    NavmeshSystem& mesh = NavmeshSystem::instance();
    if (!mesh.isReady())
        return;
    const std::vector<NavmeshVehicle>& all = mesh.vehicles();
    bool changed = false;
    std::map<unsigned int, Judged> now;
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        if (!standsStill(all[i]) || !mesh.goesRound(all[i].object))
            continue;
        const std::map<unsigned int, Judged>::const_iterator before = judged.find(all[i].object);
        const Vec3 at = middleOf(all[i]);
        if (before != judged.end() && flat(before->second.at, at) < 0.5f && before->second.block.wreck == all[i].wreck && before->second.since <= time)
        {
            now[all[i].object] = before->second;
            continue;
        }
        Judged& one = now[all[i].object];
        one.at = at;
        one.forward = all[i].forward;
        one.since = time;
        one.block.object = all[i].object;
        one.block.name = all[i].name;
        one.block.wreck = all[i].wreck;
        one.block.mass = all[i].mass;
        one.block.at = at;
        one.block.half = (all[i].high.x - all[i].low.x) * 0.5f;
        one.block.reach = (all[i].high.z - all[i].low.z) * 0.5f;
    }
    changed = now.size() != judged.size();
    judged.swap(now);
    int asked = 0;
    for (std::map<unsigned int, Judged>::iterator it = judged.begin(); it != judged.end() && asked < 2; ++it)
    {
        if (it->second.done || time - it->second.since < kSettles)
            continue;
        ++asked;
        judge(it->first, it->second);
        it->second.block.since = time;
        changed = changed || it->second.done;
    }
    if (changed || !known.empty())
        publish();
}

void forgetBlocks()
{
    judged.clear();
    known.clear();
}

const std::vector<WayBlock>& wayBlocks() { return known; }

const WayBlock* wayBlock(unsigned int object)
{
    for (std::size_t i = 0; i < known.size(); ++i)
        if (known[i].object == object)
            return &known[i];
    return 0;
}

bool standsNow(unsigned int object, Vec3& at)
{
    const NavmeshVehicle* const one = NavmeshSystem::instance().vehicle(object);
    if (one)
        at = middleOf(*one);
    return one != 0;
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
