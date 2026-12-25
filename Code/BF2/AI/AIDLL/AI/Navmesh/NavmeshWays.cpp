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
const double kDriven = 0.12;            // seconds, for how to drive there: that may take half as long, and nobody is to wait for it
const double kInVain = 0.4;             // for who has found nothing just before: it takes the longest then
const double kApart = 0.02;             // between the answers to two of them, when many ask at once
const float kShunned = 3.0f, kRound = 400.0f;   // metres around a place somebody did not get through, and what passing there costs
const std::size_t kPlaces = 4;          // he remembers
const unsigned int kForgotten = 60;     // frames nobody asks for it any more
const unsigned int kRefused = 60;       // frames a refusal holds for who asks the same again from where he was
const int kNodes = 8192;
const int kMostPolygons = 2048, kMostCorners = 512;
const float kSmall = 250.0f;            // square metres: a crate, a lorry, a ledge. Nobody stays there
const float kDuck = 2.0f, kCare = 3.0f, kAway = 8.0f;   // what a metre costs crouched, along a drop, and where he should not be
const float kAfloat = 1.0f;             // metres a boat's own place lies above the water at most, or under it
typedef std::chrono::steady_clock Clock;

struct Reach { float around, up, down; };
struct Habits
{
    Reach on;                           // where he is: of a vehicle that is a metre above its wheels
    Reach goals[4];                     // where he wants to go: there, or the nearest place to it
    Reach off;                          // to get off something that leads nowhere, or back onto the mesh
    float round;                        // metres he keeps off the corners when there is room
};
// He drops no deeper than he lives through. Who drives comes as near to a flag within walls as he can, and walks on from there.
const Habits kOnFoot = {{0.6f, 0.6f, 1.5f}, {{0.6f, 2.0f, 3.0f}, {2.0f, 2.5f, 3.0f}, {6.0f, 3.0f, 4.0f}, {0.0f, 0.0f, 0.0f}}, {6.0f, 1.0f, 6.5f}, 0.25f};
const Habits kDriving = {{0.6f, 1.0f, 3.0f}, {{2.0f, 3.0f, 4.0f}, {8.0f, 4.0f, 6.0f}, {20.0f, 8.0f, 12.0f}, {45.0f, 15.0f, 25.0f}},
                         {kDriveReach, 2.5f, 4.0f}, 1.0f};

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
    Ground() : upright(false), sure(false), swims(false), abroad(false), wide(false), allowed(0), stamp(0), across(0) {}
    bool upright;                       // not where he would have to duck, nor along a drop
    bool sure, swims;                   // not along a drop; also through the water
    bool abroad;                        // also outside the combat area and in the water: to get out of there
    bool wide;                          // no polygon that comes near those either
    std::vector<Vec3> shunned;          // where he did not get through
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
                          const dtMeshTile* tile, const dtPoly* polygon, const dtPolyRef, const dtMeshTile*, const dtPoly*) const
    {
        if (isWay(*polygon))
        {
            const Vec3 a = {from[0], from[1], from[2]}, b = {to[0], to[1], to[2]};
            return crossingCost(polygon->getArea() - AreaJoin, a, b);
        }
        const unsigned char area = polygon->getArea();
        return (shuns(from, to, *tile, *polygon) ? kRound : 0.0f) + dtVdist(from, to) * navmeshPrice(polygon->flags)
            * (swims && area == AreaSwim ? kSwum : !isHome(*polygon) ? kAway : area == AreaBrink ? kCare : area == AreaCrouch ? kDuck : 1.0f);
    }

private:
    bool shuns(const float* from, const float* to, const dtMeshTile& tile, const dtPoly& polygon) const
    {
        for (std::size_t i = 0; i < shunned.size(); ++i)
        {
            float share;
            if (std::fabs(from[1] - shunned[i].y) < 6.0f && (dtDistancePtSegSqr2D(&shunned[i].x, from, to, share) < kShunned * kShunned
                                                             || (wide && comesNear(shunned[i], tile, polygon))))
                return true;
        }
        return false;
    }
    static bool comesNear(const Vec3& at, const dtMeshTile& tile, const dtPoly& polygon)
    {
        float corners[DT_VERTS_PER_POLYGON * 3], away[DT_VERTS_PER_POLYGON], along[DT_VERTS_PER_POLYGON];
        for (int i = 0; i < polygon.vertCount; ++i)
            dtVcopy(&corners[i * 3], &tile.verts[polygon.verts[i] * 3]);
        return dtDistancePtPolyEdgesSqr(&at.x, corners, polygon.vertCount, away, along)
            || *std::min_element(away, away + polygon.vertCount) < kShunned * kShunned;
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
dtPolyRef beneath(const dtNavMeshQuery& query, const Vec3& at, const Reach& reach)
{
    Under under(query, at);
    const dtQueryFilter all;
    const float around[3] = {reach.around, reach.down, reach.around};
    query.queryPolygons(&at.x, around, &all, &under);
    return under.best;
}

} // namespace

