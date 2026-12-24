// [CHOSEN, not recovered] See FastLightmapTrace.h.

#ifdef BF2_IMAGE_RENDDX9

#include "../../../RendDX9Abi/PluginAbi.h"

#if defined(BF2_IMAGE_EDITOR) && BF2_IMAGE_EDITOR && defined(_WIN32)

#include "FastLightmapTrace.h"

#include "DirectionTracer.h"
#include "ILightSampleable.h"
#include "LightmapGeneration.h"
#include "LightmapChanges.h"
#include "LightmapImage.h"
#include "LightmapLamp.h"
#include "LightmapMesh.h"
#include "../GeometryTemplateManager.h"
#include "../IGeometryTemplate.h"
#include "../StaticMesh.h"
#include "../StaticMeshTemplate.h"
#include "../TerrainEditable.h"
#include "../TerrainLightSampling.h"

#include "../../Game/Objects/IObject.h"
#include "../../Game/Objects/ObjectLayoutAccess.h"
#include "../../Game/Objects/Visual/LightSource.h"
#include "../../Game/Objects/Visual/LightSourceTemplate.h"
#include "../../Physics/Heightmap.h"
#include "../../Physics/HeightmapCluster.h"
#include "../../RendDX9/RendDX9Base.h"
#include "../../RendDX9/Texture.h"
#include "../../../RendDX9Abi/BfMemory.h"
#include "../../../RendDX9Abi/EngineFile.h"
#include "../../../RendDX9Abi/PluginEntry.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <thread>

#undef min
#undef max

namespace dice {
namespace hfe {
namespace geom {

// StaticMesh.cpp: the lightmap file of the instance's current (geom, lod), without ".dds".
std::string staticMeshLightmapFile(StaticMesh* mesh, const Mat4& placed);

namespace {

const unsigned int kStaticMeshTemplateClassId = 0x870CA653u;    // LightmapGeneration.cpp's
const unsigned int kIIDLightSampleable        = 3955786235u;    // geom::IID_ILightSampleable

const unsigned int kTerrainBit   = 1u << 31;                    // scene masks: the terrain, then one bit a variant
const unsigned int kMaxVariants  = 31;
const unsigned int kSunDirections = 64;
const unsigned int kSkyDirections = 128;                        // shared by the GI lights
const float        kSunTexel     = 0.125f;
const float        kSkyTexel     = 0.15f;
const unsigned int kLampSize     = 512;                         // texels a side of a lamp's six distance faces
const unsigned int kAlphaRef     = 50;                          // the silhouette shader's
const unsigned int kAlphaSize    = 256;
// Samples per metre at lod 0 of a mesh nothing else gives a lightmap size for: the median of DICE's Dalian_plant.
const float        kDefaultDensity = 10.0f;

bool        g_enabled = true;
bool        g_keepLampLight = false;
std::string g_sceneBefore;                                      // files on disk; empty for none
std::string g_sceneAfter;
std::string g_oldLightmaps;                                     // a folder on disk with its slash; empty for none
std::string g_report;

double seconds()
{
    LARGE_INTEGER now, frequency;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&frequency);
    return static_cast<double>(now.QuadPart) / static_cast<double>(frequency.QuadPart);
}

// Runs f(0) .. f(count - 1) on every processor.
template <class F> void parallelFor(size_t count, const F& f)
{
    const size_t workers = std::min<size_t>(count, std::min(32u, std::max(1u, std::thread::hardware_concurrency())));
    std::atomic<size_t> next(0);
    const auto work = [&]() {
        for (size_t i; (i = next++) < count;)
            f(i);
    };
    std::vector<std::thread> threads;
    for (size_t i = 1; i < workers; ++i)
        threads.push_back(std::thread(work));
    work();
    for (size_t i = 0; i < threads.size(); ++i)
        threads[i].join();
}

std::string lowered(std::string text)
{
    for (size_t i = 0; i < text.size(); ++i)
        text[i] = text[i] == '\\' ? '/' : static_cast<char>(std::tolower(static_cast<unsigned char>(text[i])));
    return text;
}

// The geometry instances have no typed IGeometry in this tree (LightmapGeneration.cpp's helpers).
inline void* geometrySlot(void* geometry, unsigned int offset)
{
    return (*reinterpret_cast<void***>(geometry))[offset / 4];
}
inline IGeometryTemplate* geometryGetTemplate(void* geometry)
{
    typedef void* (__thiscall* Fn)(void*);
    return static_cast<IGeometryTemplate*>(reinterpret_cast<Fn>(geometrySlot(geometry, 0x38))(geometry));
}
inline void geometrySetGeom(void* geometry, int geom)
{
    typedef void (__thiscall* Fn)(void*, int);
    reinterpret_cast<Fn>(geometrySlot(geometry, 0x6C))(geometry, geom);
}
inline int geometryGetGeomCount(void* geometry)
{
    typedef int (__thiscall* Fn)(void*);
    return reinterpret_cast<Fn>(geometrySlot(geometry, 0x74))(geometry);
}
inline void geometrySetLod(void* geometry, int lod)
{
    typedef void (__thiscall* Fn)(void*, int);
    reinterpret_cast<Fn>(geometrySlot(geometry, 0x78))(geometry, lod);
}
inline int geometryGetLodCount(void* geometry)
{
    typedef int (__thiscall* Fn)(void*);
    return reinterpret_cast<Fn>(geometrySlot(geometry, 0x80))(geometry);
}

inline world::IHeightmapCluster* heightmapCluster()
{
    IBase* const found = ::dice::hfe::classManager->getSingleton(::renddx9abi::HostString("HeightmapCluster"));
    return static_cast<world::IHeightmapCluster*>(static_cast<void*>(found));
}

inline void transformPoint(const float* m, const float* p, float* out)
{
    out[0] = p[0] * m[0] + p[1] * m[4] + p[2] * m[8] + m[12];
    out[1] = p[0] * m[1] + p[1] * m[5] + p[2] * m[9] + m[13];
    out[2] = p[0] * m[2] + p[1] * m[6] + p[2] * m[10] + m[14];
}
inline void transformNormal(const float* m, const float* n, float* out)
{
    out[0] = n[0] * m[0] + n[1] * m[4] + n[2] * m[8];
    out[1] = n[0] * m[1] + n[1] * m[5] + n[2] * m[9];
    out[2] = n[0] * m[2] + n[1] * m[6] + n[2] * m[10];
}

inline float clampUnit(float value) { return value > 1.0f ? 1.0f : value > 0.0f ? value : 0.0f; }
inline unsigned int channel(float value) { return static_cast<unsigned int>(clampUnit(value) * 255.0f); }

bool readFile(const std::string& path, std::vector<unsigned char>& bytes)
{
    ::renddx9abi::EngineFileData file = ::renddx9abi::readEngineFile(path.c_str());
    const bool ok = file.ok();
    if (ok)
        bytes.assign(file.data, file.data + file.size);
    ::renddx9abi::freeEngineFile(file);
    return ok;
}

// The disk path the engine writes `path` at, its folders and an empty file made (textureManagerSaveTexture's calls).
std::string writePath(const std::string& path)
{
    ::renddx9abi::engineFilePrepareWrite(path);
    std::string result;
    ::renddx9abi::engineFileGetWritePath(path, result);
    return result;
}

bool writeFile(const std::string& path, const std::vector<unsigned char>& bytes)
{
    FILE* const file = std::fopen(path.c_str(), "wb");
    if (!file)
        return false;
    const bool written = std::fwrite(bytes.data(), 1, bytes.size(), file) == bytes.size();
    return std::fclose(file) == 0 && written;
}

// A lightmap's size, from the DDS file at `path`.
bool fileLightmapSize(const std::string& path, unsigned int& width, unsigned int& height)
{
    FILE* const file = std::fopen(path.c_str(), "rb");
    if (!file)
        return false;
    unsigned int header[5];
    const bool read = std::fread(header, 1, sizeof(header), file) == sizeof(header);
    std::fclose(file);
    if (!read || header[0] != 0x20534444u)
        return false;
    height = header[3];
    width = header[4];
    return width && height && width <= 4096 && height <= 4096 && !(width & (width - 1)) && !(height & (height - 1));
}

bool readDiskFile(const std::string& path, std::vector<unsigned char>& bytes)
{
    FILE* const file = std::fopen(path.c_str(), "rb");
    if (!file)
        return false;
    bytes.clear();
    unsigned char chunk[65536];
    for (size_t got; (got = std::fread(chunk, 1, sizeof(chunk), file)) != 0;)
        bytes.insert(bytes.end(), chunk, chunk + got);
    const bool read = std::ferror(file) == 0;
    std::fclose(file);
    return read;
}

// Where the lightmap that one at `path` replaces is.
std::string replacedLightmap(const std::string& path)
{
    unsigned int width, height;
    return g_oldLightmaps.empty() || fileLightmapSize(path, width, height)
        ? path : g_oldLightmaps + path.substr(path.find_last_of("/\\") + 1);
}

// Raises the red channel (the lamps' light) of `texels` to that of the lightmap they replace, a DXT1 file of the same
// size at `path` (fastTraceKeepLampLight).
void keepOldLampLight(const std::string& path, unsigned int width, unsigned int height, std::vector<unsigned int>& texels)
{
    std::vector<unsigned char> bytes;
    const size_t blocks = static_cast<size_t>(width / 4) * (height / 4);
    unsigned int header[32];
    if (width < 4 || height < 4 || !readDiskFile(path, bytes) || bytes.size() < sizeof(header) + blocks * 8)
        return;
    std::memcpy(header, bytes.data(), sizeof(header));
    if (header[0] != 0x20534444u || header[3] != height || header[4] != width || header[21] != 0x31545844u)
        return;
    for (size_t b = 0; b < blocks; ++b)
    {
        const unsigned char* const block = &bytes[sizeof(header) + b * 8];
        if (!(block[1] & 0xF8u) && !(block[3] & 0xF8u))
            continue;                                           // neither of its colours has red
        unsigned int old[16];
        decodeDxt1Block(block, old);
        const size_t corner = b / (width / 4) * 4 * width + b % (width / 4) * 4;
        for (unsigned int i = 0; i < 16; ++i)
        {
            unsigned int& texel = texels[corner + i / 4 * width + i % 4];
            if (texel)
                texel = (texel & 0xFF00FFFFu) | std::max(texel & 0x00FF0000u, old[i] & 0x00FF0000u);
        }
    }
}

// A placed mesh that casts shadows.
struct Caster
{
    const LightmapMesh* mesh;
    std::string         name;                                   // its template's
    Mat4                transform;
};

// The (geom, lod) pairs the traced samples lie on. Each has its own scene: every object at that lod, as the shipped
// trace draws the traced object at its current one.
typedef std::pair<int, int> Variant;

// The lod of `mesh` a variant's scene shows: the variant's own, or the nearest the mesh has.
void variantLod(const LightmapMesh& mesh, const Variant& variant, size_t& geom, size_t& lod)
{
    geom = static_cast<size_t>(variant.first);
    if (geom >= mesh.lods.size() || mesh.lods[geom].empty())
        geom = 0;
    lod = mesh.lods.empty() || mesh.lods[geom].empty()
        ? 0 : std::min(static_cast<size_t>(variant.second), mesh.lods[geom].size() - 1);
}

class FastTrace
{
public:
    explicit FastTrace(LightmapGeneration& generator)
        : m_generator(generator), m_tracer(0), m_sceneKey(0), m_terrainSum(0), m_otherGeometry(0), m_missingMeshes(0), m_plants(0),
          m_partial(false) {}
    ~FastTrace() { delete m_tracer; }

