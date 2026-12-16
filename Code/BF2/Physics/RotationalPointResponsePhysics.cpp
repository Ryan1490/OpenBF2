// Rotational-point collision responses. [INFERRED] Source path.

#include "RotationalPointResponsePhysics.h"
#include "ResponseArithmetic.h"

#include <float.h>
#include <math.h>
#include <stdlib.h>                                   // [CHOSEN] getenv: BF2_GRENADE_CONTACT

#include "../Core/Ids.h"
#include "../Core/FrameClock.h"                       // [CHOSEN] measurement, off by default
#include "../Game/Objects/IObject.h"
#include "../Game/Objects/IObjectTemplate.h"
#include "../Game/Objects/ObjectLayoutAccess.h"       // the object's +0x44 node
#include "BasicPhysicsSystem.h"                       // basicPhysicsSystem / getGravity
#include "CollisionStats.h"                           // the per-frame counters at +0x20 / +0x24
#include "HeightmapCluster.h"                         // getHeightAndNormalInWorldCoords / water level
#include "ICollisionMesh.h"                           // the other object's LOD-0 ray query
#include "IPhysicsNode.h"
#include "Material.h"                                 // getHasWaterPhysics
#include "MaterialManager.h"                          // getMaterialPtr / friction / elasticity
#include "../Game/Objects/Projectiles/GrenadeTrace.h" // [TEMP] grenade contact states

