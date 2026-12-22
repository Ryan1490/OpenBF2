#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md: the way around something, over what really stands there, for a few metres.
// The mesh of the map knows neither vehicles nor wrecks, and goes through some of its own pipes and walls.
// Needs nothing from the engine; tested by Code/Tests/bot_brain_rules.cpp.

#include <algorithm>
#include <cmath>
#include <vector>

#include "BrainRules.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

// What the search asks of the world, a pace at a time.
class IGround
{
public:
    virtual ~IGround() {}
    // Whether he can be at `at`, coming from the height `from`. Sets the height there, and what a metre there costs: 1,
    // or more where he should rather not go.
    virtual bool stands(Vec3& at, float from, float& cost) = 0;
    // Whether his body gets straight from one place to the next. Sets a higher cost when he has to jump.
    virtual bool passes(const Vec3& from, const Vec3& to, float& cost) = 0;
};

// How far a place lies off the straight line between two others.
inline float offLine(const Vec3& place, const Vec3& from, const Vec3& to)
{
    const float x = to.x - from.x, z = to.z - from.z, length = x * x + z * z;
    const float share = length > 0.0f ? clamp01(((place.x - from.x) * x + (place.z - from.z) * z) / length) : 0.0f;
    const Vec3 on = {from.x + x * share, 0.0f, from.z + z * share};
    return flat(place, on);
}

// Whether the straight way brings him within reach of a place. Wherever he stands, he may go away from it.
inline bool comesBy(const Vec3& place, const Vec3& from, const Vec3& to, float reach)
{
    const float least = offLine(place, from, to);
    return least < reach && std::fabs(place.y - from.y) < 1.5f
           && (least < flat(place, from) - 0.02f || flat(from, to) < 0.01f);
}

// Whether he has slipped or fallen off a leg of his way: what he planned up there is of no use to him down here.
inline bool strays(const Vec3& at, const Vec3& from, const Vec3& to)
{
    return at.y < std::min(from.y, to.y) - 0.8f || at.y > std::max(from.y, to.y) + 1.2f || offLine(at, from, to) > 1.5f;
}

// Whether he walks into that man (SoldierResponsePhysics::checkSoldierVsSoldier: both half a metre wide).
inline bool runsInto(const Vec3& at, const Vec2& way, const Vec3& man)
{
    const float x = man.x - at.x, z = man.z - at.z, away = std::sqrt(x * x + z * z);
    return away < 0.75f && std::fabs(man.y - at.y) < 1.6f && x * way.x + z * way.y > 0.25f * away;
}

// Two men who meet in a doorway push each other to a standstill. Each bears to his own right, and they are past.
inline Vec2 bearsAside(const Vec2& way, bool left)
{
    const float on = 0.5f, off = left ? -0.866f : 0.866f;
    const Vec2 turned = {way.x * on + way.y * off, way.y * on - way.x * off};
    return turned;
}

// How a man gets by another who comes towards him, or stands in his way (docs/navmesh.md): to which hand, and how far to
// that side. Each sees the other on the same hand, so both keep to the same one; face to face it is the right.
struct Passing
{
    int side;                               // 1: his right, -1: his left, 0: no need
    float metres, ahead;
    bool comes;                             // the other one gives way too
};

inline Passing passes(const Vec3& at, const Vec2& way, float speed, const Vec3& man, const Vec2& pace)
{
    const float abreast = 0.6f;             // two bodies, and a little more
    const float x = man.x - at.x, z = man.z - at.z;
    const float ahead = x * way.x + z * way.y, right = x * way.y - z * way.x;
    const float his = pace.x * way.x + pace.y * way.y, closing = std::max(speed, 2.0f) - his;
    Passing passing = {0, 0.0f, ahead, his < -0.5f};
    if (ahead < 0.0f || ahead > 3.0f || std::fabs(right) >= abreast || closing < 0.5f || ahead - 0.5f > 0.9f * closing
        || std::fabs(man.y - at.y) > 1.0f + 0.95f * ahead)      // on another floor; stairs rise by that much
        return passing;
    passing.side = right > 0.1f ? -1 : 1;
    passing.metres = abreast + static_cast<float>(passing.side) * right;
    return passing;
}

