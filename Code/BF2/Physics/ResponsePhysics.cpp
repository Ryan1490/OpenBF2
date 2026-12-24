// Rigid-body collision impulses, friction, effects, and terrain/object contact handling.
// [INFERRED] Source path.

#include "ResponsePhysics.h"
#include "MomentArithmetic.h"
#include "ResponseArithmetic.h"
#include "VehicleFrictionArithmetic.h"
#include "EngineArithmetic.h"
#include "LiveScalar.h"
#include "../Game/Objects/Game/CarEngine.h"
#include <typeinfo>

#include <float.h>
#include <math.h>
#include <stdint.h>

#include "../Core/Ids.h"
#include "../Core/StringUtil.h"                       // compareIgnoreCase - the two submarines
#include "../Game/Objects/IObject.h"
#include "../Game/Objects/IObjectTemplate.h"          // getName / getClassID
#include "../Game/Objects/ObjectLayoutAccess.h"       // +0x14 template, +0x40 mesh, +0x44 node, +0x28 parent
#include "../Game/Objects/Fx/ParticleTemplate.h"      // dice::hfe::Random - addEffect's timer
#include "../Game/Objects/EngineTemplate.h"           // the differential and the newCar2 block
#include "../Game/Objects/TemplateLeaves.h"           // SpringTemplate::m_rotateUV
#include "../Game/Objects/Game/Engine.h"              // the wheel's engine: feedbackLoop, setTrackHasContact
#include "../Game/Objects/Game/Spring.h"              // getEngine
#include "../Game/Objects/GameLogicComp/IArmorGLComp.h"
#include "PhysicsSpring.h"                            // the wheel node: m_wheelSpin, m_wheelAngle, getWheelRadius
#include "../Game/IGameLogic.h"                       // gameLogic->isServer - solveImpulse
#include "../Math/LocalBoundingBox.h"
#include "../Math/Mat4.h"
#include "../Math/Ray3.h"
#include "../Platform/X87Compat.h"
#include "BasicPhysicsSystem.h"                       // gravity - the buoyancy arm
#include "CollisionManager.h"                        // optional checkObjectVsObject ray debug
#include "CollisionStats.h"
#include "HeightmapCluster.h"
#include "ICollisionMesh.h"
#include "IPhysicsNode.h"
#include "MaterialManager.h"
#include "../Sound/NullSound.h"                     // ISound - the sound instance getSound answers
#if !DEDICATED
// playCollisionEffect's client body (BF2.exe 0x6E5EF0).
#include "../Game/Main/Game.h"                      // isDedicated() - BF2.exe 0x440510
#include "../Game/Objects/Fx/EffectBundle.h"        // setCollisionPlane - BF2.exe 0x641BA0
#include "../Math/Plane3.h"
#endif

namespace dice {
namespace hfe {
namespace world {

extern IBase* heightmapCluster;                       // ds:0x8ABAF24 - Core/Globals.cpp
extern IBase* materialManager;                        // ds:0x8AD2820 - Core/Globals.cpp

static inline void zero(Vec3& v) { v.x = v.y = v.z = 0.0f; }

static void initEffect(ResponsePhysics::EffectRecord& e)
{
    e.active = 0;
    e.id0 = -1;
    e.id1 = -1;
    e.sound = 0;
    e.speedSq = 0.0f;
    e.timer = 0.0f;
    zero(e.position);
    e.normal.x = 0.0f;    e.normal.y = 1.0f;     e.normal.z = 0.0f;
    e.direction.x = 0.0f; e.direction.y = -1.0f; e.direction.z = 0.0f;
}

// PointResponsePhysics ctor, then every field.
// BF2.exe 0x006E6630; bf2_w32ded.exe 0x0069A9F0.
ResponsePhysics::ResponsePhysics()
{
    m_refCount = 1;
    zero(m_positionalAdjusts);
    zero(m_rootPositionalAdjusts);
    zero(m_speedAdjusts);
    zero(m_averageNormal);
    zero(m_averageSpeed);
    zero(m_averagePosition);
    m_contactCount = 0;
    m_sharedF4 = 0;
    m_averageFriction = 1.0f;
    m_averageElasticity = 0.0f;
    m_averageResistance = 0.0f;
    m_grip = 0;
    m_permanentGrip = 1;
    m_dwordF0 = 0;
    zero(m_intersectingTerrainPoint);
    m_shouldTestDeathMaterial = -1;
    m_isIntersectingTerrain = false;
    m_peakAdjustSq = 0.0f;
    m_pushLevel = -1;
    m_hardPush = 0.0f;
    // m_contacts: empty, by its own ctor
    initEffect(m_effect0);
    initEffect(m_effect1);
}

// the vector's storage (its own dtor here), the +0xF4 intrusive count, the base.
// BF2.exe 0x006E6870; bf2_w32ded.exe 0x0069DD50.
ResponsePhysics::~ResponsePhysics()
{
    if (m_sharedF4)
    {
        if ((*m_sharedF4)-- == 1)
            delete m_sharedF4;                       // [UNRESOLVED] pointee type - `operator delete(p)` in the ELF
    }
}

void ResponsePhysics::addRef()  { ++m_refCount; }
int  ResponsePhysics::getRef()  { return m_refCount; }
int  ResponsePhysics::release()
{
    const int r = --m_refCount;
    if (r == 0) delete this;
    return r;
}

void* ResponsePhysics::queryInterface(unsigned int iid) const
{
    if (iid == IID_IBase)             return const_cast<ResponsePhysics*>(this);
    if (iid == IID_IResponsePhysics)  return const_cast<ResponsePhysics*>(this);
    return 0;
}


void ResponsePhysics::reset()
{
    zero(m_positionalAdjusts);
    zero(m_rootPositionalAdjusts);
    zero(m_speedAdjusts);
    m_contactCount = 0;
    zero(m_averageNormal);
    zero(m_averageSpeed);
    zero(m_averagePosition);
    m_contacts.resize(0);
}

unsigned int ResponsePhysics::getClassID() const              { return CID_ResponsePhysics; }
void ResponsePhysics::setCollisionChecked(unsigned int v)     { m_collisionChecked = v; }

bool ResponsePhysics::getIsIntersectingTerrain(Vec3& out) const
{
    out = m_intersectingTerrainPoint;
    return m_isIntersectingTerrain;
}

unsigned char ResponsePhysics::getPermanentGrip() const       { return m_permanentGrip; }
void ResponsePhysics::setPermanentGrip(unsigned char v)       { m_permanentGrip = v; }
const Vec3& ResponsePhysics::getPositionalAdjusts() const     { return m_positionalAdjusts; }

// the two countdowns - faster (4x) while there are no contacts.
void ResponsePhysics::updateEffect(float dt)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x0836E150..0x0836E229 compares the unspilled countdown, including unordered.
    using namespace bf2x87;
    for (EffectRecord* record : {&m_effect0,&m_effect1}) {
        if (!greater(wide(record->timer),wide(0))) continue;
        const Real step=m_contacts.empty() ? mul(wide(dt),wide(4)) : wide(dt);
        const Real next=sub(wide(record->timer),step);
        record->timer=store(next);
        if (greaterEqual(wide(0),next)) { record->speedSq=0; record->active=0; }
    }
#else
    if (m_effect0.timer > 0.0f)
    {
        const float t = m_effect0.timer - (m_contacts.empty() ? dt * 4.0f : dt);
        m_effect0.timer = t;
        if (t <= 0.0f)
        {
            m_effect0.speedSq = 0.0f;
            m_effect0.active = 0;
        }
    }
    if (m_effect1.timer > 0.0f)
    {
        const float t = m_effect1.timer - (m_contacts.empty() ? dt * 4.0f : dt);
        m_effect1.timer = t;
        if (t <= 0.0f)
        {
            m_effect1.speedSq = 0.0f;
            m_effect1.active = 0;
        }
    }
#endif
}

// Spawns a contact effect only on the client, aligning its Y axis to the contact normal when possible.
// EffectBundle receives the collision plane. The object is initialized and messaged, without retaining
// or releasing it here. The dedicated implementation is empty.
#if DEDICATED
void ResponsePhysics::playCollisionEffect(const Vec3&, const IObjectTemplate*, const Vec3&, const Vec3&) {}
#else
namespace {
// BF2.exe 0x4639B0 - the engine's conditional normalise: untouched within FLT_EPSILON (89E4E8) of
// unit length, zeroed within FLT_EPSILON of zero, else scaled by 1/sqrt. lenSq summed (x*x + y*y)
// + z*z and stored to a float before the tests, as the x87 sequence does.
inline void effectNormalise(Vec3& v)
{
    const float lengthSq = v.x * v.x + v.y * v.y + v.z * v.z;
    if (fabsf(lengthSq - 1.0f) < FLT_EPSILON)
        return;
    if (fabsf(lengthSq) < FLT_EPSILON)
    {
        v.x = 0.0f; v.y = 0.0f; v.z = 0.0f;
        return;
    }
    const float inverse = 1.0f / sqrtf(lengthSq);
    v.x = inverse * v.x;
    v.y = inverse * v.y;
    v.z = inverse * v.z;
}

// BF2.exe 0x5CA350, 68 B - out = a x b (a in EDX, b on the stack), each term `b * a - b * a` as the
// x87 sequence orders it (the products commute exactly; the subtraction order is kept).
inline Vec3 effectCross(const Vec3& a, const Vec3& b)
{
    Vec3 out;
    out.x = b.z * a.y - b.y * a.z;
    out.y = b.x * a.z - b.z * a.x;
    out.z = b.y * a.x - b.x * a.y;
    return out;
}

// BF2.exe 0x5A6BD0, 66 B - [INFERRED] Plane3(normal, point): the normal copied, d = -(point .
// normal) summed (p.z*n.z + p.y*n.y) + n.x*p.x. The same helper GameLogicCollision.cpp spells for
// the doImpact spawner; the tree's Plane3 is an aggregate without constructors.
inline Plane3 effectPlaneFrom(const Vec3& normal, const Vec3& point)
{
    Plane3 plane;
    plane.normal = normal;
    plane.d = -(point.z * normal.z + point.y * normal.y + normal.x * point.x);
    return plane;
}
} // namespace

void ResponsePhysics::playCollisionEffect(const Vec3& position, const IObjectTemplate* effectTemplate,
                                          const Vec3& normal, const Vec3& direction)
{
    if (isDedicated())
        return;
    if (!effectTemplate)
        return;
    IObject* const effect = effectTemplate->createObject();                   // +0x50
    if (!effect)
        return;

    if (effect->getTemplate()->getClassID() == CID_EffectBundleTemplate)       // 91C1E4 only
        static_cast<EffectBundle*>(effect)->setCollisionPlane(
            effectPlaneFrom(normal, position));

    effect->setAbsolutePosition(position);                                     // +0x6C
    Mat4 transform = effect->getParent() ? effect->getRelativeTransformation()     // +0x28 / +0xE4
                                         : effect->getAbsoluteTransformation();    // +0x80, 0x4531C0 copy

    // Summed (d.z*n.z + d.y*n.y) + n.x*d.x; `test ah, 5; jnp` skips the frame only on a strict
    // |dot| < 0.0001f (8EBDFC) - a NaN dot builds it.
    const float dot = direction.z * normal.z + direction.y * normal.y + normal.x * direction.x;
    if (!(fabsf(dot) < 0.000099999997f))
    {
        Vec3 y = normal;
        effectNormalise(y);
        Vec3 x = effectCross(direction, y);
        effectNormalise(x);
        const Vec3 z = effectCross(x, y);
        transform.m[0] = x.x; transform.m[1] = x.y; transform.m[2]  = x.z;
        transform.m[4] = y.x; transform.m[5] = y.y; transform.m[6]  = y.z;
        transform.m[8] = z.x; transform.m[9] = z.y; transform.m[10] = z.z;
    }

    if (effect->getParent())                                                   // +0x28, read again
        effect->setRelativeTransformation(transform);                          // +0xE8
    else
        effect->setAbsoluteTransformation(transform);                          // +0x88
    effect->init();                                                            // +0x1C
    effect->handleMessage(static_cast<TemplateMessage>(0), 0, false);          // +0x100
}
#endif

// Response tuning values. Flattened configuration pairs and descriptive names are [CHOSEN].
namespace {
float s_maxImpulseSq          = 1000.0f;
float s_frictionScale         = 1.0f;
float s_elasticityScale       = 1.0f;
int   s_contactsForHasContact = 2;
int   s_wheelAdjustAlongNormal = 1;
float s_hardPushAdjust        = 0.5f;
float s_hardPushScale         = 100.0f;
int   s_hardPushLevel         = 3;

// checkObjectVsObject's remaining TU knobs. The ELF stores each value beside a pointer to it;
// flattening that indirection is [CHOSEN], while every value and use below was read from
// 0x83668B0 and the TU initialiser at 0x836E610. PE 0x69B680 has the same gates and constants.
int   s_drawObjectCollisionLines = 0;
float s_collisionWakeMassFactor  = 1.0f;
float s_minImpulseShare          = 0.05f;
float s_equalShareNormalSpeed    = 10.0f;
int   s_rejectSeparatingHits     = 0;
int   s_collectMeshVertexStats   = 0;
int   s_enableEdgePushPass       = 1;
float s_edgePushScale            = 3.0f;
float s_edgeNormalFallback       = 0.1f;
int   s_smallStaticVertexLimit   = 20;
unsigned int s_meshVertexQueries = 0;
unsigned int s_meshQueryCount    = 0;

// This is checkObjectVsObject's distinct spring transform, not checkVsTerrain's 0x8ABAAC0 one.
// Its guard is 0x8ABAA38 and its Mat4 is 0x8ABAA60.
bool s_objectSpringTransformInitialised = false;
Mat4 s_objectSpringTransform;

// checkVsTerrain's function-local static: the transform a spring's hull is tested under - its
// root's orientation with the spring's own position. Guard byte 0x8ABAAB0, Mat4 0x8ABAAC0,
// identity on first use (the ELF's own lazy-init shape, reproduced).
bool s_springTransformInitialised = false;
Mat4 s_springTransform;
} // namespace

// internalFindFirstChildOfCID - / PE 0x698450. Despite its name, the shipped
// walk tests the current object, then its sibling chain, and only then its child. Objects carrying
// flag bit 0 are neither tested nor descended through, although their siblings are still walked.
// The two getClassID calls when neither CID matches are intentional.
IObject* internalFindFirstChildOfCID(IObject* object, unsigned int firstCid,
                                     unsigned int secondCid)
{
    IObject* found = 0;
    if (object)
    {
        const bool descend = (object->getFlags() & 1u) == 0;
        if (descend)
        {
            if (object->getTemplate()->getClassID() == firstCid)
                return object;
            // Retail's second CID is a stop sentinel, not a second positive match: EDX is
            // explicitly zeroed before this comparison at ELF 0x836FA16. getShould passes the
            // same CID twice, so its Engine match is taken by the first comparison.
            if (object->getTemplate()->getClassID() == secondCid)
                return 0;
        }

        found = internalFindFirstChildOfCID(object->getSibling(), firstCid, secondCid);
        if (!found && descend)
            found = internalFindFirstChildOfCID(object->getChild(), firstCid, secondCid);
    }
    return found;
}

// Caches the death-material decision only after an Engine object is available.
bool ResponsePhysics::getShouldTestDeathMaterial()
{
    int answer = m_shouldTestDeathMaterial;
    if (answer == -1)
    {
        IObject* const root = getRootParent(getObject());
        if (root)
        {
            IObject* const engine = internalFindFirstChildOfCID(
                root->getChild(), CID_EngineTemplate, CID_EngineTemplate);
            if (engine)
            {
                answer = static_cast<Engine*>(engine)->getEngineType() == 33;
                m_shouldTestDeathMaterial = answer;
            }
        }
        answer = m_shouldTestDeathMaterial;
    }
    return answer > 0;
}

// Combines adjustment components: zero takes value, matching signs keep the larger
// magnitude, and opposite signs add.
void setAdjust(float& accumulator, float value)
{
#if DEDICATED && !defined(_MSC_VER)
    accumulator=moment_arithmetic::adjusted(accumulator,value);
#else
    const float current = accumulator;
    if (current == 0.0f)
    {
        accumulator = value;
        return;
    }
    if (current > 0.0f)
    {
        if (value > 0.0f)
        {
            if (!(value <= current))
                accumulator = value;
            return;
        }
        accumulator = value + current;
        return;
    }
    if (value >= 0.0f)
    {
        accumulator = value + current;
        return;
    }
    if (!(current <= value))
        accumulator = value;
#endif
}

// world::setAdjustVector(Vec3*, const Vec3*) - 0x8365470, 115 B: setAdjust per component, x y z.
void setAdjustVector(Vec3* accumulator, const Vec3* value)
{
    float x = accumulator->x;
    setAdjust(x, value->x);
    float y = accumulator->y;
    setAdjust(y, value->y);
    float z = accumulator->z;
    setAdjust(z, value->z);
    accumulator->x = x;
    accumulator->y = y;
    accumulator->z = z;
}

// Adds value to the running mean over count prior samples, snapping components below 1e-6 to zero.
void addAdjustVector(Vec3* accumulator, const Vec3* value, int count)
{
#if DEDICATED && !defined(_MSC_VER)
    *accumulator=moment_arithmetic::adjustmentMean(*accumulator,*value,count);
#else
    const float n  = static_cast<float>(count);
    const float n1 = static_cast<float>(count + 1);
    float x = (accumulator->x * n + value->x) / n1;
    if (fabsf(x) < 0.000001f) x = 0.0f;
    float y = (accumulator->y * n + value->y) / n1;
    if (fabsf(y) < 0.000001f) y = 0.0f;
    float z = (n * accumulator->z + value->z) / n1;
    accumulator->x = x;
    accumulator->y = y;
    if (fabsf(z) < 0.000001f) z = 0.0f;
    accumulator->z = z;
#endif
}

// Records a contact and accumulates position/speed adjustments and mean material properties.
// Disabled responses ignore it; no object moves until solveImpulse. Negative depth pushes outward,
// and child responses inherit root positional adjustments.
void ResponsePhysics::impulseOn(const Vec3& position, const Vec3& speed, const Vec3& normal,
                                float depth, int ownMaterial, int otherMaterial)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x083654F0..0x083659C6. The closing dot spills after each add, unlike the projection.
    using namespace moment_arithmetic;
    if (!m_enabled) return;
    const Vec3 negative{-speed.x,-speed.y,-speed.z};
    float closing=store(mul(wide(speed.x),wide(normal.x)));
    closing=store(add(mul(wide(normal.y),wide(speed.y)),wide(closing)));
    closing=-store(add(mul(wide(normal.z),wide(speed.z)),wide(closing)));
    const float ownElasticity=static_cast<MaterialManager*>(materialManager)->getElasticityForMaterial(ownMaterial);
    const float elasticity=store(mul(add(wide(static_cast<MaterialManager*>(materialManager)->getElasticityForMaterial(otherMaterial)),
        wide(ownElasticity)),wide(0.5f)));
    const float ownFriction=static_cast<MaterialManager*>(materialManager)->getFrictionForMaterial(ownMaterial);
    const Real friction=add(wide(ownFriction),
        wide(static_cast<MaterialManager*>(materialManager)->getFrictionForMaterial(otherMaterial)));
    Contact contact;
    contact.position=position; contact.normal=normal; contact.negativeSpeed=negative;
    contact.normalSpeed=closing; contact.elasticity=elasticity; contact.friction=store(mul(friction,wide(0.5f)));
    m_contacts.push_back(contact);
    const Real nn=squared(load(normal));
    Vec3 speedAdjust{0,0,0};
    // JB enters projection for unordered denominators too; comparison uses the binary32 copy.
    if (!lessEqual(bf2x87::abs(wide(store(nn))),wide(FLT_EPSILON))) {
        const Real dot=add(add(mul(wide(-speed.x),wide(normal.x)),mul(wide(-speed.y),wide(normal.y))),
            mul(wide(-speed.z),wide(normal.z)));
        const Real k=div(dot,nn);
        speedAdjust={store(mul(wide(normal.x),k)),store(mul(wide(normal.y),k)),store(mul(k,wide(normal.z)))};
    }
    const Vec3 positionalAdjust{store(mul(wide(normal.x),-wide(depth))),
        store(mul(wide(normal.y),-wide(depth))),store(mul(wide(normal.z),-wide(depth)))};
    setAdjustVector(&m_positionalAdjusts,&positionalAdjust);
    setAdjustVector(&m_speedAdjusts,&speedAdjust);
    addAdjustVector(&m_averageNormal,&normal,m_contactCount);
    addAdjustVector(&m_averagePosition,&position,m_contactCount);
    addAdjustVector(&m_averageSpeed,&speed,m_contactCount);
    const unsigned char permanent=getPermanentGrip();
    m_grip=static_cast<unsigned char>(permanent|(m_grip&0x40));
    const float f=static_cast<MaterialManager*>(materialManager)->getFrictionForMaterial(ownMaterial);
    m_averageFriction=store(mul(add(wide(f),
        wide(static_cast<MaterialManager*>(materialManager)->getFrictionForMaterial(otherMaterial))),wide(0.5f)));
    const float e=static_cast<MaterialManager*>(materialManager)->getElasticityForMaterial(ownMaterial);
    m_averageElasticity=store(mul(add(wide(e),
        wide(static_cast<MaterialManager*>(materialManager)->getElasticityForMaterial(otherMaterial))),wide(0.5f)));
    const float r=static_cast<MaterialManager*>(materialManager)->getResistanceForMaterial(ownMaterial);
    m_averageResistance=store(mul(add(wide(r),
        wide(static_cast<MaterialManager*>(materialManager)->getResistanceForMaterial(otherMaterial))),wide(0.5f)));
    IResponsePhysics* root=getRootResponse();
    if (root && root!=this) m_rootPositionalAdjusts=root->getPositionalAdjusts();
    m_contactCount=increment(m_contactCount);
#else
    if (!m_enabled)
        return;

