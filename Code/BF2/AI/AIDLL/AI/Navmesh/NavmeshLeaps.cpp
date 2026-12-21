// [CHOSEN, not recovered] docs/navmesh.md.

#include "NavmeshLeaps.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "../../../../External/recastnavigation/Detour/Include/DetourCommon.h"
#include "../../../../External/recastnavigation/Detour/Include/DetourNavMesh.h"
#include "NavmeshBuilder.h"
#include "NavmeshJobs.h"
#include "NavmeshScene.h"

namespace dice {
namespace hfe {
namespace ai {

namespace {

const float kPace = 3.2f;               // metres a second he runs at least, after half a metre; it stays with him in the air
const float kGravity = 14.73f, kSpring = 6.0f;          // the engine's, and what a jump gives him
const float kOpens = 10.0f;             // metres a second down at which the parachute opens
const float kHurts = 9.1f, kHurt = 0.33f;               // the engine takes a third of (v - 9.1) v from who lands at that speed
const float kHalf = 0.3f, kTall = 1.75f;                // half his width, his height
const float kKerb = 0.1f;               // what his feet take in their stride on any floor (measured: 0.21 of concrete stop two in three)
const float kHighest = 0.9f;            // what he jumps over
const float kReach = 2.5f;              // from the mesh to the edge: a parapet and the metre he jumps from lie between
const float kRun = 3.0f, kLeastRun = 0.4f;              // the run he takes where there is room, and what will do
const float kSpringsAt = 1.0f;          // metres before a wall he jumps from
const float kLow = 0.3f;                // a wall he gets onto from where he stands
const float kDip = 0.5f;                // metres down that he runs on over
const float kStep = 1.2f, kWide = 30.0f;        // of a place that wide the edge may be too far to step off: any drop will do
const float kDeepest = 10.0f;           // and none he falls down without the parachute may be deeper
const float kSore = 25.0f;              // what an edge may cost him where there is another
const float kApart = 10.0f;             // metres between two leaps from one place
const std::size_t kMost = 6;            // of them
const float kSail[3] = {2.8f, 1.7f, 5.8f};              // of the parachute: half its width, half its depth, its top over his feet
const float kClear = 2.5f;              // metres it needs under him to open
const float kFalls = 11.0f, kGlides = 5.0f, kSails = 8.0f;      // down for a second before it carries; then down and ahead

struct Box { float low[3], high[3]; };  // in the frame of a leap: to the right, up, ahead

// What stands around an edge, seen along the way he runs.
class Air
{
public:
    Air(const NavmeshScene& scene, const NavmeshAdditions& additions) : m_scene(scene), m_additions(additions), m_from(), m_along() {}

    void look(const Vec3& from, const Vec3& along, float behind, float ahead, float below)
    {
        m_from = from;
        m_along = along;
        m_faces.clear();
        Box& all = m_bounds;
        all.low[0] = -kSail[0];
        all.high[0] = kSail[0];
        all.low[1] = -below;
        all.high[1] = kSail[2] + 2.0f;
        all.low[2] = -behind;
        all.high[2] = ahead;
        float low[2] = {1e9f, 1e9f}, high[2] = {-1e9f, -1e9f};
        for (int i = 0; i < 4; ++i)
        {
            const Vec3 at = place(i & 1 ? all.high[0] : all.low[0], 0.0f, i & 2 ? all.high[2] : all.low[2]);
            low[0] = std::min(low[0], at.x);
            low[1] = std::min(low[1], at.z);
            high[0] = std::max(high[0], at.x);
            high[1] = std::max(high[1], at.z);
        }
        m_scene.solidsIn(low[0], low[1], high[0], high[1], m_near);
        for (std::size_t i = 0; i < m_near.size(); ++i)
        {
            const NavmeshSolid& solid = m_scene.level.solids[m_near[i]];
            const NavmeshBox& box = m_scene.boxes()[m_near[i]];
            if (solid.soldier >= 0 && box.high.y > from.y + all.low[1] && box.low.y < from.y + all.high[1])
                take(m_scene.level.shapes[solid.soldier], solid.place);
        }
        for (std::size_t i = 0; i < m_additions.solids.size(); ++i)
        {
            const NavmeshSolid& solid = m_additions.solids[i];
            const NavmeshBox& box = m_additions.boxes[i];
            if (solid.soldier >= 0 && box.high.x > low[0] && box.low.x < high[0] && box.high.z > low[1] && box.low.z < high[1])
                take(*m_additions.shapes[solid.soldier], solid.place);
        }
    }

