// [CHOSEN, not recovered] See SunShadows.h and docs/sun-shadows.md.

#ifdef BF2_IMAGE_RENDDX9

#include "../../RendDX9Abi/PluginAbi.h"
#include "SunShadows.h"

#include "GeometryTemplateManager.h"
#include "IGeometryTemplate.h"
#include "StaticMesh.h"
#include "StaticMeshTemplate.h"
#include "XpLightManager.h"

#include "../Core/ClassManager.h"
#include "../Core/SettingsRepostitory.h"
#include "../Game/Objects/IObject.h"
#include "../Game/Objects/IObjectTemplate.h"
#include "../Game/Objects/ObjectLayoutAccess.h"
#include "../Physics/Heightmap.h"
#include "../Physics/HeightmapCluster.h"
#include "../RendDX9/RendDX9Base.h"
#include "../RendDX9/RendDX9Math.h"
#include "../RendDX9/ShaderParameter.h"
#include "../RendDX9/Texture.h"
#include "../Scene/Object/ObjectManager.h"
#include "../Scene/Object/ObjectPredicator.h"
#include "../../RendDX9Abi/D3dx9Sdk.h"
#include "../../RendDX9Abi/EngineFile.h"
#include "../../RendDX9Abi/Frontier.h"
#include "../../RendDX9Abi/PluginEntry.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

#undef min
#undef max

namespace dice {
namespace hfe {
extern IBase* objectManager;            // PluginEntry.cpp
namespace dx9rend {
extern void* g_rendererBase;            // RendDX9Init.cpp
extern void* g_shaderManager;           // ShaderManager.cpp
void*        vertexBufferLock(void* wrapper, unsigned int offsetVerts, unsigned int countVerts, unsigned int flags);
bool         vertexBufferUnlock(void* wrapper);
unsigned int vertexBufferStride(void* wrapper);
void*        indexBufferLock(void* wrapper, unsigned int offsetIndices, unsigned int countIndices, unsigned int flags);
bool         indexBufferUnlock(void* wrapper);
void         vertexDeclarationBind(void* wrapper);
void*        effectD3dxHandle(void* effect);
void         rendererDrawIndexedPrimitive(unsigned int primitiveCount, unsigned int primitiveType, int baseVertex,
                                          unsigned int minIndex, unsigned int vertexCount, unsigned int startIndex);
}
namespace geom {
namespace sunshadows {

namespace {

const unsigned int kStaticMeshClass = 0x870CA653u;
const D3DFORMAT    kDepthFormat     = D3DFMT_D24X8;
const D3DFORMAT    kNoColour        = static_cast<D3DFORMAT>(MAKEFOURCC('N', 'U', 'L', 'L'));
const unsigned int kFirstSampler    = 13;       // openbf2_sunshadows.fxh: s13, s14 and s15
const int          kConstantCount   = 8;        // openbf2_sunshadows.fxh: SunData
const int          kInset           = 3;        // texels around a map that stay lit, as the shipped pass leaves
const float        kCellSize        = 64.0f;    // metres; the level's triangles are grouped by cell
const float        kSkyMargin       = 1000.0f;  // metres over the highest point in which what flies still casts one
const float        kGroundSlack     = 100.0f;   // metres around the heights found, which are read at some points only
const float        kLongestRange    = 1000.0f;  // metres the shadows can reach
const float        kUsualView       = 600.0f;   // metres to where the fog of a level closes: farRange is meant for that
const size_t       kMostCopied      = 48u << 20;    // bytes of objects copied to where they stand, which draws fastest
const size_t       kMostBytes       = 256u << 20;   // on the card and as much in memory; beyond, a level does with less
#if defined(_WIN32)
const bool         kInstances       = true;
#else
const bool         kInstances       = false;    // the Metal device refuses stream frequencies
#endif
const size_t       kCoarsest        = 0x7FFFFFFF;
const float        kLeafSpread      = 0.2f;     // metres of a crown's outline: narrower, the teeth of its leaves show
const unsigned int kOutlineSide     = 256;      // texels of the largest level outlineOf makes; kLeafSpread takes several
const float        kLeafSlope       = 4.0f;     // metres along the light per metre across: beyond, a leaf is seen from its edge
const float        kShippedBias     = 0.003f;   // depth every shipped shader takes off before it compares (RaCommon.fx)
const float        kShippedMargin   = 0.5f;     // metres left of it here, where it would be eighteen
const float        kTerrainStep     = 4.0f;     // metres between two points of the terrain's stand-in
const float        kTerrainSink     = 0.4f;     // metres the stand-in lies under the ground, which it never shades itself

struct Vertex
{
    float position[3];
    float uv[2];
};

// Where a model stands: the rows of its world matrix.
struct Instance
{
    float rows[3][4];
};

// A run of triangles drawn with one texture, or with none.
struct Chunk
{
    dx9rend::EngineTexture* texture;        // its alpha is tested; null when the triangles are solid
    unsigned int            firstIndex;
    unsigned int            indexCount;
    float                   low[3];         // world bounds
    float                   high[3];
    float                   lightLow[2];    // bounds across the light
    float                   lightHigh[2];
    int                     watched;        // index into Level::watched, or -1
    int                     geomIndex;      // the geometry of the watched object it belongs to
    bool                    leaves;         // of a plant: see kLeafSpread
    int                     model;          // index into Level::models, whose instances it is drawn with; -1 when it
                                            // is in its place already, and only then the bounds are used
};

// One geometry of a mesh that stands in many places and is kept once.
struct Model
{
    unsigned int firstCluster;
    unsigned int clusterCount;
    unsigned int firstShown;                // of the map being drawn, in the instance buffer
    unsigned int shownCount;
};

// Instances of one model that stand in one cell.
struct Cluster
{
    unsigned int first;                     // index into Level::instances
    unsigned int count;
    float        lightLow[2];
    float        lightHigh[2];
    float        aboveLow[2];               // the same seen from straight above: along x and z
    float        aboveHigh[2];
};

// What decides whether an instance is drawn: a sphere around it, and the object it belongs to.
struct Placed
{
    float centre[3];
    float radius;
    float light[2];                         // centre across the light
    int   watched;                          // index into Level::watched, or -1
    int   geomIndex;
};

// An object that can be destroyed. Its geometries are all in the buffers; the one it shows is drawn.
struct Watched
{
    float place[3];
    int   shown;                            // geometry index, or -1 while the object is hidden or gone
};

// What a level's shadows can lie in.
struct Extent
{
    Extent() : known(false) { low[0] = low[1] = low[2] = 1.0e30f; high[0] = high[1] = high[2] = -1.0e30f; }

    bool  known;                            // the ground has bounds: what stands outside them does not count
    float low[3];
    float high[3];
};

struct Level
{
    Level() : built(false), failed(false), vertexBuffer(0), indexBuffer(0), vertexCount(0), depthLow(0.0f), depthScale(1.0f)
    {
        frameLow[0] = frameLow[1] = frameHigh[0] = frameHigh[1] = 0.0f;
    }

    bool                     built;
    bool                     failed;
    IDirect3DVertexBuffer9*  vertexBuffer;
    IDirect3DIndexBuffer9*   indexBuffer;
    unsigned int             vertexCount;
    std::vector<Chunk>       chunks;        // by texture, then by cell
    std::vector<Model>       models;
    std::vector<Cluster>     clusters;      // by model, then by cell
    std::vector<Instance>    instances;     // by cluster
    std::vector<Placed>      placed;        // of each instance
    std::vector<Watched>     watched;
    std::unordered_map<world::IObject*, int> watchedIndex;
    Extent                   extent;
    float                    depthLow;      // metres along the light where the maps' depth begins
    float                    depthScale;    // of a metre along the light
    float                    frameLow[2];   // what the map of the level covers across the light
    float                    frameHigh[2];
};

struct MapState
{
    MapState() : texture(0), depth(0), valid(false), stale(false), drawnFrame(0), halfSize(1.0f)
    {
        centre[0] = centre[1] = 0.0f;
        staleLow[0] = staleLow[1] = staleHigh[0] = staleHigh[1] = 0.0f;
        viewProjection = Mat4::getIdentity();
    }

    dx9rend::EngineTexture* texture;
    IDirect3DSurface9*      depth;
    bool                    valid;          // holds a drawn map
    bool                    stale;          // apart from the part below, where something changed
    float                   staleLow[2];    // across the light, metres
    float                   staleHigh[2];
    unsigned int            drawnFrame;
    float                   centre[2];      // across the light, metres
    float                   halfSize;
    Mat4                    viewProjection;
};

struct State
{
    State() : checked(false), shadersRead(false), deviceAble(false), aside(false), activeNow(false), levelNow(false), frame(0), size(0), mostSize(8192),
              farRange(300.0f), colour(0), effect(0), declaration(0), instanceDeclaration(0), instanceBuffer(0),
              instanceRoom(0), instanceNext(0), serial(0), levelChanges(0)
    {
        light = Mat4::getIdentity();
        sun.x = 0.0f;
        sun.y = -1.0f;
        sun.z = 0.0f;
        due[0] = due[1] = due[2] = false;
        changedLow[0] = changedLow[1] = 1.0e30f;
        changedHigh[0] = changedHigh[1] = -1.0e30f;
        std::memset(constants, 0, sizeof(constants));
    }

