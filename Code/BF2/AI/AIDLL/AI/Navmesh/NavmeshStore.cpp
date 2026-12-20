// [CHOSEN, not recovered] docs/navmesh.md.

#include "NavmeshStore.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <set>

#include "../../../../External/recastnavigation/Detour/Include/DetourAlloc.h"
#include "../../../../External/recastnavigation/Detour/Include/DetourCommon.h"
#include "NavmeshScene.h"

namespace dice {
namespace hfe {
namespace ai {

namespace {

const unsigned short kNowhere = 0xFFFF;

// What a room is made of: a place the bots use, within the combat area.
bool isUsed(const dtPoly& polygon)
{
    return polygon.getType() == DT_POLYTYPE_GROUND && (polygon.flags & FlagOpen) && !(polygon.flags & FlagOutside)
        && (polygon.getArea() == AreaStand || polygon.getArea() == AreaCrouch || polygon.getArea() == AreaBrink);
}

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

// Goes through the polygons of a box for the nearest place in use, or the nearest one to swim in.
class Nearest : public dtPolyQuery
{
public:
    Nearest(const NavmeshStore& store, const dtNavMeshQuery& query, const Vec3& at, float reach, float up, float down, int number,
            NavmeshGroup group, bool sure, bool inWater = false)
        : m_store(store), m_query(query), m_at(at), m_reach(reach), m_up(up), m_down(down), m_number(number), m_group(group),
          m_sure(sure), m_inWater(inWater), m_cost(1e9f)
    {
        best.polygon = 0;
        best.at = at;
    }
    NavmeshSpot best;