    Vec3 place(float right, float up, float ahead) const
    {
        const Vec3 at = {m_from.x + m_along.z * right + m_along.x * ahead, m_from.y + up, m_from.z - m_along.x * right + m_along.z * ahead};
        return at;
    }

    // Nothing solid in it, nor the ground but for its lowest `bank` metres.
    bool isFree(const Box& box, float bank = 0.0f) const
    {
        for (int i = 0; i < 4; ++i)
        {
            const Vec3 at = place(i & 1 ? box.high[0] : box.low[0], box.low[1], i & 2 ? box.high[2] : box.low[2]);
            if (m_scene.groundAt(at.x, at.z) > at.y + bank)
                return false;
        }
        for (std::size_t i = 0; i < m_faces.size(); ++i)
            if (meets(m_faces[i], box))
                return false;
        return true;
    }

    // What he falls onto there, seen from above; `least` without anything so high.
    float floor(float ahead, float from, float least) const
    {
        const Vec3 at = place(0.0f, 0.0f, ahead);
        float best = std::max(least, m_scene.groundAt(at.x, at.z) - m_from.y);
        best = best < from ? best : least;
        for (std::size_t i = 0; i < m_faces.size(); ++i)
        {
            const Face& face = m_faces[i];
            if (face.high[1] <= best || face.low[0] > 0.0f || face.high[0] < 0.0f || face.low[2] > ahead || face.high[2] < ahead)
                continue;
            const float *const a = face.at[0], *const b = face.at[1], *const c = face.at[2];
            const float u = (b[0]) * (c[2] - ahead) - (c[0]) * (b[2] - ahead), v = (c[0]) * (a[2] - ahead) - (a[0]) * (c[2] - ahead),
                        w = (a[0]) * (b[2] - ahead) - (b[0]) * (a[2] - ahead), all = u + v + w;
            if (std::fabs(all) < 1e-9f || !((u >= 0.0f && v >= 0.0f && w >= 0.0f) || (u <= 0.0f && v <= 0.0f && w <= 0.0f)))
                continue;
            const float y = (u * a[1] + v * b[1] + w * c[1]) / all;
            if (y > best && y < from)
                best = y;
        }
        return best;
    }

private:
    Air& operator=(const Air&);
    struct Face { float at[3][3], low[3], high[3]; };

    void take(const NavmeshShape& shape, const float* m)
    {
        for (std::size_t i = 0; i < shape.materials.size(); ++i)
        {
            Face face;
            for (int k = 0; k < 3; ++k)
            {
                const Vec3& own = shape.points[shape.corners[i * 3 + k]];
                const float x = own.x * m[0] + own.y * m[4] + own.z * m[8] + m[12] - m_from.x,
                            y = own.x * m[1] + own.y * m[5] + own.z * m[9] + m[13] - m_from.y,
                            z = own.x * m[2] + own.y * m[6] + own.z * m[10] + m[14] - m_from.z;
                face.at[k][0] = x * m_along.z - z * m_along.x;
                face.at[k][1] = y;
                face.at[k][2] = x * m_along.x + z * m_along.z;
            }
            bool near = true;
            for (int k = 0; k < 3 && near; ++k)
            {
                face.low[k] = std::min(face.at[0][k], std::min(face.at[1][k], face.at[2][k]));
                face.high[k] = std::max(face.at[0][k], std::max(face.at[1][k], face.at[2][k]));
                near = face.low[k] <= m_bounds.high[k] && face.high[k] >= m_bounds.low[k];
            }
            if (near)
                m_faces.push_back(face);
        }
    }

