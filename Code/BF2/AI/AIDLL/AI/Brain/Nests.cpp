// [CHOSEN, not recovered] docs/bot-snipers.md, "Where he lies".

#include "Nests.h"

#include <algorithm>

#include "BrainLog.h"
#include "BrainSettings.h"
#include "BrainWorld.h"
#include "RopeBrain.h"
#include "../AIBot/BotMain.h"
#include "../AIKnowledge/Information.h"
#include "../Main/CommonSingletonServer.h"
#include "../../../AIInterface/BFKnowledge/BFGameEffector.h"
#include "../../../AIInterface/BFKnowledge/BFTerrain.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

namespace {

const float kStep = 8.0f;
const float kRises[] = {0.4f, 3.5f, 6.5f, 10.0f, 14.0f, 19.0f};     // above the ground there: the first is a hill
const int kLevelCount = sizeof(kRises) / sizeof(kRises[0]);
const std::size_t kKept = 36, kByRope = 20, kMost = 1500;            // of those one walks to, and of those that want a hook

struct Mark { Vec3 at; float weight; };

struct Around
{
    Vec3 middle, ground;
    std::vector<Mark> marks;                // what one wants to see from there: the place, and the ways to it
    int step = 0, side = 0, stride = 1;
    std::vector<Nest> up;                   // where one can stand
    std::size_t looked = 0;
    std::vector<Nest> best;
    bool done = false;
};
std::vector<Around> places;
double frame = -1.0;

struct Better { bool operator()(const Nest& a, const Nest& b) const { return a.worth > b.worth; } };

const IAITerrain* terrain() { return static_cast<const IAITerrain*>(CommonSingletonServer::m_iaiTerrain); }

Around* aroundOf(const Vec3& middle)
{
    for (std::size_t i = 0; i < places.size(); ++i)
        if (flat(places[i].middle, middle) < 18.0f)
            return &places[i];
    return 0;
}

void setMarks(Around& one)
{
    const Mark first = {one.ground, 3.0f};
    one.marks.assign(1, first);
    for (int i = 0; i < 14; ++i)
    {
        const bool near = i < 6;
        const float angle = 2.0f * kPi * (near ? i / 6.0f : (i - 6) / 8.0f), metres = near ? 11.0f : 28.0f;
        Mark mark = {{one.ground.x + std::cos(angle) * metres, one.ground.y, one.ground.z + std::sin(angle) * metres}, near ? 1.2f : 0.7f};
        if (MeshNavigator::onLevel(one.ground, mark.at, 4.0f, 4.0f, 6.0f))
            one.marks.push_back(mark);
    }
}

// What there is to see from there; false: too little.
bool look(const Around& one, Nest& nest)
{
    const Vec3 eyes = above(nest.at, kEyes);
    float seen = 0.0f, all = 0.0f;
    nest.count = 0;
    for (std::size_t i = 0; i < one.marks.size(); ++i)
    {
        all += one.marks[i].weight;
        if (!clearLine(eyes, above(one.marks[i].at, 1.2f)))
            continue;
        seen += one.marks[i].weight;
        if (nest.count < kNestViews)
            nest.views[nest.count++] = one.marks[i].at;
    }
    nest.facts.seen = all > 0.0f ? seen / all : 0.0f;
    if (nest.facts.seen < kNestSees)
        return false;
    int open = 0;
    for (int i = 0; i < 12; ++i)
    {
        const float angle = i * 2.0f * kPi / 12.0f;
        const Vec3 there = {eyes.x + std::cos(angle) * 22.0f, eyes.y - 0.5f, eyes.z + std::sin(angle) * 22.0f};
        open += clearLine(eyes, there) ? 1 : 0;
    }
    nest.facts.open = open / 12.0f;
    nest.facts.roof = !clearLine(above(nest.at, 1.75f), above(nest.at, 7.0f));
    const float metres = std::max(flat(nest.at, one.ground), 1.0f);
    const Vec3 low = above(nest.at, 0.5f);
    const Vec3 edge = {low.x + (one.ground.x - low.x) / metres * 4.0f, low.y, low.z + (one.ground.z - low.z) / metres * 4.0f};
    nest.facts.low = !clearLine(low, edge);
    return true;
}

void add(Around& one, const Vec3& at, bool walks, float high, bool lair = false)
{
    for (std::size_t i = 0; i < one.up.size(); ++i)
        if (flat(one.up[i].at, at) < 2.5f && std::fabs(one.up[i].at.y - at.y) < 1.5f)
            return;
    if (one.up.size() >= kMost)
        return;
    Nest nest;
    nest.at = at;
    nest.walks = walks;
    nest.facts.high = high;
    nest.facts.lair = lair;
    nest.facts.away = flat(at, one.ground);
    one.up.push_back(nest);
}

// Whether he gets up there with a hook: the roof is no higher than that above the ground beside it.
bool isInReach(const Nest& nest, float highest) { return nest.walks || (highest > 0.0f && nest.facts.high <= highest); }

} // namespace

