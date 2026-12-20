// [CHOSEN, not recovered] docs/navmesh.md.

#include "NavmeshSystem.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <new>
#include <set>

#include "../../../../External/recastnavigation/Detour/Include/DetourNavMeshQuery.h"
#include "../../../AIInterface/BFKnowledge/BFObjectEnvironment.h"
#include "../../../AIInterface/BFKnowledge/BFTimer.h"
#include "../Main/AISettings.h"
#include "../Main/CommonSingletonServer.h"
#include "../Main/IAIPathfinding.h"
#include "NavmeshFile.h"

namespace dice {
namespace hfe {
namespace ai {

namespace {

const char* const kBodies[kNavmeshBodies] = {"soldier", "jeep", "armour", "tank", "boat"};
const double kLookEvery = 1.0;          // seconds between two looks at what stands on the map
const double kNoteEvery = 30.0;
const double kFirstSquare = 0.3, kNextSquare = 0.02;   // seconds from a change to the first square made again, and from one to the next

typedef std::chrono::steady_clock Clock;

double secondsSince(const Clock::time_point& from)
{
    return std::chrono::duration<double>(Clock::now() - from).count();
}

double gameTime()
{
    const IBFTimer* const timer = static_cast<const IBFTimer*>(CommonSingletonServer::m_iBFTimer);
    return timer ? timer->getGameTime() : 0.0;
}

// The library starts anew with each level: the environment says whether this process has written its log before.
bool isFirstLevel()
{
    const char* const name = "OPENBF2_NAVMESH_LOG";
    if (std::getenv(name))
        return false;
#ifdef _WIN32
    _putenv_s(name, "1");
#else
    setenv(name, "1", 1);
#endif
    return true;
}

// How steep a slope the makers of the level let its vehicles take: the aiPathfinding.map.maxSlope of its AI files, which is
// set in degrees and read in radians. 0 when they say nothing.
float slopeOfLevel()
{
    IAIPathfindingSetup* const setup = IAIPathfindingSetup::instance;
    if (!setup)
        return 0.0f;
    const std::string active = setup->getActiveMap();
    setup->setActiveMap("Vehicle");
    const IAIPathfindingSetup::IMapContainer* const vehicle = setup->getActiveMapContainer();
    const float slope = vehicle ? static_cast<float>(vehicle->getMaxSlope()) : 0.0f;
    setup->setActiveMap(active);
    return slope > 0.0f && slope < 1.5f ? std::tan(slope) : 0.0f;
}

void widen(NavmeshBox& box, const NavmeshBox& by)
{
    box.low.x = std::min(box.low.x, by.low.x);
    box.low.y = std::min(box.low.y, by.low.y);
    box.low.z = std::min(box.low.z, by.low.z);
    box.high.x = std::max(box.high.x, by.high.x);
    box.high.y = std::max(box.high.y, by.high.y);
    box.high.z = std::max(box.high.z, by.high.z);
}

bool isSamePlace(const float* a, const float* b)
{
    for (int i = 0; i < 16; ++i)
        if (std::fabs(a[i] - b[i]) > (i < 12 ? 0.02f : 0.05f))
            return false;
    return true;
}

// The zones a mark can be reached from, with how near to it each comes. A flag is taken from within its sphere, by the place a
// soldier or a vehicle has in the engine's count: a metre above the ground. `all` adds those too far away.
struct Near
{
    float distance;
    bool within;
};

std::map<int, Near> zonesNear(const NavmeshStore& store, const NavmeshMark& mark, float reach, float upDown)
{
    std::map<int, Near> out;
    dtNavMeshQuery query;
    if (!store.isOpen() || dtStatusFailed(query.init(store.mesh(), 64)))
        return out;
    const bool flag = mark.kind == NavmeshMark::Flag;
    dtQueryFilter filter;
    const float centre[3] = {mark.at.x, mark.at.y, mark.at.z}, extents[3] = {reach, upDown, reach};
    std::vector<dtPolyRef> polygons(4096);
    int count = 0;
    query.queryPolygons(centre, extents, &filter, &polygons[0], &count, static_cast<int>(polygons.size()));
    for (int i = 0; i < count; ++i)
    {
        const int zone = store.zoneOf(polygons[i]);
        float nearest[3];
        if (zone < 0 || dtStatusFailed(query.closestPointOnPoly(polygons[i], centre, nearest, 0)))
            continue;
        const float x = nearest[0] - mark.at.x, y = nearest[1] + (flag ? 1.0f : 0.0f) - mark.at.y, z = nearest[2] - mark.at.z;
        Near one;
        one.distance = std::sqrt(x * x + z * z + (flag ? y * y : 0.0f));
        // A flag nobody can take has no radius: the place it stands on will do.
        one.within = flag ? one.distance < std::max(mark.radius, 4.0f) && (!mark.above || y >= -0.5f)
                          : one.distance <= reach && std::fabs(y) <= upDown;
        const std::pair<std::map<int, Near>::iterator, bool> known = out.insert(std::make_pair(zone, one));
        if (!known.second)
        {
            Near& before = known.first->second;
            before.distance = std::min(before.distance, one.distance);
            before.within = before.within || one.within;
        }
    }
    return out;
}

float awayFromLimit(const std::vector<NavmeshLimit>& limits, float x, float z)
{
    float least = 1e9f;
    for (std::size_t i = 0; i < limits.size(); ++i)
        for (std::size_t j = 0; j < limits[i].corners.size(); ++j)
        {
            const Vec2 &a = limits[i].corners[j], &b = limits[i].corners[(j + 1) % limits[i].corners.size()];
            const float alongX = b.x - a.x, alongZ = b.y - a.y, length = alongX * alongX + alongZ * alongZ;
            const float at = length > 0.0f ? std::max(0.0f, std::min(1.0f, ((x - a.x) * alongX + (z - a.y) * alongZ) / length)) : 0.0f;
            const float offX = x - a.x - at * alongX, offZ = z - a.y - at * alongZ;
            least = std::min(least, offX * offX + offZ * offZ);
        }
    return std::sqrt(least);
}

} // namespace

NavmeshSystem& NavmeshSystem::instance()
{
    static NavmeshSystem system;
    return system;
}

NavmeshSystem::NavmeshSystem()
    : m_advanced(false), m_ready(false), m_tried(false), m_goesOn(false), m_prepares(false), m_world(0), m_version(0), m_nextLook(0.0),
      m_nextNote(0.0), m_shown(0.0f), m_shownBody(BodySoldier), m_climbed(0), m_missed(0), m_brushed(0), m_trapped(0), m_refused(),
      m_saidRefused(-1000.0), m_looks(0), m_changes(0), m_remade(0), m_lookTime(0.0), m_longestLook(0.0), m_waited(0.0), m_log(0)
{
    std::fill(m_main, m_main + kNavmeshBodies, -1);
}

void NavmeshSystem::shut(const Vec3& at, float radius)
{
    const NavmeshClosure one = {at, radius};
    m_closures.push_back(one);
}

void NavmeshSystem::addWay(const Vec3& from, const Vec3& to, const std::string& crossing, bool bothWays)
{
    const NavmeshJoin one = {from, to, static_cast<unsigned char>(crossing == "walk" ? CrossWalk : crossing == "fall" ? CrossFall
                             : CrossJump), bothWays, -1, 0.0f};
    m_joins.push_back(one);
}

void NavmeshSystem::show(float distance, const std::string& body)
{
    m_shown = std::max(0.0f, std::min(distance, 300.0f));
    for (int i = 0; i < kNavmeshBodies; ++i)
        if (body == kBodies[i])
            m_shownBody = i;
    if (IAISettingsModifier* const ai = static_cast<IAISettingsModifier*>(CommonSingletonServer::m_iaiSettingsModifier))
        ai->setDraw(m_shown > 0.0f);
}

void NavmeshSystem::draw()
{
    const IAIObjectEnvironment* const environment =
        static_cast<const IAIObjectEnvironment*>(CommonSingletonServer::m_iaiObjectEnvironment);
    Vec3 eye;
    if (m_ready && m_shown > 0.0f && environment && environment->getLocalPlayerPosition(eye))
        m_view.draw(m_stores[m_shownBody], m_version, eye, m_shown);
}

// Not at once: an .ai file is run while its level is still being loaded.
void NavmeshSystem::prepareRotation() { m_prepares = true; }

void NavmeshSystem::select(const std::string& name)
{
    const char first = name.empty() ? 'l' : static_cast<char>(std::tolower(static_cast<unsigned char>(name[0])));
    if (first != 'a' && first != 'l')
        say("aiSettings.navigationSystem: Legacy or Advanced, not %s", name.c_str());
    else
        m_advanced = first == 'a';
    if (m_advanced && m_tried && !m_ready)
        say("navigationSystem Advanced: from the next level on");       // making it now would stop the game for seconds
}

void NavmeshSystem::set(const std::string& name, const std::string& value)
{
    if (name == "Folder" || name == "folder")
        settings.folder = value;
    else if (!settings.set(name, static_cast<float>(std::atof(value.c_str()))))
        say("aiSettings.setNavmesh: no setting named %s", name.c_str());
}

void NavmeshSystem::say(const char* format, ...)
{
    if (settings.Log < 1.0f)
        return;
    if (!m_log)
        m_log = std::fopen("Navmesh.log", isFirstLevel() ? "w" : "a");
    std::FILE* const out = static_cast<std::FILE*>(m_log);
    if (!out)
        return;
    std::fprintf(out, "[%8.2f] ", gameTime());
    va_list args;
    va_start(args, format);
    std::vfprintf(out, format, args);
    va_end(args);
    std::fputc('\n', out);
    std::fflush(out);
}

void NavmeshSystem::stop()
{
    m_worker.stop();
    m_orders.clear();
    if (m_ready)
        note();
    m_ready = false;
    m_ways.close();
    if (m_log)
        std::fclose(static_cast<std::FILE*>(m_log));
    m_log = 0;
}

bool NavmeshSystem::make(std::vector<NavmeshPiece>& pieces, int threads, bool& whole)
{
    pieces.clear();
    struct Task { int layer, x, z; };
    std::vector<Task> tasks;
    pieces.resize(kNavmeshBodies);
    for (int layer = 0; layer < kNavmeshLayers; ++layer)
    {
        const NavmeshGrid grid = m_builder->gridOf(layer);
        for (int body = 0; body < kNavmeshBodies; ++body)
            if (NavmeshBuilder::layerOf(body) == layer)
            {
                pieces[body].body = static_cast<unsigned int>(body);
                pieces[body].grid = grid;
                pieces[body].tiles.assign(grid.count(), NavmeshTile());
            }
        for (int i = 0; i < grid.count(); ++i)
        {
            const Task task = {layer, i % grid.across, i / grid.across};
            tasks.push_back(task);
        }
    }
    std::mutex lock;
    std::string refused;
    std::vector<int> left;
    left.reserve(tasks.size());
    const std::function<void(int)> one = [&](int i)
    {
        const Task& task = tasks[i];
        NavmeshTile tiles[kNavmeshBodies];
        std::string error;
        if (!m_builder->build(task.layer, task.x, task.z, 0, tiles, error))
        {
            const std::lock_guard<std::mutex> hold(lock);
            left.push_back(i);
            refused = error;
            return;
        }
        for (int body = 0; body < kNavmeshBodies; ++body)
            if (NavmeshBuilder::layerOf(body) == task.layer)
                pieces[body].tiles[task.z * pieces[body].grid.across + task.x].swap(tiles[body]);
    };
    shareOut(static_cast<int>(tasks.size()), threads, one, [this] { m_world->breathe(); });
    m_builder->rest();
    if (!left.empty())
    {
        // One after the other: it may have been the memory that so many threads take at once.
        const std::vector<int> again = left;
        left.clear();
        shareOut(static_cast<int>(again.size()), 1, [&](int i) { one(again[i]); }, [this] { m_world->breathe(); });
        m_builder->rest();
    }
    whole = left.empty();
    if (!whole)
        say("%u squares were not made: %s", static_cast<unsigned int>(left.size()), refused.c_str());
    return left.size() * 20 < tasks.size();
}

// Squares wholly outside the combat area are marked, those on its limit have to be cut again along it.
void NavmeshSystem::limit(Squares& cut)
{
    int outside = 0;
    for (int layer = 0; layer < kNavmeshLayers && !m_limits.empty(); ++layer)
    {
        const NavmeshGrid grid = m_builder->gridOf(layer);
        const float border = m_builder->border(layer);
        for (int z = 0; z < grid.along; ++z)
            for (int x = 0; x < grid.across; ++x)
            {
                const float lowX = grid.originX + x * grid.size, lowZ = grid.originZ + z * grid.size;
                bool used = false;
                for (int body = 0; body < kNavmeshBodies && !used; ++body)
                    used = NavmeshBuilder::layerOf(body) == layer && m_stores[body].mesh()->getTileAt(x, z, 0);
                if (!used)
                    continue;
                if (m_additions->crosses(lowX - border, lowZ - border, lowX + grid.size + border, lowZ + grid.size + border))
                {
                    std::shared_ptr<Square> square(new Square);
                    square->layer = layer;
                    square->x = x;
                    square->z = z;
                    cut.push_back(square);
                }
                else if (m_additions->inside(lowX + grid.size * 0.5f, lowZ + grid.size * 0.5f) == 0)
                {
                    ++outside;
                    for (int body = 0; body < kNavmeshBodies; ++body)
                        if (NavmeshBuilder::layerOf(body) == layer)
                            m_stores[body].setOutside(x, z, true);
                }
            }
    }
    if (!m_limits.empty())
        say("combat area: %d squares outside, %d cut along its limit", outside, static_cast<int>(cut.size()));
}

bool NavmeshSystem::look(std::vector<NavmeshBox>& changes)
{
    changes.clear();
    std::vector<NavmeshSolid> solids;
    m_world->posed(m_shapes, solids);
    while (m_shared.size() < m_shapes.size())
        m_shared.push_back(std::shared_ptr<const NavmeshShape>(new NavmeshShape(m_shapes[m_shared.size()])));

    std::map<unsigned int, Thing> now;
    for (std::size_t i = 0; i < solids.size(); ++i)
        now[solids[i].object].solids.push_back(solids[i]);
    bool changed = false;
    for (std::map<unsigned int, Thing>::iterator it = now.begin(); it != now.end(); ++it)
    {
        Thing& thing = it->second;
        const NavmeshSolid& first = thing.solids[0];
        const std::map<unsigned int, Thing>::iterator before = m_things.find(it->first);
        // A turret that turns or a wreck that keeps its place is the same thing: its first part says so.
        if (before != m_things.end() && before->second.solids.size() == thing.solids.size())
        {
            const NavmeshSolid& old = before->second.solids[0];
            if (old.soldier == first.soldier && old.vehicle == first.vehicle && isSamePlace(old.place, first.place))
            {
                thing = before->second;
                continue;
            }
        }
        for (std::size_t i = 0; i < thing.solids.size(); ++i)
            for (int who = 0; who < 2; ++who)
            {
                const NavmeshSolid& solid = thing.solids[i];
                const int shape = who ? solid.vehicle : solid.soldier;
                if (shape < 0)
                    continue;
                const NavmeshBox box = boxOf(m_shapes[shape], solid);
                if (!thing.boxed)
                    thing.box = box;
                thing.boxed = true;
                widen(thing.box, box);
            }
        changed = true;
        changes.push_back(thing.box);
        if (before != m_things.end())
            changes.push_back(before->second.box);
        if (settings.Log >= 2.0f)
            say("new: %s at %.1f/%.1f/%.1f", first.name.c_str(), first.place[12], first.place[13], first.place[14]);
    }
    for (std::map<unsigned int, Thing>::const_iterator it = m_things.begin(); it != m_things.end(); ++it)
        if (!now.count(it->first))
        {
            changed = true;
            changes.push_back(it->second.box);
            if (settings.Log >= 2.0f)
            {
                const NavmeshSolid& first = it->second.solids[0];
                say("gone: %s at %.1f/%.1f/%.1f", first.name.c_str(), first.place[12], first.place[13], first.place[14]);
            }
        }
    if (!changed)
        return false;
    m_things.swap(now);

    std::shared_ptr<NavmeshAdditions> next(new NavmeshAdditions);
    next->shapes = m_shared;
    next->limits = m_limits;
    next->closures = m_closures;
    for (std::map<unsigned int, Thing>::const_iterator it = m_things.begin(); it != m_things.end(); ++it)
        for (std::size_t i = 0; i < it->second.solids.size(); ++i)
        {
            next->solids.push_back(it->second.solids[i]);
            next->boxes.push_back(it->second.box);
        }
    m_additions = next;
    return true;
}

void NavmeshSystem::touch(const std::vector<NavmeshBox>& changes, Squares& out) const
{
    for (int layer = 0; layer < kNavmeshLayers; ++layer)
    {
        const NavmeshGrid grid = m_builder->gridOf(layer);
        const float border = m_builder->border(layer);
        std::set<int> squares;
        for (std::size_t i = 0; i < out.size(); ++i)
            if (out[i]->layer == layer)
                squares.insert(out[i]->z * grid.across + out[i]->x);
        for (std::size_t i = 0; i < changes.size(); ++i)
        {
            const int lowX = std::max(0, static_cast<int>(std::floor((changes[i].low.x - border - grid.originX) / grid.size)));
            const int lowZ = std::max(0, static_cast<int>(std::floor((changes[i].low.z - border - grid.originZ) / grid.size)));
            const int highX = std::min(grid.across - 1, static_cast<int>(std::floor((changes[i].high.x + border - grid.originX) / grid.size)));
            const int highZ = std::min(grid.along - 1, static_cast<int>(std::floor((changes[i].high.z + border - grid.originZ) / grid.size)));
            for (int z = lowZ; z <= highZ; ++z)
                for (int x = lowX; x <= highX; ++x)
                    if (squares.insert(z * grid.across + x).second)
                    {
                        std::shared_ptr<Square> square(new Square);
                        square->layer = layer;
                        square->x = x;
                        square->z = z;
                        out.push_back(square);
                    }
        }
    }
}

void NavmeshSystem::build(Square& square) const
{
    std::string error;
    for (int round = 0; round < 2 && !square.good; ++round)
        square.good = m_builder->build(square.layer, square.x, square.z, square.additions.get(), square.tiles, error);
}

void NavmeshSystem::take(const Squares& squares)
{
    bool changed[kNavmeshBodies] = {};
    m_ways.rest();
    for (std::size_t i = 0; i < squares.size(); ++i)
    {
        const Square& square = *squares[i];
        if (!square.good)
        {
            say("square %d/%d was not made again: it stays what it was", square.x, square.z);
            continue;                   // better than a hole
        }
        const NavmeshGrid grid = m_builder->gridOf(square.layer);
        const float middleX = grid.originX + (square.x + 0.5f) * grid.size, middleZ = grid.originZ + (square.z + 0.5f) * grid.size;
        const float half = grid.size * 0.5f + m_builder->border(square.layer);
        const bool outside = !square.additions->crosses(middleX - half, middleZ - half, middleX + half, middleZ + half)
            && square.additions->inside(middleX, middleZ) == 0;
        for (int body = 0; body < kNavmeshBodies; ++body)
            if (NavmeshBuilder::layerOf(body) == square.layer)
            {
                m_stores[body].put(square.x, square.z, square.tiles[body]);
                if (outside)
                    m_stores[body].setOutside(square.x, square.z, true);
                changed[body] = true;
            }
    }
    for (int body = 0; body < kNavmeshBodies; ++body)
        if (changed[body])
            m_stores[body].join();
    if (m_ways.isOpen())
        m_ways.changed();
    ++m_version;
}

// The ways over what cannot be walked: those of the level's file, and the ladders but for the ends nobody gets onto.
void NavmeshSystem::setWays()
{
    std::vector<NavmeshJoin> joins = m_joins;
    for (int i = 0; i < static_cast<int>(m_scene->level.ladders.size()); ++i)
    {
        if (m_tries.isOut(i, true))
            continue;
        NavmeshJoin join = joinOf(*m_scene, i);
        join.bothWays = !m_tries.isOut(i, false);
        joins.push_back(join);
    }
    m_stores[BodySoldier].setJoins(joins);
}

// The same while the game goes on.
void NavmeshSystem::layWays()
{
    m_ways.rest();
    setWays();
    m_stores[BodySoldier].join();
    m_ways.changed();
    ++m_version;
}

void NavmeshSystem::climbs(int ladder, bool up, bool good)
{
    if (!m_ready)
        return;
    ++(ladder < 0 ? m_brushed : good ? m_climbed : m_missed);
    if (ladder < 0)
        return;
    const bool changes = m_tries.tried(ladder, up, good, gameTime());
    const NavmeshLadder& there = m_scene->level.ladders[ladder];
    if (settings.Log >= 2.0f)
        say("ladder %d at %.1f/%.1f: somebody %s it %s", ladder, there.foot.x, there.foot.z, good ? "gets onto" : "cannot get onto",
            up ? "upwards" : "downwards");
    if (!changes)
        return;
    layWays();
    if (!good)
        say("ladder %d at %.1f/%.1f, from %.1f to %.1f: nobody gets onto it %s, left out for a while", ladder, there.foot.x, there.foot.z,
            there.foot.y, there.top.y, up ? "from its foot" : "from its top");
}

void NavmeshSystem::noWay(unsigned int who, const Vec3& from, const Vec3& to)
{
    const double time = gameTime();
    const float x = to.x - m_refused.x, y = to.y - m_refused.y, z = to.z - m_refused.z;
    if (settings.Log < 2.0f || (x * x + y * y + z * z < 4.0f && time >= m_saidRefused && time < m_saidRefused + 10.0))
        return;
    m_refused = to;
    m_saidRefused = time;
    say("bot %u at %.1f/%.1f/%.1f: no way to %.1f/%.1f/%.1f", who, from.x, from.y, from.z, to.x, to.y, to.z);
}

// Neither a flag nor a spawn point lies on the same zone or across the water, and no step down leads to one of theirs.
bool NavmeshSystem::isTrap(const Vec3& at) const
{
    const NavmeshStore& store = m_stores[BodySoldier];
    bool outside = false;
    const int coast = m_ways.coastUnder(at, outside);
    if (outside)
        return false;                   // he finds back by himself, and the engine does not wait for long
    std::vector<int> others;
    for (std::size_t i = 0; i < m_homes.size(); ++i)
    {
        NavmeshSpot home;
        if (!store.find(m_homes[i], 3.0f, 2.0f, 4.0f, -1, home))
            continue;
        if (coast >= 0 && store.coastOf(home.polygon) == coast)
            return false;
        const int other = store.zoneOf(home.polygon);
        if (std::find(others.begin(), others.end(), other) == others.end())
            others.push_back(other);
    }
    for (std::size_t i = 0; i < others.size(); ++i)
        if (m_ways.steps(at, others[i]))
            return false;
    return !others.empty();
}

void NavmeshSystem::trapped(unsigned int who, const Vec3& at)
{
    ++m_trapped;
    if (settings.Log >= 2.0f)
        say("bot %u at %.1f/%.1f/%.1f: nothing leads out of there, he starts again", who, at.x, at.y, at.z);
}

void NavmeshSystem::levelLoaded()
{
    m_tried = true;
    const IAIObjectEnvironment* const environment =
        static_cast<const IAIObjectEnvironment*>(CommonSingletonServer::m_iaiObjectEnvironment);
    m_world = environment ? environment->getNavmeshWorld() : 0;
    if (!m_world)
        return;
    m_goesOn = m_world->isPreparing();
    if (!m_advanced && !m_goesOn)
        return;
    try
    {
        load();
    }
    catch (const std::bad_alloc&)
    {
        m_ways.close();
        for (int body = 0; body < kNavmeshBodies; ++body)
            m_stores[body].close();
        m_builder.reset();
        m_scene.reset();
        m_ready = false;
        say("no memory left for the navigation mesh: the level goes on with the shipped one");
    }
}

void NavmeshSystem::load()
{
    const int threads = navmeshThreads(static_cast<int>(settings.Threads));
    Clock::time_point start = Clock::now();
    m_scene.reset(new NavmeshScene);
    m_world->level(m_scene->level);
    const NavmeshLevel& level = m_scene->level;
    if (level.ground.width < 2 || level.ground.depth < 2)
    {
        say("%s has no ground to walk on", level.map.c_str());
        return;
    }
    if (m_world->runLevelFile())
        say("the level's AI/Navmesh.ai: %u places closed, %u ways added", static_cast<unsigned int>(m_closures.size()),
            static_cast<unsigned int>(m_joins.size()));
    m_scene->index();
    const float slope = slopeOfLevel();
    if (slope > 0.0f && slope < settings.VehicleSlope)
        settings.set("VehicleSlope", slope);
    m_builder.reset(new NavmeshBuilder(*m_scene, settings));
    std::vector<unsigned char> bytes;
    m_scene->pack(bytes);
    if (settings.Dump >= 1.0f)
        m_world->writeFile(settings.folder, level.map + ".navscene", &bytes[0], static_cast<unsigned int>(bytes.size()));
    settings.pack(bytes);
    const unsigned long long key = navmeshHash(&bytes[0], bytes.size(), kNavmeshVersion);
    std::vector<unsigned char>().swap(bytes);
    char name[64];
    std::sprintf(name, "_%08x%08x.navmesh", static_cast<unsigned int>(key >> 32), static_cast<unsigned int>(key));
    std::size_t faces = 0;
    for (std::size_t i = 0; i < level.solids.size(); ++i)
        if (level.solids[i].soldier >= 0)
            faces += level.shapes[level.solids[i].soldier].materials.size();
    say("%s: ground %d x %d, %.1f m apart; %u solids of %u shapes, %u faces; %u ladders; read in %.2f s", level.map.c_str(),
        level.ground.width, level.ground.depth, level.ground.step, static_cast<unsigned int>(level.solids.size()),
        static_cast<unsigned int>(level.shapes.size()), static_cast<unsigned int>(faces),
        static_cast<unsigned int>(level.ladders.size()), secondsSince(start));
    say("vehicles take slopes of %.0f degrees at most%s", std::atan(settings.VehicleSlope) * 57.29578f,
        slope == settings.VehicleSlope ? ", as the AI files of the level have it" : "");

    start = Clock::now();
    const std::string file = level.map + name;
    std::vector<NavmeshPiece> pieces;
    if (settings.Keep >= 1.0f && m_world->readFile(settings.folder, file, bytes) && readNavmesh(key, bytes, pieces)
        && pieces.size() == kNavmeshBodies)
        say("%s: %.1f MB, read in %.2f s", file.c_str(), bytes.size() / 1048576.0, secondsSince(start));
    else
    {
        bool whole = true;
        if (!make(pieces, threads, whole))
        {
            say("no navigation mesh: the level goes on with the shipped one");
            return;
        }
        say("made in %.2f s on %d threads", secondsSince(start), threads);
        if (settings.Keep >= 1.0f && !whole)
            say("%s: not kept, the next loading makes it again", file.c_str());
        else if (settings.Keep >= 1.0f)
        {
            start = Clock::now();
            bool kept = false;
            try
            {
                writeNavmesh(key, pieces, bytes);
                kept = m_world->writeFile(settings.folder, file, &bytes[0], static_cast<unsigned int>(bytes.size()));
            }
            catch (const std::bad_alloc&) {}            // the level has its mesh all the same
            say("%s: %.1f MB, %s in %.2f s", file.c_str(), bytes.size() / 1048576.0, kept ? "written" : "NOT written", secondsSince(start));
        }
    }
    std::vector<unsigned char>().swap(bytes);

    start = Clock::now();
    for (std::size_t i = 0; i < pieces.size(); ++i)
    {
        NavmeshStore& store = m_stores[pieces[i].body];
        if (!store.open(pieces[i].grid, settings.VehicleStep))
            return;
        for (std::size_t j = 0; j < pieces[i].tiles.size(); ++j)
            if (!pieces[i].tiles[j].empty())
                store.put(static_cast<int>(j) % pieces[i].grid.across, static_cast<int>(j) / pieces[i].grid.across, pieces[i].tiles[j]);
        std::vector<NavmeshTile>().swap(pieces[i].tiles);
    }
    const double placed = secondsSince(start);

    // The running layer: its combat area, and what it puts on the ground.
    start = Clock::now();
    std::vector<NavmeshLimit> limits;
    m_world->limits(limits);
    m_limits.clear();
    for (std::size_t i = 0; i < limits.size(); ++i)
        if (limits[i].ground && limits[i].corners.size() > 2)
            m_limits.push_back(limits[i]);
    std::shared_ptr<NavmeshAdditions> first(new NavmeshAdditions);
    first->limits = m_limits;
    first->closures = m_closures;
    m_additions = first;
    std::vector<NavmeshBox> changes;
    if (settings.Follow >= 1.0f)
        look(changes);
    for (std::size_t i = 0; i < m_closures.size(); ++i)
    {
        const NavmeshClosure& one = m_closures[i];
        const NavmeshBox box = {{one.at.x - one.radius, one.at.y, one.at.z - one.radius}, {one.at.x + one.radius, one.at.y, one.at.z + one.radius}};
        changes.push_back(box);
    }
    Squares squares;
    limit(squares);
    touch(changes, squares);
    for (std::size_t i = 0; i < squares.size(); ++i)
        squares[i]->additions = m_additions;
    shareOut(static_cast<int>(squares.size()), threads, [&](int i) { build(*squares[i]); }, [this] { m_world->breathe(); });
    m_builder->rest();
    setWays();
    for (int body = 0; body < kNavmeshBodies; ++body)
        m_stores[body].join();
    take(squares);
    say("%u things of the layer; %u squares made again in %.2f s; the rest placed in %.2f s", static_cast<unsigned int>(m_things.size()),
        static_cast<unsigned int>(squares.size()), secondsSince(start), placed);
    m_ways.open(m_stores[BodySoldier], static_cast<int>(settings.SearchThreads), static_cast<int>(settings.SearchesPerFrame));
    m_ready = true;
    report();
}

void NavmeshSystem::update()
{
    if (m_goesOn)
    {
        m_goesOn = false;
        if (!m_world->goOn())
            say("the rotation is ready");
    }
    if (m_prepares && m_world)
    {
        m_prepares = false;
        const int levels = m_world->prepareRotation();
        if (levels > 0)
            say("preparing the rotation: %d levels", levels);
        else if (!m_world->isPreparing())
            say(levels < 0 ? "the rotation has no level for co-operative play" : "the rotation is ready");
    }
    if (!m_ready)
        return;
    const double now = gameTime();
    m_ways.update();
    if (m_tries.update(now))
        layWays();
    Squares due;
    for (; !m_orders.empty() && (now >= m_orders.front().due || now < m_orders.front().asked); m_orders.pop_front())
    {
        const Clock::time_point start = Clock::now();
        m_worker.wait(m_orders.front().job);            // done long since, unless the processor has too much to do
        m_waited += secondsSince(start) * 1000.0;
        due.push_back(m_orders.front().square);
    }
    if (!due.empty())
    {
        const Clock::time_point start = Clock::now();
        take(due);
        if (m_orders.empty())
            m_builder->rest();
        if (settings.Log >= 2.0f)
            say("%u squares placed in %.2f ms, %u to come", static_cast<unsigned int>(due.size()), secondsSince(start) * 1000.0,
                static_cast<unsigned int>(m_orders.size()));
    }
    if (m_orders.empty() && now >= m_nextNote)
    {
        if (m_nextNote > 0.0)
            note();
        m_nextNote = now + kNoteEvery;
    }
    if (!m_orders.empty() || settings.Follow < 1.0f || (now < m_nextLook && now > m_nextLook - 10.0 * kLookEvery))
        return;
    m_nextLook = now + kLookEvery;
    std::vector<NavmeshBox> changes;
    const Clock::time_point start = Clock::now();
    const bool changed = look(changes);
    const double took = secondsSince(start) * 1000.0;
    ++m_looks;
    m_lookTime += took;
    m_longestLook = std::max(m_longestLook, took);
    if (!changed)
        return;
    ++m_changes;
    Squares squares;
    touch(changes, squares);
    m_remade += static_cast<int>(squares.size());
    if (settings.Log >= 2.0f)
        say("%u things of the layer now; %u squares to make again", static_cast<unsigned int>(m_things.size()),
            static_cast<unsigned int>(squares.size()));
    for (std::size_t i = 0; i < squares.size(); ++i)
    {
        const std::shared_ptr<Square> square = squares[i];
        square->additions = m_additions;
        const Order order = {square, m_worker.post([this, square] { build(*square); }), now, now + kFirstSquare + i * kNextSquare};
        m_orders.push_back(order);
    }
}

// What following the map has cost since the last one.
void NavmeshSystem::note()
{
    const NavmeshWaysStats& ways = m_ways.stats;
    if (ways.asked)
    {
        const int searched = std::max(1, ways.found + ways.none - ways.repeated);
        say("ways: %d asked, %d found, %d not, %d of them asked again at once; %.0f polygons and %.2f ms each, %.2f at worst, on %.0f threads; the game waited %.2f ms for them",
            ways.asked, ways.found, ways.none, ways.repeated, static_cast<double>(ways.polygons) / searched,
            ways.microseconds / 1000.0 / searched, ways.worst / 1000.0, settings.SearchThreads, ways.waited / 1000.0);
    }
    m_ways.stats = NavmeshWaysStats();
    if (m_climbed + m_missed + m_brushed)
        say("ladders: %d times somebody got onto one, %d times not, %d times without meaning to", m_climbed, m_missed, m_brushed);
    if (m_trapped)
        say("%d times somebody started again: nothing led out of where he was", m_trapped);
    m_climbed = m_missed = m_brushed = m_trapped = 0;
    if (m_looks && settings.Log >= 2.0f)
        say("%d looks at what stands on the map: %.2f ms each, %.2f at worst; %d changes, %d squares made again, which the game "
            "waited %.2f ms for", m_looks, m_lookTime / m_looks, m_longestLook, m_changes, m_remade, m_waited);
    if (settings.Dump >= 1.0f)
        dump();
    m_looks = m_changes = m_remade = 0;
    m_lookTime = m_longestLook = m_waited = 0.0;
}

// The mesh as it stands, for a look at it outside the game.
void NavmeshSystem::dump()
{
    std::vector<NavmeshPiece> pieces(kNavmeshBodies);
    for (int body = 0; body < kNavmeshBodies; ++body)
    {
        pieces[body].body = static_cast<unsigned int>(body);
        pieces[body].grid = m_stores[body].grid();
        pieces[body].tiles.resize(pieces[body].grid.count());
        for (int i = 0; i < pieces[body].grid.count(); ++i)
            m_stores[body].get(i % pieces[body].grid.across, i / pieces[body].grid.across, pieces[body].tiles[i]);
    }
    std::vector<unsigned char> bytes;
    writeNavmesh(0, pieces, bytes);
    m_world->writeFile(settings.folder, m_scene->level.map + ".navlayer", &bytes[0], static_cast<unsigned int>(bytes.size()));
}

void NavmeshSystem::report()
{
    std::vector<NavmeshMark> marks;
    m_world->marks(marks);
    m_homes.clear();
    for (std::size_t i = 0; i < marks.size(); ++i)
        if (marks[i].kind != NavmeshMark::Vehicle)
            m_homes.push_back(marks[i].at);
    for (int body = 0; body < kNavmeshBodies; ++body)
    {
        const NavmeshStore& store = m_stores[body];
        typedef std::map<int, Near> Zones;
        std::vector<Zones> zones(marks.size());
        std::map<int, int> touched;
        m_main[body] = -1;
        for (std::size_t i = 0; i < marks.size(); ++i)
        {
            const NavmeshMark& mark = marks[i];
            if (mark.kind == NavmeshMark::Spawn ? body != BodySoldier : mark.kind == NavmeshMark::Vehicle && body == BodySoldier)
                continue;
            const bool flag = mark.kind == NavmeshMark::Flag;
            zones[i] = zonesNear(store, mark, flag ? std::max(40.0f, mark.radius) : body == BodySoldier ? 1.5f : 5.0f, flag ? 40.0f : 3.0f);
            for (Zones::const_iterator it = zones[i].begin(); flag && it != zones[i].end(); ++it)
                touched[it->first] += it->second.within;
        }
        for (std::map<int, int>::const_iterator it = touched.begin(); it != touched.end(); ++it)
            if (it->second && (m_main[body] < 0 || it->second > touched[m_main[body]]))
                m_main[body] = it->first;                       // of two as good, the widest: it comes first
        int coast = -1;                                         // what one swims to from the main zone
        for (int i = 0; i < store.grid().count() && coast < 0 && body == BodySoldier; ++i)
            for (int j = 0; j < store.roomsOf(i) && coast < 0; ++j)
            {
                const NavmeshRoom& room = *store.room(static_cast<unsigned int>(i << 12 | j));
                coast = room.zone >= 0 && room.zone == m_main[body] ? room.coast : -1;
            }
        int joined[3] = {}, all[3] = {}, swum = 0;
        std::vector<std::string> apart;
        for (std::size_t i = 0; i < marks.size(); ++i)
        {
            const NavmeshMark& mark = marks[i];
            if (mark.kind == NavmeshMark::Spawn ? body != BodySoldier : mark.kind == NavmeshMark::Vehicle && body == BodySoldier)
                continue;
            if (body != BodySoldier && mark.kind == NavmeshMark::Flag && mark.onFoot)
                continue;
            ++all[mark.kind];
            const Zones::const_iterator main = zones[i].find(m_main[body]);
            if (main != zones[i].end() && main->second.within)
            {
                ++joined[mark.kind];
                continue;
            }
            float area = 0.0f, ladder = 1e9f;
            for (Zones::const_iterator it = zones[i].begin(); it != zones[i].end(); ++it)
                if (it->second.within)
                    area = std::max(area, store.areaOfZone(it->first));
            for (std::size_t j = 0; j < m_scene->level.ladders.size(); ++j)
            {
                const NavmeshLadder& one = m_scene->level.ladders[j];
                const float x = one.foot.x - mark.at.x, z = one.foot.z - mark.at.z;
                if (std::fabs(one.top.y - mark.at.y) < 6.0f || std::fabs(one.foot.y - mark.at.y) < 6.0f)
                    ladder = std::min(ladder, std::sqrt(x * x + z * z));
            }
            const float depth = m_scene->waterAt(mark.at.x, mark.at.z) - m_scene->groundAt(mark.at.x, mark.at.z);
            char text[400];
            int used = std::sprintf(text, "  %s %.80s at %.1f/%.1f/%.1f:", mark.kind == NavmeshMark::Flag ? "flag" : mark.kind == NavmeshMark::Spawn
                                    ? "spawn" : "vehicle", mark.name.c_str(), mark.at.x, mark.at.y, mark.at.z);
            if (mark.kind == NavmeshMark::Flag)
                used += std::sprintf(text + used, " taken within %.0f m%s;", mark.radius, mark.above ? ", from above" : "");
            if (area > 0.0f)
                used += std::sprintf(text + used, " on a place apart of %.0f m2;", area);
            if (main != zones[i].end())
                used += std::sprintf(text + used, " the rest comes within %.1f m;", main->second.distance);
            if (m_additions->inside(mark.at.x, mark.at.z) == 0)
                used += std::sprintf(text + used, " outside the combat area;");
            if (ladder < 20.0f && body == BodySoldier)
                used += std::sprintf(text + used, " a ladder %.0f m away;", ladder);
            if (depth > settings.WadeDepth)
                used += std::sprintf(text + used, " over %.1f m of water;", depth);
            NavmeshSpot spot;
            const float reach = mark.kind == NavmeshMark::Flag ? mark.radius : 1.5f;
            if (coast >= 0 && store.find(mark.at, reach, 3.0f, 4.0f, coast, spot, GroupCoast))
            {
                used += std::sprintf(text + used, " they swim there;");
                ++swum;
            }
            text[used - 1] = '\0';
            apart.push_back(text);
        }
        // Cut along the limit, a polygon is on one side or the other: its middle says which.
        int polygons = 0, outside = 0, open = 0;
        for (int i = 0; i < store.grid().count(); ++i)
        {
            const dtMeshTile* const tile = store.mesh()->getTileAt(i % store.grid().across, i / store.grid().across, 0);
            for (int j = 0; tile && tile->header && j < tile->header->polyCount; ++j)
            {
                const dtPoly& polygon = tile->polys[j];
                if (polygon.getType() != DT_POLYTYPE_GROUND)
                    continue;
                float x = 0.0f, z = 0.0f;
                for (int k = 0; k < polygon.vertCount; ++k)
                {
                    x += tile->verts[polygon.verts[k] * 3] / polygon.vertCount;
                    z += tile->verts[polygon.verts[k] * 3 + 2] / polygon.vertCount;
                }
                ++polygons;
                outside += (polygon.flags & FlagOutside) != 0;
                open += !(polygon.flags & FlagOutside) && m_additions->inside(x, z) == 0 && awayFromLimit(m_limits, x, z) > 0.5f;
            }
        }
        say("%s: %d squares, %d polygons, %d closed outside the combat area, %d left open there, %d zones, the main one %.0f m2",
            kBodies[body], store.tiles(), polygons, outside, open, store.zones(), store.areaOfZone(m_main[body]));
        say("%s: flags %d of %d, spawn points %d of %d, vehicles %d of %d", kBodies[body], joined[NavmeshMark::Flag], all[NavmeshMark::Flag],
            joined[NavmeshMark::Spawn], all[NavmeshMark::Spawn], joined[NavmeshMark::Vehicle], all[NavmeshMark::Vehicle]);
        if (swum)
            say("%s: %d more of them across the water", kBodies[body], swum);
        int laid[3] = {};
        for (std::size_t i = 0; i < store.joins().size(); ++i)
        {
            const NavmeshJoin& join = store.joins()[i];
            NavmeshSpot end;
            if (join.ladder < 0 && !store.laid(i))
                say("  the way added from %.1f/%.1f/%.1f to %.1f/%.1f/%.1f leads nowhere: %s", join.from.x, join.from.y, join.from.z,
                    join.to.x, join.to.y, join.to.z, !store.find(join.from, 0.8f, 0.6f, 1.0f, -1, end) ? "no floor where it starts"
                    : !store.find(join.to, 0.8f, 0.6f, 1.0f, -1, end) ? "no floor where it ends" : "it is longer than a square");
            if (join.ladder < 0)
                continue;
            ++laid[store.laid(i)];
            if (settings.Log >= 2.0f && store.laid(i) < 2)
                say("  ladder at %.1f/%.1f, from %.1f to %.1f: %s", m_scene->level.ladders[join.ladder].foot.x,
                    m_scene->level.ladders[join.ladder].foot.z, join.from.y, join.to.y, store.laid(i) ? "upwards alone"
                    : m_additions->inside(join.from.x, join.from.z) == 0 ? "outside the combat area"
                    : store.find(join.from, 0.8f, 0.6f, 1.0f, -1, end) ? "no floor at its top" : "no floor at its foot");
        }
        if (laid[0] + laid[1] + laid[2])
            say("%s: %d ladders climbed both ways, %d upwards alone, %d not", kBodies[body], laid[2], laid[1], laid[0]);
        for (std::size_t i = 0; i < apart.size() && body != BodyBoat; ++i)
            say("%s", apart[i].c_str());
    }
}

} // namespace ai
} // namespace hfe
} // namespace dice
