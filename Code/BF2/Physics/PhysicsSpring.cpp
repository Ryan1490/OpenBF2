#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../Platform/NumericPolicyCheck.h"
#endif

// Wheel-spring integration and wheel rotation. [INFERRED] Source path.

#include "PhysicsSpring.h"
#include "EngineArithmetic.h"
#include "MomentArithmetic.h"
#include "ResponseArithmetic.h"

#include <math.h>

#include "BasicPhysicsSystem.h"                              // basicPhysicsSystem->getGravity (+0x20)
#include "IResponsePhysics.h"                                // get/setPermanentGrip (+0x80 / +0x84)
#include "../Core/Debug.h"                                   // the "not mobile" abort
#include "../Core/Ids.h"
#include "../Core/PredictionReplay.h"                       // [CHOSEN, not recovered] rotateWheel replay guard
#include "../Game/Objects/EngineTemplate.h"                  // the engine template's differential (+0x3CC)
#include "../Game/Objects/IObject.h"
#include "../Game/Objects/IObjectTemplate.h"                 // getName, for that abort
#include "../Game/Objects/Game/EngineBase.h"                 // the driven-wheel branch
#include "../Game/Objects/Game/Spring.h"                     // m_occupied (+0x13E), getEngine (+0x180)
#include "../Game/Objects/ObjectLayoutAccess.h"              // the object's +0x04 flags, +0x44, +0x48
#include "../Game/Objects/TemplateLeaves.h"                  // SpringTemplate::getStrength / getDamping
#include "../Game/Utility/Vars.h"
#include "../Math/Mat4.h"
#include "../Platform/X87Compat.h"

