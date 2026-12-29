// Ricochet decisions use a random stream separate from penetration.

#include "DefaultRicochetComp.h"
#include "RicochetExit.h"        // [CHOSEN, not recovered]
#include "../../../../Platform/FloatPrecision.h"
#include "../../../../Core/RandomSample.h"

#include <cfloat>       // FLT_EPSILON
#include <cmath>
#include <sstream>
#include <string>

#include "../ProjectileCompTemplates.h"
#include "../GenericProjectile.h"
#include "../ProjectileFrame.h"
#include "../../IObject.h"
#include "../../ObjectLayoutAccess.h"
#include "../../../../Core/Ids.h"
#include "../../../../Core/System.h"
#include "../../../../IO/Stream/IStream.h"
#include "../../../../Math/Mat4.h"
#include "../../../../Physics/IPhysicsNode.h"
#include "../../../../Scene/Object/ObjectManager.h"

namespace dice {
namespace hfe {
namespace world {

namespace {

// THE inlined LCG, AND ITS stream IS THE point. DefaultRicochetComp does NOT call Random - the
// 24112 / 26143 generator is inlined into `ricochet` and advances a global of its own at
// ds:0x8AB0660. DefaultPenetrateComp inlines the same generator against ds:0x8AB0700, so the two
// components draw from separate sequences. Collapsing either into a shared Random would change
// every bounce and every penetration deviation the game rolls. See RW-68.
int g_ricochetRandomState = 0;                                 // ds:0x8AB0660

unsigned int ricochetRandomHalfStep(unsigned int value, int factor, bool maskHigh)
{
    // ELF 0x082992E2..0x0829935C: only the first high half masks bit 31.
    // Each reduction adds the low 16 product bits, not the full product.
        const unsigned int low = (value & 0xFFFFu) * static_cast<unsigned int>(factor);
        const int high = (static_cast<int>(maskHigh ? value & 0x7FFFFFFFu : value) >> 16) * factor;
        const int carry = static_cast<int>(low >> 16) + high;
        const unsigned int next = (low & 0xFFFFu)
            + ((static_cast<unsigned int>(carry) & 0x7FFFu) << 16)
            + static_cast<unsigned int>(carry >> 15);
        const int reduced = static_cast<int>(next - 0x7FFFFFFFu);
        return reduced < 0 ? next : static_cast<unsigned int>(reduced);
}

int ricochetRandomStep(int seed)
{
    return static_cast<int>(ricochetRandomHalfStep(ricochetRandomHalfStep(
        static_cast<unsigned int>(seed), 24112, true), 26143, false));
}

// THE cone IS A fixed 0.2 here. DefaultPenetrateComp scales its identical draw by the surface
// material's penetrationDeviation; ricochet does not consult the material at all - the spread is
// the same for every surface in the game.
const float kRicochetConeScale = 0.2f;

RandomSample ricochetRandomDeviation(int state)
{
    const float raw = static_cast<float>(((state >> 7) | 1) + 1);
#if DEDICATED
    // ELF 0x082993A3..0x082993E5; dedicated PE 0x005B98EF..0x005B98FE:
    // no deviation store before multiplication (64 / 53 significand bits).
    return bf2x87::mul(bf2x87::sub(bf2x87::wide(0.5f),
        bf2x87::mul(bf2x87::wide(raw), bf2x87::wide(5.9604645e-8f))),
        bf2x87::wide(kRicochetConeScale));
#else
    return (0.5f - raw * 5.9604645e-8f) * kRicochetConeScale;
#endif
}

} // namespace

// Construction and the leaf boilerplate. 28 bytes: ProjectileComp's 16, the second vptr, this
// leaf's reference count, and the template. No per-instance state - ricochet is a pure transform.
DefaultRicochetComp::DefaultRicochetComp(DefaultRicochetCompTemplate* objectTemplate)
    : m_refCount(1)
    , m_template(objectTemplate)
{
    ProjectileComp::m_refCount = 1;
    m_object = 0;
    m_initObject = 0;
}

// BF2.exe 0x0061A1B0; dedicated PE 0x005B9BC0; ELF D0 0x08298E60.
DefaultRicochetComp::~DefaultRicochetComp() {}

void DefaultRicochetComp::addRef() { ++m_refCount; }
int  DefaultRicochetComp::getRef() { return m_refCount; }

int DefaultRicochetComp::release()
{
    const int remaining = m_refCount - 1;
    const bool last = (m_refCount == 1);
    m_refCount = remaining;
    if (last && this)
        delete this;
    return remaining;
}

void* DefaultRicochetComp::queryInterface(unsigned int iid) const
{
    DefaultRicochetComp* const self = const_cast<DefaultRicochetComp*>(this);

    if (iid == IID_IBase || iid == IID_IObjectComponent)
        return static_cast<IObjectComponent*>(self);
    if (iid == IID_IProjectileComp || iid == IID_IProjectileRicochetComp)
        return static_cast<IProjectileRicochetComp*>(self);
    return 0;
}

unsigned int DefaultRicochetComp::getInterfaceID() const
{
    return IID_IProjectileRicochetComp;
}

bool DefaultRicochetComp::hasUpdate() const { return false; }
void DefaultRicochetComp::updateComponent(float, unsigned int) {}
void DefaultRicochetComp::activate() {}

// Attempts a reflected, randomly perturbed bounce and returns whether energy is sufficient.
// Writes reduced currentDamage before the gate and never restores it on failure.
// Preserves speed magnitude, adds physics-frame velocity correction and draws a fixed 0.2 deviation cone.
// On success updates position/clock and schedules lifetime scaled by retainedFraction from original launch time.
bool DefaultRicochetComp::ricochet(const Vec3& impactOffset,
                                   const Vec3& incomingVelocity,
                                   const Vec3& surfaceNormal,
                                   float retainedFraction,
                                   float baseProjectileDamage,
                                   float sampledLifetime,
                                   float& lastRicochetTime,
                                   Vec3& ricochetWorldPosition,
                                   float& currentDamage)
{
    IObject* const projectile = m_initObject;

    // Written unconditionally - see the note above.
    const Vec3 here = projectile->getAbsolutePosition();
    currentDamage =
        static_cast<GenericProjectile*>(projectile)->getDamage(here) * retainedFraction;

    if (baseProjectileDamage * 0.1f > currentDamage)
        return false;

    IPhysicsNode* const node = static_cast<IPhysicsNode*>(
        object_detail::LayoutAccess::physicsNode(projectile));

    // stage 2: reflect, then correct into the surface's frame
    namespace F = projectile_frame;
    const F::Registers v = F::load(incomingVelocity), n = F::load(surfaceNormal);
    F::Real along;
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x08298F24..0x08298FA8: dot stays extended through reflection.
    along = F::add(F::add(F::mul(v.y,n.y),F::mul(n.x,v.x)),F::mul(v.z,n.z));
#else
    // BF2.exe 0x0061A271..0x0061A2AE; dedicated PE 0x005B9791..:
    // y/z terms first; dot and x's reflected product are spilled.
    along = F::Real(F::store(F::add(F::add(F::mul(v.y,n.y),F::mul(v.z,n.z)),F::mul(v.x,n.x))));
#endif
    F::Real px = F::mul(F::add(n.x,n.x),along);
#if !(DEDICATED && !defined(_MSC_VER))
    px = F::Real(F::store(px));
#endif
    Vec3 direction;
    direction.x = F::store(F::sub(v.x,px));
    direction.y = F::store(F::sub(v.y,F::mul(F::add(n.y,n.y),along)));
    F::Real doubledZ = F::add(n.z,n.z);
#if !(DEDICATED && !defined(_MSC_VER))
    doubledZ = F::Real(F::store(doubledZ));
#endif
    direction.z = F::store(F::sub(v.z,F::mul(doubledZ,along)));

    const Vec3& nodeSpeed = node->getPositionalSpeed();
    direction.x = F::store(F::add(F::sub(F::Real(nodeSpeed.x),v.x),F::Real(direction.x)));
    direction.y = F::store(F::add(F::sub(F::Real(nodeSpeed.y),v.y),F::Real(direction.y)));
    // Both PE images spill the z correction before adding it to reflection.
    F::Real dz = F::sub(F::Real(nodeSpeed.z),v.z);
#if !(DEDICATED && !defined(_MSC_VER))
    dz = F::Real(F::store(dz));
#endif
    direction.z = F::store(F::add(dz,F::Real(direction.z)));

    // stage 3: rebuild the frame and perturb it
    // Mat4 is a flat float[16] in this tree; row 2 is the direction of travel.
    Mat4 frame = projectile->getAbsoluteTransformation();

    Vec3 row2 = direction;
#if DEDICATED && !defined(_MSC_VER)
    F::normalise(row2,F::lengthZYX(F::load(direction)),true);
#else
    F::normalisePe(row2);
#endif

    Vec3 row1;
    row1.x = frame.m[4]; row1.y = frame.m[5]; row1.z = frame.m[6];

    const F::Registers initialRight = F::cross(F::load(row1),F::load(row2));
    Vec3 row0 = F::stored(initialRight);
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x082991A0..0x0829925A retains the right row for the up cross.
    row1 = F::stored(F::cross(F::load(row2),initialRight));
#else
    // BF2.exe 0x0061A342 spills z without popping it, then uses it for up.x.
    const F::Registers peRight = F::load(row0), peForward = F::load(row2);
    const F::Registers initialUp = {
        F::sub(F::mul(peForward.y,initialRight.z),F::mul(peForward.z,peRight.y)),
        F::sub(F::mul(peForward.z,peRight.x),F::mul(peForward.x,peRight.z)),
        F::sub(F::mul(peForward.x,peRight.y),F::mul(peForward.y,peRight.x))};
    row1 = F::stored(initialUp);
#endif

    // The speed the bounce keeps - taken from the unperturbed reflected vector, before the cone.
    const F::Registers d = F::load(direction);
#if DEDICATED && !defined(_MSC_VER)
    const float speed = F::speed(F::lengthZYX(d));
#else
    const float speed = F::speed(F::add(F::add(F::mul(d.x,d.x),F::mul(d.z,d.z)),F::mul(d.y,d.y)));
#endif

    const unsigned int tick = static_cast<unsigned int>(WorldPref::getTickCount());
    const int first = ricochetRandomStep(static_cast<int>(tick % 0x3FF));
    const int second = ricochetRandomStep(first);
    g_ricochetRandomState = second;

    const auto deviationA = ricochetRandomDeviation(first);
    const auto deviationB = ricochetRandomDeviation(second);

#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x0829940D..0x082994BD: add row0 first. Only X's first
    // partial is popped to float (0x0829942F), then reloaded at 0x08299483.
    const float partialX = bf2x87::store(bf2x87::add(bf2x87::mul(bf2x87::wide(row0.x), deviationA), bf2x87::wide(row2.x)));
    const F::Registers perturbed = {
        F::add(F::mul(F::Real(row1.x),deviationB),F::Real(partialX)),
        F::add(F::add(F::mul(F::Real(row0.y),deviationA),F::Real(row2.y)),F::mul(F::Real(row1.y),deviationB)),
        F::add(F::add(F::mul(F::Real(row0.z),deviationA),F::Real(row2.z)),F::mul(F::Real(row1.z),deviationB))};
    row2 = F::stored(perturbed);
    F::normalise(row2,F::lengthZYX(perturbed),false);
#else
    // BF2.exe 0x0061A3D4..0x0061A464; dedicated PE 0x005B98FE..0x005B998E.
    // Both additions store; y/z products have their own float temporaries.
    for (int i = 0; i != 3; ++i) {
        F::Real a = F::mul(F::Real((&row0.x)[i]),deviationA);
        F::Real b = F::mul(F::Real((&row1.x)[i]),deviationB);
        if (i) { a = F::Real(F::store(a)); b = F::Real(F::store(b)); }
        const float partial = F::store(F::add(F::Real((&row2.x)[i]),a));
        (&row2.x)[i] = F::store(F::add(F::Real(partial),b));
    }
    F::normalisePe(row2);
#endif
    // [CHOSEN, not recovered] docs/retail-fixes.md: A ricochet never leaves into the surface it bounces off.
    ricochet_exit::keepOutOfSurface(row2, incomingVelocity, surfaceNormal);
    F::rebuild(row0,row1,row2,false);

    frame.m[0] = row0.x; frame.m[1] = row0.y; frame.m[2] = row0.z;
    frame.m[4] = row1.x; frame.m[5] = row1.y; frame.m[6] = row1.z;
    frame.m[8] = row2.x; frame.m[9] = row2.y; frame.m[10] = row2.z;

    // stage 4: commit
    Vec3 newSpeed;
    newSpeed.x = F::store(F::mul(F::Real(row2.x),F::Real(speed)));
    newSpeed.y = F::store(F::mul(F::Real(row2.y),F::Real(speed)));
    newSpeed.z = F::store(F::mul(F::Real(row2.z),F::Real(speed)));

    const Vec3& current = projectile->getAbsolutePosition();
    Vec3 world;
    world.x = impactOffset.x + current.x;
    world.y = impactOffset.y + current.y;
    world.z = impactOffset.z + current.z;

    // The bounce starts from the impact point: it is the stored translation, not the end of this
    // tick's sweep.
    frame.m[12] = world.x;
    frame.m[13] = world.y;
    frame.m[14] = world.z;
    projectile->setAbsoluteTransformation(frame);
    node->setPositionalSpeed(newSpeed);

    ricochetWorldPosition = world;

    // ELF 0x082997A9..0x082997E0: FSTS copies the product without
    // narrowing its live register. PE 0x0061A562..0x0061A585 (client) /
    // 0x005B9A92..0x005B9AB5 (dedicated) also keeps the product live.
    const float total = projectile_frame::store(projectile_frame::add(
        projectile_frame::mul(projectile_frame::Real(sampledLifetime),
                              projectile_frame::Real(retainedFraction)),
        projectile_frame::Real(static_cast<GenericProjectile*>(projectile)->getWorldLaunchTime())));
#if DEDICATED && !defined(_MSC_VER)
    const float remaining = bf2x87::store(bf2x87::sub(bf2x87::wide(total),
        bf2x87::wide(static_cast<float>(WorldPref::getWorldTime()))));
#elif DEDICATED
    // Dedicated PE subtracts at PC53.
    const float remaining = static_cast<float>(static_cast<double>(total) - WorldPref::getWorldTime());
#else
    // BF2.exe 0x0061A57A: one PC24 subtraction of exact double loads.
    const float remaining = bf2fp24::sub(total, WorldPref::getWorldTime());
#endif
    objectManager->postMessage(projectile, static_cast<TemplateMessage>(29), remaining);

    lastRicochetTime = static_cast<float>(g_system->getExactTime());
    return true;
}

// DefaultRicochetCompTemplate::DefaultRicochetCompTemplate - 0x8299A00, 28 B. The two vptrs and a
// reference count; this template carries NO tuning at all - which is consistent with the component
// never consulting it, and with the cone scale being the literal 0.2 above.
// BF2.exe 0x0061A610; bf2_w32ded.exe 0x005B9B40.
DefaultRicochetCompTemplate::DefaultRicochetCompTemplate()
    : m_refCount(1)
{
}

// The complete template face. ELF primary vtable 0x88BF628 and PE primary vtable 0x7DCE60 agree:
// this leaf carries no authored state, all three lifecycle callbacks are genuine empty bodies, and
// makeScript writes an empty buffer through the IConsoleSaveable secondary face.
void DefaultRicochetCompTemplate::addRef() { ++m_refCount; }
int DefaultRicochetCompTemplate::getRef() { return m_refCount; }

int DefaultRicochetCompTemplate::release()
{
    const int remaining = --m_refCount;
    if (remaining == 0)
        ::operator delete(this);
    return remaining;
}

void* DefaultRicochetCompTemplate::queryInterface(unsigned int iid) const
{
    DefaultRicochetCompTemplate* const self =
        const_cast<DefaultRicochetCompTemplate*>(this);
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

unsigned int DefaultRicochetCompTemplate::getClassID() const
{
    return CID_DefaultRicochetCompTemplate;
}

unsigned int DefaultRicochetCompTemplate::getInterfaceID()
{
    return IID_IProjectileRicochetCompTemplate;
}

IObjectComponent* DefaultRicochetCompTemplate::createComponent()
{
    return new DefaultRicochetComp(this);
}

void DefaultRicochetCompTemplate::objectCreated(IObject*) {}
void DefaultRicochetCompTemplate::objectDestroyed(IObject*) {}
void DefaultRicochetCompTemplate::setTemplate(IObjectTemplate*) {}

void* DefaultRicochetCompTemplate::queryImplementation(unsigned int classId)
{
    return classId == getClassID() ? this : 0;
}

bool DefaultRicochetCompTemplate::makeScript(io::IStream* stream)
{
    std::ostringstream script;
    const std::string text = script.str();
    return stream->write(text.c_str(), static_cast<unsigned int>(text.length())) == text.length();
}

} // namespace world
} // namespace hfe
} // namespace dice