    MaterialManager* const materials = static_cast<MaterialManager*>(materialManager);
    const float closing = -(speed.x * normal.x + speed.y * normal.y + speed.z * normal.z);
    const float ownElasticity = materials->getElasticityForMaterial(ownMaterial);         // +0x70
    const float elasticity = 0.5f * (materials->getElasticityForMaterial(otherMaterial) + ownElasticity);
    const float ownFriction = materials->getFrictionForMaterial(ownMaterial);             // +0x6C
    const float friction = materials->getFrictionForMaterial(otherMaterial) + ownFriction;

    Contact contact;
    contact.position = position;
    contact.normal = normal;
    contact.negativeSpeed.x = -speed.x;
    contact.negativeSpeed.y = -speed.y;
    contact.negativeSpeed.z = -speed.z;
    contact.normalSpeed = closing;
    contact.elasticity = elasticity;
    contact.friction = friction * 0.5f;
    m_contacts.push_back(contact);

    // the normal component of -speed
    Vec3 speedAdjust;
    const float nn = normal.y * normal.y + normal.x * normal.x + normal.z * normal.z;
    if (fabsf(nn) > FLT_EPSILON)
    {
        const float k = (-speed.x * normal.x + -speed.y * normal.y + -speed.z * normal.z) / nn;
        speedAdjust.x = normal.x * k;
        speedAdjust.y = normal.y * k;
        speedAdjust.z = k * normal.z;
    }
    else
    {
        speedAdjust.x = speedAdjust.y = speedAdjust.z = 0.0f;
    }
    Vec3 positionalAdjust;
    positionalAdjust.x = normal.x * -depth;
    positionalAdjust.y = normal.y * -depth;
    positionalAdjust.z = normal.z * -depth;
    setAdjustVector(&m_positionalAdjusts, &positionalAdjust);
    setAdjustVector(&m_speedAdjusts, &speedAdjust);
    addAdjustVector(&m_averageNormal, &normal, m_contactCount);
    addAdjustVector(&m_averagePosition, &position, m_contactCount);
    addAdjustVector(&m_averageSpeed, &speed, m_contactCount);

    m_grip = static_cast<unsigned char>(getPermanentGrip() | (m_grip & 0x40));
    const float f0 = materials->getFrictionForMaterial(ownMaterial);
    m_averageFriction = (materials->getFrictionForMaterial(otherMaterial) + f0) * 0.5f;
    const float e0 = materials->getElasticityForMaterial(ownMaterial);
    m_averageElasticity = (materials->getElasticityForMaterial(otherMaterial) + e0) * 0.5f;
    const float r0 = materials->getResistanceForMaterial(ownMaterial);                    // +0x74
    m_averageResistance = (materials->getResistanceForMaterial(otherMaterial) + r0) * 0.5f;

