// [CHOSEN, not recovered] docs/navmesh.md.

#include "NavmeshModel.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <set>

#include "../../../../External/recastnavigation/Detour/Include/DetourNavMeshQuery.h"
#include "NavmeshJobs.h"
#include "NavmeshLeaps.h"

namespace dice {
namespace hfe {
namespace ai {

namespace {

const char* const kBodies[kNavmeshBodies] = {"soldier", "jeep", "armour", "tank", "boat"};
const char* const kKinds[kNavmeshKinds] = {"scenery", "flag", "weapon", "destructible", "thing", "parked vehicle", "wreck"};

const double kSettled = 15.0;           // seconds it takes the running layer to put everything in its place

std::string lower(std::string text)
{
    for (std::size_t i = 0; i < text.size(); ++i)
        text[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(text[i])));
    return text;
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

// Whether the report says of it if that body gets there.
bool concerns(const NavmeshMark& mark, int body)
{
    return mark.kind == NavmeshMark::Flag || mark.kind == (body == BodySoldier ? NavmeshMark::Spawn : NavmeshMark::Vehicle);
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

const char* NavmeshModel::nameOf(int body) { return kBodies[body]; }

int NavmeshModel::bodyNamed(const std::string& name)
{
    static const char* const names[] = {"jeep", "armour", "tank", "boat"};
    std::string low(name);
    for (std::size_t i = 0; i < low.size(); ++i)
        low[i] = low[i] >= 'A' && low[i] <= 'Z' ? static_cast<char>(low[i] + 32) : low[i];
    for (int i = 0; i < 4; ++i)
        if (low == names[i])
            return BodyJeep + i;
    return -1;
}

NavmeshModel::NavmeshModel()
    : m_world(0), m_version(0), m_key(0), m_edits(new NavmeshEdits), m_counts(), m_looked(false), m_began(0.0)
{
    const Vec3 nowhere = {0.0f, 0.0f, 0.0f};
    std::fill(m_main, m_main + kNavmeshBodies, -1);
    std::fill(m_mainAt, m_mainAt + kNavmeshBodies, nowhere);
}

void NavmeshModel::say(const char* format, ...)
{
    char text[1024];
    va_list args;
    va_start(args, format);
#ifdef _MSC_VER
    _vsnprintf(text, sizeof(text), format, args);
#else
    vsnprintf(text, sizeof(text), format, args);
#endif
    va_end(args);
    text[sizeof(text) - 1] = '\0';
    write(text);
}

bool NavmeshModel::readLevel(INavmeshWorld& world)
{
    m_leaps.clear();
    m_world = &world;
    m_things.clear();
    m_stays.clear();
    m_shapes.clear();
    m_shared.clear();
    m_looked = false;
    m_builder.reset();
    m_scene.reset(new NavmeshScene);
    world.level(m_scene->level);
    if (m_scene->level.ground.width < 2 || m_scene->level.ground.depth < 2)
        return false;
    m_scene->index();
    return true;
}

void NavmeshModel::prepare(float slope)
{
    if (slope > 0.0f && slope < settings.VehicleSlope)
        settings.set("VehicleSlope", slope);
    m_builder.reset(new NavmeshBuilder(*m_scene, settings));
    std::vector<unsigned char> bytes;
    m_scene->pack(bytes);
    settings.pack(bytes);
    m_key = navmeshHash(&bytes[0], bytes.size(), kNavmeshVersion);
    add();
}

bool NavmeshModel::prepare(float slope, const NavmeshOwn& own)
{
    const NavmeshSettings given = settings;
    settings.read(own.shape);                           // its squares only fit others made alike
    settings.layers = settings.layers & given.layers;
    prepare(slope);
    if (fits(own.pieces))
        return true;
    settings = given;
    return false;
}

bool NavmeshModel::fits(const std::vector<NavmeshPiece>& pieces) const
{
    const auto near = [](float a, float b) { return std::fabs(a - b) < 0.001f; };
    for (std::size_t i = 0; i < pieces.size(); ++i)
    {
        const NavmeshGrid &has = pieces[i].grid, here = m_builder->gridOf(NavmeshBuilder::layerOf(static_cast<int>(pieces[i].body)));
        if (pieces[i].body != i || has.across != here.across || has.along != here.along || !near(has.size, here.size)
            || !near(has.originX, here.originX) || !near(has.originZ, here.originZ))
            return false;
    }
    return pieces.size() == kNavmeshBodies;
}

bool NavmeshModel::make(std::vector<NavmeshPiece>& pieces, int threads, const std::function<bool(int, int)>& goesOn, bool& whole)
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
        for (int i = 0; i < grid.count() && m_builder->makes(layer); ++i)
        {
            const Task task = {layer, i % grid.across, i / grid.across};
            tasks.push_back(task);
        }
    }
    const int count = static_cast<int>(tasks.size());
    std::atomic<int> done(0);
    std::atomic<bool> stops(false);
    const std::function<void()> wait = [&] { stops = stops || !goesOn(done, count); };
    std::mutex lock;
    std::string refused;
    std::vector<int> left;
    left.reserve(tasks.size());
    const std::function<void(int)> one = [&](int i)
    {
        if (stops)
            return;
        ++done;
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
    shareOut(count, threads, one, wait);
    m_builder->rest();
    if (!left.empty() && !stops)
    {
        // One after the other: it may have been the memory that so many threads take at once.
        const std::vector<int> again = left;
        left.clear();
        shareOut(static_cast<int>(again.size()), 1, [&](int i) { one(again[i]); }, wait);
        m_builder->rest();
    }
    whole = left.empty() && !stops;
    m_missing.clear();
    for (std::size_t i = 0; i < left.size(); ++i)
    {
        const Task& task = tasks[left[i]];
        const NavmeshGrid grid = m_builder->gridOf(task.layer);
        const Vec3 middle = {grid.originX + (task.x + 0.5f) * grid.size, 0.0f, grid.originZ + (task.z + 0.5f) * grid.size};
        const NavmeshBox box = {middle, middle};
        m_missing.push_back(box);
    }
    if (stops)
        return false;
    if (!whole)
        say("%u squares were not made: %s", static_cast<unsigned int>(left.size()), refused.c_str());
    return left.size() * 20 < tasks.size();
}

bool NavmeshModel::layEdits(std::vector<NavmeshPiece>& pieces, const std::vector<NavmeshBox>& changes, int threads,
                            const std::function<void()>& breathe)
{
    Squares squares;
    touch(changes, squares);
    for (std::size_t i = 0; i < squares.size(); ++i)
        squares[i]->additions = m_additions;
    shareOut(static_cast<int>(squares.size()), threads, [&](int i) { build(*squares[i]); }, breathe);
    m_builder->rest();
    for (std::size_t i = 0; i < squares.size(); ++i)
    {
        Square& square = *squares[i];
        if (!square.good)
            return false;
        for (int body = 0; body < kNavmeshBodies; ++body)
            if (NavmeshBuilder::layerOf(body) == square.layer)
                pieces[body].tiles[static_cast<std::size_t>(square.z) * pieces[body].grid.across + square.x].swap(square.tiles[body]);
    }
    return true;
}

bool NavmeshModel::pack(std::vector<NavmeshPiece>& pieces, const NavmeshEdits& edits, bool compares, std::vector<unsigned char>& file,
                        std::string& wrong) const
{
    NavmeshOwn own, back;
    own.shape = settings.shape();
    own.edits = edits.text();
    own.traces.take(*m_scene);
    struct Lends                                                // tens of megabytes: no second copy of them
    {
        std::vector<NavmeshPiece> &mine, &there;
        Lends(std::vector<NavmeshPiece>& a, std::vector<NavmeshPiece>& b) : mine(a), there(b) { mine.swap(there); }
        ~Lends() { mine.swap(there); }
    };
    {
        const Lends lends(pieces, own.pieces);
        writeOwn(own, file);
    }
    if (!readOwn(file, back) || back.edits != own.edits || back.shape != own.shape)
    {
        wrong = "the mesh does not read back";
        return false;
    }
    for (int body = 0; body < kNavmeshBodies; ++body)
    {
        const NavmeshPiece& piece = back.pieces[body];
        NavmeshStore trial;
        bool good = piece.body == static_cast<unsigned int>(body) && piece.tiles == pieces[body].tiles && trial.open(piece.grid, settings.VehicleStep)
                 && piece.tiles.size() == static_cast<std::size_t>(piece.grid.count());
        for (std::size_t i = 0; i < piece.tiles.size() && good; ++i)
            good = piece.tiles[i].empty() || trial.put(static_cast<int>(i) % piece.grid.across, static_cast<int>(i) / piece.grid.across, piece.tiles[i]);
        if (good && compares)
        {
            const NavmeshStore& store = m_stores[body];
            trial.setJoins(store.joins());
            trial.join();
            good = trial.tiles() == store.tiles() && trial.polygons() == store.polygons() && trial.zones() == store.zones();
        }
        if (!good)
        {
            wrong = std::string("the mesh for a ") + kBodies[body] + " does not open the way the game opens it";
            return false;
        }
    }
    return true;
}

bool NavmeshModel::place(std::vector<NavmeshPiece>& pieces)
{
    int refused = 0;
    for (std::size_t i = 0; i < pieces.size(); ++i)
    {
        NavmeshStore& store = m_stores[pieces[i].body];
        if (!store.open(pieces[i].grid, settings.VehicleStep))
            return false;
        if (!settings.makes(static_cast<int>(pieces[i].body)))
            pieces[i].tiles.assign(pieces[i].tiles.size(), NavmeshTile());      // the level has it, its settings no longer want it
        for (std::size_t j = 0; j < pieces[i].tiles.size(); ++j)
        {
            if (!pieces[i].tiles[j].empty()
                && !store.put(static_cast<int>(j) % pieces[i].grid.across, static_cast<int>(j) / pieces[i].grid.across, pieces[i].tiles[j]))
                ++refused;
            if (!keepsPieces())
                NavmeshTile().swap(pieces[i].tiles[j]);
        }
    }
    if (refused)
        say("%d squares do not go into the mesh", refused);
    return !refused;
}

void NavmeshModel::setEdits(const NavmeshEdits& edits, std::vector<NavmeshBox>& changes)
{
    std::vector<std::string> names;
    edits.changes(*m_edits, changes, names);
    const auto isNamed = [&](const std::string& name) { return std::find(names.begin(), names.end(), lower(name)) != names.end(); };
    for (std::size_t i = 0; !names.empty() && i < m_scene->level.solids.size(); ++i)
        if (isNamed(m_scene->level.solids[i].name))
            changes.push_back(m_scene->boxes()[i]);
    for (Things::const_iterator it = m_things.begin(); !names.empty() && it != m_things.end(); ++it)
        if (isNamed(it->second.solids[0].name))
            changes.push_back(it->second.box);
    m_edits.reset(new NavmeshEdits(edits));
    add();
}

void NavmeshModel::readLimits()
{
    std::vector<NavmeshLimit> limits;
    m_world->limits(limits);
    m_limits.clear();
    for (std::size_t i = 0; i < limits.size(); ++i)
        if (limits[i].ground && limits[i].corners.size() > 2)
            m_limits.push_back(limits[i]);
    add();
}

// A new list each time: a build in progress keeps the one it began with.
void NavmeshModel::add()
{
    std::shared_ptr<NavmeshAdditions> next(new NavmeshAdditions);
    next->shapes = m_shared;
    next->limits = m_limits;
    next->edits = m_edits;
    for (Things::const_iterator it = m_things.begin(); it != m_things.end(); ++it)
        for (std::size_t i = 0; i < it->second.solids.size(); ++i)
        {
            next->solids.push_back(it->second.solids[i]);
            next->boxes.push_back(it->second.box);
        }
    m_additions = next;
}

int NavmeshModel::followed(int kind) const
{
    if (settings.Follow < 1.0f)
        return 0;
    const float by = kind == KindFlag ? settings.Flags : kind == KindGun ? settings.Guns : kind == KindDestructible ? settings.Destructibles
        : kind == KindThing ? settings.Things : kind == KindVehicle ? settings.Parked : kind == KindWreck ? settings.Wrecks : 0.0f;
    // One of these that is gone, but not from the mesh, would be a ghost for the rest of the game.
    const bool goes = kind == KindVehicle || kind == KindWreck;
    return by >= 2.0f || (goes && by >= 1.0f) ? 2 : by >= 1.0f ? 1 : 0;
}

void NavmeshModel::bound(Thing& thing) const
{
    bool first = true;
    for (std::size_t i = 0; i < thing.solids.size(); ++i)
        for (int who = 0; who < 2; ++who)
        {
            const NavmeshSolid& solid = thing.solids[i];
            const int shape = who ? solid.vehicle : solid.soldier;
            if (shape < 0)
                continue;
            const NavmeshBox box = boxOf(m_shapes[shape], solid);
            if (first)
                thing.box = box;
            first = false;
            navmeshWiden(thing.box, box.low);
            navmeshWiden(thing.box, box.high);
        }
}

void NavmeshModel::hold(Things& now, double time, bool begins)
{
    std::map<unsigned int, Stay> stays;
    for (Things::iterator it = now.begin(); it != now.end();)
    {
        const NavmeshSolid& first = it->second.solids[0];
        if (first.kind != KindVehicle && first.kind != KindWreck)
        {
            ++it;
            continue;
        }
        const std::map<unsigned int, Stay>::const_iterator before = m_stays.find(it->first);
        Stay& stay = stays[it->first];
        if (before != m_stays.end() && isSamePlace(before->second.place, first.place) && !first.driven && before->second.since <= time)
            stay = before->second;
        else
        {
            std::memcpy(stay.place, first.place, sizeof(stay.place));
            stay.since = begins ? -1e9 : time;          // what stands there when the level begins has stood there for long
        }
        if (first.driven || time - stay.since < settings.StillFor)
            now.erase(it++);
        else
            ++it;
    }
    m_stays.swap(stays);
}

bool NavmeshModel::isSettled(double time) const { return m_looked && time >= m_began && time > m_began + kSettled; }

bool NavmeshModel::look(double time, std::vector<NavmeshBox>& changes)
{
    changes.clear();
    std::vector<NavmeshSolid> solids;
    m_world->posed(m_shapes, solids);
    while (m_shared.size() < m_shapes.size())
        m_shared.push_back(std::shared_ptr<const NavmeshShape>(new NavmeshShape(m_shapes[m_shared.size()])));

    const bool begins = !m_looked;
    if (begins || time < m_began)
        m_began = time;
    m_looked = true;
    const bool settled = isSettled(time);
    Things now;
    for (std::size_t i = 0; i < solids.size(); ++i)
        if (followed(solids[i].kind) > (settled ? 1 : 0))
            now[solids[i].object].solids.push_back(solids[i]);
    for (Things::const_iterator it = m_things.begin(); settled && it != m_things.end(); ++it)
        if (followed(it->second.solids[0].kind) == 1)
            now.insert(*it);
    hold(now, time, begins);

    bool changed = false;
    for (Things::iterator it = now.begin(); it != now.end(); ++it)
    {
        Thing& thing = it->second;
        const NavmeshSolid& first = thing.solids[0];
        const Things::iterator before = m_things.find(it->first);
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
        bound(thing);
        changed = true;
        changes.push_back(thing.box);
        if (before != m_things.end())
            changes.push_back(before->second.box);
        else
            ++m_counts[first.kind].came;
        if (settings.Log >= 2.0f)
            say("new %s: %s at %.1f/%.1f/%.1f", kKinds[first.kind], first.name.c_str(), first.place[12], first.place[13], first.place[14]);
    }
    for (Things::const_iterator it = m_things.begin(); it != m_things.end(); ++it)
        if (!now.count(it->first))
        {
            const NavmeshSolid& first = it->second.solids[0];
            changed = true;
            changes.push_back(it->second.box);
            ++m_counts[first.kind].went;
            if (settings.Log >= 2.0f)
                say("gone %s: %s at %.1f/%.1f/%.1f", kKinds[first.kind], first.name.c_str(), first.place[12], first.place[13], first.place[14]);
        }
    if (!changed)
        return false;
    m_things.swap(now);
    for (int kind = 0; kind < kNavmeshKinds; ++kind)
        m_counts[kind].there = 0;
    for (Things::const_iterator it = m_things.begin(); it != m_things.end(); ++it)
        ++m_counts[it->second.solids[0].kind].there;
    add();
    return true;
}

// Squares wholly outside the combat area are marked, those on its limit have to be cut again along it.
void NavmeshModel::limit(Squares& cut)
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

void NavmeshModel::touch(const std::vector<NavmeshBox>& changes, Squares& out) const
{
    for (int layer = 0; layer < kNavmeshLayers; ++layer)
    {
        if (!m_builder->makes(layer))
            continue;
        const NavmeshGrid grid = m_builder->gridOf(layer);
        const float border = m_builder->border(layer);
        std::set<int> squares;
        for (std::size_t i = 0; i < out.size(); ++i)
            if (out[i]->layer == layer)
                squares.insert(out[i]->z * grid.across + out[i]->x);
        for (std::size_t i = 0; i < changes.size() && squares.size() < static_cast<std::size_t>(grid.count()); ++i)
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

void NavmeshModel::build(Square& square) const
{
    std::string error;
    for (int round = 0; round < 2 && !square.good; ++round)
        square.good = m_builder->build(square.layer, square.x, square.z, square.additions.get(), square.tiles, error);
}

void NavmeshModel::take(const Squares& squares)
{
    bool changed[kNavmeshBodies] = {};
    pause();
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
    resume();
    ++m_version;
}

void NavmeshModel::setWays(const std::function<bool(int, bool)>& isOut, const std::function<bool(int)>& holds)
{
    for (int body = 0; body < kNavmeshBodies; ++body)
    {
        std::vector<NavmeshJoin> joins;
        for (std::size_t i = 0; i < m_edits->ways.size(); ++i)
        {
            const NavmeshAddedWay& one = m_edits->ways[i];
            const bool deep = one.crossing != CrossWalk && !one.bothWays && one.from.y - one.to.y > kLeapDrop;
            const NavmeshJoin join = {one.from, one.to, deep ? static_cast<unsigned char>(CrossLeap) : one.crossing, one.bothWays, -1, 0.0f};
            if (one.bodies & (1 << body))
                joins.push_back(join);
        }
        for (int i = 0; body == BodySoldier && i < static_cast<int>(m_scene->level.ladders.size()); ++i)
        {
            NavmeshJoin join = joinOf(*m_scene, i);
            join.out = isOut(i, true);
            join.bothWays = !isOut(i, false);
            joins.push_back(join);
        }
        for (std::size_t i = 0; body == BodySoldier && i < m_leaps.size(); ++i)
        {
            joins.push_back(m_leaps[i]);
            joins.back().out = holds && holds(static_cast<int>(i));
        }
        if (body == BodySoldier)
            joins.insert(joins.end(), m_hung.begin(), m_hung.end());
        m_stores[body].setJoins(joins);
    }
}

void NavmeshModel::layLeaps()
{
    pause();
    setWays([](int, bool) { return false; });
    join();
    resume();
}

void NavmeshModel::leapOff(int threads, const std::function<void()>& breathe)
{
    if (!m_leaps.empty())                       // from before: a place they still lead away from would not be looked at
    {
        m_leaps.clear();
        layLeaps();
    }
    const NavmeshStore& store = m_stores[BodySoldier];
    int places = 0;
    for (int pass = 0; pass < 3 && settings.Leaps >= 1.0f && store.zones(); ++pass)
    {
        // To where the flags are; then the same again, since he may come down on such a place himself; then to wherever one lives.
        std::vector<char> good(store.zones(), 0), shut(store.zones(), 0);
        if (pass < 2 && m_main[BodySoldier] >= 0)
            good[zoneOfFlags(BodySoldier)] = 1;                 // by its place: what was laid may have changed its number
        for (std::size_t i = 0; pass == 2 && i < m_homes.size(); ++i)
        {
            NavmeshSpot home;
            if (store.find(m_homes[i].at, m_homes[i].reach, 2.0f, 4.0f, -1, home))
                good[store.zoneOf(home.polygon)] = 1;
        }
        store.spread(good);
        for (std::size_t i = 0; i < good.size(); ++i)
            shut[i] = !good[i];
        std::vector<NavmeshJoin> found;
        if (std::find(good.begin(), good.end(), 1) != good.end())
            places += findLeaps(*m_scene, *m_additions, store, shut, good, threads, breathe, found);
        if (found.empty())
            continue;
        m_leaps.insert(m_leaps.end(), found.begin(), found.end());
        layLeaps();
    }
    if (!m_leaps.empty())
        say("%s: %u edges to jump off, from %d places nothing else leads away from", kBodies[BodySoldier],
            static_cast<unsigned int>(m_leaps.size()), places);
}

void NavmeshModel::join()
{
    for (int body = 0; body < kNavmeshBodies; ++body)
        m_stores[body].join();
}

int NavmeshModel::servedBy(std::size_t way, int& back) const
{
    int there = 0;
    back = 0;
    for (int body = 0; body < kNavmeshBodies; ++body)
    {
        std::size_t rank = 0;                   // setWays() gives a store those for its body, in their order
        for (std::size_t i = 0; i < way; ++i)
            rank += (m_edits->ways[i].bodies >> body) & 1;
        if (!(m_edits->ways[way].bodies & (1 << body)) || rank >= m_stores[body].joins().size())
            continue;
        const int laid = m_stores[body].laid(rank);
        there |= (laid > 0) << body;
        back |= (laid > 1) << body;
    }
    return there;
}

int NavmeshModel::zoneOfFlags(int body) const
{
    NavmeshSpot spot;
    return m_main[body] >= 0 && m_stores[body].find(m_mainAt[body], 3.0f, 3.0f, 3.0f, -1, spot) ? m_stores[body].zoneOf(spot.polygon) : 0;
}

void NavmeshModel::unreached(std::vector<std::string>& flags, std::vector<std::string>& vehicles) const
{
    int land = 0;                                               // how many meshes there are for vehicles
    for (int body = BodyJeep; body <= BodyTank; ++body)
        land += settings.makes(body);
    for (std::size_t i = 0; i < m_problems.size(); ++i)
    {
        const NavmeshProblem& one = m_problems[i];
        const std::string name = one.text.substr(0, one.text.find(':'));
        if (one.body == BodySoldier && name.compare(0, 5, "flag ") == 0)
            flags.push_back(one.text);
        if (one.body == BodySoldier || name.compare(0, 8, "vehicle ") != 0)
            continue;
        int first = -1, without = 0;
        for (std::size_t j = 0; j < m_problems.size(); ++j)
        {
            const NavmeshProblem& other = m_problems[j];
            if (other.body == BodySoldier || other.at.x != one.at.x || other.at.y != one.at.y || other.at.z != one.at.z
                || other.text.compare(0, name.size() + 1, name + ":") != 0)
                continue;
            first = first < 0 ? static_cast<int>(j) : first;
            ++without;
        }
        if (first == static_cast<int>(i) && without >= land)
        {
            char where[64];
            std::sprintf(where, " at %.0f/%.0f/%.0f", one.at.x, one.at.y, one.at.z);
            vehicles.push_back(name + where + one.text.substr(name.size()));
        }
    }
}

void NavmeshModel::report(bool withLayer)
{
    std::vector<NavmeshMark> marks;
    m_world->marks(marks);
    m_homes.clear();
    m_apart.clear();
    m_problems.clear();
    std::vector<char> joins(marks.size(), 0), stands(marks.size(), 0);      // a soldier gets from there to the main zone; has a floor there
    for (int body = 0; body < kNavmeshBodies; ++body)
    {
        const NavmeshStore& store = m_stores[body];
        typedef std::map<int, Near> Zones;
        std::vector<Zones> zones(marks.size());
        std::map<int, int> touched;
        m_main[body] = -1;
        if (!settings.makes(body))
        {
            const int wider = navmeshBodyFor(body, settings.layers);
            say("%s: no mesh (setNavmesh Layers): %s%s", kBodies[body], wider >= 0 ? "they go by that of the " : "they keep to the shipped one",
                wider >= 0 ? kBodies[wider] : "");
            continue;
        }
        for (std::size_t i = 0; i < marks.size(); ++i)
        {
            const NavmeshMark& mark = marks[i];
            if (!concerns(mark, body))
                continue;
            const bool flag = mark.kind == NavmeshMark::Flag;
            zones[i] = zonesNear(store, mark, flag ? std::max(40.0f, mark.radius) : body == BodySoldier ? 1.5f : 5.0f, flag ? 40.0f : 3.0f);
            for (Zones::const_iterator it = zones[i].begin(); flag && it != zones[i].end(); ++it)
                touched[it->first] += it->second.within;
        }
        for (std::map<int, int>::const_iterator it = touched.begin(); it != touched.end(); ++it)
            if (it->second && (m_main[body] < 0 || it->second > touched[m_main[body]]))
                m_main[body] = it->first;                       // of two as good, the widest: it comes first
        NavmeshSpot on;
        for (std::size_t i = 0; i < marks.size() && m_main[body] >= 0; ++i)
            if (marks[i].kind == NavmeshMark::Flag && zones[i].count(m_main[body])
                && store.find(marks[i].at, std::max(40.0f, marks[i].radius), 40.0f, 40.0f, m_main[body], on))
            {
                m_mainAt[body] = on.at;
                break;
            }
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
            if (!concerns(mark, body))
                continue;
            if (body != BodySoldier && mark.kind == NavmeshMark::Flag && mark.onFoot)
                continue;
            ++all[mark.kind];
            const Zones::const_iterator main = zones[i].find(m_main[body]);
            if (main != zones[i].end() && main->second.within)
            {
                ++joined[mark.kind];
                joins[i] = body == BodySoldier || joins[i];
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
            const int begins = used + 1;
            bool swims = false;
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
                swims = true;
                joins[i] = 1;
                ++swum;
            }
            if (!swims && mark.kind == NavmeshMark::Spawn && store.find(mark.at, reach, 3.0f, 4.0f, -1, spot))
            {
                stands[i] = area > 0.0f;
                joins[i] = store.leads(store.zoneOf(spot.polygon), m_main[body]);
                if (joins[i])
                    used += std::sprintf(text + used, " a way leads from there to the rest;");
            }
            text[used - 1] = '\0';
            apart.push_back(text);
            if (swims || body == BodyBoat || (body == BodySoldier && mark.kind == NavmeshMark::Spawn && joins[i]))
                continue;                               // he leaves it, that will do
            const NavmeshProblem problem = {body, mark.at, std::string(mark.kind == NavmeshMark::Flag ? "flag " : mark.kind == NavmeshMark::Spawn
                                            ? "spawn point " : "vehicle ") + mark.name + ": " + (text + begins)};
            m_problems.push_back(problem);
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
        if (withLayer)
            say("%s: %d squares, %d polygons, %d closed outside the combat area, %d left open there, %d zones, the main one %.0f m2",
                kBodies[body], store.tiles(), polygons, outside, open, store.zones(), store.areaOfZone(m_main[body]));
        else
            say("%s: %d squares, %d polygons, %d zones, the main one %.0f m2", kBodies[body], store.tiles(), polygons, store.zones(),
                store.areaOfZone(m_main[body]));
        say("%s: flags %d of %d, spawn points %d of %d, vehicles %d of %d", kBodies[body], joined[NavmeshMark::Flag], all[NavmeshMark::Flag],
            joined[NavmeshMark::Spawn], all[NavmeshMark::Spawn], joined[NavmeshMark::Vehicle], all[NavmeshMark::Vehicle]);
        if (swum)
            say("%s: %d more of them across the water", kBodies[body], swum);
        int laid[3] = {};
        for (std::size_t i = 0; i < store.joins().size(); ++i)
        {
            const NavmeshJoin& join = store.joins()[i];
            NavmeshSpot end;
            if (join.ladder < 0)
                continue;
            ++laid[store.laid(i)];
            if (settings.Log >= 2.0f)
                say("  ladder at %.1f/%.1f, from %.1f to %.1f: %s", m_scene->level.ladders[join.ladder].foot.x,
                    m_scene->level.ladders[join.ladder].foot.z, join.from.y, join.to.y, store.laid(i) > 1 ? "climbed both ways" : store.laid(i) ? "upwards alone"
                    : m_additions->inside(join.from.x, join.from.z) == 0 ? "outside the combat area"
                    : store.find(join.from, 0.8f, 0.6f, 1.0f, -1, end) ? "no floor at its top" : "no floor at its foot");
        }
        if (laid[0] + laid[1] + laid[2])
            say("%s: %d ladders climbed both ways, %d upwards alone, %d not", kBodies[body], laid[2], laid[1], laid[0]);
        for (std::size_t i = 0; i < apart.size() && body != BodyBoat; ++i)
            say("%s", apart[i].c_str());
    }
    std::set<int> led;                                          // the flags with a spawn point that is joined, and open at all times
    for (std::size_t i = 0; i < marks.size(); ++i)
        if (marks[i].kind == NavmeshMark::Spawn && joins[i] && !marks[i].boards)
            led.insert(marks[i].group);
    for (std::size_t i = 0; i < marks.size(); ++i)
    {
        const NavmeshMark& mark = marks[i];
        const Home home = {mark.at, mark.kind == NavmeshMark::Craft ? 8.0f : 3.0f};
        if (mark.kind == NavmeshMark::Spawn && !mark.forBots && !mark.boards && stands[i] && !joins[i] && led.count(mark.group))
            m_apart.push_back(mark.at);
        else if (mark.kind != NavmeshMark::Vehicle)
            m_homes.push_back(home);
    }
    for (std::size_t i = 0; i < m_edits->ways.size(); ++i)
    {
        const NavmeshAddedWay& way = m_edits->ways[i];
        int back = 0;
        if (!servedBy(i, back))
            say("the way added from %.1f/%.1f/%.1f to %.1f/%.1f/%.1f leads nowhere: there is no floor at one of its ends, or it is too long",
                way.from.x, way.from.y, way.from.z, way.to.x, way.to.y, way.to.z);
    }
}

} // namespace ai
} // namespace hfe
} // namespace dice
