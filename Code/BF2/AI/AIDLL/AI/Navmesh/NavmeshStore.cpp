// [CHOSEN, not recovered] docs/navmesh.md.

#include "NavmeshStore.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <new>
#include <set>

#include "../../../../External/recastnavigation/Detour/Include/DetourAlloc.h"
#include "../../../../External/recastnavigation/Detour/Include/DetourCommon.h"
#include "NavmeshScene.h"

namespace dice {
namespace hfe {
namespace ai {

namespace {

const unsigned short kNowhere = 0xFFFF;

// Detour does not always look whether it got the memory it has asked for.
void* takeMemory(std::size_t size, dtAllocHint)
{
    void* const block = std::malloc(std::max<std::size_t>(size, 1));
    if (!block)
        throw std::bad_alloc();
    return block;
}

void giveMemory(void* block) { std::free(block); }

bool isFloor(const dtPoly& polygon)
{
    return polygon.getType() == DT_POLYTYPE_GROUND && (polygon.flags & FlagOpen)
        && (polygon.getArea() == AreaStand || polygon.getArea() == AreaCrouch || polygon.getArea() == AreaBrink);
}

// What a room is made of: a place the bots use, within the combat area.
bool isUsed(const dtPoly& polygon) { return isFloor(polygon) && !(polygon.flags & FlagOutside); }

bool isWater(const dtPoly& polygon)
{
    return polygon.getType() == DT_POLYTYPE_GROUND && (polygon.flags & FlagOpen) && polygon.getArea() == AreaSwim;
}

bool isSwum(const dtPoly& polygon) { return isWater(polygon) && !(polygon.flags & FlagOutside); }

float areaOf(const dtMeshTile& tile, const dtPoly& polygon, Vec3& middle)
{
    float twice = 0.0f;
    middle.x = middle.y = middle.z = 0.0f;
    const float* const first = &tile.verts[polygon.verts[0] * 3];
    for (int i = 0; i < polygon.vertCount; ++i)
    {
        const float* const at = &tile.verts[polygon.verts[i] * 3];
        middle.x += at[0] / polygon.vertCount;
        middle.y += at[1] / polygon.vertCount;
        middle.z += at[2] / polygon.vertCount;
        if (i >= 2)
        {
            const float* const before = &tile.verts[polygon.verts[i - 1] * 3];
            twice += (before[0] - first[0]) * (at[2] - first[2]) - (at[0] - first[0]) * (before[2] - first[2]);
        }
    }
    return std::fabs(twice) * 0.5f;
}

// Goes through the polygons of a box for the nearest place of a kind: in use, to swim in, or any floor.
class Nearest : public dtPolyQuery
{
public:
    Nearest(const NavmeshStore& store, const dtNavMeshQuery& query, const Vec3& at, float reach, float up, float down, int number,
            NavmeshGroup group, bool sure, bool (*takes)(const dtPoly&))
        : m_store(store), m_query(query), m_at(at), m_reach(reach), m_up(up), m_down(down), m_number(number), m_group(group),
          m_sure(sure), m_takes(takes), m_cost(1e9f), among(0), zones(0)
    {
        best.polygon = 0;
        best.at = at;
    }

    // Whether there is one.
    bool look(NavmeshSpot& out)
    {
        const dtQueryFilter all;
        const float centre[3] = {m_at.x, m_at.y + (m_up - m_down) * 0.5f, m_at.z}, extents[3] = {m_reach, (m_up + m_down) * 0.5f, m_reach};
        m_query.queryPolygons(centre, extents, &all, this);
        if (best.polygon)
            out = best;
        return best.polygon != 0;
    }

    virtual void process(const dtMeshTile*, dtPoly** polygons, dtPolyRef* refs, int count)
    {
        for (int i = 0; i < count; ++i)
        {
            Vec3 on;
            bool over = false;
            if (!m_takes(*polygons[i]) || (m_sure && polygons[i]->getArea() == AreaBrink)
                || (m_number >= 0 && numberOf(refs[i]) != m_number) || (among && !isAmong(m_store.zoneOf(refs[i])))
                || dtStatusFailed(m_query.closestPointOnPoly(refs[i], &m_at.x, &on.x, &over)))
                continue;
            const float x = on.x - m_at.x, z = on.z - m_at.z, rise = on.y - m_at.y;
            const float aside = over ? 0.0f : std::sqrt(x * x + z * z), cost = aside + std::fabs(rise) * 0.5f;
            if (aside > m_reach || rise > m_up || rise < -m_down)
                continue;
            if (zones)
            {
                float& least = zones->insert(std::make_pair(m_store.zoneOf(refs[i]), cost)).first->second;
                least = std::min(least, cost);
            }
            if (cost >= m_cost)
                continue;
            m_cost = cost;
            best.polygon = refs[i];
            best.at = on;
        }
    }

private:
    Nearest& operator=(const Nearest&);
    bool isAmong(int zone) const { return zone >= 0 && zone < static_cast<int>(among->size()) && (*among)[zone]; }
    int numberOf(dtPolyRef polygon) const
    {
        return m_group == GroupFloor ? m_store.floorOf(polygon) : m_group == GroupCoast ? m_store.coastOf(polygon) : m_store.zoneOf(polygon);
    }

