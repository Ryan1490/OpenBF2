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
const float        kDepthReach      = 3000.0f;  // metres along the light on each side of the world's centre
const size_t       kMostTriangles   = 5000000;  // of a level, about 250 MB on the card and as much in memory
const size_t       kCoarsest        = 0x7FFFFFFF;
const float        kLeafSpread      = 0.2f;     // metres of a crown's outline: narrower, the teeth of its leaves show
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
    bool                    leaves;         // of a plant: see kLeafAlpha
};

// An object that can be destroyed. Its geometries are all in the buffers; the one it shows is drawn.
struct Watched
{
    float place[3];
    int   shown;                            // geometry index, or -1 while the object is hidden or gone
};

struct Level
{
    Level() : built(false), failed(false), vertexBuffer(0), indexBuffer(0), vertexCount(0) {}

    bool                     built;
    bool                     failed;
    IDirect3DVertexBuffer9*  vertexBuffer;
    IDirect3DIndexBuffer9*   indexBuffer;
    unsigned int             vertexCount;
    std::vector<Chunk>       chunks;        // by texture, then by cell
    std::vector<Watched>     watched;
    std::unordered_map<world::IObject*, int> watchedIndex;
};

struct MapState
{
    MapState() : texture(0), depth(0), valid(false), drawnFrame(0), halfSize(1.0f)
    {
        centre[0] = centre[1] = 0.0f;
        viewProjection = Mat4::getIdentity();
    }

    dx9rend::EngineTexture* texture;
    IDirect3DSurface9*      depth;
    bool                    valid;          // holds a drawn map
    unsigned int            drawnFrame;
    float                   centre[2];      // across the light, metres
    float                   halfSize;
    Mat4                    viewProjection;
};

struct State
{
    State() : checked(false), shadersRead(false), deviceAble(false), activeNow(false), levelNow(false), frame(0), size(0), mostSize(8192),
              colour(0), effect(0), declaration(0), serial(0)
    {
        light = Mat4::getIdentity();
        sun.x = 0.0f;
        sun.y = -1.0f;
        sun.z = 0.0f;
        due[0] = due[1] = due[2] = false;
        std::memset(constants, 0, sizeof(constants));
    }