void lookForNests(Information* own, const Vec3& middle)
{
    if (!MeshNavigator::serves() || aroundOf(middle))
        return;
    if (places.size() >= 24)
        places.erase(places.begin());
    Around one;
    one.middle = one.ground = middle;
    one.done = !MeshNavigator().settle(standsAt(own), one.ground);
    one.side = 2 * static_cast<int>(tuning().Sniper_furthest / kStep) + 1;
    one.stride = strideOf(one.side * one.side);
    if (!one.done)
        setMarks(one);
    places.push_back(one);
}

const Nest* nestOf(BotMain* bot, Information* own, const NestWish& wish, float& score, bool& searched, std::vector<std::pair<float, const Nest*> >* best)
{
    score = 0.0f;
    searched = false;
    if (!MeshNavigator::serves())
        return 0;
    Around* const around = aroundOf(wish.middle);
    if (!around)
    {
        lookForNests(own, wish.middle);
        return 0;
    }
    if (!around->done)
        return 0;
    searched = true;
    const Vec3 at = standsAt(own);
    const double time = now();
    const int side = bot->getSide() == 2 ? 1 : 0;
    const float from = std::max(flat(wish.squad, around->ground), 1.0f);
    std::vector<Contact> known;
    teamContacts(bot->getSide(), 30.0, known);
    const Nest* found = 0;
    std::vector<std::pair<float, const Nest*> > good;
    for (std::size_t i = 0; i < around->best.size(); ++i)
    {
        const Nest& one = around->best[i];
        if (time < one.bad[side] || !isInReach(one, wish.highest) || (wish.leaves && flat(one.at, wish.not_) < 9.0f))
            continue;
        bool free = time > one.until || one.by == bot->getBotId();
        for (std::size_t k = 0; k < around->best.size() && free; ++k)       // two of a side do not lie side by side
            free = k == i || around->best[k].by == bot->getBotId() || around->best[k].side != bot->getSide() || time > around->best[k].until
                   || flat(around->best[k].at, one.at) > 20.0f;
        for (std::size_t k = 0; k < known.size() && free; ++k)
            free = known[k].fell || flat(known[k].place, one.at) > (one.facts.high > 6.0f ? 22.0f : 35.0f);      // in the middle of them it is none
        if (!free)
            continue;
        const float x = one.at.x - around->ground.x, z = one.at.z - around->ground.z, away = std::max(flat(one.at, around->ground), 1.0f);
        const float same = (x * (wish.squad.x - around->ground.x) + z * (wish.squad.z - around->ground.z)) / (away * from);
        const float his = nestFor(one.worth, metresTo(at, one.at), from > 25.0f ? same : 1.0f) * (one.walks ? 1.0f : 0.75f)
                          * (0.85f + 0.3f * chance(bot->getBotId(), static_cast<unsigned int>(i), 151));
        if (his > 0.0f)
            good.push_back(std::make_pair(his, &one));
    }
    // Of the best of them the one from which he sees whom his side has seen lately.
    std::sort(good.begin(), good.end(), [](const std::pair<float, const Nest*>& a, const std::pair<float, const Nest*>& b) { return a.first > b.first; });
    for (std::size_t i = 0; i < good.size() && i < 8; ++i)
    {
        int seen = 0;
        for (std::size_t k = 0; k < known.size() && k < 10 && seen < 3; ++k)
        {
            const float away = flat(known[k].place, good[i].second->at);
            seen += !known[k].fell && away > 25.0f && away < 190.0f && clearLine(above(good[i].second->at, kEyes), above(known[k].place, 1.2f)) ? 1 : 0;
        }
        const float his = good[i].first * (1.0f + 0.4f * seen);
        if (best)
            best->push_back(std::make_pair(his, good[i].second));
        if (his > score)
        {
            score = his;
            found = good[i].second;
        }
    }
    if (best)
        std::sort(best->begin(), best->end(), [](const std::pair<float, const Nest*>& a, const std::pair<float, const Nest*>& b) { return a.first > b.first; });
    return found;
}

bool keepNest(BotMain* bot, const Vec3& at, double seconds)
{
    const double time = now();
    for (std::size_t i = 0; i < places.size(); ++i)
        for (std::size_t k = 0; k < places[i].best.size(); ++k)
        {
            Nest& one = places[i].best[k];
            if (flat(one.at, at) > 0.5f || std::fabs(one.at.y - at.y) > 1.0f)
                continue;
            if (time < one.until && one.by != bot->getBotId())
                return false;
            one.by = bot->getBotId();
            one.side = bot->getSide();
            one.until = time + seconds;
            return true;
        }
    return false;
}

void spoilNest(const Vec3& at, int side, double seconds)
{
    for (std::size_t i = 0; i < places.size(); ++i)
        for (std::size_t k = 0; k < places[i].best.size(); ++k)
            if (flat(places[i].best[k].at, at) < 6.0f && std::fabs(places[i].best[k].at.y - at.y) < 2.5f)
                places[i].best[k].bad[side == 2 ? 1 : 0] = now() + seconds;
}