    const NavmeshStore& m_store;
    const dtNavMeshQuery& m_query;
    const Vec3 m_at;
    const float m_reach, m_up, m_down;
    const int m_number;
    const NavmeshGroup m_group;
    const bool m_sure;
    bool (*const m_takes)(const dtPoly&);
    float m_cost;
    NavmeshSpot best;

public:
    const std::vector<char>* among;             // by zone: on those alone
    std::map<int, float>* zones;                // how near each of them comes
};

// ---- the ways over what cannot be walked, put into the bytes of a square

struct Way
{
    Vec3 from, to;
    unsigned char area;
    bool bothWays;
    unsigned int number;                // of the join
};

bool isSame(const NavmeshJoin& a, const NavmeshJoin& b)
{
    return dtVdistSqr(&a.from.x, &b.from.x) < 1e-8f && dtVdistSqr(&a.to.x, &b.to.x) < 1e-8f && a.crossing == b.crossing
           && a.bothWays == b.bothWays && a.ladder == b.ladder && a.fall == b.fall && a.out == b.out;
}

int edgesOf(const dtMeshTile& tile)
{
    int links = 0;
    for (int i = 0; i < tile.header->offMeshBase; ++i)
        for (int j = 0; j < tile.polys[i].vertCount; ++j)
            links += tile.polys[i].neis[j] & DT_EXT_LINK ? 3 : 1;       // as dtCreateNavMeshData counts them
    return links;
}

// Detour's numbers for the eight squares around this one, 0xFF for this one itself.
unsigned char sideOf(const dtMeshHeader& square, const Vec3& at)
{
    const int x = at.x >= square.bmax[0] ? 1 : at.x < square.bmin[0] ? -1 : 0;
    const int z = at.z >= square.bmax[2] ? 1 : at.z < square.bmin[2] ? -1 : 0;
    static const unsigned char kSides[3][3] = {{5, 4, 3}, {6, 0xFF, 2}, {7, 0, 1}};
    return kSides[x + 1][z + 1];
}

template <class T>
T* room(NavmeshTile& out, std::size_t count)
{
    const std::size_t at = out.size();
    out.resize(at + dtAlign4(static_cast<int>(count * sizeof(T))));
    return count ? reinterpret_cast<T*>(&out[at]) : 0;
}

template <class T>
void copy(NavmeshTile& out, const T* from, std::size_t count, std::size_t more = 0)
{
    T* const to = room<T>(out, count + more);
    if (count)
        std::memcpy(static_cast<void*>(to), from, count * sizeof(T));
}

// The same square with these ways in place of those it had, and links to spare for `ending` more that end there. Detour lays
// its bytes out this way; a square without ways comes back as dtCreateNavMeshData made it.
void lay(const dtMeshTile& tile, const std::vector<Way>& ways, int ending, NavmeshTile& out)
{
    const dtMeshHeader& old = *tile.header;
    const int vertices = old.vertCount - old.offMeshConCount * 2, polygons = old.offMeshBase, count = static_cast<int>(ways.size());
    dtMeshHeader header = old;
    header.vertCount = vertices + count * 2;
    header.polyCount = polygons + count;
    header.maxLinkCount = edgesOf(tile) + (count * 2 + ending) * 2;
    header.offMeshConCount = count;
    out.clear();
    out.reserve(tile.dataSize + (count + ending) * 200);
    copy(out, &header, 1);
    const std::size_t points = out.size();
    copy(out, tile.verts, vertices * 3, count * 6);
    const std::size_t faces = out.size();
    copy(out, tile.polys, polygons, count);
    copy(out, static_cast<const dtLink*>(0), 0, header.maxLinkCount);
    copy(out, tile.detailMeshes, old.detailMeshCount);
    copy(out, tile.detailVerts, old.detailVertCount * 3);
    copy(out, tile.detailTris, old.detailTriCount * 4);
    copy(out, tile.bvTree, old.bvNodeCount);
    const std::size_t joins = out.size();
    copy(out, static_cast<const dtOffMeshConnection*>(0), 0, count);
    for (int i = 0; i < count; ++i)
    {
        const Way& way = ways[i];
        float* const ends = reinterpret_cast<float*>(&out[points]) + (vertices + i * 2) * 3;
        dtPoly& polygon = reinterpret_cast<dtPoly*>(&out[faces])[polygons + i];
        dtOffMeshConnection& join = reinterpret_cast<dtOffMeshConnection*>(&out[joins])[i];
        dtVcopy(ends, &way.from.x);
        dtVcopy(ends + 3, &way.to.x);
        polygon.vertCount = 2;
        polygon.verts[0] = static_cast<unsigned short>(vertices + i * 2);
        polygon.verts[1] = static_cast<unsigned short>(vertices + i * 2 + 1);
        polygon.flags = FlagOpen;
        polygon.setArea(way.area);
        polygon.setType(DT_POLYTYPE_OFFMESH_CONNECTION);
        dtVcopy(join.pos, &way.from.x);
        dtVcopy(join.pos + 3, &way.to.x);
        join.rad = 0.2f;                                // the ends are on the mesh already
        join.poly = static_cast<unsigned short>(polygons + i);
        join.flags = way.bothWays ? DT_OFFMESH_CON_BIDIR : 0;
        join.side = sideOf(old, way.to);
        join.userId = way.number;
    }
}

} // namespace

NavmeshJoin joinOf(const NavmeshScene& scene, int ladder)
{
    const float kAside = 0.75f;                         // the engine's ladder-exit-offset and ladder-top-exit-offset
    const float kFall = 2.5f;
    const NavmeshLadder& one = scene.level.ladders[ladder];
    const Vec3& to = one.facing;
    NavmeshJoin join = {{one.foot.x - to.x * kAside, one.foot.y, one.foot.z - to.z * kAside},
                        {one.top.x + to.x * kAside, one.top.y, one.top.z + to.z * kAside}, CrossLadder, true, static_cast<short>(ladder), kFall};
    // What he comes down on is the first thing there. The top of a post or of a valve is no floor: a floor below it is out of reach.
    join.fall = std::min(kFall, join.to.y - scene.floorUnder(join.to.x, join.to.z, join.to.y + 1.0f, join.to.y - kFall) + 0.6f);
    return join;
}

float crossingCost(int crossing, const Vec3& from, const Vec3& to)
{
    const float x = to.x - from.x, y = to.y - from.y, z = to.z - from.z;
    const float metres = std::sqrt(x * x + y * y + z * z);
    if (crossing == CrossRope)                  // quicker than a ladder, and he has to get hold of it
        return std::max(metres, 12.0f + 3.0f * std::fabs(y));
    return crossing == CrossLadder ? 15.0f + 4.0f * std::fabs(y) : crossing == CrossWalk ? metres : (crossing == CrossZipline ? 8.0f : 4.0f) + metres;
}

NavmeshStore::NavmeshStore() : m_mesh(0), m_grid(), m_tiles(0)
{
    static const bool isSet = (dtAllocSetCustom(&takeMemory, &giveMemory), true);
    (void)isSet;
}

NavmeshStore::~NavmeshStore() { close(); }

void NavmeshStore::close()
{
    dtFreeNavMesh(m_mesh);
    m_mesh = 0;
    m_tiles = 0;
    m_squares.clear();
    m_changed.clear();
    m_farFrom.clear();
    m_joins.clear();
    m_laid.clear();
    m_old.clear();
    m_zones.clear();
    m_coasts.clear();
    m_down.clear();
}

bool NavmeshStore::open(const NavmeshGrid& grid, float)
{
    close();
    if (grid.count() < 0 || grid.count() > static_cast<int>(kNoRoom >> 12))
        return false;                                   // a room's number has twenty bits for its square
    m_grid = grid;
    m_mesh = dtAllocNavMesh();
    dtNavMeshParams params = dtNavMeshParams();
    params.orig[0] = grid.originX;
    params.orig[2] = grid.originZ;
    params.tileWidth = params.tileHeight = grid.size;
    params.maxTiles = std::max(1, grid.count());
    params.maxPolys = 1 << 15;
    if (!m_mesh || dtStatusFailed(m_mesh->init(&params)) || dtStatusFailed(m_query.init(m_mesh, 16)))
    {
        close();
        return false;
    }
    m_squares.resize(grid.count());
    return true;
}

const dtMeshTile* NavmeshStore::tileAt(int square) const
{
    return m_mesh->getTileAt(square % m_grid.across, square / m_grid.across, 0);
}

// A square that changes changes the doors of those around it.
void NavmeshStore::touch(int x, int z)
{
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx)
            if (x + dx >= 0 && z + dz >= 0 && x + dx < m_grid.across && z + dz < m_grid.along)
                m_changed.push_back(static_cast<unsigned int>((z + dz) * m_grid.across + x + dx));
}

bool NavmeshStore::put(int x, int z, const NavmeshTile& tile)
{
    if (!m_mesh || x < 0 || z < 0 || x >= m_grid.across || z >= m_grid.along)
        return false;
    unsigned char* data = 0;
    try
    {
        touch(x, z);
        data = tile.empty() ? 0 : static_cast<unsigned char*>(dtAlloc(tile.size(), DT_ALLOC_PERM));
    }
    catch (const std::bad_alloc&)
    {
        return false;                                   // the old one stays
    }
    if (const dtTileRef old = m_mesh->getTileRefAt(x, z, 0))
    {
        m_mesh->removeTile(old, 0, 0);                  // it frees what addTile was given
        --m_tiles;
    }
    if (!data)
        return true;
    std::memcpy(data, &tile[0], tile.size());
    if (dtStatusFailed(m_mesh->addTile(data, static_cast<int>(tile.size()), DT_TILE_FREE_DATA, 0, 0)))
    {
        dtFree(data);
        return false;
    }
    ++m_tiles;
    return true;
}

void NavmeshStore::get(int x, int z, NavmeshTile& out) const
{
    const dtMeshTile* const tile = m_mesh ? m_mesh->getTileAt(x, z, 0) : 0;
    out.clear();
    if (tile && tile->header)
        out.assign(tile->data, tile->data + tile->dataSize);
}

void NavmeshStore::setOutside(int x, int z, bool outside)
{
    const dtMeshTile* const tile = m_mesh ? m_mesh->getTileAt(x, z, 0) : 0;
    if (!tile || !tile->header)
        return;
    const dtPolyRef base = m_mesh->getPolyRefBase(tile);
    for (int i = 0; i < tile->header->polyCount; ++i)
    {
        const unsigned short flags = tile->polys[i].flags;
        m_mesh->setPolyFlags(base | static_cast<dtPolyRef>(i),
                             static_cast<unsigned short>(outside ? flags | FlagOutside : flags & ~FlagOutside));
    }
    m_changed.push_back(static_cast<unsigned int>(z * m_grid.across + x));
}

int NavmeshStore::squareAt(const Vec3& at) const
{
    const int x = static_cast<int>(std::floor((at.x - m_grid.originX) / m_grid.size));
    const int z = static_cast<int>(std::floor((at.z - m_grid.originZ) / m_grid.size));
    return x < 0 || z < 0 || x >= m_grid.across || z >= m_grid.along ? -1 : z * m_grid.across + x;
}

// Detour joins a square to the eight around it.
bool NavmeshStore::areNeighbours(const Vec3& a, const Vec3& b) const
{
    const int from = squareAt(a), to = squareAt(b);
    return from >= 0 && to >= 0 && std::abs(from % m_grid.across - to % m_grid.across) < 2
        && std::abs(from / m_grid.across - to / m_grid.across) < 2;
}

bool NavmeshStore::find(const Vec3& at, float reach, float up, float down, int number, NavmeshSpot& out, NavmeshGroup group,
                        bool sure) const
{
    if (!m_mesh)
        return false;
    return Nearest(*this, m_query, at, reach, up, down, number, group, sure, isUsed).look(out);
}

namespace {

float flat(const Vec3& a, const Vec3& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z)); }

// The polygons of a box, those of the floor that is in use.
class Gathered : public dtPolyQuery
{
public:
    virtual void process(const dtMeshTile*, dtPoly** polygons, dtPolyRef* refs, int count)
    {
        for (int i = 0; i < count; ++i)
            if (isUsed(*polygons[i]))
                all.push_back(refs[i]);
    }
    std::vector<dtPolyRef> all;
};

} // namespace

