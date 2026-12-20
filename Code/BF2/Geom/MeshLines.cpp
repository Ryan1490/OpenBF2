// [CHOSEN, not recovered] docs/jobs.md.

#ifdef BF2_IMAGE_RENDDX9
#include "MeshLines.h"

#include "IGeometryTemplate.h"
#include "XpLightManager.h"
#include "../../RendDX9Abi/Frontier.h"
#include "../../RendDX9Abi/PluginEntry.h"     // dice::hfe::classManager
#include "../../RendDX9Abi/ThunkAbi.h"
#include "../Core/ClassManager.h"
#include "../Game/Objects/IObject.h"
#include "../Game/Objects/ObjectLayoutAccess.h"
#include "../Scene/Object/ObjectManager.h"

namespace dice { namespace hfe {
extern IBase* objectManager;
namespace geom {
extern LightManager* g_LightManager;
namespace {

const unsigned int kBundledMeshClass = 0x870CA651u;
const unsigned int kSkinnedMeshClass = 0x870CA652u;
const unsigned int kStaticMeshClass  = 0x870CA653u;

// While a geometry pass runs: the host's batch, asked for lines or not.
const world::LineBatch* g_passBatch = 0;

bool acceptsOtherRoots(const world::LineQuery& query, const world::IObject*, const world::IObject* root)
{
    return root != query.subject[0];
}

world::LineQuery verticalLine(const Vec3& position, float y)
{
    world::LineQuery query;
    query.from = position;
    query.direction.x = 0.0f;
    query.direction.y = y;
    query.direction.z = 0.0f;
    query.accepts = 0;
    query.subject[0] = query.subject[1] = query.subject[2] = 0;
    query.flags = 0u;
    query.includeDynamic = false;
    query.firstHit = false;
    return query;
}

void** geometrySlots(void* geometry) { return *reinterpret_cast<void***>(geometry); }

} // anonymous namespace

world::LineQuery heightLine(const Vec3& position, float y, const void* root)
{
    world::LineQuery query = verticalLine(position, y);
    query.accepts = &acceptsOtherRoots;
    query.subject[0] = root;
    query.includeDynamic = true;
    return query;
}

world::LineQuery sunHeightLine(const Vec3& position, float y)
{
    return verticalLine(position, y);
}

world::LineQuery roofLine(const Vec3& position, float y, const void* root)
{
    world::LineQuery query = verticalLine(position, y);
    query.accepts = &acceptsOtherRoots;
    query.subject[0] = root;
    return query;
}

void askHeightLines(const world::LineBatch& batch, const Vec3& position, float radius, const void* root)
{
    batch.ask(heightLine(position, radius * -4.0f, root));
    batch.ask(sunHeightLine(position, -g_LightManager->getShadowSunHeightOverFade().y));
    batch.ask(roofLine(position, g_LightManager->getShadowRoofRayLength(), root));
}

bool traceMeshLine(const world::LineQuery& query, world::ObjectPredicator* filter, bool includeTerrain, bool terrainTwoSided,
                   world::IObject*& hitObject, Vec3& hitPoint, Vec3& hitNormal, int& hitPart)
{
    bool hit = false;
    const world::LineAnswer answer = g_passBatch
        ? g_passBatch->answer(query, includeTerrain, terrainTwoSided, hit, hitObject, hitPoint, hitNormal) : world::kLineUnknown;
    if (answer == world::kLineKnown)
        return hit;
    hit = reinterpret_cast<world::ObjectManager*>(objectManager)->intersectLine(
        hitObject, hitPoint, hitNormal, hitPart, query.from, query.direction, filter, query.includeDynamic, query.firstHit,
        includeTerrain, terrainTwoSided, 0);
    if (answer == world::kLineUnknownTell)
        g_passBatch->tell(query, hit, hitObject, hitPoint, hitNormal);
    return hit;
}

MeshLinePass::MeshLinePass() : m_batch(0)
{
    if (::dice::hfe::classManager)
        g_passBatch = static_cast<const world::LineBatch*>(
            ::dice::hfe::classManager->getSimpleSingleton(renddx9abi::HostString(world::kLineBatchName)));
    if (g_passBatch && g_passBatch->begin())
        m_batch = g_passBatch;
}

MeshLinePass::~MeshLinePass()
{
    if (g_passBatch)
        g_passBatch->end();
    g_passBatch = 0;
}

// The objects and the geometries that objectDrawerDeferredGeometryPass draws. What the draw decides otherwise costs a line asked for
// in vain, or a line traced where the draw needs it.
void MeshLinePass::ask(world::IObject* const* begin, world::IObject* const* end)
{
    if (!m_batch)
        return;
    const bool lights = lightLinesAreNeeded();
    for (world::IObject* const* cursor = begin; cursor != end; ++cursor)
    {
        world::IObject* const object = *cursor;
        if (!object)
            continue;
        const unsigned int flags = object->getFlags();
        if ((flags & world::IObject::OFIsDisabled) != 0 || (flags & world::IObject::OFIsVisible) == 0)
            continue;
        void* geometry = world::object_detail::LayoutAccess::geometry(object);
        while (geometry)
        {
            typedef void* (__thiscall* PointerFn)(void*);
            const unsigned int type = static_cast<IGeometryTemplate*>(
                reinterpret_cast<PointerFn>(geometrySlots(geometry)[0x38 / 4])(geometry))->getClassId();
            if (type == kSkinnedMeshClass)
                skinnedMeshAskLines(*static_cast<SkinnedMesh*>(geometry), lights, *m_batch);
            else if (type == kBundledMeshClass)
                bundledMeshAskLines(*static_cast<BundledMesh*>(geometry), lights, *m_batch);
            else if (type == kStaticMeshClass && lights)
                staticMeshAskLines(*static_cast<StaticMesh*>(geometry), *m_batch);
            geometry = reinterpret_cast<PointerFn>(geometrySlots(geometry)[0xCC / 4])(geometry);
        }
    }
}

void MeshLinePass::run()
{
    if (m_batch)
        m_batch->run();
}

} } }
#endif