// What one search needs. Each thread has its own.
class NavmeshWays::Walker
{
public:
    explicit Walker(int body) : m_habits(body == BodySoldier ? kOnFoot : kDriving), m_store(0), m_stamp(0) {}

    bool open(const NavmeshStore& store, int body, float radius, int nodes)
    {
        m_store = &store;
        if (body != BodySoldier)
            m_driver.reset(new NavmeshDriver(store, m_query, radius));
        m_ground.across = store.grid().across;
        return !dtStatusFailed(m_query.init(store.mesh(), nodes));
    }
    const dtNavMeshQuery& query() const { return m_query; }

    // False when there is no way.
    bool walk(const Vec3& from, const Vec3& to, const std::vector<Vec3>& shunned, const std::vector<unsigned int>& first,
              unsigned int rooms, std::vector<WayPoint>& way);
    int polygons() const { return m_query.getNodePool()->getNodeCount(); }

    bool straight(const NavmeshSpot& from, const Vec3& to, bool upright, NavmeshSpot& end, bool* dear = 0) const;
    const Reach& on() const { return m_habits.on; }
    const Reach& off() const { return m_habits.off; }
    // Down onto that zone, or onto one that leads there: from what stands on a roof onto the roof.
    bool findOff(const Vec3& from, int zone, int own, NavmeshSpot& start) const
    {
        const Reach& off = m_habits.off;
        return m_store->find(from, off.around, off.up, off.down, zone, start)
               || m_store->findLeading(from, off.around, off.up, off.down, zone, own, start);
    }
    NavmeshDriver* driver() const { return m_driver.get(); }        // of vehicles alone

private:
    Walker& operator=(const Walker&);

    bool ray(const NavmeshSpot& from, const Vec3& to, const Ground& ground, NavmeshSpot& end, bool* dear) const;
    bool findGoal(const Vec3& to, int zone, NavmeshSpot& goal) const;
    bool findGoal(const Vec3& to, int zone, int coast, NavmeshSpot& goal, bool& swims) const;
    bool findBeyond(const Vec3& to, int zone, NavmeshSpot& goal, bool& swims) const;
    bool leave(const Vec3& from, dtPolyRef polygon, int zone, NavmeshSpot& start);
    bool corridor(const NavmeshSpot& from, const NavmeshSpot& to, const std::vector<unsigned int>& first, unsigned int rooms);
    bool cross(const NavmeshSpot& from, const NavmeshSpot& to, bool limited);
    bool point(const NavmeshSpot& from, const NavmeshSpot& to, std::vector<WayPoint>& way);
    bool pointFar(const NavmeshSpot& from, const NavmeshSpot& to, std::vector<WayPoint>& way);
    bool isClear(const std::vector<WayPoint>& way) const;
    bool stretch(const Vec3& from, const Vec3& to, std::size_t first, std::size_t last, std::vector<WayPoint>& way);
    void keepOff(std::vector<WayPoint>& way);
    void round(std::vector<WayPoint>& way);

    struct Node
    {
        float spent;
        unsigned int before, stamp;
        Vec3 at;                                // where he enters the room
        bool closed;
        short far;                              // by which way, when only the rooms know it, else -1
    };

    const Habits& m_habits;
    const NavmeshStore* m_store;
    dtNavMeshQuery m_query;
    std::unique_ptr<NavmeshDriver> m_driver;
    Ground m_ground;
    unsigned int m_stamp;
    std::vector<Node> m_nodes;                  // by the rank of the room
    std::vector<std::pair<float, unsigned int> > m_heap;
    std::vector<unsigned int> m_allowed;
    std::vector<dtPolyRef> m_lead, m_path;      // out of where he should not be; then on
    std::vector<short> m_far;                   // the ways on it that only the rooms know, one after the other
};