void NavmeshStore::corners(const Vec3& at, float reach, float up, float down, std::vector<Vec3>& out) const
{
    if (!m_mesh)
        return;
    const dtQueryFilter filter;
    const float centre[3] = {at.x, at.y + (up - down) * 0.5f, at.z}, extents[3] = {reach, (up + down) * 0.5f, reach};
    Gathered found;
    m_query.queryPolygons(centre, extents, &filter, &found);
    struct Edge { Vec3 from, to; int next; };
    std::vector<Edge> edges;
    float round = 0.0f;                     // which way the edges go round what one walks on
    for (std::size_t i = 0; i < found.all.size(); ++i)
    {
        const dtMeshTile* tile = 0;
        const dtPoly* polygon = 0;
        if (round == 0.0f && dtStatusSucceed(m_mesh->getTileAndPolyByRef(found.all[i], &tile, &polygon)))
            for (int k = 0, before = polygon->vertCount - 1; k < polygon->vertCount; before = k++)
            {
                const float* const a = &tile->verts[polygon->verts[before] * 3], * const b = &tile->verts[polygon->verts[k] * 3];
                round += (a[0] - at.x) * (b[2] - at.z) - (b[0] - at.x) * (a[2] - at.z);
            }
        float ends[DT_VERTS_PER_POLYGON * 3 * 6];
        int count = 0;
        if (dtStatusFailed(m_query.getPolyWallSegments(found.all[i], &filter, ends, 0, &count, DT_VERTS_PER_POLYGON * 3)))
            continue;
        for (int k = 0; k < count; ++k)
        {
            const float* const e = ends + k * 6;
            const Edge edge = {{e[0], e[1], e[2]}, {e[3], e[4], e[5]}, -1};
            if (flat(edge.from, edge.to) > 0.02f)
                edges.push_back(edge);
        }
    }
    // One after the other along the walls: where one ends another begins.
    std::map<std::pair<int, int>, std::vector<int> > begins;
    const auto cell = [](const Vec3& v) { return std::make_pair(static_cast<int>(std::floor(v.x * 10.0f + 0.5f)), static_cast<int>(std::floor(v.z * 10.0f + 0.5f))); };
    for (std::size_t i = 0; i < edges.size(); ++i)
        begins[cell(edges[i].from)].push_back(static_cast<int>(i));
    for (std::size_t i = 0; i < edges.size(); ++i)
    {
        const std::map<std::pair<int, int>, std::vector<int> >::const_iterator it = begins.find(cell(edges[i].to));
        for (std::size_t k = 0; it != begins.end() && k < it->second.size() && edges[i].next < 0; ++k)
            if (it->second[k] != static_cast<int>(i) && std::fabs(edges[it->second[k]].from.y - edges[i].to.y) < 0.6f)
                edges[i].next = it->second[k];
    }
    // A corner of a house is often two or three short edges: from the long one before it to the long one after it. A wall that sticks
    // out turns the other way than the walls round a room.
    std::vector<Vec3> taken;
    for (std::size_t i = 0; i < edges.size(); ++i)
    {
        const Edge& before = edges[i];
        const float length = flat(before.from, before.to);
        if (length < 0.45f || before.next < 0)
            continue;
        const float ax = (before.to.x - before.from.x) / length, az = (before.to.z - before.from.z) / length;
        float walked = 0.0f;
        for (int next = before.next, hops = 0; next >= 0 && hops < 4 && walked < 0.8f; next = edges[next].next, ++hops)
        {
            const Edge& after = edges[next];
            const float metres = flat(after.from, after.to);
            if (metres < 0.45f)
            {
                walked += metres;
                continue;
            }
            const float bx = (after.to.x - after.from.x) / metres, bz = (after.to.z - after.from.z) / metres;
            const float turns = std::atan2(ax * bz - az * bx, ax * bx + az * bz);
            if ((round > 0.0f ? -turns : turns) > 0.7f)         // forty degrees and more
            {
                const Vec3 middle = {(before.to.x + after.from.x) * 0.5f, before.to.y, (before.to.z + after.from.z) * 0.5f};
                bool known = flat(middle, at) > reach;
                for (std::size_t k = 0; k < taken.size() && !known; ++k)
                    known = flat(taken[k], middle) < 0.5f;
                if (!known)
                {
                    const float one = std::min(0.5f, length), two = std::min(0.5f, metres);
                    const Vec3 here = {before.to.x - ax * one, before.to.y, before.to.z - az * one};
                    const Vec3 there = {after.from.x + bx * two, after.from.y, after.from.z + bz * two};
                    taken.push_back(middle);
                    out.push_back(here);
                    out.push_back(there);
                }
            }
            break;
        }
    }
}