// Trapped, no step leads anywhere. The n-th way he pushes: first where he wants to go, then further and further to
// either side of it.
inline Vec2 struggleWay(const Vec2& wanted, int n)
{
    static const float turns[8][2] = {{1.0f, 0.0f}, {0.707f, 0.707f}, {0.707f, -0.707f}, {0.0f, 1.0f},
                                      {0.0f, -1.0f}, {-0.707f, 0.707f}, {-0.707f, -0.707f}, {-1.0f, 0.0f}};
    const float* const turn = turns[n & 7];
    const Vec2 way = {wanted.x * turn[0] + wanted.y * turn[1], wanted.y * turn[0] - wanted.x * turn[1]};
    return way;
}

// What held one man, for as long as he remembers it.
class Bars
{
public:
    Bars(float reach, double seconds) : m_reach(reach), m_seconds(seconds) {}
    void add(const Vec3& at, double time)
    {
        std::size_t old = 0;
        while (old < m_bars.size() && (m_bars[old].until < time || m_bars.size() - old >= 24))
            ++old;
        m_bars.erase(m_bars.begin(), m_bars.begin() + old);
        const Bar bar = {at, time + m_seconds};
        m_bars.push_back(bar);
    }
    bool shuts(const Vec3& from, const Vec3& to, double time) const
    {
        for (std::size_t i = 0; i < m_bars.size(); ++i)
            if (time < m_bars[i].until && comesBy(m_bars[i].at, from, to, m_reach))
                return true;
        return false;
    }
    int count(const Vec3& at, float within, double time) const
    {
        int some = 0;
        for (std::size_t i = 0; i < m_bars.size(); ++i)
            some += time < m_bars[i].until && flat(m_bars[i].at, at) < within ? 1 : 0;
        return some;
    }
    void clear() { m_bars.clear(); }
    std::size_t size() const { return m_bars.size(); }

private:
    struct Bar { Vec3 at; double until; };

    float m_reach;
    double m_seconds;
    std::vector<Bar> m_bars;                // the oldest first
};

// Whether he stirs at all, and for how long he has pushed in vain.
class Rest
{
public:
    // False as long as he stays within `reach` of where he was. `pushes`: he is at the keys.
    bool stirs(const Vec3& at, double time, bool pushes, float reach)
    {
        const double passed = time - m_last;
        m_last = time;
        const bool same = passed >= 0.0 && passed < 0.5 && flat(at, m_at) <= reach && std::fabs(at.y - m_at.y) <= 0.3f;
        m_at = same ? m_at : at;
        m_seconds = same ? m_seconds + static_cast<float>(passed) : 0.0f;
        m_pushed = !same ? 0.0f : pushes ? m_pushed + static_cast<float>(passed) : m_pushed;
        return !same;
    }
    float seconds() const { return m_seconds; }     // there
    float pushed() const { return m_pushed; }       // of them, at the keys

private:
    Vec3 m_at = {0.0f, 0.0f, 0.0f};
    double m_last = -1000.0;
    float m_seconds = 0.0f, m_pushed = 0.0f;
};

