// [CHOSEN, not recovered] docs/bot-brain.md

#include "CoverMap.h"

#include <algorithm>
#include <map>

#include "BrainSettings.h"
#include "../AIKnowledge/Information.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

namespace {

struct Taken { Vec3 at; int side; double time; };
std::map<unsigned int, Taken> taken;        // by bot

// Whether something stands within a step of a place, on one of eight sides. Asked once per place and side.
struct Cell { unsigned char known, solid; double time; };
std::map<unsigned long long, Cell> cells;
const double kCellAge = 90.0;               // things get destroyed

double frameTime = -1.0;
int frameSearches = 0;

const float kPi = 3.14159265f;

unsigned long long cellKey(const Vec3& at)
{
    const long x = static_cast<long>(std::floor(at.x)) + 32768, z = static_cast<long>(std::floor(at.z)) + 32768;
    const long y = static_cast<long>(std::floor(at.y / 2.5f)) + 2048;
    return (static_cast<unsigned long long>(x & 0xFFFF) << 32) | (static_cast<unsigned long long>(z & 0xFFFF) << 16)
           | static_cast<unsigned long long>(y & 0xFFFF);
}

bool solidTowards(const Vec3& at, const Vec3& threat)
{
    const float angle = std::atan2(threat.z - at.z, threat.x - at.x);
    const int side = static_cast<int>(std::floor(angle / (kPi / 4.0f) + 0.5f)) & 7;
    const double time = now();
    if (cells.size() > 20000)
        cells.clear();
    Cell& cell = cells[cellKey(at)];
    if (cell.time == 0.0 || time - cell.time > kCellAge || time < cell.time)
    {
        cell.known = cell.solid = 0;
        cell.time = time + 0.001;
    }
    if (!(cell.known & (1 << side)))
    {
        cell.known |= static_cast<unsigned char>(1 << side);
        const Vec3 from = above(at, 0.7f);
        const Vec3 to = {from.x + std::cos(side * kPi / 4.0f) * 2.2f, from.y, from.z + std::sin(side * kPi / 4.0f) * 2.2f};
        ++coverStats().rays;
        if (!clearLine(from, to))
            cell.solid |= static_cast<unsigned char>(1 << side);
    }
    return (cell.solid & (1 << side)) != 0;
}

bool hides(const Contact& threat, const Vec3& at, float height, IAIObject* own)
{
    ++coverStats().rays;
    return !clearLine(eyesOf(threat), above(at, height), objectOf(threat), own);
}

struct Candidate
{
    Vec3 at;
    Spot spot;
    float rough;
    bool operator<(const Candidate& other) const { return rough > other.rough; }
};

void measure(const CoverQuery& query, const std::vector<Contact>& threats, const Vec3& own, Candidate& candidate)
{
    Spot& spot = candidate.spot;
    spot.way = flat(own, candidate.at) * 1.15f;
    if (query.route)
        spot.advance = routeProgress(*query.route, candidate.at) - query.from;
    spot.wanted = query.wanted;
    const Contact& main = threats[0];
    spot.threat = 1000.0f;
    for (std::size_t i = 0; i < threats.size(); ++i)
        if (threats[i].handle != kNobody || threats[i].sure)
            spot.threat = std::min(spot.threat, flat(threats[i].place, candidate.at));
    spot.height = candidate.at.y - main.place.y;
    spot.solid = solidTowards(candidate.at, main.place);
    const double time = now();
    for (std::map<unsigned int, Taken>::const_iterator it = taken.begin(); it != taken.end(); ++it)
        if (it->first != query.bot && it->second.side == query.side && time - it->second.time < 60.0)
            spot.mate = std::min(spot.mate, flat(it->second.at, candidate.at));
}

} // namespace

CoverStats& coverStats()
{
    static CoverStats stats = {0, 0, 0, 0};
    return stats;
}

bool coverBusy()
{
    const double time = now();
    if (time != frameTime)
    {
        frameTime = time;
        frameSearches = 0;
    }
    return frameSearches >= static_cast<int>(tuning().Cover_perFrame);
}

void freeCover(unsigned int bot) { taken.erase(bot); }

void forgetCover()
{
    taken.clear();
    cells.clear();
    frameTime = -1.0;
}

Hidden hiddenAt(const Vec3& at, IAIObject* own, const std::vector<Contact>& threats)
{
    Hidden hidden = {!threats.empty(), !threats.empty(), !threats.empty()};
    for (std::size_t i = 0; i < threats.size() && hidden.prone; ++i)
    {
        if (hidden.standing)
            hidden.standing = hides(threats[i], at, kEyes, own);
        if (hidden.standing)
            continue;                       // then the lower ones are too
        if (hidden.crouched)
            hidden.crouched = hides(threats[i], at, kChest, own);
        if (!hidden.crouched)
            hidden.prone = hides(threats[i], at, kFlat, own);
    }
    return hidden;
}