std::vector<int> NavmeshStore::around(const Vec3& at, float reach, float up, float down) const
{
    std::vector<int> all;
    if (!m_mesh)
        return all;
    std::map<int, float> zones;
    Nearest nearest(*this, m_query, at, reach, up, down, -1, GroupZone, false, isUsed);
    nearest.zones = &zones;
    NavmeshSpot spot;
    nearest.look(spot);
    std::vector<std::pair<float, int> > sorted;
    for (std::map<int, float>::const_iterator it = zones.begin(); it != zones.end(); ++it)
        if (it->first >= 0)
            sorted.push_back(std::make_pair(it->second, it->first));
    std::sort(sorted.begin(), sorted.end());
    for (std::size_t i = 0; i < sorted.size(); ++i)
        all.push_back(sorted[i].second);
    return all;
}

bool NavmeshStore::findLeading(const Vec3& at, float reach, float up, float down, int to, int but, NavmeshSpot& out) const
{
    if (!m_mesh || to < 0 || to >= zones() || m_down.empty())
        return false;
    std::vector<char> leading(m_zones.size(), 0);
    leading[to] = 1;
    for (bool more = true; more;)
    {
        more = false;
        for (std::size_t i = 0; i < m_down.size(); ++i)
            if (leading[m_down[i].second] && !leading[m_down[i].first])
                leading[m_down[i].first] = more = true;
    }
    leading[to] = 0;
    if (but >= 0 && but < zones())
        leading[but] = 0;
    Nearest nearest(*this, m_query, at, reach, up, down, -1, GroupZone, false, isUsed);
    nearest.among = &leading;
    return nearest.look(out);
}

bool NavmeshStore::findFloor(const Vec3& at, float reach, float up, float down, NavmeshSpot& out) const
{
    if (!m_mesh)
        return false;
    return Nearest(*this, m_query, at, reach, up, down, -1, GroupZone, false, isFloor).look(out);
}

bool NavmeshStore::findWater(const Vec3& at, float reach, float up, float down, int coast, NavmeshSpot& out) const
{
    if (!m_mesh)
        return false;
    return Nearest(*this, m_query, at, reach, up, down, coast, GroupCoast, false, isWater).look(out);
}

// Those that have changed alone: each has eighteen squares looked at again.
void NavmeshStore::setJoins(const std::vector<NavmeshJoin>& joins)
{
    const Laid none = Laid();
    for (std::size_t i = 0; i < std::max(m_joins.size(), joins.size()); ++i)
    {
        if (i < m_joins.size() && i < joins.size() && isSame(m_joins[i], joins[i]))
            continue;
        for (int end = 0; end < 4; ++end)
        {
            const std::vector<NavmeshJoin>& all = end < 2 ? m_joins : joins;
            const int square = i < all.size() ? squareAt(end & 1 ? all[i].to : all[i].from) : -1;
            if (square >= 0)
                touch(square % m_grid.across, square / m_grid.across);
        }
        if (i < m_laid.size() && m_laid[i].ways)
        {
            m_old.push_back(squareAt(m_laid[i].from));
            m_old.push_back(squareAt(m_laid[i].to));
            m_laid[i] = none;
        }
    }
    m_joins = joins;
    m_laid.resize(joins.size(), none);
}