    bool                checked;
    bool                shadersRead;
    bool                deviceAble;
    bool                aside;          // this level is drawn without the engine's shaders
    bool                activeNow;
    bool                levelNow;           // the maps of this frame hold the level
    unsigned int        frame;
    int                 size;
    int                 mostSize;           // the card had no room for more in this level; 0 for none at all
    float               farRange;           // metres, of this frame
    MapState            maps[MapCount];
    bool                due[MapCount];
    IDirect3DSurface9*  colour;
    dx9rend::Effect*    effect;
    void*               declaration;
    void*               instanceDeclaration;
    IDirect3DVertexBuffer9* instanceBuffer; // the instances of the maps drawn last, one map after the other
    unsigned int        instanceRoom;       // instances it holds
    unsigned int        instanceNext;
    Mat4                light;              // world to light axes, metres
    Vec3                sun;
    float               constants[kConstantCount][4];
    unsigned int        serial;
    unsigned int        levelChanges;       // counts what was destroyed or put up again, and levels
    float               changedLow[2];      // around what that was, x and z in the world, since changedArea was last asked
    float               changedHigh[2];
    std::unordered_map<void*, unsigned int> applied;
};

State g_state;
Level g_level;

inline IDirect3DDevice9* device()
{
    return dx9rend::g_rendererBase ? static_cast<dx9rend::RendDX9Base*>(dx9rend::g_rendererBase)->device : 0;
}

inline float clamped(float value, float low, float high)
{
    return !(value >= low) ? low : value > high ? high : value;
}

inline void transformPoint(const Mat4& matrix, const float* p, float* out)
{
    const float* const m = matrix.m;
    const float x = p[0], y = p[1], z = p[2];
    out[0] = x * m[0] + y * m[4] + z * m[8] + m[12];
    out[1] = x * m[1] + y * m[5] + z * m[9] + m[13];
    out[2] = x * m[2] + y * m[6] + z * m[10] + m[14];
}

template <typename T> void releaseCom(T*& object)
{
    if (object)
        object->Release();
    object = 0;
}

// The light's axes: across and up are perpendicular to its direction, up as far from the horizon as the
// direction allows.
void placeLight(const Vec3& direction)
{
    float d[3] = { direction.x, direction.y, direction.z };
    const float length = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (!(length > 1.0e-6f))
        return;
    for (int i = 0; i < 3; ++i)
        d[i] /= length;
    const bool overhead = std::fabs(d[1]) > 0.99f;
    const float helper[3] = { 0.0f, overhead ? 0.0f : 1.0f, overhead ? 1.0f : 0.0f };
    float a[3] = { helper[1] * d[2] - helper[2] * d[1], helper[2] * d[0] - helper[0] * d[2],
                   helper[0] * d[1] - helper[1] * d[0] };
    const float width = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
    for (int i = 0; i < 3; ++i)
        a[i] /= width;
    const float u[3] = { d[1] * a[2] - d[2] * a[1], d[2] * a[0] - d[0] * a[2], d[0] * a[1] - d[1] * a[0] };
    Mat4 light = Mat4::getIdentity();
    for (int i = 0; i < 3; ++i)
    {
        light.m[4 * i + 0] = a[i];
        light.m[4 * i + 1] = u[i];
        light.m[4 * i + 2] = d[i];
    }
    g_state.light = light;
    g_state.sun = direction;
}

// ---- the level's geometry ----------------------------------------------------------------------------

struct Pending
{
    dx9rend::EngineTexture*   texture;
    unsigned int              cell;
    int                       watched;
    int                       geomIndex;
    bool                      leaves;
    int                       model;
    std::vector<Vertex>       vertices;
    std::vector<unsigned int> indices;
};

// Neighbouring cells get neighbouring numbers, so what a map needs lies in few runs.
unsigned int cellOf(float x, float z)
{
    const unsigned int cx = static_cast<unsigned int>(clamped(x / kCellSize + 512.0f, 0.0f, 1023.0f));
    const unsigned int cz = static_cast<unsigned int>(clamped(z / kCellSize + 512.0f, 0.0f, 1023.0f));
    unsigned int code = 0;
    for (int bit = 0; bit < 10; ++bit)
        code |= ((cx >> bit) & 1u) << (2 * bit) | ((cz >> bit) & 1u) << (2 * bit + 1);
    return code;
}

// Reads a template's buffers once for all the objects placed from it.
class MeshReader
{
public:
    explicit MeshReader(StaticMeshTemplate* mesh)
        : m_mesh(mesh), m_indices(0), m_positions(0), m_positionStride(0)
    {
        std::memset(m_uvs, 0, sizeof(m_uvs));
        if (!mesh->m_vertexStream || !mesh->m_indexBuffer || mesh->m_primitiveType != 4u)
            return;
        m_positions = lock(mesh->m_vertexStream);
        m_positionStride = dx9rend::vertexBufferStride(mesh->m_vertexStream);
        m_indices = static_cast<const unsigned short*>(
            dx9rend::indexBufferLock(mesh->m_indexBuffer, 0, 0, D3DLOCK_READONLY));
    }
    ~MeshReader()
    {
        if (m_positions)
            dx9rend::vertexBufferUnlock(m_mesh->m_vertexStream);
        for (int i = 0; i < 5; ++i)
            if (m_uvs[i])
                dx9rend::vertexBufferUnlock(m_mesh->m_uvStreams[i]);
        if (m_indices)
            dx9rend::indexBufferUnlock(m_mesh->m_indexBuffer);
    }
    bool ok() const { return m_positions && m_indices; }

    // The alpha of a material with a detail map is the detail map's, by its own coordinates.
    bool usesDetailAlpha(const StaticMeshMaterial& material) const
    {
        const ShaderMaterial* const shader = material.m_shaderMaterial;
        return !m_mesh->m_isVegetation && shader->shaderCombo != 10u && shader->shaderCombo != 0u
            && shader->textures[2];
    }

    // Adds a material's triangles, placed by `transform`, with the coordinates its alpha is read by.
    void add(const StaticMeshMaterial& material, bool tested, const Mat4& transform, Pending& out)
    {
        const bool packed = m_mesh->m_compressVertexData != 0;
        const unsigned int first = material.m_vertexStart;
        const unsigned int count = material.m_vertexCount;
        if (first > m_mesh->m_vertexCount || count > m_mesh->m_vertexCount - first)
            return;
        const char* uv = 0;
        unsigned int uvStride = 0;
        if (tested && usesDetailAlpha(material))
        {
            const int stream = m_mesh->m_streamIndexA;
            if (stream >= 0 && stream < 5 && m_mesh->m_uvStreams[stream])
            {
                if (!m_uvs[stream])
                    m_uvs[stream] = lock(m_mesh->m_uvStreams[stream]);
                uv = m_uvs[stream];
                uvStride = dx9rend::vertexBufferStride(m_mesh->m_uvStreams[stream]);
            }
        }
        else if (tested)
        {
            uv = m_positions + (packed ? 12 : 24);
            uvStride = m_positionStride;
        }

        const unsigned int base = static_cast<unsigned int>(out.vertices.size());
        out.vertices.resize(base + count);
        for (unsigned int i = 0; i < count; ++i)
        {
            Vertex& vertex = out.vertices[base + i];
            const char* const source = m_positions + static_cast<size_t>(m_positionStride) * (first + i);
            float p[3];
            if (packed)
            {
                const short* const s = reinterpret_cast<const short*>(source);
                p[0] = s[0] * m_mesh->m_decompressScale.x;
                p[1] = s[1] * m_mesh->m_decompressScale.y;
                p[2] = s[2] * m_mesh->m_decompressScale.z;
            }
            else
                std::memcpy(p, source, sizeof(p));
            transformPoint(transform, p, vertex.position);
            vertex.uv[0] = vertex.uv[1] = 0.0f;
            if (!uv)
                continue;
            const char* const from = uv + static_cast<size_t>(uvStride) * (first + i);
            if (packed)
            {
                const short* const s = reinterpret_cast<const short*>(from);
                vertex.uv[0] = s[0] * m_mesh->m_uvDecompress;
                vertex.uv[1] = s[1] * m_mesh->m_uvDecompress;
            }
            else
                std::memcpy(vertex.uv, from, sizeof(vertex.uv));
        }
        const unsigned int indexCount = 3 * material.m_primitiveCount;
        out.indices.reserve(out.indices.size() + indexCount);
        for (unsigned int i = 0; i + 2 < indexCount; i += 3)
        {
            const unsigned short* const t = m_indices + material.m_indexStart + i;
            if (t[0] < count && t[1] < count && t[2] < count)
                for (int k = 0; k < 3; ++k)
                    out.indices.push_back(base + t[k]);
        }
    }

private:
    MeshReader(const MeshReader&);
    MeshReader& operator=(const MeshReader&);

    static const char* lock(void* buffer)
    {
        return static_cast<const char*>(dx9rend::vertexBufferLock(buffer, 0, 0, D3DLOCK_READONLY));
    }