    IResponsePhysics* const root = getRootResponse();                                     // +0x94
    if (root && root != this)
        m_rootPositionalAdjusts = root->getPositionalAdjusts();                            // +0x90
    ++m_contactCount;
#endif
}

// ResponsePhysics::addEffect(ownMaterial, otherMaterial, speed, speedSq, point, normal)
// , read in full. Books a collision effect for solveImpulse's
// tail to fire: with a sound for the material pair (MaterialManager::getSound(a, b, 0, true)),
// record 1 (+0x160) is the candidate - taken when inactive and this contact's speed^2 beats the
// one on record; without a sound, record 0 (+0x124) the same way. The record gets the two
// materials, the sound (record 1) or 0 (record 0), the speed^2, a timer of
// 0.5 + ((random >> 7) | 1) + 1) * 2^-24 seconds (dice::hfe::Random::getRaw - the inlined
// Fishman-Moore step), the point, the normal, and the speed normalised as its direction.
void ResponsePhysics::addEffect(int ownMaterial, int otherMaterial, Vec3 speed, float speedSq,
                                const Vec3& point, const Vec3& normal)
{
    void* const sound = static_cast<MaterialManager*>(materialManager)
        ->getSound(static_cast<unsigned int>(ownMaterial), static_cast<unsigned int>(otherMaterial), 0, true);   // +0x68
    EffectRecord* record;
    if (sound)
    {
        if (m_effect1.active)
            return;
        if (!(speedSq > m_effect1.speedSq))
            return;
        m_effect1.sound = sound;
        m_effect1.id0 = ownMaterial;
        m_effect1.active = 1;
        m_effect1.speedSq = speedSq;
        m_effect1.id1 = otherMaterial;
        record = &m_effect1;
    }
    else
    {
        if (m_effect0.active)
            return;
        if (!(speedSq > m_effect0.speedSq))
            return;
        m_effect0.id0 = ownMaterial;
        m_effect0.id1 = otherMaterial;
        m_effect0.active = 1;
        m_effect0.speedSq = speedSq;
        m_effect0.sound = 0;
        record = &m_effect0;
    }
    const unsigned int raw = Rand.getRaw();
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0836E355..0836E372 / 0836E4E4..0836E501: CVTSI2SS, then live multiply/add.
    using namespace bf2x87;
    record->timer=store(add(mul(wide(static_cast<float>(static_cast<int>(((raw>>7)|1u)+1u))),
        wide(0.000000059604645f)),wide(0.5f)));
#else
    record->timer = static_cast<float>(static_cast<int>(((raw >> 7) | 1u) + 1u)) * 0.000000059604645f + 0.5f;
#endif
    record->position = point;
    record->normal = normal;
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0836E3B1..0836E3EE: FSQRT and reciprocal stay live through the lane products.
    const Real inverse=div(wide(1),response_arithmetic::root(wide(speedSq)));
    record->direction={store(mul(wide(speed.x),inverse)),store(mul(wide(speed.y),inverse)),
        store(mul(inverse,wide(speed.z)))};
#else
    const float inv = 1.0f / sqrtf(speedSq);
    record->direction.x = speed.x * inv;
    record->direction.y = speed.y * inv;
    record->direction.z = inv * speed.z;
#endif
}

// Collects hull terrain/water contacts, updates submersion and applies root-body buoyancy.
// Requires an enabled response, permitted collision group and LOD 1. dt is unused.
// Preserve the named-submarine water clamp, spring/root transform choice and material-7000 water
// test. Contact handling order affects effects, impulses and the averaged terrain-intersection point.
// Function-static scratch transforms make this path non-reentrant.
void ResponsePhysics::checkVsTerrain(float /*dt*/)
{
#if DEDICATED && !defined(_MSC_VER)
#include "ResponseTerrainCollision.inl"
#else
    typedef object_detail::LayoutAccess L;

    if (!m_enabled)
        return;
    if ((getCollisionGroups() & 1) != 0)                                  // +0x54
        return;
    if (!hasCollisionLod(1))                                              // +0x74
        return;

    IObject* const object = m_object;
    IHeightmapCluster* const cluster = static_cast<IHeightmapCluster*>(heightmapCluster);

    // 1. the two submarines
    const IObjectTemplate* const objectTemplate = L::objectTemplate(object);   // +0x14
    if (compareIgnoreCase(objectTemplate->getName().c_str(), "xpak_seascooter") == 0 ||
        compareIgnoreCase(L::objectTemplate(m_object)->getName().c_str(), "ve_sdv") == 0)
    {
        Vec3 p = m_object->getAbsolutePosition();                         // slot 27
        const float water = cluster->getWaterLevelInWorldCoords(p.x, p.z);   // slot 38
        if (p.y > water)
        {
            p.y = water;
            m_object->setAbsolutePosition(p);                             // slot 28
        }
    }

    // 2. never below the terrain
    Vec3 normal;
    normal.x = normal.y = normal.z = 0.0f;
    Vec3 adjustMean;
    adjustMean.x = adjustMean.y = adjustMean.z = 0.0f;
    const Vec3& position = object->getAbsolutePosition();
    {
        const float terrain = cluster->getHeightInWorldCoords(position);  // slot 28
        if (0.0f > position.y - terrain)
        {
            Vec3 lifted;
            lifted.x = position.x;
            lifted.y = terrain;
            lifted.z = position.z;
            object->setAbsolutePosition(lifted);
        }
    }

    IPhysicsNode* const node = static_cast<IPhysicsNode*>(L::physicsNode(object));   // +0x44
    IPhysicsNode* const rootNode = node->getRootNode();                   // +0x150
    float lowestY = 3.4028235e38f;
    ICollisionMesh* const mesh = static_cast<ICollisionMesh*>(L::collisionMesh(object));   // +0x40
    const int vertexCount = mesh->getVertexCount(1);                      // slot 16
    if (!vertexCount)
        return;
    ++collisionStatsData->unknown04;                                      // +0x04
    bool testVertices = true;

    // 4. the prefilter
    if (vertexCount > 10)
    {
        const LocalBoundingBox* const box =
            static_cast<const LocalBoundingBox*>(mesh->getBoundingBox(1));   // slot 22
        float extent = fabsf(box->m_max.x);
        if (fabsf(box->m_min.x) > extent)
            extent = fabsf(box->m_min.x);
        float ey = fabsf(box->m_min.y);
        if (ey <= fabsf(box->m_max.y))
            ey = fabsf(box->m_max.y);
        if (ey > extent)
            extent = ey;
        const float reach = extent * 1.4299999f;

        const Mat4& t1 = L::parent(object) ? object->getRelativeTransformation()   // slot 58
                                           : object->getAbsoluteTransformation(); // slot 33
        Vec3 front;
        front.x = t1.m[8] * box->m_max.z + position.x;
        front.y = t1.m[9] * box->m_max.z + position.y;
        front.z = box->m_max.z * t1.m[10] + position.z;
        const Mat4& t2 = L::parent(object) ? object->getRelativeTransformation()
                                           : object->getAbsoluteTransformation();
        Vec3 back;
        back.x = t2.m[8] * box->m_min.z + position.x;
        back.y = t2.m[9] * box->m_min.z + position.y;
        back.z = box->m_min.z * t2.m[10] + position.z;
        unsigned char material = 0;
        if (front.y - reach
                - cluster->getHeightAndNormalInWorldCoords(front.x, front.z, normal, material) > 0.0f)   // slot 33
        {
            if (back.y - reach
                    - cluster->getHeightAndNormalInWorldCoords(back.x, back.z, normal, material) > 0.0f)
                testVertices = false;
        }
    }

    bool intersecting = false;
    if (!s_springTransformInitialised)
    {
        s_springTransform = Mat4::getIdentity();
        s_springTransformInitialised = true;
    }

    // 5. the transform
    const float* m;
    if (L::objectTemplate(object)->getClassID() == CID_SpringTemplate)  // +0x10
    {
        const Mat4& rootTransform = getRootParent(object)->getAbsoluteTransformation();
        s_springTransform.m[0]  = rootTransform.m[0];
        s_springTransform.m[1]  = rootTransform.m[1];
        s_springTransform.m[2]  = rootTransform.m[2];
        s_springTransform.m[4]  = rootTransform.m[4];
        s_springTransform.m[5]  = rootTransform.m[5];
        s_springTransform.m[6]  = rootTransform.m[6];
        s_springTransform.m[8]  = rootTransform.m[8];
        s_springTransform.m[9]  = rootTransform.m[9];
        s_springTransform.m[10] = rootTransform.m[10];
        s_springTransform.m[12] = position.x;
        s_springTransform.m[13] = position.y;
        s_springTransform.m[14] = position.z;
        m = s_springTransform.m;
    }
    else
    {
        m = object->getAbsoluteTransformation().m;
    }

    // 6. the vertices
    int material = 0;
    int contactCount = 0;
    const float* vertices = static_cast<const float*>(mesh->getVertexVector(1));   // slot 17
    for (int i = 0; i < vertexCount; ++i)
    {
        const float* const v = vertices + i * 3;
        Vec3 world;
        world.x = m[4] * v[1] + m[0] * v[0] + m[8]  * v[2] + position.x;
        world.y = m[9] * v[2] + (m[5] * v[1] + m[1] * v[0]) + position.y;
        world.z = v[2] * m[10] + v[1] * m[6] + v[0] * m[2] + position.z;

        if (testVertices)
        {
            bool handled = false;
            material = mesh->getMaterialForVertex(1, i) & 0xFFFF;         // slot 18, a u16
            unsigned char surfaceMaterial = 0;
            float surface = cluster->getHeightAndNormalInWorldCoords(world.x, world.z, normal,
                                                                     surfaceMaterial);
            if (material == 7000)
            {
                const float water = cluster->getWaterLevelInWorldCoords(world.x, world.z);
                if (water > surface)
                {
                    surface = water;
                    surfaceMaterial = 1;
                }
            }
            const float depth = world.y - surface;
            if (!(0.0f < depth) && (vertexCount > 3 || -depth > m_positionalAdjusts.y))
            {
                intersecting = true;
                Vec3 point;
                point.x = world.x;
                point.y = surface;
                point.z = world.z;
                Vec3 relative;
                relative.x = world.x - position.x;
                relative.y = surface - position.y;
                relative.z = world.z - position.z;

                Vec3 speed = rootNode->getTangentSpeed(point);            // +0xA4
                const float speedSq = speed.y * speed.y + speed.x * speed.x + speed.z * speed.z;
                if (speedSq > node->getHandleCollisionSpeed())           // +0x158
                {
                    handled = true;
                    object->handleCollision(0, speed, normal, relative, material,
                                            surfaceMaterial, 0, 0);     // slot 45
                }
                rootNode->setIsInAir(false);                              // +0x1AC
                if (!handled)
                    material = mesh->getMaterialForVertex(1, i) & 0xFFFF;
                const float speedSq2 = speed.x * speed.x + speed.y * speed.y + speed.z * speed.z;
                const float hcs = node->getHandleCollisionSpeed();
                if (speedSq2 >= hcs * hcs)
                    addEffect(material, surfaceMaterial, speed, speedSq2, point, normal);
                impulseOn(relative, speed, normal, depth, material, surfaceMaterial);   // +0x30
                addAdjustVector(&adjustMean, &point, contactCount);
                ++contactCount;
            }
        }
        if (lowestY > world.y)
            lowestY = world.y;
    }

    // 7. the water
    const float water = cluster->getWaterLevelInWorldCoords(position.x, position.z);
    const float lowestAboveWater = lowestY - water;
    const float floaterMod = rootNode->getFloaterMod();                   // +0x168
    if (lowestAboveWater >= 0.0f || material == 7000)
    {
        node->setUnderWater(0.0f);                                        // +0x108
    }
    else
    {
        if (0.0f >= node->getUnderWater())                                // +0x10C - entering
        {
            const int firstMaterial = mesh->getMaterialForVertex(1, 0) & 0xFFFF;
            Vec3 penetration;
            penetration.x = 0.0f;
            penetration.y = water - position.y;
            penetration.z = 0.0f;
            Vec3 up;
            up.x = 0.0f;
            up.y = 1.0f;
            up.z = 0.0f;
            object->handleCollision(0, rootNode->getPositionalSpeed(), up, penetration,
                                    firstMaterial, 1, 0, 0);
        }
        float depth = -lowestAboveWater;
        if (!(depth < 1.0f))
            depth = 1.0f;
        node->setUnderWater(depth);
        node->setIsInAir(false);

        if (node == rootNode && fabsf(floaterMod - 0.0f) > FLT_EPSILON)
        {
            const LocalBoundingBox* const box =
                static_cast<const LocalBoundingBox*>(mesh->getBoundingBox(1));
            const float sizeX = box->m_max.x - box->m_min.x;
            const float sizeY = box->m_max.y - box->m_min.y;
            const float sizeZ = box->m_max.z - box->m_min.z;
            const float upX = fabsf(m[1]);
            const float upY = fabsf(m[5]);
            const float upZ = fabsf(m[9]);
            const Mat4& inv = m_object->getInvAbsoluteTransformation();   // slot 34
            const float lx = inv.m[4];                                    // world up, locally
            const float ly = inv.m[5];
            const float lz = inv.m[6];
            const float aboveWater = position.y - water;
            const float gravity = static_cast<IPhysicsSystem*>(basicPhysicsSystem)->getGravity();   // +0x20
            const float g = node->getGravityModifier() * gravity;         // +0xFC

            float total = 0.0f;
            float maxWeight = 0.0f;
            Vec3 mean;
            mean.x = mean.y = mean.z = 0.0f;
            for (int corner = 0; corner <= 7; ++corner)
            {
                Vec3 c;
                c.x = (corner & 4) ? box->m_max.x : box->m_min.x;
                c.y = (corner & 2) ? box->m_max.y : box->m_min.y;
                c.z = (corner & 1) ? box->m_max.z : box->m_min.z;
                const float h = c.x * lx + c.y * ly + lz * c.z + aboveWater;
                if (0.0f < h)
                    continue;
                const float d = -h;
                float a = d / sizeX;
                if (a >= 1.0f) a = 1.0f;
                float b = d / sizeY;
                if (b >= 1.0f) b = 1.0f;
                float cc = 1.0f;
                if (d / sizeZ < 1.0f) cc = d / sizeZ;
                const float w = cc * upZ + (b * upY + a * upX);
                if (maxWeight <= w)
                    maxWeight = w;
                total = total + w;
                mean.x = c.x * w + mean.x;
                mean.y = c.y * w + mean.y;
                mean.z = c.z * w + mean.z;
            }
            if (total > 0.0099999998f)
            {
                const float inv2 = 1.0f / total;
                const float cx = mean.x * inv2;
                const float cy = mean.y * inv2;
                const float cz = inv2 * mean.z;
                Vec3 at;
                at.x = m[4] * cy + m[0] * cx + m[8] * cz;
                at.y = m[9] * cz + (m[5] * cy + m[1] * cx);
                at.z = cz * m[10] + (cy * m[6] + cx * m[2]);
                Vec3 accel;
                accel.x = 0.0f;
                accel.y = -g * (maxWeight * floaterMod);
                accel.z = 0.0f;
                node->addAccelerationAtRelativePosition(at, accel);       // +0x94
            }
        }
    }

    // 8.
    m_isIntersectingTerrain = intersecting;
    m_intersectingTerrainPoint = adjustMean;
#endif
}

// Applies accumulated contacts and positional correction, then clears the contact state.
// Spring wheels only correct position; their spring supplies impulses. Child corrections move the root.
// Preserve hard-push accounting, impulse weighting and effect-record selection, including the second
// effect arm's writes to record zero. [PLATFORM] call the two-argument ISound::playAt through its
// typed interface: overload slot order differs between MSVC and Itanium.
void ResponsePhysics::solveImpulse(IPhysicsNode* node)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x08365AE0..0x083668A1. Float scratch stores do not replace the live x87 values.
    using namespace response_arithmetic;
    typedef object_detail::LayoutAccess L;
    if (!m_enabled) return;
    m_hardPush=0;
    const std::uint32_t levelBits=static_cast<std::uint32_t>(m_pushLevel)-1u;
    int level; std::memcpy(&level,&levelBits,sizeof(level));
    m_pushLevel=level < -1 ? -1 : level >= 4 ? 3 : level;
    if (m_contactCount>0 && L::objectTemplate(getObject())->getClassID()==CID_SpringTemplate) {
        wheelNormal(m_averageNormal);
        const float* direction=s_wheelAdjustAlongNormal==1 ? &m_averageNormal.x :
            getRootParent(m_object)->getAbsoluteTransformation().m+4;
        const Vector live=wheelAdjust(m_positionalAdjusts,m_rootPositionalAdjusts,direction);
        Vec3 adjust=stored(live);
        if (isNaN(live.x) || isNaN(live.y) || isNaN(live.z) ||
            live.x!=wide(0) || live.y!=wide(0) || live.z!=wide(0)) {
            const Vec3& position=node->getAbsolutePosition();
            adjust.x=store(add(wide(position.x),wide(adjust.x)));
            adjust.y=store(add(wide(position.y),wide(adjust.y)));
            adjust.z=store(add(wide(position.z),wide(adjust.z)));
            node->setAbsolutePosition(adjust);
        }
    } else {
        Vec3 adjust{store(wide(m_positionalAdjusts.x)),store(wide(m_positionalAdjusts.y)),
            store(wide(m_positionalAdjusts.z))};
        if (!(adjust.x==0 && adjust.z==0 && adjust.y==0)) {
            if (gameLogic->isServer()==true) {
                const Real length=squaredXYZ(load(adjust));
                if (greater(length,mul(wide(s_hardPushAdjust),wide(s_hardPushAdjust))))
                    m_pushLevel=increment(increment(m_pushLevel));
                const Real peak=wide(m_peakAdjustSq);
                const Real maximum=!greater(peak,length) ? length : peak;
                if (m_pushLevel>=s_hardPushLevel)
                    m_hardPush=store(mul(sub(root(maximum),wide(s_hardPushAdjust)),wide(s_hardPushScale)));
                m_peakAdjustSq=store(maximum);
            }
            IObject* const object=getObject();
            IObject* const rootObject=getRootParent(getObject());
            if (object!=rootObject)
                node=static_cast<IPhysicsNode*>(L::physicsNode(getRootParent(getObject())));
            const Vec3& position=node->getAbsolutePosition();
            adjust.x=store(add(wide(position.x),wide(adjust.x)));
            adjust.y=store(add(wide(position.y),wide(adjust.y)));
            adjust.z=store(add(wide(position.z),wide(adjust.z)));
            node->setAbsolutePosition(adjust);
            const int count=static_cast<int>(m_contacts.size());
            float total=0;
            for (int i=0;i<count;++i) {
                const Real speed=wide(m_contacts[i].normalSpeed);
                total=store(add(greater(speed,wide(0)) ? speed : wide(0),wide(total)));
            }
            if (total>0.000099999997f) total=store(div(wide(1),wide(total)));
            for (int i=0;i<count;++i) {
                const Contact& c=m_contacts[i];
                const Vec3 impulse=contactImpulse(c.negativeSpeed,c.normal,c.normalSpeed,total,
                    c.elasticity,c.friction,s_frictionScale,s_elasticityScale,s_maxImpulseSq);
                node->addRelativeImpulse(c.position,impulse);
            }
            if (node->getShouldGravityCompensateOnContact() && count>=s_contactsForHasContact)
                node->setHasContact(true);
            m_contactCount=0;
            zero(m_averageNormal); zero(m_averageSpeed); zero(m_averagePosition);
        }
    }
    zero(m_positionalAdjusts); zero(m_rootPositionalAdjusts); zero(m_speedAdjusts);
    m_contacts.resize(0);
    if (m_effect0.active==1) {
        const IObjectTemplate* const effect=static_cast<const IObjectTemplate*>(
            static_cast<MaterialManager*>(materialManager)->getEffectTemplate(
                static_cast<unsigned>(m_effect0.id0),static_cast<unsigned>(m_effect0.id1),0));
        if (effect) {
            playCollisionEffect(m_effect0.position,effect,m_effect0.normal,m_effect0.direction);
            m_effect0.active=2;
        }
    }
    if (m_effect1.active==1) {
        const int id=m_effect1.id0;
        if (id!=61 && id!=67) {
            ISound* const sound=static_cast<ISound*>(static_cast<MaterialManager*>(materialManager)->getSound(
                static_cast<unsigned>(id),static_cast<unsigned>(m_effect1.id1),0,true));
            if (sound) {
                sound->setSoundFlags(1);
                const Vec3 at{store(add(mul(wide(m_effect1.normal.x),wide(0.050000001f)),wide(m_effect1.position.x))),
                    store(add(mul(wide(m_effect1.normal.y),wide(0.050000001f)),wide(m_effect1.position.y))),
                    store(add(mul(wide(0.050000001f),wide(m_effect1.normal.z)),wide(m_effect1.position.z)))};
                sound->playAt(at,1);
                m_effect1.active=2;
            }
            const IObjectTemplate* const effect=static_cast<const IObjectTemplate*>(
                static_cast<MaterialManager*>(materialManager)->getEffectTemplate(
                    static_cast<unsigned>(m_effect1.id0),static_cast<unsigned>(m_effect1.id1),0));
            if (effect) {
                playCollisionEffect(m_effect1.position,effect,m_effect1.normal,m_effect1.direction);
                m_effect0.active=2;
            }
        }
    }
#else
    typedef object_detail::LayoutAccess L;
    using namespace bf2x87;
    using bf2x87::abs;
    using bf2x87::div;

    if (!m_enabled)
        return;

    m_hardPush = 0.0f;
    int level = static_cast<int>(static_cast<unsigned int>(m_pushLevel) - 1u);
    m_pushLevel = level;
    int clamped = -1;
    if (level >= -1)
    {
        clamped = level;
        if (level >= 4)
            clamped = 3;
    }
    m_pushLevel = clamped;

    if (m_contactCount > 0 &&
        L::objectTemplate(getObject())->getClassID() == CID_SpringTemplate)
    {
        // 1. a wheel
        // BF2.exe 6E6D03 -> 4639B0 / dedicated PE 69AF70 -> 45BFA0;
        // ELF 836663D..83666E8 retains nn but spills nn-1 for the epsilon test.
        Real nn = add(add(mul(m_averageNormal.y, m_averageNormal.y), mul(m_averageNormal.x, m_averageNormal.x)),
                      mul(m_averageNormal.z, m_averageNormal.z));
#if !DEDICATED || defined(_WIN32)
        nn = wide(store(nn));
        const Real unitDifference = sub(nn, 1.0f);
#else
        const Real unitDifference = wide(store(sub(nn, 1.0f)));
#endif
        if (!(abs(unitDifference) < wide(FLT_EPSILON)))
        {
            if (abs(nn) < wide(FLT_EPSILON))
            {
                m_averageNormal.x = 0.0f;
                m_averageNormal.y = 1.0f;
                m_averageNormal.z = 0.0f;
            }
            else
            {
                const Real inv = div(1.0f, squareRoot(nn));
                m_averageNormal.x = store(mul(inv, m_averageNormal.x));
                m_averageNormal.y = store(mul(m_averageNormal.y, inv));
                m_averageNormal.z = store(mul(m_averageNormal.z, inv));
            }
        }
        const float* dir;
        if (s_wheelAdjustAlongNormal == 1)
            dir = &m_averageNormal.x;
        else
            dir = getRootParent(m_object)->getAbsoluteTransformation().m + 4;   // row 1: up
        // BF2.exe 6E6D48..6E6D84 / dedicated PE 69AFA8..69AFE4 use y+z+x;
        // ELF 836671B..8366784 uses y+x+z for P and x+y+z for R.
#if !DEDICATED || defined(_WIN32)
        const Real p = add(add(mul(m_positionalAdjusts.y, dir[1]), mul(m_positionalAdjusts.z, dir[2])),
                           mul(m_positionalAdjusts.x, dir[0]));
        const Real r = add(add(mul(m_rootPositionalAdjusts.y, dir[1]), mul(m_rootPositionalAdjusts.z, dir[2])),
                           mul(m_rootPositionalAdjusts.x, dir[0]));
#else
        const Real p = add(add(mul(m_positionalAdjusts.y, dir[1]), mul(m_positionalAdjusts.x, dir[0])),
                           mul(m_positionalAdjusts.z, dir[2]));
        const Real r = add(add(mul(m_rootPositionalAdjusts.x, dir[0]), mul(m_rootPositionalAdjusts.y, dir[1])),
                           mul(m_rootPositionalAdjusts.z, dir[2]));
#endif
        Real t = sub(p, r);
        if (!(wide(1.0f) > t))
            t = 1.0f;
        if (t < wide(0.0f))
            t = 0.0f;
        const Real ax = mul(dir[0], t), ay = mul(dir[1], t), az = mul(dir[2], t);
        Vec3 adjust;
        adjust.x = store(ax);
        adjust.y = store(ay);
        adjust.z = store(az);
#if !DEDICATED || defined(_WIN32)
        if (adjust.x != 0.0f || adjust.y != 0.0f || adjust.z != 0.0f)
#else
        if (ax != wide(0.0f) || ay != wide(0.0f) || az != wide(0.0f))
#endif
        {
            const Vec3& p = node->getAbsolutePosition();                  // +0x48
            Vec3 moved;
            moved.x = p.x + adjust.x;
            moved.y = p.y + adjust.y;
            moved.z = p.z + adjust.z;
            node->setAbsolutePosition(moved);                             // +0x4C
        }
    }
    else
    {
        // 2. a hull
        Vec3 adjust = m_positionalAdjusts;
        if (!(adjust.x == 0.0f && adjust.z == 0.0f && adjust.y == 0.0f))
        {
            if (gameLogic->isServer() == true)
            {
#if !DEDICATED || defined(_WIN32)
                const Real adjustSq = add(add(mul(adjust.y, adjust.y), mul(adjust.x, adjust.x)), mul(adjust.z, adjust.z));
#else
                const Real adjustSq = add(add(mul(adjust.x, adjust.x), mul(adjust.y, adjust.y)), mul(adjust.z, adjust.z));
#endif
                if (adjustSq > mul(s_hardPushAdjust, s_hardPushAdjust))
                    m_pushLevel += 2;
                Real peak = wide(m_peakAdjustSq);
                if (m_pushLevel >= s_hardPushLevel)
                {
                    Real p = peak;
#if !DEDICATED || defined(_WIN32)
                    if (adjustSq > peak)
#else
                    if (!(peak > adjustSq))
#endif
                        p = adjustSq;
                    m_hardPush = store(mul(sub(squareRoot(p), s_hardPushAdjust), s_hardPushScale));
                }
#if !DEDICATED || defined(_WIN32)
                if (adjustSq > peak)
#else
                if (!(peak > adjustSq))
#endif
                    peak = adjustSq;
                m_peakAdjustSq = store(peak);
            }
#if !DEDICATED || defined(_WIN32)
            const IObject* const root = getRootParent(getObject());
            const IObject* const object = getObject();
#else
            const IObject* const object = getObject();
            const IObject* const root = getRootParent(getObject());
#endif
            if (object != root)
                node = static_cast<IPhysicsNode*>(L::physicsNode(getRootParent(getObject())));
            const Vec3& p = node->getAbsolutePosition();
            Vec3 moved;
            moved.x = p.x + adjust.x;
            moved.y = p.y + adjust.y;
            moved.z = p.z + adjust.z;
            node->setAbsolutePosition(moved);

            const int count = static_cast<int>(m_contacts.size());
            // BF2.exe 6E6FAA..6E70CE / dedicated PE 69B20A..69B32E retain
            // the sum and first reciprocal; ELF 8365CD0..8365D17 stores each addition.
            Real total = wide(0.0f);
            for (int i = 0; i < count; ++i)
            {
                float w = m_contacts[i].normalSpeed;
#if !DEDICATED || defined(_WIN32)
                if (w < 0.0f)
#else
                if (!(w > 0.0f))
#endif
                    w = 0.0f;
                total = add(w, total);
#if DEDICATED && !defined(_WIN32)
                total = wide(store(total));
#endif
            }
            Real inv = total;
            if (total > wide(0.000099999997f))
                inv = div(1.0f, total);
            const float invStored = store(inv);
#if DEDICATED && !defined(_WIN32)
            inv = wide(invStored);
#endif

            for (int i = 0; i < count; ++i)
            {
                const Contact& c = m_contacts[i];
                float w = c.normalSpeed;
#if !DEDICATED || defined(_WIN32)
                if (w < 0.0f)
#else
                if (!(w > 0.0f))
#endif
                    w = 0.0f;
                Real vx = mul(mul(c.negativeSpeed.x, w), inv);
                Real vy = mul(mul(c.negativeSpeed.y, w), inv);
#if !DEDICATED || defined(_WIN32)
                Real vz = mul(store(mul(c.negativeSpeed.z, w)), inv);
#if !DEDICATED
                const Real s = wide(store(mul(mul(w, c.normalSpeed), inv)));
#else
                // Dedicated PE 69B2F7..69B2FC multiplies w by inv first;
                // BF2.exe 6E714B..6E714E multiplies w by normalSpeed first.
                const Real s = wide(store(mul(mul(w, inv), c.normalSpeed)));
#endif
#else
                Real vz = mul(mul(c.negativeSpeed.z, w), inv);
                const Real s = mul(mul(w, c.normalSpeed), inv);
#endif
                const Vec3 v = {store(vx), store(vy), store(vz)};
                Vec3 tangent;
#if !DEDICATED || defined(_WIN32)
                const Real tx = sub(v.x, mul(c.normal.x, s));
                const Real ty = sub(v.y, mul(c.normal.y, s));
                const Real tz = sub(v.z, store(mul(c.normal.z, s)));
                const Real tangentSq = add(add(mul(tz, tz), mul(ty, ty)), mul(store(tx), store(tx)));
#else
                const Real tx = sub(vx, mul(c.normal.x, s));
                const Real ty = sub(vy, mul(c.normal.y, s));
                const Real tz = sub(vz, mul(c.normal.z, s));
                const Real tangentSq = add(mul(tz, tz), add(mul(ty, ty), mul(tx, tx)));
#endif
                tangent = {store(tx), store(ty), store(tz)};
                float friction = c.friction;
                if (!(tangentSq > wide(0.001f)))
                {
                    tangent.x = tangent.y = tangent.z = 0.0f;
                }
                else
                {
                    const Real it = div(1.0f, squareRoot(tangentSq));
                    tangent.x = store(mul(tangent.x, it));
#if !DEDICATED || defined(_WIN32)
                    // BF2.exe 6E71BD..6E71CE / dedicated PE 69B36F..69B380:
                    // x reloads its float store, y/z still occupy registers.
                    tangent.y = store(mul(ty, it));
                    tangent.z = store(mul(it, tz));
#else
                    tangent.y = store(mul(tangent.y, it));
                    tangent.z = store(mul(it, tangent.z));
#endif
                    Vec3 vn = v;
                    Real vv = add(add(mul(v.x, v.x), mul(v.y, v.y)), mul(v.z, v.z));
#if !DEDICATED || defined(_WIN32)
                    vv = wide(store(vv));
                    const Real difference = sub(vv, 1.0f);
#else
                    const Real difference = wide(store(sub(vv, 1.0f)));
#endif
                    if (!(abs(difference) < wide(FLT_EPSILON)))
                    {
                        if (!(abs(vv) < wide(FLT_EPSILON)))
                        {
                            const Real iv = div(1.0f, squareRoot(vv));
                            vn.x = store(mul(vn.x, iv));
                            vn.y = store(mul(vn.y, iv));
                            vn.z = store(mul(iv, vn.z));
                        }
                        else
                        {
                            vn.x = vn.y = vn.z = 0.0f;
                        }
                    }
#if !DEDICATED || defined(_WIN32)
                    const Real d = add(add(mul(c.normal.z, vn.z), mul(c.normal.y, vn.y)), mul(c.normal.x, vn.x));
#else
                    const Real d = add(add(mul(c.normal.x, vn.x), mul(c.normal.y, vn.y)), mul(c.normal.z, vn.z));
#endif
                    friction = store(mul(mul(sub(1.0f, mul(mul(d, d), d)), friction), s_frictionScale));
                }
                const Real scale = mul(add(mul(c.elasticity, s_elasticityScale), 1.0f), s);
                Vec3 impulse;
                Real ix = add(mul(friction, tangent.x), c.normal.x);
                Real iy = add(mul(friction, tangent.y), c.normal.y);
                Real iz = add(mul(friction, tangent.z), c.normal.z);
#if !DEDICATED || defined(_WIN32)
                ix = wide(store(ix));
                iz = wide(store(add(store(mul(friction, tangent.z)), c.normal.z)));
#endif
                ix = mul(ix, scale); iy = mul(iy, scale); iz = mul(iz, scale);
                impulse = {store(ix), store(iy), store(iz)};
#if !DEDICATED || defined(_WIN32)
                const Real impulseSq = add(add(mul(impulse.z, impulse.z), mul(impulse.y, impulse.y)), mul(impulse.x, impulse.x));
#else
                const Real impulseSq = add(add(mul(iy, iy), mul(ix, ix)), mul(iz, iz));
#endif
                if (impulseSq > mul(s_maxImpulseSq, s_maxImpulseSq))
                {
                    const Real k = squareRoot(div(s_maxImpulseSq, impulseSq));
                    impulse.x = store(mul(impulse.x, k));
                    impulse.y = store(mul(impulse.y, k));
                    impulse.z = store(mul(k, impulse.z));
                }
                node->addRelativeImpulse(c.position, impulse);            // +0x160
                inv = wide(invStored);
            }
            if (node->getShouldGravityCompensateOnContact() && count >= s_contactsForHasContact)   // +0x1A0
                node->setHasContact(true);                                // +0x1A4
            m_contactCount = 0;
            m_averageNormal.x = m_averageNormal.y = m_averageNormal.z = 0.0f;
            m_averageSpeed.x = m_averageSpeed.y = m_averageSpeed.z = 0.0f;
            m_averagePosition.x = m_averagePosition.y = m_averagePosition.z = 0.0f;
        }
    }