bool NavmeshTries::tried(int number, bool up, bool good, double time)
{
    const double kOut = 60.0, kLongest = 480.0;
    Way& way = m_ways[std::make_pair(number, up)];
    if (good)
    {
        const bool out = way.back > 0.0;
        way = Way();
        return out;
    }
    if (way.back > 0.0 || ++way.failed < m_most)
        return false;
    way.failed = 0;
    way.wait = std::min(kLongest, way.wait > 0.0 ? way.wait * 2.0 : kOut);
    way.back = time + way.wait;
    return true;
}

bool NavmeshTries::update(double time)
{
    bool some = false;
    for (std::map<std::pair<int, bool>, Way>::iterator it = m_ways.begin(); it != m_ways.end(); ++it)
        if (it->second.back > 0.0 && time >= it->second.back)
        {
            it->second.back = 0.0;
            some = true;
        }
    return some;
}

bool NavmeshTries::isOut(int number, bool up) const
{
    const std::map<std::pair<int, bool>, Way>::const_iterator it = m_ways.find(std::make_pair(number, up));
    return it != m_ways.end() && it->second.back > 0.0;
}

// The engine catches who touches a ladder from its foot up to a metre under it, and at its top from 1.2 m under it. It lets go
// of him 0.75 m from it, whatever is under his feet there.
NavmeshStore::Laid NavmeshStore::place(const NavmeshJoin& join) const
{
    const bool ladder = join.ladder >= 0;
    Laid laid = Laid();
    if (join.out)
        return laid;
    NavmeshSpot from, to;
    const bool stands = find(join.from, 0.8f, 0.6f, 1.0f, -1, from), swims = !stands && ladder && findWater(join.from, 0.8f, 0.6f, 1.0f, -1, from);
    if ((!stands && !swims) || !find(join.to, 0.8f, 0.6f, std::max(1.0f, join.fall), -1, to))
        return laid;
    laid.far = !areNeighbours(from.at, to.at);
    if (laid.far && join.crossing != CrossZipline)
        return Laid();
    laid.from = from.at;
    laid.to = to.at;
    laid.starts = from.polygon;
    laid.ends = to.polygon;
    laid.ways = join.bothWays && (!ladder || to.at.y > join.to.y - 1.1f) ? 2 : 1;
    return laid;
}

bool NavmeshStore::isFar(std::size_t join, NavmeshSpot& from, NavmeshSpot& to) const
{
    if (join >= m_laid.size() || !m_laid[join].ways || !m_laid[join].far)
        return false;
    from.polygon = m_laid[join].starts;
    from.at = m_laid[join].from;
    to.polygon = m_laid[join].ends;
    to.at = m_laid[join].to;
    return true;
}

void NavmeshStore::lay(int square)
{
    const int x = square % m_grid.across, z = square / m_grid.across;
    const dtMeshTile* const tile = m_mesh->getTileAt(x, z, 0);
    if (!tile || !tile->header)
        return;
    std::vector<Way> ways;
    int ending = 0;
    for (std::size_t i = 0; i < m_joins.size(); ++i)
    {
        if (!m_laid[i].ways || m_laid[i].far)
            continue;
        ending += squareAt(m_laid[i].to) == square;
        if (squareAt(m_laid[i].from) != square)
            continue;
        const Way way = {m_laid[i].from, m_laid[i].to, static_cast<unsigned char>(AreaJoin + m_joins[i].crossing),
                         m_laid[i].ways == 2, static_cast<unsigned int>(i)};
        ways.push_back(way);
    }
    const dtMeshHeader& header = *tile->header;
    bool same = header.offMeshConCount == static_cast<int>(ways.size())
        && header.maxLinkCount >= edgesOf(*tile) + (header.offMeshConCount * 2 + ending) * 2;
    for (std::size_t i = 0; same && i < ways.size(); ++i)
    {
        const dtOffMeshConnection& old = tile->offMeshCons[i];
        same = old.userId == ways[i].number && (old.flags != 0) == ways[i].bothWays && dtVdist(old.pos, &ways[i].from.x) < 1e-3f
            && dtVdist(old.pos + 3, &ways[i].to.x) < 1e-3f;
    }
    if (same)
        return;
    NavmeshTile out;
    ai::lay(*tile, ways, ending, out);
    put(x, z, out);
}

void NavmeshStore::layJoins()
{
    std::set<int> squares(m_old.begin(), m_old.end());
    m_old.clear();
    for (std::size_t i = 0; i < m_joins.size(); ++i)
    {
        bool touched = false;
        for (int end = 0; end < 2 && !touched; ++end)
        {
            const int square = squareAt(end ? m_joins[i].to : m_joins[i].from);
            touched = square >= 0 && std::binary_search(m_changed.begin(), m_changed.end(), static_cast<unsigned int>(square));
        }
        if (!touched)
            continue;
        const Laid old = m_laid[i];
        m_laid[i] = place(m_joins[i]);
        if (old.ways)
        {
            squares.insert(squareAt(old.from));
            squares.insert(squareAt(old.to));
        }
        if (m_laid[i].ways)
        {
            squares.insert(squareAt(m_laid[i].from));
            squares.insert(squareAt(m_laid[i].to));
        }
    }
    for (std::set<int>::const_iterator it = squares.begin(); it != squares.end(); ++it)
        if (*it >= 0)
            lay(*it);
}

int NavmeshStore::polygons() const
{
    int count = 0;
    for (int i = 0; m_mesh && i < m_mesh->getMaxTiles(); ++i)
    {
        const dtMeshTile* const tile = const_cast<const dtNavMesh*>(m_mesh)->getTile(i);
        count += tile && tile->header ? tile->header->polyCount : 0;
    }
    return count;
}

