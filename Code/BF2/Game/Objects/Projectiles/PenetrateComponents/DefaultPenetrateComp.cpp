// Material damageLoss == -1 refuses penetration.
// Random penetration decisions use a separate stream from ricochet.

#include "DefaultPenetrateComp.h"
#include "PenetrateFrame.h"                 // [CHOSEN, not recovered] docs/retail-fixes.md
#include "../../../../Platform/FloatPrecision.h"
#include "../../../../Core/RandomSample.h"

#include <algorithm>
#include <cfloat>       // FLT_EPSILON
#include <cmath>
#include <cstdlib>
#include <sstream>
#include <string>

#include "../ProjectileCompTemplates.h"
#include "../GenericProjectile.h"
#include "../ProjectileFrame.h"
#include "../../IObject.h"
#include "../../IObjectTemplate.h"
#include "../../ObjectLayoutAccess.h"
#include "../../Fx/FxTrace.h"               // [TEMP] [RETIRE-WHEN: fx-explosion-diagnosed]
#include "../../../IGameLogic.h"
#include "../../../Kits/KitEngine.h"
#include "../../../../Core/Ids.h"
#include "../../../../Core/System.h"
#include "../../../../IO/Stream/IStream.h"
#include "../../../../Math/Mat4.h"
#include "../../../../Physics/ICollisionMesh.h"
#include "../../../../Physics/IPhysicsNode.h"
#include "../../../../Physics/Material.h"
#include "../../../../Physics/MaterialManager.h"
#include "../../../../Scene/Object/ObjectManager.h"