bool NavmeshWays::Walker::findGoal(const Vec3& to, int zone, NavmeshSpot& goal) const
{
    for (int i = 0; i < 4 && m_habits.goals[i].around > 0.0f; ++i)
        if (m_store->find(to, m_habits.goals[i].around, m_habits.goals[i].up, m_habits.goals[i].down, zone, goal))
            return true;
    return false;
}

// The same for who swims if he has to. What he would swim right to comes before what he could only walk near; a place in the
// water, beside a boat, after those on land.
bool NavmeshWays::Walker::findGoal(const Vec3& to, int zone, int coast, NavmeshSpot& goal, bool& swims) const
{
    enum How { Walks, Swims, Afloat };
    static const struct Try { int reach; How how; } kTries[] = {
        {0, Walks}, {1, Walks}, {0, Swims}, {1, Swims}, {1, Afloat}, {2, Walks}, {2, Swims}, {2, Afloat}, {3, Walks}};
    for (std::size_t i = 0; i < sizeof(kTries) / sizeof(kTries[0]); ++i)
    {
        const Reach& reach = m_habits.goals[kTries[i].reach];
        const How how = kTries[i].how;
        swims = how != Walks;
        if ((swims ? coast : zone) < 0 || reach.around <= 0.0f)
            continue;
        if (how == Afloat ? m_store->findWater(to, reach.around, kAfloat, kAfloat + 1.0f, coast, goal)
                          : m_store->find(to, reach.around, reach.up, reach.down, swims ? coast : zone, goal, swims ? GroupCoast : GroupZone))
            return true;
    }
    return false;
}

// The same where he gets to by a way he does not come back: off the edge of a roof, down a ladder nobody gets onto below.
bool NavmeshWays::Walker::findBeyond(const Vec3& to, int zone, NavmeshSpot& goal, bool& swims) const
{
    const std::vector<int> all = m_store->beyond(zone);
    swims = false;
    for (int i = 0; i < 4 && m_habits.goals[i].around > 0.0f && !all.empty(); ++i)
        for (std::size_t j = 0; j < all.size(); ++j)
            if (m_store->find(to, m_habits.goals[i].around, m_habits.goals[i].up, m_habits.goals[i].down, all[j], goal))
                return true;
    for (std::size_t i = 0; i < all.size(); ++i)
        if (findGoal(to, -1, m_store->coastOfZone(all[i]), goal, swims))
            return true;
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
    begin.far = -1;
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
            next.far = door.far;
            m_heap.push_back(std::make_pair(spent + metres(door.to, to.at), door.room));
            std::push_heap(m_heap.begin(), m_heap.end(), later);
        }
    }
    if (m_nodes[rank(goal)].stamp != m_stamp || !m_nodes[rank(goal)].closed)
        return false;
    const int across = m_store->grid().across, along = m_store->grid().along;
    m_far.clear();
    for (unsigned int room = goal; room != kNoRoom; room = m_nodes[rank(room)].before)
    {
        if (m_nodes[rank(room)].far >= 0)
            m_far.push_back(m_nodes[rank(room)].far);
        const int x = static_cast<int>(room >> 12) % across, z = static_cast<int>(room >> 12) / across;
        for (int nz = std::max(0, z - 1); nz <= std::min(along - 1, z + 1); ++nz)
            for (int nx = std::max(0, x - 1); nx <= std::min(across - 1, x + 1); ++nx)
                m_allowed[nz * across + nx] = m_stamp;
    }
    std::reverse(m_far.begin(), m_far.end());
    return true;
}