void NavmeshStore::findRooms(int square)
{
    Square& here = m_squares[square];
    here.rooms.clear();
    here.roomOf.clear();
    const dtMeshTile* const tile = tileAt(square);
    if (!tile || !tile->header)
        return;
    const unsigned int own = m_mesh->decodePolyIdTile(m_mesh->getPolyRefBase(tile));
    const int count = tile->header->polyCount;
    here.roomOf.assign(count, kNowhere);
    std::vector<int> open;
    for (int i = 0; i < count; ++i)
    {
        const bool wet = isSwum(tile->polys[i]);
        if (here.roomOf[i] != kNowhere || (!wet && !isUsed(tile->polys[i])))
            continue;
        if (here.rooms.size() > 0xFFF)
            return;                                     // and twelve for itself
        const unsigned short number = static_cast<unsigned short>(here.rooms.size());
        NavmeshRoom room;
        room.area = room.pace = 0.0f;
        room.zone = room.floor = room.coast = -1;
        room.wet = wet;
        room.middle.x = room.middle.y = room.middle.z = 0.0f;
        open.assign(1, i);
        here.roomOf[i] = number;
        while (!open.empty())
        {
            const dtPoly& polygon = tile->polys[open.back()];
            open.pop_back();
            Vec3 middle;
            const float area = areaOf(*tile, polygon, middle);
            room.area += area;
            room.pace += area * (wet ? kSwum : polygon.getArea() == AreaCrouch ? 2.0f : 1.0f) * navmeshPrice(polygon.flags);
            room.middle.x += middle.x * area;
            room.middle.y += middle.y * area;
            room.middle.z += middle.z * area;
            for (unsigned int link = polygon.firstLink; link != DT_NULL_LINK; link = tile->links[link].next)
            {
                const dtPolyRef to = tile->links[link].ref;
                const unsigned int next = m_mesh->decodePolyIdPoly(to);
                if (!to || m_mesh->decodePolyIdTile(to) != own || here.roomOf[next] != kNowhere
                    || !(wet ? isSwum(tile->polys[next]) : isUsed(tile->polys[next])))
                    continue;
                here.roomOf[next] = number;
                open.push_back(static_cast<int>(next));
            }
        }
        const float area = std::max(room.area, 1e-6f);
        room.pace = std::max(1.0f, room.pace / area);
        room.middle.x /= area;
        room.middle.y /= area;
        room.middle.z /= area;
        here.rooms.push_back(room);
    }
}

void NavmeshStore::findDoors(int square)
{
    Square& here = m_squares[square];
    for (std::size_t i = 0; i < here.rooms.size(); ++i)
        here.rooms[i].doors.clear();
    const dtMeshTile* const tile = tileAt(square);
    if (!tile || !tile->header)
        return;
    // The widest edge between two rooms is their door. Within the square only land and water have one.
    std::map<std::pair<unsigned int, unsigned int>, float> widths;
    for (int i = 0; i < tile->header->polyCount; ++i)
    {
        const dtPoly& polygon = tile->polys[i];
        const unsigned int from = here.roomOf[i];
        if (from == kNowhere)
            continue;
        for (unsigned int link = polygon.firstLink; link != DT_NULL_LINK; link = tile->links[link].next)
        {
            const dtLink& way = tile->links[link];
            const unsigned int to = way.ref && way.edge != 0xFF ? roomOf(way.ref) : kNoRoom;
            if (to == kNoRoom || to == (static_cast<unsigned int>(square) << 12 | from))
                continue;
            const float* const a = &tile->verts[polygon.verts[way.edge] * 3];
            const float* const b = &tile->verts[polygon.verts[(way.edge + 1) % polygon.vertCount] * 3];
            const float low = way.side == 0xFF ? 0.0f : way.bmin / 255.0f, high = way.side == 0xFF ? 1.0f : way.bmax / 255.0f;
            const float middle = (low + high) * 0.5f;
            const float width = std::sqrt((b[0] - a[0]) * (b[0] - a[0]) + (b[2] - a[2]) * (b[2] - a[2])) * (high - low);
            const Vec3 at = {a[0] + (b[0] - a[0]) * middle, a[1] + (b[1] - a[1]) * middle, a[2] + (b[2] - a[2]) * middle};
            const std::pair<std::map<std::pair<unsigned int, unsigned int>, float>::iterator, bool> known =
                widths.insert(std::make_pair(std::make_pair(from, to), width));
            std::vector<NavmeshRoom::Door>& doors = here.rooms[from].doors;
            if (known.second)
            {
                const NavmeshRoom::Door door = {to, at, at, 0.0f, room(to)->wet, false, false};
                doors.push_back(door);
            }
            else if (width > known.first->second)
            {
                known.first->second = width;
                for (std::size_t j = 0; j < doors.size(); ++j)
                    if (doors[j].room == to)
                        doors[j].at = doors[j].to = at;
            }
        }
    }
    // The ways added over what cannot be walked. Detour keeps one with the square it starts from.
    const int x = square % m_grid.across, z = square / m_grid.across;
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx)
        {
            const dtMeshTile* const other = m_mesh->getTileAt(x + dx, z + dz, 0);
            for (int i = 0; other && other->header && i < other->header->offMeshConCount; ++i)
            {
                const dtOffMeshConnection& join = other->offMeshCons[i];
                const dtPoly& polygon = other->polys[join.poly];
                unsigned int rooms[2] = {kNoRoom, kNoRoom};
                for (unsigned int link = polygon.firstLink; link != DT_NULL_LINK; link = other->links[link].next)
                    if (other->links[link].edge < 2)
                        rooms[other->links[link].edge] = roomOf(other->links[link].ref);
                for (int end = 0; end < (join.flags & DT_OFFMESH_CON_BIDIR ? 2 : 1); ++end)
                {
                    if (rooms[0] == kNoRoom || rooms[1] == kNoRoom || rooms[0] == rooms[1]
                        || rooms[end] >> 12 != static_cast<unsigned int>(square))
                        continue;
                    const float *const at = &other->verts[polygon.verts[end] * 3], *const out = &other->verts[polygon.verts[1 - end] * 3];
                    NavmeshRoom::Door door = {rooms[1 - end], {at[0], at[1], at[2]}, {out[0], out[1], out[2]}, 0.0f, room(rooms[1 - end])->wet,
                                              false, false};
                    door.cost = crossingCost(polygon.getArea() - AreaJoin, door.at, door.to);
                    here.rooms[rooms[end] & 0xFFF].doors.push_back(door);
                }
            }
        }
    for (std::size_t i = 0; i < m_laid.size(); ++i)
    {
        const Laid& one = m_laid[i];
        const unsigned int from = one.ways && one.far ? roomOf(one.starts) : kNoRoom;       // it may start on the very edge of its square
        const unsigned int to = from == kNoRoom ? kNoRoom : roomOf(one.ends);
        if (to == kNoRoom || from == to || from >> 12 != static_cast<unsigned int>(square))
            continue;
        NavmeshRoom::Door door = {to, one.from, one.to, 0.0f, room(to)->wet, false, false, static_cast<short>(i)};
        door.cost = crossingCost(m_joins[i].crossing, door.at, door.to);
        here.rooms[from & 0xFFF].doors.push_back(door);
    }
}