    // 3.
    m_positionalAdjusts.x = m_positionalAdjusts.y = m_positionalAdjusts.z = 0.0f;
    m_rootPositionalAdjusts.x = m_rootPositionalAdjusts.y = m_rootPositionalAdjusts.z = 0.0f;
    m_speedAdjusts.x = m_speedAdjusts.y = m_speedAdjusts.z = 0.0f;
    m_contacts.resize(0);

    // 4. the effects
    // (fx_impact): the template the test fetched is what is handed on, not
    // a null. ELF 0x83663CD..0x8366402 keeps getEffectTemplate's eax in edx and stores it as the
    // second argument ([esp+8]); BF2.exe 0x6E73DA..0x6E73F9 pushes the same eax. The literal 0 was
    // invisible while the callee was the server's empty body - the client body spawns it.
    MaterialManager* const materials = static_cast<MaterialManager*>(materialManager);
    if (m_effect0.active == 1)
    {
        const IObjectTemplate* const effectTemplate = static_cast<const IObjectTemplate*>(
            materials->getEffectTemplate(static_cast<unsigned int>(m_effect0.id0),
                                         static_cast<unsigned int>(m_effect0.id1), 0));   // +0x5C
        if (effectTemplate)
        {
            playCollisionEffect(m_effect0.position, effectTemplate, m_effect0.normal,
                                m_effect0.direction);                           // BF2.exe 0x6E5EF0
            m_effect0.active = 2;
        }
    }
    if (m_effect1.active == 1)
    {
        const int id0 = m_effect1.id0;
        if (id0 != 61 && id0 != 67)
        {
            ISound* const sound = static_cast<ISound*>(
                materials->getSound(static_cast<unsigned int>(id0),
                                    static_cast<unsigned int>(m_effect1.id1), 0, true));
            if (sound)
            {
                sound->setSoundFlags(1);                                  // slot +0x08 on both ports
                Vec3 at;
                at.x = store(add(mul(m_effect1.normal.x, 0.050000001f), m_effect1.position.x));
                at.y = store(add(mul(m_effect1.normal.y, 0.050000001f), m_effect1.position.y));
#if !DEDICATED || defined(_WIN32)
                at.z = store(add(store(mul(0.050000001f, m_effect1.normal.z)), m_effect1.position.z));
#else
                at.z = store(add(mul(0.050000001f, m_effect1.normal.z), m_effect1.position.z));
#endif
                sound->playAt(at, 1);                                     // ELF +0x1C, PE +0x18
                m_effect1.active = 2;
            }
            // The same correction: the template goes on (ELF 0x8366351..0x8366393 edx -> [esp+8];
            // BF2.exe 0x6E74AC..0x6E74E3 re-reads id0/id1 from the record and pushes eax).
            const IObjectTemplate* const effectTemplate = static_cast<const IObjectTemplate*>(
                materials->getEffectTemplate(static_cast<unsigned int>(id0),
                                             static_cast<unsigned int>(m_effect1.id1), 0));
            if (effectTemplate)
            {
                playCollisionEffect(m_effect1.position, effectTemplate, m_effect1.normal,
                                    m_effect1.direction);
                m_effect0.active = 2;                                     // as shipped
            }
        }
    }
#endif
}

// Friction tuning values; flattened pointer pairs and descriptive names are [CHOSEN].
namespace {
float s_slidingFrictionFactor   = 0.80000001f;
float s_grippingFrictionFactor  = 1.2f;
float s_carFrictionScale        = 1.0f;
float s_frictionForceScale      = 1.0f;
int   s_normalPowerExtra        = 3;
float s_lateralAmplification    = 5.0f;
float s_uphillDriveReduction    = 1.0f;
float s_slopeDriveGain          = 1.0f;
int   s_normaliseSlipBySpeed    = 0;
float s_firstGearSlopeTorqueMod = 0.0f;
bool  s_projectTrackForce       = false;

// The GCC-inlined Vec3::normalize the friction bodies use: untouched within FLT_EPSILON of unit
// length, zero within FLT_EPSILON of zero length.
inline void normalizeInPlace(float& x, float& y, float& z)
{
    const float lengthSq = y * y + x * x + z * z;
    if (fabsf(lengthSq - 1.0f) >= FLT_EPSILON)
    {
        if (fabsf(lengthSq) >= FLT_EPSILON)
        {
            const float inv = 1.0f / sqrtf(lengthSq);
            x = x * inv;
            y = y * inv;
            z = inv * z;
        }
        else
        {
            x = y = z = 0.0f;
        }
    }
}

// The component of v along n - zero when n is degenerate (|n|^2 within FLT_EPSILON of zero).
inline void alongNormal(const Vec3& v, const Vec3& n, Vec3& out)
{
    const float nn = n.y * n.y + n.x * n.x + n.z * n.z;
    if (FLT_EPSILON < fabsf(nn))
    {
        const float k = (v.z * n.z + v.y * n.y + v.x * n.x) / nn;
        out.x = n.x * k;
        out.y = n.y * k;
        out.z = n.z * k;
    }
    else
    {
        out.x = out.y = out.z = 0.0f;
    }
}

// Scale v down onto the sphere of radius |limit| when it is longer than that and not negligible.
// The two-test shape every clamp in addFriction uses; returns whether it scaled.
inline bool clampLength(Vec3& v, float limit)
{
    const float lengthSq = v.z * v.z + v.y * v.y + v.x * v.x;
    if (lengthSq <= limit * limit || lengthSq <= 0.0000010000001f)
        return false;
    const float k = fabsf(limit) / sqrtf(lengthSq);
    v.x = v.x * k;
    v.y = v.y * k;
    v.z = k * v.z;
    return true;
}

inline Vec3 collisionAdd(const Vec3& a, const Vec3& b)
{
    Vec3 out;
    out.x = a.x + b.x;
    out.y = a.y + b.y;
    out.z = a.z + b.z;
    return out;
}

inline Vec3 collisionSubtract(const Vec3& a, const Vec3& b)
{
    Vec3 out;
    out.x = a.x - b.x;
    out.y = a.y - b.y;
    out.z = a.z - b.z;
    return out;
}

inline Vec3 collisionScale(const Vec3& v, float scale)
{
    Vec3 out;
    out.x = v.x * scale;
    out.y = v.y * scale;
    out.z = scale * v.z;
    return out;
}

inline float collisionDot(const Vec3& a, const Vec3& b)
{
    return a.z * b.z + a.y * b.y + a.x * b.x;
}

inline float collisionLengthSq(const Vec3& v)
{
    return v.z * v.z + v.y * v.y + v.x * v.x;
}

inline Vec3 collisionRotate(const Mat4& transform, const Vec3& v)
{
    Vec3 out;
    out.x = transform.m[4] * v.y + transform.m[0] * v.x + transform.m[8] * v.z;
    out.y = transform.m[9] * v.z + transform.m[5] * v.y + transform.m[1] * v.x;
    out.z = v.z * transform.m[10] + v.y * transform.m[6] + v.x * transform.m[2];
    return out;
}

inline Vec3 collisionTransformPoint(const Mat4& transform, const Vec3& v)
{
    Vec3 out = collisionRotate(transform, v);
    out.x = out.x + transform.m[12];
    out.y = out.y + transform.m[13];
    out.z = out.z + transform.m[14];
    return out;
}

inline Vec3 collisionTranslation(const Mat4& transform)
{
    Vec3 out;
    out.x = transform.m[12];
    out.y = transform.m[13];
    out.z = transform.m[14];
    return out;
}

inline Vec3 collisionRow(const Mat4& transform, int row)
{
    Vec3 out;
    const int offset = row * 4;
    out.x = transform.m[offset];
    out.y = transform.m[offset + 1];
    out.z = transform.m[offset + 2];
    return out;
}

inline void collisionNormalize(Vec3& v)
{
    normalizeInPlace(v.x, v.y, v.z);
}

// Store exactly the one-word WeakPtr control block used by ResponsePhysics::m_sharedF4. The
// temporary returned by getWeakPtr owns one reference; retain before replacing, then its dtor
// drops that temporary reference, matching the ELF's explicit inc / old dec / temporary dec.
inline void collisionAssignWeak(int*& destination, IObject* object)
{
    WeakPtr<IObject> weak = object->getWeakPtr();
    WeakPtr<IObject>::Ctrl* const incoming = weak.m_ctrl;
    if (incoming)
        ++incoming->refCount;
    if (destination && (*destination)-- == 1)
        ::operator delete(destination);
    destination = reinterpret_cast<int*>(incoming);
}

inline float collisionClampedShare(float share)
{
    if (share < s_minImpulseShare)
        return s_minImpulseShare;
    const float maximum = 1.0f - s_minImpulseShare;
    if (share > maximum)
        return maximum;
    return share;
}
} // namespace

