// Point collision responses against terrain and objects. [INFERRED] Source path.

#include "PointResponsePhysics.h"
#include "MomentArithmetic.h"

#include <math.h>
#include <float.h>
#include <string.h>

#include "../Core/Ids.h"
#include "../Game/Objects/IObject.h"
#include "../Game/Objects/IPlayer.h"
#include "../Game/Objects/IObjectTemplate.h"          // solveImpulse: the contact object's template CID
#include "../Game/Objects/ObjectLayoutAccess.h"       // the object's +0x44 node, +0x48 response
#include "CollisionStats.h"                           // the per-frame terrain-query counter
#include "CollisionManager.h"
#include "GeomUtil.h"
#include "ICollisionMesh.h"
#include "LatencyCompensation.h"
#include "../Math/Mat4.h"
#include "../Scene/Object/ObjectManager.h"
#include "../Scene/Object/ObjectUtil.h"
#include "HeightmapCluster.h"                         // intersectRayInWorldCoords / getWaterLevelInWorldCoords
#include "IPhysicsNode.h"
#include "SweptTarget.h"                              // [CHOSEN, not recovered] docs/retail-fixes.md
#include "TargetMotion.h"
#include "../Game/Objects/Projectiles/GenericProjectile.h"

namespace dice {
namespace hfe {
namespace world {

extern IBase* heightmapCluster;                       // ds:0x8ABAF24 - Core/Globals.cpp
IPlayer* projectileOwner(void* projectile);            // typed IProjectileObject seam in GenericProjectile.cpp

// Wake speed, impulse nudge and debug-distance tunables.
// [CHOSEN] Representation flattens original value/pointer pairs to their values.
namespace {
float s_wakeSpeedThreshold = 0.0099999998f;
float s_nudgeMagnitude     = 10.0f;
float s_debugLineDistance  = 0.0f;                    // 0x8ABA808; name [INFERRED]

// [CHOSEN, not recovered] GenericProjectile is the interface's only implementor.
GenericProjectile* roundOf(IObject* object)
{
    void* const face = object ? object->queryInterface(IID_IProjectileObject) : 0;
    return face ? static_cast<GenericProjectile*>(static_cast<IProjectileObject*>(face)) : 0;
}
} // namespace

// StaticResponsePhysics ctor, then the defaults.
PointResponsePhysics::PointResponsePhysics()
{
    m_contactDepthSq = -1.0f;
    m_refCount = 1;
    m_collisionChecked = 0;
    m_contactObject = 0;
    m_contactPoint.x = m_contactPoint.y = m_contactPoint.z = 0.0f;
    m_contactPosition.x = m_contactPosition.y = m_contactPosition.z = 0.0f;
    m_contactSurfaceSpeed.x = m_contactSurfaceSpeed.y = m_contactSurfaceSpeed.z = 0.0f;
    m_contactSpeed.x = m_contactSpeed.y = m_contactSpeed.z = 0.0f;
    m_contactScale = 0.0f;
    m_contactFraction = 0.0f;
    m_contactNormal.x = m_contactNormal.y = m_contactNormal.z = 0.0f;
    m_contactOwnMaterial = 0;
    m_contactMaterial = 0;
    m_hasFaceInfo = false;
    m_faceInfo = 0;
    m_underWaterDepth = 0.0f;
    m_metMoving = false;
    m_metOff.x = m_metOff.y = m_metOff.z = 0.0f;
}

PointResponsePhysics::~PointResponsePhysics() {}

void PointResponsePhysics::addRef()  { ++m_refCount; }
int  PointResponsePhysics::getRef()  { return m_refCount; }
int  PointResponsePhysics::release()
{
    const int r = --m_refCount;
    if (r == 0) delete this;
    return r;
}

void* PointResponsePhysics::queryInterface(unsigned int iid) const
{
    if (iid == IID_IBase)             return const_cast<PointResponsePhysics*>(this);
    if (iid == IID_IResponsePhysics)  return const_cast<PointResponsePhysics*>(this);
    return 0;
}

unsigned int PointResponsePhysics::getClassID() const              { return CID_PointResponsePhysics; }
void PointResponsePhysics::setCollisionChecked(unsigned int v)     { m_collisionChecked = v; }
unsigned int PointResponsePhysics::getCollisionChecked() const     { return m_collisionChecked; }

// Sweeps the point through collision LOD 0 with an optional compensated target pose.
// Requires the own node and preserves owner/root exclusion, repeated reads, and
// inverse-before-forward transform order. The trailing bool is unused.
void PointResponsePhysics::checkObjectVsObject(IObject* object, IObject* other, float dt, bool)
{
    typedef object_detail::LayoutAccess L;
    if (!m_enabled)
        return;
    GenericProjectile* const round = roundOf(object);           // [CHOSEN, not recovered]
    if (object)
    {
        void* const projectile = object->queryInterface(IID_IProjectileObject);
        if (projectile)
        {
            IPlayer* const owner = projectileOwner(projectile);
            if (owner)
            {
                IObject* const ownerRoot = getRootParent(owner->getVehicle());
                if (ownerRoot == getRootParent(other))
                    return;
            }
        }
    }

    IPhysicsNode* const node = static_cast<IPhysicsNode*>(L::physicsNode(object));
    if (!L::responsePhysics(other))
        return;
    if (!other->hasCollisionLod(0))
        return;
    ICollisionMesh* const mesh = static_cast<ICollisionMesh*>(L::collisionMesh(other));
    IPhysicsNode* const ownNode = static_cast<IPhysicsNode*>(L::physicsNode(object));
    IPhysicsNode* const otherRootNode = static_cast<IPhysicsNode*>(L::physicsNode(getRootParent(other)));
    (void)object->getAbsoluteTransformation();
    const Vec3& velocity = node->getLinearIntegrationVelocity();
    const Vec3 sweep = {dt * velocity.x, dt * velocity.y, dt * velocity.z};
    const Vec3 end = node->getAbsolutePosition();
    const Vec3 start = {end.x - sweep.x, end.y - sweep.y, end.z - sweep.z};
    Vec3 normal = {}, position = {};
    float planeDistance, along;
    int material = 0;
    int face = 0;                                    // CollisionFaceInfo is a four-byte POD
    CollisionFaceInfo* const faceInfo = reinterpret_cast<CollisionFaceInfo*>(&face);
    ++collisionStatsData->unknown08;

    bool hit;
    IPhysicsNode* const otherNode = static_cast<IPhysicsNode*>(L::physicsNode(other));
    // [CHOSEN, not recovered] docs/retail-fixes.md, "A round is tested against a target on its way".
    const bool onItsWay = round && !target_motion::asRetail() && target_motion::canMove(*other);
    Mat4 at;
    Vec3 seenFrom = start;
    if (onItsWay)
    {
        const float back = round->getStepsBack();
        at = target_motion::poseBefore(*other, back);
        seenFrom = swept::carried(start, target_motion::poseBefore(*other, back + dt / swept::kStep), at);
        const Vec3 way = {end.x - seenFrom.x, end.y - seenFrom.y, end.z - seenFrom.z};
        Mat4 inverse = Mat4::getIdentity();
        inverse.setInverse(at);
        hit = mesh->getDistance(0, false, at, inverse, seenFrom, way, normal, position,
                                planeDistance, along, &material, faceInfo, true, false);
    }
    else if (LatencyCompensation::m_isEnabled && otherNode && otherNode->hasLatencyCompensation())
    {
        float latency = 0.0f;
        void* const projectile = object->queryInterface(IID_IProjectileObject);
        if (projectile)
            latency = LatencyCompensation::getLatency(projectileOwner(projectile));
        const Mat4& transform = otherNode->getLatencyCompensatedTransformation(latency, 0);
        Mat4 inverse = Mat4::getIdentity();
        inverse.setInverse(transform);
        hit = mesh->getDistance(0, false, transform, inverse, start, sweep, normal, position,
                                planeDistance, along, &material, faceInfo, true, false);
    }
    else
    {
        const Mat4& inverse = other->getInvAbsoluteTransformation();
        const Mat4& transform = other->getAbsoluteTransformation();
        hit = mesh->getDistance(0, false, transform, inverse, start, sweep, normal, position,
                                planeDistance, along, &material, faceInfo, true, false);
    }

    if (s_debugLineDistance > 0.0f)
    {
        Mat4 camera = Mat4::getIdentity();
        objectManager->getCameraInfo(&camera, 0, 0);
        Vec3 lineStart = start;
        const Vec3& cameraPosition = *reinterpret_cast<const Vec3*>(&camera.m[12]);
#if DEDICATED && !defined(_MSC_VER)
        // ELF 0x08364105..0x08364115 compares the unspilled distance return.
        const bf2x87::Real distance=moment_arithmetic::closestDistance(cameraPosition,&end,&lineStart);
#else
        const float distance = getClosestDistanceToLine(cameraPosition, &end, &lineStart);
#endif
        if (s_debugLineDistance > distance)
            collisionManager->drawLine(end, lineStart, 0xFF0000FFu);
    }
    if (hit)
    {
        // [PLATFORM] The two ports evaluate these virtual speed accessors in opposite orders.
#if defined(_WIN32)
        const Vec3& surfaceSpeed = otherRootNode ? otherRootNode->getTangentSpeed(position) : Vec3::getZero();
        const Vec3& ownSpeed = ownNode->getPositionalSpeed();
#else
        const Vec3& ownSpeed = ownNode->getPositionalSpeed();
        const Vec3& surfaceSpeed = otherRootNode ? otherRootNode->getTangentSpeed(position) : Vec3::getZero();
#endif
        const Vec3 relativeSpeed = {ownSpeed.x - surfaceSpeed.x, ownSpeed.y - surfaceSpeed.y,
                                   ownSpeed.z - surfaceSpeed.z};
        doResponse(object, other, position, planeDistance, normal, material, faceInfo,
                   relativeSpeed, otherRootNode);
        if (onItsWay)
            metOnItsWay(position, start, seenFrom, at);
    }
}

// Records only a deeper object contact. Requires a valid other object; the final node argument is unused.
// Preserve both position queries, the other object's position in the surface-speed field and the
// four-byte opaque face-info copy.
void PointResponsePhysics::doResponse(IObject* object, IObject* other, const Vec3& point,
                                      float fraction, const Vec3& normal, int material,
                                      CollisionFaceInfo* faceInfo, const Vec3& speed,
                                      IPhysicsNode*)
{
    const Vec3& position = object->getAbsolutePosition();
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x083643B8..0x083643F6: live differences and X/Y/Z square sum; compare before store.
    using namespace moment_arithmetic;
    const Real depthSq=squaredXYZ(difference(point,position));
    if (!greater(depthSq,wide(m_contactDepthSq))) return;
    m_contactDepthSq=store(depthSq);
#else
    const float dx = point.x - position.x;
    const float dy = point.y - position.y;
    const float dz = point.z - position.z;
    const float depthSq = dz * dz + dy * dy + dx * dx;
    if (!(depthSq > m_contactDepthSq))
        return;

    m_contactDepthSq = depthSq;
#endif
    m_metMoving = false;                                        // [CHOSEN, not recovered]
    m_contactObject = other;
    m_contactPoint = point;

    const Vec3& contactPosition = object->getAbsolutePosition();
    m_contactPosition = contactPosition;
    m_contactSurfaceSpeed = other->getAbsolutePosition();
    m_contactSpeed = speed;
    m_contactScale = 1.0f;
    m_contactFraction = fraction;
    m_contactNormal = normal;
    m_contactOwnMaterial = 0;
    m_contactMaterial = material;
    m_hasFaceInfo = false;
    if (faceInfo)
    {
        m_hasFaceInfo = true;
        memcpy(&m_faceInfo, faceInfo, sizeof(m_faceInfo));
    }
}

// [CHOSEN, not recovered] docs/retail-fixes.md, "A round is tested against a target on its way".
void PointResponsePhysics::metOnItsWay(const Vec3& point, const Vec3& from, const Vec3& carriedFrom, const Mat4& at)
{
    if (m_contactDepthSq < 0.0f || m_contactPoint.x != point.x || m_contactPoint.y != point.y || m_contactPoint.z != point.z)
        return;                                                 // another one was nearer
    m_metMoving = true;
    m_metAt = at;
    m_metOff = swept::offTarget(from, carriedFrom, swept::share(carriedFrom, m_contactPosition, point));
}

float PointResponsePhysics::contactDepth() const
{
    return m_contactDepthSq < 0.0f ? -1.0f : sqrtf(m_contactDepthSq);
}

// Sweeps the point's previous-to-current position against terrain, retaining the deepest contact.
// Disabled responses and collision-group bit 0 skip the test. Material 1 denotes water: nudge the
// contact by 1 mm with the vertical motion without changing node submersion; land updates submersion.
void PointResponsePhysics::checkVsTerrain(float dt)
{
    typedef object_detail::LayoutAccess L;

    if (!m_enabled)
        return;
    if ((getCollisionGroups() & 1) != 0)                                  // +0x54
        return;

    IObject* const object = m_object;
    const Vec3& position = object->getAbsolutePosition();                 // slot 27
    IPhysicsNode* const node = static_cast<IPhysicsNode*>(L::physicsNode(object));   // +0x44
    const Vec3& velocity = node->getLinearIntegrationVelocity();          // +0x16C
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x08364536..0x0836457C: sweep stores do not replace the live subtraction operands.
    using namespace moment_arithmetic;
    const Vector step{mul(wide(dt),wide(velocity.x)),mul(wide(dt),wide(velocity.y)),
        mul(wide(dt),wide(velocity.z))};
    const Vec3 sweep=stored(step);
    const Vec3 from{store(sub(wide(position.x),step.x)),store(sub(wide(position.y),step.y)),
        store(sub(wide(position.z),step.z))};
#else
    Vec3 sweep;
    sweep.x = dt * velocity.x;
    sweep.y = dt * velocity.y;
    sweep.z = dt * velocity.z;
    Vec3 from;
    from.x = position.x - sweep.x;
    from.y = position.y - sweep.y;
    from.z = position.z - sweep.z;
#endif

    Vec3 hitPoint;
    hitPoint.x = hitPoint.y = hitPoint.z = 0.0f;
    float hitFraction = 0.0f;
    Vec3 hitNormal;
    hitNormal.x = hitNormal.y = hitNormal.z = 0.0f;
    unsigned char material = 0;

    ++collisionStatsData->heightAndNormalQueries;                          // +0x0C
    if (!static_cast<IHeightmapCluster*>(heightmapCluster)->intersectRayInWorldCoords(
            from, position, hitPoint, hitFraction, hitNormal, material, true))
        return;

#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x0836461F..0x0836467B: X/Y/Z square sum and comparison remain extended.
    const Real depthSq=squaredXYZ(difference(hitPoint,position));
    if (!greater(depthSq,wide(m_contactDepthSq))) return;
    m_contactDepthSq=store(depthSq);
#else
    const float dx = hitPoint.x - position.x;
    const float dy = hitPoint.y - position.y;
    const float dz = hitPoint.z - position.z;
    const float depthSq = dz * dz + dy * dy + dx * dx;
    if (!(depthSq > m_contactDepthSq))
        return;

    m_contactDepthSq = depthSq;
#endif
    m_contactObject = 0;
    m_contactPoint = hitPoint;
    m_contactPosition = position;
    m_contactSurfaceSpeed = Vec3::getZero();
    m_contactSpeed = node->getPositionalSpeed();                          // +0x60
    m_contactScale = 1.0f;
    m_contactFraction = hitFraction;
    m_contactNormal = hitNormal;
    m_contactOwnMaterial = 0;
    m_hasFaceInfo = false;
    m_contactMaterial = material;

    if (material == 1)                                                    // the water surface
    {
#if DEDICATED && !defined(_MSC_VER)
        // ELF 0x0836479C: UCOMISS/JB takes the upward arm for unordered sweep too.
        if (!greaterEqual(wide(0),wide(sweep.y)))
#else
        if (0.0f < sweep.y)
#endif
        {
#if DEDICATED && !defined(_MSC_VER)
            m_contactPoint.y=store(add(wide(0.001f),wide(m_contactPoint.y)));
#else
            m_contactPoint.y = m_contactPoint.y + 0.001f;
#endif
            m_underWaterDepth = 0.0f;
        }
        else
        {
#if DEDICATED && !defined(_MSC_VER)
            m_contactPoint.y=store(sub(wide(m_contactPoint.y),wide(0.001f)));
#else
            m_contactPoint.y = m_contactPoint.y - 0.001f;
#endif
            m_underWaterDepth = 0.001f;
        }
        return;
    }

#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x08364740..0x08364797: water result stays live, unordered depth selects zero.
    const Real depth=sub(wide(m_contactPoint.y),
        wide(static_cast<IHeightmapCluster*>(heightmapCluster)->getWaterLevelInWorldCoords(m_contactPoint)));
    m_underWaterDepth=less(depth,wide(0)) ? store(-depth) : 0.0f;
#else
    const float depth = m_contactPoint.y
        - static_cast<IHeightmapCluster*>(heightmapCluster)->getWaterLevelInWorldCoords(m_contactPoint);
    if (0.0f <= depth)
        m_underWaterDepth = 0.0f;
    else
        m_underWaterDepth = -depth;
#endif
    node->setUnderWater(m_underWaterDepth);                               // +0x108
}

// Delivers an enabled recorded contact, updates submersion and clears the frame record.
// Object contacts may wake/nudge light mobile roots; terrain contacts end after clearing.
// Spring/soldier templates are excluded from the nudge.
void PointResponsePhysics::solveImpulse(IPhysicsNode* node)
{
    typedef object_detail::LayoutAccess L;

    if (!m_enabled || m_contactDepthSq < 0.0f)
        return;

    Vec3 penetration;
    penetration.x = m_contactPoint.x - m_contactPosition.x;
    penetration.y = m_contactPoint.y - m_contactPosition.y;
    penetration.z = m_contactPoint.z - m_contactPosition.z;

    IObject* const object = getObject();                                  // +0x40
    CollisionFaceInfo* const faceInfo =
        m_hasFaceInfo == true ? reinterpret_cast<CollisionFaceInfo*>(&m_faceInfo) : 0;
    GenericProjectile* const round = m_metMoving ? roundOf(object) : 0;                 // [CHOSEN, not recovered]
    if (round)
        round->meets(&m_metAt, m_metOff);
    object->handleCollision(m_contactObject, m_contactSpeed, m_contactNormal, penetration,
                            m_contactOwnMaterial, m_contactMaterial, 0, faceInfo);   // slot 45
    if (round)
        round->meets(0, Vec3{0.0f, 0.0f, 0.0f});
    m_metMoving = false;
    node->setUnderWater(m_underWaterDepth);                               // +0x108
    m_contactDepthSq = -1.0f;

    IObject* const other = m_contactObject;
    if (!other)
        return;
    const unsigned int cid = L::objectTemplate(other)->getClassID();      // +0x14 -> +0x10
    if (cid == CID_SpringTemplate || cid == CID_SoldierTemplate)
        return;
    IPhysicsNode* const otherNode =
        static_cast<IPhysicsNode*>(L::physicsNode(getRootParent(other)));
    if (!otherNode)
        return;
    if (!otherNode->getIsMobile())                                        // +0x134
        return;
    const float mass = otherNode->getMass();                              // +0xDC
    if (!(mass < 100.0f))
        return;

    if (otherNode->getIsSleeping())                                       // +0x11C
    {
#if DEDICATED && !defined(_MSC_VER)
        // ELF 0x08363B9B..0x08363BCC: X/Y then Z dot, negated and tested without a spill.
        using namespace bf2x87;
        const Real into=-add(add(mul(wide(m_contactNormal.x),wide(m_contactSpeed.x)),
            mul(wide(m_contactNormal.y),wide(m_contactSpeed.y))),
            mul(wide(m_contactNormal.z),wide(m_contactSpeed.z)));
#else
        const float into = -(m_contactNormal.x * m_contactSpeed.x
                           + m_contactNormal.y * m_contactSpeed.y
                           + m_contactNormal.z * m_contactSpeed.z);
#endif
        if (into > s_wakeSpeedThreshold)
            otherNode->setIsAwake();                                      // +0x130
    }
    if (otherNode->getIsSleeping())
        return;

#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x08363C03..0x08363CFB: (Y^2+X^2)+Z^2; unordered tests enter normalisation.
    using namespace moment_arithmetic;
    Vec3 negative{-m_contactSpeed.x,-m_contactSpeed.y,-m_contactSpeed.z};
    const Real lengthSq=squared(load(negative));
    if (!less(bf2x87::abs(sub(wide(1),lengthSq)),wide(FLT_EPSILON))) {
        if (less(bf2x87::abs(lengthSq),wide(FLT_EPSILON))) negative={0,0,0};
        else {
            const Real inverse=div(wide(1),root(lengthSq));
            negative={store(mul(wide(negative.x),inverse)),store(mul(wide(negative.y),inverse)),
                store(mul(inverse,wide(negative.z)))};
        }
    }
    const Vec3 direction{-negative.x,-negative.y,-negative.z};
    const Real invMass=div(wide(1),wide(mass));
    const Real nudge=wide(s_nudgeMagnitude);
    const Vec3 acceleration{store(mul(mul(wide(negative.x),nudge),invMass)),
        store(mul(mul(wide(negative.y),nudge),invMass)),
        store(mul(invMass,mul(wide(negative.z),nudge)))};
#else
    float nx = -m_contactSpeed.x;
    float ny = -m_contactSpeed.y;
    float nz = -m_contactSpeed.z;
    const float lengthSq = nz * nz + ny * ny + nx * nx;
    if (fabsf(lengthSq - 1.0f) >= FLT_EPSILON)
    {
        if (fabsf(lengthSq) >= FLT_EPSILON)
        {
            const float inv = 1.0f / sqrtf(lengthSq);
            nx = nx * inv;
            ny = ny * inv;
            nz = nz * inv;
        }
        else
        {
            nx = 0.0f;
            ny = 0.0f;
            nz = 0.0f;
        }
    }
    Vec3 direction;
    direction.x = -nx;
    direction.y = -ny;
    direction.z = -nz;
    const float invMass = 1.0f / mass;
    Vec3 acceleration;
    acceleration.x = nx * s_nudgeMagnitude * invMass;
    acceleration.y = ny * s_nudgeMagnitude * invMass;
    acceleration.z = invMass * (nz * s_nudgeMagnitude);
#endif

    const Vec3& otherPosition = other->getAbsolutePosition();             // slot 27
    Vec3 relative;
    relative.x = m_contactPoint.x - otherPosition.x;
    relative.y = m_contactPoint.y - otherPosition.y;
    relative.z = m_contactPoint.z - otherPosition.z;
    static_cast<IResponsePhysics*>(L::responsePhysics(other))
        ->impulseOn(relative, acceleration, direction, 0.0f, 0, 0);      // +0x30
}

} // namespace world
} // namespace hfe
} // namespace dice