void searchNests(Information* own)
{
    const double time = now();
    if (time == frame || !own || !MeshNavigator::serves())
        return;
    frame = time;
    std::size_t which = 0;
    while (which < places.size() && places[which].done)
        ++which;
    if (which == places.size())
        return;
    Around& one = places[which];
    const int all = one.side * one.side * kLevelCount;
    const float sight = static_cast<IAIGameEffector*>(CommonSingletonServer::m_iaiGameEffector)->furthestSight();
    const float nearest = std::min(tuning().Sniper_nearest, 0.4f * sight);      // in thick fog nothing is left otherwise
    const float furthest = std::max(std::min(tuning().Sniper_furthest, sight), nearest + 20.0f);
    for (int asked = 0; asked < 45 && one.step < all; ++one.step)
    {
        const int cell = scattered(one.step / kLevelCount, one.stride, one.side * one.side), level = one.step % kLevelCount;
        const float x = (cell % one.side - one.side / 2) * kStep, z = (cell / one.side - one.side / 2) * kStep, metres = std::sqrt(x * x + z * z);
        if (metres > furthest || metres < nearest)
            continue;
        ++asked;
        Vec3 on = {one.ground.x + x, 0.0f, one.ground.z + z};
        const float ground = terrain()->getTerrainAltitude(on.x, on.z);
        on.y = ground + kRises[level];
        bool walks = false;
        if (!MeshNavigator::floorAt(one.ground, on, 3.5f, 1.8f, 1.8f, walks) || isWet(on, 0.2f))
            continue;
        const float high = on.y - terrain()->getTerrainAltitude(on.x, on.z);
        // Flat ground does behind a wall, some way off, where there is nothing better. Every other cell of it.
        if (level == 0 && walks && on.y - one.ground.y < 4.0f && on.y - one.ground.y > -3.0f && metres >= std::min(55.0f, 0.5f * furthest) && cell % 2 == 0)
            add(one, on, true, 0.0f, true);
        // A hill has to be one; and whatever it is, he looks down from it.
        if (on.y - one.ground.y < (level == 0 ? 4.0f : 2.0f) || (level > 0 && high < 2.2f))
            continue;
        add(one, on, walks, level == 0 ? 0.35f * (on.y - one.ground.y) : high);
        if (level == 0)
            continue;
        // To the window or the edge that looks that way.
        const Vec2 way = {-x / metres, -z / metres};
        const float room = MeshNavigator::room(on, way, 10.0f);
        if (room > 1.0f)
        {
            const Vec3 edge = {on.x + way.x * (room - 0.15f), on.y, on.z + way.y * (room - 0.15f)};
            add(one, edge, walks, high);
        }
    }
    if (one.step < all)
        return;
    for (int tried = 0; tried < 3 && one.looked < one.up.size(); ++tried)
    {
        Nest nest = one.up[one.looked++];
        if ((!nest.walks && !hasLedge(nest.at)) || !look(one, nest))
            continue;
        nest.worth = nestWorth(nest.facts, nearest, furthest);
        if (nest.worth < 0.2f)
            continue;
        std::size_t twin = one.best.size();
        for (std::size_t i = 0; i < one.best.size() && twin == one.best.size(); ++i)
            if (flat(one.best[i].at, nest.at) < 4.5f && std::fabs(one.best[i].at.y - nest.at.y) < 2.0f)
                twin = i;
        if (twin == one.best.size())
            one.best.push_back(nest);
        else if (nest.worth > one.best[twin].worth)
            one.best[twin] = nest;
    }
    if (one.looked < one.up.size())
        return;
    std::sort(one.best.begin(), one.best.end(), Better());
    std::vector<Nest> kept;
    std::size_t of[2] = {0, 0};
    for (std::size_t i = 0; i < one.best.size(); ++i)
        if (of[one.best[i].walks ? 0 : 1]++ < (one.best[i].walks ? kKept : kByRope))
            kept.push_back(one.best[i]);
    one.best.swap(kept);
    one.done = true;
    int ropes = 0, roofs = 0;
    for (std::size_t i = 0; i < one.best.size(); ++i)
    {
        ropes += one.best[i].walks ? 0 : 1;
        roofs += one.best[i].facts.roof ? 1 : 0;
    }
    if (one.best.empty())
        say(LogSquad, "nests around %.0f/%.0f: none, of %d places up there", one.middle.x, one.middle.z, static_cast<int>(one.up.size()));
    else
        say(LogSquad, "nests around %.0f/%.0f: %d of %d places up there, %d under a roof, %d by a rope only; the best at %.0f/%.0f, %.0f m up, %.0f m away, "
            "%.0f%% in sight (worth %.2f)", one.middle.x, one.middle.z, static_cast<int>(one.best.size()), static_cast<int>(one.up.size()), roofs, ropes,
            one.best[0].at.x, one.best[0].at.z, one.best[0].facts.high, one.best[0].facts.away, one.best[0].facts.seen * 100.0f, one.best[0].worth);
    std::vector<Nest>().swap(one.up);
}

void forgetNests() { places.clear(); }

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
