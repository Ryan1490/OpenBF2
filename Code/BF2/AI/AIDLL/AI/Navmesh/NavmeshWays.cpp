// [CHOSEN, not recovered] docs/navmesh.md.

#include "NavmeshWays.h"

#include <algorithm>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <exception>
#include <new>

#include "../../../../External/recastnavigation/Detour/Include/DetourAlloc.h"
#include "../../../../External/recastnavigation/Detour/Include/DetourCommon.h"
#include "../../../../External/recastnavigation/Detour/Include/DetourNode.h"

namespace dice {
namespace hfe {
namespace ai {

namespace {

const unsigned int kFrames = 2;         // from the question to the answer
const unsigned int kForgotten = 60;     // frames nobody asks for it any more
const unsigned int kRefused = 60;       // frames a refusal holds for who asks the same again from where he was
const int kNodes = 8192;
const int kMostPolygons = 2048, kMostCorners = 512;
const float kSmall = 250.0f;            // square metres: a crate, a lorry, a ledge. Nobody stays there
const float kDuck = 2.0f, kCare = 3.0f, kAway = 8.0f;   // what a metre costs crouched, along a drop, and where he should not be
const float kOff = 6.0f, kLeap = 6.5f;  // metres aside and down to get off something that leads nowhere; deeper kills
const float kRound = 0.25f;             // metres he keeps off the corners when there is room
typedef std::chrono::steady_clock Clock;

struct Reach { float around, up, down; };
// Where he wants to go: there, or the nearest place to it.
const Reach kGoals[] = {{0.6f, 2.0f, 3.0f}, {2.0f, 2.5f, 3.0f}, {6.0f, 3.0f, 4.0f}};
const float kAfloat = 1.0f;             // metres a boat's own place lies above the water at most, or under it

float flat(const Vec3& a, const Vec3& b)
{
    return std::sqrt((b.x - a.x) * (b.x - a.x) + (b.z - a.z) * (b.z - a.z));
}

float metres(const Vec3& a, const Vec3& b)
{
    return std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y) + (b.z - a.z) * (b.z - a.z));
}

bool isWay(const dtPoly& polygon) { return polygon.getType() == DT_POLYTYPE_OFFMESH_CONNECTION; }

bool isHome(const dtPoly& polygon)      // where he may stay
{
    return !isWay(polygon) && (polygon.flags & FlagOpen) && !(polygon.flags & FlagOutside)
        && (polygon.getArea() == AreaStand || polygon.getArea() == AreaCrouch || polygon.getArea() == AreaBrink);
}

// Water within the combat area. He swims where no dry way leads.
bool isSwum(const dtPoly& polygon)
{
    return !isWay(polygon) && (polygon.flags & FlagOpen) && !(polygon.flags & FlagOutside) && polygon.getArea() == AreaSwim;
}

// What may be walked, and at what price.
class Ground : public dtQueryFilter
{
public:
    Ground() : upright(false), sure(false), swims(false), abroad(false), allowed(0), stamp(0), across(0) {}
    bool upright;                       // not where he would have to duck, nor along a drop
    bool sure, swims;                   // not along a drop; also through the water
    bool abroad;                        // also outside the combat area and in the water: to get out of there
    const std::vector<unsigned int>* allowed;           // by square: those marked with `stamp`, all without it
    unsigned int stamp;
    int across;

    virtual bool passFilter(const dtPolyRef, const dtMeshTile* tile, const dtPoly* polygon) const
    {
        if (isWay(*polygon))
            return (polygon->flags & FlagOpen) != 0;
        if (abroad ? !(polygon->flags & FlagOpen) : !(isHome(*polygon) || (swims && isSwum(*polygon)))
            || (upright && polygon->getArea() != AreaStand) || (sure && polygon->getArea() == AreaBrink))
            return false;
        return !allowed || (*allowed)[tile->header->y * across + tile->header->x] == stamp;
    }
    virtual float getCost(const float* from, const float* to, const dtPolyRef, const dtMeshTile*, const dtPoly*, const dtPolyRef,
                          const dtMeshTile*, const dtPoly* polygon, const dtPolyRef, const dtMeshTile*, const dtPoly*) const
    {
        if (isWay(*polygon))
        {
            const Vec3 a = {from[0], from[1], from[2]}, b = {to[0], to[1], to[2]};
            return crossingCost(polygon->getArea() - AreaJoin, a, b);
        }
        const unsigned char area = polygon->getArea();
        return dtVdist(from, to) * (swims && area == AreaSwim ? kSwum : !isHome(*polygon) ? kAway : area == AreaBrink ? kCare
                                    : area == AreaCrouch ? kDuck : 1.0f);
    }
};

// The polygons that meet on a place: a corner belongs to several.
class Around : public dtPolyQuery
{
public:
    Around(const dtNavMeshQuery& query, const Vec3& at) : count(0), m_query(query), m_at(at) {}
    dtPolyRef found[16];
    int count;