// Where a man has walked lately, and whether he still gets anywhere.
class Trail
{
public:
    // He wants to get on. `share`: less than 1 for who is slow; `ground`: his feet are on it.
    void walk(const Vec3& at, double time, float share = 1.0f, bool ground = true);
    void rest() { m_spent = 0.0f; }         // he has got there
    // Seconds of walking within the same few metres; none yet when he has just come where he had not been.
    float circling() const { return m_spent - m_fresh < 1.0f ? 0.0f : m_spent; }
    Vec3 middle() const;                    // of those
    // Where he came from, at least that far off: the latest place first.
    std::vector<Vec3> back(const Vec3& at, float least) const;
    std::size_t size() const { return m_steps.size(); }

private:
    Vec3 m_first = {0.0f, 0.0f, 0.0f};      // where those seconds began
    float m_x = 0.0f, m_y = 0.0f, m_z = 0.0f, m_spent = 0.0f;
    float m_fresh = 0.0f;                   // of them, until he was last at a new place
    std::vector<Vec3> m_seen;               // the places since then
    int m_looks = 0;
    double m_last = -1000.0;
    std::vector<Vec3> m_steps;
};

inline void Trail::walk(const Vec3& at, double time, float share, bool ground)
{
    const double passed = time - m_last;
    m_last = time;
    if (flat(at, m_first) > 2.5f || std::fabs(at.y - m_first.y) > 2.5f || !(m_spent > 0.0f))
    {
        m_first = at;
        m_spent = m_fresh = m_x = m_y = m_z = 0.0f;
        m_seen.clear();
        m_looks = 0;
    }
    m_spent += passed > 0.0 && passed < 0.25 ? static_cast<float>(passed) * share : 0.0f;
    m_x += at.x;
    m_y += at.y;
    m_z += at.z;
    ++m_looks;
    bool fresh = true;
    for (std::size_t i = 0; i < m_seen.size() && fresh; ++i)
        fresh = flat(m_seen[i], at) >= 0.8f || std::fabs(m_seen[i].y - at.y) >= 1.0f;
    if (fresh)
    {
        m_seen.push_back(at);
        m_fresh = m_spent;
    }
    if (!ground)
        return;
    for (std::size_t i = m_steps.size(); i-- > 0;)
        if (flat(m_steps[i], at) < 0.8f && std::fabs(m_steps[i].y - at.y) < 1.0f)
        {
            m_steps.resize(i + 1);          // he has been here: round in a circle is no way back
            return;
        }
    const float away = m_steps.empty() ? 0.0f : flat(m_steps.back(), at);
    if (away > 8.0f || (!m_steps.empty() && m_steps.back().y - at.y > 0.5f + 0.7f * away))
        m_steps.clear();                    // he drove, or fell down where nobody climbs up again
    if (m_steps.size() >= 32)
        m_steps.erase(m_steps.begin());
    m_steps.push_back(at);
}

inline Vec3 Trail::middle() const
{
    const float looks = static_cast<float>(m_looks > 0 ? m_looks : 1);
    const Vec3 at = {m_x / looks, m_y / looks, m_z / looks};
    return at;
}

inline std::vector<Vec3> Trail::back(const Vec3& at, float least) const
{
    std::vector<Vec3> places;
    for (std::size_t i = m_steps.size(); i-- > 0 && places.size() < 6;)
        if (flat(m_steps[i], at) >= least)
            places.push_back(m_steps[i]);
    return places;
}

// Places where something held soldiers that nobody saw coming. Two men held make it known to their team.
class Traps
{
public:
    explicit Traps(float reach) : m_reach(reach) {}
    // True when that makes it known.
    bool note(const Vec3& at, unsigned int soldier);
    // Whether the straight way runs over a known one, on the same floor.
    bool lies(const Vec3& from, const Vec3& to) const;
    int count() const;                      // of the known ones
    std::size_t size() const { return m_traps.size(); }

private:
    struct Trap { Vec3 at; unsigned int soldier; bool known; };

    float m_reach;
    std::vector<Trap> m_traps;
};

inline bool Traps::note(const Vec3& at, unsigned int soldier)
{
    for (std::size_t i = 0; i < m_traps.size(); ++i)
        if (flat(m_traps[i].at, at) < 1.6f * m_reach && std::fabs(m_traps[i].at.y - at.y) < 1.5f)
        {
            const bool news = !m_traps[i].known && m_traps[i].soldier != soldier;
            m_traps[i].known = m_traps[i].known || news;
            return news;
        }
    for (std::size_t i = 0; m_traps.size() >= 200 && i < m_traps.size(); ++i)
        if (!m_traps[i].known)
        {
            m_traps.erase(m_traps.begin() + i);
            break;
        }
    const Trap trap = {at, soldier, false};
    if (m_traps.size() < 200)
        m_traps.push_back(trap);
    return false;
}