namespace dice {
namespace hfe {
namespace world {

// [CHOSEN, not recovered] grenade contact, defined in GenericProjectile.cpp.
void grenadeContactGrounded(IObject* object, const Vec3& normal, int material);

extern IBase* heightmapCluster;                       // ds:0x8ABAF24 - Core/Globals.cpp
extern IBase* materialManager;                        // ds:0x8AD2820 - Core/Globals.cpp

// [CHOSEN] Names for mutable object-collision settings, retaining original values and initialization order.
namespace {
int   s_objectCollisionIterations       = 3;
float s_objectCollisionMinDirectionRatio = 0.05f;
float s_objectCollisionSurfaceOffset     = 0.001f;

inline void normalizeObjectCollisionDirection(Vec3& value)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 08374883..08374ABC retains the squared norm and reciprocal.
    response_arithmetic::normalize(value,response_arithmetic::dot(
        response_arithmetic::load(value),response_arithmetic::load(value)));
#else
    const float lengthSq = value.y * value.y + value.x * value.x + value.z * value.z;
    if (fabsf(lengthSq - 1.0f) >= FLT_EPSILON)
    {
        if (fabsf(lengthSq) >= FLT_EPSILON)
        {
            const float invLength = 1.0f / sqrtf(lengthSq);
            value.x = value.x * invLength;
            value.y = value.y * invLength;
            value.z = invLength * value.z;
        }
        else
        {
            value.x = value.y = value.z = 0.0f;
        }
    }
#endif
}
} // namespace

// the base ctor and one store.
RotationalPointResponsePhysics::RotationalPointResponsePhysics()
{
    m_refCount = 1;
    // [CHOSEN, not recovered] grenade contact state, see the end of this file.
    m_grenade.launchTime = -1.0f;
    m_grenade.state = GrenadeFlight;
    m_grenade.restTicks = 0;
    m_grenade.supportFound = false;
    m_grenade.supportDistance = 0.0f;
    m_grenade.supportNormal = Vec3::getZero();
    m_grenade.supportMaterial = 0;
    m_grenade.groundNormal = Vec3::getZero();
    m_grenade.groundMaterial = 0;
}

RotationalPointResponsePhysics::~RotationalPointResponsePhysics() {}

void RotationalPointResponsePhysics::addRef()  { ++m_refCount; }
int  RotationalPointResponsePhysics::getRef()  { return m_refCount; }
int  RotationalPointResponsePhysics::release()
{
    const int r = --m_refCount;
    if (r == 0) delete this;
    return r;
}

void* RotationalPointResponsePhysics::queryInterface(unsigned int iid) const
{
    if (iid == IID_IBase)             return const_cast<RotationalPointResponsePhysics*>(this);
    if (iid == IID_IResponsePhysics)  return const_cast<RotationalPointResponsePhysics*>(this);
    return 0;
}

unsigned int RotationalPointResponsePhysics::getClassID() const          { return CID_RotationalPointResponsePhysics; }
void RotationalPointResponsePhysics::setCollisionChecked(unsigned int v) { m_collisionChecked = v; }
unsigned int RotationalPointResponsePhysics::getCollisionChecked() const { return m_collisionChecked; }

// Sweeps from the root's previous position to the point; the bool argument is unused.
// Requires valid objects/nodes, with only the other object's collision LOD gating the test.
// Projectiles try terrain before meshes and allow four hits/three slides plus a resting-contact arm;
// ordinary points perform one mesh query. Preserve port-specific getter order and discarded calls.
// Mesh rays take a direction, terrain rays an endpoint. The shared fraction output changes meaning
// between them, and contactSurfaceSpeed intentionally receives the other object's position.
void RotationalPointResponsePhysics::checkObjectVsObject(
    IObject* object, IObject* other, float dt, bool)
{
    typedef object_detail::LayoutAccess L;
    frameclock::Scope clock(frameclock::PointPhysics);          // [CHOSEN] measurement, off by default
    frameclock::count(frameclock::ProjectileChecks);

    IPhysicsNode* const pointNode =
        static_cast<IPhysicsNode*>(L::physicsNode(object));               // first +0x44 read
    if (!other->hasCollisionLod(0))                                       // IObject slot 51
        return;

    ICollisionMesh* const otherMesh =
        static_cast<ICollisionMesh*>(L::collisionMesh(other));            // other +0x40
    ++collisionStatsData->unknown20;                                      // +0x20

    IPhysicsNode* const node =
        static_cast<IPhysicsNode*>(L::physicsNode(object));               // repeated +0x44 read
    IPhysicsNode* const otherNode = static_cast<IPhysicsNode*>(
        L::physicsNode(getRootParent(other)));                            // deliberately unguarded

    object->getAbsoluteTransformation();                                  // force/update; result unused

#if defined(_MSC_VER)
    // PE evaluates the right operand first; ELF evaluates the left operand first.
    const Vec3& otherLinearVelocity = otherNode->getLinearIntegrationVelocity();
    const Vec3& ownLinearVelocity = node->getLinearIntegrationVelocity();
#else
    const Vec3& ownLinearVelocity = node->getLinearIntegrationVelocity();
    const Vec3& otherLinearVelocity = otherNode->getLinearIntegrationVelocity();
#endif
    Vec3 direction;
#if DEDICATED && !defined(_MSC_VER)
    using namespace response_arithmetic;
    // ELF 0837401D..0837406C: differences stay live through the time products.
    direction=stored(times(difference(ownLinearVelocity,otherLinearVelocity),wide(dt)));
#else
    direction.x = (ownLinearVelocity.x - otherLinearVelocity.x) * dt;
    direction.y = (ownLinearVelocity.y - otherLinearVelocity.y) * dt;
    direction.z = (ownLinearVelocity.z - otherLinearVelocity.z) * dt;
#endif

#if defined(_MSC_VER)
    const Vec3& objectPosition = object->getAbsolutePosition();
    const Vec3& rootPosition = getRootParent(object)->getAbsolutePosition();
#else
    const Vec3& rootPosition = getRootParent(object)->getAbsolutePosition();
    const Vec3& objectPosition = object->getAbsolutePosition();
#endif
#if DEDICATED && !defined(_MSC_VER)
    direction=stored(plus(difference(objectPosition,rootPosition),load(direction)));
#else
    direction.x += objectPosition.x - rootPosition.x;
    direction.y += objectPosition.y - rootPosition.y;
    direction.z += objectPosition.z - rootPosition.z;
#endif

    const Vec3& currentPosition = object->getAbsolutePosition();          // repeated, as shipped
    Vec3 rayStart;
    rayStart.x = currentPosition.x - direction.x;
    rayStart.y = currentPosition.y - direction.y;
    rayStart.z = currentPosition.z - direction.z;

    Vec3 hitNormal;
    hitNormal.x = hitNormal.y = hitNormal.z = 0.0f;
    Vec3 hitPosition;
    hitPosition.x = hitPosition.y = hitPosition.z = 0.0f;
    float distanceOrFraction;                                            // written by a successful query
    float alongDistance;                                                 // written by a successful mesh query
    int material = 0;
    bool anyHit = false;

    if (getObject()->getTemplate()->getClassID() != CID_GenericProjectileTemplate)
    {
        const Mat4& otherInverse = other->getInvAbsoluteTransformation(); // queried first
        const Mat4& otherTransform = other->getAbsoluteTransformation();
        if (!otherMesh->getDistance(0, false, otherTransform, otherInverse,
                                    rayStart, direction, hitNormal, hitPosition,
                                    distanceOrFraction, alongDistance, &material, 0,
                                    true, false))
            return;

        anyHit = true;
        object->setAbsolutePosition(hitPosition);

        if (hitNormal.y > 0.0f)
        {
            const Vec3& speedForGate = pointNode->getPositionalSpeed();
            if (speedForGate.y < 0.0f)
            {
#if DEDICATED && !defined(_MSC_VER)
                // ELF 08374576..0837459A: unordered selects the live gravity product;
                // its negation spills before the second speed query.
                const Real gravityAlongNormal=mul(div(wide(static_cast<IPhysicsSystem*>(
                    basicPhysicsSystem)->getGravity()),wide(30)),wide(hitNormal.y));
                const Real speedY=wide(speedForGate.y);
                const float removed=store(-(greater(speedY,gravityAlongNormal) ? speedY : gravityAlongNormal));
                Vec3 speed=pointNode->getPositionalSpeed();
                speed=stored(plus(load(speed),Vector{wide(0),wide(removed),wide(0)}));
                pointNode->setPositionalSpeed(speed);
#else
                const float gravityAlongNormal =
                    static_cast<IPhysicsSystem*>(basicPhysicsSystem)->getGravity()
                    / 30.0f * hitNormal.y;
                float amountToRemove = speedForGate.y;
                if (amountToRemove <= gravityAlongNormal)
                    amountToRemove = gravityAlongNormal;

                Vec3 speed = pointNode->getPositionalSpeed();             // queried again
                speed.y += -amountToRemove;
                pointNode->setPositionalSpeed(speed);
#endif
            }
        }
    }
    else
    {
        // [CHOSEN, not recovered] grenade contact: probe the supporting surface; the probe
        // replaces the resting arm below.
        const bool grenadeContact = grenadeContactActive();
        if (grenadeContact)
            grenadeProbeObject(object, other, pointNode, otherMesh);

        const Vec3& acceleration = pointNode->getPositionalAcceleration();
#if DEDICATED && !defined(_MSC_VER)
        const Real accelerationIntoOldNormal=dot(load(acceleration),load(m_contactNormal));
#else
        const float accelerationIntoOldNormal =
            acceleration.y * m_contactNormal.y
          + acceleration.x * m_contactNormal.x
          + acceleration.z * m_contactNormal.z;
#endif
        if (!grenadeContact && accelerationIntoOldNormal < 0.0f)
        {
            Vec3 speed = pointNode->getPositionalSpeed();
#if DEDICATED && !defined(_MSC_VER)
            // ELF 08374BCA..08374BE3 stores the dot before the gravity callback.
            const float speedIntoOldNormal=store(add(add(mul(wide(speed.x),wide(m_contactNormal.x)),
                mul(wide(speed.y),wide(m_contactNormal.y))),mul(wide(speed.z),wide(m_contactNormal.z))));
            const Real restingThreshold=mul(mul(div(wide(static_cast<IPhysicsSystem*>(
                basicPhysicsSystem)->getGravity()),wide(30)),wide(0.5f)),wide(1.5f));
#else
            const float speedIntoOldNormal =
                speed.x * m_contactNormal.x
              + speed.y * m_contactNormal.y
              + speed.z * m_contactNormal.z;
            const float restingThreshold =
                static_cast<IPhysicsSystem*>(basicPhysicsSystem)->getGravity()
                / 30.0f * 0.5f * 1.5f;
#endif
            if (speedIntoOldNormal > restingThreshold && speedIntoOldNormal < 0.0099999998f)
            {
                Vec3 gravityDirection;
                gravityDirection.x = 0.0f;
#if DEDICATED && !defined(_MSC_VER)
                gravityDirection.y=store(div(mul(wide(static_cast<IPhysicsSystem*>(
                    basicPhysicsSystem)->getGravity()),wide(2)),wide(900)));
#else
                gravityDirection.y =
                    (static_cast<IPhysicsSystem*>(basicPhysicsSystem)->getGravity() * 2.0f)
                    / 900.0f;
#endif
                gravityDirection.z = 0.0f;

#if defined(_MSC_VER)
                // The same source addition is evaluated in the opposite order by the two ports.
                const Vec3& centreOffsetForProbe = pointNode->getCenterOfCollisionOffset();
                const Vec3& positionForProbe = object->getAbsolutePosition();
#else
                const Vec3& positionForProbe = object->getAbsolutePosition();
                const Vec3& centreOffsetForProbe = pointNode->getCenterOfCollisionOffset();
#endif
                Vec3 probeStart;
                probeStart.x = positionForProbe.x + centreOffsetForProbe.x;
                probeStart.y = positionForProbe.y + centreOffsetForProbe.y;
                probeStart.z = positionForProbe.z + centreOffsetForProbe.z;

                const Mat4& otherInverse = other->getInvAbsoluteTransformation();
                const Mat4& otherTransform = other->getAbsoluteTransformation();
                if (otherMesh->getDistance(0, false, otherTransform, otherInverse,
                                           probeStart, gravityDirection, hitNormal, hitPosition,
                                           distanceOrFraction, alongDistance, &material, 0,
                                           true, false))
                {
                    hitPosition.y += s_objectCollisionSurfaceOffset;
                    const Vec3& centreOffset = pointNode->getCenterOfCollisionOffset();
                    Vec3 correctedPosition;
                    correctedPosition.x = hitPosition.x - centreOffset.x;
                    correctedPosition.y = hitPosition.y - centreOffset.y;
                    correctedPosition.z = hitPosition.z - centreOffset.z;
                    object->setAbsolutePosition(correctedPosition);

#if DEDICATED && !defined(_MSC_VER)
                    speed=stored(minus(load(speed),times(load(m_contactNormal),wide(speedIntoOldNormal))));
#else
                    speed.x -= speedIntoOldNormal * m_contactNormal.x;
                    speed.y -= speedIntoOldNormal * m_contactNormal.y;
                    speed.z -= speedIntoOldNormal * m_contactNormal.z;
#endif

                    MaterialManager* const materials =
                        static_cast<MaterialManager*>(materialManager);
#if defined(_MSC_VER)
                    const float surfaceFriction =
                        materials->getFrictionForMaterial(m_contactMaterial);
                    const float ownFriction =
                        materials->getFrictionForMaterial(m_contactOwnMaterial);
#else
                    const float ownFriction =
                        materials->getFrictionForMaterial(m_contactOwnMaterial);
                    const float surfaceFriction =
                        materials->getFrictionForMaterial(m_contactMaterial);
#endif
#if DEDICATED && !defined(_MSC_VER)
                    Real friction=mul(add(wide(surfaceFriction),wide(ownFriction)),wide(0.5f));
                    if (!less(friction,wide(1))) friction=wide(1);
                    speed=stored(times(load(speed),sub(wide(1),friction)));
#else
                    float friction = (ownFriction + surfaceFriction) * 0.5f;
                    if (friction >= 1.0f)
                        friction = 1.0f;
                    const float grip = 1.0f - friction;
                    speed.x *= grip;
                    speed.y *= grip;
                    speed.z *= grip;
#endif
                    pointNode->setPositionalSpeed(speed);

                    const float oppositeGravity =
                        -static_cast<IPhysicsSystem*>(basicPhysicsSystem)->getGravity();
                    Vec3 contactAcceleration;
                    contactAcceleration.x = oppositeGravity * m_contactNormal.x;
                    contactAcceleration.y = oppositeGravity * m_contactNormal.y;
                    contactAcceleration.z = oppositeGravity * m_contactNormal.z;
                    pointNode->addAccelerationAtRelativePosition(
                        Vec3::getZero(), contactAcceleration);
                    return;
                }
            }
        }

        Vec3 adjustedHit;
        adjustedHit.x = adjustedHit.y = adjustedHit.z = 0.0f;
        const Vec3& centreOffset = pointNode->getCenterOfCollisionOffset();
        Vec3 currentStart;
        currentStart.x = rayStart.x + centreOffset.x;
        currentStart.y = rayStart.y + centreOffset.y;
        currentStart.z = rayStart.z + centreOffset.z;
        Vec3 currentDirection = direction;
#if DEDICATED && !defined(_MSC_VER)
        const float originalLength=store(root(squaredXYZ(load(direction))));
#else
        const float originalLength = sqrtf(direction.z * direction.z
                                         + direction.y * direction.y
                                         + direction.x * direction.x);
#endif
        bool meshPhase = false;
#if DEDICATED && !defined(_MSC_VER)
        int iterationsLeft=bf2x87::lowWord(static_cast<std::int64_t>(s_objectCollisionIterations)+1);
#else
        int iterationsLeft = s_objectCollisionIterations + 1;
#endif

        for (;;)
        {
            bool hit;
            if (meshPhase)
            {
                const Mat4& otherInverse = other->getInvAbsoluteTransformation();
                const Mat4& otherTransform = other->getAbsoluteTransformation();
                hit = otherMesh->getDistance(0, false, otherTransform, otherInverse,
                                             currentStart, currentDirection,
                                             hitNormal, hitPosition,
                                             distanceOrFraction, alongDistance, &material, 0,
                                             true, false);
            }
            else
            {
                unsigned char terrainMaterial = 0;
                Vec3 rayEnd;
                rayEnd.x = currentStart.x + currentDirection.x;
                rayEnd.y = currentStart.y + currentDirection.y;
                rayEnd.z = currentStart.z + currentDirection.z;
                hit = static_cast<IHeightmapCluster*>(heightmapCluster)
                    ->intersectRayInWorldCoords(currentStart, rayEnd, hitPosition,
                                                distanceOrFraction, hitNormal,
                                                terrainMaterial, false);
                material = terrainMaterial;
            }

            if (hit)
            {
                anyHit = true;
                Vec3 normalDirection = currentDirection;
                normalizeObjectCollisionDirection(normalDirection);

#if DEDICATED && !defined(_MSC_VER)
                iterationsLeft=bf2x87::lowWord(static_cast<std::int64_t>(iterationsLeft)-1);
                // ELF 08374906..08374A24: stored hit copies do not narrow the
                // live adjusted point, slide projection or norm.
                const Vector adjusted=plus(times(load(normalDirection),-wide(s_objectCollisionSurfaceOffset)),
                    load(hitPosition));
                adjustedHit=stored(adjusted);
                if (iterationsLeft==0) break;
                const Vector remaining=minus(plus(load(currentStart),load(currentDirection)),adjusted);
                const Real intoNormal=dot(load(hitNormal),remaining);
                const Vector next=minus(remaining,times(load(hitNormal),intoNormal));
                currentDirection=stored(next);
                if (greater(wide(s_objectCollisionMinDirectionRatio),
                    div(root(squaredXYZ(next)),wide(originalLength)))) break;
#else
                --iterationsLeft;
                adjustedHit.x = hitPosition.x
                              - s_objectCollisionSurfaceOffset * normalDirection.x;
                adjustedHit.y = hitPosition.y
                              - s_objectCollisionSurfaceOffset * normalDirection.y;
                adjustedHit.z = hitPosition.z
                              - s_objectCollisionSurfaceOffset * normalDirection.z;
                if (iterationsLeft == 0)
                    break;

                Vec3 remaining;
                remaining.x = currentStart.x + currentDirection.x - adjustedHit.x;
                remaining.y = currentStart.y + currentDirection.y - adjustedHit.y;
                remaining.z = currentStart.z + currentDirection.z - adjustedHit.z;
                const float intoNormal = hitNormal.y * remaining.y
                                       + hitNormal.x * remaining.x
                                       + hitNormal.z * remaining.z;
                currentDirection.x = remaining.x - hitNormal.x * intoNormal;
                currentDirection.y = remaining.y - hitNormal.y * intoNormal;
                currentDirection.z = remaining.z - hitNormal.z * intoNormal;

                const float newLength = sqrtf(currentDirection.y * currentDirection.y
                                            + currentDirection.x * currentDirection.x
                                            + currentDirection.z * currentDirection.z);
                if (s_objectCollisionMinDirectionRatio > newLength / originalLength)
                    break;                                                   // no zero-length guard
#endif

                currentStart = adjustedHit;
                meshPhase = true;
                continue;
            }

            if (!meshPhase)
            {
                meshPhase = true;                                           // terrain miss -> mesh
                continue;
            }
            if (!anyHit)
                return;
            break;
        }

        const Vec3& finalOffset = pointNode->getCenterOfCollisionOffset();
        Vec3 correctedPosition;
        correctedPosition.x = adjustedHit.x - finalOffset.x;
        correctedPosition.y = adjustedHit.y - finalOffset.y;
        correctedPosition.z = adjustedHit.z - finalOffset.z;
        object->setAbsolutePosition(correctedPosition);
    }

    if (!anyHit)
        return;

    const Vec3& positionAtContact = object->getAbsolutePosition();
#if DEDICATED && !defined(_MSC_VER)
    const Vector delta=difference(hitPosition,positionAtContact);
    const Real depthSq=dot(delta,delta);
#else
    const float dx = hitPosition.x - positionAtContact.x;
    const float dy = hitPosition.y - positionAtContact.y;
    const float dz = hitPosition.z - positionAtContact.z;
    const float depthSq = dz * dz + dy * dy + dx * dx;
#endif
    if (!(depthSq > m_contactDepthSq))
        return;

#if DEDICATED && !defined(_MSC_VER)
    m_contactDepthSq=store(depthSq);
#else
    m_contactDepthSq = depthSq;
#endif
    m_contactObject = other;
    m_contactPoint = hitPosition;
    m_contactPosition = object->getAbsolutePosition();                     // queried again
    m_contactSurfaceSpeed = other->getAbsolutePosition();                  // yes: position, not speed

#if defined(_MSC_VER)
    const Vec3& otherTangentSpeed = otherNode->getTangentSpeed(hitPosition);
    const Vec3& ownSpeed = node->getPositionalSpeed();
#else
    const Vec3& ownSpeed = node->getPositionalSpeed();
    const Vec3& otherTangentSpeed = otherNode->getTangentSpeed(hitPosition);
#endif
    m_contactSpeed.x = ownSpeed.x - otherTangentSpeed.x;
    m_contactSpeed.y = ownSpeed.y - otherTangentSpeed.y;
    m_contactSpeed.z = ownSpeed.z - otherTangentSpeed.z;
    if (fabsf(m_contactSpeed.x) < 0.000001f) m_contactSpeed.x = 0.0f;
    if (fabsf(m_contactSpeed.y) < 0.000001f) m_contactSpeed.y = 0.0f;
    if (fabsf(m_contactSpeed.z) < 0.000001f) m_contactSpeed.z = 0.0f;
    m_contactScale = 1.0f;
    m_contactFraction = distanceOrFraction;
    m_contactNormal = hitNormal;
    m_contactOwnMaterial = 0;
    m_contactMaterial = material;
}

// Samples terrain beneath the body's lowest point, retaining the deepest non-positive depth.
// Collision-group bit 0 opts out; m_enabled does not gate this test. Water can replace the sampled
// surface when the node is not already submerged. Stores depth in the contact-fraction field and
// snaps tiny speed components to zero. Water contacts nudge by 1 mm; land updates node submersion.
void RotationalPointResponsePhysics::checkVsTerrain(float dt)
{
    frameclock::Scope clock(frameclock::PointPhysics);          // [CHOSEN] measurement, off by default
    typedef object_detail::LayoutAccess L;

    if ((getCollisionGroups() & 1) != 0)                                  // +0x54
        return;
    ++collisionStatsData->unknown24;                                      // +0x24

    IObject* const object = m_object;
    const Vec3& position = object->getAbsolutePosition();                 // slot 27
    IPhysicsNode* const node = static_cast<IPhysicsNode*>(L::physicsNode(object));   // +0x44
    const Vec3& velocity = node->getLinearIntegrationVelocity();          // +0x16C
    const float sweepY = dt * velocity.y;

    Vec3 normal;
    normal.x = normal.y = normal.z = 0.0f;
    unsigned char material = 0;
    IHeightmapCluster* const cluster = static_cast<IHeightmapCluster*>(heightmapCluster);

    const float lowest = node->getCenterOfCollisionOffset().y + position.y;   // +0xEC
#if DEDICATED && !defined(_MSC_VER)
    using namespace response_arithmetic;
    // ELF 0837502F..08375047: compare the live difference, retaining its stored copy across callbacks.
    const Real terrainDepth=sub(wide(lowest),cluster->getHeightAndNormalInWorldCoords(position.x,position.z,normal,material));
    float depth=store(terrainDepth);
    if (greater(terrainDepth,wide(0)) && node->getUnderWater()<=0)
    {
        const Real waterDepth=sub(wide(lowest),wide(cluster->getWaterLevelInWorldCoords(position)));
        if (lessEqual(waterDepth,wide(0))) {
            depth=store(waterDepth); normal={0,1,0}; material=1;
        }
    }
#else
    float depth = lowest
        - cluster->getHeightAndNormalInWorldCoords(position.x, position.z, normal, material);   // slot 33
    if (depth > 0.0f && node->getUnderWater() <= 0.0f)                    // +0x10C
    {
        const float waterDepth = lowest - cluster->getWaterLevelInWorldCoords(position);   // slot 39
        if (waterDepth <= 0.0f)
        {
            depth = waterDepth;
            normal.x = 0.0f;
            normal.y = 1.0f;
            normal.z = 0.0f;
            material = 1;
        }
    }
#endif
    // [CHOSEN, not recovered] grenade contact: terrain just below supports a rolling grenade.
    if (depth > 0.0f && material != 1 && grenadeContactActive())
        grenadeSupportTerrain(node, depth, normal, material);
    if (!(depth <= 0.0f))
        return;

#if DEDICATED && !defined(_MSC_VER)
    // ELF 08375056..0837506F: square stays live until after the winner test.
    const Real depthSq=mul(wide(depth),wide(depth));
    if (!greater(depthSq,wide(m_contactDepthSq))) return;
    m_contactDepthSq=store(depthSq);
#else
    const float depthSq = depth * depth;
    if (!(depthSq > m_contactDepthSq))
        return;

    m_contactDepthSq = depthSq;
#endif
    m_contactObject = 0;
    m_contactPoint = position;
    m_contactPoint.y = m_contactPoint.y - depth;
    const Vec3& offset = node->getCenterOfCollisionOffset();
    m_contactPoint.x = m_contactPoint.x - offset.x;
    m_contactPoint.y = m_contactPoint.y - offset.y;
    m_contactPoint.z = m_contactPoint.z - offset.z;
    m_contactPosition = position;
    m_contactSurfaceSpeed.x = 0.0f;
    m_contactSurfaceSpeed.y = 0.0f;
    m_contactSurfaceSpeed.z = 0.0f;
    m_contactSpeed = node->getPositionalSpeed();                          // +0x60
    if (fabsf(m_contactSpeed.x) < 0.000001f) m_contactSpeed.x = 0.0f;
    if (fabsf(m_contactSpeed.y) < 0.000001f) m_contactSpeed.y = 0.0f;
    if (fabsf(m_contactSpeed.z) < 0.000001f) m_contactSpeed.z = 0.0f;
    m_contactScale = 1.0f;
    m_contactFraction = depth;
    m_contactNormal = normal;
    m_contactOwnMaterial = 0;
    m_contactMaterial = material;

    if (material == 1)                                                    // the water surface
    {
        if (0.0f < sweepY)
        {
            m_contactPoint.y = m_contactPoint.y + 0.001f;
            m_underWaterDepth = 0.0f;
        }
        else
        {
            m_contactPoint.y = m_contactPoint.y - 0.001f;
            m_underWaterDepth = 0.001f;
        }
        return;
    }

#if DEDICATED && !defined(_MSC_VER)
    // ELF 083751C0..0837520D: unordered depth chooses zero, not a NaN negation.
    const Real below=sub(wide(m_contactPoint.y),wide(cluster->getWaterLevelInWorldCoords(m_contactPoint)));
    m_underWaterDepth=less(below,wide(0)) ? store(-below) : 0;
#else
    const float below = m_contactPoint.y - cluster->getWaterLevelInWorldCoords(m_contactPoint);
    if (below >= 0.0f)
        m_underWaterDepth = 0.0f;
    else
        m_underWaterDepth = -below;
#endif
    node->setUnderWater(m_underWaterDepth);                               // +0x108
}

// Resolves a recorded tumbling-point contact without an enabled-state gate, then clears it.
// Uses the object's material and no face info. Nonwater contacts push out and apply elasticity/friction
// to velocity; angular velocity reverses and scales with resulting speed.
void RotationalPointResponsePhysics::solveImpulse(IPhysicsNode* node)
{
    // [CHOSEN, not recovered] grenade contact: on the ground or at rest since the last tick, keep
    // the impact record where the grenade is (detonate() moves it back there).
    if (m_grenade.state != GrenadeFlight && grenadeContactActive())
        grenadeContactGrounded(m_object, m_grenade.groundNormal, m_grenade.groundMaterial);

    // [CHOSEN, not recovered] grenade contact, see the end of this file.
    const int grenadeStateBefore = m_grenade.state;
    if (grenadeContactActive() && grenadeSolve(node))
    {
        // [TEMP] [RETIRE-WHEN: grenade-contact-validated] state changes in the grenade trace.
        if (m_grenade.state != grenadeStateBefore && grenade_trace::selected(m_object))
        {
            const Vec3& p = m_object->getAbsolutePosition();
            const Vec3& v = node->getPositionalSpeed();
            grenade_trace::log(m_object, "contact_state",
                "from=%d to=%d position=(%.9g,%.9g,%.9g) speed=(%.9g,%.9g,%.9g) "
                "ground_normal=(%.9g,%.9g,%.9g) ground_material=%d",
                grenadeStateBefore, m_grenade.state, p.x, p.y, p.z, v.x, v.y, v.z,
                m_grenade.groundNormal.x, m_grenade.groundNormal.y, m_grenade.groundNormal.z,
                m_grenade.groundMaterial);
        }
        return;
    }
#if DEDICATED && !defined(_MSC_VER)
    using namespace response_arithmetic;
    // ELF 08373BB2..08373BC3: unordered contact depth enters response.
    if (m_contactDepthSq<0) return;
    m_contactOwnMaterial=m_object->getMaterial();
    const Vec3 penetration=stored(difference(m_contactPoint,m_contactPosition));
    getObject()->handleCollision(m_contactObject,m_contactSpeed,m_contactNormal,penetration,
        m_contactOwnMaterial,m_contactMaterial,0,0);
    node->setUnderWater(m_underWaterDepth);
    MaterialManager* const materials=static_cast<MaterialManager*>(materialManager);
    Material* const surface=materials->getMaterialPtr(static_cast<unsigned int>(m_contactMaterial));
    if (!surface->getHasWaterPhysics()) {
        const Vec3& position=node->getAbsolutePosition();
        node->setAbsolutePosition(stored(minus(load(position),times(load(m_contactNormal),wide(m_contactFraction)))));
        // ELF 08373D05..08373D6A: tangent adds the live normal projection before its own store.
        const Real into=sub(sub(mul(-wide(m_contactSpeed.y),wide(m_contactNormal.y)),
            mul(wide(m_contactSpeed.x),wide(m_contactNormal.x))),mul(wide(m_contactSpeed.z),wide(m_contactNormal.z)));
        const Vector liveNormal=times(load(m_contactNormal),into);
        const Vec3 normalPart=stored(liveNormal);
        const Vec3 tangent=stored(plus(liveNormal,load(m_contactSpeed)));
        const float ownElasticity=materials->getElasticityForMaterial(m_contactOwnMaterial);
        const float elasticSum=store(add(wide(materials->getElasticityForMaterial(m_contactMaterial)),wide(ownElasticity)));
        const float elasticity=store(mul(wide(0.5f),wide(elasticSum)));
        const float ownFriction=materials->getFrictionForMaterial(m_contactOwnMaterial);
        Real friction=mul(add(wide(materials->getFrictionForMaterial(m_contactMaterial)),wide(ownFriction)),wide(0.5f));
        // ELF 08373E39..08373E49: unordered friction selects one.
        if (!less(friction,wide(1))) friction=wide(1);
        const Real grip=sub(wide(1),friction);
        const Vec3 newSpeed=stored(plus(times(load(normalPart),wide(elasticity)),times(load(tangent),grip)));
        node->setPositionalSpeed(newSpeed);
        const Vec3& rotation=node->getRotationalSpeed();
        // ELF 08373ECA..08373F4F: norm, upper clamp and sign reversal stay live.
        Real speed=squaredXYZ(load(newSpeed));
        if (!less(speed,wide(1))) speed=wide(1);
        const Real factor=!greater(wide(0.1f),speed) ? speed : wide(0);
        node->setRotationalSpeed(stored(times(load(rotation),-factor)));
    }
    m_contactDepthSq=-1;
#else
    if (!(0.0f <= m_contactDepthSq))
        return;

    m_contactOwnMaterial = m_object->getMaterial();                       // slot 52
    Vec3 penetration;
    penetration.x = m_contactPoint.x - m_contactPosition.x;
    penetration.y = m_contactPoint.y - m_contactPosition.y;
    penetration.z = m_contactPoint.z - m_contactPosition.z;
    getObject()->handleCollision(m_contactObject, m_contactSpeed, m_contactNormal, penetration,
                                 m_contactOwnMaterial, m_contactMaterial, 0, 0);   // slot 45
    node->setUnderWater(m_underWaterDepth);                               // +0x108

    MaterialManager* const materials = static_cast<MaterialManager*>(materialManager);
    Material* const surface = materials->getMaterialPtr(static_cast<unsigned int>(m_contactMaterial));   // +0x24
    if (!surface->getHasWaterPhysics())                                   // slot 25
    {
        const Vec3& position = node->getAbsolutePosition();               // +0x48
        const float depth = m_contactFraction;
        Vec3 pushed;
        pushed.x = position.x - depth * m_contactNormal.x;
        pushed.y = position.y - depth * m_contactNormal.y;
        pushed.z = position.z - depth * m_contactNormal.z;
        node->setAbsolutePosition(pushed);                                // +0x4C

        const float into = -m_contactSpeed.y * m_contactNormal.y
                         - m_contactSpeed.x * m_contactNormal.x
                         - m_contactSpeed.z * m_contactNormal.z;
        Vec3 normalPart;
        normalPart.x = m_contactNormal.x * into;
        normalPart.y = m_contactNormal.y * into;
        normalPart.z = m_contactNormal.z * into;
        Vec3 tangent;
        tangent.x = normalPart.x + m_contactSpeed.x;
        tangent.y = normalPart.y + m_contactSpeed.y;
        tangent.z = normalPart.z + m_contactSpeed.z;

        const float ownElasticity = materials->getElasticityForMaterial(m_contactOwnMaterial);   // +0x70
        const float elasticity =
            0.5f * (materials->getElasticityForMaterial(m_contactMaterial) + ownElasticity);
        const float ownFriction = materials->getFrictionForMaterial(m_contactOwnMaterial);     // +0x6C
        float friction = (materials->getFrictionForMaterial(m_contactMaterial) + ownFriction) * 0.5f;
        if (friction >= 1.0f)
            friction = 1.0f;
        const float grip = 1.0f - friction;

        Vec3 newSpeed;
        newSpeed.x = elasticity * normalPart.x + tangent.x * grip;
        newSpeed.y = elasticity * normalPart.y + tangent.y * grip;
        newSpeed.z = elasticity * normalPart.z + grip * tangent.z;
        node->setPositionalSpeed(newSpeed);                               // +0x68

        const Vec3& rotation = node->getRotationalSpeed();                // +0x64
        float s = newSpeed.z * newSpeed.z + newSpeed.y * newSpeed.y + newSpeed.x * newSpeed.x;
        if (1.0f < s)
            s = 1.0f;
        const float factor = s >= 0.1f ? s : 0.0f;
        Vec3 newRotation;
        newRotation.x = rotation.x * -factor;
        newRotation.y = rotation.y * -factor;
        newRotation.z = rotation.z * -factor;
        node->setRotationalSpeed(newRotation);                            // +0x6C
    }

    m_contactDepthSq = -1.0f;
#endif
}

// [CHOSEN, not recovered] Ground contact for bouncing grenades.
//
// Retail resolves every contact of a tumbling point with a full impulse: elasticity on the
// normal speed and (1 - friction) on the tangent speed, every tick the point touches. A grenade
// lying on a surface therefore bounces a few millimetres at each tick, slides down a slope in
// small hops, never rolls and never stops on a slope. This section keeps the retail flight and
// the retail impact, and adds a ground state:
//
// - Flight: retail behaviour. A contact faster than kBounceSpeed into the surface bounces as in
//   retail; a slower one lands: the normal speed is removed and the grenade is on the ground.
// - Ground: the normal part of gravity is cancelled, so the tangent part rolls the grenade down a
//   slope; rolling resistance (friction of both materials times kRollFactor) slows it on the
//   time axis rather than per contact; the rotation follows the rolling. A probe below the
//   collision point keeps it on the surface and lets it leave an edge.
// - Rest: slower than kRestSpeed on a slope its rolling resistance holds, for kRestTicks: speed
//   and gravity are cancelled. A push (explosion, hit), a speed or the loss of support wakes it.
//
// Applies to GenericProjectiles whose collision component bounces (grenadeContactProjectile);
// sticky and impact projectiles, particles and every other user keep retail. Water is left to
// retail. BF2_GRENADE_CONTACT=0 restores retail for comparison.

// Defined in Game/Objects/Projectiles/GenericProjectile.cpp: true for a bouncing projectile,
// with its world launch time.
bool grenadeContactProjectile(IObject* object, float* launchTime);

namespace {
const float kBounceSpeed      = 2.0f;    // m/s into the surface above which a contact bounces
const float kEventSpeed       = 0.5f;    // m/s: slower ground contacts send no collision event
const float kLeaveSpeed       = 0.5f;    // m/s away from the surface that ends the ground state
const float kProbeLength      = 0.04f;   // m below the collision point that still supports
const float kProbeLift        = 0.01f;   // m above the collision point where the probe starts
const float kSkin             = 0.001f;  // m between the collision point and its support
const float kMinGroundNormalY = 0.5f;    // steeper surfaces do not support (60 degrees)
const float kRollFactor       = 0.3f;    // rolling resistance per unit of mean friction
const float kRollMinimum      = 0.02f;   // rolling resistance on frictionless materials
const float kRestSpeed        = 0.15f;   // m/s
const int   kRestTicks        = 9;       // 0.3 s at 30 Hz
const float kWakeSpeed        = 0.3f;    // m/s added by an impulse that wakes a resting grenade
const float kWakeAcceleration = 1.0f;    // m/s2 besides gravity that ends the ground state
const float kMinimumRadius    = 0.02f;   // m, rolling radius floor
const float kTick             = 0.033333335f;   // s, the fixed physics step (retail's g / 30)

inline float dotV(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3  scaleV(const Vec3& a, float k) { Vec3 r = { a.x * k, a.y * k, a.z * k }; return r; }
inline Vec3  addV(const Vec3& a, const Vec3& b) { Vec3 r = { a.x + b.x, a.y + b.y, a.z + b.z }; return r; }
inline Vec3  subV(const Vec3& a, const Vec3& b) { Vec3 r = { a.x - b.x, a.y - b.y, a.z - b.z }; return r; }
inline Vec3  crossV(const Vec3& a, const Vec3& b)
{
    Vec3 r = { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
    return r;
}

bool grenadeContactEnabled()
{
    static int enabled = -1;
    if (enabled < 0)
    {
        const char* value = getenv("BF2_GRENADE_CONTACT");
        enabled = (value && value[0] == '0' && value[1] == '\0') ? 0 : 1;
    }
    return enabled != 0;
}

float meanFriction(int ownMaterial, int surfaceMaterial)
{
    MaterialManager* const materials = static_cast<MaterialManager*>(materialManager);
    float friction = (materials->getFrictionForMaterial(ownMaterial)
                    + materials->getFrictionForMaterial(surfaceMaterial)) * 0.5f;
    if (friction > 1.0f)
        friction = 1.0f;
    if (friction < 0.0f)
        friction = 0.0f;
    return friction;
}
} // namespace

// True when this response belongs to a bouncing, enabled, dry projectile; starts a new state
// for each launch.
bool RotationalPointResponsePhysics::grenadeContactActive()
{
    typedef object_detail::LayoutAccess L;
    if (!grenadeContactEnabled())
        return false;
    IObject* const object = m_object;
    if (!object || !object->getTemplate()
        || object->getTemplate()->getClassID() != CID_GenericProjectileTemplate)
        return false;
    IPhysicsNode* const node = static_cast<IPhysicsNode*>(L::physicsNode(object));
    if (!node || !node->getEnabled() || node->getUnderWater() > 0.0f)
        return false;
    float launchTime = 0.0f;
    if (!grenadeContactProjectile(object, &launchTime))
        return false;
    if (launchTime != m_grenade.launchTime)
    {
        m_grenade.launchTime = launchTime;
        m_grenade.state = GrenadeFlight;
        m_grenade.restTicks = 0;
        m_grenade.supportFound = false;
    }
    return true;
}

// On the ground or at rest: looks for the other object's surface just below the collision point,
// along the current ground normal, and keeps the nearest one found this tick.
void RotationalPointResponsePhysics::grenadeProbeObject(IObject* object, IObject* other,
                                                        IPhysicsNode* node, ICollisionMesh* otherMesh)
{
    if (m_grenade.state == GrenadeFlight || !otherMesh)
        return;
    const Vec3& n = m_grenade.groundNormal;
    const Vec3 point = addV(object->getAbsolutePosition(), node->getCenterOfCollisionOffset());
    const Vec3 start = addV(point, scaleV(n, kProbeLift));
    const Vec3 direction = scaleV(n, -(kProbeLift + kProbeLength));

    Vec3 hitNormal = Vec3::getZero();
    Vec3 hitPosition = Vec3::getZero();
    float planeDistance = 0.0f;
    float along = 0.0f;
    int material = 0;
    const Mat4& otherInverse = other->getInvAbsoluteTransformation();
    const Mat4& otherTransform = other->getAbsoluteTransformation();
    if (!otherMesh->getDistance(0, false, otherTransform, otherInverse, start, direction,
                                hitNormal, hitPosition, planeDistance, along, &material, 0,
                                true, false))
        return;
    if (hitNormal.y < kMinGroundNormalY)
        return;
    const float distance = dotV(subV(point, hitPosition), hitNormal);
    if (m_grenade.supportFound && !(distance < m_grenade.supportDistance))
        return;
    m_grenade.supportFound = true;
    m_grenade.supportDistance = distance;
    m_grenade.supportNormal = hitNormal;
    m_grenade.supportMaterial = material;
}

// On the ground or at rest: terrain at most kProbeLength below the collision point supports.
void RotationalPointResponsePhysics::grenadeSupportTerrain(IPhysicsNode*, float depth,
                                                           const Vec3& normal, int material)
{
    if (m_grenade.state == GrenadeFlight || depth > kProbeLength || normal.y < kMinGroundNormalY)
        return;
    const float distance = depth * normal.y;
    if (m_grenade.supportFound && !(distance < m_grenade.supportDistance))
        return;
    m_grenade.supportFound = true;
    m_grenade.supportDistance = distance;
    m_grenade.supportNormal = normal;
    m_grenade.supportMaterial = material;
}

// Replaces solveImpulse for a bouncing grenade. Returns false to leave a water contact to retail.
bool RotationalPointResponsePhysics::grenadeSolve(IPhysicsNode* node)
{
    MaterialManager* const materials = static_cast<MaterialManager*>(materialManager);
    const bool contact = 0.0f <= m_contactDepthSq;
    const bool support = m_grenade.supportFound;
    m_grenade.supportFound = false;

    if (contact && materials->getMaterialPtr(
            static_cast<unsigned int>(m_contactMaterial))->getHasWaterPhysics())
    {
        m_grenade.state = GrenadeFlight;
        m_grenade.restTicks = 0;
        return false;
    }

    // An impulse wakes a resting grenade.
    if (m_grenade.state == GrenadeRest)
    {
        const Vec3& speed = node->getPositionalSpeed();
        if (dotV(speed, speed) > kWakeSpeed * kWakeSpeed)
        {
            m_grenade.state = GrenadeFlight;
            m_grenade.restTicks = 0;
        }
    }

    m_contactOwnMaterial = m_object->getMaterial();
    if (contact)
    {
        const Vec3& n = m_contactNormal;
        const float normalSpeed = dotV(m_contactSpeed, n);
        const bool bounce = normalSpeed < -kBounceSpeed;
        // Read before handleCollision: a ricochet component sets its own reflected speed there,
        // which retail then overwrites, as this response does below.
        const Vec3 surfaceSpeed = subV(node->getPositionalSpeed(), m_contactSpeed);

        if (m_grenade.state == GrenadeFlight || normalSpeed < -kEventSpeed)
        {
            const Vec3 penetration = subV(m_contactPoint, m_contactPosition);
            getObject()->handleCollision(m_contactObject, m_contactSpeed, m_contactNormal,
                                         penetration, m_contactOwnMaterial, m_contactMaterial, 0, 0);
            if (!node->getEnabled())
            {
                m_contactDepthSq = -1.0f;
                return true;
            }
        }
        node->setUnderWater(m_underWaterDepth);
        node->setAbsolutePosition(subV(node->getAbsolutePosition(), scaleV(n, m_contactFraction)));

        const float friction = meanFriction(m_contactOwnMaterial, m_contactMaterial);
        const Vec3 normalPart = scaleV(n, normalSpeed);
        Vec3 tangent = subV(m_contactSpeed, normalPart);
        Vec3 relative;
        if (bounce)
        {
            // The retail impulse.
            const float elasticity = 0.5f * (materials->getElasticityForMaterial(m_contactMaterial)
                                           + materials->getElasticityForMaterial(m_contactOwnMaterial));
            relative = addV(scaleV(normalPart, -elasticity), scaleV(tangent, 1.0f - friction));
            m_grenade.state = GrenadeFlight;
            m_grenade.restTicks = 0;
            const Vec3& rotation = node->getRotationalSpeed();
            float s = dotV(relative, relative);
            if (1.0f < s)
                s = 1.0f;
            node->setRotationalSpeed(scaleV(rotation, -(s >= 0.1f ? s : 0.0f)));
        }
        else
        {
            // Landing keeps the retail tangent loss once; rolling contacts keep the tangent speed.
            if (m_grenade.state == GrenadeFlight)
                tangent = scaleV(tangent, 1.0f - friction);
            relative = tangent;
            if (m_grenade.state == GrenadeFlight)
                m_grenade.restTicks = 0;
            if (m_grenade.state != GrenadeRest)
                m_grenade.state = GrenadeGround;
            m_grenade.groundNormal = n;
            m_grenade.groundMaterial = m_contactMaterial;
        }
        node->setPositionalSpeed(addV(surfaceSpeed, relative));
        m_contactDepthSq = -1.0f;
    }
    else if (m_grenade.state != GrenadeFlight)
    {
        const float awaySpeed = dotV(node->getPositionalSpeed(), m_grenade.groundNormal);
        if (!support || awaySpeed > kLeaveSpeed)
        {
            m_grenade.state = GrenadeFlight;
            m_grenade.restTicks = 0;
        }
        else
        {
            // Stay on the surface found below.
            const Vec3& n = m_grenade.supportNormal;
            node->setAbsolutePosition(addV(node->getAbsolutePosition(),
                                           scaleV(n, kSkin - m_grenade.supportDistance)));
            m_grenade.groundNormal = n;
            m_grenade.groundMaterial = m_grenade.supportMaterial;
        }
    }

    if (m_grenade.state == GrenadeFlight)
        return true;

    // The ground cancels gravity only. Any other acceleration (an explosion pushes through
    // addAccelerationAtRelativePosition) sends the grenade back into flight.
    Vec3 gravity = Vec3::getZero();
    gravity.y = static_cast<IPhysicsSystem*>(basicPhysicsSystem)->getGravity()
              * node->getGravityModifier();
    const Vec3 external = subV(node->getPositionalAcceleration(), gravity);
    if (dotV(external, external) > kWakeAcceleration * kWakeAcceleration)
    {
        m_grenade.state = GrenadeFlight;
        m_grenade.restTicks = 0;
        return true;
    }

    const Vec3& n = m_grenade.groundNormal;
    const float normalGravity = dotV(gravity, n);
    Vec3 speed = node->getPositionalSpeed();

    if (m_grenade.state == GrenadeRest)
    {
        node->setPositionalSpeed(Vec3::getZero());
        node->setRotationalSpeed(Vec3::getZero());
        node->addAccelerationAtRelativePosition(Vec3::getZero(), scaleV(gravity, -1.0f));
        return true;
    }

    // On the ground: no speed into the surface, no gravity into it either.
    const float intoSurface = dotV(speed, n);
    if (intoSurface < 0.0f)
        speed = subV(speed, scaleV(n, intoSurface));
    if (normalGravity < 0.0f)
        node->addAccelerationAtRelativePosition(Vec3::getZero(), scaleV(n, -normalGravity));

    // Rolling resistance on the time axis.
    float resistance = kRollFactor * meanFriction(m_contactOwnMaterial, m_grenade.groundMaterial);
    if (resistance < kRollMinimum)
        resistance = kRollMinimum;
    const float supportAcceleration = normalGravity < 0.0f ? -normalGravity : 0.0f;
    const Vec3 tangent = subV(speed, scaleV(n, dotV(speed, n)));
    const float tangentSpeed = sqrtf(dotV(tangent, tangent));
    if (tangentSpeed > 0.0f)
    {
        const float slowed = tangentSpeed - resistance * supportAcceleration * kTick;
        speed = subV(speed, scaleV(tangent, 1.0f - (slowed > 0.0f ? slowed / tangentSpeed : 0.0f)));
    }
    node->setPositionalSpeed(speed);

    // The rotation follows the rolling.
    const Vec3& offset = node->getCenterOfCollisionOffset();
    float radius = sqrtf(dotV(offset, offset));
    if (radius < kMinimumRadius)
        radius = kMinimumRadius;
    node->setRotationalSpeed(scaleV(crossV(n, speed), 1.0f / radius));

    // Rest once slow on a slope that rolling resistance holds.
    const Vec3 slope = subV(gravity, scaleV(n, normalGravity));
    const bool held = sqrtf(dotV(slope, slope)) <= resistance * supportAcceleration;
    if (held && dotV(speed, speed) < kRestSpeed * kRestSpeed)
    {
        if (++m_grenade.restTicks >= kRestTicks)
        {
            m_grenade.state = GrenadeRest;
            node->setPositionalSpeed(Vec3::getZero());
            node->setRotationalSpeed(Vec3::getZero());
            node->addAccelerationAtRelativePosition(Vec3::getZero(), scaleV(slope, -1.0f));
        }
    }
    else
        m_grenade.restTicks = 0;
    return true;
}

} // namespace world
} // namespace hfe
} // namespace dice