    StaticMeshTemplate*   m_mesh;
    const unsigned short* m_indices;
    const char*           m_positions;
    unsigned int          m_positionStride;
    const char*           m_uvs[5];
};

struct Placement
{
    Mat4 transform;
    int  watched;           // index into Level::watched, or -1
    int  geomIndex;         // the geometry to add; -1 for all of a watched object's
    bool plant;
};

typedef std::map<StaticMeshTemplate*, std::vector<Placement> > Placements;

// Adds one geometry of a mesh at `transform`: its solid triangles in one run, those of a texture with holes by
// material. `like` holds what the runs have in common.
void addGeometry(MeshReader& reader, const StaticMeshMaterialList& materials, const Mat4& transform, const Pending& like,
                 std::vector<Pending>& pending)
{
    Pending solid = like;
    solid.leaves = false;
    for (size_t m = 0; m < materials.size(); ++m)
    {
        const StaticMeshMaterial& material = materials[m];
        if (material.m_alphaMode == 1u || !material.m_primitiveCount || !material.m_shaderMaterial)
            continue;                                               // glass and the like cast nothing
        if (material.m_alphaMode != 2u)
        {
            reader.add(material, false, transform, solid);
            continue;
        }
        Pending cut = like;
        cut.texture = static_cast<dx9rend::EngineTexture*>(
            material.m_shaderMaterial->textures[reader.usesDetailAlpha(material) ? 2 : 1]);
        reader.add(material, cut.texture != 0, transform, cut);
        if (!cut.indices.empty())
            pending.push_back(std::move(cut));
    }
    if (!solid.indices.empty())
        pending.push_back(std::move(solid));
}

// How one mesh goes into the buffers.
struct Share
{
    StaticMeshTemplate*           mesh;
    const std::vector<Placement>* placements;
    size_t                        lod;
    size_t                        copied;       // bytes with a copy of it at every place
    size_t                        once;         // bytes when it is kept once
    bool                          instanced;    // kept once
};

inline const StaticMeshMaterialList& lodOf(const Share& share, size_t geom)
{
    const std::vector<StaticMeshMaterialList>& lods = share.mesh->m_materials[geom];
    return lods[std::min(share.lod, lods.size() - 1)];
}

inline bool uses(const Placement& placement, size_t geom)
{
    return placement.geomIndex < 0 || static_cast<size_t>(placement.geomIndex) == geom;
}

void addCopies(const Share& share, std::vector<Pending>& pending)
{
    MeshReader reader(share.mesh);
    if (!reader.ok())
        return;
    for (size_t p = 0; p < share.placements->size(); ++p)
    {
        const Placement& placement = (*share.placements)[p];
        for (size_t g = 0; g < share.mesh->m_materials.size(); ++g)
        {
            if (share.mesh->m_materials[g].empty() || !uses(placement, g))
                continue;
            Pending like;
            like.texture = 0;
            like.cell = cellOf(placement.transform.m[12], placement.transform.m[14]);
            like.watched = placement.watched;
            like.geomIndex = static_cast<int>(g);
            like.leaves = placement.plant;
            like.model = -1;
            addGeometry(reader, lodOf(share, g), placement.transform, like, pending);
        }
    }
}

// Adds the geometries of a mesh once, where they were modelled, and the places they stand at.
void addInstances(const Share& share, std::vector<Pending>& pending)
{
    MeshReader reader(share.mesh);
    if (!reader.ok())
        return;
    for (size_t g = 0; g < share.mesh->m_materials.size(); ++g)
    {
        std::vector<std::pair<unsigned int, const Placement*> > places;     // by cell
        for (size_t p = 0; p < share.placements->size(); ++p)
        {
            const Placement& placement = (*share.placements)[p];
            if (uses(placement, g))
                places.push_back(std::make_pair(cellOf(placement.transform.m[12], placement.transform.m[14]), &placement));
        }
        if (places.empty() || share.mesh->m_materials[g].empty())
            continue;
        const size_t firstPending = pending.size();
        Pending like;
        like.texture = 0;
        like.cell = 0;
        like.watched = -1;
        like.geomIndex = static_cast<int>(g);
        like.leaves = places[0].second->plant;
        like.model = static_cast<int>(g_level.models.size());
        addGeometry(reader, lodOf(share, g), Mat4::getIdentity(), like, pending);
        if (pending.size() == firstPending)
            continue;
        float low[3] = { 1.0e30f, 1.0e30f, 1.0e30f }, high[3] = { -1.0e30f, -1.0e30f, -1.0e30f };
        for (size_t i = firstPending; i < pending.size(); ++i)
            for (size_t v = 0; v < pending[i].vertices.size(); ++v)
                for (int axis = 0; axis < 3; ++axis)
                {
                    low[axis] = std::min(low[axis], pending[i].vertices[v].position[axis]);
                    high[axis] = std::max(high[axis], pending[i].vertices[v].position[axis]);
                }
        const float middle[3] = { 0.5f * (low[0] + high[0]), 0.5f * (low[1] + high[1]), 0.5f * (low[2] + high[2]) };
        const float half[3] = { high[0] - middle[0], high[1] - middle[1], high[2] - middle[2] };
        const float reach = std::sqrt(half[0] * half[0] + half[1] * half[1] + half[2] * half[2]);

        std::sort(places.begin(), places.end());
        Model model = { static_cast<unsigned int>(g_level.clusters.size()), 0, 0, 0 };
        for (size_t i = 0; i < places.size(); ++i)
        {
            const Placement& placement = *places[i].second;
            const float* const m = placement.transform.m;
            if (!i || places[i].first != places[i - 1].first)
            {
                Cluster cluster;
                std::memset(&cluster, 0, sizeof(cluster));
                cluster.first = static_cast<unsigned int>(g_level.instances.size());
                g_level.clusters.push_back(cluster);
                ++model.clusterCount;
            }
            ++g_level.clusters.back().count;
            Instance instance;
            float stretch = 0.0f;
            for (int axis = 0; axis < 3; ++axis)
            {
                for (int k = 0; k < 4; ++k)
                    instance.rows[axis][k] = m[4 * k + axis];
                stretch = std::max(stretch, m[4 * axis] * m[4 * axis] + m[4 * axis + 1] * m[4 * axis + 1]
                                                + m[4 * axis + 2] * m[4 * axis + 2]);
            }
            g_level.instances.push_back(instance);
            Placed placed;
            transformPoint(placement.transform, middle, placed.centre);
            placed.radius = reach * std::sqrt(stretch) * 1.01f;
            placed.light[0] = placed.light[1] = 0.0f;
            placed.watched = placement.watched;
            placed.geomIndex = static_cast<int>(g);
            g_level.placed.push_back(placed);
        }
        g_level.models.push_back(model);
    }
}

inline StaticMesh* staticMeshOf(world::IObject* object)
{
    void* const geometry = object ? world::object_detail::LayoutAccess::geometry(object) : 0;
    if (!geometry)
        return 0;
    typedef void* (__thiscall* GetTemplateFn)(void*);
    void** const table = *reinterpret_cast<void***>(geometry);
    IGeometryTemplate* const found =
        static_cast<IGeometryTemplate*>(reinterpret_cast<GetTemplateFn>(table[0x38 / 4])(geometry));
    return found && found->getClassId() == kStaticMeshClass ? static_cast<StaticMesh*>(geometry) : 0;
}

inline StaticMeshTemplate* castingTemplate(StaticMesh* geometry)
{
    StaticMeshTemplate* const mesh = geometry ? static_cast<StaticMeshTemplate*>(geometry->m_template) : 0;
    return mesh && !mesh->m_isRoad && !mesh->m_isWater ? mesh : 0;
}

// Objects of the moving grid that are static meshes: what can be destroyed.
class DestroyablePredicator : public world::ObjectPredicator
{
public:
    virtual bool predicate(world::IObject* object)
    {
        world::IObjectTemplate* const found = const_cast<world::IObjectTemplate*>(object->getTemplate());
        return found && found->queryImplementation(50384u) != 0;
    }
    virtual unsigned int getFlags() const { return 0; }
    virtual bool performCulling(world::IObject*) { return true; }
    virtual bool predicateSurface(int) { return true; }
};

inline int shownGeometry(world::IObject* object)
{
    StaticMesh* const geometry = staticMeshOf(object);
    return geometry && (object->getFlags() & 2u) ? static_cast<int>(geometry->m_dword314) : -1;
}

const float kEverywhere = 20000.0f;

void gatherDestroyables(std::vector<world::IObject*>& objects)
{
    const Vec3 centre = { 0.0f, 0.0f, 0.0f };
    DestroyablePredicator destroyable;
    reinterpret_cast<world::ObjectManager*>(objectManager)->getDynamicObjectsFromGridRend(
        centre, kEverywhere, objects, 0, &destroyable, 2, true);
}

void gatherObjects(Placements& placements)
{
    world::ObjectManager* const manager = reinterpret_cast<world::ObjectManager*>(objectManager);
    const Vec3 centre = { 0.0f, 0.0f, 0.0f };
    std::vector<world::IObject*> objects;
    manager->getStaticObjectsFromGridRend(centre, kEverywhere, objects, 0, 0, 2, true);
    for (size_t i = 0; i < objects.size(); ++i)
    {
        StaticMesh* const geometry = staticMeshOf(objects[i]);
        StaticMeshTemplate* const mesh = castingTemplate(geometry);
        if (!mesh)
            continue;
        Placement placement;
        placement.transform = objects[i]->getAbsoluteTransformation();
        placement.watched = -1;
        placement.geomIndex = static_cast<int>(geometry->m_dword314);
        placement.plant = false;
        placements[mesh].push_back(placement);
    }
    objects.clear();
    gatherDestroyables(objects);
    for (size_t i = 0; i < objects.size(); ++i)
    {
        StaticMesh* const geometry = staticMeshOf(objects[i]);
        StaticMeshTemplate* const mesh = castingTemplate(geometry);
        if (!mesh)
            continue;
        if (g_level.watchedIndex.count(objects[i]))
            continue;
        Watched watched;
        std::memcpy(watched.place, objects[i]->getAbsoluteTransformation().m + 12, sizeof(watched.place));
        watched.shown = shownGeometry(objects[i]);
        g_level.watchedIndex[objects[i]] = static_cast<int>(g_level.watched.size());
        Placement placement;
        placement.transform = objects[i]->getAbsoluteTransformation();
        placement.watched = static_cast<int>(g_level.watched.size());
        placement.geomIndex = -1;
        placement.plant = false;
        g_level.watched.push_back(watched);
        placements[mesh].push_back(placement);
    }
}

// The plants, from the level's own list of them, which the game reads for their collisions.
void gatherPlants(Placements& placements)
{
    std::string directory, level;
    dx9rend::readStringSettingDefault("GSLevelDirectory", "", directory);
    dx9rend::readStringSettingDefault("GSLoadLevel", "", level);
    if (level.empty())
        return;
    ::renddx9abi::EngineFileData file =
        ::renddx9abi::readEngineFile((directory + level + "/Overgrowth/OvergrowthCollision.con").c_str());
    if (!file.ok())
        return;
    const std::string text(reinterpret_cast<const char*>(file.data), file.size);
    ::renddx9abi::freeEngineFile(file);
    IGeometryTemplateManager* const manager =
        static_cast<IGeometryTemplateManager*>(static_cast<void*>(g_GeometryTemplateManager));
    StaticMeshTemplate* plant = 0;
    for (size_t at = 0; manager && at < text.size();)
    {
        size_t end = text.find('\n', at);
        if (end == std::string::npos)
            end = text.size();
        const std::string line = text.substr(at, end - at);
        at = end + 1;
        char name[256] = "";
        if (std::sscanf(line.c_str(), " %*[Oo]bject.%*[Cc]reate %255s", name) == 1)
        {
            IGeometryTemplate* const found = manager->getTemplate(::renddx9abi::HostString(name));
            plant = found && found->getClassId() == kStaticMeshClass ? static_cast<StaticMeshTemplate*>(found) : 0;
            continue;
        }
        const size_t bracket = line.find('[');
        if (!plant || bracket == std::string::npos)
            continue;
        Placement placement;
        float* const m = placement.transform.m;
        if (std::sscanf(line.c_str() + bracket,
                        "[%f/%f/%f/%f][%f/%f/%f/%f][%f/%f/%f/%f][%f/%f/%f/%f]", &m[0], &m[1], &m[2], &m[3],
                        &m[4], &m[5], &m[6], &m[7], &m[8], &m[9], &m[10], &m[11], &m[12], &m[13], &m[14],
                        &m[15]) != 16)
            continue;
        placement.watched = -1;
        placement.geomIndex = 0;
        placement.plant = true;
        placements[plant].push_back(placement);
    }
}

inline world::IHeightmapCluster* heightmaps()
{
    IBase* const found = ::dice::hfe::classManager->getSingleton(::renddx9abi::HostString("HeightmapCluster"));
    return static_cast<world::IHeightmapCluster*>(static_cast<void*>(found));
}

// The ground the level is played on, without the coarse one around it.
void measureGround(Extent& extent)
{
    world::IHeightmapCluster* const cluster = heightmaps();
    world::IHeightmap* const tile = cluster ? cluster->getHeightmapInSector(0, 0) : 0;
    if (!tile)
        return;
    const float low[2] = { static_cast<float>(tile->getLowBoundaryX()), static_cast<float>(tile->getLowBoundaryZ()) };
    const float high[2] = { static_cast<float>(tile->getHighBoundaryX()), static_cast<float>(tile->getHighBoundaryZ()) };
    const Vec3 scale = tile->getScale();
    if (!(high[0] > low[0]) || !(high[1] > low[1]) || !(scale.x > 0.0f) || !(scale.z > 0.0f))
        return;
    int posX, posZ;
    tile->getPos(posX, posZ);
    const int points = 257;                         // on each side; what lies between them is left to kGroundSlack
    for (int z = 0; z < points; ++z)
        for (int x = 0; x < points; ++x)
        {
            const float worldX = low[0] + (high[0] - low[0]) * static_cast<float>(x) / static_cast<float>(points - 1);
            const float worldZ = low[1] + (high[1] - low[1]) * static_cast<float>(z) / static_cast<float>(points - 1);
            const float height = scale.y * static_cast<float>(tile->getHeightFromGrid(
                static_cast<int>(std::floor((worldX - static_cast<float>(posX)) / scale.x + 0.5f)),
                static_cast<int>(std::floor((worldZ - static_cast<float>(posZ)) / scale.z + 0.5f))));
            extent.low[1] = std::min(extent.low[1], height);
            extent.high[1] = std::max(extent.high[1], height);
        }
    extent.low[0] = low[0];
    extent.low[2] = low[1];
    extent.high[0] = high[0];
    extent.high[2] = high[1];
    extent.known = true;
}

inline bool within(const Extent& extent, float x, float z)
{
    return !extent.known || (x >= extent.low[0] && x <= extent.high[0] && z >= extent.low[2] && z <= extent.high[2]);
}

// A coarse copy of the ground, sunk below it: hills shade what lies behind them, and no ground shades itself.
void addTerrain(std::vector<Pending>& pending)
{
    world::IHeightmapCluster* const cluster = heightmaps();
    if (!cluster)
        return;
    for (int sector = 0; sector < 9; ++sector)
    {
        world::IHeightmap* const tile = cluster->getHeightmapInSector(sector % 3 - 1, sector / 3 - 1);
        if (!tile)
            continue;
        const Vec3 scale = tile->getScale();
        int posX, posZ;
        tile->getPos(posX, posZ);
        const float lowX = static_cast<float>(tile->getLowBoundaryX());
        const float lowZ = static_cast<float>(tile->getLowBoundaryZ());
        const int cellsX = static_cast<int>((static_cast<float>(tile->getHighBoundaryX()) - lowX) / scale.x + 0.5f);
        const int cellsZ = static_cast<int>((static_cast<float>(tile->getHighBoundaryZ()) - lowZ) / scale.z + 0.5f);
        const int firstX = static_cast<int>(std::floor((lowX - static_cast<float>(posX)) / scale.x + 0.5f));
        const int firstZ = static_cast<int>(std::floor((lowZ - static_cast<float>(posZ)) / scale.z + 0.5f));
        if (cellsX <= 0 || cellsZ <= 0 || cellsX > 8192 || cellsZ > 8192)
            continue;
        const int step = std::max(1, static_cast<int>(kTerrainStep / scale.x + 0.5f));
        const int stride = std::max(1, step / 2);
        const int countX = (cellsX + step - 1) / step, countZ = (cellsZ + step - 1) / step;
        const size_t width = static_cast<size_t>(countX) + 1;
        // The lowest height within a step of each point, so the stand-in never rises above the ground.
        std::vector<Vertex> points(width * (static_cast<size_t>(countZ) + 1));
        for (int z = 0; z <= countZ; ++z)
            for (int x = 0; x <= countX; ++x)
            {
                int lowest = 0x7FFFFFFF;
                for (int dz = -step; dz <= step; dz += stride)
                    for (int dx = -step; dx <= step; dx += stride)
                        lowest = std::min(lowest, tile->getHeightFromGrid(
                            firstX + std::min(std::max(x * step + dx, 0), cellsX),
                            firstZ + std::min(std::max(z * step + dz, 0), cellsZ)));
                Vertex& point = points[static_cast<size_t>(z) * width + x];
                point.position[0] = static_cast<float>(posX) + static_cast<float>(firstX + std::min(x * step, cellsX)) * scale.x;
                point.position[1] = static_cast<float>(lowest) * scale.y - kTerrainSink;
                point.position[2] = static_cast<float>(posZ) + static_cast<float>(firstZ + std::min(z * step, cellsZ)) * scale.z;
                point.uv[0] = point.uv[1] = 0.0f;
            }
        const int block = std::max(1, static_cast<int>(kCellSize / (static_cast<float>(step) * scale.x)));
        for (int z0 = 0; z0 < countZ; z0 += block)
            for (int x0 = 0; x0 < countX; x0 += block)
            {
                const int x1 = std::min(x0 + block, countX), z1 = std::min(z0 + block, countZ);
                const unsigned int row = static_cast<unsigned int>(x1 - x0 + 1);
                Pending ground;
                ground.model = -1;
                ground.texture = 0;
                ground.watched = -1;
                ground.geomIndex = 0;
                ground.leaves = false;
                for (int z = z0; z <= z1; ++z)
                    for (int x = x0; x <= x1; ++x)
                        ground.vertices.push_back(points[static_cast<size_t>(z) * width + x]);
                for (unsigned int z = 0; z < static_cast<unsigned int>(z1 - z0); ++z)
                    for (unsigned int x = 0; x + 1 < row; ++x)
                    {
                        const unsigned int a = z * row + x;
                        const unsigned int cell[6] = { a, a + row, a + 1, a + 1, a + row, a + row + 1 };
                        ground.indices.insert(ground.indices.end(), cell, cell + 6);
                    }
                ground.cell = cellOf(ground.vertices[0].position[0], ground.vertices[0].position[2]);
                pending.push_back(std::move(ground));
            }
    }
}

// A plant's texture with nothing but its alpha, whose smaller levels hold the share of it that is solid. Those the
// texture came with may not: some mods' are all or nothing at every size, and a crown drawn by them has teeth.
// Null when it cannot be made; the caller owns it.
dx9rend::EngineTexture* outlineOf(dx9rend::EngineTexture* texture)
{
    IDirect3DDevice9* const d3d = device();
    IDirect3DSurface9* const source = dx9rend::textureGetLevelSurface(texture, 0, 0x7FFFFFFFu);
    IDirect3DSurface9* plain = 0;
    D3DSURFACE_DESC size;
    D3DLOCKED_RECT locked;
    dx9rend::EngineTexture* result = 0;
    if (source && SUCCEEDED(source->GetDesc(&size))
        && SUCCEEDED(d3d->CreateOffscreenPlainSurface(size.Width, size.Height, D3DFMT_A8R8G8B8, D3DPOOL_SCRATCH, &plain, 0))
        && SUCCEEDED(D3DXLoadSurfaceFromSurface(plain, 0, 0, source, 0, 0, D3DX_FILTER_NONE, 0))
        && SUCCEEDED(plain->LockRect(&locked, 0, D3DLOCK_READONLY)))
    {
        unsigned int width = size.Width, height = size.Height;
        std::vector<float> alpha(static_cast<size_t>(width) * height);
        for (unsigned int y = 0; y < height; ++y)
        {
            const unsigned char* const row = static_cast<const unsigned char*>(locked.pBits) + static_cast<ptrdiff_t>(locked.Pitch) * y;
            for (unsigned int x = 0; x < width; ++x)
                alpha[static_cast<size_t>(y) * width + x] = row[4 * x + 3];
        }
        plain->UnlockRect();
        unsigned int shrink = 1;
        while (std::max(width, height) / shrink > kOutlineSide)
            shrink *= 2;
        const int managed = dx9rend::textureManagerSwapManaged(1);
        result = static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerCreateEmpty(
            std::max(1u, width / shrink), std::max(1u, height / shrink), D3DFMT_A8, 0, 0, 0));
        dx9rend::textureManagerSwapManaged(managed);
        IDirect3DTexture9* const levels = result ? static_cast<IDirect3DTexture9*>(result->baseTexture) : 0;
        for (DWORD level = 0; levels && level < levels->GetLevelCount(); ++level)
        {
            if (FAILED(levels->GetLevelDesc(level, &size)) || FAILED(levels->LockRect(level, &locked, 0, 0)))
            {
                dx9rend::textureReleaseRef(result);
                result = 0;
                break;
            }
            std::vector<float> smaller(static_cast<size_t>(size.Width) * size.Height);
            for (unsigned int y = 0; y < size.Height; ++y)
            {
                const unsigned int top = y * height / size.Height, bottom = std::max(top + 1, (y + 1) * height / size.Height);
                for (unsigned int x = 0; x < size.Width; ++x)
                {
                    const unsigned int left = x * width / size.Width, right = std::max(left + 1, (x + 1) * width / size.Width);
                    float sum = 0.0f;
                    for (unsigned int v = top; v < bottom; ++v)
                        for (unsigned int u = left; u < right; ++u)
                            sum += alpha[static_cast<size_t>(v) * width + u];
                    const float mean = sum / static_cast<float>((bottom - top) * (right - left));
                    smaller[static_cast<size_t>(y) * size.Width + x] = mean;
                    (static_cast<unsigned char*>(locked.pBits) + static_cast<ptrdiff_t>(locked.Pitch) * y)[x] =
                        static_cast<unsigned char>(mean + 0.5f);
                }
            }
            levels->UnlockRect(level);
            alpha.swap(smaller);
            width = size.Width;
            height = size.Height;
        }
    }
    releaseCom(plain);
    if (source)
        source->Release();
    return result;
}

// What never changes comes first, in the longest runs; what is drawn by instances comes last.
bool chunkOrder(const Pending* a, const Pending* b)
{
    if ((a->model >= 0) != (b->model >= 0))
        return b->model >= 0;
    if (a->texture != b->texture)
        return a->texture < b->texture;
    if (a->leaves != b->leaves)
        return b->leaves;
    if ((a->watched >= 0) != (b->watched >= 0))
        return b->watched >= 0;
    if (a->cell != b->cell)
        return a->cell < b->cell;
    if (a->model != b->model)
        return a->model < b->model;
    return a->watched < b->watched;
}

inline void include(float value, float& low, float& high)
{
    low = std::min(low, value);
    high = std::max(high, value);
}

// The least and the most of a box along one of the light's axes.
void boundsInLight(const float* boxLow, const float* boxHigh, int axis, float& low, float& high)
{
    low = high = g_state.light.m[12 + axis];
    for (int k = 0; k < 3; ++k)
    {
        const float factor = g_state.light.m[4 * k + axis];
        low += factor * (factor >= 0.0f ? boxLow[k] : boxHigh[k]);
        high += factor * (factor >= 0.0f ? boxHigh[k] : boxLow[k]);
    }
}

// What depends on the direction of the light: where everything lies across it, what the map of the level covers, and
// the depth of the maps. What stands outside the ground takes no part in the last two.
void placeLevelInLight()
{
    Extent box = g_level.extent;
    if (!box.known)
        for (int k = 0; k < 3; ++k)
        {
            box.low[k] = 1.0e30f;
            box.high[k] = -1.0e30f;
        }
    float (&frameLow)[2] = g_level.frameLow;
    float (&frameHigh)[2] = g_level.frameHigh;
    frameLow[0] = frameLow[1] = 1.0e30f;
    frameHigh[0] = frameHigh[1] = -1.0e30f;
    for (size_t i = 0; i < g_level.chunks.size(); ++i)
    {
        Chunk& chunk = g_level.chunks[i];
        if (chunk.model >= 0)
            continue;
        const bool counts = within(g_level.extent, 0.5f * (chunk.low[0] + chunk.high[0]), 0.5f * (chunk.low[2] + chunk.high[2]));
        for (int axis = 0; axis < 2; ++axis)
        {
            boundsInLight(chunk.low, chunk.high, axis, chunk.lightLow[axis], chunk.lightHigh[axis]);
            if (counts)
            {
                include(chunk.lightLow[axis], frameLow[axis], frameHigh[axis]);
                include(chunk.lightHigh[axis], frameLow[axis], frameHigh[axis]);
            }
        }
        for (int k = 0; counts && k < 3; ++k)
            if (k == 1 || !box.known)
            {
                include(chunk.low[k], box.low[k], box.high[k]);
                include(chunk.high[k], box.low[k], box.high[k]);
            }
    }
    for (size_t c = 0; c < g_level.clusters.size(); ++c)
    {
        Cluster& cluster = g_level.clusters[c];
        cluster.lightLow[0] = cluster.lightLow[1] = cluster.aboveLow[0] = cluster.aboveLow[1] = 1.0e30f;
        cluster.lightHigh[0] = cluster.lightHigh[1] = cluster.aboveHigh[0] = cluster.aboveHigh[1] = -1.0e30f;
        for (unsigned int i = cluster.first; i < cluster.first + cluster.count; ++i)
        {
            Placed& placed = g_level.placed[i];
            const bool counts = within(g_level.extent, placed.centre[0], placed.centre[2]);
            float light[3];
            transformPoint(g_state.light, placed.centre, light);
            for (int axis = 0; axis < 2; ++axis)
            {
                placed.light[axis] = light[axis];
                include(light[axis] - placed.radius, cluster.lightLow[axis], cluster.lightHigh[axis]);
                include(light[axis] + placed.radius, cluster.lightLow[axis], cluster.lightHigh[axis]);
                include(placed.centre[2 * axis] - placed.radius, cluster.aboveLow[axis], cluster.aboveHigh[axis]);
                include(placed.centre[2 * axis] + placed.radius, cluster.aboveLow[axis], cluster.aboveHigh[axis]);
                if (counts)
                {
                    include(light[axis] - placed.radius, frameLow[axis], frameHigh[axis]);
                    include(light[axis] + placed.radius, frameLow[axis], frameHigh[axis]);
                }
            }
            for (int k = 0; counts && k < 3; ++k)
                if (k == 1 || !box.known)
                {
                    include(placed.centre[k] - placed.radius, box.low[k], box.high[k]);
                    include(placed.centre[k] + placed.radius, box.low[k], box.high[k]);
                }
        }
    }
    if (!(frameLow[0] <= frameHigh[0]))             // nothing stands on the ground
        frameLow[0] = frameLow[1] = frameHigh[0] = frameHigh[1] = 0.0f;
    for (int k = 0; k < 3; ++k)
        if (!(box.low[k] <= box.high[k]))
        {
            box.low[k] = -2000.0f;                  // no ground, and nothing on it
            box.high[k] = 2000.0f;
        }

    // Whoever stands at the edge of the ground still sees shadows as far as farRange.
    for (int k = 0; k < 3; k += 2)
    {
        box.low[k] -= kLongestRange;
        box.high[k] += kLongestRange;
    }
    box.low[1] -= kGroundSlack;
    box.high[1] += kGroundSlack + kSkyMargin;
    float depthHigh;
    boundsInLight(box.low, box.high, 2, g_level.depthLow, depthHigh);
    g_level.depthScale = 1.0f / (depthHigh - g_level.depthLow);
}

// Bytes of one geometry in the buffers.
size_t geometryBytes(const Share& share, size_t geom)
{
    if (share.mesh->m_materials[geom].empty())
        return 0;
    const StaticMeshMaterialList& materials = lodOf(share, geom);
    size_t result = 0;
    for (size_t m = 0; m < materials.size(); ++m)
        if (materials[m].m_alphaMode != 1u)
            result += materials[m].m_vertexCount * sizeof(Vertex)
                    + static_cast<size_t>(materials[m].m_primitiveCount) * 3 * sizeof(unsigned int);
    return result;
}

void addShares(const Placements& placements, size_t lod, std::vector<Share>& shares)
{
    for (Placements::const_iterator it = placements.begin(); it != placements.end(); ++it)
    {
        Share share = { it->first, &it->second, lod, 0, 0, false };
        for (size_t g = 0; g < it->first->m_materials.size(); ++g)
        {
            size_t places = 0;
            for (size_t p = 0; p < it->second.size(); ++p)
                places += uses(it->second[p], g);
            const size_t bytes = places ? geometryBytes(share, g) : 0;
            share.copied += places * bytes;
            share.once += bytes + places * sizeof(Instance);
        }
        shares.push_back(share);
    }
}

bool lighter(const Share& a, const Share& b)
{
    return a.copied < b.copied;
}

// Decides what is copied to its places and what is kept once, and answers the bytes of all of it. A copy takes no
// draw of its own, so the meshes that take the least copied are, up to kMostCopied.
size_t divide(const Placements& objects, size_t objectLod, const Placements& plants, size_t plantLod, std::vector<Share>& shares)
{
    shares.clear();
    addShares(objects, objectLod, shares);
    addShares(plants, plantLod, shares);
    std::stable_sort(shares.begin(), shares.end(), lighter);
    size_t copied = 0, result = 0;
    for (size_t i = 0; i < shares.size(); ++i)
    {
        Share& share = shares[i];
        share.instanced = kInstances && share.once < share.copied && copied + share.copied > kMostCopied;
        if (!share.instanced)
            copied += share.copied;
        result += share.instanced ? share.once : share.copied;
    }
    return result;
}

void buildLevel()
{
    LARGE_INTEGER frequency, start, end;
    ::QueryPerformanceFrequency(&frequency);
    ::QueryPerformanceCounter(&start);

    Placements objects, plants;
    gatherObjects(objects);
    if (objects.empty())
    {
        g_level = Level();
        return;                                     // no level yet
    }
    gatherPlants(plants);
    g_level.failed = true;                          // until the buffers are filled

    // Should a mod bring more meshes than fit, the level has to do with less: coarser plants, then none, then coarser objects.
    size_t objectLod = 0, plantLod = 1;             // a plant's shadow needs no more than its second level of detail
    std::vector<Share> shares;
    size_t bytes = divide(objects, objectLod, plants, plantLod, shares);
    if (bytes > kMostBytes)
    {
        const size_t whole = bytes;
        const char* without = "plants cast from their coarsest level of detail";
        plantLod = kCoarsest;
        bytes = divide(objects, objectLod, plants, plantLod, shares);
        if (bytes > kMostBytes)
        {
            without = "plants cast nothing";
            plants.clear();
            bytes = divide(objects, objectLod, plants, plantLod, shares);
            if (bytes > kMostBytes)
            {
                without = "plants cast nothing, objects cast from their coarsest level of detail";
                objectLod = kCoarsest;
                bytes = divide(objects, objectLod, plants, plantLod, shares);
            }
        }
        ::renddx9abi::logf("SunShadows: %u MB are more than %u: %s, %u MB are left%s", static_cast<unsigned int>(whole >> 20),
                           static_cast<unsigned int>(kMostBytes >> 20), without, static_cast<unsigned int>(bytes >> 20),
                           bytes > 2 * kMostBytes ? "; the maps stay off" : "");
        if (bytes > 2 * kMostBytes)
            return;
    }

    std::vector<Pending> pending;
    if (settings().groundCasts)
        addTerrain(pending);
    size_t plantCount = 0;
    for (Placements::const_iterator it = plants.begin(); it != plants.end(); ++it)
        plantCount += it->second.size();
    for (size_t i = 0; i < shares.size(); ++i)
    {
        if (shares[i].instanced)
            addInstances(shares[i], pending);
        else
            addCopies(shares[i], pending);
    }

    std::vector<const Pending*> order;
    size_t vertexCount = 0, indexCount = 0;
    for (size_t i = 0; i < pending.size(); ++i)
    {
        order.push_back(&pending[i]);
        vertexCount += pending[i].vertices.size();
        indexCount += pending[i].indices.size();
    }
    if (!indexCount || vertexCount > 0x3FFFFFFu || indexCount > 0xFFFFFFFu)
        return;
    std::stable_sort(order.begin(), order.end(), chunkOrder);

    IDirect3DDevice9* const d3d = device();
    void* vertices = 0;
    void* indices = 0;
    if (FAILED(d3d->CreateVertexBuffer(static_cast<UINT>(vertexCount * sizeof(Vertex)), D3DUSAGE_WRITEONLY, 0,
                                       D3DPOOL_MANAGED, &g_level.vertexBuffer, 0))
        || FAILED(d3d->CreateIndexBuffer(static_cast<UINT>(indexCount * 4), D3DUSAGE_WRITEONLY, D3DFMT_INDEX32,
                                         D3DPOOL_MANAGED, &g_level.indexBuffer, 0))
        || FAILED(g_level.vertexBuffer->Lock(0, 0, &vertices, 0))
        || FAILED(g_level.indexBuffer->Lock(0, 0, &indices, 0)))
    {
        ::renddx9abi::logf("SunShadows: no memory for %u vertices and %u indices; the maps stay off",
                           static_cast<unsigned int>(vertexCount), static_cast<unsigned int>(indexCount));
        return;
    }
    Vertex* const vertexOut = static_cast<Vertex*>(vertices);
    unsigned int* const indexOut = static_cast<unsigned int*>(indices);
    unsigned int firstVertex = 0, firstIndex = 0, textureCount = 0;
    const dx9rend::EngineTexture* last = 0;
    std::map<dx9rend::EngineTexture*, dx9rend::EngineTexture*> outlines;    // of the plants' textures
    for (size_t i = 0; i < order.size(); ++i)
    {
        const Pending& from = *order[i];
        std::memcpy(vertexOut + firstVertex, from.vertices.data(), from.vertices.size() * sizeof(Vertex));
        for (size_t k = 0; k < from.indices.size(); ++k)
            indexOut[firstIndex + k] = firstVertex + from.indices[k];
        Chunk chunk;
        std::memset(&chunk, 0, sizeof(chunk));
        chunk.texture = from.texture;
        if (from.leaves && from.texture)
        {
            if (!outlines.count(from.texture))
                outlines[from.texture] = outlineOf(from.texture);
            if (outlines[from.texture])
                chunk.texture = outlines[from.texture];
        }
        chunk.firstIndex = firstIndex;
        chunk.indexCount = static_cast<unsigned int>(from.indices.size());
        chunk.watched = from.watched;
        chunk.geomIndex = from.geomIndex;
        chunk.leaves = from.leaves;
        chunk.model = from.model;
        for (int axis = 0; axis < 3; ++axis)
        {
            chunk.low[axis] = 1.0e30f;
            chunk.high[axis] = -1.0e30f;
            for (size_t v = 0; v < from.vertices.size(); ++v)
            {
                chunk.low[axis] = std::min(chunk.low[axis], from.vertices[v].position[axis]);
                chunk.high[axis] = std::max(chunk.high[axis], from.vertices[v].position[axis]);
            }
        }
        g_level.chunks.push_back(chunk);
        if (chunk.texture && chunk.texture != last)
        {
            last = chunk.texture;
            ++textureCount;
            dx9rend::textureAddRef(chunk.texture);  // released by forgetLevel, by the same walk
        }
        firstVertex += static_cast<unsigned int>(from.vertices.size());
        firstIndex += chunk.indexCount;
    }
    g_level.vertexBuffer->Unlock();
    g_level.indexBuffer->Unlock();
    for (std::map<dx9rend::EngineTexture*, dx9rend::EngineTexture*>::iterator it = outlines.begin(); it != outlines.end(); ++it)
        if (it->second)
            dx9rend::textureReleaseRef(it->second);     // the chunks hold it now
    g_level.vertexCount = firstVertex;
    measureGround(g_level.extent);
    placeLevelInLight();
    g_level.failed = false;
    g_level.built = true;
    ::QueryPerformanceCounter(&end);
    ::renddx9abi::logf("SunShadows: the level's geometry took %.0f ms: %u meshes, %u plants, %u objects watched, "
                       "%u triangles, %u vertices, %u alpha textures, %u chunks; %u models at %u places are kept once; "
                       "%.1f MB, %.0f m deep",
                       1000.0 * static_cast<double>(end.QuadPart - start.QuadPart) / static_cast<double>(frequency.QuadPart),
                       static_cast<unsigned int>(objects.size()), static_cast<unsigned int>(plantCount),
                       static_cast<unsigned int>(g_level.watched.size()), firstIndex / 3, firstVertex, textureCount,
                       static_cast<unsigned int>(g_level.chunks.size()), static_cast<unsigned int>(g_level.models.size()),
                       static_cast<unsigned int>(g_level.instances.size()),
                       static_cast<double>(firstVertex * sizeof(Vertex) + firstIndex * sizeof(unsigned int)
                                           + g_level.instances.size() * sizeof(Instance)) / (1024.0 * 1024.0),
                       static_cast<double>(1.0f / g_level.depthScale));
}

// ---- the maps ----------------------------------------------------------------------------------------

bool deviceCanDraw()
{
    dx9rend::RendDX9Base* const base = static_cast<dx9rend::RendDX9Base*>(dx9rend::g_rendererBase);
    D3DDEVICE_CREATION_PARAMETERS created;
    D3DDISPLAYMODE mode;
    D3DCAPS9 caps;
    if (!base || !base->d3d9 || !base->device || FAILED(base->device->GetCreationParameters(&created))
        || FAILED(base->d3d9->GetAdapterDisplayMode(created.AdapterOrdinal, &mode))
        || FAILED(base->device->GetDeviceCaps(&caps)))
        return false;
    // A depth texture read through a sampler compares and filters by itself on every card that can create one.
    return caps.PixelShaderVersion >= D3DPS_VERSION(3, 0)
        && SUCCEEDED(base->d3d9->CheckDeviceFormat(created.AdapterOrdinal, created.DeviceType, mode.Format,
                                                   D3DUSAGE_DEPTHSTENCIL, D3DRTYPE_TEXTURE, kDepthFormat));
}

void releaseMaps()
{
    IDirect3DDevice9* const d3d = device();
    for (unsigned int i = 0; i < MapCount; ++i)
    {
        MapState& map = g_state.maps[i];
        if (d3d && map.texture)
            d3d->SetTexture(kFirstSampler + i, 0);
        releaseCom(map.depth);
        if (map.texture)
            dx9rend::textureReleaseRef(map.texture);
        map.texture = 0;
        map.valid = false;
    }
    releaseCom(g_state.colour);
    g_state.size = 0;
}

bool createMaps(int size)
{
    IDirect3DDevice9* const d3d = device();
    const UINT side = static_cast<UINT>(size);
    const int managed = dx9rend::textureManagerSwapManaged(0);
    bool ok = SUCCEEDED(d3d->CreateRenderTarget(side, side, kNoColour, D3DMULTISAMPLE_NONE, 0, FALSE, &g_state.colour, 0))
           || SUCCEEDED(d3d->CreateRenderTarget(side, side, D3DFMT_R5G6B5, D3DMULTISAMPLE_NONE, 0, FALSE, &g_state.colour, 0));
    for (int i = 0; ok && i < MapCount; ++i)
    {
        MapState& map = g_state.maps[i];
        map.texture = static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerCreateEmpty(
            side, side, kDepthFormat, 1, D3DUSAGE_DEPTHSTENCIL, 0));
        map.depth = map.texture ? dx9rend::textureGetLevelSurface(map.texture, 0, 0x7FFFFFFFu) : 0;
        ok = map.depth != 0;
    }
    dx9rend::textureManagerSwapManaged(managed);
    if (!ok)
    {
        releaseMaps();
        return false;
    }
    g_state.size = size;
    return true;
}

// Centres a map on a point, moved to a whole number of texels so that the edges of the shadows stand still
// while the camera moves; two at a time, for the squares openbf2_suncaster.fx draws leaves by.
void placeMap(Map which, const float* world, float halfSize)
{
    MapState& map = g_state.maps[which];
    float light[3];
    transformPoint(g_state.light, world, light);
    const float step = 2.0f * 2.0f * halfSize / static_cast<float>(g_state.size);
    map.halfSize = halfSize;
    for (int axis = 0; axis < 2; ++axis)
        map.centre[axis] = std::floor(light[axis] / step + 0.5f) * step;

    Mat4 projection = Mat4::getIdentity();
    projection.m[0] = projection.m[5] = 1.0f / halfSize;
    projection.m[10] = g_level.depthScale;
    projection.m[12] = -map.centre[0] / halfSize;
    projection.m[13] = -map.centre[1] / halfSize;
    projection.m[14] = -g_level.depthLow * g_level.depthScale;
    map.viewProjection.fullMult(g_state.light, projection);
}

// Has the part of the level's map around a watched object drawn again.
void markStale(int watched)
{
    MapState& map = g_state.maps[LevelMap];
    if (!map.stale)
    {
        map.staleLow[0] = map.staleLow[1] = 1.0e30f;
        map.staleHigh[0] = map.staleHigh[1] = -1.0e30f;
    }
    map.stale = true;
    for (size_t i = 0; i < g_level.chunks.size(); ++i)
        for (int axis = 0; axis < 2 && g_level.chunks[i].model < 0 && g_level.chunks[i].watched == watched; ++axis)
        {
            include(g_level.chunks[i].lightLow[axis], map.staleLow[axis], map.staleHigh[axis]);
            include(g_level.chunks[i].lightHigh[axis], map.staleLow[axis], map.staleHigh[axis]);
            include(g_level.chunks[i].low[2 * axis], g_state.changedLow[axis], g_state.changedHigh[axis]);
            include(g_level.chunks[i].high[2 * axis], g_state.changedLow[axis], g_state.changedHigh[axis]);
        }
    for (size_t i = 0; i < g_level.placed.size(); ++i)
        for (int axis = 0; axis < 2 && g_level.placed[i].watched == watched; ++axis)
        {
            include(g_level.placed[i].light[axis] - g_level.placed[i].radius, map.staleLow[axis], map.staleHigh[axis]);
            include(g_level.placed[i].light[axis] + g_level.placed[i].radius, map.staleLow[axis], map.staleHigh[axis]);
            include(g_level.placed[i].centre[2 * axis] - g_level.placed[i].radius, g_state.changedLow[axis], g_state.changedHigh[axis]);
            include(g_level.placed[i].centre[2 * axis] + g_level.placed[i].radius, g_state.changedLow[axis], g_state.changedHigh[axis]);
        }
}

// Asks which of the watched objects still stand, now and then: an object that is gone must not be read.
void updateWatched()
{
    if (g_level.watched.empty() || g_state.frame % 32u != 0u)
        return;
    std::vector<world::IObject*> objects;
    gatherDestroyables(objects);
    std::vector<int> shown(g_level.watched.size(), -1);
    for (size_t i = 0; i < objects.size(); ++i)
    {
        const std::unordered_map<world::IObject*, int>::const_iterator known = g_level.watchedIndex.find(objects[i]);
        if (known == g_level.watchedIndex.end())
            continue;
        const float* const place = objects[i]->getAbsoluteTransformation().m + 12;
        if (std::memcmp(place, g_level.watched[known->second].place, sizeof(g_level.watched[0].place)) == 0)
            shown[known->second] = shownGeometry(objects[i]);
    }
    for (size_t i = 0; i < shown.size(); ++i)
        if (shown[i] != g_level.watched[i].shown)
        {
            g_level.watched[i].shown = shown[i];
            markStale(static_cast<int>(i));
            ++g_state.levelChanges;
        }
}

// How far shadows reach: as asked for, and further where the level is seen further, in steps of a quarter.
float rangeOf(const Settings& wanted, float nearRange)
{
    float grown = 1.0f;
    if (wanted.growsWithView)
    {
        const Vec4 none = { 0.0f, 0.0f, 0.0f, 0.0f };
        const float seen = ::dice::hfe::settings->Vec4Get(std::string("GSFogStartEndAndBase"), none).y;
        grown = clamped(0.25f * std::floor(4.0f * seen / kUsualView + 0.5f), 1.0f, 10.0f);
    }
    return clamped(wanted.farRange * grown, 1.5f * nearRange, kLongestRange);
}

// Puts the instances that lie between `low` and `high` across the light into the instance buffer, model after model,
// and answers where the first one is. Without room for them the map goes without. `above`: along x and z instead.
unsigned int placeInstances(const float* low, const float* high, bool above)
{
    std::vector<std::pair<unsigned int, unsigned int> > runs;   // first and count
    unsigned int total = 0;
    for (size_t m = 0; m < g_level.models.size(); ++m)
    {
        Model& model = g_level.models[m];
        model.firstShown = total;
        for (unsigned int c = model.firstCluster; c < model.firstCluster + model.clusterCount; ++c)
        {
            const Cluster& cluster = g_level.clusters[c];
            const float* const least = above ? cluster.aboveLow : cluster.lightLow;
            const float* const most = above ? cluster.aboveHigh : cluster.lightHigh;
            if (least[0] >= high[0] || most[0] <= low[0] || least[1] >= high[1] || most[1] <= low[1])
                continue;
            for (unsigned int i = cluster.first; i < cluster.first + cluster.count; ++i)
            {
                const Placed& placed = g_level.placed[i];
                const float place[2] = { above ? placed.centre[0] : placed.light[0], above ? placed.centre[2] : placed.light[1] };
                if (place[0] - placed.radius >= high[0] || place[0] + placed.radius <= low[0]
                    || place[1] - placed.radius >= high[1] || place[1] + placed.radius <= low[1]
                    || (placed.watched >= 0 && g_level.watched[placed.watched].shown != placed.geomIndex))
                    continue;
                if (!runs.empty() && runs.back().first + runs.back().second == i)
                    ++runs.back().second;
                else
                    runs.push_back(std::make_pair(i, 1u));
                ++total;
            }
        }
        model.shownCount = total - model.firstShown;
    }
    if (!total)
        return 0;
    if (g_state.instanceRoom < total)
    {
        releaseCom(g_state.instanceBuffer);
        g_state.instanceNext = 0;
        g_state.instanceRoom = 2 * static_cast<unsigned int>(g_level.instances.size());
        if (FAILED(device()->CreateVertexBuffer(g_state.instanceRoom * sizeof(Instance), D3DUSAGE_WRITEONLY | D3DUSAGE_DYNAMIC,
                                                0, D3DPOOL_DEFAULT, &g_state.instanceBuffer, 0)))
            g_state.instanceBuffer = 0;
    }
    if (g_state.instanceNext + total > g_state.instanceRoom)
        g_state.instanceNext = 0;
    const unsigned int first = g_state.instanceNext;
    void* memory = 0;
    if (!g_state.instanceBuffer
        || FAILED(g_state.instanceBuffer->Lock(first * sizeof(Instance), total * sizeof(Instance), &memory,
                                               first ? D3DLOCK_NOOVERWRITE : D3DLOCK_DISCARD)))
    {
        ::renddx9abi::logf("SunShadows: no memory for the places of %u objects; they cast nothing", total);
        g_state.instanceRoom = 0;
        for (size_t m = 0; m < g_level.models.size(); ++m)
            g_level.models[m].shownCount = 0;
        return 0;
    }
    Instance* out = static_cast<Instance*>(memory);
    for (size_t i = 0; i < runs.size(); ++i)
    {
        std::memcpy(out, &g_level.instances[runs[i].first], runs[i].second * sizeof(Instance));
        out += runs[i].second;
    }
    g_state.instanceBuffer->Unlock();
    g_state.instanceNext = first + total;
    return first;
}

// Draws triangles once, or once for each instance shown of the model they belong to.
void drawRun(unsigned int first, unsigned int count, int model, unsigned int firstInstance)
{
    if (model < 0)
    {
        dx9rend::rendererDrawIndexedPrimitive(count / 3, D3DPT_TRIANGLELIST, 0, 0, g_level.vertexCount, first);
        return;
    }
    const unsigned int times = g_level.models[model].shownCount;
    dx9rend::stateManagerSetStreamSource(1, g_state.instanceBuffer,
                                         (firstInstance + g_level.models[model].firstShown) * sizeof(Instance), sizeof(Instance));
    device()->SetStreamSourceFreq(0, D3DSTREAMSOURCE_INDEXEDDATA | times);
    device()->SetStreamSourceFreq(1, D3DSTREAMSOURCE_INSTANCEDATA | 1u);
    dx9rend::rendererDrawIndexedPrimitive(count / 3, D3DPT_TRIANGLELIST, 0, 0, g_level.vertexCount, first);
    unsigned char* const stats = static_cast<dx9rend::RendDX9Base*>(dx9rend::g_rendererBase)->renderStats;
    if (stats[644])                                 // the draw above counted the triangles of one
    {
        *reinterpret_cast<unsigned int*>(stats + 456) += (times - 1) * (count / 3);
        *reinterpret_cast<unsigned int*>(stats + 448) += (times - 1) * (count / 3);
    }
}

} // anonymous namespace

Settings& settings()
{
    static Settings value = { false, 4096, 80.0f, 300.0f, 100.0f, 3, 8.0f, false, true };
    return value;
}

bool possible()
{
    if (!g_state.checked && ::dice::hfe::fileManager && device())
    {
        g_state.checked = true;
        g_state.shadersRead = ::renddx9abi::engineFileExists("shaders/openbf2_sunshadows.fxh");
        g_state.deviceAble = g_state.shadersRead && deviceCanDraw();
        ::renddx9abi::logf("SunShadows: %s", !g_state.shadersRead ? "the shaders in use do not read the maps"
                           : g_state.deviceAble ? "ready" : "the graphics card cannot read a depth texture");
    }
    return g_state.deviceAble;
}

bool supported() { return possible() && !g_state.aside; }
void shadersChosen() { g_state.aside = possible() && !::renddx9abi::engineFileExists("shaders/openbf2_sunshadows.fxh"); }

bool active()
{
    return g_state.activeNow;
}

float farRange()
{
    return g_state.farRange;
}

bool holdLevel()
{
    return g_state.activeNow && g_state.levelNow;
}

const Mat4& lightSpace()
{
    return g_state.light;
}

const Mat4& viewProjection(Map map)
{
    return g_state.maps[map].viewProjection;
}

bool due(Map map)
{
    return g_state.due[map];
}

namespace {

// The maps in the wanted size, or in the largest the card has room for.
bool readyMaps()
{
    const int wanted = settings().size;
    int size = wanted >= 6144 ? 8192 : wanted >= 3072 ? 4096 : wanted >= 1536 ? 2048 : 1024;
    size = std::min(size, g_state.mostSize);
    while (size != g_state.size)
    {
        releaseMaps();
        if (size < 1024)
            return false;
        if (createMaps(size))
            break;
        size /= 2;
        g_state.mostSize = size < 1024 ? 0 : size;
        ::renddx9abi::logf(size < 1024 ? "SunShadows: no memory for three maps of 1024 texels; there are no shadows"
                                       : "SunShadows: no memory for three maps of %d texels; half of it is tried", size * 2);
    }
    return g_state.size != 0;
}

bool readyEffect()
{
    if (!g_state.effect)
    {
        g_state.effect = static_cast<dx9rend::Effect*>(
            dx9rend::shaderManagerGetEffect(dx9rend::g_shaderManager, "shaders/openbf2_suncaster"));
        const D3DVERTEXELEMENT9 elements[] = {
            { 0, 0, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0 },
            { 0, 12, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0 },
            D3DDECL_END()
        };
        g_state.declaration = dx9rend::vertexDeclarationCreate(elements);
        const D3DVERTEXELEMENT9 instanced[] = {
            elements[0], elements[1],
            { 1, 0, D3DDECLTYPE_FLOAT4, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 1 },
            { 1, 16, D3DDECLTYPE_FLOAT4, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 2 },
            { 1, 32, D3DDECLTYPE_FLOAT4, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 3 },
            D3DDECL_END()
        };
        g_state.instanceDeclaration = dx9rend::vertexDeclarationCreate(instanced);
    }
    return g_state.effect && g_state.declaration && g_state.instanceDeclaration && dx9rend::effectD3dxHandle(g_state.effect);
}

bool readyLevel()
{
    if (!g_level.built && !g_level.failed)
        buildLevel();
    return g_level.built && !g_level.failed;
}

} // anonymous namespace

void prepareLevel()
{
    if (!supported())
        return;
    if (settings().enabled)
        readyLevel();
    readyMaps();
    readyEffect();
}

bool begin(const Mat4& camera, const Vec3& sun, float shippedRange)
{
    if (!supported())
        return false;
    const Settings& wanted = settings();
    ++g_state.serial;
    g_state.constants[3][3] = 0.0f;                 // off, until the maps are drawn
    g_state.activeNow = false;
    if (sun.x != g_state.sun.x || sun.y != g_state.sun.y || sun.z != g_state.sun.z)
    {
        placeLight(sun);
        placeLevelInLight();
        for (int i = 0; i < MapCount; ++i)
            g_state.maps[i].valid = false;
    }
    // Without the level, moving objects keep the shadows of the retail game.
    const bool levelBefore = g_state.levelNow;
    g_state.levelNow = wanted.enabled && readyLevel();
    if (g_state.levelNow != levelBefore)
        for (int i = 0; i < MapCount; ++i)
            g_state.maps[i].valid = false;
    if (!g_state.levelNow && !g_level.extent.known)
    {
        measureGround(g_level.extent);              // the depth of the maps, which a level read before has set
        placeLevelInLight();
    }
    if (!readyMaps() || !readyEffect())
        return false;

    ++g_state.frame;
    if (g_state.levelNow)
        updateWatched();

    // Both maps reach further ahead than behind; the corners they miss belong to the next map.
    const float nearRange = clamped(g_state.levelNow ? wanted.nearRange : shippedRange, 20.0f, 200.0f);
    const float farRange = g_state.farRange = rangeOf(wanted, nearRange);
    const float* const eye = camera.m + 12;
    const float length = std::sqrt(camera.m[8] * camera.m[8] + camera.m[10] * camera.m[10]);
    const float aheadX = length > 1.0e-3f ? camera.m[8] / length : 0.0f;
    const float aheadZ = length > 1.0e-3f ? camera.m[10] / length : 0.0f;
    const float nearCentre[3] = { eye[0] + aheadX * 0.35f * nearRange, eye[1], eye[2] + aheadZ * 0.35f * nearRange };
    placeMap(NearMap, nearCentre, 0.65f * nearRange);
    g_state.due[NearMap] = true;

    const MapState& farMap = g_state.maps[FarMap];
    const unsigned int interval = static_cast<unsigned int>(std::max(1, std::min(wanted.farInterval, 10)));
    g_state.due[FarMap] = g_state.levelNow && (!farMap.valid || g_state.frame - farMap.drawnFrame >= interval);
    if (g_state.due[FarMap])
    {
        const float farCentre[3] = { eye[0] + aheadX * 0.35f * farRange, eye[1], eye[2] + aheadZ * 0.35f * farRange };
        placeMap(FarMap, farCentre, 0.65f * farRange);
    }

    MapState& levelMap = g_state.maps[LevelMap];
    g_state.due[LevelMap] = g_state.levelNow && (!levelMap.valid || levelMap.stale);
    if (g_state.due[LevelMap] && !levelMap.valid)
    {
        const float* const low = g_level.frameLow;
        const float* const high = g_level.frameHigh;
        const float middle[2] = { 0.5f * (low[0] + high[0]), 0.5f * (low[1] + high[1]) };
        float world[3];
        for (int k = 0; k < 3; ++k)                 // back from the light's axes to the world's
            world[k] = middle[0] * g_state.light.m[4 * k] + middle[1] * g_state.light.m[4 * k + 1];
        placeMap(LevelMap, world, 0.5f * std::max(high[0] - low[0], high[1] - low[1]) + 8.0f);
    }
    for (unsigned int i = 0; i < MapCount; ++i)
    {
        device()->SetTexture(kFirstSampler + i, 0);
        dx9rend::stateManagerUnbindTexture(g_state.maps[i].texture->baseTexture);
    }
    g_state.activeNow = true;
    return true;
}

namespace {

// What stands between `low` and `high`, into the depth buffer that is bound. `above`: they are along x and z, not across the light.
void drawGeometry(const Mat4& viewProjection, const float* low, const float* high, bool above, float texel, float depthScale)
{
    const unsigned int firstInstance = placeInstances(low, high, above);

    dx9rend::stateManagerPush();
    dx9rend::stateManagerSetStreamSource(0, g_level.vertexBuffer, 0, sizeof(Vertex));
    dx9rend::stateManagerSetIndices(g_level.indexBuffer);
    dx9rend::vertexDeclarationBind(g_state.declaration);
    dx9rend::ShaderParameter* const matrix =
        dx9rend::effectGetShaderParameterBorrowedTyped(g_state.effect, std::string("SunCasterMatrix"));
    dx9rend::ShaderParameter* const texture =
        dx9rend::effectGetShaderParameterBorrowedTyped(g_state.effect, std::string("SunCasterTexture"));
    dx9rend::ShaderParameter* const cut =
        dx9rend::effectGetShaderParameterBorrowedTyped(g_state.effect, std::string("SunCasterCut"));
    // openbf2_suncaster.fx: the least and the most of a texture that must be solid, first and last; between them
    // the texels to look around and the steepest slope in depth per texel.
    const float plain[4] = { 0.5f, 0.0f, 1.0f, 0.5f };
    const float leaf[4] = { 0.08f, std::max(1.0f, kLeafSpread / texel), kLeafSlope * texel * depthScale, 0.5f };
    ID3DXEffect* const raw = static_cast<ID3DXEffect*>(dx9rend::effectD3dxHandle(g_state.effect));
    matrix->setValue(&viewProjection, 0);
    dx9rend::effectBegin(g_state.effect);

    const dx9rend::EngineTexture* bound = 0;
    bool leaves = false;
    int pass = -1, model = -1;
    unsigned int first = 0, count = 0;
    for (size_t i = 0; i <= g_level.chunks.size(); ++i)
    {
        const Chunk* const chunk = i < g_level.chunks.size() ? &g_level.chunks[i] : 0;
        if (chunk && chunk->model >= 0 && !g_level.models[chunk->model].shownCount)
            continue;
        if (chunk && chunk->model < 0)
        {
            const float least[2] = { above ? chunk->low[0] : chunk->lightLow[0], above ? chunk->low[2] : chunk->lightLow[1] };
            const float most[2] = { above ? chunk->high[0] : chunk->lightHigh[0], above ? chunk->high[2] : chunk->lightHigh[1] };
            if (least[0] >= high[0] || most[0] <= low[0] || least[1] >= high[1] || most[1] <= low[1]
                || (chunk->watched >= 0 && g_level.watched[chunk->watched].shown != chunk->geomIndex))
                continue;
        }
        if (chunk && count && chunk->texture == bound && chunk->leaves == leaves && chunk->model == model
            && chunk->firstIndex == first + count)
        {
            count += chunk->indexCount;
            continue;
        }
        if (count)
            drawRun(first, count, model, firstInstance);
        if (!chunk)
            break;
        if (chunk->model >= 0 && model < 0)         // they come last
            dx9rend::vertexDeclarationBind(g_state.instanceDeclaration);
        first = chunk->firstIndex;
        count = chunk->indexCount;
        const int needed = (chunk->texture ? 1 : 0) + (chunk->model >= 0 ? 2 : 0);
        const bool changed = chunk->texture && (chunk->texture != bound || chunk->leaves != leaves);
        if (changed)
        {
            texture->setValue(chunk->texture, 0);
            cut->setValue(chunk->leaves ? leaf : plain, 0);
        }
        if (needed != pass)
        {
            pass = needed;
            dx9rend::effectBeginPass(g_state.effect, static_cast<unsigned int>(pass));
        }
        else if (changed)
            raw->CommitChanges();
        bound = chunk->texture;
        leaves = chunk->leaves;
        model = chunk->model;
    }
    dx9rend::effectEnd(g_state.effect);
    if (model >= 0)
    {
        device()->SetStreamSourceFreq(0, 1u);
        device()->SetStreamSourceFreq(1, 1u);
        dx9rend::stateManagerSetStreamSource(1, 0, 0, 0);
    }
    dx9rend::stateManagerPop();
}

} // anonymous namespace

void drawLevel(Map which)
{
    MapState& map = g_state.maps[which];
    dx9rend::stateManagerSetRenderTarget(0, g_state.colour);
    dx9rend::stateManagerSetDepthStencilSurface(map.depth);
    const float texel = 2.0f * map.halfSize / static_cast<float>(g_state.size);
    float low[2] = { map.centre[0] - map.halfSize, map.centre[1] - map.halfSize };
    float high[2] = { map.centre[0] + map.halfSize, map.centre[1] + map.halfSize };
    RECT inside = { kInset, kInset, g_state.size - kInset, g_state.size - kInset };
    if (which == LevelMap && map.valid && map.stale)    // a part of it: whole texels, with some to spare
    {
        const float left = (map.staleLow[0] - low[0]) / texel, right = (map.staleHigh[0] - low[0]) / texel;
        const float top = (high[1] - map.staleHigh[1]) / texel, bottom = (high[1] - map.staleLow[1]) / texel;
        const float size = static_cast<float>(g_state.size);
        inside.left = std::max(inside.left, static_cast<LONG>(clamped(left - 4.0f, 0.0f, size)));
        inside.top = std::max(inside.top, static_cast<LONG>(clamped(top - 4.0f, 0.0f, size)));
        inside.right = std::min(inside.right, static_cast<LONG>(clamped(right + 4.0f, 0.0f, size)));
        inside.bottom = std::min(inside.bottom, static_cast<LONG>(clamped(bottom + 4.0f, 0.0f, size)));
        map.stale = false;
        if (inside.left >= inside.right || inside.top >= inside.bottom)
            return;
        for (int axis = 0; axis < 2; ++axis)
        {
            low[axis] = std::max(low[axis], map.staleLow[axis] - 6.0f * texel);
            high[axis] = std::min(high[axis], map.staleHigh[axis] + 6.0f * texel);
        }
        const D3DRECT part = { inside.left, inside.top, inside.right, inside.bottom };
        dx9rend::stateManagerClear(D3DCLEAR_ZBUFFER, 0xFFFFFFFFu, 1.0f, 0, 1, &part);
    }
    else
    {
        map.stale = false;
        dx9rend::stateManagerClear(D3DCLEAR_ZBUFFER, 0xFFFFFFFFu, 1.0f, 0);
    }
    // The slope term is in units of the depth's change over one texel, so one value suits the three maps.
    const float bias[2] = { 0.02f * g_level.depthScale, 2.5f };
    unsigned int bits[2];
    std::memcpy(bits, bias, sizeof(bits));
    dx9rend::stateManagerSetRenderState(D3DRS_DEPTHBIAS, bits[0]);
    dx9rend::stateManagerSetRenderState(D3DRS_SLOPESCALEDEPTHBIAS, bits[1]);
    device()->SetScissorRect(&inside);
    if (!g_state.levelNow)
    {
        map.valid = true;
        map.drawnFrame = g_state.frame;
        return;
    }
    drawGeometry(map.viewProjection, low, high, false, texel, g_level.depthScale);
    map.valid = true;
    map.drawnFrame = g_state.frame;
}

bool casts(Map which, const Vec3& centre, float radius)
{
    float light[3];
    transformPoint(g_state.light, &centre.x, light);
    const MapState& map = g_state.maps[which];
    for (int axis = 0; axis < 2; ++axis)
        if (std::fabs(light[axis] - map.centre[axis]) > map.halfSize + radius)
            return false;
    if (which != FarMap)
        return true;
    // The shaders read the near map up to 0.92 of its half size (openbf2_sunshadows.fxh); it moves on before
    // the far one is drawn again.
    const MapState& nearMap = g_state.maps[NearMap];
    for (int axis = 0; axis < 2; ++axis)
        if (std::fabs(light[axis] - nearMap.centre[axis]) + radius > 0.8f * nearMap.halfSize)
            return true;
    return false;
}

// [CHOSEN, not recovered] docs/weather.md
bool drawFromAbove(const Mat4& viewProjection, const float* low, const float* high, float texel, float depthScale)
{
    if (!readyFromAbove())              // with the shadows of the level switched off too
        return false;
    const float bias[2] = { 0.02f * depthScale, 1.0f };
    unsigned int bits[2];
    std::memcpy(bits, bias, sizeof(bits));
    dx9rend::stateManagerSetRenderState(D3DRS_DEPTHBIAS, bits[0]);
    dx9rend::stateManagerSetRenderState(D3DRS_SLOPESCALEDEPTHBIAS, bits[1]);
    drawGeometry(viewProjection, low, high, true, texel, depthScale);
    return true;
}

bool readyFromAbove()
{
    return supported() && readyEffect() && readyLevel();
}

bool groundOf(float* low, float* high)
{
    if (!g_level.extent.known)
        return false;
    for (int k = 0; k < 3; ++k)
    {
        low[k] = g_level.extent.low[k];
        high[k] = g_level.extent.high[k];
    }
    for (size_t i = 0; i < g_level.chunks.size(); ++i)
        if (g_level.chunks[i].model < 0)
            high[1] = std::max(high[1], g_level.chunks[i].high[1]);
    for (size_t i = 0; i < g_level.placed.size(); ++i)
        high[1] = std::max(high[1], g_level.placed[i].centre[1] + g_level.placed[i].radius);
    return true;
}

unsigned int changesOfLevel()
{
    return g_state.levelChanges;
}

bool changedArea(float* low, float* high)
{
    const bool any = g_state.changedLow[0] <= g_state.changedHigh[0];
    for (int axis = 0; axis < 2; ++axis)
    {
        low[axis] = g_state.changedLow[axis];
        high[axis] = g_state.changedHigh[axis];
        g_state.changedLow[axis] = 1.0e30f;
        g_state.changedHigh[axis] = -1.0e30f;
    }
    return any;
}

// The matrix a shader written for the shipped map reads this one with: world position to coordinates and depth.
Mat4 receiver(Map map)
{
    const float halfTexel = 0.5f / static_cast<float>(g_state.size);
    Mat4 bias = Mat4::getIdentity();
    bias.m[0] = 0.5f;
    bias.m[5] = -0.5f;
    bias.m[12] = bias.m[13] = 0.5f + halfTexel;
    Mat4 result = Mat4::getIdentity();
    result.fullMult(g_state.maps[map].viewProjection, bias);
    result.m[14] += kShippedBias - kShippedMargin * g_level.depthScale;
    return result;
}

void fillRecord(LightShadowRecord& record)
{
    const MapState& nearMap = g_state.maps[NearMap];
    for (int i = 0; i < 3; ++i)
        record.matrices[i] = nearMap.viewProjection;
    for (int i = 3; i < 8; ++i)
        record.matrices[i] = receiver(NearMap);
    record.matrices[8] = Mat4::getIdentity();
    record.atlasBounds[0] = record.atlasBounds[1] = 0.0f;
    record.atlasBounds[2] = record.atlasBounds[3] = 1.0f;

    Mat4 basis = Mat4::getIdentity();
    const float* const m = g_state.light.m;
    for (int k = 0; k < 3; ++k)
    {
        basis.m[k] = m[4 * k];
        basis.m[4 + k] = m[4 * k + 1];
        basis.m[8 + k] = m[4 * k + 2];
        basis.m[12 + k] = nearMap.centre[0] * m[4 * k] + nearMap.centre[1] * m[4 * k + 1]
                        + g_level.depthLow * m[4 * k + 2];
    }
    rendmath::frustumSetOrtho(record.frustum, 2.0f * nearMap.halfSize, 2.0f * nearMap.halfSize, 0.01f,
                              1.0f / g_level.depthScale, basis);
}

dx9rend::EngineTexture* nearTexture()
{
    return g_state.activeNow ? g_state.maps[NearMap].texture : 0;
}

Map waterMap()
{
    return g_state.levelNow ? FarMap : NearMap;
}

dx9rend::EngineTexture* waterTexture()
{
    return g_state.activeNow ? g_state.maps[waterMap()].texture : 0;
}

void finish()
{
    const float* const m = g_state.light.m;
    float (&c)[kConstantCount][4] = g_state.constants;
    for (int axis = 0; axis < 3; ++axis)
        for (int k = 0; k < 4; ++k)
            c[axis][k] = m[4 * k + axis];
    c[3][0] = g_level.depthScale;
    c[3][1] = -g_level.depthLow * g_level.depthScale;
    c[3][2] = 1.0f / static_cast<float>(g_state.size);
    c[3][3] = g_state.levelNow ? 1.0f : 2.0f;
    const float halfTexel = 0.5f / static_cast<float>(g_state.size);
    for (int i = 0; i < MapCount; ++i)
    {
        const MapState& map = g_state.maps[i];
        c[4 + i][0] = 0.5f / map.halfSize;
        c[4 + i][1] = -0.5f / map.halfSize;
        c[4 + i][2] = 0.5f + halfTexel - 0.5f * map.centre[0] / map.halfSize;
        c[4 + i][3] = 0.5f + halfTexel + 0.5f * map.centre[1] / map.halfSize;
    }
    c[7][0] = clamped(settings().lightmapGate, 0.0f, 1000.0f);
    c[7][1] = c[7][0] > 0.0f ? 0.0f : 1.0f;
    ++g_state.serial;

    IDirect3DDevice9* const d3d = device();
    for (unsigned int i = 0; i < MapCount; ++i)
    {
        const unsigned int stage = kFirstSampler + i;
        d3d->SetTexture(stage, g_state.maps[i].texture->baseTexture);
        d3d->SetSamplerState(stage, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
        d3d->SetSamplerState(stage, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
        d3d->SetSamplerState(stage, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
        d3d->SetSamplerState(stage, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
        d3d->SetSamplerState(stage, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    }
}

void applyTo(void* d3dxEffect)
{
    if (!g_state.deviceAble || !d3dxEffect)
        return;
    unsigned int& serial = g_state.applied[d3dxEffect];
    if (serial == g_state.serial)
        return;
    serial = g_state.serial;
    static_cast<ID3DXEffect*>(d3dxEffect)->SetVectorArray(
        "SunData", reinterpret_cast<const D3DXVECTOR4*>(&g_state.constants[0][0]), kConstantCount);
}

void forgetLevel()
{
    releaseCom(g_level.vertexBuffer);
    releaseCom(g_level.indexBuffer);
    const dx9rend::EngineTexture* last = 0;
    for (size_t i = 0; i < g_level.chunks.size(); ++i)
        if (g_level.chunks[i].texture && g_level.chunks[i].texture != last)
        {
            last = g_level.chunks[i].texture;
            dx9rend::EngineTexture* texture = g_level.chunks[i].texture;
            dx9rend::textureReleaseRef(texture);
        }
    g_level = Level();
    ++g_state.levelChanges;
    for (int i = 0; i < MapCount; ++i)
        g_state.maps[i].valid = g_state.maps[i].stale = false;
    releaseCom(g_state.instanceBuffer);             // the next level may need less
    g_state.instanceRoom = 0;
    g_state.activeNow = false;
    g_state.mostSize = 8192;
    g_state.applied.clear();
}

void releaseDeviceObjects()
{
    releaseMaps();
    if (g_state.effect)
        dx9rend::effectRelease(g_state.effect);
    if (g_state.declaration)
        dx9rend::vertexDeclarationRelease(g_state.declaration);
    if (g_state.instanceDeclaration)
        dx9rend::vertexDeclarationRelease(g_state.instanceDeclaration);
    releaseCom(g_state.instanceBuffer);
    g_state.instanceRoom = 0;
    g_state.effect = 0;
    g_state.declaration = 0;
    g_state.instanceDeclaration = 0;
    g_state.activeNow = false;
    g_state.applied.clear();
}

} // namespace sunshadows
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