// Runs mesh vertex, edge and tree-face tests after broad-phase rejection, then queues both impulses.
// Preserve mobile LOD selection, server death-material rays, sibling-first engine search, repeated
// virtual calls and same-order material arguments. The 16-byte face payload remains opaque.
void ResponsePhysics::checkObjectVsObject(IObject* object, IObject* other, float dt,
                                          bool treePassOnly)
{
#if DEDICATED && !defined(_MSC_VER)
#include "ResponseObjectCollision.inl"
#else
    typedef object_detail::LayoutAccess L;

    if (!m_enabled)
        return;

    IResponsePhysics* const response =
        static_cast<IResponsePhysics*>(L::responsePhysics(object));
    IResponsePhysics* const otherResponse =
        static_cast<IResponsePhysics*>(L::responsePhysics(other));
    if (otherResponse->getClassID() != CID_ResponsePhysics
        && otherResponse->getClassID() != CID_StaticResponsePhysics)
        return;
    if (!object->hasCollisionLod(1))
        return;

    IPhysicsNode* const rootNode =
        static_cast<IPhysicsNode*>(L::physicsNode(getRootParent(object)));
    IPhysicsNode* const otherRootNode =
        static_cast<IPhysicsNode*>(L::physicsNode(getRootParent(other)));
    IPhysicsNode* const otherNode = static_cast<IPhysicsNode*>(L::physicsNode(other));

    int otherLod = rootNode->getOtherCollisionLod();
    if (otherLod < 0)
        otherLod = 1;
    if (otherLod == 0 && (otherRootNode->getIsMobile() == true || otherNode->getIsMobile() == true))
        otherLod = 2;
    if (!other->hasCollisionLod(otherLod))
        return;

    const Mat4& otherTransform = other->getAbsoluteTransformation();
    const Mat4& otherInverse = other->getInvAbsoluteTransformation();

    if (!s_objectSpringTransformInitialised)
    {
        s_objectSpringTransform = Mat4::getIdentity();
        s_objectSpringTransformInitialised = true;
    }

    const unsigned int objectTemplateCid = object->getTemplate()->getClassID();
    const Mat4* objectTransform;
    if (objectTemplateCid == CID_SpringTemplate)
    {
        const Mat4& rootTransform = getRootParent(object)->getAbsoluteTransformation();
        s_objectSpringTransform.m[0] = rootTransform.m[0];
        s_objectSpringTransform.m[1] = rootTransform.m[1];
        s_objectSpringTransform.m[2] = rootTransform.m[2];
        s_objectSpringTransform.m[4] = rootTransform.m[4];
        s_objectSpringTransform.m[5] = rootTransform.m[5];
        s_objectSpringTransform.m[6] = rootTransform.m[6];
        s_objectSpringTransform.m[8] = rootTransform.m[8];
        s_objectSpringTransform.m[9] = rootTransform.m[9];
        s_objectSpringTransform.m[10] = rootTransform.m[10];
        const Vec3& position = object->getAbsolutePosition();
        s_objectSpringTransform.m[12] = position.x;
        s_objectSpringTransform.m[13] = position.y;
        s_objectSpringTransform.m[14] = position.z;
        objectTransform = &s_objectSpringTransform;
    }
    else
    {
        objectTransform = &object->getAbsoluteTransformation();
    }

    const bool responseIsStatic = response->getClassID() == CID_StaticResponsePhysics;
    const Vec3& rootVelocity = rootNode->getLinearIntegrationVelocity();
    const Vec3& otherRootVelocity = otherRootNode->getLinearIntegrationVelocity();
    Vec3 motion;
    motion.x = (rootVelocity.x - otherRootVelocity.x) * dt;
    motion.y = (rootVelocity.y - otherRootVelocity.y) * dt;
    motion.z = (rootVelocity.z - otherRootVelocity.z) * dt;

    const Vec3 rotatedCollisionOffset =
        collisionRotate(*objectTransform, rootNode->getCenterOfCollisionOffset());
    motion.x = motion.x - rotatedCollisionOffset.x;
    motion.y = motion.y - rotatedCollisionOffset.y;
    motion.z = motion.z - rotatedCollisionOffset.z;
    if (!responseIsStatic)
    {
        const Vec3& objectPosition = object->getAbsolutePosition();
        const Vec3& rootPosition = rootNode->getAbsolutePosition();
        motion.x = objectPosition.x - rootPosition.x + motion.x;
        motion.y = objectPosition.y - rootPosition.y + motion.y;
        motion.z = objectPosition.z - rootPosition.z + motion.z;
    }

    const Vec3& objectPosition = object->getAbsolutePosition();
    Vec3 previousPosition;
    previousPosition.x = objectPosition.x - motion.x;
    previousPosition.y = objectPosition.y - motion.y;
    previousPosition.z = objectPosition.z - motion.z;

    ICollisionMesh* const mesh = static_cast<ICollisionMesh*>(L::collisionMesh(object));
    unsigned int vertexCount = mesh->getVertexCount(1);
    if (!vertexCount)
        return;
    if (s_collectMeshVertexStats == 1)
    {
        ++s_meshQueryCount;
        s_meshVertexQueries += vertexCount;
    }

    IPhysicsNode* const objectNode = static_cast<IPhysicsNode*>(L::physicsNode(object));
    ICollisionMesh* const otherMesh = static_cast<ICollisionMesh*>(L::collisionMesh(other));
    Vec3 normal;
    normal.x = normal.y = normal.z = 0.0f;
    Vec3 hitPosition;
    hitPosition.x = hitPosition.y = hitPosition.z = 0.0f;
    float planeDistance;
    float alongDistance;
    int otherMaterial = 0;
    unsigned int faceInfoStorage[4];
    faceInfoStorage[0] = 0;                         // the other three dwords are not initialised
    CollisionFaceInfo* const faceInfo =
        reinterpret_cast<CollisionFaceInfo*>(faceInfoStorage);

    // The retail tiny-object correction occurs before the frame collision counter and changes
    // both this test's relative motion and the object's absolute position.
    if (objectNode->getIsMobile()
        && mesh->getBoundingRadius(1) < 0.30000001f
        && otherMesh->getDistance(otherLod, false, otherTransform, otherInverse,
                                  previousPosition, motion, normal, hitPosition,
                                  planeDistance, alongDistance, &otherMaterial, faceInfo,
                                  true, false))
    {
        Vec3 correctionDirection = motion;
        collisionNormalize(correctionDirection);
        Vec3 correction = collisionScale(correctionDirection, -alongDistance);
        motion = collisionSubtract(motion, correction);
        object->setAbsolutePosition(collisionSubtract(object->getAbsolutePosition(), correction));
    }

    ++collisionStatsData->unknown00;
    const bool otherResponseIsStatic =
        otherResponse->getClassID() == CID_StaticResponsePhysics;
    bool isParticle = false;
    if (objectTemplateCid == CID_ParticleTemplate
        || other->getTemplate()->getClassID() == CID_ParticleTemplate)
        isParticle = true;

    IResponsePhysics* const rootResponse = response->getRootResponse();
    IResponsePhysics* const otherRootResponse = otherResponse->getRootResponse();
    const unsigned int rootResponseCid = rootResponse->getClassID();
    const unsigned int otherRootResponseCid = otherRootResponse->getClassID();

    bool playerControlAgainstStatic = false;
    if (otherRootResponseCid == CID_StaticResponsePhysics && objectNode == rootNode)
    {
        IObject* const rootObject = getRootParent(object);
        playerControlAgainstStatic =
            rootObject->queryInterface(IID_IPlayerControlObject) != 0;
    }

    if (playerControlAgainstStatic && gameLogic->isServer() == true
        && getShouldTestDeathMaterial())
    {
        const Mat4& previousTransform = objectNode->getPrevTransformation();
        Vec3 start;
        start.x = previousTransform.m[12];
        start.y = previousTransform.m[13];
        start.z = previousTransform.m[14];
        Vec3 direction = collisionSubtract(object->getAbsolutePosition(), start);
        if (otherMesh->getDistance(otherLod, false, otherTransform, otherInverse,
                                   start, direction, normal, hitPosition,
                                   planeDistance, alongDistance, &otherMaterial, faceInfo,
                                   true, false) == true)
        {
            if (otherResponse->getClassID() != CID_StaticResponsePhysics
                && otherRootNode->getMass() > rootNode->getMass())
                collisionAssignWeak(m_sharedF4, other);

            const Vec3& zeroVector = Vec3::getZero();
            object->handleCollision(other, zeroVector, normal, zeroVector,
                                    666, 666, 0, 0);
            return;
        }
    }

    bool wholeObjectRay = false;
    if (responseIsStatic && vertexCount <= static_cast<unsigned int>(s_smallStaticVertexLimit)
        && !mesh->hasLod(4))
    {
        const float objectRadius = mesh->getBoundingRadius(1);
        if (otherMesh->getBoundingRadius(otherLod) * 0.5f > objectRadius)
        {
            wholeObjectRay = true;
            if (objectTemplateCid == CID_LadderTemplate)
                return;
        }
    }

    // The original is a guarded function-local vector at 0x8ABAAA0. Pass 0 fills rotation-only
    // vertices, pass 1 indexes the same storage with the mesh's u16 edge pairs.
    static std::vector<Vec3> transformedVertices;
    transformedVertices.clear();

    unsigned short syntheticFace[4] = { 0, 1, 2, 1 };
    Vec3 syntheticVertices[3];
    for (int i = 0; i != 3; ++i)
        syntheticVertices[i].x = syntheticVertices[i].y = syntheticVertices[i].z = 0.0f;

    const int firstMode = treePassOnly ? 2 : 0;
    for (int mode = firstMode; mode <= 2; ++mode)
    {
        const unsigned short* indexData = 0;
        const unsigned short* faceData = 0;
        const Vec3* vertices = 0;
        int iterationCount = 0;
        float treeRadius = 0.0f;
        Vec3 otherCollisionCentre;
        otherCollisionCentre.x = otherCollisionCentre.y = otherCollisionCentre.z = 0.0f;

        if (mode == 1)
        {
            if (!playerControlAgainstStatic || !s_enableEdgePushPass)
                continue;
            indexData = static_cast<const unsigned short*>(mesh->getEdgeIndexVector(1));
            iterationCount = mesh->getEdgeIndexVectorSize(1) / 2;
            faceData = static_cast<const unsigned short*>(mesh->getFaceVector(1));
            vertices = static_cast<const Vec3*>(mesh->getVertexVector(1));
            (void)faceData;
            (void)vertices;
        }
        else if (mode == 2)
        {
            if (otherNode != otherRootNode)
                continue;
            treeRadius = objectNode->getTreeCollisionRadius();
            if (!object->hasCollisionLod(4) && treeRadius <= 0.0f)
                continue;
            if (object->hasCollisionLod(4))
            {
                if (treeRadius < 0.0099999998f)
                    treeRadius = 0.30000001f;
                iterationCount = mesh->getFaceCount(4);
                faceData = static_cast<const unsigned short*>(mesh->getFaceVector(4));
                vertices = static_cast<const Vec3*>(mesh->getVertexVector(4));
            }
            else
            {
                if (!object->hasCollisionLod(1))
                    continue;
                iterationCount = 1;
                faceData = syntheticFace;
                const LocalBoundingBox* const box =
                    static_cast<const LocalBoundingBox*>(mesh->getBoundingBox(1));
                const float centreX = (box->m_max.x + box->m_min.x) * 0.5f;
                syntheticVertices[0].x = centreX;
                syntheticVertices[0].y = box->m_min.y;
                syntheticVertices[0].z = 0.0f;
                syntheticVertices[1].x = centreX;
                syntheticVertices[1].y = box->m_max.y;
                syntheticVertices[1].z = 0.0f;
                syntheticVertices[2].x = centreX + 0.050000001f;
                syntheticVertices[2].y = box->m_min.y;
                syntheticVertices[2].z = 0.0f;
                vertices = syntheticVertices;
            }
            otherCollisionCentre = collisionTransformPoint(
                otherTransform, otherRootNode->getCenterOfCollisionOffset());
        }
        else
        {
            iterationCount = static_cast<int>(vertexCount);
        }

        for (int iteration = 0; iteration < iterationCount; ++iteration)
        {
            Vec3 rayStart;
            rayStart.x = rayStart.y = rayStart.z = 0.0f;
            Vec3 rayDirection;
            rayDirection.x = rayDirection.y = rayDirection.z = 0.0f;
            Vec3 rotatedVertex;
            rotatedVertex.x = rotatedVertex.y = rotatedVertex.z = 0.0f;
            Vec3 treeContactPoint;
            treeContactPoint.x = treeContactPoint.y = treeContactPoint.z = 0.0f;
            float separatingFloor = 0.0f;

            if (mode == 2)
            {
                const unsigned short* const face = faceData + 4 * iteration;
                const Vec3 first = collisionTransformPoint(*objectTransform, vertices[face[0]]);
                Vec3 second = collisionTransformPoint(*objectTransform, vertices[face[1]]);
                const Vec3 planeAxis = collisionRow(otherTransform, 1);
                const float firstSide = collisionDot(
                    collisionSubtract(first, otherCollisionCentre), planeAxis);
                float secondSide = collisionDot(
                    collisionSubtract(second, otherCollisionCentre), planeAxis);
                if ((secondSide < 0.0f) == (firstSide < 0.0f))
                {
                    second = collisionTransformPoint(*objectTransform, vertices[face[2]]);
                    secondSide = collisionDot(
                        collisionSubtract(second, otherCollisionCentre), planeAxis);
                }
                if ((firstSide < 0.0f) == (secondSide < 0.0f))
                    continue;

                const float fraction = secondSide / (secondSide - firstSide);
                treeContactPoint.x = second.x + (first.x - second.x) * fraction;
                treeContactPoint.y = second.y + (first.y - second.y) * fraction;
                treeContactPoint.z = second.z + (first.z - second.z) * fraction;
                rayStart = collisionSubtract(treeContactPoint, motion);
                rotatedVertex = collisionSubtract(otherCollisionCentre, rayStart);
                rayDirection = motion;                 // the optional debug line uses this arm
            }
            else if (mode == 1)
            {
                // Its actual two edge casts occur after the shared optional debug-ray arm below.
                // rotatedVertex intentionally remains zero while that arm is constructed.
            }
            else
            {
                const Vec3* const sourceVertices =
                    static_cast<const Vec3*>(mesh->getVertexVector(1));
                rotatedVertex = collisionRotate(*objectTransform, sourceVertices[iteration]);
                transformedVertices.push_back(rotatedVertex);
            }

            if (mode != 2)
            {
                if (wholeObjectRay)
                {
                    rayStart = previousPosition;
                    rayDirection = collisionAdd(motion, rotatedVertex);
                }
                else if (vertexCount <= 3)
                {
                    const Vec3* const sourceVertices =
                        static_cast<const Vec3*>(mesh->getVertexVector(1));
                    const float halfHeight = fabsf(sourceVertices[0].y);
                    const Vec3 localUp = collisionRow(*objectTransform, 1);
                    rotatedVertex = collisionScale(localUp, halfHeight * -2.0f);
                    const Vec3 translation = collisionTranslation(*objectTransform);
                    if (iteration == 0)
                    {
                        rayStart = collisionAdd(translation,
                                                collisionScale(localUp, halfHeight));
                    }
                    else
                    {
                        rayStart = collisionAdd(
                            translation, collisionScale(localUp, halfHeight + 0.1f));
                        const Vec3 localForward = collisionRow(*objectTransform, 2);
                        if (iteration == 1)
                            rayStart = collisionAdd(rayStart,
                                                    collisionScale(localForward, 0.1f));
                        else
                            rayStart = collisionSubtract(rayStart,
                                                         collisionScale(localForward, 0.1f));
                    }

                    const Mat4& nodeTransform = rootNode->getAbsoluteTransformation();
                    const Vec3 offset = collisionSubtract(
                        collisionTranslation(*objectTransform), rootNode->getAbsolutePosition());
                    const Vec3 nodeRight = collisionRow(nodeTransform, 0);
                    const float side = collisionDot(offset, nodeRight);
                    if (side >= 0.5f)
                    {
                        rayStart = collisionSubtract(rayStart, collisionScale(nodeRight, 0.5f));
                        rotatedVertex = collisionAdd(rotatedVertex,
                                                     collisionScale(nodeRight, 0.5f));
                    }
                    else if (side <= -0.5f)
                    {
                        rayStart = collisionAdd(rayStart, collisionScale(nodeRight, 0.5f));
                        rotatedVertex = collisionSubtract(rotatedVertex,
                                                          collisionScale(nodeRight, 0.5f));
                    }
                    motion.x = motion.y = motion.z = 0.0f;
                    // ELF 0x8368CDE -> 0x83670B4/0x83670C1 and PE 0x69C3B3..0x69C405
                    // clear motion only. A non-static response still adds the wheel span;
                    // clearing the final ray loses tyre contact/friction on carrier decks.
                    rayDirection = responseIsStatic ? motion : collisionAdd(motion, rotatedVertex);
                }
                else if (responseIsStatic)
                {
                    rayStart = collisionAdd(rotatedVertex, previousPosition);
                    rayDirection = motion;
                }
                else
                {
                    rayStart = previousPosition;
                    rayDirection = collisionAdd(motion, rotatedVertex);
                }
            }

            if (s_drawObjectCollisionLines)
            {
                const Vec3 rayEnd = collisionAdd(rayStart, rayDirection);
                collisionManager->drawLine(rayStart, rayEnd, 0xFF00FF00u);
            }

            if (mode == 1)
            {
                const unsigned short firstIndex = indexData[2 * iteration];
                const unsigned short secondIndex = indexData[2 * iteration + 1];
                const Vec3* const first = &transformedVertices[firstIndex];
                const Vec3* const second = &transformedVertices[secondIndex];
                mesh->getMaterialForVertex(1, firstIndex);       // return discarded, as shipped

                Vec3 firstPoint;
                firstPoint.x = first->x + objectTransform->m[12];
                firstPoint.y = first->y + objectTransform->m[13];
                firstPoint.z = first->z + objectTransform->m[14];
                Vec3 secondPoint;
                secondPoint.x = second->x + objectTransform->m[12];
                secondPoint.y = second->y + objectTransform->m[13];
                secondPoint.z = second->z + objectTransform->m[14];
                const Vec3 edge = collisionSubtract(secondPoint, firstPoint);

                Vec3 firstNormal;
                firstNormal.x = firstNormal.y = firstNormal.z = 0.0f;
                Vec3 firstHit;
                firstHit.x = firstHit.y = firstHit.z = 0.0f;
                const bool firstDirectionHit = otherMesh->getDistance(
                    otherLod, false, otherTransform, otherInverse, firstPoint, edge,
                    firstNormal, firstHit, planeDistance, alongDistance, &otherMaterial, faceInfo,
                    true, false);

                Vec3 reverseEdge;
                reverseEdge.x = -edge.x;
                reverseEdge.y = -edge.y;
                reverseEdge.z = -edge.z;
                const bool reverseDirectionHit = otherMesh->getDistance(
                    otherLod, false, otherTransform, otherInverse, secondPoint, reverseEdge,
                    normal, hitPosition, planeDistance, alongDistance, &otherMaterial, faceInfo,
                    true, false);

                if (firstDirectionHit)
                {
                    if (reverseDirectionHit)
                    {
                        normal.x = firstNormal.x + normal.x;
                        normal.y = 0.0f;
                        normal.z = firstNormal.z + normal.z;
                        hitPosition.x = (firstHit.x + hitPosition.x) * 0.5f;
                        hitPosition.y = (firstHit.y + hitPosition.y) * 0.5f;
                        hitPosition.z = (firstHit.z + hitPosition.z) * 0.5f;
                        const float horizontalSq = normal.z * normal.z + normal.x * normal.x;
                        if (horizontalSq < s_edgeNormalFallback * s_edgeNormalFallback)
                            normal = collisionSubtract(collisionTranslation(*objectTransform),
                                                       hitPosition);
                        collisionNormalize(normal);
                    }
                    else
                    {
                        normal = firstNormal;
                        hitPosition = firstHit;
                    }
                    rootNode->addAccelerationAtAbsolutePosition(
                        hitPosition, collisionScale(normal, s_edgePushScale));
                }
                continue;
            }

            bool collisionFound;
            int ownMaterial;
            if (mode == 2)
            {
                Ray3 ray;
                ray.origin = rayStart;
                ray.direction = collisionAdd(motion, rotatedVertex);
                const LocalBoundingBox* const otherBox =
                    static_cast<const LocalBoundingBox*>(otherMesh->getBoundingBox(otherLod));
                collisionFound = otherBox->intersectRay(
                    ray, otherTransform, hitPosition, &normal);
                if (!collisionFound)
                    continue;

                // Tree contacts push only horizontally: the box-entry normal loses its vertical
                // component before it is normalized, so an entry through the box's top or bottom
                // face becomes the zero vector. ELF 0x83668B0 stores 0 to normal.y after
                // LocalBoundingBox::intersectRay (its g_drawCollisionLines arm only builds debug
                // line vectors); BF2.exe 0x6E8B14 and dedicated PE 0x69CCCF do the same before
                // their normalize call.
                normal.y = 0.0f;
                collisionNormalize(normal);
                normal.x = -normal.x;
                normal.y = -normal.y;
                normal.z = -normal.z;
                separatingFloor = collisionDot(
                    collisionSubtract(hitPosition, treeContactPoint), normal);
                if (fabsf(separatingFloor) > treeRadius)
                    continue;
                planeDistance = treeRadius - separatingFloor;
                alongDistance = planeDistance;

                IObject* const otherRootObject = getRootParent(other);
                if (otherRootObject)
                {
                    IArmorGLComp* const armor = static_cast<IArmorGLComp*>(
                        L::armorComponent(otherRootObject));
                    if (armor)
                        otherMaterial = armor->getDefaultMaterial();
                }
                if (object->hasCollisionLod(4))
                    ownMaterial = mesh->getMaterialForVertex(4, 0);
                else
                    ownMaterial = mesh->getMaterialForVertex(1, 0);
            }
            else
            {
                collisionFound = otherMesh->getDistance(
                    otherLod, false, otherTransform, otherInverse, rayStart, rayDirection,
                    normal, hitPosition, planeDistance, alongDistance, &otherMaterial, faceInfo,
                    true, false);
                if (!collisionFound)
                    continue;
                ownMaterial = mesh->getMaterialForVertex(1, iteration);
            }

            const Vec3& objectTangent = rootNode->getTangentSpeed(hitPosition);
            const Vec3& otherTangent = otherRootNode->getTangentSpeed(hitPosition);
            Vec3 relativeSpeed;
            relativeSpeed.x = objectTangent.x - otherTangent.x;
            relativeSpeed.y = objectTangent.y - otherTangent.y;
            relativeSpeed.z = objectTangent.z - otherTangent.z;

            if ((mode == 2 || s_rejectSeparatingHits == 1)
                && separatingFloor > collisionDot(relativeSpeed, normal))
                continue;
            const float penetration = planeDistance;
            const float speedSq = collisionLengthSq(relativeSpeed);

            if (speedSq > 0.1f || otherMaterial == 666)
            {
                if (otherResponse->getClassID() != CID_StaticResponsePhysics
                    && otherRootNode->getMass() > rootNode->getMass())
                    collisionAssignWeak(m_sharedF4, other);

                const Vec3 objectRelativeHit = collisionSubtract(
                    hitPosition, collisionTranslation(*objectTransform));
                const Vec3 objectReportedSpeed = collisionScale(
                    relativeSpeed, m_hardPush + 1.0f);
                const bool objectRejected = !object->handleCollision(
                    other, objectReportedSpeed, normal, objectRelativeHit,
                    ownMaterial, otherMaterial, 0, faceInfo);

                const Vec3 otherRelativeHit = collisionSubtract(
                    hitPosition, collisionTranslation(otherTransform));
                Vec3 otherReportedSpeed = collisionScale(
                    relativeSpeed, m_hardPush + 1.0f);
                otherReportedSpeed.x = -otherReportedSpeed.x;
                otherReportedSpeed.y = -otherReportedSpeed.y;
                otherReportedSpeed.z = -otherReportedSpeed.z;
                if (other->handleCollision(object, otherReportedSpeed, normal, otherRelativeHit,
                                           otherMaterial, ownMaterial, faceInfo, 0) != true
                    || objectRejected)
                    continue;
            }

            if (responseIsStatic)
                otherRootNode->setIsInAir(false);
            else if (otherResponseIsStatic)
                rootNode->setIsInAir(false);

            IResponsePhysics* effectResponse = otherRootResponse;
            if (rootResponseCid == CID_ResponsePhysics)
            {
                effectResponse = rootResponse;
                if (otherRootResponseCid == rootResponseCid)
                {
                    if (reinterpret_cast<uintptr_t>(otherRootResponse)
                        < reinterpret_cast<uintptr_t>(rootResponse))
                        effectResponse = otherRootResponse;
                }
            }

            const float effectSpeedSq = collisionLengthSq(relativeSpeed);
            const float objectEffectSpeed = objectNode->getHandleCollisionSpeed();
            const float otherEffectSpeed = otherNode->getHandleCollisionSpeed();
            if (effectSpeedSq >= objectEffectSpeed * objectEffectSpeed
                && effectSpeedSq >= otherEffectSpeed * otherEffectSpeed)
            {
                static_cast<ResponsePhysics*>(effectResponse)->addEffect(
                    ownMaterial, otherMaterial, relativeSpeed, effectSpeedSq,
                    hitPosition, normal);
            }

            float ownShare;
            float otherShare;
            if (rootNode->getIsSleeping())
            {
                ownShare = 0.0f;
                otherShare = -1.0f;
            }
            else if (otherRootNode->getIsSleeping())
            {
                ownShare = 1.0f;
                otherShare = 0.0f;
            }
            else
            {
                const float otherMass = otherRootNode->getMass();
                const float objectMass = rootNode->getMass();
                ownShare = otherMass / (otherRootNode->getMass() + objectMass);
                if (!isParticle)
                    ownShare = collisionClampedShare(ownShare);
                otherShare = ownShare - 1.0f;
            }

            float impulseOwnShare = ownShare;
            float impulseOtherShare = otherShare;
            float depthOwnShare = ownShare;
            float depthOtherShare = otherShare;
            if (!isParticle)
            {
                const float normalSpeed = collisionDot(normal, relativeSpeed);
                if (rootNode->getSleepiness() || responseIsStatic)
                {
                    if (!otherRootNode->getSleepiness() && !otherResponseIsStatic)
                    {
                        const float objectMass = rootNode->getMass();
                        const float impact = normalSpeed * -objectMass;
                        if (impact > otherRootNode->getMass() * s_collisionWakeMassFactor)
                        {
                            otherRootNode->setIsAwake();
                            const float otherMass = otherRootNode->getMass();
                            impulseOwnShare = collisionClampedShare(
                                otherMass / (objectMass + otherMass));
                            impulseOtherShare = impulseOwnShare - 1.0f;
                        }
                    }
                }
                else
                {
                    const float otherMass = otherRootNode->getMass();
                    const float impact = normalSpeed * -otherMass;
                    if (impact > rootNode->getMass() * s_collisionWakeMassFactor)
                    {
                        rootNode->setIsAwake();
                        const float objectMass = rootNode->getMass();
                        impulseOwnShare = collisionClampedShare(
                            otherMass / (objectMass + otherMass));
                        impulseOtherShare = impulseOwnShare - 1.0f;
                    }
                }

                if (fabsf(normalSpeed) > s_equalShareNormalSpeed
                    && !responseIsStatic && !otherResponseIsStatic)
                {
                    depthOwnShare = 0.5f;
                    depthOtherShare = -0.5f;
                }
            }

            if (rootNode->getIsPlatformPhysics())
                impulseOwnShare = 0.0f;
            if (otherRootNode->getIsPlatformPhysics())
                impulseOtherShare = 0.0f;

            if (fabsf(impulseOwnShare) > FLT_EPSILON)
            {
                const Vec3 relativeHit = collisionSubtract(
                    hitPosition, collisionTranslation(*objectTransform));
                response->impulseOn(relativeHit,
                                    collisionScale(relativeSpeed, impulseOwnShare), normal,
                                    penetration * depthOwnShare, ownMaterial, otherMaterial);
            }
            if (fabsf(impulseOtherShare) > FLT_EPSILON)
            {
                const Vec3 relativeHit = collisionSubtract(
                    hitPosition, collisionTranslation(otherTransform));
                otherResponse->impulseOn(relativeHit,
                                         collisionScale(relativeSpeed, impulseOtherShare), normal,
                                         penetration * depthOtherShare,
                                         ownMaterial, otherMaterial);
            }
        }
    }
#endif
}