void NavmeshStore::findWaysBack(int square)
{
    Square& here = m_squares[square];
    for (std::size_t i = 0; i < here.rooms.size(); ++i)
        for (std::size_t j = 0; j < here.rooms[i].doors.size(); ++j)
        {
            NavmeshRoom::Door& door = here.rooms[i].doors[j];
            const std::vector<NavmeshRoom::Door>& others = room(door.room)->doors;
            door.back = door.walkedBack = false;
            for (std::size_t k = 0; k < others.size(); ++k)
                if (others[k].room == (static_cast<unsigned int>(square) << 12 | i))
                {
                    door.back = true;
                    door.walkedBack = door.walkedBack || others[k].cost == 0.0f;
                }
        }
}

// Whether these squares join what they joined before, room by room. The groups of the whole level then stay what they were: a
// car parked in the middle of a square parts nothing.
bool NavmeshStore::isAsBefore(const std::vector<unsigned int>& squares, const std::vector<std::vector<NavmeshRoom> >& before)
{
    for (std::size_t i = 0; i < squares.size(); ++i)
    {
        const std::vector<NavmeshRoom>& rooms = m_squares[squares[i]].rooms;
        if (rooms.size() != before[i].size())
            return false;
        for (std::size_t j = 0; j < rooms.size(); ++j)
        {
            const NavmeshRoom &now = rooms[j], &old = before[i][j];
            if (now.wet != old.wet || now.doors.size() != old.doors.size() || std::fabs(now.middle.y - old.middle.y) > 1.0f)
                return false;
            for (std::size_t k = 0; k < now.doors.size(); ++k)
            {
                const NavmeshRoom::Door& door = now.doors[k];
                bool known = false;
                for (std::size_t l = 0; l < old.doors.size() && !known; ++l)
                    known = old.doors[l].room == door.room && (old.doors[l].cost == 0.0f) == (door.cost == 0.0f)
                        && old.doors[l].back == door.back && old.doors[l].walkedBack == door.walkedBack;
                if (!known)
                    return false;
            }
        }
    }
    for (std::size_t i = 0; i < squares.size(); ++i)
        for (std::size_t j = 0; j < before[i].size(); ++j)
        {
            NavmeshRoom& room = m_squares[squares[i]].rooms[j];
            room.zone = before[i][j].zone;
            room.floor = before[i][j].floor;
            room.coast = before[i][j].coast;
        }
    return true;
}

void NavmeshStore::join()
{
    if (!m_mesh)
        return;
    for (int pass = 0; pass < 2; ++pass)                // laying a way touches more squares
    {
        std::sort(m_changed.begin(), m_changed.end());
        m_changed.erase(std::unique(m_changed.begin(), m_changed.end()), m_changed.end());
        if (!pass)
            layJoins();
    }
    // A room renumbered is a door renumbered next to it.
    std::vector<unsigned int> around = m_changed;
    for (std::size_t i = 0; i < m_changed.size(); ++i)
    {
        const int x = static_cast<int>(m_changed[i]) % m_grid.across, z = static_cast<int>(m_changed[i]) / m_grid.across;
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx)
                if (x + dx >= 0 && z + dz >= 0 && x + dx < m_grid.across && z + dz < m_grid.along)
                    around.push_back(static_cast<unsigned int>((z + dz) * m_grid.across + x + dx));
    }
    around.insert(around.end(), m_farFrom.begin(), m_farFrom.end());           // those that go take their doors with them
    m_farFrom.clear();
    for (std::size_t i = 0; i < m_laid.size(); ++i)
    {
        Laid& one = m_laid[i];
        if (!one.ways || !one.far)
            continue;
        // Every polygon of a square has a new number once that has been laid again, and where it ends the rooms may have too.
        NavmeshSpot from, to;
        if (!find(one.from, 0.3f, 0.4f, 0.4f, -1, from) || !find(one.to, 0.3f, 0.4f, 0.4f, -1, to))
        {
            one.ways = 0;
            continue;
        }
        one.starts = from.polygon;
        one.ends = to.polygon;
        const dtMeshTile* tile = 0;
        const dtPoly* polygon = 0;
        if (!dtStatusFailed(m_mesh->getTileAndPolyByRef(one.starts, &tile, &polygon)))
            m_farFrom.push_back(static_cast<unsigned int>(tile->header->y * m_grid.across + tile->header->x));
    }
    around.insert(around.end(), m_farFrom.begin(), m_farFrom.end());
    std::sort(around.begin(), around.end());
    around.erase(std::unique(around.begin(), around.end()), around.end());
    std::vector<std::vector<NavmeshRoom> > before(around.size());
    for (std::size_t i = 0; i < around.size(); ++i)
        before[i] = m_squares[around[i]].rooms;
    for (std::size_t i = 0; i < m_changed.size(); ++i)
        findRooms(static_cast<int>(m_changed[i]));
    for (std::size_t i = 0; i < around.size(); ++i)
        findDoors(static_cast<int>(around[i]));
    for (std::size_t i = 0; i < around.size(); ++i)
        findWaysBack(static_cast<int>(around[i]));
    m_changed.clear();
    if (m_zones.empty() || !isAsBefore(around, before))
        findGroups();
}

void NavmeshStore::findGroups()
{
    m_zones = findGroups(GroupZone);
    bool wet = false, climbs = false;               // without either a floor, a zone and a coast are one
    for (std::size_t i = 0; i < m_squares.size(); ++i)
        for (std::size_t j = 0; j < m_squares[i].rooms.size(); ++j)
        {
            NavmeshRoom& room = m_squares[i].rooms[j];
            room.floor = room.coast = room.zone;
            wet = wet || room.wet;
        }
    for (std::size_t i = 0; i < m_laid.size() && !climbs; ++i)
        climbs = m_laid[i].ways != 0;
    if (climbs)
        findGroups(GroupFloor);
    if (wet)
        findGroups(GroupCoast);
    m_coasts.assign(m_zones.size(), 0);
    m_down.clear();
    for (std::size_t i = 0; i < m_squares.size(); ++i)
        for (std::size_t j = 0; j < m_squares[i].rooms.size(); ++j)
        {
            const NavmeshRoom& here = m_squares[i].rooms[j];
            if (here.zone < 0)
                continue;
            m_coasts[here.zone] = here.coast;
            for (std::size_t k = 0; k < here.doors.size(); ++k)
            {
                const int to = room(here.doors[k].room)->zone;
                if (to >= 0 && to != here.zone)
                    m_down.push_back(std::make_pair(here.zone, to));
            }
        }
    std::sort(m_down.begin(), m_down.end());
    m_down.erase(std::unique(m_down.begin(), m_down.end()), m_down.end());
}