    // A triangle and a box: apart when one of thirteen axes parts them.
    static bool meets(const Face& face, const Box& box)
    {
        float half[3], at[3][3];
        for (int k = 0; k < 3; ++k)
        {
            if (face.low[k] >= box.high[k] || face.high[k] <= box.low[k])
                return false;
            half[k] = (box.high[k] - box.low[k]) * 0.5f;
            for (int i = 0; i < 3; ++i)
                at[i][k] = face.at[i][k] - (box.high[k] + box.low[k]) * 0.5f;
        }
        float side[2][3], normal[3];
        dtVsub(side[0], at[1], at[0]);
        dtVsub(side[1], at[2], at[0]);
        dtVcross(normal, side[0], side[1]);
        if (std::fabs(dtVdot(normal, at[0])) > half[0] * std::fabs(normal[0]) + half[1] * std::fabs(normal[1]) + half[2] * std::fabs(normal[2]))
            return false;
        for (int i = 0; i < 3; ++i)
        {
            float edge[3];
            dtVsub(edge, at[(i + 1) % 3], at[i]);
            for (int k = 0; k < 3; ++k)
            {
                float axis[3] = {0.0f, 0.0f, 0.0f};
                axis[(k + 1) % 3] = -edge[(k + 2) % 3];
                axis[(k + 2) % 3] = edge[(k + 1) % 3];
                const float a = dtVdot(axis, at[0]), b = dtVdot(axis, at[1]), c = dtVdot(axis, at[2]);
                const float reach = half[0] * std::fabs(axis[0]) + half[1] * std::fabs(axis[1]) + half[2] * std::fabs(axis[2]);
                if (std::min(a, std::min(b, c)) > reach || std::max(a, std::max(b, c)) < -reach)
                    return false;
            }
        }
        return true;
    }

    const NavmeshScene& m_scene;
    const NavmeshAdditions& m_additions;
    Vec3 m_from, m_along;
    Box m_bounds;
    std::vector<unsigned int> m_near;
    std::vector<Face> m_faces;
};

Box body(float up, float ahead, float tall = kTall)
{
    const Box box = {{-kHalf, up, ahead - kHalf}, {kHalf, up + tall, ahead + kHalf}};
    return box;
}

// He runs on, the floor under him `level` high.
class Runner
{
public:
    Runner(const Air& air, float level) : m_air(air), level(level), floor(level) {}

    // How high he has to jump to get there, 0 for not at all, -1 when that will not do. `floor`: what is under him there.
    float goesTo(float ahead)
    {
        static const float kRises[] = {kKerb, kLow, 0.5f, 0.7f, kHighest};
        float rise = -1.0f;
        for (std::size_t i = 0; i < sizeof(kRises) / sizeof(kRises[0]) && rise < 0.0f; ++i)
            if (m_air.isFree(body(level + kRises[i], ahead), i ? 0.0f : kLow - kKerb))      // the ground has no kerbs
                rise = i ? kRises[i] : 0.0f;
        floor = m_air.floor(ahead, level + kHighest + 0.05f, level - 300.0f);
        if (floor > level - kDip)
            level = floor;
        return rise;
    }

private:
    Runner& operator=(const Runner&);
    const Air& m_air;

public:
    float level, floor;
};

struct Edge { Vec3 at, out; };          // a place on the border of the mesh, and which way lies the edge

struct Leap
{
    NavmeshJoin join;
    float hurt, cost;                   // points of his hundred; those and what else speaks against it
};

class Seeker
{
public:
    Seeker(const NavmeshScene& scene, const NavmeshAdditions& additions, const NavmeshStore& store, const std::vector<char>& good)
        : m_store(store), m_additions(additions), m_good(good), m_air(scene, additions), m_scene(scene) {}