    virtual void process(const dtMeshTile*, dtPoly** polygons, dtPolyRef* refs, int count)
    {
        for (int i = 0; i < count; ++i)
        {
            Vec3 on;
            bool over = false;
            if (!(m_inWater ? isWater(*polygons[i]) : isUsed(*polygons[i])) || (m_sure && polygons[i]->getArea() == AreaBrink)
                || (m_number >= 0 && numberOf(refs[i]) != m_number)
                || dtStatusFailed(m_query.closestPointOnPoly(refs[i], &m_at.x, &on.x, &over)))
                continue;
            const float x = on.x - m_at.x, z = on.z - m_at.z, rise = on.y - m_at.y;
            const float aside = over ? 0.0f : std::sqrt(x * x + z * z), cost = aside + std::fabs(rise) * 0.5f;
            if (aside > m_reach || rise > m_up || rise < -m_down || cost >= m_cost)
                continue;
            m_cost = cost;
            best.polygon = refs[i];
            best.at = on;
        }
    }

private:
    Nearest& operator=(const Nearest&);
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
    const bool m_sure, m_inWater;
    float m_cost;
};

// ---- the ways over what cannot be walked, put into the bytes of a square

struct Way
{
    Vec3 from, to;
    unsigned char area;
    bool bothWays;
    unsigned int number;                // of the join
};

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
    return crossing == CrossLadder ? 15.0f + 4.0f * std::fabs(y) : crossing == CrossWalk ? metres : 4.0f + metres;
}

NavmeshStore::NavmeshStore() : m_mesh(0), m_tiles(0) {}

NavmeshStore::~NavmeshStore() { close(); }

void NavmeshStore::close()
{
    dtFreeNavMesh(m_mesh);
    m_mesh = 0;
    m_tiles = 0;
    m_squares.clear();
    m_changed.clear();
    m_joins.clear();
    m_laid.clear();
    m_old.clear();
    m_zones.clear();
}

bool NavmeshStore::open(const NavmeshGrid& grid, float)
{
    close();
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
    unsigned char* const data = tile.empty() ? 0 : static_cast<unsigned char*>(dtAlloc(tile.size(), DT_ALLOC_PERM));
    if (!data && !tile.empty())
        return false;                                   // the old one stays
    touch(x, z);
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
    const dtQueryFilter all;
    const float centre[3] = {at.x, at.y + (up - down) * 0.5f, at.z}, extents[3] = {reach, (up + down) * 0.5f, reach};
    Nearest nearest(*this, m_query, at, reach, up, down, number, group, sure);
    m_query.queryPolygons(centre, extents, &all, &nearest);
    if (!nearest.best.polygon)
        return false;
    out = nearest.best;
    return true;
}

bool NavmeshStore::findWater(const Vec3& at, float reach, float up, float down, int coast, NavmeshSpot& out) const
{
    if (!m_mesh)
        return false;
    const dtQueryFilter all;
    const float centre[3] = {at.x, at.y + (up - down) * 0.5f, at.z}, extents[3] = {reach, (up + down) * 0.5f, reach};
    Nearest nearest(*this, m_query, at, reach, up, down, coast, GroupCoast, false, true);
    m_query.queryPolygons(centre, extents, &all, &nearest);
    if (!nearest.best.polygon)
        return false;
    out = nearest.best;
    return true;
}

void NavmeshStore::setJoins(const std::vector<NavmeshJoin>& joins)
{
    for (int pass = 0; pass < 2; ++pass)                // those that go, then those that come
    {
        for (std::size_t i = 0; i < m_joins.size(); ++i)
            for (int end = 0; end < 2; ++end)
            {
                const int square = squareAt(end ? m_joins[i].to : m_joins[i].from);
                if (square >= 0)
                    touch(square % m_grid.across, square / m_grid.across);
            }
        if (!pass)
            m_joins = joins;
    }
    for (std::size_t i = 0; i < m_laid.size(); ++i)
        if (m_laid[i].ways)
        {
            m_old.push_back(squareAt(m_laid[i].from));
            m_old.push_back(squareAt(m_laid[i].to));
        }
    const Laid none = Laid();
    m_laid.assign(m_joins.size(), none);
}

bool NavmeshLadderTries::tried(int ladder, bool up, bool good, double time)
{
    const int kMost = 4;
    const double kOut = 60.0, kLongest = 480.0;
    Way& way = m_ways[std::make_pair(ladder, up)];
    if (good)
    {
        const bool out = way.back > 0.0;
        way = Way();
        return out;
    }
    if (way.back > 0.0 || ++way.failed < kMost)
        return false;
    way.failed = 0;
    way.wait = std::min(kLongest, way.wait > 0.0 ? way.wait * 2.0 : kOut);
    way.back = time + way.wait;
    return true;
}

bool NavmeshLadderTries::update(double time)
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

bool NavmeshLadderTries::isOut(int ladder, bool up) const
{
    const std::map<std::pair<int, bool>, Way>::const_iterator it = m_ways.find(std::make_pair(ladder, up));
    return it != m_ways.end() && it->second.back > 0.0;
}

// The engine catches who touches a ladder from its foot up to a metre under it, and at its top from 1.2 m under it. It lets go
// of him 0.75 m from it, whatever is under his feet there.
NavmeshStore::Laid NavmeshStore::place(const NavmeshJoin& join) const
{
    const bool ladder = join.ladder >= 0;
    Laid laid = Laid();
    NavmeshSpot from, to;
    const bool stands = find(join.from, 0.8f, 0.6f, 1.0f, -1, from), swims = !stands && ladder && findWater(join.from, 0.8f, 0.6f, 1.0f, -1, from);
    if ((!stands && !swims) || !find(join.to, 0.8f, 0.6f, std::max(1.0f, join.fall), -1, to) || !areNeighbours(from.at, to.at))
        return laid;
    laid.from = from.at;
    laid.to = to.at;
    laid.ways = join.bothWays && (!ladder || to.at.y > join.to.y - 1.1f) ? 2 : 1;
    return laid;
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
        if (!m_laid[i].ways)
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
            room.pace += area * (wet ? kSwum : polygon.getArea() == AreaCrouch ? 2.0f : 1.0f);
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

float NavmeshStore::areaOfZone(int zone) const
{
    return zone < 0 || zone >= static_cast<int>(m_zones.size()) ? 0.0f : m_zones[zone];
}

} // namespace ai
} // namespace hfe
} // namespace dice