// Returns signed friction from slip magnitude: linear rise to one at peakAt, then
// a fall toward minDynamic at slip one, floored at minDynamic.
bf2x87::Real frictionCurve(float slip, float peakAt, float minDynamic)
{
    using namespace bf2x87;
    using bf2x87::abs;
    using bf2x87::div;
    float sign = 1.0f;
    if (!(slip > 0.0f))
    {
        sign = 0.0f;
        if (slip < 0.0f)
            sign = -1.0f;
    }
    const Real magnitude = abs(wide(slip));
    Real value;
    // BF2.exe 6E3BEE / dedicated PE 69881E / ELF 836B0DE:
    // unordered selects the falling arm as well.
    if (!(wide(peakAt) >= magnitude))
    {
        value = add(mul(div(sub(1.0f, minDynamic), sub(peakAt, 1.0f)),
                        sub(magnitude, 1.0f)), minDynamic);
#if !DEDICATED || defined(_WIN32)
        if (value <= minDynamic)
#else
        if (!(value > wide(minDynamic)))
#endif
            value = minDynamic;
    }
    else
    {
        value = div(magnitude, peakAt);
    }
    return mul(value, sign);
}

// Returns wheel torque from gravity projected onto the contact plane and forward axis,
// scaled by radius and massTerm.
bf2x87::Real computeSlopeTorque(const Vec3& normal, const Vec3& forward, float radius, float massTerm)
{
    using namespace bf2x87;
    using bf2x87::div;
    // BF2.exe 6E3EA0 / dedicated PE 698AD0 / ELF 836B420.
    const Real g = mul(static_cast<IPhysicsSystem*>(basicPhysicsSystem)->getGravity(), massTerm);
#if !DEDICATED || defined(_WIN32)
    const Real along = add(add(mul(g, normal.y), mul(normal.z, 0.0f)), mul(normal.x, 0.0f));
    const Real x = -mul(normal.x, along);
    const float y = store(mul(normal.y, along));
    const float z = store(mul(normal.z, along));
    return mul(add(add(mul(-wide(z), forward.z), mul(sub(g, y), forward.y)),
                   mul(store(x), forward.x)), radius);
#else
    const Real along = add(add(mul(g, normal.y), mul(normal.x, 0.0f)), mul(normal.z, 0.0f));
    return mul(add(add(mul(sub(g, mul(normal.y, along)), forward.y),
                       mul(sub(0.0f, mul(normal.x, along)), forward.x)),
                   mul(sub(0.0f, mul(normal.z, along)), forward.z)), radius);
#endif
}

// world::addTorque(float, float) - 0x836B490, 11 B.
float addTorque(float a, float b)
{
    return b + a;
}

namespace {
struct WheelVector
{
    bf2x87::Real x, y, z;
    Vec3 stored() const { return {bf2x87::store(x), bf2x87::store(y), bf2x87::store(z)}; }
};

// BF2.exe 5CA2D0 / dedicated PE 569AC0; ELF inlines this at
// 836B56E..836B60E, 836BF10 and 836C322. The ELF epsilon test uses a float spill.
WheelVector wheelProjection(WheelVector v, const Vec3& n)
{
    using namespace bf2x87;
    using bf2x87::abs;
    using bf2x87::div;
    const Real nn = add(add(mul(n.x, n.x), mul(n.y, n.y)), mul(n.z, n.z));
#if !DEDICATED || defined(_WIN32)
    const Real test = abs(nn);
    const Real dot = add(add(mul(v.x, n.x), mul(v.z, n.z)), mul(v.y, n.y));
#else
    const Real test = abs(wide(store(nn)));
    const Real dot = add(add(mul(v.y, n.y), mul(v.x, n.x)), mul(v.z, n.z));
#endif
    // BF2.exe 5CA300 TEST AH,41 / JP and ELF UCOMISS / JB project unordered lengths.
    if (test <= wide(FLT_EPSILON))
        return {wide(0.0f), wide(0.0f), wide(0.0f)};
    const Real k = div(dot, nn);
    return {mul(n.x, k), mul(n.y, k), mul(n.z, k)};
}

WheelVector wheelProjection(const Vec3& v, const Vec3& n)
{
    return wheelProjection(WheelVector{bf2x87::wide(v.x), bf2x87::wide(v.y), bf2x87::wide(v.z)}, n);
}

// BF2.exe 4639B0 / dedicated PE 45BFA0; ELF 836B879..836B8F0 / 836BEC0.
void normalizeWheelDirection(Vec3& v)
{
    using namespace bf2x87;
    using bf2x87::abs;
    using bf2x87::div;
    Real nn = add(add(mul(v.x, v.x), mul(v.y, v.y)), mul(v.z, v.z));
#if !DEDICATED || defined(_WIN32)
    nn = wide(store(nn));
#endif
    if (abs(sub(nn, 1.0f)) < wide(FLT_EPSILON))
        return;
    if (abs(nn) < wide(FLT_EPSILON))
        v = {0, 0, 0};
    else
    {
        const Real inv = div(1.0f, squareRoot(nn));
        v = {store(mul(v.x, inv)), store(mul(v.y, inv)), store(mul(v.z, inv))};
    }
}

// BF2.exe 0x6E3E10 / dedicated PE 0x698A40 / ELF 0x0836B3C0.
// Keep the returned ST0 value through addFrictionNew's first vector multiply;
// its second call spills the result before querying the gear ratio.
bf2x87::Real wheelSpeedValue(float spin, float torque, float frictionTorque, float inertia, float dt)
{
#if !DEDICATED || defined(_WIN32)
    // Both PEs retain the reciprocal for drive, then reload its float spill for resistance.
    const bf2x87::Real inverse = bf2x87::div(1.0f, inertia);
    const float inverseStored = bf2x87::store(inverse);
    const bf2x87::Real advanced = bf2x87::add(bf2x87::mul(bf2x87::mul(inverse, torque), dt), spin);
    const float next = bf2x87::store(advanced);
    const float sign = advanced > bf2x87::wide(0.0f) ? 1.0f : next < 0.0f ? -1.0f : 0.0f;
    bf2x87::Real magnitude = bf2x87::sub(bf2x87::abs(bf2x87::wide(next)),
        bf2x87::mul(bf2x87::mul(inverseStored, frictionTorque), dt));
    if (magnitude < bf2x87::wide(0.0f))
        magnitude = bf2x87::wide(0.0f);
#else
    // ELF divides each torque by inertia and retains both intermediate values.
    const bf2x87::Real next = bf2x87::add(bf2x87::mul(bf2x87::div(torque, inertia), dt), spin);
    const float sign = next > bf2x87::wide(0.0f) ? 1.0f : next < bf2x87::wide(0.0f) ? -1.0f : 0.0f;
    bf2x87::Real magnitude = bf2x87::sub(bf2x87::abs(next),
        bf2x87::mul(bf2x87::div(frictionTorque, inertia), dt));
    // FUCOMI/FCMOVBE also selects zero for unordered magnitude.
    if (!(magnitude > bf2x87::wide(0.0f)))
        magnitude = bf2x87::wide(0.0f);
#endif
    return bf2x87::mul(magnitude, sign);
}
}

float computeWheelSpeed(float spin, float torque, float frictionTorque, float inertia, float dt)
{
    return bf2x87::store(wheelSpeedValue(spin, torque, frictionTorque, inertia, dt));
}

// Computes tyre friction along wheel forward/right axes, with optional normalized slip and driven-wheel scaling.
// Writes total force and, when provided, the separate curve outputs. Force includes slope and material modifiers.
void ResponsePhysics::computeFriction(Vec3* out, float* outLong, float* outLat,
                                      const EngineTemplate* engineTemplate,
                                      const Vec3& relativeSpeed, float forwardSpeed,
                                      const Vec3& forward, const Vec3& right, bool drive)
{
    using namespace bf2x87;
    using bf2x87::div;
    // BF2.exe 6E3C40 / dedicated PE 698870 / ELF 836B130.
    float ny = 0.0f;
#if !DEDICATED || defined(_WIN32)
    if (m_averageNormal.y > 0.0f)
#else
    if (!(m_averageNormal.y < 0.0f))
#endif
        ny = m_averageNormal.y;
    float power = ny;
    Real powerValue = wide(ny);
    for (int i = s_normalPowerExtra; i > 0; --i)
    {
        powerValue = mul(powerValue, ny);
#if DEDICATED && !defined(_WIN32)
        powerValue = wide(store(powerValue));
#endif
    }
    power = store(powerValue);

#if !DEDICATED || defined(_WIN32)
    Real longSlip = add(add(mul(forward.z, relativeSpeed.z), mul(forward.y, relativeSpeed.y)),
                        mul(forward.x, relativeSpeed.x));
#else
    Real longSlip = add(add(mul(forward.y, relativeSpeed.y), mul(forward.x, relativeSpeed.x)),
                        mul(forward.z, relativeSpeed.z));
#endif
    if (s_normaliseSlipBySpeed == 1)
    {
        const float speed = fabsf(forwardSpeed);
        if (speed > 1.0f)
            longSlip = div(longSlip, speed);
    }
    Real longForce = wide(store(mul(frictionCurve(store(mul(longSlip, engineTemplate->m_newCar2WheelLongScale)),
                                    engineTemplate->m_newCar2WheelLongPeakAt,
                                    engineTemplate->m_newCar2WheelLongMinDynamicFriction),
                    engineTemplate->m_newCar2WheelLongFrictionMod)));
#if !DEDICATED || defined(_WIN32)
    const Real latDot = add(add(mul(relativeSpeed.y, right.y), mul(relativeSpeed.z, right.z)),
                           mul(relativeSpeed.x, right.x));
#else
    const Real latDot = add(add(mul(relativeSpeed.x, right.x), mul(relativeSpeed.y, right.y)),
                           mul(relativeSpeed.z, right.z));
#endif
    const float latSlip = store(mul(latDot, engineTemplate->m_newCar2WheelLatScale));
    Real latForce = mul(frictionCurve(latSlip, engineTemplate->m_newCar2WheelLatPeakAt,
                                   engineTemplate->m_newCar2WheelLatMinDynamicFriction),
                        engineTemplate->m_newCar2WheelLatFrictionMod);
    if (drive)
    {
        latForce = mul(latForce, engineTemplate->m_newCar2WheelLatDriveFrictionMod);
        // BF2.exe 6E3D6A / dedicated PE 69899A keep this product in ST0;
        // ELF 836B2AC..836B2C2 stores it before vector multiplication.
        longForce = mul(longForce, engineTemplate->m_newCar2WheelLongDriveFrictionMod);
#if DEDICATED && !defined(_WIN32)
        longForce = wide(store(longForce));
#endif
    }
#if !DEDICATED || defined(_WIN32)
    const Real scale = mul(mul(m_averageFriction, s_frictionForceScale), power);
    out->x = store(mul(store(add(mul(forward.x, longForce), mul(right.x, latForce))), scale));
    out->y = store(mul(add(store(mul(forward.y, longForce)), mul(right.y, latForce)), scale));
    out->z = store(mul(store(add(store(mul(forward.z, longForce)), store(mul(right.z, latForce)))), scale));
#else
    const Real scale = mul(mul(power, m_averageFriction), s_frictionForceScale);
    out->x = store(mul(add(mul(forward.x, longForce), mul(right.x, latForce)), scale));
    out->y = store(mul(add(mul(forward.y, longForce), mul(right.y, latForce)), scale));
    out->z = store(mul(add(mul(forward.z, longForce), mul(right.z, latForce)), scale));
#endif
    if (outLong)
        *outLong = store(longForce);
    if (outLat)
        *outLat = store(latForce);
}