inline bool Traps::lies(const Vec3& from, const Vec3& to) const
{
    for (std::size_t i = 0; i < m_traps.size(); ++i)
        if (m_traps[i].known && comesBy(m_traps[i].at, from, to, m_reach))
            return true;
    return false;
}

inline int Traps::count() const
{
    int known = 0;
    for (std::size_t i = 0; i < m_traps.size(); ++i)
        known += m_traps[i].known ? 1 : 0;
    return known;
}

enum SearchState { SearchIdle, SearchRuns, SearchFound, SearchNearer, SearchFailed };

// A* over a grid around where he stands, as many questions at a time as he is given. A step is asked about only when it
// is the best one left: most never are.
class WaySearch
{
public:
    // To any of `goals`. Looks no further than `within` metres from `from`, at no more than `most` places, `pace` metres
    // from one to the next. `enough`: how close to a goal will do, 0 for the very place.
    void begin(const Vec3& from, const std::vector<Vec3>& goals, float within, int most, float enough, float pace = 0.5f);
    // SearchNearer: no way there, or none that short; way() leads as near as he gets.
    SearchState run(IGround& ground, int questions);
    SearchState state() const { return m_state; }
    const std::vector<Vec3>& way() const { return m_way; }      // from where he stands, without it
    int reached() const { return m_reached; }                   // which of the goals; -1 = none
    std::size_t places() const { return m_nodes.size(); }       // that he gets to; 1: he cannot take a single step

private:
    struct Node { Vec3 at; float spent; int parent, next; short x, z; };
    struct Step
    {
        float guess, spent, height;
        int parent;
        short x, z;                         // or, when it is the last, which goal
        bool last, asked;                   // what it costs is known
        bool operator<(const Step& other) const { return guess > other.guess; }     // the heap gives the best
    };

    Vec3 place(int x, int z) const
    {
        const Vec3 at = {m_from.x + x * m_pace, m_from.y, m_from.z + z * m_pace};
        return at;
    }
    int& first(int x, int z) { return m_first[(z + m_side) * (2 * m_side + 1) + x + m_side]; }
    bool known(int x, int z, float height);
    float left(const Vec3& at) const;
    static bool isBy(const Vec3& at, const Vec3& goal, float metres)
    {
        return flat(at, goal) <= metres && std::fabs(at.y - goal.y) < 1.0f;     // on the same floor
    }
    void push(const Step& step);
    void spread(int from);
    int look(IGround& ground);
    void finish(int last, SearchState state);
    int straighten(IGround& ground);

    SearchState m_state = SearchIdle, m_result = SearchIdle;
    Vec3 m_from = {0.0f, 0.0f, 0.0f};
    std::vector<Vec3> m_goals;
    float m_within = 0.0f, m_enough = 0.0f, m_pace = 0.5f;
    int m_most = 0, m_side = 0, m_best = 0, m_reached = -1;
    float m_bestLeft = 0.0f;
    std::vector<Node> m_nodes;
    std::vector<Step> m_steps;
    std::vector<int> m_first;               // by cell: its last node, then Node::next
    std::vector<Vec3> m_corners, m_way;
    std::size_t m_corner = 0, m_open = 0, m_shut = 0;
};