    void seek(int zone, const std::vector<Edge>& edges, std::vector<NavmeshJoin>& out)
    {
        std::vector<Leap> leaps;
        for (std::size_t i = 0; i < edges.size(); ++i)
        {
            Leap leap;
            if (tries(zone, edges[i], leap))
                leaps.push_back(leap);
        }
        std::stable_sort(leaps.begin(), leaps.end(), [](const Leap& a, const Leap& b) { return a.cost < b.cost; });
        for (std::size_t i = 0; i < leaps.size() && out.size() < kMost && (out.empty() || leaps[i].hurt < kSore); ++i)
        {
            bool apart = true;
            for (std::size_t j = 0; j < out.size() && apart; ++j)
                apart = dtVdist2DSqr(&out[j].from.x, &leaps[i].join.from.x) > kApart * kApart;
            if (apart)
                out.push_back(leaps[i].join);
        }
    }

private:
    Seeker& operator=(const Seeker&);

    bool tries(int zone, const Edge& edge, Leap& leap)
    {
        const float kDeep = 300.0f, least = m_store.areaOfZone(zone) < kWide ? kLeapDrop : kStep;
        // Cheap first: is there a drop at all?
        const Vec3& at = edge.at;
        const Vec3 beyond = {at.x + edge.out.x * (kReach + 0.5f), at.y, at.z + edge.out.z * (kReach + 0.5f)};
        if (m_scene.floorUnder(beyond.x, beyond.z, at.y + kHighest, at.y - least - 1.0f) > at.y - least
            || m_additions.inside(beyond.x, beyond.z) == 0)
            return false;
        m_air.look(at, edge.out, kRun + 1.0f, 9.0f, kDeepest + 1.0f);
        // The run he takes, over the mesh, and on from there to where his feet leave the ground.
        float run = 0.0f, foot = 0.0f;
        NavmeshSpot spot;
        for (float back = 0.25f; back <= kRun; back += 0.25f)
        {
            const Vec3 there = {at.x - edge.out.x * back, at.y, at.z - edge.out.z * back};
            if (!m_store.find(there, 0.1f, 0.4f, 0.4f, zone, spot))
                break;
            run = back;
            foot = spot.at.y - at.y;
        }
        Runner runner(m_air, foot);
        float brink = -run, wall = -1000.0f, over = 0.0f, top = foot;
        for (bool ends = false; !ends; brink += 0.25f)
        {
            const float before = runner.level, rise = brink > kReach ? -1.0f : runner.goesTo(brink);
            if (rise < 0.0f)
                return false;
            if (rise > 0.0f && brink - wall > 1.0f)
            {
                wall = brink;                   // the last one is what he jumps off over
                foot = before;
                over = 0.0f;
            }
            if (rise > 0.0f)
                over = std::max(over, rise);
            top = brink > 0.0f ? std::max(top, runner.level) : runner.level;    // off the mesh a bank he slides down will do
            ends = rise == 0.0f && runner.floor < top - kDip;
        }
        brink = std::max(brink - 0.25f, 0.05f);
        for (int i = 0; i < 8 && !m_air.isFree(body(top + 0.05f, brink)); ++i)
            brink += 0.1f;                      // a kerb along the edge holds him until he is past it
        const float start = wall - kSpringsAt;
        if (run + (over > kLow ? start : brink) < kLeastRun)
            return false;
        // Over a wall near the edge he jumps off. From one further back he comes down before it and runs on, and where there is no
        // room for a run he gets onto a low one first.
        Flight flight;
        const bool jumps = over > 0.0f && start >= -run;
        if (jumps && !flies(start, m_air.floor(start, foot + kHighest, foot), kSpring, brink, flight))
            return false;
        if ((!jumps || flight.ahead < brink + 0.5f) && !flies(brink, top, 0.0f, brink, flight))
            return false;
        const float height = flight.height, ahead = flight.ahead;
        const bool lands = flight.lands;
        float speed = flight.speed;
        // Where that takes him: on, for as long as there is air under him.
        const Vec3 open = m_air.place(0.0f, height, ahead);
        const float high = open.y + (lands ? 1.0f : 0.0f);
        float far = ahead, level = height - kFalls;
        bool down = lands;
        for (float on = ahead + 2.0f; on < 60.0f && !down; on += 2.0f, level -= 2.0f * kGlides / kSails)
        {
            const Vec3 there = m_air.place(0.0f, level, on);
            if (m_additions.inside(there.x, there.z) == 0)
                break;
            far = on;
            down = std::max(m_scene.floorUnder(there.x, there.z, high, high - kDeep), m_scene.waterAt(there.x, there.z)) >= there.y;
        }
        if (lands)
            speed = std::sqrt(speed * speed + kPace * kPace);
        else
            speed = far < ahead + 3.0f ? kFalls + 1.0f : 0.0f;          // the parachute has not slowed him yet
        // The nearest place on the mesh to that, straight ahead of him: Detour joins a square to the ones around it alone.
        const Vec3 from = {at.x - edge.out.x * run, at.y, at.z - edge.out.z * run};
        for (float on = far; on >= ahead; on -= 1.0f)
        {
            const Vec3 there = m_air.place(0.0f, 0.0f, on);
            const Vec3 below = {there.x, m_scene.floorUnder(there.x, there.z, high, high - kDeep), there.z};
            if (at.y - below.y < least || !m_store.find(below, 1.0f, 1.0f, 1.0f, -1, spot) || !m_store.areNeighbours(from, spot.at))
                continue;
            const int zoneThere = m_store.zoneOf(spot.polygon);
            if (zoneThere < 0 || !m_good[zoneThere])
                continue;
            const NavmeshJoin join = {from, spot.at, CrossLeap, false, -1, 0.0f};
            leap.join = join;
            leap.hurt = speed > kHurts ? kHurt * (speed - kHurts) * speed : 0.0f;
            leap.cost = leap.hurt + 10.0f * over + (kRun - run) + (down ? 0.0f : 2.0f);
            return true;
        }
        return false;
    }

