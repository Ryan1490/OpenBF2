// [CHOSEN, not recovered] docs/bot-brain.md

#include "CoverMap.h"

#include <algorithm>
#include <chrono>
#include <map>

#include "BrainSettings.h"
#include "Detour.h"
#include "MeshNavigator.h"
#include "../AIKnowledge/Information.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

namespace {

struct Taken { Vec3 at; int side; double time; };
std::map<unsigned int, Taken> taken;        // by bot

// What stands around a place, by metre: whether something is within a step of it, on one of eight sides; the height of
// the ground. Asked once.
struct Cell { unsigned char known, solid, level; float ground; double time; };
std::map<unsigned long long, Cell> cells;
const double kCellAge = 90.0;               // things get destroyed

double frameTime = -1.0;
int frameSearches = 0;

unsigned long long cellKey(const Vec3& at)
{
    const long x = static_cast<long>(std::floor(at.x)) + 32768, z = static_cast<long>(std::floor(at.z)) + 32768;
    const long y = static_cast<long>(std::floor(at.y / 2.5f)) + 2048;
    return (static_cast<unsigned long long>(x & 0xFFFF) << 32) | (static_cast<unsigned long long>(z & 0xFFFF) << 16)
           | static_cast<unsigned long long>(y & 0xFFFF);
}

Cell& cellAt(const Vec3& at)
{
    const double time = now();
    if (cells.size() > 40000)
        cells.clear();
    Cell& cell = cells[cellKey(at)];
    if (cell.time == 0.0 || time - cell.time > kCellAge || time < cell.time)
    {
        cell.known = cell.solid = cell.level = 0;
        cell.time = time + 0.001;
    }
    return cell;
}

bool solidTowards(const Vec3& at, const Vec3& threat)
{
    const float angle = std::atan2(threat.z - at.z, threat.x - at.x);
    const int side = static_cast<int>(std::floor(angle / (kPi / 4.0f) + 0.5f)) & 7;
    Cell& cell = cellAt(at);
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

float groundAt(FootNavigator& feet, const Vec3& at)
{
    Cell& cell = cellAt(at);
    if (!cell.level)
    {
        cell.level = 1;
        ++coverStats().rays;
        cell.ground = feet.ground(at.x, at.z, at.y);
    }
    return cell.ground;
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
    const float speed = std::sqrt(query.going.x * query.going.x + query.going.y * query.going.y);
    if (speed > 2.0f && spot.way > 1.0f)
        spot.turn = 0.5f - 0.5f * ((candidate.at.x - own.x) * query.going.x + (candidate.at.z - own.z) * query.going.y)
                               / (speed * flat(own, candidate.at));
    if (query.route)
        spot.advance = routeProgress(*query.route, candidate.at) - query.from;
    spot.wanted = query.wanted;
    const Contact& main = threats[0];
    spot.threat = 1000.0f;
    for (std::size_t i = 0; i < threats.size(); ++i)
        if (threats[i].handle != kNobody || threats[i].sure)
            spot.threat = std::min(spot.threat, flat(threats[i].place, candidate.at));
    if (query.purpose == PurposeFlank)
    {
        const float away = std::max(flat(main.place, candidate.at), 0.1f), mine = std::max(flat(main.place, own), 0.1f);
        spot.threat = std::min(spot.threat, away);          // also when they have only heard him
        spot.aside = clamp01(1.0f - ((candidate.at.x - main.place.x) * (own.x - main.place.x) + (candidate.at.z - main.place.z) * (own.z - main.place.z))
                                    / (away * mine));
    }
    if (query.purpose == PurposeAmbush)
    {
        spot.gun = flat(main.place, candidate.at);
        spot.reach = query.reach;
        spot.aside = roundGun(query.gun.x, query.gun.y, candidate.at.x - main.place.x, candidate.at.z - main.place.z);
    }
    spot.suits = spot.threat < 999.0f ? rangeSuits(spot.threat, query.best) : 1.0f;
    spot.height = candidate.at.y - main.place.y;
    spot.solid = true;                      // looked at later
    const double time = now();
    for (std::map<unsigned int, Taken>::const_iterator it = taken.begin(); it != taken.end(); ++it)
        if (it->first != query.bot && it->second.side == query.side && time - it->second.time < 60.0)
            spot.mate = std::min(spot.mate, flat(it->second.at, candidate.at));
}

} // namespace

CoverStats& coverStats()
{
    static CoverStats stats = {0, 0, 0, 0, 0.0};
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
    Hidden hidden = {!threats.empty(), !threats.empty(), !threats.empty(), 1.0f};
    float each[8];
    const int count = static_cast<int>(std::min<std::size_t>(threats.size(), 8));
    for (int i = 0; i < count; ++i)
    {
        const bool standing = hides(threats[i], at, kHead, own);
        const bool crouched = standing || hides(threats[i], at, kKneeHead, own);
        const bool prone = crouched || hides(threats[i], at, kFlatHead, own);
        each[i] = crouched ? 1.0f : prone ? 0.5f : 0.0f;
        hidden.standing = hidden.standing && standing;
        hidden.crouched = hidden.crouched && crouched;
        hidden.prone = hidden.prone && prone;
    }
    hidden.cover = coverFrom(each, count);
    return hidden;
}

bool coverEdge(const CoverQuery& query, const std::vector<Contact>& threats, Vec3& place)
{
    if (threats.empty() || threats[0].armoured)
        return false;
    IAIObject* const self = query.own->getAIObject();
    const Contact& main = threats[0];
    if (!hides(main, place, kKneeHead, self) || !hides(main, place, kHead, self))
        return false;                       // he looks over it
    const float away = std::max(flat(main.place, place), 0.1f);
    const float x = (main.place.x - place.x) / away, z = (main.place.z - place.z) / away;
    FootNavigator feet(query.own);
    const double time = now();
    float nearest = 100.0f;
    Vec3 best = place;
    for (int side = -1; side <= 1; side += 2)
    {
        Vec3 last = place;
        for (float step = 0.5f; step <= 7.0f && step - 0.5f < nearest; step += 0.5f)
        {
            Vec3 on = {place.x + z * step * side, last.y, place.z - x * step * side};
            Vec3 end = last;
            if (!feet.straight(last, on, end) || flat(end, on) > 0.15f)
                break;
            on.y = groundAt(feet, on);
            if (hides(main, on, kKneeHead, self))
            {
                last = on;
                continue;
            }
            // The step before is behind it by a hand's breadth or by half a metre: he keeps off the very edge.
            const Vec3 beside = {last.x + z * 0.2f * side, last.y, last.z - x * 0.2f * side};
            if (!hides(main, beside, kKneeHead, self))
            {
                last.x -= z * 0.25f * side;
                last.z += x * 0.25f * side;
            }
            bool free = !(query.bounded && flat(last, query.centre) > query.within) && !isWet(last, kWades) && !isForsaken(query.side, last);
            for (std::map<unsigned int, Taken>::const_iterator it = taken.begin(); it != taken.end() && free; ++it)
                free = it->first == query.bot || it->second.side != query.side || time - it->second.time > 60.0 || flat(it->second.at, last) > 1.5f;
            if (free)
            {
                nearest = step - 0.5f;
                best = last;
            }
            break;
        }
    }
    if (nearest >= 100.0f)
        return false;
    place = best;
    return true;
}

namespace {

// Behind a wall he cannot see over: a step to the side and he sees them past its edge.
bool looksRound(const Contact& threat, const Vec3& at, IAIObject* self)
{
    const float away = std::max(flat(threat.place, at), 0.1f);
    const float x = -(threat.place.z - at.z) / away * 0.85f, z = (threat.place.x - at.x) / away * 0.85f;
    for (int side = -1; side <= 1; side += 2)
    {
        const Vec3 beside = {at.x + x * side, at.y, at.z + z * side};
        if (!hides(threat, beside, kEyes, self) && clearLine(above(at, 1.0f), above(beside, 1.0f), self))
            return true;
    }
    return false;
}

} // namespace

bool findCover(const CoverQuery& query, float worst, Place& out)
{
    coverBusy();                            // a new frame has a new budget
    ++frameSearches;
    CoverStats& stats = coverStats();
    ++stats.searches;
    const std::chrono::steady_clock::time_point began = std::chrono::steady_clock::now();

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
    IAIObject* const self = query.own->getAIObject();
    const Vec3 own = standsAt(query.own);
    FootNavigator feet(query.own);

    // Where one can stand: where straight walks from the anchors end, and a loose grid around each, which also finds
    // the far side of what is in the way.
    std::vector<Vec3> points;
    points.reserve(query.anchors.size() * 60);
    const unsigned int turn = query.bot * 7u;       // two bots do not try the same spots
    for (std::size_t a = 0; a < query.anchors.size(); ++a)
    {
        const Vec3& anchor = query.anchors[a];
        if (!feet.stands(anchor))
            continue;
        points.push_back(anchor);
        // Beside the corners of walls first: from there he looks out past one.
        std::vector<Vec3> corners;
        if (tuning().Cover_corners > 0.0f)
            MeshNavigator::corners(anchor, query.radius, corners);
        for (std::size_t i = 0; i < corners.size() && i < 80; ++i)
            points.push_back(corners[i]);
        const int ways = 12;
        for (int i = 0; i < ways; ++i)
        {
            const float angle = 2.0f * kPi * (i + (turn % 10u) / 10.0f) / ways;
            const float x = std::cos(angle), z = std::sin(angle);
            const Vec3 to = {anchor.x + x * query.radius, anchor.y, anchor.z + z * query.radius};
            Vec3 end = anchor;
            const bool through = feet.straight(anchor, to, end);
            if (flat(anchor, end) > 1.5f)
            {
                const float back = through ? 0.0f : 0.35f;      // not into the wall
                const Vec3 stop = {end.x - x * back, end.y, end.z - z * back};
                points.push_back(stop);
            }
        }
        const float step = query.radius > 16.0f ? 4.0f : 3.0f;
        const int most = tuning().Cover_grid > 0.0f ? static_cast<int>(query.radius / step) : -1;
        const float shiftX = (turn % 4u) * 0.25f * step, shiftZ = (turn % 3u) * 0.33f * step;
        for (int i = -most; i <= most; ++i)
            for (int j = -most; j <= most; ++j)
            {
                const Vec3 on = {anchor.x + i * step + shiftX, anchor.y, anchor.z + j * step + shiftZ};
                if (flat(on, anchor) <= query.radius)
                    points.push_back(on);
            }
    }

    // How good each could be at best, then those that could be good are looked at from the main threat.
    std::vector<Candidate> candidates;
    candidates.reserve(points.size());
    for (std::size_t i = 0; i < points.size(); ++i)
    {
        Candidate candidate;
        candidate.at = points[i];
        if (query.bounded && flat(candidate.at, query.centre) > query.within)
            continue;
        bool twice = isForsaken(query.side, candidate.at);
        for (std::size_t j = 0; j < query.refused.size() && !twice; ++j)
            twice = flat(query.refused[j], candidate.at) < 2.5f;
        for (std::size_t j = 0; j < candidates.size() && !twice; ++j)
            twice = flat(candidates[j].at, candidate.at) < 1.2f;
        if (twice)
            continue;
        measure(query, threats, own, candidate);
        Spot guess = candidate.spot;
        guess.hidesCrouched = guess.hidesProne = guess.view = true;
        candidate.rough = spotScore(guess, query.purpose);
        if (candidate.rough >= worst)
            candidates.push_back(candidate);
    }
    std::sort(candidates.begin(), candidates.end());
    std::vector<Candidate> hiding;
    hiding.reserve(90);
    const std::size_t looked = std::min<std::size_t>(candidates.size(), 90);
    int good = 0;
    for (std::size_t i = 0; i < looked && good < 20; ++i)
    {
        Candidate& candidate = candidates[i];
        if (!feet.stands(candidate.at))
            continue;
        const float mesh = candidate.at.y;
        candidate.at.y = groundAt(feet, candidate.at);
        if (isWet(candidate.at, kWades))
            continue;                       // the bed of a river hides a man well
        if (!feet.reaches(own, candidate.at))
        {
            candidate.at.y = mesh;          // the top of something: nobody walks there
            if (!feet.reaches(own, candidate.at))
                continue;
        }
        if (query.bounded && query.inSpace)
        {
            const float away = flat(candidate.at, query.centre), up = candidate.at.y + kOrigin - query.centre.y;
            if (away * away + up * up > query.within * query.within * 1.21f)
                continue;
        }
        ++stats.candidates;
        Spot& spot = candidate.spot;
        spot.solid = solidTowards(candidate.at, threats[0].place);
        spot.height = candidate.at.y - threats[0].place.y;
        spot.hidesCrouched = hides(threats[0], candidate.at, kKneeHead, self);
        spot.hidesProne = spot.hidesCrouched || hides(threats[0], candidate.at, kFlatHead, self);
        spot.view = true;
        candidate.rough = spotScore(spot, query.purpose);
        good += candidate.rough >= worst ? 1 : 0;
        if (candidate.rough > 0.0f)
            hiding.push_back(candidate);
    }
    std::sort(hiding.begin(), hiding.end());

    bool found = false;
    out = Place();
    const std::size_t most = std::min<std::size_t>(hiding.size(), 12);
    for (std::size_t i = 0; i < most; ++i)
    {
        Candidate& candidate = hiding[i];
        Spot& spot = candidate.spot;
        if (candidate.rough <= out.score)
            break;                          // nothing further down can be better
        Hidden hidden = hiddenAt(candidate.at, self, threats);
        // He does not stop on the centimetre: a step to either side has to do as well.
        if (hidden.crouched || hidden.prone)
        {
            const float away = std::max(flat(threats[0].place, candidate.at), 0.1f);
            const float x = -(threats[0].place.z - candidate.at.z) / away * 0.35f;
            const float z = (threats[0].place.x - candidate.at.x) / away * 0.35f;
            for (int side = -1; side <= 1 && (hidden.crouched || hidden.prone); side += 2)
            {
                const Vec3 beside = {candidate.at.x + x * side, candidate.at.y, candidate.at.z + z * side};
                if (hidden.crouched && !hides(threats[0], beside, kKneeHead, self))
                    hidden.crouched = false;
                if (!hidden.crouched && !hides(threats[0], beside, kFlatHead, self))
                    hidden.prone = false;
            }
            if (!hidden.crouched)
                hidden.cover = std::min(hidden.cover, hidden.prone ? 0.5f : 0.3f);
        }
        spot.cover = hidden.cover;
        spot.hidesCrouched = hidden.crouched;
        spot.hidesProne = hidden.prone;
        spot.view = !hidden.standing || (hidden.crouched && looksRound(threats[0], candidate.at, self));
        if (spotScore(spot, query.purpose) <= out.score)
            continue;                       // the way there cannot make it better
        if (spot.way > 5.0f)
        {
            Vec3 end = own;
            if (!feet.straight(own, candidate.at, end))
                spot.way *= 1.25f;          // around something
            int seen = 0;
            const int steps = spot.way > 14.0f ? 5 : 3;
            for (int k = 1; k <= steps; ++k)
            {
                const float share = k / (steps + 1.0f);
                const Vec3 on = {own.x + (candidate.at.x - own.x) * share, own.y + (candidate.at.y - own.y) * share,
                                 own.z + (candidate.at.z - own.z) * share};
                bool shows = !hides(threats[0], on, 1.2f, self);
                if (!shows && threats.size() > 1)
                    shows = !hides(threats[1], on, 1.2f, self);
                seen += shows ? 1 : 0;
            }
            spot.exposedWay = seen / static_cast<float>(steps);
        }
        const float score = spotScore(spot, query.purpose);
        if (score > out.score)
        {
            found = score >= worst;
            out.at = candidate.at;
            out.spot = spot;
            out.score = score;
        }
    }
    if (found)
    {
        // Deep behind a house nobody sees him, and he sees nobody: to its corner.
        if (!out.spot.view && coverEdge(query, threats, out.at))
            out.spot.view = true;
        ++stats.found;
        const Taken mine = {out.at, query.side, now()};
        taken[query.bot] = mine;
    }
    stats.microseconds += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - began).count();
    return found;
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