inline void WaySearch::begin(const Vec3& from, const std::vector<Vec3>& goals, float within, int most, float enough,
                             float pace)
{
    m_state = SearchRuns;
    m_result = SearchIdle;
    m_from = from;
    m_goals = goals;
    m_reached = -1;
    m_within = within;
    m_enough = enough;
    m_most = most;
    m_pace = pace;
    m_side = static_cast<int>(std::ceil(within / pace)) + 1;
    m_nodes.clear();
    m_steps.clear();
    m_corners.clear();
    m_way.clear();
    m_first.assign((2 * m_side + 1) * (2 * m_side + 1), -1);
    const Node start = {from, 0.0f, -1, -1, 0, 0};
    m_nodes.push_back(start);
    first(0, 0) = 0;
    m_best = 0;
    m_bestLeft = left(from);
    spread(0);
}

inline SearchState WaySearch::run(IGround& ground, int questions)
{
    while (m_state == SearchRuns && questions > 0)
        questions -= m_corners.empty() ? look(ground) : straighten(ground);
    return m_state;
}

// Two floors are further apart than a man climbs in one step.
inline bool WaySearch::known(int x, int z, float height)
{
    for (int i = first(x, z); i >= 0; i = m_nodes[i].next)
        if (std::fabs(m_nodes[i].at.y - height) < 1.0f)
            return true;
    return false;
}

// At least that many metres: along the grid, and nobody climbs steeper than one in one.
inline float WaySearch::left(const Vec3& at) const
{
    float least = 1.0e6f;
    for (std::size_t i = 0; i < m_goals.size(); ++i)
    {
        const float x = std::fabs(at.x - m_goals[i].x), z = std::fabs(at.z - m_goals[i].z);
        least = std::min(least, std::max(std::max(x, z) + 0.4142f * std::min(x, z), std::fabs(at.y - m_goals[i].y)));
    }
    return least;
}

inline void WaySearch::push(const Step& step)
{
    m_steps.push_back(step);
    std::push_heap(m_steps.begin(), m_steps.end());
}

inline void WaySearch::spread(int from)
{
    const Node node = m_nodes[from];
    const float haste = 1.1f;               // rather soon than the very shortest
    for (int x = -1; x <= 1; ++x)
        for (int z = -1; z <= 1; ++z)
        {
            Vec3 at = place(node.x + x, node.z + z);
            if ((!x && !z) || flat(at, m_from) > m_within || known(node.x + x, node.z + z, node.at.y))
                continue;
            at.y = node.at.y;
            const float spent = node.spent + (x && z ? 1.4142f : 1.0f) * m_pace;
            const Step step = {spent + haste * left(at), spent, 0.0f, from, static_cast<short>(node.x + x),
                               static_cast<short>(node.z + z), false, false};
            push(step);
        }
    for (std::size_t i = 0; m_enough <= 0.0f && i < m_goals.size(); ++i)
        if (isBy(node.at, m_goals[i], 1.5f * m_pace))
        {
            const float spent = node.spent + flat(node.at, m_goals[i]);
            const Step step = {spent, spent, 0.0f, from, static_cast<short>(i), 0, true, false};
            push(step);
        }
}

// The best step left. Returns how many questions that took.
inline int WaySearch::look(IGround& ground)
{
    if (m_steps.empty() || static_cast<int>(m_nodes.size()) >= m_most)
    {
        if (m_bestLeft < left(m_from) - 1.0f)
            finish(m_best, SearchNearer);
        else
            m_state = SearchFailed;
        return 0;
    }
    std::pop_heap(m_steps.begin(), m_steps.end());
    Step step = m_steps.back();
    m_steps.pop_back();
    const Vec3 from = m_nodes[step.parent].at;
    if (!step.last && known(step.x, step.z, step.asked ? step.height : from.y))
        return 0;
    Vec3 at = step.last ? m_goals[step.x] : place(step.x, step.z);
    at.y = step.asked ? step.height : from.y;
    int questions = 0;
    if (!step.asked)
    {
        float cost = 1.0f;
        questions = 1;
        if (!ground.stands(at, from.y, cost) || (!step.last && known(step.x, step.z, at.y)))
            return questions;
        questions = 2;
        if (!ground.passes(from, at, cost))
            return questions;
        if (cost > 1.0f)                    // others may be better now
        {
            const float more = (cost - 1.0f) * flat(from, at);
            step.guess += more;
            step.spent += more;
            step.height = at.y;
            step.asked = true;
            push(step);
            return questions;
        }
    }
    const Node node = {at, step.spent, step.parent, step.last ? -1 : first(step.x, step.z), step.x, step.z};
    const int index = static_cast<int>(m_nodes.size());
    m_nodes.push_back(node);
    if (!step.last)
        first(step.x, step.z) = index;
    m_reached = step.last ? step.x : -1;
    for (std::size_t i = 0; m_reached < 0 && m_enough > 0.0f && i < m_goals.size(); ++i)
        if (isBy(at, m_goals[i], m_enough))
            m_reached = static_cast<int>(i);
    if (m_reached >= 0)
    {
        finish(index, SearchFound);
        return questions;
    }
    if (left(at) < m_bestLeft)
    {
        m_best = index;
        m_bestLeft = left(at);
    }
    spread(index);
    return questions;
}