// Numbers the groups of rooms joined both ways, the widest first, and gives their areas.
std::vector<float> NavmeshStore::findGroups(NavmeshGroup kind)
{
    int NavmeshRoom::* const group = kind == GroupFloor ? &NavmeshRoom::floor : kind == GroupCoast ? &NavmeshRoom::coast : &NavmeshRoom::zone;
    const bool onFoot = kind == GroupFloor, swims = kind == GroupCoast;
    for (std::size_t i = 0; i < m_squares.size(); ++i)
        for (std::size_t j = 0; j < m_squares[i].rooms.size(); ++j)
            m_squares[i].rooms[j].*group = -1;
    std::vector<std::pair<float, int> > sizes;
    std::vector<unsigned int> open;
    for (std::size_t i = 0; i < m_squares.size(); ++i)
        for (std::size_t j = 0; j < m_squares[i].rooms.size(); ++j)
        {
            if (m_squares[i].rooms[j].*group >= 0 || (m_squares[i].rooms[j].wet && !swims))
                continue;
            const int zone = static_cast<int>(sizes.size());
            float area = 0.0f;
            open.assign(1, static_cast<unsigned int>(i << 12 | j));
            m_squares[i].rooms[j].*group = zone;
            while (!open.empty())
            {
                const unsigned int number = open.back();
                open.pop_back();
                const NavmeshRoom& here = m_squares[number >> 12].rooms[number & 0xFFF];
                area += here.area;
                for (std::size_t k = 0; k < here.doors.size(); ++k)
                {
                    const NavmeshRoom::Door& door = here.doors[k];
                    if (!(onFoot ? door.walkedBack && door.cost == 0.0f : door.back) || (door.wet && !swims))
                        continue;
                    NavmeshRoom& next = m_squares[door.room >> 12].rooms[door.room & 0xFFF];
                    if (next.*group >= 0)
                        continue;
                    next.*group = zone;
                    open.push_back(door.room);
                }
            }
            sizes.push_back(std::make_pair(-area, zone));
        }
    std::sort(sizes.begin(), sizes.end());
    std::vector<int> rank(sizes.size());
    std::vector<float> areas(sizes.size());
    for (std::size_t i = 0; i < sizes.size(); ++i)
    {
        rank[sizes[i].second] = static_cast<int>(i);
        areas[i] = -sizes[i].first;
    }
    for (std::size_t i = 0; i < m_squares.size(); ++i)
        for (std::size_t j = 0; j < m_squares[i].rooms.size(); ++j)
            if (m_squares[i].rooms[j].*group >= 0)
                m_squares[i].rooms[j].*group = rank[m_squares[i].rooms[j].*group];
    return areas;
}

unsigned int NavmeshStore::roomOf(dtPolyRef polygon) const
{
    const dtMeshTile* tile = 0;
    const dtPoly* poly = 0;
    if (!m_mesh || !polygon || dtStatusFailed(m_mesh->getTileAndPolyByRef(polygon, &tile, &poly)))
        return kNoRoom;
    const unsigned int square = static_cast<unsigned int>(tile->header->y * m_grid.across + tile->header->x);
    const unsigned int rank = static_cast<unsigned int>(poly - tile->polys);
    const std::vector<unsigned short>& rooms = m_squares[square].roomOf;
    return rank >= rooms.size() || rooms[rank] == kNowhere ? kNoRoom : square << 12 | rooms[rank];
}

const NavmeshRoom* NavmeshStore::room(unsigned int number) const
{
    const std::size_t square = number >> 12;
    return number == kNoRoom || square >= m_squares.size() || (number & 0xFFF) >= m_squares[square].rooms.size()
               ? 0 : &m_squares[square].rooms[number & 0xFFF];
}

int NavmeshStore::zoneOf(dtPolyRef polygon) const
{
    const NavmeshRoom* const here = room(roomOf(polygon));
    return here ? here->zone : -1;
}

int NavmeshStore::floorOf(dtPolyRef polygon) const
{
    const NavmeshRoom* const here = room(roomOf(polygon));
    return here ? here->floor : -1;
}

int NavmeshStore::coastOf(dtPolyRef polygon) const
{
    const NavmeshRoom* const here = room(roomOf(polygon));
    return here ? here->coast : -1;
}

std::vector<int> NavmeshStore::beyond(int zone) const
{
    std::vector<int> all(1, zone);
    for (std::size_t i = 0; i < all.size(); ++i)
        for (std::vector<std::pair<int, int> >::const_iterator it = std::lower_bound(m_down.begin(), m_down.end(), std::make_pair(all[i], -1));
             it != m_down.end() && it->first == all[i]; ++it)
            if (std::find(all.begin(), all.end(), it->second) == all.end())
                all.push_back(it->second);
    all.erase(all.begin());
    return all;
}

bool NavmeshStore::leads(int zone, int to) const
{
    if (zone < 0 || to < 0 || zone == to)
        return zone >= 0 && zone == to;
    const std::vector<int> all = beyond(zone);
    return std::find(all.begin(), all.end(), to) != all.end();
}

void NavmeshStore::spread(std::vector<char>& marked) const
{
    marked.resize(m_zones.size(), 0);
    if (m_zones.empty())
        return;
    const int most = *std::max_element(m_coasts.begin(), m_coasts.end());
    for (bool more = true; more;)
    {
        more = false;
        std::vector<char> shores(most + 1, 0);
        for (std::size_t i = 0; i < marked.size(); ++i)
            shores[m_coasts[i]] |= marked[i];
        for (std::size_t i = 0; i < marked.size(); ++i)
            if (!marked[i] && shores[m_coasts[i]])
                marked[i] = more = true;
        for (std::size_t i = 0; i < m_down.size(); ++i)
            if (marked[m_down[i].second] && !marked[m_down[i].first])
                marked[m_down[i].first] = more = true;
    }
}

float NavmeshStore::areaOfZone(int zone) const
{
    return zone < 0 || zone >= static_cast<int>(m_zones.size()) ? 0.0f : m_zones[zone];
}

} // namespace ai
} // namespace hfe
} // namespace dice