// Over a line that is longer than the mesh can join: to where it begins, along it, and on from where it ends.
bool NavmeshWays::Walker::pointFar(const NavmeshSpot& from, const NavmeshSpot& to, std::vector<WayPoint>& way)
{
    const std::vector<short> far = m_far;
    NavmeshSpot start = from;
    for (std::size_t i = 0; i <= far.size(); ++i)
    {
        NavmeshSpot begins = to, ends = to;
        if (i < far.size() && !m_store->isFar(static_cast<std::size_t>(far[i]), begins, ends))
            return false;
        const std::size_t had = way.size();
        if ((!cross(start, begins, true) && !cross(start, begins, false)) || !point(start, begins, way))
            return false;
        if (had)                                // the point he starts from again: he is there
            way.erase(way.begin() + static_cast<std::ptrdiff_t>(had));
        if (i == far.size())
            break;
        const WayPoint landing = {ends.at, kWorldFrame, m_store->joins()[far[i]].crossing, PostureStand, -1};
        way.push_back(landing);
        start = ends;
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

// Of all where he did not get through.
bool NavmeshWays::Walker::isClear(const std::vector<WayPoint>& way) const
{
    const float least = kShunned * 0.8f;
    for (std::size_t i = 1; i < way.size(); ++i)
        for (std::size_t j = 0; j < m_ground.shunned.size(); ++j)
        {
            const Vec3 &at = m_ground.shunned[j], &a = way[i - 1].at, &b = way[i].at;
            float share;
            if (std::fabs(a.y - at.y) < 6.0f && dtDistancePtSegSqr2D(&at.x, &a.x, &b.x, share) < least * least)
                return false;
        }
    return true;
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
        const float off = std::min(m_habits.round, std::min(in, out) * 0.5f);
        const Vec3 to = {at.x + away.x / bend * off * 2.0f, at.y, at.z + away.z / bend * off * 2.0f};
        straight(here, to, false, wide);
        const float room = flat(at, wide.at), share = room > 0.05f ? std::min(0.5f, off / room) : 0.0f;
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

bool NavmeshWays::Walker::straight(const NavmeshSpot& from, const Vec3& to, bool upright, NavmeshSpot& end, bool* dear) const
{
    Ground ground;
    ground.upright = upright;
    if (ray(from, to, ground, end, dear))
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
        const bool good = other.polygon != from.polygon && ray(other, to, ground, there, dear);
        if (good || (other.polygon != from.polygon && flat(from.at, there.at) > flat(from.at, end.at)))
            end = there;
        if (good)
            return true;
    }
    return false;
}

bool NavmeshWays::Walker::ray(const NavmeshSpot& from, const Vec3& to, const Ground& ground, NavmeshSpot& end, bool* dear) const
{
    dtPolyRef passed[256];
    dtRaycastHit hit;
    hit.path = passed;
    hit.maxPath = 256;
    end = from;
    if (dtStatusFailed(m_query.raycast(from.polygon, &from.at.x, &to.x, &ground, 0, &hit)) || !hit.pathCount)
        return false;
    if (dear)
    {
        float first = 1.0f, most = 1.0f;
        for (int i = 0; i < hit.pathCount; ++i)
        {
            unsigned short flags = 0;
            m_store->mesh()->getPolyFlags(passed[i], &flags);
            most = std::max(most, navmeshPrice(flags));
            first = i ? first : most;
        }
        *dear = most > first;
    }
    const float share = std::min(hit.t, 1.0f), left = flat(from.at, to) * (1.0f - share);
    end.polygon = passed[hit.pathCount - 1];
    const Vec3 at = {from.at.x + (to.x - from.at.x) * share, from.at.y, from.at.z + (to.z - from.at.z) * share};
    if (dtStatusFailed(m_query.closestPointOnPoly(end.polygon, &at.x, &end.at.x, 0)))
        end.at = at;
    // It looks at the plan alone: the floor it ends on may be another one.
    return left < 0.05f && std::fabs(end.at.y - to.y) < 2.0f;
}

bool NavmeshWays::Walker::walk(const Vec3& from, const Vec3& to, const std::vector<Vec3>& shunned, const std::vector<unsigned int>& first,
                               unsigned int rooms, std::vector<WayPoint>& way)
{
    way.clear();
    m_ground.shunned = shunned;
    m_lead.clear();
    m_query.getNodePool()->clear();
    m_ground.swims = m_ground.abroad = m_ground.sure = m_ground.wide = false;       // whatever has cut the last search short
    NavmeshSpot start, goal;
    bool steps = false;                         // off something that leads nowhere, or back onto the mesh
    const bool on = m_store->find(from, m_habits.on.around, m_habits.on.up, m_habits.on.down, -1, start);
    if (on)
    {
        const int own = m_store->zoneOf(start.polygon);
        const bool there = findGoal(to, own, m_store->coastOf(start.polygon), goal, m_ground.swims);
        if (!there || m_ground.swims)
        {
            NavmeshSpot below;
            bool swims = false;
            const bool leaps = findBeyond(to, own, below, swims) && !(there && swims);
            steps = !leaps && findGoal(to, -1, below) && m_store->areaOfZone(m_store->zoneOf(below.polygon)) > m_store->areaOfZone(own)
                    && findOff(from, m_store->zoneOf(below.polygon), own, start);
            if (!there && !leaps && !steps)
                return false;
            if (leaps || steps)
            {
                goal = below;
                m_ground.swims = leaps && swims;
            }
        }
    }
    else
    {
        const dtPolyRef under = beneath(m_query, from, m_habits.on);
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
            if (under ? !leave(from, under, zone, start) : !findOff(from, zone, -1, start))
                return false;
            steps = !under;
        }
    }
    // The rooms know nothing of where he did not get through: round there the polygons are all looked at first.
    m_far.clear();
    const bool joined = corridor(start, goal, first, rooms), limited = shunned.empty();
    if (!joined)
        return false;
    if (!m_far.empty() && m_lead.empty() && !steps)
    {
        // Round a place he shuns, or when a stretch of it fails, by the polygons alone: they do not know the line.
        std::vector<WayPoint> over;
        if (pointFar(start, goal, over) && (limited || isClear(over)))
        {
            way.swap(over);
            keepOff(way);
            round(way);
            return true;
        }
    }
    if (!cross(start, goal, limited) && !cross(start, goal, !limited))
        return false;
    if (!limited)
    {
        // Where the polygons are large the middles of their edges keep off such a place, and the way between its corners does not.
        std::vector<WayPoint> near, clear;
        std::vector<dtPolyRef> path = m_path;
        if (point(start, goal, near) && !isClear(near))
        {
            m_ground.wide = true;
            if (!cross(start, goal, false) || !point(start, goal, clear) || !isClear(clear))
                m_path.swap(path);              // there is nothing better
            m_ground.wide = false;
        }
    }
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

NavmeshWays::NavmeshWays()
    : stats(), m_store(0), m_body(BodySoldier), m_radius(0.0f), m_rooms(0), m_frame(1), m_time(0.0), m_last(0.0), m_perFrame(16),
      m_handed(0), m_busy(0), m_ends(false)
{
}

NavmeshWays::~NavmeshWays() { close(); }

void NavmeshWays::open(const NavmeshStore& store, int body, float radius, int threads, int perFrame)
{
    close();
    m_body = body;
    m_radius = radius;
    m_own.reset(new Walker(body));
    if (!store.isOpen() || !m_own->open(store, body, radius, kNodes))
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
    m_drives.clear();
    m_refusals.clear();
    m_shunned.clear();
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
        search.found = search.stretch ? walker.driver() && walker.driver()->plan(*search.stretch, search.plan)
                                      : walker.walk(search.from, search.to, search.shunned, m_first, m_rooms, search.way);
    }
    catch (const std::bad_alloc&)
    {
        search.found = false;
    }
    search.polygons = search.stretch ? walker.driver() ? walker.driver()->looked() : 0 : walker.polygons();
    search.microseconds = std::chrono::duration<double, std::micro>(Clock::now() - start).count();
}

// One thread of the search. The store is only read while m_busy or m_jobs say that somebody is at it.
void NavmeshWays::run()
{
    std::unique_ptr<Walker> walker;
    try
    {
        walker.reset(new Walker(m_body));
        if (!walker->open(*m_store, m_body, m_radius, kNodes))
            return;                                     // the others do it, or the calling thread
    }
    catch (const std::bad_alloc&)
    {
        return;
    }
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
        solve(*walker, *search);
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
    if (search->stretch)
    {
        // Many ask at once when a round begins, and there is one thread for all of a size.
        search->posted = m_time;
        search->ready = m_time + (search->stretch->waits ? kInVain : kDriven);
        if (m_last > m_time && m_last < m_time + 2.0)
            search->ready = std::max(search->ready, m_last + kApart);
        m_last = search->ready;
    }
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
        std::vector<std::pair<Vec3, double> >& places = m_shunned[who];
        for (std::size_t i = places.size(); i-- > 0;)
            if (places[i].second <= m_time)
                places.erase(places.begin() + i);
            else
                known->shunned.push_back(places[i].first);
        if (places.empty())
            m_shunned.erase(who);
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

bool NavmeshWays::shun(unsigned int who, const Vec3& at, double seconds)
{
    std::vector<std::pair<Vec3, double> >& places = m_shunned[who];
    for (std::size_t i = 0; i < places.size(); ++i)
        if (places[i].second > m_time && metres(places[i].first, at) < kShunned * 0.5f)        // farther beside it there may be room
        {
            places[i].second = m_time + seconds;
            return false;
        }
    if (places.size() >= kPlaces)
        places.erase(places.begin());
    places.push_back(std::make_pair(at, m_time + seconds));
    return true;
}

void NavmeshWays::drive(unsigned int who, const DriveAsk& ask)
{
    if (!m_store)
        return;
    const Task search(new Search());
    search->stretch.reset(new DriveAsk(ask));
    search->asked = m_frame;
    m_drives[who] = search;
    ++stats.drives;
    hand(search);
}

NavmeshWays::Answer NavmeshWays::driven(unsigned int who, DrivePlan& plan)
{
    const std::map<unsigned int, Task>::iterator known = m_drives.find(who);
    if (known == m_drives.end())
        return None;
    const Task search = known->second;
    search->asked = m_frame;
    if (m_time < search->ready && m_time >= search->posted)
        return Searching;
    wait(*search);
    m_drives.erase(known);
    stats.driving += search->microseconds;
    stats.worstDriving = std::max(stats.worstDriving, search->microseconds);
    stats.stuck += !search->found || !search->plan.whole;
    std::swap(plan, search->plan);
    return search->found ? Found : None;
}

void NavmeshWays::update(double time)
{
    if (time < m_time)                          // another round
        m_shunned.clear();
    m_time = time;
    update();
}

void NavmeshWays::update()
{
    ++m_frame;
    m_handed = 0;
    for (int kind = 0; kind < 2; ++kind)
    {
        std::map<unsigned int, Task>& searches = kind ? m_drives : m_searches;
        for (std::map<unsigned int, Task>::iterator it = searches.begin(); it != searches.end();)
            if (m_frame - it->second->asked > kForgotten)
                searches.erase(it++);
            else
                ++it;
    }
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
    return m_own && m_store->find(at, m_own->on().around, m_own->on().up, m_own->on().down, -1, out);
}

int NavmeshWays::coastUnder(const Vec3& at, bool& outside) const
{
    outside = false;
    NavmeshSpot spot;
    if (under(at, spot))
        return m_store->coastOf(spot.polygon);
    const dtPolyRef polygon = m_own ? beneath(m_own->query(), at, m_own->on()) : 0;
    unsigned short flags = 0;
    outside = polygon && !dtStatusFailed(m_store->mesh()->getPolyFlags(polygon, &flags)) && (flags & FlagOutside);
    return m_store ? m_store->coastOf(polygon) : -1;
}

bool NavmeshWays::fits(const DriveHull& hull, const DrivePose& pose, const std::vector<DriveThing>& things, bool outside, float& excess) const
{
    return m_own && m_own->driver() && m_own->driver()->fits(hull, pose, things, outside, &excess);
}

bool NavmeshWays::isOutside(const Vec3& at) const { return m_own && m_own->driver() && m_own->driver()->isOutside(at); }

std::vector<int> NavmeshWays::stepsTo(const Vec3& from) const
{
    std::vector<int> all;
    if (!m_own)
        return all;
    NavmeshSpot here;
    const int own = under(from, here) ? m_store->zoneOf(here.polygon) : -1;
    const std::vector<int> near = m_store->around(from, m_own->off().around, m_own->off().up, m_own->off().down);
    for (std::size_t i = 0; i < near.size(); ++i)
    {
        std::vector<int> some = m_store->beyond(near[i]);
        some.insert(some.begin(), near[i]);
        for (std::size_t j = 0; j < some.size() && near[i] != own; ++j)
            if (some[j] != own && m_store->areaOfZone(some[j]) > m_store->areaOfZone(own)
                && std::find(all.begin(), all.end(), some[j]) == all.end())
                all.push_back(some[j]);
    }
    return all;
}

bool NavmeshWays::steps(const Vec3& from, int zone) const
{
    const std::vector<int> all = stepsTo(from);
    return std::find(all.begin(), all.end(), zone) != all.end();
}

bool NavmeshWays::straight(const NavmeshSpot& from, const Vec3& to, bool upright, NavmeshSpot& end, bool* dear) const
{
    if (dear)
        *dear = false;
    return m_own && m_own->straight(from, to, upright, end, dear);
}

} // namespace ai
} // namespace hfe
} // namespace dice