namespace dice {
namespace hfe {
namespace world {

// THE global IS defined AS `IBase*` in Core/Globals.cpp, and that spelling is the one the
// linker sees - MSVC encodes a data symbol's type into its decorated name, so declaring it as
// `MaterialManager*` here would silently be a different symbol. Declare it as it is defined
// and downcast at the use site; MaterialManager.h gives the downcast a real type to land on.
extern IBase* materialManager;                       // ds:0x8AD2820 - Core/Globals.cpp

inline MaterialManager* materials()
{
    return static_cast<MaterialManager*>(materialManager);
}

namespace {

// Penetration's private random stream, separate from ricochet (RW-68).
// Preserve its tick-derived seed and combined multiplicative step; sharing Random would change deviation draws.
int g_penetrateRandomState = 0;                      // ds:0x8AB0700

unsigned int penetrateRandomHalfStep(unsigned int value, int factor, bool maskHigh)
{
    // ELF 0x0829A89B..0x0829A915: first high half masked, then signed high half.
        const unsigned int low = (value & 0xFFFFu) * static_cast<unsigned int>(factor);
        const int high = (static_cast<int>(maskHigh ? value & 0x7FFFFFFFu : value) >> 16) * factor;
        const int carry = static_cast<int>(low >> 16) + high;
        const unsigned int next = (low & 0xFFFFu)
            + ((static_cast<unsigned int>(carry) & 0x7FFFu) << 16)
            + static_cast<unsigned int>(carry >> 15);
        const int reduced = static_cast<int>(next - 0x7FFFFFFFu);
        return reduced < 0 ? next : static_cast<unsigned int>(reduced);
}

int penetrateRandomStep(int seed)
{
    return static_cast<int>(penetrateRandomHalfStep(penetrateRandomHalfStep(
        static_cast<unsigned int>(seed), 24112, true), 26143, false));
}

// The signed deviation the cone uses: centred on zero, scaled by the material's deviation.
RandomSample penetrateRandomDeviation(int state, float scale)
{
    const float raw = static_cast<float>(((state >> 7) | 1) + 1);
#if DEDICATED
    // ELF 0x0829A96D..0x0829AA10 / dedicated PE 0x005B901A..0x005B9029:
    // keep the deviation in the image's register precision.
    return bf2x87::mul(bf2x87::sub(bf2x87::wide(0.5f),
        bf2x87::mul(bf2x87::wide(raw), bf2x87::wide(5.9604645e-8f))), bf2x87::wide(scale));
#else
    return (0.5f - raw * 5.9604645e-8f) * scale;
#endif
}

} // namespace

// Construction / the leaf boilerplate.
DefaultPenetrateComp::DefaultPenetrateComp(DefaultPenetrateCompTemplate* objectTemplate)
    : m_refCount(1)
    , m_template(objectTemplate)
{
    ProjectileComp::m_refCount = 1;
    m_object = 0;
    m_initObject = 0;
}

// BF2.exe 0x00619A10; dedicated PE 0x005B9590; ELF D0 0x0829A540.
DefaultPenetrateComp::~DefaultPenetrateComp() {}

void DefaultPenetrateComp::addRef() { ++m_refCount; }
int  DefaultPenetrateComp::getRef() { return m_refCount; }

int DefaultPenetrateComp::release()
{
    const int remaining = m_refCount - 1;
    const bool last = (m_refCount == 1);
    m_refCount = remaining;
    if (last && this)
        delete this;
    return remaining;
}

void* DefaultPenetrateComp::queryInterface(unsigned int iid) const
{
    DefaultPenetrateComp* const self = const_cast<DefaultPenetrateComp*>(this);

    if (iid == IID_IBase || iid == IID_IObjectComponent)
        return static_cast<IObjectComponent*>(self);
    if (iid == IID_IProjectileComp || iid == IID_IProjectilePenetrateComp)
        return static_cast<IProjectilePenetrateComp*>(self);
    return 0;
}

unsigned int DefaultPenetrateComp::getInterfaceID() const
{
    return IID_IProjectilePenetrateComp;
}

bool DefaultPenetrateComp::hasUpdate() const { return false; }
void DefaultPenetrateComp::updateComponent(float, unsigned int) {}
void DefaultPenetrateComp::activate() {}

bool DefaultPenetrateComp::penetrate(IObject* target, const Vec3& direction,
                                     int a, int collisionType,
                                     float damageScale, float minDamage, float timeScale,
                                     float& outTime, Vec3& outPosition, float& outDamage)
{
    typedef object_detail::LayoutAccess L;

    IObject* const projectile = m_initObject;
    Material* const material =
        materials()->getMaterialPtr(static_cast<unsigned int>(collisionType));

    // A NULL target IS only allowed through FOR water. Shooting at nothing is how the water
    // surface itself arrives here, and the material is what says so.
    if (!target && !material->getHasWaterPhysics())
        return false;

    // THE three gates, skipped wholesale when the material overrides them.
    if (!material->getOverrideNeverPenetrate())
    {
        if (material->getHasWaterPhysics() && !m_template->getCanPenetrateWater())
            return false;
        if (material->getHasWaterPhysics() && m_template->getCanPenetrateWater())
            return true;        // straight through, no cost, no probe
        if (!material->getHasWaterPhysics() && !m_template->getCanPenetrateSolid())
            return false;
    }

    const float damageLoss = material->getDamageLoss();
    if (damageLoss == -1.0f)    // the refusal sentinel
        return false;

    const Vec3& current = projectile->getAbsolutePosition();
    outDamage = static_cast<GenericProjectile*>(projectile)->getDamage(current) * damageScale;
    if (outDamage < minDamage * 0.1f)
        return false;

    // The entry point: the projectile's position offset by the caller's direction.
    Vec3 entry;
    entry.x = direction.x + current.x;
    entry.y = direction.y + current.y;
    entry.z = direction.z + current.z;

    // THE basis comes OUT OF THE projectile'S OWN transform, and the shipped code zeroes the whole
    // 64-byte block before copying the matrix in - four rows of four, including the translation.
    Mat4 transform = projectile->getAbsoluteTransformation();

    IPhysicsNode* const physics = static_cast<IPhysicsNode*>(L::physicsNode(projectile));
    const Vec3& velocity = physics->getPositionalSpeed();
    namespace F = projectile_frame;
    const F::Registers v = F::load(velocity);
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x0829A7D7..0x0829A807: z*z + (x*x + y*y), FSQRT, FSTPS.
    const float speed = F::speed(F::add(F::mul(v.z,v.z),F::add(F::mul(v.x,v.x),F::mul(v.y,v.y))));
#else
    // BF2.exe 0x00619B8E..0x00619BB2 / dedicated PE 0x005B8FBE..0x005B8FE2.
    const float speed = F::speed(F::add(F::add(F::mul(v.x,v.x),F::mul(v.z,v.z)),F::mul(v.y,v.y)));
#endif

    const float deviation = material->getPenetrationDeviation();

    // [CHOSEN, not recovered] docs/retail-fixes.md: A shell that touched leaves flew back up. The way out is taken from where the projectile points, and nothing turns one
    // along its way while it flies: a shell on its way down still points up as it was fired, and a grenade tumbles. On a server of EA a client goes on as that server does.
    const Mat4 own = transform;
    Mat4 flight;
    // [TEMP] BF2_RETAIL_PENETRATE=1: as the original, to have both in one build. RETIRE-WHEN: seen in a match.
    static const bool s_asOriginal = std::getenv("BF2_RETAIL_PENETRATE") != 0;
    const bool alongItsWay = !s_asOriginal && kits::serverIsOurs() && penetrate_frame::ofFlight(velocity, speed, own, flight);
    if (alongItsWay)
        transform = flight;
    if (alongItsWay && penetrate_frame::dot(own.m + 8, flight.m + 8) < 0.996f)      // 5 degrees
        BF2_FX_TRACE("projectile through: %s material=%d speed=%.0f points %.0f degrees off its way", projectile->getTemplate()->getName().c_str(), collisionType, speed,
                     std::acos((std::max)(-1.0f, penetrate_frame::dot(own.m + 8, flight.m + 8))) * 57.29578f);

    // TWO draws, ONE cone. The first perturbs along the transform's second row, the second along
    // its first; the result is renormalised, crossed twice to rebuild an orthonormal basis, and
    // finally rescaled to the incoming speed.
    const unsigned int tick = static_cast<unsigned int>(WorldPref::getTickCount());
    const int first = penetrateRandomStep(static_cast<int>(tick % 0x3FF));
    const int second = penetrateRandomStep(first);
    g_penetrateRandomState = second;

    const auto deviationA = penetrateRandomDeviation(first, deviation);
    const auto deviationB = penetrateRandomDeviation(second, deviation);

    // THE cone IS built ON THE projectile'S OWN frame. Mat4 is a flat float[16] in this tree, so
    // the rows are m[0..3], m[4..7], m[8..11], m[12..15]. Row 2 is the direction of travel; rows 0
    // and 1 are the two axes the deviation is spread across.
    Vec3 forward;
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x0829A9CD..0x0829AA76: (row0 * A + row2) + row1 * B.
    F::Registers perturbed;
    perturbed.x = F::add(F::add(F::mul(F::Real(transform.m[0]),deviationA),F::Real(transform.m[8])),F::mul(F::Real(transform.m[4]),deviationB));
    perturbed.y = F::add(F::add(F::mul(F::Real(transform.m[1]),deviationA),F::Real(transform.m[9])),F::mul(F::Real(transform.m[5]),deviationB));
    perturbed.z = F::add(F::add(F::mul(F::Real(transform.m[2]),deviationA),F::Real(transform.m[10])),F::mul(F::Real(transform.m[6]),deviationB));
    forward = F::stored(perturbed);
    F::normalise(forward,F::lengthZYX(perturbed),false);
#else
    // BF2.exe 0x00619BFC..0x00619C7D / dedicated PE 0x005B902C..0x005B90AD:
    // products stay in registers; store after each addition.
    for (int i = 0; i != 3; ++i) {
        const float partial = F::store(F::add(F::Real(transform.m[8+i]),F::mul(F::Real(transform.m[i]),deviationA)));
        (&forward.x)[i] = F::store(F::add(F::Real(partial),F::mul(F::Real(transform.m[4+i]),deviationB)));
    }
    F::normalisePe(forward);
#endif

    // rebuild THE frame around THE NEW direction - cross with the OLD row 1 first, then cross
    // back. Each result is renormalised with the same epsilon guard.
    Vec3 right, up;
    up.x = transform.m[4]; up.y = transform.m[5]; up.z = transform.m[6];
    F::rebuild(right,up,forward,true);

    transform.m[0] = right.x;   transform.m[1] = right.y;   transform.m[2] = right.z;
    transform.m[4] = up.x;      transform.m[5] = up.y;      transform.m[6] = up.z;
    transform.m[8] = forward.x; transform.m[9] = forward.y; transform.m[10] = forward.z;
    if (alongItsWay)
        transform = penetrate_frame::turned(own, flight, transform);

    Vec3 exitVelocity;
    exitVelocity.x = F::store(F::mul(F::Real(forward.x),F::Real(speed)));
    exitVelocity.y = F::store(F::mul(F::Real(forward.y),F::Real(speed)));
    exitVelocity.z = F::store(F::mul(F::Real(forward.z),F::Real(speed)));

    projectile->setAbsoluteTransformation(transform);
    physics->setPositionalSpeed(exitVelocity);

    // the geometry probe
    Vec3 hitNormal;
    Vec3 hitPosition;
    float hitDistance = 0.0f;
    int hitMaterial = -1;
    float planeDistance = 0.0f;
    // CollisionFaceInfo's layout is intentionally opaque. The shipped caller reserves four
    // dwords, clears only the first, and passes the same storage to getDistance and doImpact.
    unsigned int faceInfoStorage[4];
    faceInfoStorage[0] = 0;
    CollisionFaceInfo* const faceInfo =
        reinterpret_cast<CollisionFaceInfo*>(faceInfoStorage);
    bool probed = false;
    bool hasGeometry = false;

    Vec3 exit;

    if (!target)
    {
        // No target at all: the exit point is nudged one tenth along the new direction.
        exit.x = forward.x * 0.1f + entry.x;
        exit.y = forward.y * 0.1f + entry.y;
        exit.z = forward.z * 0.1f + entry.z;
    }
    else
    {
        int lod = 1;
        if (physics->getOtherCollisionLod() >= 0)
            lod = physics->getOtherCollisionLod();

        if (!target->hasCollisionLod(lod))
            return false;

        hasGeometry = true;
        ICollisionMesh* const geometry =
            static_cast<ICollisionMesh*>(L::collisionMesh(target));

        // 2.1 x the collision radius is the sweep length - deliberately over-long so the probe
        // exits the far side of anything the round could plausibly cross.
        const float halfExtent = geometry->getBoundingRadius(lod) * 2.0999999f;
        Vec3 extent;
        extent.x = halfExtent * forward.x;
        extent.y = halfExtent * forward.y;
        extent.z = halfExtent * forward.z;

        float cost;
        if (material->getIsOneSided())
        {
            // A ONE-sided material skips THE probe entirely and pays the flat minimum.
            cost = material->getMinDamageLoss();
            exit.x = forward.x * 0.050000001f + entry.x;
            exit.y = forward.y * 0.050000001f + entry.y;
            exit.z = forward.z * 0.050000001f + entry.z;
        }
        else if (geometry->getDistance(lod, false,
                                      target->getAbsoluteTransformation(),
                                      target->getInvAbsoluteTransformation(),
                                      entry, extent,
                                      hitNormal, hitPosition,
                                      planeDistance, hitDistance, &hitMaterial,
                                      faceInfo, false, false))
        {
            // THE thickness actually crossed, clamped into the material's own window.
            const float thickness = fabsf(halfExtent + hitDistance) * damageLoss;
            float clamped = material->getMaxDamageLoss();
            if (clamped > thickness)
                clamped = thickness;
            cost = material->getMinDamageLoss();
            if (cost <= clamped)
                cost = clamped;

            probed = true;
            exit.x = forward.x * 0.0099999998f + hitPosition.x;
            exit.y = forward.y * 0.0099999998f + hitPosition.y;
            exit.z = forward.z * 0.0099999998f + hitPosition.z;
        }
        else
        {
            // A failed exit probe pays the material's maximum loss; with the 100000 default the
            // round stops here.
            cost = material->getMaxDamageLoss();
            exit.x = forward.x * 0.050000001f + entry.x;
            exit.y = forward.y * 0.050000001f + entry.y;
            exit.z = forward.z * 0.050000001f + entry.z;
        }

        outDamage -= cost;
    }

    // THE floor IS checked after THE debit, and it is the caller's minimum scaled by 0.1 - the
    // same threshold the early test used, so a round that only just qualified can still be stopped
    // by the material it just crossed.
    if (minDamage * 0.1f > outDamage)
        return false;

    // The exit point becomes the stored translation, so the round resumes just past the far
    // face. Left at the end of this tick's sweep, it would skip everything behind the surface.
    transform.m[12] = exit.x;
    transform.m[13] = exit.y;
    transform.m[14] = exit.z;
    projectile->setAbsoluteTransformation(transform);
    outPosition = exit;

    // The remaining time-to-live, posted to the object manager as TemplateMessage 29.
    // ELF 0x0829AEB6..0x0829AEE8: the product stays extended through
    // the addition. PE client 0x00619F94..0x00619FB7 / dedicated
    // 0x005B93C4..0x005B93E7 retain it at their own precision as well.
    const float total = projectile_frame::store(projectile_frame::add(
        projectile_frame::mul(projectile_frame::Real(timeScale),
                              projectile_frame::Real(damageScale)),
        projectile_frame::Real(static_cast<GenericProjectile*>(projectile)->getWorldLaunchTime())));
#if DEDICATED && !defined(_MSC_VER)
    const float remaining = bf2x87::store(bf2x87::sub(bf2x87::wide(total),
        bf2x87::wide(static_cast<float>(WorldPref::getWorldTime()))));
#elif DEDICATED
    // Dedicated PE subtracts at PC53.
    const float remaining = static_cast<float>(static_cast<double>(total) - WorldPref::getWorldTime());
#else
    // BF2.exe 0x00619FAC: one PC24 subtraction of exact double loads.
    const float remaining = bf2fp24::sub(total, WorldPref::getWorldTime());
#endif
    objectManager->postMessage(projectile, static_cast<TemplateMessage>(29), remaining);

    outTime = static_cast<float>(g_system->getExactTime());

    // THE impact IS only reported when THE probe actually found AN exit face. A one-sided
    // material or a failed sweep penetrates silently - no doImpact, no effect, no damage event.
    // The impact direction is the negated new forward, and the material id falls back to the
    // caller's collisionType when the probe did not report one.
    if (probed && hasGeometry)
    {
        Vec3 impactDirection;
        impactDirection.x = forward.x * -1.0f;
        impactDirection.y = forward.y * -1.0f;
        impactDirection.z = forward.z * -1.0f;

        IProjectileObject* const asProjectile = projectile
            ? static_cast<IProjectileObject*>(static_cast<GenericProjectile*>(projectile))
            : 0;

        const int impactMaterial = (hitMaterial == -1) ? collisionType : hitMaterial;

        // the eleventh argument (doImpact's effectRotation) is
        // a zero Vec3 in both images, not the impact direction. BF2.exe 0x61A00C..0x61A017 pushes
        // `false` and stores 0, 0, 0 into the by-value Vec3 before the call at 0x61A06C; the ELF
        // (0x829AF2E..0x829AF63) zeroes [ebp-108h..-100h] and passes its address - the Itanium
        // invisible reference - with ecx = 0 for the bool. Harmless while doImpact was empty; with
        // the client body a non-zero value rotates every penetration exit effect by
        // setRotationZXY(-dir.z, -dir.y, -dir.x) degrees.
        const Vec3 noRotation = { 0.0f, 0.0f, 0.0f };
        gameLogic->doImpact(a, impactMaterial,
                            static_cast<MaterialCollisionType>(2),
                            hitPosition, hitNormal, impactDirection,
                            projectile, target, asProjectile,
                            faceInfo,
                            noRotation, false);
    }

    return true;
}

// both permission bytes default TO true - the opposite of DefaultCollisionCompTemplate's two,
// which both start false. A projectile that says nothing about penetration may cross both solids
// and water; the material is what usually stops it.
DefaultPenetrateCompTemplate::DefaultPenetrateCompTemplate()
    : m_refCount(1)
    , m_canPenetrateSolid(true)
    , m_canPenetrateWater(true)
{
}

// The complete 12-slot template face. ELF primary vtable 0x88BF928 and PE 0x7DCD78 agree on the
// source order; only the IConsoleSaveable adjustor differs. The three lifecycle callbacks are
// genuine empty shipped bodies. The named class id is 38206 (0x953E), not 38207.
void DefaultPenetrateCompTemplate::addRef() { ++m_refCount; }
int DefaultPenetrateCompTemplate::getRef() { return m_refCount; }

int DefaultPenetrateCompTemplate::release()
{
    const int remaining = --m_refCount;
    if (remaining == 0)
        ::operator delete(this);
    return remaining;
}

void* DefaultPenetrateCompTemplate::queryInterface(unsigned int iid) const
{
    DefaultPenetrateCompTemplate* const self =
        const_cast<DefaultPenetrateCompTemplate*>(this);
    if (iid == IID_IBase
        || iid == IID_IObjectTemplateComponent
        || iid == IID_IProjectileCompTemplate)
    {
        return self;
    }
    if (iid == io::IID_IConsoleSaveable)
        return static_cast<io::IConsoleSaveable*>(self);
    return 0;
}

unsigned int DefaultPenetrateCompTemplate::getClassID() const
{
    return CID_DefaultPenetrateCompTemplate;
}

unsigned int DefaultPenetrateCompTemplate::getInterfaceID()
{
    return IID_IProjectilePenetrateCompTemplate;
}

IObjectComponent* DefaultPenetrateCompTemplate::createComponent()
{
    return new DefaultPenetrateComp(this);
}

void DefaultPenetrateCompTemplate::objectCreated(IObject*) {}
void DefaultPenetrateCompTemplate::objectDestroyed(IObject*) {}
void DefaultPenetrateCompTemplate::setTemplate(IObjectTemplate*) {}

void* DefaultPenetrateCompTemplate::queryImplementation(unsigned int classId)
{
    return classId == getClassID() ? this : 0;
}

// . Each line is emitted only when its permission differs from the
// constructor's true default; neverPenetrate is not serialised because it has no stored state.
bool DefaultPenetrateCompTemplate::makeScript(io::IStream* stream)
{
    std::ostringstream script;
    if (!m_canPenetrateSolid)
        script << "ObjectTemplate.penetrate.allowSolidPenetration "
               << m_canPenetrateSolid << std::endl;
    if (!m_canPenetrateWater)
        script << "ObjectTemplate.penetrate.allowLiquidPenetration "
               << m_canPenetrateWater << std::endl;

    const std::string text = script.str();
    return stream->write(text.c_str(), static_cast<unsigned int>(text.length())) == text.length();
}

} // namespace world
} // namespace hfe
} // namespace dice