bool findCover(const CoverQuery& query, float worst, Place& out)
{
    coverBusy();                            // a new frame has a new budget
    ++frameSearches;
    CoverStats& stats = coverStats();
    ++stats.searches;

    std::vector<Contact> threats;
    if (query.threats)
        threats = *query.threats;
    if (threats.empty())
    {
        Contact guess;
        guess.place = query.watch;
        guess.sure = false;
        threats.push_back(guess);
    }
    const Vec3 own = query.own->getPosition();
    FootNavigator feet(query.own);

    // Where the walks end, and half way.
    std::vector<Vec3> points;
    points.reserve(query.anchors.size() * 24);
    const unsigned int turn = query.bot * 7u;       // two bots do not try the same directions
    for (std::size_t a = 0; a < query.anchors.size(); ++a)
    {
        const Vec3& anchor = query.anchors[a];
        if (!feet.stands(anchor))
            continue;
        points.push_back(anchor);
        const int ways = 12;
        for (int i = 0; i < ways; ++i)
        {
            const float angle = 2.0f * kPi * (i + (turn % 10u) / 10.0f) / ways;
            const float x = std::cos(angle), z = std::sin(angle);
            const Vec3 to = {anchor.x + x * query.radius, anchor.y, anchor.z + z * query.radius};
            Vec3 end = anchor;
            const bool through = feet.straight(anchor, to, end);
            const float metres = flat(anchor, end);
            if (metres > 1.5f)
            {
                const float back = through ? 0.0f : 0.35f;      // not into the wall
                const Vec3 stop = {end.x - x * back, end.y, end.z - z * back};
                points.push_back(stop);
            }
            if (metres > 6.0f)
            {
                const Vec3 half = {anchor.x + x * metres * 0.5f, (anchor.y + end.y) * 0.5f, anchor.z + z * metres * 0.5f};
                points.push_back(half);
            }
        }
    }

    std::vector<Candidate> candidates;
    candidates.reserve(points.size());
    for (std::size_t i = 0; i < points.size(); ++i)
    {
        Candidate candidate;
        candidate.at = points[i];
        if (query.bounded && flat(candidate.at, query.centre) > query.within)
            continue;
        bool twice = false;
        for (std::size_t j = 0; j < candidates.size() && !twice; ++j)
            twice = flat(candidates[j].at, candidate.at) < 1.2f;
        if (twice)
            continue;
        const float mesh = candidate.at.y;
        candidate.at.y = feet.ground(candidate.at.x, candidate.at.z, mesh);
        if (!feet.reaches(own, candidate.at))
        {
            candidate.at.y = mesh;          // the top of something: nobody walks there
            if (!feet.reaches(own, candidate.at))
                continue;
        }
        measure(query, threats, own, candidate);
        // Before any long line: as if what stands there hid him.
        Spot guess = candidate.spot;
        guess.hidesCrouched = guess.hidesProne = guess.solid;
        guess.view = true;
        candidate.rough = spotScore(guess, query.purpose);
        if (!candidate.spot.solid && candidate.rough == 0.0f)
        {
            guess.hidesProne = true;        // a fold in the ground, a far corner
            candidate.rough = spotScore(guess, query.purpose) * 0.6f;
        }
        if (candidate.rough > 0.0f)
            candidates.push_back(candidate);
    }
    stats.candidates += static_cast<int>(candidates.size());
    std::sort(candidates.begin(), candidates.end());

    bool found = false;
    const std::size_t most = std::min<std::size_t>(candidates.size(), 12);
    for (std::size_t i = 0; i < most; ++i)
    {
        Candidate& candidate = candidates[i];
        Spot& spot = candidate.spot;
        const Hidden hidden = hiddenAt(candidate.at, query.own->getAIObject(), threats);
        spot.hidesCrouched = hidden.crouched;
        spot.hidesProne = hidden.prone;
        spot.view = !hidden.standing;
        Spot best = spot;
        if (spotScore(best, query.purpose) <= out.score && found)
            continue;                       // the way there cannot make it better
        if (spot.way > 6.0f)
        {
            int seen = 0;
            const int steps = spot.way > 14.0f ? 4 : 2;
            for (int k = 1; k <= steps; ++k)
            {
                const float share = k / (steps + 1.0f);
                const Vec3 on = {own.x + (candidate.at.x - own.x) * share, own.y + (candidate.at.y - own.y) * share,
                                 own.z + (candidate.at.z - own.z) * share};
                seen += hides(threats[0], on, kChest, query.own->getAIObject()) ? 0 : 1;
            }
            spot.exposedWay = seen / static_cast<float>(steps);
        }
        const float score = spotScore(spot, query.purpose);
        if (score >= worst && (!found || score > out.score))
        {
            found = true;
            out.at = candidate.at;
            out.spot = spot;
            out.score = score;
        }
    }
    if (found)
    {
        ++stats.found;
        const Taken mine = {out.at, query.side, now()};
        taken[query.bot] = mine;
    }
    return found;
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