namespace dice {
namespace hfe {
namespace world {

extern IBase* basicPhysicsSystem;                            // ds:0x8B2784C - Core/Globals.cpp

namespace {
    // Shared sleep overrides and spring-integration tuning handles, initialized in their original order.
    int* const   g_phyForceSleeping = hfe::Vars::getInt("phy-force-sleeping", 0);     // ds:0x8AB0840
    int* const   g_phyForceAwake    = hfe::Vars::getInt("phy-force-awake", 0);        // ds:0x8AB0844
    float* const g_phyFriWheel      = hfe::Vars::getFloat("phy-fri-wheel", 0.99f);    // ds:0x8AB0848
    float* const g_phyFriWheel2     = hfe::Vars::getFloat("phy-fri-wheel2", 1.0f);    // ds:0x8AB084C
    float* const g_wheelInertia     = hfe::Vars::getFloat("wheel-inertia", 0.1f);     // ds:0x8AB0850
}

#if !DEDICATED
void (*PhysicsSpring::s_beforeSeating)(IObject& wheel) = 0;                          // [CHOSEN, not recovered] docs/split-step.md
#endif

// PhysicsNode(); the vptr; the own block zeroed, the count 1, the template
// remembered - and PhysicsNode's fixToParent (+0x11C) cleared.
PhysicsSpring::PhysicsSpring(const SpringTemplate* springTemplate, const IObject*)
    : PhysicsNode()
{
    m_refCount = 1;                                                                  // +0x22C
    m_relationToParentPosition.x = m_relationToParentPosition.y = m_relationToParentPosition.z = 0.0f;   // +0x234
    m_deflection.x = m_deflection.y = m_deflection.z = 0.0f;         // +0x240
    m_float24C = 0.0f;
    m_wheelSpin = 0.0f;
    m_wheelAngle = 0.0f;
    m_fixToParent = false;                                                           // +0x11C
    m_template = springTemplate;                                                     // +0x230
}

PhysicsSpring::~PhysicsSpring() {}                                                   // 0x82AB820: ~PhysicsNode

// The quartet - 0x82AB870 / 0x82AB890 / 0x82AB8A0 / 0x82AB8E0.
void PhysicsSpring::addRef()  { ++m_refCount; }
int  PhysicsSpring::getRef()  { return m_refCount; }
int  PhysicsSpring::release()
{
    const int left = m_refCount - 1;
    const bool last = (m_refCount == 1);
    m_refCount = left;
    if (last)
        delete this;                                                                 // vslot +0x14
    return left;
}

void* PhysicsSpring::queryInterface(unsigned int iid) const
{
    if (iid == IID_IBase || iid == IID_IPhysicsNode)
        return const_cast<PhysicsSpring*>(this);
    return 0;
}


// BF2.exe 0x00683B20.
void PhysicsSpring::setRelationToParentPosition(const Vec3& position)
{
    m_relationToParentPosition = position;
}

// ELF 0x082AA770 / PE 0x00683970. The inherited reset(bool) does not clear this state.
void PhysicsSpring::reset()
{
    PhysicsNode::reset(true);
    m_deflection.x = m_deflection.y = m_deflection.z = 0.0f;
    m_float24C = 0.0f;
    m_wheelSpin = 0.0f;
    m_wheelAngle = 0.0f;
}

// The sleep quartet. phy-force-awake == 1 pins the node awake (sleepiness = the timeout, the object
// ticks); phy-force-sleeping == 1 pins it asleep. Otherwise: going to sleep clears the object's
// 0x800 tick flag, and setSleepiness(<= 0) on a ticking object additionally seats the object at
// relation - parentInverse3x3 * defaultPosition (its rest position); waking raises the flag when
// the node was asleep and reloads the timeout.
void PhysicsSpring::setIsSleeping()
{
    if (*g_phyForceAwake == 1)
    {
        m_sleepiness = m_sleepTimeout;                                               // +0x68 <- +0x64
        m_object->updateFlags(0x800u, 0u);                                           // +0x10 object
        return;
    }
    m_sleepiness = 0;
    m_object->updateFlags(0u, 0x800u);
    m_wheelAngle = 0.0f;
}

void PhysicsSpring::setSleepiness(int sleepiness)
{
    if (*g_phyForceAwake == 1)
    {
        m_sleepiness = m_sleepTimeout;
        m_object->updateFlags(0x800u, 0u);
        return;
    }
    if (*g_phyForceSleeping == 1)
    {
        m_sleepiness = 0;
        m_object->updateFlags(0u, 0x800u);
        return;
    }
    if (sleepiness <= 0)
    {
        if (object_detail::LayoutAccess::flags(m_object) & 0x800u)                   // object +0x04
        {
            m_object->updateFlags(0u, 0x800u);
            const Mat4& inv = m_object->getParent()->getInvAbsoluteTransformation();  // parent's slot 34
            const float* m = inv.m;
#if DEDICATED && !defined(_MSC_VER)
            // ELF 0x082AB3F2..0x082AB47D: X/Y/Z products stay live through relation subtraction.
            using namespace moment_arithmetic;
            const Vec3 rest=springRest(m,m_deflection,m_relationToParentPosition);
#else
            Vec3 d;
            d.x = m[0] * m_deflection.x + m[4] * m_deflection.y + m[8]  * m_deflection.z;
            d.y = m[1] * m_deflection.x + m[5] * m_deflection.y + m[9]  * m_deflection.z;
            d.z = m[2] * m_deflection.x + m[6] * m_deflection.y + m[10] * m_deflection.z;
            Vec3 rest;
            rest.x = m_relationToParentPosition.x - d.x;
            rest.y = m_relationToParentPosition.y - d.y;
            rest.z = m_relationToParentPosition.z - d.z;
#endif
            m_object->setRelativePosition(rest);                                     // slot 57
            m_wheelAngle = 0.0f;
        }
    }
    else
    {
        if (!(object_detail::LayoutAccess::flags(m_object) & 0x800u))
            m_object->updateFlags(0x800u, 0u);
    }
    m_sleepiness = sleepiness;
}

void PhysicsSpring::setIsSleepier()
{
    if (*g_phyForceAwake == 1)
        return;
    if (m_sleepiness > 1)
    {
        --m_sleepiness;
    }
    else if (m_sleepiness == 1)
    {
        m_sleepiness = 0;
        m_object->updateFlags(0u, 0x800u);
        m_wheelAngle = 0.0f;
    }
}

void PhysicsSpring::setIsAwake()
{
    if (*g_phyForceSleeping == 1)
        return;
    if (m_sleepiness <= 0)
        m_object->updateFlags(0x800u, 0u);
    m_sleepiness = m_sleepTimeout;
}

// with a positive template strength the rest deflection is
// -gravity / (4 strength) * 1.5, else 0.15; clamped to [0, 1] and scaled by the static `mod` (-1.0
// in the image); stored as the y of a (0, y, 0) default position, which is returned.
const Vec3& PhysicsSpring::calcDefaultPosition(const SpringTemplate* springTemplate, const IObject*)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x082AB5B0..0x082AB667. Strength spills across gravity; quotient/clamps remain live.
    using namespace bf2x87;
    const float strength=springTemplate->getStrength();
    Real y=wide(0.15000001f);
    if (greater(wide(strength),wide(0)))
        y=mul(div(-wide(static_cast<IPhysicsSystem*>(basicPhysicsSystem)->getGravity()),
            mul(wide(strength),wide(4))),wide(1.5f));
    if (greater(y,wide(1))) y=wide(1);
    if (less(y,wide(0))) y=wide(0);
    m_deflection.x=m_deflection.z=0;
    m_deflection.y=store(mul(y,wide(-1)));
    return m_deflection;
#else
    static const float mod = -1.0f;                                                  // calcDefaultPosition(...)::mod
    const float strength = springTemplate->getStrength();                            // template +0x198
    float y;
    if (strength > 0.0f)
        y = -static_cast<IPhysicsSystem*>(basicPhysicsSystem)->getGravity() / (strength * 4.0f) * 1.5f;   // +0x20
    else
        y = 0.15000001f;
    if (y < 0.0f)      y = 0.0f;
    else if (y > 1.0f) y = 1.0f;
    m_deflection.x = 0.0f;
    m_deflection.z = 0.0f;
    m_deflection.y = y * mod;
    return m_deflection;
#endif
}

// BF2.exe 0x68429D; dedicated PE 0x62E12C; ELF 0x082AB2AD retain unordered radii.
float PhysicsSpring::getWheelRadius() const
{
    const float r = m_object->getPhysicBoundingRadius();                             // slot 38
    return r < 0.1f ? 0.1f : r;
}

// Applies suspension force to the root, reseats the wheel and advances its spin for dt.
// Follows root sleepiness with a one-tick offset; sleeping springs do no work.
// Unoccupied gripping wheels lose spin. Geared wheel spin follows differential RPM through inertia;
// only that branch converts linear speed by the wheel radius. Preserve the anchor/arm arithmetic.
void PhysicsSpring::updatePhysics(float dt)
{
    const Spring* spring = static_cast<const Spring*>(m_object);

    IResponsePhysics* response =
        static_cast<IResponsePhysics*>(object_detail::LayoutAccess::responsePhysics(m_object));   // object +0x48
    if (response && (response->getPermanentGrip() & 0x10) != 0)                      // +0x80
    {
        if (spring->m_occupied)                                                      // object +0x13E
        {
            response->setPermanentGrip(20);                                          // +0x84
        }
        else
        {
            response->setPermanentGrip(18);
            m_wheelSpin = 0.89999998f * m_wheelSpin;
        }
    }

    IPhysicsNode* root =
        static_cast<IPhysicsNode*>(object_detail::LayoutAccess::physicsNode(getRootParent(m_object)));   // root +0x44
    if (!root)
        return;

    if (!root->getIsMobile())                                                        // +0x134
    {
        Debug(DEBUGTYPE_6, "Game/Objects/Vehicle/PhysicsSpring.cpp", 107, "")
            << "Root parent \"" << getRootParent(m_object)->getTemplate()->getName()
            << "\" not mobile, but have a child of type spring.";
    }

#if DEDICATED && !defined(_MSC_VER)
    using namespace response_arithmetic;
    const int follow=bf2x87::lowWord(static_cast<std::int64_t>(root->getSleepiness())-1);
#else
    const int follow = root->getSleepiness() - 1;                                    // +0x128
#endif
    setSleepiness(follow >= 0 ? follow : 0);
    if (getIsSleeping())                                                             // +0x11C
        return;

    const Vec3 previous = m_deflection;                                              // last tick's

    // The anchor: the parent's 3x3 applied to the relation, plus the parent's position.
    const float* const pm = m_object->getParent()->getAbsoluteTransformation().m;    // parent's slot 33
    Vec3 offset;
    const Vec3& relation = m_relationToParentPosition;
#if !DEDICATED || defined(_WIN32)
    // BF2.exe 0x5A1710; dedicated PE 0x5806A0: component-specific association,
    // retaining products and sums until each component's float store.
    offset.x = bf2x87::store(bf2x87::add(bf2x87::add(bf2x87::mul(pm[8], relation.z),
        bf2x87::mul(pm[4], relation.y)), bf2x87::mul(pm[0], relation.x)));
    offset.y = bf2x87::store(bf2x87::add(bf2x87::add(bf2x87::mul(pm[1], relation.x),
        bf2x87::mul(pm[9], relation.z)), bf2x87::mul(pm[5], relation.y)));
    offset.z = bf2x87::store(bf2x87::add(bf2x87::add(bf2x87::mul(pm[2], relation.x),
        bf2x87::mul(pm[10], relation.z)), bf2x87::mul(pm[6], relation.y)));
#else
    // ELF 0x082AA8CC..0x082AA93A: X/Y/Z each accumulate columns 0, 1, 2.
    offset.x = bf2x87::store(bf2x87::add(bf2x87::add(bf2x87::mul(pm[0], relation.x),
        bf2x87::mul(pm[4], relation.y)), bf2x87::mul(pm[8], relation.z)));
    offset.y = bf2x87::store(bf2x87::add(bf2x87::add(bf2x87::mul(pm[1], relation.x),
        bf2x87::mul(pm[5], relation.y)), bf2x87::mul(pm[9], relation.z)));
    offset.z = bf2x87::store(bf2x87::add(bf2x87::add(bf2x87::mul(pm[2], relation.x),
        bf2x87::mul(pm[6], relation.y)), bf2x87::mul(pm[10], relation.z)));
#endif

    const Vec3& parentPosition = m_object->getParent()->getAbsolutePosition();        // slot 27
    Vec3 anchor;
    anchor.x = parentPosition.x + offset.x;
    anchor.y = parentPosition.y + offset.y;
    anchor.z = parentPosition.z + offset.z;

    // The arm the force is applied at, measured from the root.
    const Vec3& rootPosition = root->getAbsolutePosition();                          // +0x48
    Vec3 arm;
    arm.x = anchor.x - rootPosition.x;
    arm.y = anchor.y - rootPosition.y;
    arm.z = anchor.z - rootPosition.z;

    // and straight back again - see the header block.
    const Vec3& rootPositionAgain = root->getAbsolutePosition();
    anchor.x = rootPositionAgain.x + arm.x;
    anchor.y = rootPositionAgain.y + arm.y;
    anchor.z = rootPositionAgain.z + arm.z;

    const Vec3& wheelPosition = m_object->getAbsolutePosition();                     // slot 27
    m_deflection.x = anchor.x - wheelPosition.x;
    m_deflection.y = anchor.y - wheelPosition.y;
    m_deflection.z = anchor.z - wheelPosition.z;
#if DEDICATED && !defined(_MSC_VER)
    // ELF 082AAA40..082AAA61 retains a local copy across the transform and tuning callbacks.
    const Vec3 deflection=m_deflection;
#endif

#if !DEDICATED
    if (s_beforeSeating)                                                             // [CHOSEN, not recovered] docs/split-step.md
        s_beforeSeating(*m_object);
#endif
    // The wheel goes back to its rest offset - identity, translated by the relation.
    Mat4 seat = Mat4::getIdentity();
    seat.m[12] = m_relationToParentPosition.x;
    seat.m[13] = m_relationToParentPosition.y;
    seat.m[14] = m_relationToParentPosition.z;
    m_object->setRelativeTransformation(seat);                                       // slot 59

    // ELF 0x082AAB37..0x082AAB84 retains the reciprocal and each difference
    // until the velocity stores. Both PE images spill the reciprocal and Z difference.
#if DEDICATED && !defined(_MSC_VER)
    const Vec3& velocityDeflection = deflection;
#else
    const Vec3& velocityDeflection = m_deflection;
#endif
    bf2x87::Real invDt = bf2x87::div(1.0f, dt);
    bf2x87::Real deltaZ = bf2x87::sub(velocityDeflection.z, previous.z);
#if !DEDICATED || defined(_WIN32)
    // BF2.exe 0x684035..0x684082; dedicated PE 0x62DF1D..0x62DF58.
    invDt = bf2x87::wide(bf2x87::store(invDt));
    deltaZ = bf2x87::wide(bf2x87::store(deltaZ));
#endif
    Vec3 velocity;
    velocity.x = bf2x87::store(bf2x87::mul(bf2x87::sub(velocityDeflection.x, previous.x), invDt));
    velocity.y = bf2x87::store(bf2x87::mul(bf2x87::sub(velocityDeflection.y, previous.y), invDt));
    velocity.z = bf2x87::store(bf2x87::mul(deltaZ, invDt));

    const float strength = m_template->getStrength();                                // template +0x198
    const float gravity = static_cast<IPhysicsSystem*>(basicPhysicsSystem)->getGravity();
#if !DEDICATED || defined(_WIN32)
    // BF2.exe 0x68409A / constant 0x90ACD0; dedicated PE 0x62DF6E / 0x7ED9E8.
    const bf2x87::Real gravityScale = bf2x87::mul(gravity, -0.10183300077915192f);
#else
    // ELF 0x082AABAB: division, followed by strength multiply and one float store.
    const bf2x87::Real gravityScale = bf2x87::div(gravity, -9.8199997f);
#endif
    const float k = bf2x87::store(bf2x87::mul(gravityScale, strength));
    const float damping = m_template->getDamping();                                  // template +0x194

#if DEDICATED && !defined(_MSC_VER)
    // ELF 082AAC05..082AAC92: negate the live spring/damping sum before the argument store.
    const Vector force=plus(times(load(deflection),wide(k)),times(load(velocity),wide(damping)));
    const Vec3 reaction=stored(times(force,wide(-1)));
#else
    Vec3 force;
    // ELF 0x082AABCB..0x082AAC92 keeps both products through each addition.
    force.x = bf2x87::store(bf2x87::add(bf2x87::mul(k, m_deflection.x),
        bf2x87::mul(damping, velocity.x)));
    bf2x87::Real springY = bf2x87::mul(k, m_deflection.y);
    bf2x87::Real springZ = bf2x87::mul(k, m_deflection.z);
    bf2x87::Real dampingY = bf2x87::mul(damping, velocity.y);
    bf2x87::Real dampingZ = bf2x87::mul(damping, velocity.z);
#if !DEDICATED || defined(_WIN32)
    // BF2.exe 0x6840BF..0x6840E9; dedicated PE 0x62DF8F..0x62DFAF.
    // Y/Z products spill separately, unlike X and the ELF's three components.
    springY = bf2x87::wide(bf2x87::store(springY));
    springZ = bf2x87::wide(bf2x87::store(springZ));
    dampingY = bf2x87::wide(bf2x87::store(dampingY));
    dampingZ = bf2x87::wide(bf2x87::store(dampingZ));
#endif
    force.y = bf2x87::store(bf2x87::add(springY, dampingY));
    force.z = bf2x87::store(bf2x87::add(springZ, dampingZ));

    Vec3 reaction;
    reaction.x = -force.x;
    reaction.y = -force.y;
    reaction.z = -force.z;
#endif
    root->addAccelerationAtRelativePosition(arm, reaction);                          // +0x94

    EngineBase* engine = static_cast<EngineBase*>(spring->getEngine());              // Spring's own slot +0x180
    IResponsePhysics* grip =
        static_cast<IResponsePhysics*>(object_detail::LayoutAccess::responsePhysics(m_object));

    // Retail tests AL after getEngineType(), not the full int. c_ETNewCar2 is stored as 0xC2,
    // whose low byte is signed-negative; it must leave before the old geared-wheel coupling.
    if (engine && (static_cast<unsigned int>(engine->getEngineType()) & 0x80u) != 0) // engine +0x1AC
    {
        m_wheelSpin = *g_phyFriWheel2 * m_wheelSpin;
        rotateWheel(m_wheelSpin, dt);
        return;
    }

    m_wheelSpin = *g_phyFriWheel * m_wheelSpin;
    if (grip && (grip->getPermanentGrip() & 0x88) != 0 && engine && (engine->getEngineType() & 0x40) != 0)
    {
        float spin = m_wheelSpin;
        if (engine->m_byte1DC)                                                       // engine +0x1DC
        {
#if !DEDICATED || defined(_WIN32)
            // Both PEs multiply spin before 0.9; ELF multiplies it last.
            const bf2x87::Real scaled = bf2x87::mul(bf2x87::mul(
                bf2x87::mul(dt, 30.0f), m_wheelSpin), 0.89999998f);
#else
            const bf2x87::Real scaled = bf2x87::mul(m_wheelSpin,
                bf2x87::mul(bf2x87::mul(dt, 30.0f), 0.89999998f));
#endif
            spin = bf2x87::store(scaled);
#if !DEDICATED
            // BF2.exe 0x6841FD..0x684210 tests the retained value after its float spill.
            if (bf2x87::abs(scaled) < bf2x87::wide(0.1f))
#else
            // ELF 0x082AAD64..0x082AAD90 / dedicated PE 0x62E0B0 -> 0x553920
            // reload the scaled float before testing; unordered values are retained.
            if (fabsf(spin) < 0.1f)
#endif
                spin = 0.0f;
        }

#if !DEDICATED || defined(_WIN32)
        // BF2.exe 0x684224/0x683A80; dedicated PE 0x62E0C4/0x62E170:
        // RPM first, then a float numerator and an unstored ratio.
        const float rpm = bf2x87::store(bf2x87::engineRegister(engine->getCurrentDifferentialRPM(getRelativePosition().x)));
        const float numerator = bf2x87::store(bf2x87::mul(3.5f, engine->m_template->m_differential));
        const bf2x87::Real ratio = bf2x87::div(numerator, bf2x87::engineRegister(engine->getGearRatio(engine->m_gear)));
#else
        // ELF 0x082AADC3..0x082AADEB: ratio stored before the RPM call.
        const float numerator = bf2x87::store(bf2x87::mul(3.5f, engine->m_template->m_differential));
        const bf2x87::Real ratio = bf2x87::wide(bf2x87::store(
            bf2x87::div(numerator, bf2x87::engineRegister(engine->getGearRatio(engine->m_gear)))));
        const bf2x87::Real rpm = bf2x87::engineRegister(engine->getCurrentDifferentialRPM(getRelativePosition().x));
#endif
        bf2x87::Real driven = bf2x87::add(
            bf2x87::mul(bf2x87::mul(rpm, ratio), engine->m_soundInput),
            bf2x87::mul(bf2x87::sub(1.0f, engine->m_soundInput), spin));
#if DEDICATED && defined(_WIN32)
        // Dedicated PE 0x62E0F5 spills driven before its threshold helper.
        driven = bf2x87::wide(bf2x87::store(driven));
#endif
#if !DEDICATED
        // BF2.exe 0x684252..0x684265 tests the register value.
        if (bf2x87::abs(driven) < bf2x87::wide(0.001f))
#else
        // ELF 0x082AAE1C..0x082AAE45 tests a float spill, retaining wide driven;
        // dedicated PE 0x62E0FA tests its already-spilled driven. NaNs survive.
        if (fabsf(bf2x87::store(driven)) < 0.001f)
#endif
            driven = bf2x87::wide(0.0f);

        m_wheelSpin = bf2x87::store(bf2x87::add(bf2x87::mul(bf2x87::sub(driven, spin),
            bf2x87::mul(bf2x87::mul(dt, 30.0f), *g_wheelInertia)), spin));
    }
    rotateWheel(m_wheelSpin / getWheelRadius(), dt);
}

// Advances and wraps wheel angle, then rotates its mesh about local X. rotateUV wheels
// retain the angle without changing the mesh. Uses the relative transform when parented
// and the absolute transform otherwise.
void PhysicsSpring::rotateWheel(float angularStep, float dt)
{
    // [CHOSEN, not recovered] The wheel angle is visual state the prediction replay does not roll back:
    // every re-simulation of a tick turned the wheel again, so wheels and tracks spun too fast (about
    // 1.5x at 30 Hz on localhost, more with ping). The wheel now turns only on the real tick.
    if (prediction_replay::active())
        return;
    // BF2.exe 0x683B50..0x683B9A; dedicated PE 0x62DA73..0x62DABB;
    // ELF 0x082AB03F..0x082AB069 / 0x082AB260: compare and wrap the register
    // value, despite its earlier float store. Only one revolution is removed.
    const bf2x87::Real advanced = bf2x87::add(bf2x87::mul(dt, angularStep), m_wheelAngle);
    m_wheelAngle = bf2x87::store(advanced);
    if (advanced <= bf2x87::wide(-3.1415927f))
        m_wheelAngle = bf2x87::store(bf2x87::add(advanced, 6.2831855f));
    else if (advanced >= bf2x87::wide(3.1415927f))
        m_wheelAngle = bf2x87::store(bf2x87::sub(advanced, 6.2831855f));

    // The ELF reads the template off the object (+0x14); this class's own +0x230 copy is the same
    // pointer - SpringTemplate::setPhysicsNodeComponent is the only builder and passes itself.
    if (m_template->m_rotateUV)                                                      // template +0x19C
        return;

    const float degrees = 57.295776f * m_wheelAngle;
    const bool parented = m_object->getParent() != 0;                                // object +0x28

    Mat4 transform;
    for (int i = 0; i < 16; ++i) transform.m[i] = 0.0f;
    transform = parented ? m_object->getRelativeTransformation()                     // slot 58
                         : m_object->getAbsoluteTransformation();                    // slot 33

    if (fabsf(degrees) > 1.19209290e-7f)
    {
        Mat4 rotation = Mat4::getIdentity();
        Vec3 axis;                                                                   // the transform's first row
        axis.x = transform.m[0];
        axis.y = transform.m[1];
        axis.z = transform.m[2];
        setRotateAboutLine(rotation, degrees, axis);

        const Mat4 before = transform;
        transform.rotMult(before, rotation);
    }

    if (parented)
        m_object->setRelativeTransformation(transform);                              // slot 59
    else
        m_object->setAbsoluteTransformation(transform);                              // slot 35
}

} // namespace world
} // namespace hfe
} // namespace dice