    struct Flight
    {
        float height, ahead, speed;             // where the parachute opens or he lands, and how fast he goes down there
        bool lands;
    };

    // Off it from there, and down until then, short of the edge as well.
    bool flies(float start, float level, float up, float brink, Flight& flight) const
    {
        bool opens = false;
        flight.lands = false;
        for (float time = 0.0f; !opens && !flight.lands; time += 0.05f)
        {
            const float ahead = start + kPace * time, speed = kGravity * time - up;
            float height = level + up * time - 0.5f * kGravity * time * time;
            if (ahead > 8.0f || height < -kDeepest)
                return false;
            const float floor = m_air.floor(ahead, height + kTall, -300.0f);
            flight.lands = time > 0.0f && speed > 0.0f && floor > height - 0.3f;
            if (flight.lands)
                height = floor;
            else if (!m_air.isFree(body(height + (time > 0.0f ? 0.05f : kKerb), ahead)))
                return false;
            flight.height = height;
            flight.ahead = ahead;
            flight.speed = speed;
            if (flight.lands || speed < kOpens || height - floor < kClear)
                continue;
            const Box sail = {{-kSail[0], height - 0.3f, ahead - kSail[1]}, {kSail[0], height + kSail[2], ahead + kSail[1]}};
            opens = m_air.isFree(sail);
        }
        return true;
    }