    virtual void process(const dtMeshTile*, dtPoly** polygons, dtPolyRef* refs, int some)
    {
        for (int i = 0; i < some && count < 16; ++i)
        {
            Vec3 on;
            if (isHome(*polygons[i]) && !dtStatusFailed(m_query.closestPointOnPoly(refs[i], &m_at.x, &on.x, 0)) && flat(m_at, on) < 0.02f)
                found[count++] = refs[i];
        }
    }

private:
    Around& operator=(const Around&);
    const dtNavMeshQuery& m_query;
    const Vec3 m_at;
};

// The polygon under a place, in use or not.
class Under : public dtPolyQuery
{
public:
    Under(const dtNavMeshQuery& query, const Vec3& at) : best(0), m_query(query), m_at(at), m_cost(1e9f) {}
    dtPolyRef best;

    virtual void process(const dtMeshTile*, dtPoly** polygons, dtPolyRef* refs, int count)
    {
        for (int i = 0; i < count; ++i)
        {
            Vec3 on;
            if (isWay(*polygons[i]) || dtStatusFailed(m_query.closestPointOnPoly(refs[i], &m_at.x, &on.x, 0)))
                continue;
            const float cost = flat(m_at, on) + std::fabs(on.y - m_at.y) * 0.5f;
            if (cost >= m_cost)
                continue;
            m_cost = cost;
            best = refs[i];
        }
    }

private:
    Under& operator=(const Under&);
    const dtNavMeshQuery& m_query;
    const Vec3 m_at;
    float m_cost;
};

// What he stands on or swims in, whether he should be there or not.
dtPolyRef beneath(const dtNavMeshQuery& query, const Vec3& at)
{
    Under under(query, at);
    const dtQueryFilter all;
    const float around[3] = {0.6f, 1.5f, 0.6f};
    query.queryPolygons(&at.x, around, &all, &under);
    return under.best;
}

} // namespace

// What one search needs. Each thread has its own.
class NavmeshWays::Walker
{
public:
    Walker() : m_store(0), m_stamp(0) {}

    bool open(const NavmeshStore& store, int nodes)
    {
        m_store = &store;
        m_ground.across = store.grid().across;
        void* const room = dtAlloc(1u << 20, DT_ALLOC_TEMP);        // three times what it takes; it does not look whether it got it
        if (!room)
            return false;
        dtFree(room);
        return !dtStatusFailed(m_query.init(store.mesh(), nodes));
    }
    const dtNavMeshQuery& query() const { return m_query; }

    // False when there is no way.
    bool walk(const Vec3& from, const Vec3& to, const std::vector<unsigned int>& first, unsigned int rooms,
              std::vector<WayPoint>& way);
    int polygons() const { return m_query.getNodePool()->getNodeCount(); }

    bool straight(const NavmeshSpot& from, const Vec3& to, bool upright, NavmeshSpot& end) const;

private:
    bool ray(const NavmeshSpot& from, const Vec3& to, const Ground& ground, NavmeshSpot& end) const;
    bool findGoal(const Vec3& to, int zone, NavmeshSpot& goal) const;
    bool findGoal(const Vec3& to, int zone, int coast, NavmeshSpot& goal, bool& swims) const;
    bool leave(const Vec3& from, dtPolyRef polygon, int zone, NavmeshSpot& start);
    bool corridor(const NavmeshSpot& from, const NavmeshSpot& to, const std::vector<unsigned int>& first, unsigned int rooms);
    bool cross(const NavmeshSpot& from, const NavmeshSpot& to, bool limited);
    bool point(const NavmeshSpot& from, const NavmeshSpot& to, std::vector<WayPoint>& way);
    bool stretch(const Vec3& from, const Vec3& to, std::size_t first, std::size_t last, std::vector<WayPoint>& way);
    void keepOff(std::vector<WayPoint>& way);
    void round(std::vector<WayPoint>& way);

    struct Node
    {
        float spent;
        unsigned int before, stamp;
        Vec3 at;                                // where he enters the room
        bool closed;
    };