// [CHOSEN, not recovered] docs/retail-fixes.md: A vehicle keeps its place on a slope. A wheel of a vehicle on wheels or tracks that nobody
// drives on tells the hull what it stands on; PhysicsNode::updatePhysics does the rest.
void ResponsePhysics::tellStanding(IPhysicsNode* node, EngineBase* engine)
{
    if (!engine || m_contactCount < 1 || (engine->m_engineRunning && std::fabs(engine->m_rotationInput.z) > 0.01f))
        return;
    IPhysicsNode* const root = node->getRootNode();
    if ((engine->getEngineType() & 2) == 0 || !root || !root->getIsMobile() || root->getIsPoint())      // 2: c_ETCar, c_ETTank and all that are made of them
        return;
    const Vec3& at = node->getAbsolutePosition();
    const Vec3 own = root->getTangentSpeed({m_averagePosition.x + at.x, m_averagePosition.y + at.y, m_averagePosition.z + at.z});
    static_cast<PhysicsNode*>(root)->standing().wheel(m_averageNormal, {own.x - m_averageSpeed.x, own.y - m_averageSpeed.y, own.z - m_averageSpeed.z},
                                                      m_averageFriction, std::fabs(static_cast<PhysicsSpring*>(node)->m_wheelSpin) < 0.01f);
}

// Applies spring-wheel traction and rolling resistance to the root physics node.
// Other templates return immediately; newCar2 engines delegate to addFrictionNew.
// Grip flags select geared, tracked or lateral behavior and transition between grip and sliding.
// Updates engine feedback, wheel animation and contact state in order, then clears the accumulators.
void ResponsePhysics::addFriction(IPhysicsNode* node)
{
#if DEDICATED && !defined(_MSC_VER)
#include "ResponseContactFriction.inl"
#else
    typedef object_detail::LayoutAccess L;
    static float lat_lim = 1.0f;                                          // 0x898BC04, the ELF's name

    if (!m_enabled)
        return;
    if (L::objectTemplate(m_object)->getClassID() != CID_SpringTemplate)  // +0x14 -> +0x10
        return;

    EngineBase* const engine =
        static_cast<EngineBase*>(static_cast<Spring*>(m_object)->getEngine());   // +0x180
    if (engine && (engine->getEngineType() & 0x80) != 0)                 // +0x1AC, `test al, al; js`
    {
        addFrictionNew(node);
        return;
    }

    Vec3 force;
    force.x = force.y = force.z = 0.0f;
    Vec3 relative;
    relative.x = relative.y = relative.z = 0.0f;

    if ((getPermanentGrip() & 0x80) != 0)                                 // +0x80, `js`
        return;
    if (m_contactCount == 0 || getPermanentGrip() == 0)
    {
        m_grip = 1;
        return;
    }

    IPhysicsNode* const rootNode = node->getRootNode();                   // +0x150
    getRootResponse();                                                    // +0x94 - result unused, as shipped

    Vec3 speed = m_averageSpeed;
    speed.y = static_cast<IPhysicsSystem*>(basicPhysicsSystem)->getGravity() / 30.0f + speed.y;
    Vec3 normalPart;
    alongNormal(speed, m_averageNormal, normalPart);
    Vec3 tangent;
    tangent.x = speed.x - normalPart.x;
    tangent.y = speed.y - normalPart.y;
    tangent.z = speed.z - normalPart.z;

    IObject* const parent = L::parent(m_object);
    const Mat4& transform = parent ? parent->getAbsoluteTransformation()
                                   : m_object->getAbsoluteTransformation();   // slot 33
    Vec3 forward;
    forward.x = transform.m[8];
    forward.y = transform.m[9];
    forward.z = transform.m[10];

    if (m_averageResistance > 0.0f)
    {
        Vec3 drag;
        drag.x = -tangent.x * m_averageResistance;
        drag.y = -tangent.y * m_averageResistance;
        drag.z = m_averageResistance * -tangent.z;
        rootNode->addAccelerationAtRelativePosition(Vec3::getZero(), drag);   // +0x94
    }

    float drive = 0.0f;
    const unsigned char grip = m_grip;
    bool haveForce = true;
    if ((grip & 8) != 0)
    {
        if (!engine)
        {
            haveForce = false;                                            // force and relV stay zero
        }
        else if ((engine->getEngineType() & 0x40) != 0)
        {
            // the geared (car) drive
            const float spin = static_cast<PhysicsSpring*>(L::physicsNode(m_object))->m_wheelSpin;   // node +0x250
            Vec3 dir = forward;
            Vec3 np;
            alongNormal(forward, m_averageNormal, np);
            if (fabsf(np.x) < 0.001f) np.x = 0.0f;
            if (fabsf(np.y) < 0.001f) np.y = 0.0f;
            if (fabsf(np.z) < 0.001f) np.z = 0.0f;
            dir.x = dir.x - np.x;
            dir.y = dir.y - np.y;
            dir.z = dir.z - np.z;
            if (fabsf(dir.x) < 0.001f) dir.x = 0.0f;
            if (fabsf(dir.y) < 0.001f) dir.y = 0.0f;
            if (fabsf(dir.z) < 0.001f) dir.z = 0.0f;
            normalizeInPlace(dir.x, dir.y, dir.z);

            force.x = spin * dir.x;
            force.y = spin * dir.y;
            force.z = spin * dir.z;
            float slope = spin >= 0.0f ? dir.y : -dir.y;
            if (slope > 1.0f) slope = 1.0f;
            if (slope < -1.0f) slope = -1.0f;
            const float reduction = 1.0f - slope * s_uphillDriveReduction;
            force.x = force.x * reduction;
            force.y = force.y * reduction;
            force.z = reduction * force.z;
            relative.x = force.x - tangent.x;
            relative.y = force.y - tangent.y;
            relative.z = force.z - tangent.z;
            const float slip = spin - (dir.z * tangent.z + (tangent.y * dir.y + dir.x * tangent.x));
            float cubed = slip;
            if (fabsf(spin) > 0.1f)
            {
                const float r = slip / spin;
                cubed = r * r * r * spin;
            }
            float gain = dir.y;
            if (gain > 1.0f) gain = 1.0f;
            if (gain < -1.0f) gain = -1.0f;
            drive = (gain * s_slopeDriveGain + 1.0f) * cubed;
        }
        else
        {
            // the tracked drive
#if !DEDICATED || defined(_WIN32)
            // BF2.exe 6E5839..6E584B / dedicated PE 69A329..69A342:
            // differential RPM is called/stored first, then the live ratio is multiplied.
            const float differentialRpm = bf2x87::store(bf2x87::engineRegister(
                engine->getCurrentDifferentialRPM(node->getRelativePosition().x)));
            const float numerator = bf2x87::store(bf2x87::mul(3.5f, engine->m_template->m_differential));
            const bf2x87::Real ratio = bf2x87::div(numerator,
                bf2x87::engineRegister(engine->getGearRatio(engine->m_gear)));
            const float rpm = bf2x87::store(bf2x87::mul(ratio, differentialRpm));
#else
            // ELF 836D6B2..836D721 stores the numerator and quotient, but consumes
            // both getter returns live. RPM stays in ST0 through forward scaling.
            const float numerator = bf2x87::store(bf2x87::mul(3.5f, engine->m_template->m_differential));
            const float ratio = bf2x87::store(bf2x87::div(numerator,
                bf2x87::engineRegister(engine->getGearRatio(engine->m_gear))));
            const bf2x87::Real rpm = bf2x87::mul(bf2x87::engineRegister(
                engine->getCurrentDifferentialRPM(node->getRelativePosition().x)), ratio);
#endif
            if (engine->m_byte1DC != true)                                                // +0x1DC
            {
#if !DEDICATED || defined(_WIN32)
                // Dedicated PE 69A35E..69A397: x/y products spill, z stays live.
                const float k = bf2x87::store(bf2x87::sub(1.0f, bf2x87::mul(engine->m_soundInput, 0.5f)));
                force.x = bf2x87::store(bf2x87::mul(bf2x87::store(bf2x87::mul(forward.x, rpm)), k));
                force.y = bf2x87::store(bf2x87::mul(bf2x87::store(bf2x87::mul(forward.y, rpm)), k));
                force.z = bf2x87::store(bf2x87::mul(k, bf2x87::mul(rpm, forward.z)));
#else
                // ELF 836D745..836D7BF retains k and each forward*RPM product.
                const bf2x87::Real k = bf2x87::sub(1.0f, bf2x87::mul(engine->m_soundInput, 0.5f));
                force.x = bf2x87::store(bf2x87::mul(bf2x87::mul(forward.x, rpm), k));
                force.y = bf2x87::store(bf2x87::mul(bf2x87::mul(forward.y, rpm), k));
                force.z = bf2x87::store(bf2x87::mul(k, bf2x87::mul(rpm, forward.z)));
#endif
            }
            Vec3 alongForward;
            {
                const float ff = forward.z * forward.z + forward.y * forward.y + forward.x * forward.x;
                if (FLT_EPSILON < fabsf(ff))
                {
                    const float k = (tangent.z * forward.z + tangent.y * forward.y + tangent.x * forward.x) / ff;
                    alongForward.x = forward.x * k;
                    alongForward.y = forward.y * k;
                    alongForward.z = k * forward.z;
                }
                else
                {
                    alongForward.x = alongForward.y = alongForward.z = 0.0f;
                }
            }
            const float half = engine->m_soundInput * 0.5f;
            force.x = force.x + alongForward.x * half;
            force.y = force.y + alongForward.y * half;
            force.z = force.z + alongForward.z * half;
            Vec3 np;
            alongNormal(force, m_averageNormal, np);
            force.x = force.x - np.x;
            force.y = force.y - np.y;
            force.z = force.z - np.z;
            relative.x = force.x - tangent.x;
            relative.y = force.y - tangent.y;
            relative.z = force.z - tangent.z;
            static_cast<PhysicsSpring*>(L::physicsNode(m_object))->m_wheelSpin =
                force.z * forward.z + force.y * forward.y + force.x * forward.x;

            if (!static_cast<const SpringTemplate*>(L::objectTemplate(m_object))->m_rotateUV)   // template +0x19C
            {
                const float degrees = 57.295776f * static_cast<PhysicsSpring*>(node)->m_wheelAngle;   // node +0x254
                IObject* const o = m_object;
                const Mat4& base = L::parent(o) ? o->getRelativeTransformation()   // slot 58
                                                : o->getAbsoluteTransformation(); // slot 33
                Mat4 turned = base;
                if (fabsf(degrees) > FLT_EPSILON)
                {
                    Mat4 rotation = Mat4::getIdentity();
                    setRotateAboutLine(rotation, degrees, *reinterpret_cast<const Vec3*>(&turned.m[0]));
                    const Mat4 copy(turned);
                    turned.rotMult(copy, rotation);
                }
                if (L::parent(o))
                    o->setRelativeTransformation(turned);                  // slot 59
                else
                    o->setAbsoluteTransformation(turned);                  // slot 35
            }
        }
    }
    else if ((grip & 4) != 0)
    {
        const Mat4& nodeTransform = node->getAbsoluteTransformation();    // +0x3C
        Vec3 right;
        right.x = nodeTransform.m[0];
        right.y = nodeTransform.m[1];
        right.z = nodeTransform.m[2];
        Vec3 np;
        alongNormal(right, m_averageNormal, np);
        const Mat4& nodeTransform2 = node->getAbsoluteTransformation();
        Vec3 lateral;
        lateral.x = nodeTransform2.m[0] - np.x;
        lateral.y = nodeTransform2.m[1] - np.y;
        lateral.z = nodeTransform2.m[2] - np.z;
        Vec3 lateralPart;
        const float ll = lateral.z * lateral.z + lateral.y * lateral.y + lateral.x * lateral.x;
        if (fabsf(ll) > FLT_EPSILON)
        {
            const float k = (tangent.y * lateral.y + tangent.x * lateral.x + tangent.z * lateral.z) / ll;
            lateralPart.x = lateral.x * k;
            lateralPart.y = lateral.y * k;
            lateralPart.z = lateral.z * k;
        }
        else
        {
            lateralPart.x = lateralPart.y = lateralPart.z = 0.0f;
        }
        relative.x = -lateralPart.x;
        relative.y = -lateralPart.y;
        relative.z = -lateralPart.z;
        force.x = tangent.x - lateralPart.x;
        force.y = tangent.y - lateralPart.y;
        force.z = tangent.z - lateralPart.z;
        if (L::objectTemplate(getObject())->getClassID() == CID_SpringTemplate)
            static_cast<PhysicsSpring*>(node)->m_wheelSpin =
                forward.y * force.y + forward.x * force.x + forward.z * force.z;
    }
    else
    {
        relative.x = 0.0f - tangent.x;
        relative.y = 0.0f - tangent.y;
        relative.z = 0.0f - tangent.z;
    }

    if (haveForce && engine && (engine->getEngineType() & 0x40) != 0)
    {
        const float along = relative.y * forward.y + relative.x * forward.x + relative.z * forward.z;
        if (fabsf(along) > lat_lim)
        {
            const float rx = transform.m[0];
            const float ry = transform.m[1];
            const float rz = transform.m[2];
            const float rr = rx * rx + ry * ry + rz * rz;
            Vec3 sideways;
            if (fabsf(rr) > FLT_EPSILON)
            {
                const float k = (relative.z * rz + relative.y * ry + relative.x * rx) / rr;
                sideways.x = rx * k;
                sideways.y = ry * k;
                sideways.z = rz * k;
            }
            else
            {
                sideways.x = sideways.y = sideways.z = 0.0f;
            }
            const float gain = s_lateralAmplification - 1.0f;
            relative.x = relative.x + sideways.x * gain;
            relative.y = relative.y + sideways.y * gain;
            relative.z = relative.z + sideways.z * gain;
        }
    }

    // the force limit
    Vec3 out;
    out.x = out.y = out.z = 0.0f;
    if (engine && (engine->getEngineType() & 0x40) != 0)
    {
        out.x = relative.x * s_frictionForceScale;
        out.y = relative.y * s_frictionForceScale;
        out.z = s_frictionForceScale * relative.z;
        if (fabsf(out.x) < 0.001f) out.x = 0.0f;
        if (fabsf(out.y) < 0.001f) out.y = 0.0f;
        if (fabsf(out.z) < 0.001f) out.z = 0.0f;
        float ny = m_averageNormal.y;
        if (0.0f > ny)
            ny = 0.0f;
        float power = ny;
        for (int i = s_normalPowerExtra; i > 0; --i)
            power = power * ny;
        const float gripping = s_grippingFrictionFactor * m_averageFriction * s_carFrictionScale * power;
        const float sliding = power * (s_slidingFrictionFactor * m_averageFriction * s_carFrictionScale);
        if ((m_grip & 0x40) != 0)
        {
            if (clampLength(out, gripping))
            {
                m_grip = static_cast<unsigned char>(m_grip & ~0x40u);
                clampLength(out, sliding);
            }
        }
        else
        {
            if (!clampLength(out, sliding))
                m_grip = static_cast<unsigned char>(m_grip | 0x40u);
        }
    }
    else
    {
        const float ny = m_averageNormal.y;
        const float gripping = m_averageFriction * 2.25f * 9.8199997f / 30.0f * ny;
        const float sliding = ny * (9.8199997f * (m_averageFriction * 1.5f) / 30.0f);
        out = relative;
        if ((m_grip & 0x40) == 0)
        {
            if (!clampLength(out, sliding))
                m_grip = static_cast<unsigned char>(m_grip | 0x40u);
        }
        else if (clampLength(out, gripping))
        {
            m_grip = static_cast<unsigned char>(m_grip & ~0x40u);
            clampLength(out, sliding);
        }
    }

    // the engine feedback
    if (engine)
    {
        if ((engine->getEngineType() & 0x40) != 0)
        {
            engine->m_dword1EC = drive * engine->m_soundInput + engine->m_dword1EC;   // +0x1EC (a float)
            ++engine->m_dword1F0;                                                      // +0x1F0
        }
        else
        {
            if (s_projectTrackForce)
            {
                const float ff = forward.y * forward.y + forward.x * forward.x + forward.z * forward.z;
                if (fabsf(ff) > FLT_EPSILON)
                {
                    const float k = (out.x * forward.x + out.y * forward.y + out.z * forward.z) / ff;
                    out.x = forward.x * k;
                    out.y = forward.y * k;
                    out.z = forward.z * k;
                }
                else
                {
                    out.x = out.y = out.z = 0.0f;
                }
            }
            Engine* const tracked = static_cast<Engine*>(engine);
            Vec3 trackForce = out;
            tracked->feedbackLoop(trackForce, forward);
            tracked->m_dword210 = m_averageFriction + tracked->m_dword210;            // +0x210 (a float)
            ++tracked->m_dword214;                                                     // +0x214
            tracked->setTrackHasContact(getObject()->getRelativePosition().x);        // slot 56
        }
    }

    Vec3 impulse;
    impulse.x = out.x * 30.0f;
    impulse.y = out.y * 30.0f;
    impulse.z = 30.0f * out.z;
    const Vec3& at = node->getAbsolutePosition();                         // +0x48
    Vec3 where;
    where.x = m_averagePosition.x + at.x;
    where.y = m_averagePosition.y + at.y;
    where.z = m_averagePosition.z + at.z;
    tellStanding(node, engine);                                          // [CHOSEN, not recovered] docs/retail-fixes.md
    rootNode->addFrictionAtAbsolutePosition(where, impulse);              // +0x98
    if (m_averageSpeed.x * m_averageSpeed.x + m_averageSpeed.y * m_averageSpeed.y
            + m_averageSpeed.z * m_averageSpeed.z > 0.1f
        && rootNode->getSleepiness() >= 0)                                // +0x128
        rootNode->setIsAwake();                                           // +0x130
    m_contactCount = 0;
    m_averageNormal.x = m_averageNormal.y = m_averageNormal.z = 0.0f;
    m_averageSpeed.x = m_averageSpeed.y = m_averageSpeed.z = 0.0f;
    m_averagePosition.x = m_averagePosition.y = m_averagePosition.z = 0.0f;
#endif
}

