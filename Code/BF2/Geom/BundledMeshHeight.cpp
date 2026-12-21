// [CHOSEN, not recovered] split of the attested Geom/BundledMesh.cpp path.
// Renderer PE 10104160 (height), 101069D0/10106A20 (filters), and 10105E60..10105F6A
// (additive trace). Full instructions read; the dedicated ELF has no renderer body.
#ifdef BF2_IMAGE_RENDDX9
#include "BundledMesh.h"
#include "BundledMeshTemplate.h"
#include "BundledMeshStateManager.h"
#include "MeshLines.h"                        // [CHOSEN, not recovered] docs/jobs.md
#include "StaticMesh.h"
#include "XpLightManager.h"
#include "../Game/Objects/IObject.h"
#include "../Game/Objects/IPlayer.h"
#include "../Game/Objects/ObjectLayoutAccess.h"
#include "../RendDX9/RendDX9Base.h"
#include "../RendMisc/IRenderView.h"
#include "../Scene/Object/ObjectManager.h"
#include "../Scene/Object/ObjectPredicator.h"
#include "../Scene/Object/PlayerManager.h"

namespace dice { namespace hfe {
extern IBase* objectManager;
extern IBase* playerManager;
namespace geom {
extern LightManager* g_LightManager;
namespace {

// The instance publishes a flat PE table. Keep the repeated +A4 calls: its result
// is refreshed at each shipped site rather than cached across a collision callback.
world::IObject* meshRoot(BundledMesh* mesh)
{
    typedef world::IObject* (__thiscall* Function)(void*);
    return reinterpret_cast<Function>(mesh->m_vptr[0xA4 / 4])(mesh);
}
const Vec3& meshPosition(const BundledMesh* mesh)
{
    return *reinterpret_cast<const Vec3*>(&mesh->m_partTransforms[0]->m[12]);
}

// These four-slot predicates have no virtual destructor on either ABI. The actual
// ObjectManager +68 interface takes ObjectPredicator*, including in the native host.
class BundledRootIgnorePredicator : public world::ObjectPredicator
{
public:
    // PE 0x101069D0
    virtual bool predicate(world::IObject* object)
    { return staticMeshRootParent(object) != root; }
    virtual unsigned int getFlags() const { return 0; }
    virtual bool performCulling(world::IObject*) { return true; }
    virtual bool predicateSurface(int) { return true; }
    void* root;
};

// 1025B224 is the renderer's shared ObjectFlagPredicator(0), initialized at
// Its complete predicate 101C7EB0 still reads the object's flags.
class BundledFlagPredicator : public world::ObjectPredicator
{
public:
    BundledFlagPredicator() : flags(0) {}
    virtual bool predicate(world::IObject* object)
    { return (world::object_detail::LayoutAccess::flags(object) & flags) == flags; }
    virtual unsigned int getFlags() const { return flags; }
    virtual bool performCulling(world::IObject*) { return true; }
    virtual bool predicateSurface(int) { return true; }
    unsigned int flags;
};
BundledFlagPredicator heightFlags;

class BundledAdditivePredicator : public world::ObjectPredicator
{
public:
    // The owner rejection precedes root/player and geometry tests.
    // PE 0x10106A20
    virtual bool predicate(world::IObject* object)
    {
        if (owner == object)
            return false;
        if (object)
        {
            world::IObject* const root =
                static_cast<world::IObject*>(staticMeshRootParent(object));
            if (root)
            {
                world::IPlayer* const player =
                    reinterpret_cast<world::PlayerManager*>(playerManager)->getLocalHumanPlayer();
                if (player && player->hasFirstPersonView() && player->getVehicle() == root)
                    return false;
            }
        }
        // There is no null-object guard here in the shipped callback.
        void* const geometry = world::object_detail::LayoutAccess::geometry(object);
        if (geometry && geometry != mesh)
        {
            typedef MeshTemplate* (__thiscall* GetTemplate)(void*);
            MeshTemplate* const objectTemplate = reinterpret_cast<GetTemplate>(
                (*static_cast<void***>(geometry))[0x38 / 4])(geometry);
            if (objectTemplate->getClassId() == 0x870CA651u &&
                static_cast<BundledMeshTemplate*>(objectTemplate)->m_hasEnvironmentMap)
                return false;
        }
        return true;
    }
    virtual unsigned int getFlags() const { return 0; }
    virtual bool performCulling(world::IObject*) { return true; }
    virtual bool predicateSurface(int) { return true; }
    BundledMesh* mesh;
    void* owner;
};
} // anonymous namespace

// PE 0x10104160: height over terrain, shadow-sun height and the under-roof probe.
void BundledMesh::updateHeightOverTerrain()
{
    if (!m_heightmapCluster || !m_ownerObject)
        return;

    // Retail uses process-wide scratch, resets hitObject only before the first
    // probe, and shares the root filter between the first and third probes.
    static Vec3 down = {0.0f, 0.0f, 0.0f};
    static Vec3 up = {0.0f, 0.0f, 0.0f};
    down.y = meshRoot(this)->getVisualBoundingRadius() * -4.0f;
    up.y = g_LightManager->getShadowRoofRayLength();
    static Vec3 hitPoint = {0.0f, 0.0f, 0.0f};
    static Vec3 hitNormal = {0.0f, 0.0f, 0.0f};
    static world::IObject* hitObject;
    hitObject = 0;
    static int hitPart;
    static BundledRootIgnorePredicator rootFilter;
    rootFilter.root = meshRoot(this);
    if (traceMeshLine(heightLine(meshPosition(this), down.y, rootFilter.root), &rootFilter, true, true,
                      hitObject, hitPoint, hitNormal, hitPart))
        m_heightOverTerrain = meshPosition(this).y - hitPoint.y;
    else
        m_heightOverTerrain = meshRoot(this)->getVisualBoundingRadius() * 4.0f;

    const Vec2& fadeRange = g_LightManager->getShadowSunHeightOverFade();
    down.y = -fadeRange.y;
    if (traceMeshLine(sunHeightLine(meshPosition(this), down.y), &heightFlags, true, true,
                      hitObject, hitPoint, hitNormal, hitPart))
        m_shadowSunHeight = meshPosition(this).y - hitPoint.y;
    else
        m_shadowSunHeight = fadeRange.y;

    m_heightOverTerrain -= meshRoot(this)->getVisualBoundingRadius();
    if (m_heightOverTerrain < 0.0f)
        m_heightOverTerrain = 0.0f;
    float radius = meshRoot(this)->getVisualBoundingRadius();
    if (radius < 2.0f)
        radius = 2.0f;
    m_heightOverTerrain /= radius;
    m_underRoof = traceMeshLine(roofLine(meshPosition(this), up.y, rootFilter.root), &rootFilter, false, false,
                                hitObject, hitPoint, hitNormal, hitPart);
}

// [CHOSEN, not recovered] docs/jobs.md. BundledAdditivePredicator::predicate over values read once: subject[0] is the mesh,
// subject[1] its owner, subject[2] what the local player looks out of, or 0.
static bool acceptsAroundGlow(const world::LineQuery& query, const world::IObject* object, const world::IObject* root)
{
    if (query.subject[1] == object)
        return false;
    if (query.subject[2] && root == query.subject[2])
        return false;
    void* const geometry = world::object_detail::LayoutAccess::geometry(const_cast<world::IObject*>(object));
    if (geometry && geometry != query.subject[0])
    {
        typedef MeshTemplate* (__thiscall* GetTemplate)(void*);
        MeshTemplate* const objectTemplate = reinterpret_cast<GetTemplate>(
            (*static_cast<void***>(geometry))[0x38 / 4])(geometry);
        if (objectTemplate->getClassId() == 0x870CA651u &&
            static_cast<BundledMeshTemplate*>(objectTemplate)->m_hasEnvironmentMap)
            return false;
    }
    return true;
}

static world::LineQuery glowLine(const BundledMesh* mesh, const Vec3& origin, const Vec3& direction)
{
    world::IPlayer* const player =
        reinterpret_cast<world::PlayerManager*>(playerManager)->getLocalHumanPlayer();
    world::LineQuery query;
    query.from = origin;
    query.direction = direction;
    query.accepts = &acceptsAroundGlow;
    query.subject[0] = mesh;
    query.subject[1] = mesh->m_ownerObject;
    query.subject[2] = player && player->hasFirstPersonView() ? player->getVehicle() : 0;
    query.flags = 0u;
    query.includeDynamic = true;
    query.firstHit = false;
    return query;
}

// The lines that the draw is about to trace: the heights every other frame, the glow's when the last frame traced it.
void bundledMeshAskLines(BundledMesh& mesh, bool lights, const world::LineBatch& batch)
{
    if (!g_bundledMeshStateManager->getEnabled() || !mesh.m_template->m_loaded || !mesh.m_partTransforms
        || mesh.m_parameters.transparency.value < 1.0e-5f)
        return;
    const unsigned int frame = dx9rend::rendererFrameOrdinal();
    if (frame - mesh.m_heightFrame >= 2 && mesh.m_heightmapCluster && mesh.m_ownerObject)
    {
        world::IObject* const root = meshRoot(&mesh);
        askHeightLines(batch, meshPosition(&mesh), root->getVisualBoundingRadius(), root);
    }
    if (lights && mesh.m_parameters.transparency.value >= 1.0f)
        askLightLines(&mesh, mesh.m_shadowFade == 0.0f ? 0x8B09u : 0x8B01u, g_LightManager->getMaxLightsPerBundledMesh(), batch);
    if (mesh.m_additiveLineFrame + 1 >= frame)
    {
        const Vec3& origin = *reinterpret_cast<const Vec3*>(&dx9rend::rendererGetRenderView()->getViewMatrixPtr()->m[12]);
        const Vec3& position = *reinterpret_cast<const Vec3*>(&mesh.getGeometryTransformation()->m[12]);
        const Vec3 direction = { position.x - origin.x, position.y - origin.y, position.z - origin.z };
        batch.ask(glowLine(&mesh, origin, direction));
    }
}

bool bundledMeshTraceAdditive(BundledMesh* mesh, const Vec3& origin,
                              const Vec3& direction, void*& resultObject)
{
    // The draw's separate scratch at 1025AA20..48 survives across calls.
    static Vec3 hitPoint = {0.0f, 0.0f, 0.0f};
    static Vec3 hitNormal = {0.0f, 0.0f, 0.0f};
    static world::IObject* hitObject;
    hitObject = 0;
    static int hitPart;
    static BundledAdditivePredicator filter;
    filter.mesh = mesh;
    filter.owner = mesh->m_ownerObject;
    mesh->m_additiveLineFrame = dx9rend::rendererFrameOrdinal();
    const bool hit = traceMeshLine(glowLine(mesh, origin, direction), &filter, true, true,
                                   hitObject, hitPoint, hitNormal, hitPart);
    resultObject = hitObject;
    return hit;
}
} } }
#endif