    bool start(std::string& why)
    {
        const double from = seconds();
        if (!m_tracer)
        {
            m_tracer = DirectionTracer::create(false, why);
            step("device", from);
        }
        return m_tracer != 0;
    }

    bool terrain(int block, std::string& error);
    bool objects(std::vector<OccluderRecord>& records, int index, int count, std::string& error);

private:
    // One lightmap to make: an object's (geom, lod).
    struct Target
    {
        Target() : record(0), mesh(0), geom(0), lod(0), variant(0), shape(0), width(0), height(0), first(0), count(0),
                   oneLight(false) {}
        size_t              record;
        const LightmapMesh* mesh;
        unsigned int        geom, lod;                          // in the mesh file
        size_t              variant;
        size_t              shape;                              // into the batch's grids
        std::string         path;                               // the file to write
        unsigned int        width, height;
        unsigned int        first, count;                       // its samples in the batch
        std::vector<unsigned char> red;                         // its lamps' light, or a water object's depth; empty: 0
        bool                oneLight;                           // its mesh has no unwrap, or takes no lightmap: one light
        std::vector<unsigned char> inGround;                    // then: which samples lie under the terrain
        std::string         from;                               // then: the lod whose light it takes; empty: its own
    };
    // The sample grid of a (mesh, geom, lod, size), shared by every object that has it.
    struct Shape
    {
        Shape() : mesh(0), geom(0), lod(0), present(0), oneLight(false) {}
        const LightmapMesh* mesh;
        unsigned int        geom, lod;
        LightmapSampleGrid  grid;
        unsigned int        present;
        bool                oneLight;
    };
    // What a template's lightmap is sampled from: its .samples file where there is one.
    struct Source
    {
        std::shared_ptr<LightmapSampleGrid> samples;
    };

    const LightmapMesh* mesh(const StaticMeshTemplate* tmpl);
    int alphaTexture(const std::string& name);
    bool scene(const std::vector<Variant>& variants, std::string& error);
    void addTerrain(TracerScene& scene);
    void addPlants(std::vector<Caster>& casters);
    void gatherLights();
    float responsePower() const;
    bool lampLights(const std::vector<TracerSample>& samples, unsigned int variant, std::vector<unsigned char>& red,
                    std::string& error);
    bool traceLights(const std::vector<TracerSampleGroup>& groups, bool terrainSamples, std::string& error);
    void recordScene(const char* part);
    bool compareScenes(std::string& error);
    void saveScene();
    bool reached(const LightmapBox& target) const;
    const LightmapBox& meshBox(const LightmapMesh* mesh);
    bool progress(float percent, const char* what, int index, int count);
    bool traceBatch(std::vector<OccluderRecord>& records, std::vector<Target>& targets, size_t first, size_t end,
                    const std::vector<Variant>& variants, int& written, std::string& error);
    const LightmapSampleGrid* sampleFile(const StaticMeshTemplate* tmpl, int geom, int lod);
    bool unwrapped(const LightmapMesh* mesh, unsigned int geom);
    unsigned int lightOfAll(const Target& target, const TracerSample* samples, const TracerResult* light,
                            float white) const;