    const NavmeshStore& m_store;
    const NavmeshAdditions& m_additions;
    const std::vector<char>& m_good;
    Air m_air;
    const NavmeshScene& m_scene;
};

// The border of those places, a point to the metre, and which way it looks.
void findEdges(const NavmeshStore& store, const std::vector<char>& shut, std::vector<std::vector<Edge> >& out)
{
    const dtNavMesh& mesh = *store.mesh();
    for (int i = 0; i < mesh.getMaxTiles(); ++i)
    {
        const dtMeshTile* const tile = mesh.getTile(i);
        if (!tile || !tile->header)
            continue;
        const dtPolyRef base = mesh.getPolyRefBase(tile);
        for (int j = 0; j < tile->header->polyCount; ++j)
        {
            const dtPoly& polygon = tile->polys[j];
            const int zone = polygon.getType() == DT_POLYTYPE_GROUND ? store.zoneOf(base | static_cast<dtPolyRef>(j)) : -1;
            if (zone < 0 || !shut[zone])
                continue;
            unsigned int joined = 0;            // by edge, whether the floor goes on there
            for (unsigned int link = polygon.firstLink; link != DT_NULL_LINK; link = tile->links[link].next)
                if (tile->links[link].edge < DT_VERTS_PER_POLYGON && store.zoneOf(tile->links[link].ref) >= 0)
                    joined |= 1u << tile->links[link].edge;         // not where he would have to crawl, under a handrail
            float middle[2] = {0.0f, 0.0f};
            for (int k = 0; k < polygon.vertCount; ++k)
            {
                middle[0] += tile->verts[polygon.verts[k] * 3] / polygon.vertCount;
                middle[1] += tile->verts[polygon.verts[k] * 3 + 2] / polygon.vertCount;
            }
            for (int k = 0; k < polygon.vertCount; ++k)
            {
                const float *const a = &tile->verts[polygon.verts[k] * 3], *const b = &tile->verts[polygon.verts[(k + 1) % polygon.vertCount] * 3];
                const float x = b[0] - a[0], z = b[2] - a[2], length = std::sqrt(x * x + z * z);
                if ((joined >> k & 1) || length < 0.2f)
                    continue;
                const float away = -z * (a[0] - middle[0]) + x * (a[2] - middle[1]) > 0.0f ? 1.0f : -1.0f;
                const Vec3 way = {-z / length * away, 0.0f, x / length * away};
                const int count = std::max(1, static_cast<int>(length));
                for (int n = 0; n < count; ++n)
                {
                    const float share = (n + 0.5f) / count;
                    const Edge edge = {{a[0] + x * share, a[1] + (b[1] - a[1]) * share, a[2] + z * share}, way};
                    out[zone].push_back(edge);
                }
            }
        }
    }
}

} // namespace

int findLeaps(const NavmeshScene& scene, const NavmeshAdditions& additions, const NavmeshStore& store, const std::vector<char>& shut,
              const std::vector<char>& good, int threads, const std::function<void()>& breathe, std::vector<NavmeshJoin>& out)
{
    std::vector<std::vector<Edge> > edges(shut.size());
    findEdges(store, shut, edges);
    std::vector<int> zones;
    for (std::size_t i = 0; i < edges.size(); ++i)
        if (!edges[i].empty())
            zones.push_back(static_cast<int>(i));
    std::vector<std::vector<NavmeshJoin> > found(zones.size());
    shareOut(static_cast<int>(zones.size()), threads, [&](int i)
             {
                 Seeker seeker(scene, additions, store, good);
                 seeker.seek(zones[i], edges[zones[i]], found[i]);
             }, breathe);
    int places = 0;
    for (std::size_t i = 0; i < found.size(); ++i)
    {
        out.insert(out.end(), found[i].begin(), found[i].end());
        places += !found[i].empty();
    }
    return places;
}

float leapsOver(const NavmeshScene& scene, const NavmeshAdditions& additions, const Vec3& from, const Vec3& along, float& metres)
{
    Air air(scene, additions);
    air.look(from, along, 1.0f, kRun + 1.0f, 1.0f);
    Runner runner(air, 0.0f);
    for (metres = 0.0f; metres < 1.6f && runner.floor > runner.level - kDip; metres += 0.1f)
    {
        const float rise = runner.goesTo(metres);
        if (rise != 0.0f)
            return rise;
    }
    return 0.0f;
}

} // namespace ai
} // namespace hfe
} // namespace dice