    const NavmeshStore* m_store;
    dtNavMeshQuery m_query;
    Ground m_ground;
    unsigned int m_stamp;
    std::vector<Node> m_nodes;                  // by the rank of the room
    std::vector<std::pair<float, unsigned int> > m_heap;
    std::vector<unsigned int> m_allowed;
    std::vector<dtPolyRef> m_lead, m_path;      // out of where he should not be; then on
};

bool NavmeshWays::Walker::findGoal(const Vec3& to, int zone, NavmeshSpot& goal) const
{
    for (std::size_t i = 0; i < sizeof(kGoals) / sizeof(kGoals[0]); ++i)
        if (m_store->find(to, kGoals[i].around, kGoals[i].up, kGoals[i].down, zone, goal))
            return true;
    return false;
}

// The same for who swims if he has to. What he would swim right to comes before what he could only walk near; a place in the
// water, beside a boat, after those on land.
bool NavmeshWays::Walker::findGoal(const Vec3& to, int zone, int coast, NavmeshSpot& goal, bool& swims) const
{
    enum How { Walks, Swims, Afloat };
    static const struct Try { int reach; How how; } kTries[] = {
        {0, Walks}, {1, Walks}, {0, Swims}, {1, Swims}, {1, Afloat}, {2, Walks}, {2, Swims}, {2, Afloat}};
    for (std::size_t i = 0; i < sizeof(kTries) / sizeof(kTries[0]); ++i)
    {
        const Reach& reach = kGoals[kTries[i].reach];
        const How how = kTries[i].how;
        swims = how != Walks;
        if ((swims ? coast : zone) < 0)
            continue;
        if (how == Afloat ? m_store->findWater(to, reach.around, kAfloat, kAfloat + 1.0f, coast, goal)
                          : m_store->find(to, reach.around, reach.up, reach.down, swims ? coast : zone, goal, swims ? GroupCoast : GroupZone))
            return true;
    }
    return false;
}

// From outside the combat area, or from water that leads nowhere: by the polygons there to the nearest one of that zone, or of
// any wide one.
bool NavmeshWays::Walker::leave(const Vec3& from, dtPolyRef polygon, int zone, NavmeshSpot& start)
{
    static const float kReaches[] = {25.0f, 120.0f, 600.0f};
    m_ground.abroad = true;
    m_ground.allowed = 0;
    std::vector<dtPolyRef> found(kNodes / 2), before(kNodes / 2);
    int goal = -1;
    for (std::size_t i = 0; i < sizeof(kReaches) / sizeof(kReaches[0]) && goal < 0; ++i)
    {
        int count = 0;
        if (dtStatusFailed(m_query.findPolysAroundCircle(polygon, &from.x, kReaches[i], &m_ground, &found[0], &before[0], 0, &count,
                                                         static_cast<int>(found.size()))))
            break;
        for (int j = 0; j < count && goal < 0; ++j)             // the cheapest first
        {
            const int there = m_store->zoneOf(found[j]);
            if (there >= 0 && (zone >= 0 ? there == zone : m_store->areaOfZone(there) > kSmall))
                goal = j;
        }
    }
    m_ground.abroad = false;
    if (goal < 0)
        return false;
    std::map<dtPolyRef, dtPolyRef> parents;
    for (int i = 0; i <= goal; ++i)
        parents[found[i]] = before[i];
    m_lead.clear();
    for (dtPolyRef one = found[goal]; one && m_lead.size() < found.size(); one = parents[one])
        m_lead.push_back(one);
    std::reverse(m_lead.begin(), m_lead.end());
    start.polygon = found[goal];
    return !dtStatusFailed(m_query.closestPointOnPoly(start.polygon, &from.x, &start.at.x, 0));
}

// Over the rooms first: which squares the way goes through. The polygons are searched there alone.
bool NavmeshWays::Walker::corridor(const NavmeshSpot& from, const NavmeshSpot& to, const std::vector<unsigned int>& first,
                                   unsigned int rooms)
{
    const unsigned int start = m_store->roomOf(from.polygon), goal = m_store->roomOf(to.polygon);
    if (start == kNoRoom || goal == kNoRoom)
        return false;
    if (m_nodes.size() < rooms)
        m_nodes.resize(rooms, Node());
    m_allowed.resize(m_store->grid().count(), 0);
    if (!++m_stamp)                             // after four thousand million searches
    {
        m_nodes.assign(m_nodes.size(), Node());
        m_allowed.assign(m_allowed.size(), 0);
        m_stamp = 1;
    }
    const auto rank = [&](unsigned int room) { return first[room >> 12] + (room & 0xFFF); };
    const auto later = [](const std::pair<float, unsigned int>& a, const std::pair<float, unsigned int>& b) { return a > b; };
    Node& begin = m_nodes[rank(start)];
    begin.spent = 0.0f;
    begin.before = kNoRoom;
    begin.stamp = m_stamp;
    begin.at = from.at;
    begin.closed = false;
    m_heap.assign(1, std::make_pair(metres(from.at, to.at), start));
    while (!m_heap.empty())
    {
        std::pop_heap(m_heap.begin(), m_heap.end(), later);
        const unsigned int room = m_heap.back().second;
        m_heap.pop_back();
        Node& here = m_nodes[rank(room)];
        if (here.closed)
            continue;
        here.closed = true;
        if (room == goal)
            break;
        const NavmeshRoom& own = *m_store->room(room);
        for (std::size_t i = 0; i < own.doors.size(); ++i)
        {
            const NavmeshRoom::Door& door = own.doors[i];
            if (door.wet && !m_ground.swims)
                continue;
            Node& next = m_nodes[rank(door.room)];
            const float spent = here.spent + metres(here.at, door.at) * own.pace + door.cost;
            if (next.stamp == m_stamp && (next.closed || next.spent <= spent))
                continue;
            next.spent = spent;
            next.before = room;
            next.stamp = m_stamp;
            next.at = door.to;
            next.closed = false;
            m_heap.push_back(std::make_pair(spent + metres(door.to, to.at), door.room));
            std::push_heap(m_heap.begin(), m_heap.end(), later);
        }
    }
    if (m_nodes[rank(goal)].stamp != m_stamp || !m_nodes[rank(goal)].closed)
        return false;
    const int across = m_store->grid().across, along = m_store->grid().along;
    for (unsigned int room = goal; room != kNoRoom; room = m_nodes[rank(room)].before)
    {
        const int x = static_cast<int>(room >> 12) % across, z = static_cast<int>(room >> 12) / across;
        for (int nz = std::max(0, z - 1); nz <= std::min(along - 1, z + 1); ++nz)
            for (int nx = std::max(0, x - 1); nx <= std::min(across - 1, x + 1); ++nx)
                m_allowed[nz * across + nx] = m_stamp;
    }
    return true;
}

bool NavmeshWays::Walker::cross(const NavmeshSpot& from, const NavmeshSpot& to, bool limited)
{
    m_ground.allowed = limited ? &m_allowed : 0;
    m_ground.stamp = m_stamp;
    m_path.resize(kMostPolygons);
    int count = 0;
    const dtStatus status = m_query.findPath(from.polygon, to.polygon, &from.at.x, &to.at.x, &m_ground, &m_path[0], &count, kMostPolygons);
    m_path.resize(count);
    return !dtStatusFailed(status) && count && m_path.back() == to.polygon;
}

// The corners of the way through the polygons, with how he gets from one to the next. Each stretch between two joins by itself:
// over the whole Detour leaves out a join that starts where he stands, or where the one before ends.
bool NavmeshWays::Walker::point(const NavmeshSpot& from, const NavmeshSpot& to, std::vector<WayPoint>& way)
{
    const dtNavMesh& mesh = *m_store->mesh();
    const WayPoint start = {from.at, kWorldFrame, CrossWalk, PostureStand, -1};
    way.push_back(start);
    for (std::size_t first = 0; first < m_path.size(); ++first)
    {
        const dtOffMeshConnection* join = 0;
        std::size_t last = first;
        while (last < m_path.size() && !(join = mesh.getOffMeshConnectionByRef(m_path[last])))
            ++last;
        const Vec3 at = way.back().at;
        Vec3 near = to.at, far = to.at;
        if (join && dtStatusFailed(mesh.getOffMeshConnectionPolyEndPoints(last ? m_path[last - 1] : 0, m_path[last], &near.x, &far.x)))
            return false;
        if (last > first && !stretch(at, near, first, last, way))
            return false;
        if (!join)
            break;
        const NavmeshJoin* const known = join->userId < m_store->joins().size() ? &m_store->joins()[join->userId] : 0;
        const WayPoint landing = {far, kWorldFrame, known ? known->crossing : static_cast<unsigned char>(CrossWalk), PostureStand,
                                  known ? known->ladder : static_cast<short>(-1)};
        way.push_back(landing);
        first = last;
    }
    return !m_path.empty();
}

// From the last point on.
bool NavmeshWays::Walker::stretch(const Vec3& from, const Vec3& to, std::size_t first, std::size_t last, std::vector<WayPoint>& way)
{
    float corners[kMostCorners * 3];
    unsigned char flags[kMostCorners];
    dtPolyRef refs[kMostCorners];
    int count = 0;
    m_query.findStraightPath(&from.x, &to.x, &m_path[first], static_cast<int>(last - first), corners, flags, refs, &count, kMostCorners,
                             DT_STRAIGHTPATH_AREA_CROSSINGS);
    unsigned char crossing = CrossWalk, posture = PostureStand;
    for (int i = 0; i < count; ++i)
    {
        const WayPoint point = {{corners[i * 3], corners[i * 3 + 1], corners[i * 3 + 2]}, kWorldFrame, crossing, posture, -1};
        // A corner twice, where two areas meet on it: the second says how he goes on.
        if (i > 0 && !(crossing == CrossWalk && flat(way.back().at, point.at) < 0.01f && std::fabs(way.back().at.y - point.at.y) < 0.3f))
            way.push_back(point);
        unsigned char area = AreaStand;
        if (refs[i])
            m_store->mesh()->getPolyArea(refs[i], &area);
        crossing = static_cast<unsigned char>(area == AreaSwim ? CrossSwim : CrossWalk);
        posture = static_cast<unsigned char>(area == AreaCrouch ? PostureCrouch : area == AreaLie ? PostureProne
                                             : area == AreaBrink ? PostureEdge : PostureStand);
    }
    return count > 0;
}

// Detour judges a way by the middles of the edges it crosses: it may lead along a drop where there is room beside it. Such a
// stretch is looked for once more over sure ground alone.
void NavmeshWays::Walker::keepOff(std::vector<WayPoint>& way)
{
    for (std::size_t first = 1; first < way.size(); ++first)
    {
        float price = 0.0f;
        std::size_t end = first;
        for (; end < way.size() && way[end].crossing == CrossWalk && way[end].posture == PostureEdge; ++end)
            price += kCare * flat(way[end - 1].at, way[end].at);
        NavmeshSpot from, to;
        std::vector<WayPoint> round;
        if (end == first || !m_store->find(way[first - 1].at, 1.0f, 0.8f, 0.8f, -1, from, GroupZone, true)
            || !m_store->find(way[end - 1].at, 1.0f, 0.8f, 0.8f, -1, to, GroupZone, true))
            continue;
        m_ground.sure = true;
        const bool found = cross(from, to, true) && point(from, to, round);
        m_ground.sure = false;
        const float into = flat(way[first - 1].at, from.at), out = flat(to.at, way[end - 1].at);
        price -= kCare * (into + out);
        for (std::size_t i = 1; i < round.size(); ++i)
            price -= round[i].crossing == CrossWalk ? flat(round[i - 1].at, round[i].at) * (round[i].posture == PostureCrouch ? kDuck : 1.0f) : 1e6f;
        if (!found || price <= 0.0f)
            continue;
        round[0].posture = PostureEdge;
        if (into < 0.1f)
            round.erase(round.begin());
        if (out > 0.1f)
            round.push_back(way[end - 1]);
        way.erase(way.begin() + first, way.begin() + end);
        way.insert(way.begin() + first, round.begin(), round.end());
        first += round.size();
    }
}

// The way hugs the corners of the mesh. He goes a little wider round them where there is room, and then runs on.
void NavmeshWays::Walker::round(std::vector<WayPoint>& way)
{
    for (std::size_t i = 1; i + 1 < way.size(); ++i)
    {
        const Vec3 &before = way[i - 1].at, at = way[i].at, &next = way[i + 1].at;
        const float in = flat(before, at), out = flat(at, next);
        if (way[i].crossing != CrossWalk || way[i + 1].crossing != CrossWalk || in < 0.5f || out < 0.5f)
            continue;
        Vec3 away = {(at.x - before.x) / in - (next.x - at.x) / out, 0.0f, (at.z - before.z) / in - (next.z - at.z) / out};
        const float bend = std::sqrt(away.x * away.x + away.z * away.z);
        if (bend < 0.15f)
            continue;                           // nearly straight on
        NavmeshSpot here, wide, end;
        if (!m_store->find(at, 0.05f, 0.3f, 0.3f, -1, here))
            continue;
        const Vec3 to = {at.x + away.x / bend * kRound * 2.0f, at.y, at.z + away.z / bend * kRound * 2.0f};
        straight(here, to, false, wide);
        const float room = flat(at, wide.at), share = room > 0.05f ? std::min(0.5f, kRound / room) : 0.0f;
        if (share <= 0.0f)
            continue;
        const Vec3 moved = {at.x + (wide.at.x - at.x) * share, at.y + (wide.at.y - at.y) * share, at.z + (wide.at.z - at.z) * share};
        NavmeshSpot from;
        const bool upright = way[i].posture == PostureStand, after = way[i + 1].posture == PostureStand;
        if (!m_store->find(before, 0.05f, 0.5f, 0.5f, -1, from) || !straight(from, moved, upright, wide)
            || !straight(wide, next, after, end))
            continue;
        way[i].at = wide.at;
    }
}

bool NavmeshWays::Walker::straight(const NavmeshSpot& from, const Vec3& to, bool upright, NavmeshSpot& end) const
{
    Ground ground;
    ground.upright = upright;
    if (ray(from, to, ground, end))
        return true;
    if (flat(from.at, end.at) > 0.05f)
        return false;
    // From a corner it goes on in one of the polygons that meet there, not always in the one he was found on.
    Around around(m_query, from.at);
    const dtQueryFilter all;
    const float near[3] = {0.02f, 0.3f, 0.02f};
    m_query.queryPolygons(&from.at.x, near, &all, &around);
    for (int i = 0; i < around.count; ++i)
    {
        const NavmeshSpot other = {around.found[i], from.at};
        NavmeshSpot there;
        const bool good = other.polygon != from.polygon && ray(other, to, ground, there);
        if (good || (other.polygon != from.polygon && flat(from.at, there.at) > flat(from.at, end.at)))
            end = there;
        if (good)
            return true;
    }
    return false;
}

bool NavmeshWays::Walker::ray(const NavmeshSpot& from, const Vec3& to, const Ground& ground, NavmeshSpot& end) const
{
    dtPolyRef passed[256];
    dtRaycastHit hit;
    hit.path = passed;
    hit.maxPath = 256;
    end = from;
    if (dtStatusFailed(m_query.raycast(from.polygon, &from.at.x, &to.x, &ground, 0, &hit)) || !hit.pathCount)
        return false;
    const float share = std::min(hit.t, 1.0f), left = flat(from.at, to) * (1.0f - share);
    end.polygon = passed[hit.pathCount - 1];
    const Vec3 at = {from.at.x + (to.x - from.at.x) * share, from.at.y, from.at.z + (to.z - from.at.z) * share};
    if (dtStatusFailed(m_query.closestPointOnPoly(end.polygon, &at.x, &end.at.x, 0)))
        end.at = at;
    // It looks at the plan alone: the floor it ends on may be another one.
    return left < 0.05f && std::fabs(end.at.y - to.y) < 2.0f;
}

bool NavmeshWays::Walker::walk(const Vec3& from, const Vec3& to, const std::vector<unsigned int>& first, unsigned int rooms,
                               std::vector<WayPoint>& way)
{
    way.clear();
    m_lead.clear();
    m_query.getNodePool()->clear();
    m_ground.swims = false;
    NavmeshSpot start, goal;
    bool steps = false;                         // off something that leads nowhere, or back onto the mesh
    const bool on = m_store->find(from, 0.6f, 0.6f, 1.5f, -1, start);
    if (on)
    {
        const int own = m_store->zoneOf(start.polygon);
        const bool there = findGoal(to, own, m_store->coastOf(start.polygon), goal, m_ground.swims);
        if (!there || m_ground.swims)
        {
            NavmeshSpot below;
            steps = findGoal(to, -1, below) && m_store->areaOfZone(m_store->zoneOf(below.polygon)) > m_store->areaOfZone(own)
                    && m_store->find(from, kOff, 1.0f, kLeap, m_store->zoneOf(below.polygon), start);
            if (!steps && !there)
                return false;
            if (steps)
                goal = below;
            m_ground.swims = !steps;
        }
    }
    else
    {
        const dtPolyRef under = beneath(m_query, from);
        const int coast = m_store->coastOf(under);
        if (coast >= 0 && findGoal(to, m_store->zoneOf(under), coast, goal, m_ground.swims)
            && !dtStatusFailed(m_query.closestPointOnPoly(under, &from.x, &start.at.x, 0)))
            start.polygon = under;
        else
        {
            m_ground.swims = false;
            const int zone = findGoal(to, -1, goal) ? m_store->zoneOf(goal.polygon) : -1;
            if (zone < 0)
                return false;
            if (under ? !leave(from, under, zone, start) : !m_store->find(from, kOff, 1.0f, kLeap, zone, start))
                return false;
            steps = !under;
        }
    }
    const bool limited = corridor(start, goal, first, rooms);
    if (!limited || (!cross(start, goal, true) && !cross(start, goal, false)))
        return false;
    const WayPoint here = {from, kWorldFrame, CrossWalk, PostureStand, -1};
    if (steps)
        way.push_back(here);
    if (!m_lead.empty())
    {
        m_lead.pop_back();                      // the first polygon of the rest
        m_path.insert(m_path.begin(), m_lead.begin(), m_lead.end());
        start.at = from;
        start.polygon = m_path[0];
    }
    const std::size_t walked = way.size();
    if (!point(start, goal, way))
        return false;
    if (steps)
        way[walked].crossing = static_cast<unsigned char>(way[walked].at.y < from.y - 0.5f ? CrossFall : CrossWalk);
    keepOff(way);
    round(way);
    return true;
}

// ---- who asks, and when he is answered

NavmeshWays::NavmeshWays() : stats(), m_store(0), m_rooms(0), m_frame(1), m_perFrame(16), m_handed(0), m_busy(0), m_ends(false) {}

NavmeshWays::~NavmeshWays() { close(); }

void NavmeshWays::open(const NavmeshStore& store, int threads, int perFrame)
{
    close();
    m_own.reset(new Walker);
    if (!store.isOpen() || !m_own->open(store, kNodes))
    {
        m_own.reset();
        return;
    }
    m_store = &store;
    m_perFrame = std::max(1, perFrame);
    changed();
    m_threads.reserve(std::max(0, threads));
    try
    {
        for (int i = 0; i < threads; ++i)
            m_threads.push_back(std::thread([this] { run(); }));
    }
    catch (const std::exception&) {}                 // those there are do it, or the calling one
}

void NavmeshWays::close()
{
    {
        const std::lock_guard<std::mutex> hold(m_lock);
        m_ends = true;
        m_jobs.clear();
        m_wake.notify_all();
    }
    for (std::size_t i = 0; i < m_threads.size(); ++i)
        m_threads[i].join();
    m_threads.clear();
    m_ends = false;
    m_searches.clear();
    m_refusals.clear();
    m_waiting.clear();
    m_own.reset();
    m_store = 0;
}

void NavmeshWays::changed()
{
    m_refusals.clear();
    m_first.assign(m_store->grid().count(), 0);
    m_rooms = 0;
    for (std::size_t i = 0; i < m_first.size(); ++i)
    {
        m_first[i] = m_rooms;
        m_rooms += m_store->roomsOf(static_cast<int>(i));
    }
}

void NavmeshWays::solve(Walker& walker, Search& search) const
{
    const Clock::time_point start = Clock::now();
    try
    {
        search.found = walker.walk(search.from, search.to, m_first, m_rooms, search.way);
    }
    catch (const std::bad_alloc&)
    {
        search.found = false;
    }
    search.polygons = walker.polygons();
    search.microseconds = std::chrono::duration<double, std::micro>(Clock::now() - start).count();
}

// One thread of the search. The store is only read while m_busy or m_jobs say that somebody is at it.
void NavmeshWays::run()
{
    Walker walker;
    if (!walker.open(*m_store, kNodes))
        return;                                         // the others do it, or the calling thread
    std::unique_lock<std::mutex> hold(m_lock);
    for (;;)
    {
        m_wake.wait(hold, [this] { return m_ends || !m_jobs.empty(); });
        if (m_ends)
            return;
        const Task search = m_jobs.front();
        m_jobs.pop_front();
        ++m_busy;
        hold.unlock();
        solve(walker, *search);
        hold.lock();
        search->done = true;
        --m_busy;
        m_ready.notify_all();
    }
}

// The game takes a job rather than stand and wait. False when there is none left.
bool NavmeshWays::help()
{
    Task search;
    {
        const std::lock_guard<std::mutex> hold(m_lock);
        if (m_jobs.empty())
            return false;
        search = m_jobs.front();
        m_jobs.pop_front();
    }
    solve(*m_own, *search);
    const std::lock_guard<std::mutex> hold(m_lock);
    search->done = true;
    return true;
}

void NavmeshWays::wait(const Search& search)
{
    const Clock::time_point start = Clock::now();
    for (;;)
    {
        {
            const std::lock_guard<std::mutex> hold(m_lock);
            if (search.done)
                break;
        }
        if (help())
            continue;
        std::unique_lock<std::mutex> hold(m_lock);
        m_ready.wait(hold, [&] { return search.done; });
    }
    stats.waited += std::chrono::duration<double, std::micro>(Clock::now() - start).count();
}

void NavmeshWays::rest()
{
    if (!m_store)
        return;
    while (help())
        ;
    std::unique_lock<std::mutex> hold(m_lock);
    m_ready.wait(hold, [this] { return m_busy == 0; });
}

void NavmeshWays::hand(const Task& search)
{
    ++m_handed;
    search->due = m_frame + kFrames;
    if (m_threads.empty())
    {
        solve(*m_own, *search);
        search->done = true;
        return;
    }
    const std::lock_guard<std::mutex> hold(m_lock);
    m_jobs.push_back(search);
    m_wake.notify_one();
}

NavmeshWays::Answer NavmeshWays::ask(unsigned int who, const Vec3& from, const Vec3& to, std::vector<WayPoint>& way)
{
    if (!m_store)
        return None;
    Task& known = m_searches[who];
    if (!known || metres(known->to, to) > 1.0f)
    {
        known.reset(new Search());
        known->from = from;
        known->to = to;
        ++stats.asked;
        const std::map<unsigned int, Refusal>::const_iterator old = m_refusals.find(who);
        if (old != m_refusals.end() && m_frame - old->second.frame < kRefused && metres(old->second.to, to) < 1.0f
            && metres(old->second.from, from) < 2.0f)
        {
            known->done = known->repeated = true;       // the answer is known, and comes no sooner than another
            known->due = m_frame + kFrames;
            ++stats.repeated;
        }
        else if (m_handed < m_perFrame && m_waiting.empty())
            hand(known);
        else
            m_waiting.push_back(known);
    }
    known->asked = m_frame;
    if (!known->due || m_frame < known->due)
        return Searching;
    wait(*known);
    const Task search = known;
    m_searches.erase(who);
    stats.polygons += search->polygons;
    stats.microseconds += search->microseconds;
    stats.worst = std::max(stats.worst, search->microseconds);
    ++(search->found ? stats.found : stats.none);
    if (!search->found)
    {
        const Refusal refusal = {search->from, search->to, m_frame};
        if (!search->repeated)
            m_refusals[who] = refusal;
        return None;
    }
    way.swap(search->way);
    return Found;
}

void NavmeshWays::forget(unsigned int who) { m_searches.erase(who); }

void NavmeshWays::update()
{
    ++m_frame;
    m_handed = 0;
    for (std::map<unsigned int, Task>::iterator it = m_searches.begin(); it != m_searches.end();)
        if (m_frame - it->second->asked > kForgotten)
            m_searches.erase(it++);
        else
            ++it;
    while (!m_waiting.empty() && m_handed < m_perFrame)
    {
        const Task search = m_waiting.front();
        m_waiting.pop_front();
        if (search.use_count() > 1)             // he still wants it
            hand(search);
    }
}

bool NavmeshWays::under(const Vec3& at, NavmeshSpot& out) const
{
    return m_store && m_store->find(at, 0.6f, 0.6f, 1.5f, -1, out);
}

int NavmeshWays::coastUnder(const Vec3& at, bool& outside) const
{
    outside = false;
    NavmeshSpot spot;
    if (under(at, spot))
        return m_store->coastOf(spot.polygon);
    const dtPolyRef polygon = m_own ? beneath(m_own->query(), at) : 0;
    unsigned short flags = 0;
    outside = polygon && !dtStatusFailed(m_store->mesh()->getPolyFlags(polygon, &flags)) && (flags & FlagOutside);
    return m_store ? m_store->coastOf(polygon) : -1;
}

bool NavmeshWays::steps(const Vec3& from, int zone) const
{
    NavmeshSpot spot;
    return m_store && m_store->find(from, kOff, 1.0f, kLeap, zone, spot);
}

bool NavmeshWays::straight(const NavmeshSpot& from, const Vec3& to, bool upright, NavmeshSpot& end) const
{
    return m_own && m_own->straight(from, to, upright, end);
}

} // namespace ai
} // namespace hfe
} // namespace dice