    LightmapGeneration&                                 m_generator;
    DirectionTracer*                                    m_tracer;
    std::map<std::string, std::unique_ptr<LightmapMesh> > m_meshes;         // by lower-case path; null: unreadable
    std::map<std::string, Source>                       m_samples;          // by lower-case path
    std::map<std::string, int>                          m_textures;         // by lower-case name
    std::vector<TracerAlphaTexture>                     m_alpha;
    std::vector<LightInfo>                              m_lights;           // the sun and the sky's
    std::vector<LightmapLamp>                           m_lamps;            // the level's point and spot lights
    std::vector<unsigned int>                           m_lampMasks;        // the scene bits each is shaded by
    std::map<std::pair<size_t, unsigned int>, std::vector<float> > m_lampDistances; // by lamp and variant bit
    unsigned long long                                  m_sceneKey;         // the uploaded scene's, 0 for none
    unsigned long long                                  m_terrainSum;       // of its terrain's heights
    int                                                 m_otherGeometry;    // casters that are not static meshes
    int                                                 m_missingMeshes;
    int                                                 m_plants;
    std::map<const LightmapMesh*, LightmapBox>          m_boxes;
    std::map<std::pair<const LightmapMesh*, unsigned int>, bool> m_unwrapped;   // by mesh and geom
    LightmapScene                                       m_scene;            // what this trace lights
    LightmapReach                                       m_reach;
    bool                                                m_partial;          // only what m_changed reaches is traced
    std::vector<LightmapBox>                            m_changed;          // where objects came or went
    std::string                                         m_steps;            // the report, as the steps end
public:
    const std::string& steps() const { return m_steps; }
private:
    void step(const char* name, double from)
    {
        char text[96];
        std::snprintf(text, sizeof(text), "%s%s %.2f s", m_steps.empty() ? "" : ", ", name, seconds() - from);
        m_steps += text;
    }
};

const LightmapMesh* FastTrace::mesh(const StaticMeshTemplate* tmpl)
{
    const std::string path = std::string(tmpl->getPath()) + "Meshes/" + tmpl->getName() + ".staticMesh";
    const std::string key = lowered(path);
    const std::map<std::string, std::unique_ptr<LightmapMesh> >::iterator found = m_meshes.find(key);
    if (found != m_meshes.end())
        return found->second.get();
    std::unique_ptr<LightmapMesh>& slot = m_meshes[key];
    std::vector<unsigned char> bytes;
    std::string why;
    std::unique_ptr<LightmapMesh> read(new LightmapMesh());
    if (readFile(path, bytes) && readStaticMeshFile(bytes.data(), bytes.size(), *read, why))
        slot = std::move(read);
    else
        ++m_missingMeshes;
    return slot.get();
}

int FastTrace::alphaTexture(const std::string& name)
{
    const std::string key = lowered(name);
    const std::map<std::string, int>::const_iterator found = m_textures.find(key);
    if (found != m_textures.end())
        return found->second;
    int index = -1;
    std::vector<unsigned char> bytes;
    TracerAlphaTexture texture;
    const bool named = key.size() > 4 && key.compare(key.size() - 4, 4, ".dds") == 0;
    if ((readFile(name, bytes) || (!named && readFile(name + ".dds", bytes)))
        && readTextureAlpha(bytes.data(), bytes.size(), kAlphaSize, texture))
    {
        texture.threshold = static_cast<unsigned char>(kAlphaRef);
        index = static_cast<int>(m_alpha.size());
        m_alpha.push_back(texture);
    }
    m_textures[key] = index;
    return index;
}

// The compiled heights of the primary tile and its ring, in the triangles the height queries use. One-sided: the
// shipped terrain shader draws them from above only (TerrainEditorShader.fx, lightmapGeneration: CullMode = CW), so
// the buried faces of a dock or a rock are not shaded by the ground over them.
void FastTrace::addTerrain(TracerScene& out)
{
    world::IHeightmapCluster* const cluster = heightmapCluster();
    TracerRange range = { static_cast<unsigned int>(out.indices.size()), 0, -1, kTerrainBit, true };
    for (int sectorZ = -1; sectorZ <= 1; ++sectorZ)
        for (int sectorX = -1; sectorX <= 1; ++sectorX)
        {
            world::IHeightmap* const tile = cluster->getHeightmapInSector(sectorX, sectorZ);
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
            const unsigned int base = static_cast<unsigned int>(out.vertices.size());
            for (int z = 0; z <= cellsZ; ++z)
                for (int x = 0; x <= cellsX; ++x)
                {
                    const TracerVertex vertex = {
                        static_cast<float>(posX) + static_cast<float>(firstX + x) * scale.x,
                        static_cast<float>(tile->getHeightFromGrid(firstX + x, firstZ + z)) * scale.y,
                        static_cast<float>(posZ) + static_cast<float>(firstZ + z) * scale.z, 0.0f, 0.0f };
                    out.vertices.push_back(vertex);
                }
            const unsigned int row = static_cast<unsigned int>(cellsX) + 1;
            for (unsigned int z = 0; z < static_cast<unsigned int>(cellsZ); ++z)
                for (unsigned int x = 0; x < static_cast<unsigned int>(cellsX); ++x)
                {
                    const unsigned int a = base + z * row + x;
                    const unsigned int cell[6] = { a, a + row, a + 1, a + 1, a + row, a + row + 1 };
                    out.indices.insert(out.indices.end(), cell, cell + 6);
                }
        }
    range.indexCount = static_cast<unsigned int>(out.indices.size()) - range.firstIndex;
    if (range.indexCount)
        out.ranges.push_back(range);
}

// The overgrowth's plants, from the level's Overgrowth/OvergrowthCollision.con, which lists every one. DICE's
// lightmaps hold their shadows (the 2006 generator had a doOvergrowth switch, gone in 1.50), and the editor makes
// no object for them.
void FastTrace::addPlants(std::vector<Caster>& casters)
{
    std::string directory, level;
    dx9rend::readStringSettingDefault("GSLevelDirectory", "", directory);
    dx9rend::readStringSettingDefault("GSLoadLevel", "", level);
    std::vector<unsigned char> bytes;
    if (level.empty() || !readFile(directory + level + "/Overgrowth/OvergrowthCollision.con", bytes))
        return;
    const std::string text(bytes.begin(), bytes.end());
    const LightmapMesh* plant = 0;
    char name[256] = "";
    for (size_t at = 0; at < text.size();)
    {
        size_t end = text.find('\n', at);
        if (end == std::string::npos)
            end = text.size();
        const std::string line = text.substr(at, end - at);
        at = end + 1;
        Caster caster;
        float* const m = caster.transform.m;
        if (std::sscanf(line.c_str(), " %*[Oo]bject.%*[Cc]reate %255s", name) == 1)
        {
            plant = 0;
            IGeometryTemplateManager* const manager =
                static_cast<IGeometryTemplateManager*>(static_cast<void*>(g_GeometryTemplateManager));
            IGeometryTemplate* const tmpl = manager ? manager->getTemplate(::renddx9abi::HostString(name)) : 0;
            if (tmpl && tmpl->getClassId() == kStaticMeshTemplateClassId)
                plant = mesh(static_cast<const StaticMeshTemplate*>(tmpl));
            continue;
        }
        const size_t bracket = line.find('[');
        if (!plant || bracket == std::string::npos || lowered(line).find("object.absolutetransformation") == std::string::npos)
            continue;
        if (std::sscanf(line.c_str() + bracket, "[%f/%f/%f/%f][%f/%f/%f/%f][%f/%f/%f/%f][%f/%f/%f/%f]", &m[0], &m[1],
                        &m[2], &m[3], &m[4], &m[5], &m[6], &m[7], &m[8], &m[9], &m[10], &m[11], &m[12], &m[13], &m[14],
                        &m[15]) != 16)
            continue;
        caster.mesh = plant;
        caster.name = name;
        casters.push_back(caster);
        ++m_plants;
    }
}

bool FastTrace::scene(const std::vector<Variant>& variants, std::string& error)
{
    double start = seconds();
    std::vector<OccluderRecord> records;
    lightmapOccluderObjects(m_generator, records);
    m_otherGeometry = 0;
    m_plants = 0;
    std::vector<Caster> casters;
    std::set<std::string> others;
    for (size_t i = 0; i < records.size(); ++i)
    {
        IGeometryTemplate* const tmpl = geometryGetTemplate(records[i].geometry);
        if (!tmpl || tmpl->getClassId() != kStaticMeshTemplateClassId)
        {
            ++m_otherGeometry;
            if (tmpl)
                others.insert(static_cast<const MeshTemplate*>(tmpl)->getName());
            continue;
        }
        Caster caster;
        caster.mesh = mesh(static_cast<const StaticMeshTemplate*>(tmpl));
        caster.name = static_cast<const MeshTemplate*>(tmpl)->getName();
        caster.transform = records[i].transform;
        if (caster.mesh)
            casters.push_back(caster);
    }
    addPlants(casters);
    m_scene.objects.clear();
    for (size_t i = 0; i < casters.size(); ++i)
    {
        LightmapSceneObject object;
        const float* const at = casters[i].transform.m + 12;
        char position[64];
        std::snprintf(position, sizeof(position), "=%d=%d=%d", static_cast<int>(at[0]), static_cast<int>(at[1]),
                      static_cast<int>(at[2]));
        object.key = lowered(casters[i].name) + position;
        for (int k = 0; k < 16; ++k)
            if (k % 4 != 3)
            {
                char number[32];
                std::snprintf(number, sizeof(number), k < 12 ? " %.4f" : " %.3f",
                              static_cast<double>(casters[i].transform.m[k]) + 0.0);
                object.key += number;
            }
        object.box = lightmapPlacedBox(meshBox(casters[i].mesh), casters[i].transform.m);
        m_scene.objects.push_back(object);
    }

    step("; meshes", start);
    start = seconds();

    // A list of single traces keeps the scene while nothing moved.
    unsigned long long key = 1469598103934665603ull;
    const auto mix = [&key](const void* data, size_t size) {
        for (size_t i = 0; i < size; ++i)
            key = (key ^ static_cast<const unsigned char*>(data)[i]) * 1099511628211ull;
    };
    for (size_t i = 0; i < casters.size(); ++i)
    {
        mix(&casters[i].mesh, sizeof(casters[i].mesh));
        mix(casters[i].transform.m, sizeof(casters[i].transform.m));
    }
    mix(variants.data(), variants.size() * sizeof(Variant));
    if (key == m_sceneKey)
        return true;

    TracerScene out;
    if (m_generator.m_renderTerrain)
        addTerrain(out);
    m_terrainSum = 1469598103934665603ull;
    for (size_t i = 0; i < out.vertices.size(); ++i)
    {
        unsigned int bits;
        std::memcpy(&bits, &out.vertices[i].y, sizeof(bits));
        m_terrainSum = (m_terrainSum ^ bits) * 1099511628211ull;
    }
    // The casters' triangles, gathered by the scenes they lie in and the texture they are tested against.
    std::map<std::pair<unsigned int, int>, std::vector<unsigned int> > batches;
    for (size_t i = 0; i < casters.size(); ++i)
    {
        const LightmapMesh& from = *casters[i].mesh;
        std::map<std::pair<size_t, size_t>, unsigned int> lods;
        for (size_t v = 0; v < variants.size(); ++v)
        {
            size_t geom, lod;
            variantLod(from, variants[v], geom, lod);
            if (geom < from.lods.size() && lod < from.lods[geom].size())
                lods[std::make_pair(geom, lod)] |= 1u << v;
        }
        std::vector<unsigned int> placed(from.vertices.size(), 0xFFFFFFFFu);
        for (std::map<std::pair<size_t, size_t>, unsigned int>::const_iterator it = lods.begin(); it != lods.end(); ++it)
        {
            const std::vector<LightmapMeshMaterial>& materials = from.lods[it->first.first][it->first.second];
            for (size_t m = 0; m < materials.size(); ++m)
            {
                const int texture = materials[m].alphaTested ? alphaTexture(materials[m].baseTexture) : -1;
                std::vector<unsigned int>& batch = batches[std::make_pair(it->second, texture)];
                for (unsigned int k = 0; k < materials[m].indexCount; ++k)
                {
                    const unsigned int index = from.indices[materials[m].firstIndex + k];
                    if (placed[index] == 0xFFFFFFFFu)
                    {
                        const LightmapMeshVertex& vertex = from.vertices[index];
                        TracerVertex world;
                        transformPoint(casters[i].transform.m, vertex.position, &world.x);
                        world.u = vertex.uv[0];
                        world.v = vertex.uv[1];
                        placed[index] = static_cast<unsigned int>(out.vertices.size());
                        out.vertices.push_back(world);
                    }
                    batch.push_back(placed[index]);
                }
            }
        }
    }
    for (std::map<std::pair<unsigned int, int>, std::vector<unsigned int> >::const_iterator it = batches.begin();
         it != batches.end(); ++it)
    {
        const TracerRange range = { static_cast<unsigned int>(out.indices.size()),
                                    static_cast<unsigned int>(it->second.size()), it->first.second, it->first.first,
                                    false };
        out.indices.insert(out.indices.end(), it->second.begin(), it->second.end());
        out.ranges.push_back(range);
    }
    out.textures = m_alpha;
    step("triangles", start);
    start = seconds();
    m_sceneKey = 0;
    m_lampDistances.clear();
    if (!m_tracer->setScene(out, error))
        return false;
    m_sceneKey = key;
    char text[256];
    std::snprintf(text, sizeof(text), ", %u casters (%d plants, %d not static meshes left out, %d meshes unreadable), "
                  "%u triangles, %u alpha textures", static_cast<unsigned int>(casters.size()), m_plants, m_otherGeometry,
                  m_missingMeshes, static_cast<unsigned int>(out.indices.size() / 3),
                  static_cast<unsigned int>(m_alpha.size()));
    m_steps += text;
    for (std::set<std::string>::const_iterator it = others.begin(); it != others.end(); ++it)
        m_steps += (it == others.begin() ? ", left out: " : " ") + *it;
    step("; upload", start);
    return true;
}

// The shipped gathering, every lamp of the level included.
void FastTrace::gatherLights()
{
    const size_t own = m_generator.m_lights.size();
    m_generator.gatherLights(0);
    m_lights.clear();
    m_lamps.clear();
    m_lampMasks.clear();
    m_lampDistances.clear();
    for (size_t i = 0; i < m_generator.m_lights.size(); ++i)
        if (!m_generator.m_lights[i].isLocal)
            m_lights.push_back(m_generator.m_lights[i]);
    std::vector<world::LightSource*> lamps;
    lightmapLamps(lamps);
    for (size_t i = 0; i < lamps.size(); ++i)
    {
        world::LightSource* const source = lamps[i];
        const world::LightSourceTemplate* const tmpl =
            static_cast<const world::LightSourceTemplate*>(source->getTemplate());
        if (source->getAttenuationRange2() <= 0.0f)
            continue;
        const Mat4& placed = source->getAbsoluteTransformation();
        const Vec3& colour = source->getColor();
        const Vec3& scale = source->getScale();
        LightmapLamp lamp;
        for (int a = 0; a < 3; ++a)
            for (int k = 0; k < 3; ++k)
                lamp.axes[a][k] = placed.m[4 * a + k];
        const float stretch[3] = { scale.x, scale.y, scale.z };
        std::copy(placed.m + 12, placed.m + 15, lamp.position);
        std::copy(stretch, stretch + 3, lamp.scale);
        lamp.radius = source->getAttenuationRange2();
        lamp.fovDegrees = source->getFov();
        lamp.intensity = tmpl->getIntensity();
        lamp.shadowIntensity = tmpl->getShadowIntensity();
        lamp.softness = tmpl->getSoftness();
        lamp.brightness = (clampUnit(colour.x) + clampUnit(colour.y) + clampUnit(colour.z)) / 3.0f;
        lamp.viewDistance = 500.0f;
        lamp.spot = tmpl->getLightTypeEnum() == 2;
        lamp.direction[0] = lamp.direction[1] = lamp.direction[2] = lamp.coneAngle = 0.0f;
        if (lamp.spot)
        {
            const Vec3& direction = source->getAbsoluteDirection();
            lamp.direction[0] = direction.x;
            lamp.direction[1] = direction.y;
            lamp.direction[2] = direction.z;
            lamp.coneAngle = source->getConeAngleRads2();
        }
        m_lamps.push_back(lamp);
        m_lampMasks.push_back(tmpl->getObjectShadows() ? ~0u : kTerrainBit);
    }
    m_generator.m_lights.resize(own, LightInfo());
}

bool FastTrace::progress(float percent, const char* what, int index, int count)
{
    if (!m_generator.m_progressCallback)
        return true;
    char text[160];
    if (index >= 0 && count > 0)
        std::snprintf(text, sizeof(text), "Object %d/%d : %s", index + 1, count, what);
    else
        std::snprintf(text, sizeof(text), "%s", what);
    LightmapGenerationProgress state;
    state.percentDone = percent;
    state.status = text;
    return m_generator.m_progressCallback(&state, m_generator.m_progressUser);
}

// The lamps' light on `samples`, which lie in the scene of `variant`, into the red channel; `red` stays empty where no
// lamp reaches.
bool FastTrace::lampLights(const std::vector<TracerSample>& samples, unsigned int variant,
                           std::vector<unsigned char>& red, std::string& error)
{
    if (m_lamps.empty() || samples.empty())
        return true;
    float low[3], high[3];
    for (int k = 0; k < 3; ++k)
        low[k] = high[k] = samples[0].position[k];
    for (size_t i = 1; i < samples.size(); ++i)
        for (int k = 0; k < 3; ++k)
        {
            low[k] = std::min(low[k], samples[i].position[k]);
            high[k] = std::max(high[k], samples[i].position[k]);
        }
    LightmapLampTerm term;
    term.power = responsePower();
    term.noPhongAngle = m_generator.m_noPhongAngle != 0;
    std::vector<float> sums;
    for (size_t l = 0; l < m_lamps.size(); ++l)
    {
        const LightmapLamp& lamp = m_lamps[l];
        float away = 0.0f;
        for (int k = 0; k < 3; ++k)
        {
            const float gap = std::max(0.0f, std::max(low[k] - lamp.position[k], lamp.position[k] - high[k]));
            away += gap * gap;
        }
        if (away >= lamp.radius * lamp.radius)
            continue;
        std::vector<float>& around = m_lampDistances[std::make_pair(l, variant)];
        if (around.empty()
            && !m_tracer->distancesAround(lamp.position, m_lampMasks[l] & (kTerrainBit | variant), kLampSize, around, error))
            return false;
        if (sums.empty())
            sums.resize(samples.size(), 0.0f);
        const size_t kTogether = 4096;
        parallelFor((samples.size() + kTogether - 1) / kTogether, [&](size_t c) {
            for (size_t i = c * kTogether; i < std::min(samples.size(), (c + 1) * kTogether); ++i)
                sums[i] += lampLight(lamp, term, around, kLampSize, samples[i].position, samples[i].normal);
        });
    }
    if (!sums.empty())
    {
        red.resize(samples.size());
        for (size_t i = 0; i < sums.size(); ++i)
            red[i] = static_cast<unsigned char>(channel(sums[i]));
    }
    return true;
}

// responseCurve's exponent.
float FastTrace::responsePower() const
{
    static const float kPowers[6] = { 1.0f, 0.1f, 0.15f, 0.2f, 0.25f, 0.3f };
    return m_generator.m_phongAngleMode >= 1 && m_generator.m_phongAngleMode <= 5
        ? kPowers[m_generator.m_phongAngleMode] : 1.0f;
}

const LightmapBox& FastTrace::meshBox(const LightmapMesh* from)
{
    const std::map<const LightmapMesh*, LightmapBox>::const_iterator found = m_boxes.find(from);
    if (found != m_boxes.end())
        return found->second;
    LightmapBox& box = m_boxes[from];
    for (int k = 0; k < 3; ++k)
        box.low[k] = box.high[k] = from->vertices.empty() ? 0.0f : from->vertices[0].position[k];
    for (size_t i = 1; i < from->vertices.size(); ++i)
        for (int k = 0; k < 3; ++k)
        {
            box.low[k] = std::min(box.low[k], from->vertices[i].position[k]);
            box.high[k] = std::max(box.high[k], from->vertices[i].position[k]);
        }
    return box;
}

// The rest of m_scene, the casters in it: the lamps, and all that changes every lightmap.
void FastTrace::recordScene(const char* part)
{
    for (size_t l = 0; l < m_lamps.size(); ++l)
    {
        const LightmapLamp& lamp = m_lamps[l];
        LightmapSceneObject object;
        char text[256];
        std::snprintf(text, sizeof(text), "* %.3f %.3f %.3f %g %g %g %g %g %g %g %g %g %d %g %g %g %g",
                      static_cast<double>(lamp.position[0]), static_cast<double>(lamp.position[1]),
                      static_cast<double>(lamp.position[2]), static_cast<double>(lamp.radius),
                      static_cast<double>(lamp.fovDegrees), static_cast<double>(lamp.intensity),
                      static_cast<double>(lamp.shadowIntensity), static_cast<double>(lamp.softness),
                      static_cast<double>(lamp.brightness), static_cast<double>(lamp.scale[0]),
                      static_cast<double>(lamp.scale[1]), static_cast<double>(lamp.scale[2]), lamp.spot ? 1 : 0,
                      static_cast<double>(lamp.direction[0]), static_cast<double>(lamp.direction[1]),
                      static_cast<double>(lamp.direction[2]), static_cast<double>(lamp.coneAngle));
        object.key = text;
        for (int k = 0; k < 3; ++k)
        {
            object.box.low[k] = lamp.position[k] - lamp.radius;
            object.box.high[k] = lamp.position[k] + lamp.radius;
        }
        m_scene.objects.push_back(object);
    }
    m_reach = LightmapReach();
    m_reach.sky = 0.0f;
    char text[320];
    // The last word tells the scenes of objects traced before meshes without an unwrap got one light: all is traced again.
    std::snprintf(text, sizeof(text), "%s %d %d %d %g %g %g %d %d%s", part, m_generator.m_generationMethod,
                  static_cast<int>(m_generator.m_noPhongAngle), m_generator.m_phongAngleMode,
                  static_cast<double>(m_generator.m_sampleOffset), static_cast<double>(m_generator.m_resolutionModifier),
                  static_cast<double>(m_generator.m_skyWhite), g_keepLampLight && part[0] == 'o' ? 1 : 0,
                  m_generator.m_renderTerrain ? 1 : 0, part[0] == 'o' ? " one-light" : "");
    m_scene.setup = text;
    for (size_t i = 0; i < m_lights.size(); ++i)
    {
        const LightInfo& light = m_lights[i];
        std::snprintf(text, sizeof(text), " | %d %.5f %.5f %.5f %g %g %g %g %g %d", light.isGI ? 1 : 0,
                      static_cast<double>(light.direction.x), static_cast<double>(light.direction.y),
                      static_cast<double>(light.direction.z), static_cast<double>(light.fov),
                      static_cast<double>(light.viewDistance), static_cast<double>(light.intensity),
                      static_cast<double>(light.shadowIntensity), static_cast<double>(light.softness),
                      light.objectShadows ? 1 : 0);
        m_scene.setup += text;
        if (light.isGI)
            m_reach.sky = std::max(m_reach.sky, light.viewDistance);
        else
        {
            const LightmapReach::Sun sun = { { light.direction.x, light.direction.y, light.direction.z },
                                             light.viewDistance, light.fov };
            m_reach.suns.push_back(sun);
        }
    }
    std::snprintf(text, sizeof(text), " | %016llx", m_terrainSum);
    m_scene.setup += text;
}

// What changed since the scene in g_sceneBefore, when one is named. A scene lit otherwise changes everything.
bool FastTrace::compareScenes(std::string& error)
{
    m_partial = false;
    m_changed.clear();
    if (g_sceneBefore.empty())
        return true;
    std::vector<unsigned char> bytes;
    LightmapScene before;
    if (!readDiskFile(g_sceneBefore, bytes) || !readLightmapScene(std::string(bytes.begin(), bytes.end()), before))
    {
        error = "no scene of an earlier trace at " + g_sceneBefore;
        return false;
    }
    if (before.setup != m_scene.setup)
    {
        m_steps += "; the lights, the terrain or the settings changed: everything is traced";
        return true;
    }
    std::vector<size_t> gone, added;
    lightmapSceneChanges(before, m_scene, gone, added);
    for (size_t i = 0; i < gone.size(); ++i)
        m_changed.push_back(before.objects[gone[i]].box);
    for (size_t i = 0; i < added.size(); ++i)
        m_changed.push_back(m_scene.objects[added[i]].box);
    // A caster in a lamp's reach changes its light in all of it.
    const size_t moved = m_changed.size();
    for (size_t l = 0; l < m_lamps.size(); ++l)
    {
        const LightmapBox& lit = m_scene.objects[m_scene.objects.size() - m_lamps.size() + l].box;
        for (size_t i = 0; i < moved; ++i)
            if (lightmapBoxesMeet(m_changed[i], lit, 0.0f))
            {
                m_changed.push_back(lit);
                break;
            }
    }
    m_partial = true;
    char text[96];
    std::snprintf(text, sizeof(text), "; %u objects or lamps gone, %u new", static_cast<unsigned int>(gone.size()),
                  static_cast<unsigned int>(added.size()));
    m_steps += text;
    return true;
}

bool FastTrace::reached(const LightmapBox& target) const
{
    for (size_t i = 0; i < m_changed.size(); ++i)
        if (lightmapBoxReached(target, m_changed[i], m_reach))
            return true;
    return false;
}

void FastTrace::saveScene()
{
    if (g_sceneAfter.empty())
        return;
    const std::string text = writeLightmapScene(m_scene);
    if (!writeFile(g_sceneAfter, std::vector<unsigned char>(text.begin(), text.end())))
        m_steps += "; the scene could not be written at " + g_sceneAfter;
}

// Every directional and GI light of the samples' set, the terms as traceIntensity makes them.
bool FastTrace::traceLights(const std::vector<TracerSampleGroup>& groups, bool terrainSamples, std::string& error)
{
    unsigned int method = static_cast<unsigned int>(m_generator.m_generationMethod);
    if (terrainSamples && !(method & 0x100u))
        method &= ~5u;
    unsigned int skyLights = 0;
    const LightInfo* sun = 0;
    for (size_t i = 0; i < m_lights.size(); ++i)
    {
        skyLights += m_lights[i].isGI ? 1 : 0;
        if (!m_lights[i].isGI)
            sun = &m_lights[i];
    }
    for (size_t i = 0; i < m_lights.size(); ++i)
    {
        const LightInfo& light = m_lights[i];
        TracerLight out;
        out.direction[0] = light.direction.x;
        out.direction[1] = light.direction.y;
        out.direction[2] = light.direction.z;
        out.fovDegrees = light.fov;
        out.viewDistance = light.viewDistance;
        out.intensity = light.intensity;
        out.shadowIntensity = light.shadowIntensity;
        out.softness = light.softness;
        out.responsePower = responsePower();
        out.noPhongAngle = m_generator.m_noPhongAngle != 0;
        out.sky = light.isGI != 0;
        out.thresholdTerm = !light.isGI && (method & 4u) != 0;
        out.darkenedBySun = light.isGI && (method & 1u) != 0 && sun;
        if (out.darkenedBySun)
        {
            out.sunDirection[0] = sun->direction.x;
            out.sunDirection[1] = sun->direction.y;
            out.sunDirection[2] = sun->direction.z;
        }
        out.mask = light.isGI ? ~kTerrainBit : light.objectShadows ? ~0u : kTerrainBit;
        out.directions = light.isGI ? std::max(16u, kSkyDirections / std::max(1u, skyLights)) : kSunDirections;
        out.texel = light.isGI ? kSkyTexel : kSunTexel;
        if (!m_tracer->trace(out, groups, error))
            return false;
    }
    return true;
}

bool FastTrace::terrain(int block, std::string& error)
{
    IBase* const singleton = ::dice::hfe::classManager->getSingleton(::renddx9abi::HostString("Terrain"));
    ILightSampleable* const sampleable =
        singleton ? static_cast<ILightSampleable*>(singleton->queryInterface(kIIDLightSampleable)) : 0;
    if (!sampleable || !sampleable->isLightSampleable())
    {
        error = "the terrain is not editable";
        return false;
    }
    if (!scene(std::vector<Variant>(1, Variant(0, 0)), error))
        return false;
    gatherLights();
    recordScene("terrain");
    if (!compareScenes(error))
        return false;
    TerrainLightSampler* const sampler =
        static_cast<TerrainLightSampler*>(sampleable->createLightSampler(m_generator.m_resolutionModifier));
    if (!sampler)
    {
        error = "the terrain gave no light sampler";
        return false;
    }

    double start = seconds();
    world::IHeightmapCluster* const cluster = heightmapCluster();
    const float seaLevel = cluster->getSeaWaterLevel();
    std::vector<unsigned int> blocks;
    for (size_t b = block >= 0 ? static_cast<size_t>(block) : static_cast<size_t>(std::max(0, m_generator.m_firstBlock - 1));
         b < sampler->m_blocks.size() && (block < 0 || b == static_cast<size_t>(block)); ++b)
    {
        if (m_partial)
        {
            const TerrainAabb& bounds = sampler->m_blocks[b].bounds;
            LightmapBox box = { { bounds.min.x, seaLevel, bounds.min.z }, { bounds.max.x, seaLevel, bounds.max.z } };
            for (float z = box.low[2]; z <= box.high[2]; z += 4.0f)
                for (float x = box.low[0]; x <= box.high[0]; x += 4.0f)
                {
                    const float height = static_cast<float>(cluster->getHeightInWorldCoords(x, z));
                    box.low[1] = std::min(box.low[1], height - 4.0f);
                    box.high[1] = std::max(box.high[1], height + 4.0f);
                }
            if (!reached(box))
                continue;
        }
        blocks.push_back(static_cast<unsigned int>(b));
    }
    const size_t end = blocks.size();
    const std::string root = sampler->m_terrain->getLevelSavePath().c_str();
    const std::string patches = sampler->m_terrain->getLightmapBaseName().c_str();
    const std::string ring = sampler->m_terrain->getEditorLightmapBaseName().c_str();
    int written = 0;
    unsigned int total = 0;
    bool ok = true;
    if (!m_partial)
        m_generator.m_waterSunIntensity = 0.0f;
    for (size_t from = 0; from < end && ok;)
    {
        // As many blocks as one trace holds.
        size_t to = from;
        unsigned int samples = 0;
        for (; to < end; ++to)
        {
            const unsigned int more = sampler->m_blocks[blocks[to]].width * sampler->m_blocks[blocks[to]].height;
            if (to > from && samples + more > m_tracer->maxSamples())
                break;
            samples += more;
        }
        ok = m_tracer->beginSamples(samples, error);
        // The red channel: the lamps' light, or under the sea the water's depth over 0..3 m.
        std::vector<unsigned char> reds(samples, 0);
        std::vector<bool> water(samples, false);
        std::vector<LightSample> batch;
        std::vector<TracerSample> traced;
        unsigned int at = 0;
        for (size_t b = from; b < to && ok; ++b)
        {
            const unsigned int count = sampler->m_blocks[blocks[b]].width * sampler->m_blocks[blocks[b]].height;
            batch.resize(count);
            traced.resize(count);
            sampler->getSamples(blocks[b], count, batch.data());
            sampler->m_currentBlock = -1;                       // the sampler writes nothing: the files are made below
            const float offset = m_generator.m_sampleOffset;
            for (unsigned int i = 0; i < count; ++i)
            {
                const LightSample& sample = batch[i];
                TracerSample& out = traced[i];
                out.position[0] = sample.position.x + sample.normal.x * offset;
                out.position[1] = sample.position.y + sample.normal.y * offset;
                out.position[2] = sample.position.z + sample.normal.z * offset;
                out.normal[0] = sample.normal.x;
                out.normal[1] = sample.normal.y;
                out.normal[2] = sample.normal.z;
            }
            std::vector<unsigned char> lamps;
            ok = lampLights(traced, 1u, lamps, error);
            std::copy(lamps.begin(), lamps.end(), reds.begin() + at);
            for (unsigned int i = 0; i < count; ++i)
            {
                const LightSample& sample = batch[i];
                if (sample.position.y == seaLevel)
                {
                    const float depth = seaLevel - static_cast<float>(
                        cluster->getHeightInWorldCoords(sample.position.x, sample.position.z));
                    water[at + i] = depth >= 0.0f;
                    if (water[at + i])
                        reds[at + i] = static_cast<unsigned char>(channel(depth * 0.33333334f));
                }
            }
            m_tracer->setSamples(at, traced.data(), count);
            at += count;
        }
        step("; terrain samples", start);
        start = seconds();
        const TracerSampleGroup group = { 0, samples, kTerrainBit | 1u };
        ok = ok && progress(10.0f, "Terrain", -1, -1)
            && traceLights(std::vector<TracerSampleGroup>(1, group), true, error);
        std::vector<TracerResult> results(samples);
        ok = ok && m_tracer->readResults(0, samples, results.data(), error);
        step("light", start);
        start = seconds();
        if (ok)
        {
            const float white = (m_generator.m_generationMethod & 2) ? m_generator.m_skyWhite : 0.0f;
            std::vector<unsigned int> offsets;
            std::vector<std::string> paths;
            for (size_t b = from, o = 0; b < to; ++b)
            {
                const TerrainLightBlock& info = sampler->m_blocks[blocks[b]];
                char name[64];
                if (info.patchX == -1)
                    std::snprintf(name, sizeof(name), "_s%i.dds", info.patchZ);
                else
                    std::snprintf(name, sizeof(name), "%02ix%02i.dds", info.patchX, info.patchZ);
                offsets.push_back(static_cast<unsigned int>(o));
                paths.push_back(writePath(root + (info.patchX == -1 ? ring : patches) + name));
                o += static_cast<size_t>(info.width) * info.height;
            }
            std::atomic<int> done(0);
            parallelFor(to - from, [&](size_t i) {
                const TerrainLightBlock& info = sampler->m_blocks[blocks[from + i]];
                const size_t count = static_cast<size_t>(info.width) * info.height;
                std::vector<unsigned int> texels(count);
                for (size_t k = 0; k < count; ++k)
                {
                    const TracerResult& light = results[offsets[i] + k];
                    const float sky = clampUnit(light.sky);
                    texels[k] = 0xFF000000u | static_cast<unsigned int>(reds[offsets[i] + k]) << 16
                              | channel(light.direct) << 8 | channel((1.0f - sky) * white + sky);
                }
                std::vector<unsigned char> file;
                if (info.patchX == -1)
                    makePlainLightmapFile(texels.data(), info.width, info.height, file);
                else
                    makeLightmapFile(texels.data(), info.width, info.height, file);
                if (writeFile(paths[i], file))
                    ++done;
            });
            written += done;
            for (unsigned int i = 0; i < samples; ++i)
                if (water[i])
                    m_generator.m_waterSunIntensity =
                        std::max(m_generator.m_waterSunIntensity, clampUnit(results[i].direct));
        }
        step("files", start);
        start = seconds();
        total += samples;
        from = to;
    }
    sampleable->destroyLightSampler(sampler);
    if (ok && written != static_cast<int>(end))
    {
        error = "some terrain lightmaps could not be written";
        ok = false;
    }
    char text[96];
    std::snprintf(text, sizeof(text), "; %d terrain lightmaps of %u samples, %u of %u lamps near", written, total,
                  static_cast<unsigned int>(m_lampDistances.size()), static_cast<unsigned int>(m_lamps.size()));
    m_steps += text;
    if (ok && block < 0)
        saveScene();
    return ok;
}

const LightmapSampleGrid* FastTrace::sampleFile(const StaticMeshTemplate* tmpl, int geom, int lod)
{
    char suffix[16] = ".samples";
    if (geom || lod)
        std::snprintf(suffix, sizeof(suffix), ".samp_%d%d", geom, lod);
    const std::string path = std::string(tmpl->getPath()) + "/Meshes/" + tmpl->getName() + suffix;
    const std::string key = lowered(path);
    const std::map<std::string, Source>::const_iterator found = m_samples.find(key);
    if (found != m_samples.end())
        return found->second.samples.get();
    Source& source = m_samples[key];
    std::vector<unsigned char> bytes;
    std::shared_ptr<LightmapSampleGrid> grid(new LightmapSampleGrid());
    if (::renddx9abi::engineFileExists(path) && readFile(path, bytes) && readSampleFile(bytes.data(), bytes.size(), *grid))
        source.samples = grid;
    return source.samples.get();
}

// Whether a mesh's lightmap coordinates are an unwrap: asked of a geom's first lod, for all of them, so that an object
// does not change from a picture to one light as it goes away.
bool FastTrace::unwrapped(const LightmapMesh* mesh, unsigned int geom)
{
    const std::pair<std::map<std::pair<const LightmapMesh*, unsigned int>, bool>::iterator, bool> added =
        m_unwrapped.insert(std::make_pair(std::make_pair(mesh, geom), false));
    if (added.second)
        added.first->second = lightmapUvsApart(*mesh, geom, 0);
    return added.first->second;
}

// The one light of an object, from its samples' (LightmapImage.h, oneLight).
unsigned int FastTrace::lightOfAll(const Target& target, const TracerSample* samples, const TracerResult* light,
                                   float white) const
{
    const LightInfo* sun = 0;
    for (size_t i = 0; i < m_lights.size(); ++i)
        if (!m_lights[i].isGI)
            sun = &m_lights[i];
    float length = 0.0f;
    if (sun)
        length = std::sqrt(sun->direction.x * sun->direction.x + sun->direction.y * sun->direction.y
                           + sun->direction.z * sun->direction.z);
    // The angle term of the trace's resolve pass (DirectionTracer.cpp).
    const float power = responsePower();
    const bool flat = m_generator.m_noPhongAngle != 0;
    const auto term = [power, flat](float facing) {
        return flat ? (facing > 0.1f ? 1.0f : 0.0f) : facing > 0.0f ? clampUnit(std::pow(facing, power)) : 0.0f; };
    const bool darkenedBySun = sun && (static_cast<unsigned int>(m_generator.m_generationMethod) & 1u) != 0;
    std::vector<OneLightSample> lit(target.count);
    for (unsigned int i = 0; i < target.count; ++i)
    {
        const float* const n = samples[i].normal;
        lit[i].sun = light[i].direct;
        lit[i].sky = light[i].sky;
        lit[i].openSky = 0.0f;
        const float toSun = sun ? n[0] * sun->direction.x + n[1] * sun->direction.y + n[2] * sun->direction.z : 0.0f;
        for (size_t l = 0; l < m_lights.size(); ++l)            // every sky light, seen whole
        {
            const LightInfo& from = m_lights[l];
            const float facing = n[0] * from.direction.x + n[1] * from.direction.y + n[2] * from.direction.z;
            if (from.isGI && facing > 0.0f && from.intensity > 0.0f)
                lit[i].openSky += (term(facing) * (darkenedBySun ? 1.0f - term(toSun) : 1.0f) + from.softness)
                                / (from.softness + 1.0f) * from.intensity;
        }
        lit[i].lamps = target.red.empty() ? 0 : target.red[i];
        // From the angle the trace counts as lit (TracerLight::thresholdTerm), and a little more for the shallowest.
        lit[i].facesSun = length > 0.0f && toSun > 0.15f * length;
        lit[i].inGround = target.inGround[i] != 0;
    }
    return oneLight(lit.data(), lit.size(), white);
}

bool FastTrace::traceBatch(std::vector<OccluderRecord>& records, std::vector<Target>& targets, size_t first, size_t end,
                           const std::vector<Variant>& variants, int& written, std::string& error)
{
    double start = seconds();
    // One grid per (mesh, geom, lod, size), made once for every object that has it.
    std::map<std::pair<std::pair<const void*, unsigned int>, std::pair<unsigned int, unsigned int> >, size_t> keys;
    std::vector<Shape> shapes;
    std::vector<const LightmapSampleGrid*> files;
    for (size_t t = first; t < end; ++t)
    {
        Target& target = targets[t];
        const std::pair<std::map<std::pair<std::pair<const void*, unsigned int>, std::pair<unsigned int, unsigned int> >,
                                 size_t>::iterator, bool> added = keys.insert(std::make_pair(
            std::make_pair(std::make_pair(static_cast<const void*>(target.mesh), target.geom * 64 + target.lod),
                           std::make_pair(target.width, target.height)), shapes.size()));
        if (added.second)
        {
            Shape shape;
            shape.mesh = target.mesh;
            shape.geom = target.geom;
            shape.lod = target.lod;
            shape.grid.width = target.width;
            shape.grid.height = target.height;
            shape.oneLight = target.oneLight;
            shapes.push_back(shape);
            const OccluderRecord& record = records[target.record];
            const Variant& variant = variants[target.variant];
            files.push_back(sampleFile(static_cast<const StaticMeshTemplate*>(geometryGetTemplate(record.geometry)),
                                       variant.first, variant.second));
        }
        target.shape = added.first->second;
    }
    parallelFor(shapes.size(), [&](size_t i) {
        Shape& shape = shapes[i];
        const unsigned int width = shape.grid.width, height = shape.grid.height;
        if (shape.oneLight)
            makeSurfaceSamples(*shape.mesh, shape.geom, shape.lod, kOneLightSide, shape.grid);
        else if (files[i])
        {
            shape.grid = *files[i];
            while (shape.grid.width > width)
                halveSampleGrid(shape.grid);
        }
        else
            makeSampleGrid(*shape.mesh, shape.geom, shape.lod, width, height, shape.grid);
        for (size_t k = 0; k < shape.grid.texels.size(); ++k)
            shape.present += lightmapTexelPresent(shape.grid.texels[k]) ? 1 : 0;
    });

    unsigned int samples = 0;
    std::vector<TracerSampleGroup> groups;
    for (size_t t = first; t < end; ++t)
    {
        Target& target = targets[t];
        target.first = samples;
        target.count = shapes[target.shape].present;
        samples += target.count;
        if (t == first || target.variant != targets[t - 1].variant)
        {
            const TracerSampleGroup group = { target.first, 0, kTerrainBit | 1u << target.variant };
            groups.push_back(group);
        }
        groups.back().count += target.count;
    }
    step("; sample grids", start);
    start = seconds();
    if (!m_tracer->beginSamples(samples, error))
        return false;
    world::IHeightmapCluster* const cluster = heightmapCluster();
    const size_t kTogether = 64;
    std::vector<std::vector<TracerSample> > placed(kTogether);
    std::map<size_t, std::vector<TracerSample> > oneLights;     // the samples of the targets with one light
    for (size_t t = first; t < end; t += kTogether)
    {
        const size_t count = std::min(kTogether, end - t);
        parallelFor(count, [&](size_t i) {
            const Target& target = targets[t + i];
            const LightmapSampleGrid& grid = shapes[target.shape].grid;
            const float* const m = records[target.record].transform.m;
            const float offset = m_generator.m_sampleOffset;
            std::vector<TracerSample>& out = placed[i];
            out.resize(target.count);
            size_t next = 0;
            for (size_t k = 0; k < grid.texels.size(); ++k)
            {
                const LightmapTexelSample& texel = grid.texels[k];
                if (!lightmapTexelPresent(texel))
                    continue;
                float moved[3];
                for (int a = 0; a < 3; ++a)
                    moved[a] = texel.position[a] + texel.normal[a] * offset;
                transformPoint(m, moved, out[next].position);
                transformNormal(m, texel.normal, out[next].normal);
                ++next;
            }
        });
        for (size_t i = 0; i < count; ++i)
        {
            Target& target = targets[t + i];
            m_tracer->setSamples(target.first, placed[i].data(), target.count);
            if (!lampLights(placed[i], 1u << target.variant, target.red, error))
                return false;
            const StaticMeshTemplate* const tmpl =
                static_cast<const StaticMeshTemplate*>(geometryGetTemplate(records[target.record].geometry));
            if (target.oneLight)
            {
                target.inGround.assign(target.count, 0);
                for (unsigned int k = 0; m_generator.m_renderTerrain && k < target.count; ++k)
                {
                    const float* const p = placed[i][k].position;
                    target.inGround[k] = p[1] < static_cast<float>(cluster->getHeightInWorldCoords(p[0], p[2])) ? 1 : 0;
                }
                oneLights[t + i] = placed[i];
            }
            if (!tmpl->m_isWater)
                continue;
            target.red.resize(target.count);
            for (unsigned int k = 0; k < target.count; ++k)
            {
                const float* const p = placed[i][k].position;
                target.red[k] = static_cast<unsigned char>(channel(
                    (p[1] - static_cast<float>(cluster->getHeightInWorldCoords(p[0], p[2]))) * 0.33333334f));
            }
        }
    }
    step("samples", start);
    start = seconds();
    if (!traceLights(groups, false, error))
        return false;
    step("light", start);
    start = seconds();

    const float white = (m_generator.m_generationMethod & 2) ? m_generator.m_skyWhite : 0.0f;
    std::atomic<int> done(0);
    std::vector<TracerResult> results;
    for (size_t t = first; t < end;)
    {
        size_t to = t;
        unsigned int count = 0;
        while (to < end && (to == t || count + targets[to].count <= 1u << 23))
            count += targets[to++].count;
        results.resize(count);
        if (!m_tracer->readResults(targets[t].first, count, results.data(), error))
            return false;
        parallelFor(to - t, [&](size_t i) {
            const Target& target = targets[t + i];
            const LightmapSampleGrid& grid = shapes[target.shape].grid;
            const TracerResult* light = results.data() + (target.first - targets[t].first);
            std::vector<unsigned int> texels(grid.texels.size(), 0);
            if (target.oneLight)
            {
                texels.assign(texels.size(), lightOfAll(target, oneLights.find(t + i)->second.data(), light, white));
                std::vector<unsigned char> file;
                makeLightmapFile(texels.data(), grid.width, grid.height, file);
                if (writeFile(target.path, file))
                    ++done;
                return;
            }
            size_t next = 0;
            for (size_t k = 0; k < texels.size(); ++k)
            {
                if (!lightmapTexelPresent(grid.texels[k]))
                    continue;
                const float sky = clampUnit(light[next].sky);
                const unsigned int red = target.red.empty() ? 0u : target.red[next];
                texels[k] = 0xFF000000u | red << 16 | channel(light[next].direct) << 8
                          | channel((1.0f - sky) * white + sky);
                ++next;
            }
            std::vector<unsigned int> copy(texels);
            for (int pass = 0; pass < 3; ++pass)
                dilateLightmap(copy.data(), texels.data(), grid.width, grid.height);
            if (g_keepLampLight)
                keepOldLampLight(replacedLightmap(target.path), grid.width, grid.height, texels);
            std::vector<unsigned char> file;
            makeLightmapFile(texels.data(), grid.width, grid.height, file);
            if (writeFile(target.path, file))
                ++done;
        });
        t = to;
    }
    written += done;
    step("files", start);
    return true;
}

bool FastTrace::objects(std::vector<OccluderRecord>& records, int index, int count, std::string& error)
{
    double start = seconds();
    std::vector<Target> targets;
    std::set<Variant> pairs;
    pairs.insert(Variant(0, 0));
    std::map<std::string, std::string> folders;                 // on disk, by the engine's name
    std::vector<Target> followers;                              // the other lods of the objects with one light
    int skipped = 0;
    for (size_t r = 0; r < records.size(); ++r)
    {
        void* const geometry = records[r].geometry;
        IGeometryTemplate* const tmpl = geometryGetTemplate(geometry);
        if (!tmpl || tmpl->getClassId() != kStaticMeshTemplateClassId)
        {
            ++skipped;
            continue;
        }
        const StaticMeshTemplate* const staticTemplate = static_cast<const StaticMeshTemplate*>(tmpl);
        if (staticTemplate->m_isRoad || staticTemplate->m_isVegetation)
            continue;                                           // traceRecord answers these untraced
        const LightmapMesh* const from = mesh(staticTemplate);
        for (int geom = geometryGetGeomCount(geometry) - 1; geom >= 0; --geom)
        {
            geometrySetGeom(geometry, geom);
            const int lods = geometryGetLodCount(geometry);
            const size_t firstOfGeom = targets.size();
            // A size of 0 for the first lod: its author wants no lightmap on it, and names no other lod (44 meshes).
            const bool unwanted = tmpl->getLightmapOverride() && tmpl->getLightmapSize(geom, 0) == 0;
            for (int lod = lods - 1; lod >= 0; --lod)
            {
                geometrySetLod(geometry, lod);
                const bool own = tmpl->getLightmapOverride();
                const int ownSize = own ? tmpl->getLightmapSize(geom, lod) : -1;
                if (ownSize == 0 && !unwanted)
                    continue;
                // The lods a low geometry quality skips are still in the file, ahead of the loaded ones.
                const size_t inFile = from && static_cast<size_t>(geom) < from->lods.size() ? from->lods[geom].size() : 0;
                const size_t fileLod = static_cast<size_t>(lod)
                                     + (inFile > static_cast<size_t>(lods) ? inFile - static_cast<size_t>(lods) : 0);
                if (fileLod >= inFile)
                {
                    ++skipped;
                    continue;
                }
                Target target;
                target.record = r;
                target.mesh = from;
                target.geom = static_cast<unsigned int>(geom);
                target.lod = static_cast<unsigned int>(fileLod);
                const std::string name = staticMeshLightmapFile(static_cast<StaticMesh*>(geometry), records[r].transform) + ".dds";
                const size_t slash = name.rfind('/') + 1;
                std::string& folder = folders[name.substr(0, slash)];
                if (folder.empty())
                {
                    // Asked for with a name of its own: the engine makes the file, and not every lightmap is traced.
                    const std::string probe = writePath(name.substr(0, slash) + "lightmap.tmp");
                    std::remove(probe.c_str());
                    folder = probe.substr(0, probe.size() - 12);
                }
                target.path = folder + name.substr(slash);
                // Water keeps its own: its red is the depth, not a light.
                target.oneLight = !staticTemplate->m_isWater && (unwanted || !unwrapped(from, target.geom));
                if (target.oneLight ? !(lightmapMeshArea(*from, target.geom, target.lod) > 0.0f)
                                    : ownSize == 0 || !from->hasLightmapUvs)
                {
                    ++skipped;
                    continue;
                }
                const LightmapSampleGrid* const file = target.oneLight ? 0 : sampleFile(staticTemplate, geom, lod);
                if (target.oneLight)
                    target.width = target.height = kOneLightSide;
                else if (file)
                {
                    target.width = file->width;
                    target.height = file->height;
                }
                else if (!fileLightmapSize(replacedLightmap(target.path), target.width, target.height))
                {
                    const float density = kDefaultDensity / static_cast<float>(1 << std::min(lod, 4));
                    const float side = density * std::sqrt(lightmapMeshArea(*from, target.geom, target.lod) / 0.45f);
                    target.width = 16;
                    while (target.width < 1024 && static_cast<float>(target.width) * 1.4142f < side)
                        target.width *= 2;
                    target.height = target.width;
                }
                while (!target.oneLight && ownSize > 0 && target.width > static_cast<unsigned int>(ownSize)
                       && target.height > 1)
                {
                    target.width /= 2;
                    target.height /= 2;
                }
                for (float modifier = target.oneLight ? 1.0f : m_generator.m_resolutionModifier;
                     modifier > 0.0f && modifier < 1.0f && target.width > 4 && target.height > 4; modifier *= 2.0f)
                {
                    target.width /= 2;
                    target.height /= 2;
                }
                const Variant variant(geom, static_cast<int>(fileLod));
                pairs.insert(variant);
                target.variant = static_cast<size_t>(geom) << 16 | fileLod;     // until the variants are numbered
                targets.push_back(target);
            }
            // The finest of its lods, the last here, is traced with one light; the others take that.
            if (targets.size() > firstOfGeom + 1 && targets.back().oneLight)
            {
                for (size_t t = firstOfGeom; t + 1 < targets.size(); ++t)
                {
                    targets[t].from = targets.back().path;
                    followers.push_back(targets[t]);
                }
                targets.erase(targets.begin() + static_cast<std::ptrdiff_t>(firstOfGeom), targets.end() - 1);
            }
        }
    }
    if (targets.empty())
    {
        error = "no object takes a lightmap";
        return false;
    }
    // Objects of one template in the same cubic metre share a file. The last one's light is kept, as the shipped trace
    // leaves it.
    std::map<std::string, size_t> last;
    for (size_t t = 0; t < targets.size(); ++t)
        last[lowered(targets[t].path)] = targets[t].record;
    targets.erase(std::remove_if(targets.begin(), targets.end(), [&last](const Target& target) {
        return last[lowered(target.path)] != target.record; }), targets.end());
    const size_t all = targets.size() + followers.size();
    std::vector<Variant> variants(pairs.begin(), pairs.end());
    if (variants.size() > kMaxVariants)
        variants.resize(kMaxVariants);
    for (size_t t = 0; t < targets.size(); ++t)
    {
        const Variant wanted(static_cast<int>(targets[t].variant >> 16), static_cast<int>(targets[t].variant & 0xFFFF));
        const std::vector<Variant>::const_iterator found = std::find(variants.begin(), variants.end(), wanted);
        targets[t].variant = found == variants.end() ? 0 : static_cast<size_t>(found - variants.begin());
    }
    // One scene's samples together, and near objects near each other.
    std::stable_sort(targets.begin(), targets.end(), [&records](const Target& a, const Target& b) {
        if (a.variant != b.variant)
            return a.variant < b.variant;
        const Vec3& p = records[a.record].position;
        const Vec3& q = records[b.record].position;
        const float pz = std::floor(p.z / 96.0f), qz = std::floor(q.z / 96.0f);
        return pz != qz ? pz < qz : p.x < q.x;
    });
    step("; objects", start);
    if (!scene(variants, error))
        return false;
    gatherLights();
    if (index < 0 && records.size() > 1)
    {
        recordScene("objects");
        if (!compareScenes(error))
            return false;
    }
    if (m_partial)
    {
        // The lightmaps the changes reach, and those that are not there: a moved object's has a new name.
        std::vector<Target> wanted;
        for (size_t t = 0; t < targets.size(); ++t)
        {
            unsigned int width, height;
            if (reached(lightmapPlacedBox(meshBox(targets[t].mesh), records[targets[t].record].transform.m))
                || !fileLightmapSize(replacedLightmap(targets[t].path), width, height))
                wanted.push_back(targets[t]);
        }
        targets.swap(wanted);
    }
    int written = 0;
    for (size_t first = 0; first < targets.size();)
    {
        size_t end = first;
        unsigned long long texels = 0;
        while (end < targets.size()
               && (end == first || texels + static_cast<unsigned long long>(targets[end].width) * targets[end].height
                                       <= m_tracer->maxSamples()))
        {
            texels += static_cast<unsigned long long>(targets[end].width) * targets[end].height;
            ++end;
        }
        if (!progress(100.0f * static_cast<float>(first) / static_cast<float>(targets.size()), "Object lightmaps", index,
                      count))
        {
            error = "stopped";
            return false;
        }
        if (!traceBatch(records, targets, first, end, variants, written, error))
            return false;
        first = end;
    }

    start = seconds();
    int oneLights = 0;
    std::set<std::string> traced;
    for (size_t t = 0; t < targets.size(); ++t)
        if (targets[t].oneLight)
        {
            ++oneLights;
            traced.insert(targets[t].path);
        }
    for (size_t t = 0; t < followers.size(); ++t)
    {
        unsigned int width, height;
        std::vector<unsigned char> bytes;
        if (m_partial && !traced.count(followers[t].from)
            && fileLightmapSize(replacedLightmap(followers[t].path), width, height))
            continue;
        if (readDiskFile(replacedLightmap(followers[t].from), bytes) && writeFile(followers[t].path, bytes))
            ++written;
        targets.push_back(followers[t]);
    }
    // Each object shows its new lightmaps, as after a shipped trace: createLightSampler dropped the loaded one and
    // destroyLightSampler loads the file again.
    for (size_t t = 0; t < targets.size(); ++t)
    {
        StaticMesh* const shown = static_cast<StaticMesh*>(records[targets[t].record].geometry);
        const Variant variant = targets[t].from.empty()
            ? variants[targets[t].variant]
            : Variant(static_cast<int>(targets[t].variant >> 16), static_cast<int>(targets[t].variant & 0xFFFF));
        geometrySetGeom(shown, variant.first);
        geometrySetLod(shown, variant.second);
        const unsigned int key = static_cast<unsigned int>(shown->getLodIndex() + 10 * shown->getGeomIndex());
        dx9rend::EngineTexture*& slot = shown->m_map260[key].texture;
        if (slot && --slot->refCount == 0)
        {
            dx9rend::textureDtor(slot);
            ::renddx9abi::engineFree(slot);
        }
        slot = 0;
        ILightSampleable* const sampleable = static_cast<ILightSampleable*>(shown->queryInterface(kIIDLightSampleable));
        if (sampleable && shown->m_transform)
            sampleable->destroyLightSampler(0);
    }
    step("; shown", start);
    for (size_t r = 0; r < records.size(); ++r)
        if (IGeometryTemplate* const tmpl = geometryGetTemplate(records[r].geometry))
            if (tmpl->getClassId() == kStaticMeshTemplateClassId)
            {
                geometrySetGeom(records[r].geometry, 0);
                geometrySetLod(records[r].geometry, 0);
            }
    char text[224];
    std::snprintf(text, sizeof(text), "; %d of %u object lightmaps written, one light for %d objects without an unwrap "
                  "or a lightmap size, %d objects or lods left out, %u lamps", written, static_cast<unsigned int>(all),
                  oneLights, skipped, static_cast<unsigned int>(m_lamps.size()));
    m_steps += text;
    if (written != static_cast<int>(targets.size()))
    {
        error = "some object lightmaps could not be written";
        return false;
    }
    if (index < 0 && records.size() > 1)
        saveScene();
    return true;
}

// Kept between the calls of one list of single objects.
std::unique_ptr<FastTrace> g_trace;

// What the fast trace leaves to the shipped one.
bool declined(const LightmapGeneration& generator)
{
    const char* const why = !g_enabled ? "switched off"
        : !generator.m_enableIntensityLightmaps ? "colour lightmaps"
        : generator.m_lightmapFormat != 1 ? "DXT5 lightmaps"
        : generator.m_onlyNearest ? "onlyNearest"
        : generator.m_shadowsNearCamera >= 0.0f ? "shadowsNearCamera" : 0;
    if (why)
        g_report = std::string("fast trace not used: ") + why;
    return why != 0;
}

} // anonymous namespace


bool fastLightmapTraceEnabled() { return g_enabled; }
void setFastLightmapTraceEnabled(bool enabled) { g_enabled = enabled; }
bool fastLightmapTraceKeepsLampLight() { return g_keepLampLight; }
void setFastLightmapTraceKeepsLampLight(bool keep) { g_keepLampLight = keep; }
const std::string& fastLightmapTraceSceneBefore() { return g_sceneBefore; }
void setFastLightmapTraceSceneBefore(const std::string& path) { g_sceneBefore = path; }
const std::string& fastLightmapTraceSceneAfter() { return g_sceneAfter; }
void setFastLightmapTraceSceneAfter(const std::string& path) { g_sceneAfter = path; }
const std::string& fastLightmapTraceOldLightmaps() { return g_oldLightmaps; }
void setFastLightmapTraceOldLightmaps(const std::string& folder) { g_oldLightmaps = folder; }
const std::string& fastLightmapTraceReport() { return g_report; }

bool fastTraceTerrain(LightmapGeneration& generator, int block, bool& result)
{
    result = false;
    if (declined(generator))
        return !g_sceneBefore.empty();
    FastTrace trace(generator);
    std::string error;
    if (!trace.start(error))
    {
        g_report = "fast trace not used: " + error;
        return !g_sceneBefore.empty();
    }
    result = trace.terrain(block, error);
    g_report = trace.steps() + (result ? "" : "; FAILED: " + error);
    return true;
}

bool fastTraceObjects(LightmapGeneration& generator, std::vector<OccluderRecord>& records, int index, int count,
                      bool& result)
{
    result = false;
    if (declined(generator))
        return !g_sceneBefore.empty();
    if (index <= 0 || !g_trace)
        g_trace.reset(new FastTrace(generator));
    std::string error;
    if (!g_trace->start(error))
    {
        g_trace.reset();
        g_report = "fast trace not used: " + error;
        return !g_sceneBefore.empty();
    }
    result = g_trace->objects(records, index, count, error);
    g_report = g_trace->steps() + (result ? "" : "; FAILED: " + error);
    if (index < 0 || index + 1 >= count)
        g_trace.reset();
    return true;
}

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_EDITOR && _WIN32
#endif // BF2_IMAGE_RENDDX9