    bool                checked;
    bool                shadersRead;
    bool                deviceAble;
    bool                activeNow;
    bool                levelNow;           // the maps of this frame hold the level
    unsigned int        frame;
    int                 size;
    int                 mostSize;           // the card had no room for more in this level; 0 for none at all
    MapState            maps[MapCount];
    bool                due[MapCount];
    IDirect3DSurface9*  colour;
    dx9rend::Effect*    effect;
    void*               declaration;
    Mat4                light;              // world to light axes, metres
    Vec3                sun;
    float               constants[kConstantCount][4];
    unsigned int        serial;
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

void addMesh(StaticMeshTemplate* mesh, const std::vector<Placement>& placements, size_t lodWanted,
             std::vector<Pending>& pending)
{
    MeshReader reader(mesh);
    if (!reader.ok())
        return;
    const StaticMeshMaterialTree& geoms = mesh->m_materials;
    for (size_t p = 0; p < placements.size(); ++p)
    {
        const Placement& placement = placements[p];
        for (size_t g = 0; g < geoms.size(); ++g)
        {
            if (geoms[g].empty() || (placement.geomIndex >= 0 && static_cast<size_t>(placement.geomIndex) != g))
                continue;
            const StaticMeshMaterialList& materials = geoms[g][std::min(lodWanted, geoms[g].size() - 1)];
            Pending solid;
            solid.texture = 0;
            solid.cell = cellOf(placement.transform.m[12], placement.transform.m[14]);
            solid.watched = placement.watched;
            solid.geomIndex = static_cast<int>(g);
            solid.leaves = false;
            for (size_t m = 0; m < materials.size(); ++m)
            {
                const StaticMeshMaterial& material = materials[m];
                if (material.m_alphaMode == 1u || !material.m_primitiveCount || !material.m_shaderMaterial)
                    continue;                                       // glass and the like cast nothing
                if (material.m_alphaMode != 2u)
                {
                    reader.add(material, false, placement.transform, solid);
                    continue;
                }
                Pending cut;
                cut.texture = static_cast<dx9rend::EngineTexture*>(
                    material.m_shaderMaterial->textures[reader.usesDetailAlpha(material) ? 2 : 1]);
                cut.cell = solid.cell;
                cut.watched = solid.watched;
                cut.geomIndex = solid.geomIndex;
                cut.leaves = placement.plant;
                reader.add(material, cut.texture != 0, placement.transform, cut);
                if (!cut.indices.empty())
                    pending.push_back(std::move(cut));
            }
            if (!solid.indices.empty())
                pending.push_back(std::move(solid));
        }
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

// A coarse copy of the ground, sunk below it: hills shade what lies behind them, and no ground shades itself.
void addTerrain(std::vector<Pending>& pending)
{
    IBase* const found = ::dice::hfe::classManager->getSingleton(::renddx9abi::HostString("HeightmapCluster"));
    world::IHeightmapCluster* const cluster = static_cast<world::IHeightmapCluster*>(static_cast<void*>(found));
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

// What never changes comes first, in the longest runs.
bool chunkOrder(const Pending* a, const Pending* b)
{
    if (a->texture != b->texture)
        return a->texture < b->texture;
    if (a->leaves != b->leaves)
        return b->leaves;
    if ((a->watched >= 0) != (b->watched >= 0))
        return b->watched >= 0;
    if (a->cell != b->cell)
        return a->cell < b->cell;
    return a->watched < b->watched;
}

void placeChunksInLight()
{
    const float* const m = g_state.light.m;
    for (size_t i = 0; i < g_level.chunks.size(); ++i)
    {
        Chunk& chunk = g_level.chunks[i];
        for (int axis = 0; axis < 2; ++axis)
        {
            float low = 0.0f, high = 0.0f;
            for (int k = 0; k < 3; ++k)
            {
                const float factor = m[4 * k + axis];
                low += factor * (factor >= 0.0f ? chunk.low[k] : chunk.high[k]);
                high += factor * (factor >= 0.0f ? chunk.high[k] : chunk.low[k]);
            }
            chunk.lightLow[axis] = low;
            chunk.lightHigh[axis] = high;
        }
    }
}

// What addMesh would add for all of them.
size_t countTriangles(const Placements& placements, size_t lodWanted)
{
    size_t result = 0;
    for (Placements::const_iterator it = placements.begin(); it != placements.end(); ++it)
    {
        const StaticMeshMaterialTree& geoms = it->first->m_materials;
        for (size_t p = 0; p < it->second.size(); ++p)
            for (size_t g = 0; g < geoms.size(); ++g)
            {
                if (geoms[g].empty() || (it->second[p].geomIndex >= 0 && static_cast<size_t>(it->second[p].geomIndex) != g))
                    continue;
                const StaticMeshMaterialList& materials = geoms[g][std::min(lodWanted, geoms[g].size() - 1)];
                for (size_t m = 0; m < materials.size(); ++m)
                    result += materials[m].m_primitiveCount;
            }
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

    // Every object is copied, so a large level has to do with less: coarser plants, then none, then coarser objects.
    size_t objectLod = 0, plantLod = 1;             // a plant's shadow needs no more than its second level of detail
    const size_t whole = countTriangles(objects, objectLod) + countTriangles(plants, plantLod);
    if (whole > kMostTriangles)
    {
        const char* without = "plants cast from their coarsest level of detail";
        plantLod = kCoarsest;
        if (countTriangles(objects, objectLod) + countTriangles(plants, plantLod) > kMostTriangles)
        {
            without = "plants cast nothing";
            plants.clear();
            if (countTriangles(objects, objectLod) > kMostTriangles)
            {
                without = "plants cast nothing, objects cast from their coarsest level of detail";
                objectLod = kCoarsest;
            }
        }
        const size_t kept = countTriangles(objects, objectLod) + countTriangles(plants, plantLod);
        ::renddx9abi::logf("SunShadows: %u triangles are more than %u: %s, %u are left%s", static_cast<unsigned int>(whole),
                           static_cast<unsigned int>(kMostTriangles), without, static_cast<unsigned int>(kept),
                           kept > 2 * kMostTriangles ? "; the maps stay off" : "");
        if (kept > 2 * kMostTriangles)
            return;
    }

    std::vector<Pending> pending;
    if (settings().groundCasts)
        addTerrain(pending);
    for (Placements::const_iterator it = objects.begin(); it != objects.end(); ++it)
        addMesh(it->first, it->second, objectLod, pending);
    size_t plantCount = 0;
    for (Placements::const_iterator it = plants.begin(); it != plants.end(); ++it)
    {
        addMesh(it->first, it->second, plantLod, pending);
        plantCount += it->second.size();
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
    for (size_t i = 0; i < order.size(); ++i)
    {
        const Pending& from = *order[i];
        std::memcpy(vertexOut + firstVertex, from.vertices.data(), from.vertices.size() * sizeof(Vertex));
        for (size_t k = 0; k < from.indices.size(); ++k)
            indexOut[firstIndex + k] = firstVertex + from.indices[k];
        Chunk chunk;
        std::memset(&chunk, 0, sizeof(chunk));
        chunk.texture = from.texture;
        chunk.firstIndex = firstIndex;
        chunk.indexCount = static_cast<unsigned int>(from.indices.size());
        chunk.watched = from.watched;
        chunk.geomIndex = from.geomIndex;
        chunk.leaves = from.leaves;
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
    g_level.vertexCount = firstVertex;
    placeChunksInLight();
    g_level.failed = false;
    g_level.built = true;
    ::QueryPerformanceCounter(&end);
    ::renddx9abi::logf("SunShadows: the level's geometry took %.0f ms: %u meshes, %u plants, %u objects watched, "
                       "%u triangles, %u vertices, %u alpha textures, %u chunks",
                       1000.0 * static_cast<double>(end.QuadPart - start.QuadPart) / static_cast<double>(frequency.QuadPart),
                       static_cast<unsigned int>(objects.size()), static_cast<unsigned int>(plantCount),
                       static_cast<unsigned int>(g_level.watched.size()), firstIndex / 3, firstVertex, textureCount,
                       static_cast<unsigned int>(g_level.chunks.size()));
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
    projection.m[10] = 0.5f / kDepthReach;
    projection.m[12] = -map.centre[0] / halfSize;
    projection.m[13] = -map.centre[1] / halfSize;
    projection.m[14] = 0.5f;
    map.viewProjection.fullMult(g_state.light, projection);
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
            g_state.maps[LevelMap].valid = false;
        }
}

} // anonymous namespace

Settings& settings()
{
    static Settings value = { true, 4096, 80.0f, 300.0f, 100.0f, 3, 8.0f, false };
    return value;
}

bool supported()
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

bool active()
{
    return g_state.activeNow;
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
    }
    return g_state.effect && g_state.declaration && dx9rend::effectD3dxHandle(g_state.effect);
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
        placeChunksInLight();
        for (int i = 0; i < MapCount; ++i)
            g_state.maps[i].valid = false;
    }
    // Without the level, moving objects keep the shadows of the retail game.
    const bool levelBefore = g_state.levelNow;
    g_state.levelNow = wanted.enabled && readyLevel();
    if (g_state.levelNow != levelBefore)
        for (int i = 0; i < MapCount; ++i)
            g_state.maps[i].valid = false;
    if (!readyMaps() || !readyEffect())
        return false;

    ++g_state.frame;
    if (g_state.levelNow)
        updateWatched();

    // Both maps reach further ahead than behind; the corners they miss belong to the next map.
    const float nearRange = clamped(g_state.levelNow ? wanted.nearRange : shippedRange, 20.0f, 200.0f);
    const float farRange = clamped(wanted.farRange, 1.5f * nearRange, 1000.0f);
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

    g_state.due[LevelMap] = g_state.levelNow && !g_state.maps[LevelMap].valid;
    if (g_state.due[LevelMap])
    {
        float low[2] = { 1.0e30f, 1.0e30f }, high[2] = { -1.0e30f, -1.0e30f };
        for (size_t i = 0; i < g_level.chunks.size(); ++i)
            for (int axis = 0; axis < 2; ++axis)
            {
                low[axis] = std::min(low[axis], g_level.chunks[i].lightLow[axis]);
                high[axis] = std::max(high[axis], g_level.chunks[i].lightHigh[axis]);
            }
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

void drawLevel(Map which)
{
    MapState& map = g_state.maps[which];
    dx9rend::stateManagerSetRenderTarget(0, g_state.colour);
    dx9rend::stateManagerSetDepthStencilSurface(map.depth);
    dx9rend::stateManagerClear(D3DCLEAR_ZBUFFER, 0xFFFFFFFFu, 1.0f, 0);
    // The slope term is in units of the depth's change over one texel, so one value suits the three maps.
    const float bias[2] = { 0.02f * 0.5f / kDepthReach, 2.5f };
    unsigned int bits[2];
    std::memcpy(bits, bias, sizeof(bits));
    dx9rend::stateManagerSetRenderState(D3DRS_DEPTHBIAS, bits[0]);
    dx9rend::stateManagerSetRenderState(D3DRS_SLOPESCALEDEPTHBIAS, bits[1]);
    const RECT inside = { kInset, kInset, g_state.size - kInset, g_state.size - kInset };
    device()->SetScissorRect(&inside);
    if (!g_state.levelNow)
    {
        map.valid = true;
        map.drawnFrame = g_state.frame;
        return;
    }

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
    const float texel = 2.0f * map.halfSize / static_cast<float>(g_state.size);
    const float plain[4] = { 0.5f, 0.0f, 1.0f, 0.5f };
    const float leaf[4] = { 0.08f, std::max(1.0f, kLeafSpread / texel), kLeafSlope * texel * 0.5f / kDepthReach, 0.5f };
    ID3DXEffect* const raw = static_cast<ID3DXEffect*>(dx9rend::effectD3dxHandle(g_state.effect));
    matrix->setValue(&map.viewProjection, 0);
    dx9rend::effectBegin(g_state.effect);

    const float low[2] = { map.centre[0] - map.halfSize, map.centre[1] - map.halfSize };
    const float high[2] = { map.centre[0] + map.halfSize, map.centre[1] + map.halfSize };
    const dx9rend::EngineTexture* bound = 0;
    bool leaves = false;
    int pass = -1;
    unsigned int first = 0, count = 0;
    for (size_t i = 0; i <= g_level.chunks.size(); ++i)
    {
        const Chunk* const chunk = i < g_level.chunks.size() ? &g_level.chunks[i] : 0;
        if (chunk && (chunk->lightLow[0] >= high[0] || chunk->lightHigh[0] <= low[0]
                      || chunk->lightLow[1] >= high[1] || chunk->lightHigh[1] <= low[1]
                      || (chunk->watched >= 0 && g_level.watched[chunk->watched].shown != chunk->geomIndex)))
            continue;
        if (chunk && count && chunk->texture == bound && chunk->leaves == leaves && chunk->firstIndex == first + count)
        {
            count += chunk->indexCount;
            continue;
        }
        if (count)
            dx9rend::rendererDrawIndexedPrimitive(count / 3, D3DPT_TRIANGLELIST, 0, 0, g_level.vertexCount, first);
        if (!chunk)
            break;
        first = chunk->firstIndex;
        count = chunk->indexCount;
        const int needed = chunk->texture ? 1 : 0;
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
    }
    dx9rend::effectEnd(g_state.effect);
    dx9rend::stateManagerPop();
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
    result.m[14] += kShippedBias - kShippedMargin * 0.5f / kDepthReach;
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
        basis.m[12 + k] = nearMap.centre[0] * m[4 * k] + nearMap.centre[1] * m[4 * k + 1] - kDepthReach * m[4 * k + 2];
    }
    rendmath::frustumSetOrtho(record.frustum, 2.0f * nearMap.halfSize, 2.0f * nearMap.halfSize, 0.01f, 2.0f * kDepthReach,
                              basis);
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
    c[3][0] = 0.5f / kDepthReach;
    c[3][1] = 0.5f;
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
    for (int i = 0; i < MapCount; ++i)
        g_state.maps[i].valid = false;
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
    g_state.effect = 0;
    g_state.declaration = 0;
    g_state.activeNow = false;
    g_state.applied.clear();
}

} // namespace sunshadows
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
