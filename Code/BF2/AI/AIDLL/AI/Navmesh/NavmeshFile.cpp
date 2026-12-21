// [CHOSEN, not recovered] docs/navmesh.md.

#include "NavmeshFile.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "../../../../External/recastnavigation/Detour/Include/DetourCommon.h"
#include "../../../../External/recastnavigation/Detour/Include/DetourNavMesh.h"
#include "NavmeshBytes.h"

namespace dice {
namespace hfe {
namespace ai {

namespace {

const unsigned int kMagic = 0x32464E42u;        // BNF2
const float kFarthest = 1e5f;                   // metres from the middle of a level
const int kMostPolygons = 1 << 13, kMostParts = 1 << 15;        // of a square. The fullest of the game's levels has 302
const double kMostLooks = 3e8;                  // for a mesh to be put together: theirs take up to three million

bool isWithin(float value, float low, float high) { return value >= low && value <= high; }        // not for what is no number

// Where the parts of a square lie in its bytes, as dtNavMesh::addTile takes them.
struct Parts
{
    const float* points;
    const dtPoly* polygons;
    const dtPolyDetail* details;
    const float* detailPoints;
    const unsigned char* triangles;
    const dtBVNode* nodes;

    bool find(const NavmeshTile& tile, const dtMeshHeader& header)
    {
        const struct { int count; std::size_t each; } parts[] = {
            {header.vertCount, sizeof(float) * 3}, {header.polyCount, sizeof(dtPoly)}, {header.maxLinkCount, sizeof(dtLink)},
            {header.detailMeshCount, sizeof(dtPolyDetail)}, {header.detailVertCount, sizeof(float) * 3}, {header.detailTriCount, 4},
            {header.bvNodeCount, sizeof(dtBVNode)}};
        const unsigned char* starts[sizeof(parts) / sizeof(parts[0])];
        std::size_t size = dtAlign4(static_cast<int>(sizeof(dtMeshHeader)));
        for (std::size_t i = 0; i < sizeof(parts) / sizeof(parts[0]); ++i)
        {
            if (parts[i].count < 0 || parts[i].count > kMostParts)
                return false;
            starts[i] = &tile[0] + std::min(size, tile.size());
            size += (parts[i].count * parts[i].each + 3) / 4 * 4;
        }
        points = reinterpret_cast<const float*>(starts[0]);
        polygons = reinterpret_cast<const dtPoly*>(starts[1]);
        details = reinterpret_cast<const dtPolyDetail*>(starts[3]);
        detailPoints = reinterpret_cast<const float*>(starts[4]);
        triangles = starts[5];
        nodes = reinterpret_cast<const dtBVNode*>(starts[6]);
        return size == tile.size();
    }
};

bool isSoundPolygon(const Parts& parts, const dtMeshHeader& header, int rank)
{
    const dtPoly& polygon = parts.polygons[rank];
    if (polygon.getType() != DT_POLYTYPE_GROUND || polygon.vertCount < 3 || polygon.vertCount > DT_VERTS_PER_POLYGON)
        return false;
    for (int i = 0; i < polygon.vertCount; ++i)
    {
        const int next = polygon.neis[i];           // the one beyond that edge, or the side of the square it lies on
        if (polygon.verts[i] >= header.vertCount || (next & DT_EXT_LINK ? (next & ~(DT_EXT_LINK | 6)) != 0 : next > header.polyCount))
            return false;
    }
    const dtPolyDetail& detail = parts.details[rank];
    if (!detail.triCount || detail.vertBase > static_cast<unsigned int>(header.detailVertCount)
        || detail.vertCount > header.detailVertCount - detail.vertBase || detail.triBase > static_cast<unsigned int>(header.detailTriCount)
        || detail.triCount > header.detailTriCount - detail.triBase)
        return false;
    bool bounded = false;                           // Detour looks for the nearest edge among those it is bounded by
    for (int i = 0; i < detail.triCount; ++i)
    {
        const unsigned char* const corners = parts.triangles + (detail.triBase + i) * 4;
        for (int j = 0; j < 3; ++j)
            if (corners[j] >= polygon.vertCount + detail.vertCount)
                return false;
        bounded = bounded || (corners[3] & 0x15);
    }
    return bounded;
}

} // namespace

bool isSound(const NavmeshTile& tile, const NavmeshGrid& grid, int x, int z)
{
    dtMeshHeader header;
    Parts parts;
    if (tile.size() < sizeof(header))
        return false;
    std::memcpy(&header, &tile[0], sizeof(header));
    // No ways over what cannot be walked: those are laid when the level loads.
    if (header.magic != DT_NAVMESH_MAGIC || header.version != DT_NAVMESH_VERSION || header.x != x || header.y != z || header.layer
        || !parts.find(tile, header) || header.polyCount < 1 || header.polyCount > kMostPolygons || header.vertCount < 3 || header.maxLinkCount < 1
        || header.detailMeshCount != header.polyCount || header.offMeshBase != header.polyCount || header.offMeshConCount)
        return false;
    const float low[3] = {grid.originX + x * grid.size, -kFarthest, grid.originZ + z * grid.size}, high[3] = {low[0] + grid.size, kFarthest, low[2] + grid.size};
    if (!isWithin(header.walkableHeight, 0.0f, 100.0f) || !isWithin(header.walkableRadius, 0.0f, 100.0f)
        || !isWithin(header.walkableClimb, 0.0f, 100.0f) || !isWithin(header.bvQuantFactor, 0.01f, 1000.0f))
        return false;
    for (int i = 0; i < 3; ++i)
        if (!isWithin(header.bmin[i], low[i] - 1.0f, high[i]) || !isWithin(header.bmax[i], header.bmin[i], high[i] + 1.0f)
            || (header.bmax[i] - header.bmin[i]) * header.bvQuantFactor > 65000.0f)
            return false;
    for (int i = 0; i < header.vertCount + header.detailVertCount; ++i)
    {
        const float* const at = i < header.vertCount ? parts.points + i * 3 : parts.detailPoints + (i - header.vertCount) * 3;
        for (int j = 0; j < 3; ++j)
            if (!isWithin(at[j], low[j] - 1.0f, high[j] + 1.0f))
                return false;
    }
    for (int i = 0; i < header.polyCount; ++i)
        if (!isSoundPolygon(parts, header, i))
            return false;
    // Those that bound others say how many to leap over, below zero.
    for (int i = 0; i < header.bvNodeCount; ++i)
        if (parts.nodes[i].i >= 0 ? parts.nodes[i].i >= header.polyCount : parts.nodes[i].i < i - header.bvNodeCount)
            return false;
    return true;
}

// Detour looks for what meets an edge on a side of a square among all the polygons beyond it: with many of both the game would
// not get any further for hours.
bool isSoonTogether(const NavmeshPiece& piece)
{
    static const int kX[4] = {1, 0, -1, 0}, kZ[4] = {0, 1, 0, -1};
    double looks = 0.0;
    for (int i = 0; i < piece.grid.count(); ++i)
    {
        dtMeshHeader header;
        Parts parts;
        if (piece.tiles[i].empty())
            continue;
        std::memcpy(&header, &piece.tiles[i][0], sizeof(header));
        if (!parts.find(piece.tiles[i], header))
            return false;
        int edges[4] = {0, 0, 0, 0};
        for (int j = 0; j < header.polyCount; ++j)
            for (int k = 0; k < parts.polygons[j].vertCount; ++k)
                if (parts.polygons[j].neis[k] & DT_EXT_LINK)
                    ++edges[(parts.polygons[j].neis[k] & 6) / 2];
        for (int side = 0; side < 4; ++side)
        {
            const int x = i % piece.grid.across + kX[side], z = i / piece.grid.across + kZ[side];
            if (x < 0 || z < 0 || x >= piece.grid.across || z >= piece.grid.along || piece.tiles[z * piece.grid.across + x].empty())
                continue;
            std::memcpy(&header, &piece.tiles[z * piece.grid.across + x][0], sizeof(header));
            looks += static_cast<double>(edges[side]) * header.polyCount;
        }
    }
    return looks <= kMostLooks;
}

unsigned long long navmeshHash(const void* data, std::size_t size, unsigned long long seed)
{
    const unsigned long long prime = 0x9E3779B97F4A7C15ull;
    const unsigned char* at = static_cast<const unsigned char*>(data);
    unsigned long long hash = seed ^ (size * prime);
    for (; size >= 8; size -= 8, at += 8)
    {
        unsigned long long word;
        std::memcpy(&word, at, 8);
        hash = (hash ^ word) * prime;
        hash ^= hash >> 32;
    }
    unsigned long long last = 0;
    std::memcpy(&last, at, size);
    hash = (hash ^ last) * prime;
    return hash ^ (hash >> 29);
}

std::size_t sizeOf(const std::vector<NavmeshPiece>& pieces)
{
    std::size_t size = 64;
    for (std::size_t i = 0; i < pieces.size(); ++i)
    {
        size += 64 + pieces[i].frame.size() + pieces[i].tiles.size() * sizeof(unsigned int);
        for (std::size_t j = 0; j < pieces[i].tiles.size(); ++j)
            size += pieces[i].tiles[j].size();
    }
    return size;
}

void putPieces(std::vector<unsigned char>& out, const std::vector<NavmeshPiece>& pieces)
{
    put(out, static_cast<unsigned int>(pieces.size()));
    for (std::size_t i = 0; i < pieces.size(); ++i)
    {
        const NavmeshPiece& piece = pieces[i];
        put(out, piece.body);
        put(out, piece.frame);
        put(out, piece.grid.originX);
        put(out, piece.grid.originZ);
        put(out, piece.grid.size);
        put(out, piece.grid.across);
        put(out, piece.grid.along);
        for (std::size_t j = 0; j < piece.tiles.size(); ++j)
        {
            put(out, static_cast<unsigned int>(piece.tiles[j].size()));
            out.insert(out.end(), piece.tiles[j].begin(), piece.tiles[j].end());
        }
    }
}

bool takePieces(NavmeshReader& in, std::vector<NavmeshPiece>& pieces)
{
    const unsigned int count = in.take<unsigned int>();
    for (unsigned int i = 0; i < count && in.good(); ++i)
    {
        pieces.push_back(NavmeshPiece());
        NavmeshPiece& piece = pieces.back();
        piece.body = in.take<unsigned int>();
        in.text(piece.frame);
        piece.grid.originX = in.take<float>();
        piece.grid.originZ = in.take<float>();
        piece.grid.size = in.take<float>();
        piece.grid.across = in.take<int>();
        piece.grid.along = in.take<int>();
        if (!in.good() || piece.body >= kNavmeshBodies || piece.grid.across < 1 || piece.grid.along < 1
            || piece.grid.across > 1024 || piece.grid.along > 1024 || !isWithin(piece.grid.size, 0.1f, 1000.0f)
            || !isWithin(piece.grid.originX, -kFarthest, kFarthest) || !isWithin(piece.grid.originZ, -kFarthest, kFarthest)
            || in.left() / sizeof(unsigned int) < static_cast<std::size_t>(piece.grid.count()))
            return false;
        piece.tiles.resize(piece.grid.count());
        for (int j = 0; j < piece.grid.count() && in.good(); ++j)
        {
            const unsigned int size = in.take<unsigned int>();
            if (const unsigned char* const bytes = in.take(static_cast<std::size_t>(size)))
                piece.tiles[j].assign(bytes, bytes + size);
            if (size && in.good() && !isSound(piece.tiles[j], piece.grid, j % piece.grid.across, j / piece.grid.across))
                return false;
        }
        if (in.good() && !isSoonTogether(piece))
            return false;
    }
    return in.good();
}

void writeNavmesh(unsigned long long key, const std::vector<NavmeshPiece>& pieces, std::vector<unsigned char>& out)
{
    out.clear();
    out.reserve(sizeOf(pieces));                    // tens of megabytes: growing into them would take three times as much
    put(out, kMagic);
    put(out, kNavmeshVersion);
    put(out, key);
    putPieces(out, pieces);
    put(out, navmeshHash(&out[0], out.size(), key));
}

bool readNavmesh(unsigned long long key, const std::vector<unsigned char>& file, std::vector<NavmeshPiece>& pieces)
{
    pieces.clear();
    unsigned long long hash;
    if (file.size() < sizeof(hash) + 20)
        return false;
    std::memcpy(&hash, &file[file.size() - sizeof(hash)], sizeof(hash));
    NavmeshReader in(&file[0], file.size() - sizeof(hash));
    if (in.take<unsigned int>() != kMagic || in.take<unsigned int>() != kNavmeshVersion || in.take<unsigned long long>() != key
        || navmeshHash(&file[0], file.size() - sizeof(hash), key) != hash)
        return false;
    return takePieces(in, pieces);
}

} // namespace ai
} // namespace hfe
} // namespace dice