// The corners of the way, from where he stands.
inline void WaySearch::finish(int last, SearchState state)
{
    m_result = state;
    bool hardNext = false;
    for (int i = last; i >= 0; i = m_nodes[i].parent)
    {
        const std::size_t count = m_corners.size();
        const int before = m_nodes[i].parent;
        const bool hard = before >= 0 && m_nodes[i].spent - m_nodes[before].spent > 1.05f * flat(m_nodes[i].at, m_nodes[before].at);
        const bool plain = !hard && !hardNext;
        hardNext = hard;
        // Straight on over even ground is no corner; where he jumps is one.
        if (plain && count && before >= 0 && i != last)
        {
            const Vec3& a = m_corners[count - 1];
            const Vec3& b = m_nodes[i].at;
            const Vec3& c = m_nodes[before].at;
            const float one = flat(a, b), two = flat(b, c);
            if (one > 0.0f && two > 0.0f && std::fabs((b.x - a.x) * (c.z - b.z) - (b.z - a.z) * (c.x - b.x)) < 0.001f * one * two
                && std::fabs((b.y - a.y) / one - (c.y - b.y) / two) < 0.1f)
                continue;
        }
        m_corners.push_back(m_nodes[i].at);
    }
    std::reverse(m_corners.begin(), m_corners.end());
    m_corner = 0;
    m_open = 1;
    m_shut = m_corners.size();
    if (m_corners.size() < 2)
        m_state = SearchFailed;
}

// Cuts corners where he can: from one, straight to the furthest that the body reaches.
inline int WaySearch::straighten(IGround& ground)
{
    int questions = 0;
    if (m_shut - m_open > 1)
    {
        const std::size_t to = m_shut == m_corners.size() ? m_shut - 1 : (m_open + m_shut) / 2;
        Vec3 at = m_corners[m_corner];
        const Vec3 end = m_corners[to], start = at;
        const int steps = static_cast<int>(std::ceil(flat(start, end) / 0.5f));
        bool open = true;
        for (int i = 1; i <= steps && open; ++i)
        {
            const float share = static_cast<float>(i) / steps;
            Vec3 next = {start.x + (end.x - start.x) * share, at.y, start.z + (end.z - start.z) * share};
            float cost = 1.0f;
            questions += 2;
            open = ground.stands(next, at.y, cost) && ground.passes(at, next, cost) && cost <= 1.0f;
            at = next;
        }
        if (open && std::fabs(at.y - end.y) < 1.0f)
        {
            m_open = to;
            if (to + 1 == m_corners.size())
                m_shut = to + 1;
        }
        else
            m_shut = to;
        if (m_shut - m_open > 1)
            return questions;
    }
    m_way.push_back(m_corners[m_open]);
    m_corner = m_open;
    m_open = m_corner + 1;
    m_shut = m_corners.size();
    if (m_open >= m_corners.size())
        m_state = m_result;
    return questions;
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