// Computes newCar2 wheel friction; the spring must have an engine.
// Driven wheels integrate spin twice, feeding friction torque into the second step, then apply
// gear-sign and RPM limits. Grip bit 7 suppresses root force; other branches use driven or lateral
// relative velocity as appropriate. Applies force at the mean contact, wakes the root and resets contact sums.
void ResponsePhysics::addFrictionNew(IPhysicsNode* node)
{
#if DEDICATED && !defined(_MSC_VER)
#include "ResponseWheelFriction.inl"
#else
    typedef object_detail::LayoutAccess L;
    using namespace bf2x87;
    using bf2x87::abs;
    using bf2x87::div;

    Vec3 force;
    force.x = force.y = force.z = 0.0f;
    Vec3 relative;
    relative.x = relative.y = relative.z = 0.0f;

    IPhysicsNode* const rootNode = node->getRootNode();                   // +0x150
    getRootResponse();                                                    // dead, as shipped
    PhysicsSpring* const wheel = static_cast<PhysicsSpring*>(L::physicsNode(m_object));   // +0x44

    Vec3 speed = m_averageSpeed;
    const float gravity = static_cast<IPhysicsSystem*>(basicPhysicsSystem)->getGravity();
    // BF2.exe 6E4DE2 / dedicated PE 6998D2 multiply by binary32 1/30;
    // ELF 836B536 divides by 30 before the float store.
#if !DEDICATED || defined(_WIN32)
    speed.y = store(add(mul(gravity, 0.033333335f), speed.y));
#else
    // ELF 836B54A..836B568 uses FST, keeping the sum for 836C380's projection.
    const Real speedY = add(div(gravity, 30.0f), speed.y);
    speed.y = store(speedY);
#endif
#if !DEDICATED || defined(_WIN32)
    const Vec3 normalPart = wheelProjection(speed, m_averageNormal).stored();
#else
    const Vec3 normalPart = wheelProjection(WheelVector{wide(speed.x), speedY, wide(speed.z)}, m_averageNormal).stored();
#endif
    Vec3 tangent;
    tangent.x = speed.x - normalPart.x;
    tangent.y = speed.y - normalPart.y;
    tangent.z = speed.z - normalPart.z;

    IObject* const parent = L::parent(m_object);
    const Mat4& transform = parent ? parent->getAbsoluteTransformation()
                                   : m_object->getAbsoluteTransformation();
    const Vec3& forward = *reinterpret_cast<const Vec3*>(&transform.m[8]);
    const Vec3& right   = *reinterpret_cast<const Vec3*>(&transform.m[0]);
#if !DEDICATED || defined(_WIN32)
    const float forwardSpeed = store(add(add(mul(forward.y, tangent.y), mul(forward.x, tangent.x)),
                                         mul(forward.z, tangent.z)));
#else
    // ELF 836B644..836B69D stores the two partial sums, retaining each new product.
    const float forwardX = store(mul(forward.x, tangent.x));
    const float forwardXY = store(add(mul(forward.y, tangent.y), forwardX));
    const float forwardSpeed = store(add(mul(forward.z, tangent.z), forwardXY));
#endif

    Vec3 friction;
    friction.x = friction.y = friction.z = 0.0f;
    float longForce = 0.0f;
    float latForce = 0.0f;
    EngineBase* const engine =
        static_cast<EngineBase*>(static_cast<Spring*>(m_object)->getEngine());   // +0x180, not null-tested
    const unsigned char grip = m_grip;

    if ((grip & 8) != 0)
    {
        Vec3 dir = forward;
        const WheelVector projection = wheelProjection(forward, m_averageNormal);
        Vec3 np = projection.stored();
        if (fabsf(np.x) < 0.001f) np.x = 0.0f;
        if (fabsf(np.y) < 0.001f) np.y = 0.0f;
        if (fabsf(np.z) < 0.001f) np.z = 0.0f;
        const WheelVector difference = {sub(dir.x, np.x), sub(dir.y, np.y), sub(dir.z, np.z)};
        dir = difference.stored();
        // ELF 836B81E..836B873 tests the differences before narrowing.
#if !DEDICATED || defined(_WIN32)
        if (fabsf(dir.x) < 0.001f) dir.x = 0.0f;
        if (fabsf(dir.y) < 0.001f) dir.y = 0.0f;
        if (fabsf(dir.z) < 0.001f) dir.z = 0.0f;
#else
        if (abs(difference.x) < wide(0.001f)) dir.x = 0.0f;
        if (abs(difference.y) < wide(0.001f)) dir.y = 0.0f;
        if (abs(difference.z) < wide(0.001f)) dir.z = 0.0f;
#endif
        normalizeWheelDirection(dir);

        const float massTerm = rootNode->getMass() * 0.25f;                 // +0xDC
        const float gearRatio = store(bf2x87::engineRegister(engine->getGearRatio(engine->m_gear)));
        const EngineTemplate* const engineTemplate = engine->m_template;   // +0x1B0
#if !DEDICATED || defined(_WIN32)
        // BF2.exe 6E4FB2..6E4FE0 / dedicated PE 699AA2..699AD0.
        const float driveTorque = store(mul(mul(mul(bf2x87::engineRegister(engine->getCurrentTorque()), gearRatio),
                                                   engineTemplate->m_differential), 1.75f));
#else
        const float driveFactor = store(mul(mul(3.5f, engineTemplate->m_differential), gearRatio));
        const float driveTorque = store(mul(mul(bf2x87::engineRegister(engine->getCurrentTorque()), driveFactor), 0.5f));
#endif
        const float spin = wheel->m_wheelSpin;                            // +0x250
        float slopeMod = engineTemplate->m_newCar2SlopeTorqueMod;         // +0x644
        if (engine->m_gear == 1)
            slopeMod = slopeMod * s_firstGearSlopeTorqueMod;
        const float radius = wheel->getWheelRadius();
        const Real slopeValue = mul(computeSlopeTorque(m_averageNormal, forward, radius, massTerm), slopeMod);
        const float slopeTorque = store(slopeValue);
#if !DEDICATED || defined(_WIN32)
        const float torque = store(add(slopeValue, driveTorque));
#else
        const float torque = store(add(slopeTorque, driveTorque));
#endif
        float resist = engineTemplate->m_newCar2FrictionTorque;           // +0x63C
        if (engine->m_rotationInput.z == 0.0f)                            // +0x160 - no throttle
            resist = resist + engineTemplate->m_newCar2EngineBrakeTorque; // +0x638
        if (engine->m_byte1DC)                                            // +0x1DC - braking
            resist = resist + engineTemplate->m_newCar2BrakeTorque;       // +0x634
        const float inertia = engineTemplate->m_newCar2WheelInertia + engineTemplate->m_newCar2WheelInertia;   // +0x62C

        // BF2.exe 6E507E..6E509E / dedicated PE 699B6E..699B8E /
        // ELF 836BA83..836BAC3 multiply the retained helper result before each float store.
        const bf2x87::Real spin1 = wheelSpeedValue(spin, torque, resist, inertia, 0.033333335f);
        Vec3 w;
        w.x = bf2x87::store(bf2x87::mul(dir.x, spin1));
        w.y = bf2x87::store(bf2x87::mul(dir.y, spin1));
        w.z = bf2x87::store(bf2x87::mul(spin1, dir.z));
        const Real radius2 = wide(wheel->getWheelRadius());
        const WheelVector rolling = {mul(w.x, radius2), mul(w.y, radius2), mul(w.z, radius2)};
        force = rolling.stored();
#if !DEDICATED || defined(_WIN32)
        // BF2.exe 6E50B9/6E50C7 store x/y; z stays in ST0 until subtraction.
        relative.x = store(sub(force.x, tangent.x));
        relative.y = store(sub(force.y, tangent.y));
#else
        relative.x = store(sub(rolling.x, tangent.x));
        relative.y = store(sub(rolling.y, tangent.y));
#endif
        relative.z = store(sub(rolling.z, tangent.z));
        computeFriction(&friction, &longForce, &latForce, engineTemplate, relative, forwardSpeed,
                        forward, right, true);
        const float frictionMod = engineTemplate->m_newCar2FrictionMod;   // +0x640
        WheelVector scaledFriction = {mul(friction.x, frictionMod), mul(friction.y, frictionMod),
                                      mul(friction.z, frictionMod)};
        friction = scaledFriction.stored();
#if !DEDICATED || defined(_WIN32)
        scaledFriction = {wide(friction.x), wide(friction.y), wide(friction.z)};
        const Real feedbackRadius = wide(wheel->getWheelRadius());
#endif
        // BF2.exe 6E513F..6E516C / dedicated PE 699C2F..699C5C /
        // ELF 836BBF0..836BC43: y+x, then z; the images retain different chains.
        const Real feedbackDot = add(add(mul(scaledFriction.y, forward.y),
                                         mul(scaledFriction.x, forward.x)), mul(scaledFriction.z, forward.z));
#if !DEDICATED || defined(_WIN32)
        const float torque2 = store(add(add(mul(mul(mul(mul(feedbackDot, feedbackRadius),
            engineTemplate->m_newCar2EngineFeedbackMod), massTerm), -30.0f), slopeTorque), driveTorque));
#else
        const float feedback = store(mul(mul(mul(-wide(engineTemplate->m_newCar2EngineFeedbackMod),
                                                 feedbackDot), 30.0f), massTerm));
        const float feedbackTorque = store(add(mul(wheel->getWheelRadius(), feedback), slopeTorque));
        const float torque2 = store(add(feedbackTorque, driveTorque));
#endif
        const float spin2 = computeWheelSpeed(spin, torque2, resist, inertia, 0.033333335f);

        const Real gearRatio2 = wide(bf2x87::engineRegister(engine->getGearRatio(engine->m_gear)));
#if !DEDICATED || defined(_WIN32)
        const Real rpmFactor = wide(store(mul(mul(mul(gearRatio2, engineTemplate->m_differential), 3.5f), 9.5492964f)));
        const Real maxSpin = wide(store(div(engineTemplate->m_newCar2MaxRpm, rpmFactor)));
#else
        const Real rpmFactor = mul(mul(mul(3.5f, engineTemplate->m_differential), gearRatio2), 9.5492964f);
        const Real maxSpin = div(engineTemplate->m_newCar2MaxRpm, rpmFactor);
#endif
        const float sign = spin2 > 0.0f ? 1.0f : spin2 < 0.0f ? -1.0f : 0.0f;
        Real magnitude = abs(wide(spin2));
        if (maxSpin < magnitude)
            magnitude = maxSpin;
        Real kept = mul(sign, magnitude);
        Real rpm = mul(rpmFactor, kept);
        const bool agrees = engine->m_gear <= 0 ? !(rpm > wide(0.0f)) : !(rpm < wide(0.0f));
        if (!agrees)
        {
            rpm = 0.0f;
            kept = 0.0f;
        }
        wheel->m_wheelSpin = store(kept);
#if !DEDICATED || defined(_WIN32)
        rpm = wide(store(rpm));
#endif
        engine->m_dword1EC = store(add(rpm, engine->m_dword1EC));
        ++engine->m_dword1F0;                                             // +0x1F0
    }
    else
    {
        bool lateralArm = true;
        if ((grip & 4) == 0)
        {
            if ((getPermanentGrip() & 0x80) == 0)
            {
                lateralArm = false;
#if !DEDICATED || defined(_WIN32)
                relative.x = -tangent.x;
                relative.y = -tangent.y;
                relative.z = -tangent.z;
#else
                relative.x = 0.0f - tangent.x;
                relative.y = 0.0f - tangent.y;
                relative.z = 0.0f - tangent.z;
#endif
                computeFriction(&friction, &longForce, &latForce, engine->m_template, relative,
                                forwardSpeed, forward, right, false);
            }
        }
        if (lateralArm)
        {
            const Mat4& nodeTransform = node->getAbsoluteTransformation();   // +0x3C
            Vec3 nodeRight;
            nodeRight.x = nodeTransform.m[0];
            nodeRight.y = nodeTransform.m[1];
            nodeRight.z = nodeTransform.m[2];
            const Vec3 np = wheelProjection(nodeRight, m_averageNormal).stored();
            const Mat4& nodeTransform2 = node->getAbsoluteTransformation();
#if !DEDICATED || defined(_WIN32)
            Vec3 lateral;
            lateral.x = nodeTransform2.m[0] - np.x;
            lateral.y = nodeTransform2.m[1] - np.y;
            lateral.z = nodeTransform2.m[2] - np.z;
            const Vec3 lateralPart = wheelProjection(tangent, lateral).stored();
#else
            // ELF 836C0E7..836C31A retains the differences through this projection.
            const WheelVector lateral = {sub(nodeTransform2.m[0], np.x),
                sub(nodeTransform2.m[1], np.y), sub(nodeTransform2.m[2], np.z)};
            const Real ll = add(mul(lateral.z, lateral.z),
                add(mul(lateral.y, lateral.y), mul(lateral.x, lateral.x)));
            Vec3 lateralPart = {0, 0, 0};
            // ELF 836C18D takes JB for greater or unordered |ll|.
            if (!(abs(wide(store(ll))) <= wide(FLT_EPSILON)))
            {
                const Real k = div(add(add(mul(tangent.y, lateral.y), mul(tangent.x, lateral.x)),
                    mul(tangent.z, lateral.z)), ll);
                lateralPart = {store(mul(lateral.x, k)), store(mul(lateral.y, k)), store(mul(lateral.z, k))};
            }
#endif
            relative.x = -lateralPart.x;
            relative.y = -lateralPart.y;
            relative.z = -lateralPart.z;
            force.x = tangent.x - lateralPart.x;
            force.y = tangent.y - lateralPart.y;
            force.z = tangent.z - lateralPart.z;
            if (L::objectTemplate(getObject())->getClassID() == CID_SpringTemplate)
            {
                const float along = store(add(add(mul(forward.x, force.x), mul(forward.y, force.y)),
                                              mul(forward.z, force.z)));
                static_cast<PhysicsSpring*>(node)->m_wheelSpin = store(div(along, wheel->getWheelRadius()));
            }
            if ((m_grip & 4) != 0)
                computeFriction(&friction, &longForce, &latForce, engine->m_template, relative,
                                forwardSpeed, forward, right, false);
        }
    }

    if ((m_grip & 0x80) == 0)
    {
        Vec3 impulse;
        impulse.x = friction.x * 30.0f;
        impulse.y = friction.y * 30.0f;
        impulse.z = 30.0f * friction.z;
        const Vec3& at = node->getAbsolutePosition();                     // +0x48
        Vec3 where;
        where.x = m_averagePosition.x + at.x;
        where.y = m_averagePosition.y + at.y;
        where.z = m_averagePosition.z + at.z;
        tellStanding(node, engine);                                          // [CHOSEN, not recovered] docs/retail-fixes.md
        rootNode->addFrictionAtAbsolutePosition(where, impulse);          // +0x98
    }
    if (add(add(mul(m_averageSpeed.x, m_averageSpeed.x), mul(m_averageSpeed.y, m_averageSpeed.y)),
            mul(m_averageSpeed.z, m_averageSpeed.z)) > wide(0.1f)
        && rootNode->getSleepiness() >= 0)
        rootNode->setIsAwake();
    m_contactCount = 0;
    m_averageNormal.x = m_averageNormal.y = m_averageNormal.z = 0.0f;
    m_averageSpeed.x = m_averageSpeed.y = m_averageSpeed.z = 0.0f;
    m_averagePosition.x = m_averagePosition.y = m_averagePosition.z = 0.0f;
#endif
}

} // namespace world
} // namespace hfe
} // namespace dice
