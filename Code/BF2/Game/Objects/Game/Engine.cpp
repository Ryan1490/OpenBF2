// Path:     [INFERRED] - see the header.
// Contents: recovered from bf2.i64 (ELF, symbolised) and bf2_w32ded.exe.i64. The generic engine
// update, force application, feedback, gear, heat, tracked-steering and sleep/wake paths
// have been read in both shipped ports.

#include "Engine.h"
#include "../GameLogicComp/FunctionalDamage.h" // [CHOSEN, not recovered] Ryan1490/OpenBF2#4
#include <typeinfo>
#include "../../../Physics/EngineArithmetic.h"
#include "../../../Physics/ResponseArithmetic.h"
#include "../../../Platform/X87Compat.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "../../../Core/Ids.h"
#include "../../../Core/IBase.h"
#include "../../../Game/Utility/Vars.h"                      // Vars::getFloat("phy-engine-slope")
#include "../../../Math/LocalBoundingBox.h"
#include "../../../Math/Mat4.h"
#include "../../../Physics/BasicPhysicsSystem.h"             // basicPhysicsSystem->getAirDensityZeroAtHeight (+0x30)
#include "../../../Physics/HeightmapCluster.h"
#include "../../../Physics/ICollisionMesh.h"
#include "../../../Physics/IPhysicsNode.h"
#include "../../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"
#include "../../../Scene/Object/ObjectUtil.h"
#include "../EngineTemplate.h"
#include "../IObjectComponent.h"
#include "../IWindAffector.h"
#include "../ObjectLayoutAccess.h"
#include "../Visual/LightSource.h"
#include "../Visual/LightSourceTemplate.h"

namespace dice {
namespace hfe {
namespace world {

extern IBase* basicPhysicsSystem;                            // ds:0x8B2784C - Core/Globals.cpp
extern IBase* heightmapCluster;                              // ds:0x8ABAF24 - Core/Globals.cpp

namespace {
#if DEDICATED && !defined(_MSC_VER)
    float trackRotationRatio(float rotation, float maximum)
    {
        // ELF 0x082A0BFB loads zero; the three FUCOMPI tests consume
        // their other operands. That zero is still ST(1) at 0x082A0C53.
        return bf2x87::quietGreater(bf2x87::wide(maximum),bf2x87::wide(0))
            ? bf2x87::store(bf2x87::div(bf2x87::wide(rotation),bf2x87::wide(maximum))) : 0.0f;
    }
    // ELF 0x082A1108..0x082A1133: CVTSI2SS stores the clamped count;
    // the quotient stays extended until the speed-limit product is stored.
    float trackTurnLimit(float sum, int count, float speed)
    {
        using namespace bf2x87;
        const float divisor = static_cast<float>(count > 0 ? count : 1);
        return store(mul(div(wide(sum),wide(divisor)),wide(speed)));
    }

    // ELF 0x082A1159..0x082A120E. Called after the rotational-speed query:
    // reload the friction fields, multiply ratio*acceleration first, and store
    // only the signed turn before querying the current acceleration vector.
    float trackTurn(float ratio, float acceleration, float sum, int count, float input)
    {
        using namespace bf2x87;
        const float divisor = static_cast<float>(count > 0 ? count : 1);
        const Real turn = mul(mul(wide(ratio),wide(acceleration)),div(wide(sum),wide(divisor)));
        return store(quietGreater(wide(0),wide(input)) ? -turn : turn);
    }

    Vec3 addTrackTurn(const Vec3& acceleration, float turn)
    {
        using namespace bf2x87;
        // The ELF adds Vec3(0,turn,0); copying x/z would retain -0 and sNaNs.
        return {store(add(wide(acceleration.x),wide(0))),
                store(add(wide(turn),wide(acceleration.y))),
                store(add(wide(0),wide(acceleration.z)))};
    }

    struct TrackTurnResult { float threshold, turn; bool applied; };
    struct TrackTurnFields { float acceleration, sum; int count; };
    template<class Node, class Reload>
    TrackTurnResult applyTrackTurn(float ratio, float sum, int count,
        float speedLimit, float input, Node& node, Reload reload)
    {
        // Reload the template pointer and friction fields after the query.
        TrackTurnResult result{trackTurnLimit(sum,count,speedLimit),0.0f,false};
        if (bf2x87::quietGreater(bf2x87::wide(result.threshold),
                bf2x87::abs(bf2x87::wide(node.getRotationalSpeed().y))))
        {
            const TrackTurnFields fields=reload();
            result.turn = trackTurn(ratio,fields.acceleration,fields.sum,fields.count,input);
            const Vec3 next = addTrackTurn(node.getRotationalAcceleration(),result.turn);
            node.setRotationalAcceleration(next);
            result.applied = true;
        }
        return result;
    }
#endif
    // in image order. The debug/show pair and brake-only values are retained by the
    // static initialiser but are not read by this class's recovered bodies.
    int*   const g_debugEngine          = hfe::Vars::getInt("debug-engine", 0);
    int*   const g_showEngine           = hfe::Vars::getInt("show-engine", 0);
    float* const g_forceRegLimit        = hfe::Vars::getFloat("force-reg-limit", 20.0f);
    float* const g_phyGas               = hfe::Vars::getFloat("phy-gas", 1.0f);
    float* const g_phyTurn              = hfe::Vars::getFloat("phy-turn", 0.1f);
    float* const g_feedbackModifier     = hfe::Vars::getFloat("fb-mod", 1.0f);
    float* const g_phyBrakeMod          = hfe::Vars::getFloat("phy-break-mod", 0.95f);
    float* const g_phyHandBrakeRpm      = hfe::Vars::getFloat("phy-hand-break-rpm", 0.1f);
    float* const g_phyHandBrakeAdjust   = hfe::Vars::getFloat("phy-hand-break-adjust", 0.05f);
    int*   const g_phyHandBrakeRelease  = hfe::Vars::getInt("phy-hand-break-release", 10);
    float* const g_phyEngineSlope       = hfe::Vars::getFloat("phy-engine-slope", 1.0f);
    float* const g_phyEngineInertia     = hfe::Vars::getFloat("phy-engine-inertia", 0.05f);
    float* const g_phyTankEngineInertia = hfe::Vars::getFloat("phy-tank-engine-inertia", 0.07f);

    inline float clampFloat(float value, float low, float high)
    {
        return value < low ? low : (value > high ? high : value);
    }

    inline float length3(const Vec3& value)
    {
        return std::sqrt(value.x * value.x + value.y * value.y + value.z * value.z);
    }

    inline float dot3(const Vec3& a, const Vec3& b)
    {
        return a.x * b.x + a.y * b.y + a.z * b.z;
    }

    inline Vec3 scaled(const Vec3& value, float factor)
    {
        Vec3 out = { value.x * factor, value.y * factor, value.z * factor };
        return out;
    }

    IPlayerControlObject* findParentPlayerControlObject(IObject* object)
    {
        while (object)
        {
            if (void* const pco = object->queryInterface(IID_IPlayerControlObject))
                return static_cast<IPlayerControlObject*>(pco);
            object = object->getParent();
        }
        return 0;
    }

    inline void windAffectorSetActive(IObjectComponent* windAffector, bool active)
    {
        static_cast<IWindAffector*>(windAffector)->setIsActive(active);
    }
}

// EngineBase(template); the vptrs; the four own words zeroed.
Engine::Engine(const EngineTemplate* objectTemplate)
    : EngineBase(objectTemplate)
    , m_dword210(0.0f), m_dword214(0), m_trackContact(0), m_slope(0.0f)
{
}

Engine::~Engine() {}                                                                 // ~EngineBase

// the own words, then EngineBase::reset.
void Engine::reset()
{
    m_dword214 = 0;
    m_dword210 = 0;
    m_trackContact = 0;
    m_slope = 0.0f;
    EngineBase::reset();
}

// handleUpdate - ELF 0x82A0A70, 2,720 B / PE 0x62A420, 2,011 B. The generic engine tick: update
// its authored rotational axes, turn wheel feedback into throttle/RPM, apply tracked steering,
// heat and gear changes, drive the optional engine light, then run updatePhysics and the sleep/
// wake policy. Both shipped ports were read; typed virtual calls replace their ABI-specific slots.
void Engine::handleUpdate(float dt, unsigned int flags)
{
#if DEDICATED && !defined(_MSC_VER)
    using namespace engine_arithmetic;
#endif
    if ((flags & 4u) == 0 && m_float1F4 > 0.0f)
    {
#if DEDICATED && !defined(_MSC_VER)
        const Real remaining=sub(wide(m_float1F4),wide(dt));
        m_float1F4=store(remaining);
        if (lessEqual(remaining,wide(0)))
#else
        m_float1F4 -= dt;
        if (m_float1F4 <= 0.0f)
#endif
        {
            m_float1F4 = -1.0f;
            updateFlags(0u, 0x800u);
            return;
        }
    }

    IObject* const root = getRootParent(this);                                  // shipped: unguarded
    IPhysicsNode* const physicsNode = static_cast<IPhysicsNode*>(
        object_detail::LayoutAccess::physicsNode(root));

    // [CHOSEN, not recovered] Ryan1490/OpenBF2#4. What the driver asks for: two kinds of engine replace it below.
    const float asked = m_template->m_remoteEngineInput == io::PINone ? m_rotationInput.z : m_rotationInput.x;

    float xRotationRatio = 0.0f;
    const int engineType = m_template->getEngineType();
    if ((engineType & 0x20) != 0 && m_engineRunning)
    {
        const float mappedInput = m_template->m_remoteEngineInput == io::PINone
                                ? m_rotationInput.z : m_rotationInput.x;
        const bool decrease = m_template->m_decreaseAngleToZero
                           && mappedInput < 0.07f
                           && std::fabs(physicsNode->getPositionalSpeed().y)
                                < m_template->m_decreaseAngleToZeroVerticalVel;
        const float direction = m_template->m_acceleration.z > 0.0f ? 1.0f : -1.0f;
        float wantedAngle;
        float attackSpeed;
        if (decrease)
        {
            wantedAngle = 0.0f;
            attackSpeed = m_template->m_decreaseAngleToZeroSpeed;
        }
        else
        {
#if DEDICATED && !defined(_MSC_VER)
            const float initial=m_template->getDefaultAngleOfAttack();
            const float maximum=m_template->getMaxAngleOfAttack();
            wantedAngle=store(mapInputToWantedAngle(direction*m_rotationInput.z,maximum,initial));
#else
            wantedAngle = mapInputToWantedAngle(direction * m_rotationInput.z,
                m_template->getMaxAngleOfAttack(), m_template->getDefaultAngleOfAttack());
#endif
            attackSpeed = m_template->m_attackSpeed;
        }
#if DEDICATED && !defined(_MSC_VER)
        // ELF 082A13E4 -> 082A0BA6 stores the live map result in the angle field.
        m_currentAngle=attackSpeed>0 ? bf2x87::store(mapWantedAngleToAngle(wantedAngle,dt,m_currentAngle,attackSpeed)) : wantedAngle;
#else
        if (attackSpeed > 0.0f)
            wantedAngle = mapWantedAngleToAngle(wantedAngle, dt, m_currentAngle, attackSpeed);
        m_currentAngle = wantedAngle;
#endif
        m_rotationInput.z = m_template->m_acceleration.z > 0.0f ? 1.0f : -1.0f;
    }

#if DEDICATED && !defined(_MSC_VER)
    if ((m_template->getEngineType()&0x10)!=0)
#else
    if ((engineType & 0x10) != 0)
#endif
        m_rotationInput.z = 1.0f;

    if (!getParent())
        return;

    if (m_template->m_maxSpeed.x != 0.0f) calculateAndClipAngle(m_template, 0, dt);
    if (m_template->m_maxSpeed.y != 0.0f) calculateAndClipAngle(m_template, 1, dt);
    if (m_template->m_maxSpeed.z != 0.0f) calculateAndClipAngle(m_template, 2, dt);

    const float turnRatio = m_currentRotation.z / m_template->m_maxRotation.z;
    // ELF reads template +0x188 (m_maxRotation.x) in both the guard and divisor; PE reads its
    // MSVC-layout counterpart at +0x238. Using m_minRotation.x here made the authored positive
    // tank yaw range (`setMaxRotation 1/0/1`) normalize to zero and disabled both differential
    // track RPM and the direct tracked-turn acceleration below.
#if DEDICATED && !defined(_MSC_VER)
    xRotationRatio = trackRotationRatio(m_currentRotation.x,m_template->m_maxRotation.x);
#else
    if (m_template->m_maxRotation.x > 0.0f)
        xRotationRatio = m_currentRotation.x / m_template->m_maxRotation.x;
#endif

    updatePower(dt);
    const float engineOutput=drivePower();
    if (requested() && std::fabs(asked)>.01f) {
        if (functional::stopped(this,functional::Motor)) functional::failedAttempt(this,functional::Motor);
        else if (functional::stopped(this,functional::Transmission)) functional::failedAttempt(this,functional::Transmission);
    }
    xRotationRatio *= functional::factor(this,functional::Steering)*engineOutput;
    if ((flags & 4u) == 0 && m_soundInput > 0.0f)
    {
#if DEDICATED && !defined(_MSC_VER)
        const Real next=sub(wide(m_soundInput),div(wide(dt),wide(m_template->m_gearChangeTime)));
        m_soundInput=store(less(next,wide(0)) ? wide(0) : next);
#else
        m_soundInput -= dt / m_template->m_gearChangeTime;
        if (m_soundInput < 0.0f)
            m_soundInput = 0.0f;
#endif
    }

#if DEDICATED && !defined(_MSC_VER)
    // ELF 082A0CA6/082A0CBE load binary64 thresholds, not float literals.
    m_byte1DC=braking(m_rotationInput.z,m_input);
    const bool tracked=(m_template->getEngineType()&6)==6;
    float feedback=m_float1C8;
    Real nextInput;
    if ((m_template->getEngineType()&0x20)!=0 && m_template->m_constantRpm)
#else
    m_byte1DC = (m_rotationInput.z < -0.1f && m_input > 0.0f)
             || (m_rotationInput.z >  0.1f && m_input < 0.0f);

    const bool tracked = (engineType & 6) == 6;
    float feedback = m_float1C8;
    float nextInput;
    if ((engineType & 0x20) != 0 && m_template->m_constantRpm)
#endif
    {
        nextInput = 1.0f;
    }
    else
    {
        float inertia;
        if (tracked)
        {
#if DEDICATED && !defined(_MSC_VER)
            feedback=store(mul(wide(feedback),wide(*g_feedbackModifier)));
            const Real speed=drag_arithmetic::root(moment_arithmetic::squaredXYZ(moment_arithmetic::load(physicsNode->getPositionalSpeed())));
            static float c1=store(mul(wide(0.75f),wide(m_template->m_differential)));
            Real factor=sub(wide(1),div(speed,wide(c1)));
            if (less(factor,wide(0))) factor=wide(0);
            if (greater(factor,wide(1))) factor=wide(1);
            feedback=store(mul(factor,wide(feedback)));
#else
            feedback *= *g_feedbackModifier;
            const float speed = length3(physicsNode->getPositionalSpeed());
            static float c1 = 0.75f * m_template->m_differential;
            feedback *= clampFloat(1.0f - speed / c1, 0.0f, 1.0f);
#endif
            inertia = *g_phyTankEngineInertia;
        }
        else
        {
            inertia = *g_phyEngineInertia;
        }
#if DEDICATED && !defined(_MSC_VER)
        nextInput=add(wide(m_input),mul(sub(sub(wide(turnRatio),wide(feedback)),mul(wide(m_input),wide(0.5f))),wide(inertia)));
#else
        nextInput = m_input + inertia * (turnRatio - feedback - m_input * 0.5f);
#endif
    }

#if DEDICATED && !defined(_MSC_VER)
    if (tracked && std::fabs(store(nextInput))>0.01f && (m_trackContact&3u)==3u)
#else
    if (tracked && std::fabs(nextInput) > 0.01f && (m_trackContact & 3u) == 3u)
#endif
    {
#if DEDICATED && !defined(_MSC_VER)
        applyTrackTurn(xRotationRatio,m_dword210,m_dword214,m_template->m_trackTurnSpeed,
            store(nextInput),*physicsNode,[this] {
                return TrackTurnFields{m_template->m_trackTurnAcceleration,m_dword210,m_dword214};
            });
#else
#if !DEDICATED
        // BF2.exe 6806C4..6806EF stores only after multiplying the ST0 quotient.
        const bf2x87::Real speedFriction = getMeanTrackFriction();
        const float turnSpeed = bf2x87::store(bf2x87::mul(speedFriction,
            bf2x87::wideQuiet(m_template->m_trackTurnSpeed)));
        const bool canTurn = bf2x87::less(
            bf2x87::abs(bf2x87::wideQuiet(physicsNode->getRotationalSpeed().y)),
            bf2x87::wideQuiet(turnSpeed));
#else
        const int contactCount = m_dword214 < 1 ? 1 : m_dword214;
        const float meanFriction = m_dword210 / static_cast<float>(contactCount);
        const bool canTurn = meanFriction * m_template->m_trackTurnSpeed
            > std::fabs(physicsNode->getRotationalSpeed().y);
#endif
        if (canTurn)
        {
#if !DEDICATED
            // The second call follows the virtual physics query; do not cache the first result.
            // BF2.exe 6806F3..680708 multiplies twice before its float store.
            const bf2x87::Real accelerationFriction = getMeanTrackFriction();
            const bf2x87::Real scaledFriction = bf2x87::mul(accelerationFriction,
                bf2x87::wideQuiet(m_template->m_trackTurnAcceleration));
            float turnAcceleration = bf2x87::store(bf2x87::mul(scaledFriction,
                bf2x87::wideQuiet(xRotationRatio)));
            if (bf2x87::less(bf2x87::wideQuiet(nextInput), bf2x87::wide(0.0f)))
                turnAcceleration = bf2x87::store(-bf2x87::wideQuiet(turnAcceleration));
            const Vec3& previous = physicsNode->getRotationalAcceleration();
#if defined(BF2X87_NATIVE_EXTENDED)
            volatile
#endif
            const bf2x87::Operand z = bf2x87::wideQuiet(previous.z);
            const bf2x87::Operand requestedY = bf2x87::wideQuiet(turnAcceleration);
            const bf2x87::Operand previousY = bf2x87::wideQuiet(previous.y);
            const bf2x87::Real y = bf2x87::add(requestedY, previousY);
            Vec3 acceleration;
            std::memcpy(&acceleration.x, &previous.x, sizeof(acceleration.x));
            acceleration.y = bf2x87::store(y);
            acceleration.z = bf2x87::store(z);
#else
            float turnAcceleration = meanFriction * m_template->m_trackTurnAcceleration
                                   * xRotationRatio;
            if (nextInput < 0.0f)
                turnAcceleration = -turnAcceleration;
            Vec3 acceleration = physicsNode->getRotationalAcceleration();
            acceleration.y += turnAcceleration;
#endif
            physicsNode->setRotationalAcceleration(acceleration);
        }
#endif
    }
#if DEDICATED && !defined(_MSC_VER)
    nextInput=wide(store(nextInput));
#endif
    resetTrackFriction();

    if (!m_engineRunning)
    {
        if (m_windAffector)
            windAffectorSetActive(m_windAffector, false);
        nextInput = 0.0f;
        m_input = 0.0f;
        m_currentAngle = 0.0f;
    }

    // Retail takes the upper bound on an unordered comparison (ELF 0x82A0DD8..0x82A0DFC,
    // ..0x62A9BE). Stock transport-helicopter helper engines have a zero
    // maxRotation.z, so turnRatio can be 0/0 on entry. A conventional lower/upper
    // clamp preserves that NaN and poisons thrust and the root vehicle's position.
#if DEDICATED && !defined(_MSC_VER)
    if (!less(nextInput,wide(1.2f))) nextInput=wide(1.2f);
    if (less(nextInput,wide(-1))) nextInput=wide(-1);
#else
    nextInput = nextInput < 1.2f ? nextInput : 1.2f;
    if (nextInput < -1.0f)
        nextInput = -1.0f;
#endif
    if (m_template->m_heatIncrement > 0.0f)
    {
#if DEDICATED && !defined(_MSC_VER)
        Real heat=add(mul(wide(m_template->m_heatIncrement),bf2x87::abs(nextInput)),wide(m_heat));
        m_heat=store(heat);
        heat=sub(heat,wide(m_template->m_coolingFactor));
        m_heat=store(heat);
        if (greaterEqual(heat,wide(1)))
#else
        m_heat += m_template->m_heatIncrement * std::fabs(nextInput);
        m_heat -= m_template->m_coolingFactor;
        if (m_heat >= 1.0f)
#endif
        {
            m_engineRunning = false;
            nextInput = 0.0f;
            m_heat = 1.0f;
        }
#if DEDICATED && !defined(_MSC_VER)
        else if (less(heat,wide(0)))
#else
        else if (m_heat < 0.0f)
#endif
        {
            m_heat = 0.0f;
        }
    }
#if DEDICATED && !defined(_MSC_VER)
    if (std::fabs(store(nextInput))<0.01f) nextInput=wide(0);
    m_input=store(nextInput);
#else
    if (std::fabs(nextInput) < 0.01f)
        nextInput = 0.0f;
    m_input = nextInput;
#endif
    m_float1D4 = xRotationRatio;

#if DEDICATED && !defined(_MSC_VER)
    if (greater(nextInput,wide(m_template->m_gearUp)) && m_soundInput==0
#else
    if (m_input > m_template->m_gearUp && m_soundInput == 0.0f
#endif
        && m_gear < m_template->m_numberOfGears)
        ++m_gear;
    if (m_input < m_template->m_gearDown && m_gear > 1)
        --m_gear;

    if ((flags & 4u) == 0)
        updateEngineSound();

    if (m_lightSource)
    {
        const LightSourceTemplate* const lightTemplate =
#if DEDICATED && !defined(_MSC_VER)
            static_cast<const LightSourceTemplate*>(object_detail::LayoutAccess::objectTemplate(m_lightSource));
#else
            static_cast<const LightSourceTemplate*>(m_lightSource->getTemplate());
#endif
        if (lightTemplate->getAffectingType() == 2)
            static_cast<LightSource*>(m_lightSource)->setAttenuationIntensity(
#if DEDICATED && !defined(_MSC_VER)
                store(add(mul(wide(std::fabs(m_soundRpm)),wide(0.9f)),wide(0.1f))));
#else
                std::fabs(m_soundRpm) * 0.9f + 0.1f);
#endif
    }

    m_float1CC = m_float1C8;
    m_float1C8 = 0.0f;
    m_float1D0 = 0.0f;
    updatePhysics(dt);

    if (physicsNode->getIsSleeping())
    {
        bool clearUpdate = true;
        IObject* const rootObject = getRootParent(this);
        if (rootObject
            && rootObject->getTemplate()->getClassID() == CID_PlayerControlObjectTemplate)
        {
            IPlayerControlObject* const pco = static_cast<IPlayerControlObject*>(
                rootObject->queryInterface(IID_IPlayerControlObject));
            clearUpdate = !pco->isOccupied();
        }
        if (m_float1F4 > 0.0f)
            clearUpdate = false;
        if (clearUpdate)
            updateFlags(0u, 0x800u);
    }

    if (std::fabs(m_input) >= 0.01f)
    {
        if (physicsNode->getIsSleeping())
            physicsNode->setIsAwake();
        if (m_float1F4 > 0.0f && m_float1F4 < 1.0f)
            m_float1F4 = 1.0f;
    }
}

// updatePhysics - ELF 0x82A17E0, 3,704 B / PE 0x62AE10, 2,538 B. Applies the generic engine's
// propeller/jet force and the sprint boost used by engine types 2 and 9. The typed calls below
// preserve the shipped virtual operations while avoiding the different ELF/MSVC vtable offsets.
void Engine::updatePhysics(float dt)
{
#if DEDICATED && !defined(_MSC_VER)
#include "EnginePhysics.inl"
#else
    (void)dt;                                                                  // shipped parameter is unused

    IObject* const root = getRootParent(this);
    if ((object_detail::LayoutAccess::flags(root) & 1u) != 0)
        return;

    IPhysicsNode* const physicsNode = static_cast<IPhysicsNode*>(
        object_detail::LayoutAccess::physicsNode(root));
    if (!physicsNode)
        return;

    const int engineType = m_template->getEngineType();
    if ((engineType & 1) != 0)
    {
        const Vec3 enginePosition = getAbsolutePosition();
        const float waterLevel = static_cast<IHeightmapCluster*>(heightmapCluster)
            ->getWaterLevelInWorldCoords(enginePosition.x, enginePosition.z);

        bool skipPropulsion = false;
        if (waterLevel <= enginePosition.y)
        {
            if ((engineType & 8) != 0 && std::fabs(m_input) > 0.02f)
            {
                m_input = 1.0f;
                skipPropulsion = true;
            }
        }
        else if ((engineType & 8) == 0)
        {
            m_input = 0.0f;
            skipPropulsion = true;
        }

        const float output=drivePower();
        if (!skipPropulsion && output>0)
        {
            if ((engineType & 0x20) != 0)
            {
                const Mat4& engineTransform = getAbsoluteTransformation();
                Vec3 forward = {
                    engineTransform.m[8], engineTransform.m[9], engineTransform.m[10]
                };
                Vec3 airFlow = physicsNode->getTangentSpeed(enginePosition);
                if (m_template->getPureRotational())
                {
                    const Vec3& positionalSpeed = physicsNode->getPositionalSpeed();
                    const float retainedAirFlow = 1.0f - m_template->m_airFlowAffect;
                    airFlow.x -= positionalSpeed.x * retainedAirFlow;
                    airFlow.y -= positionalSpeed.y * retainedAirFlow;
                    airFlow.z -= positionalSpeed.z * retainedAirFlow;
                }

                float forceScalar = -dot3(forward, airFlow)
                                  * (std::fabs(m_currentAngle) + 1.0f)
                                  / m_template->m_noPropellerEffectAtSpeed;
#if DEDICATED && !defined(_MSC_VER)
                forceScalar=bf2x87::store(bf2x87::add(bf2x87::mul(forceIntoEngine(0),bf2x87::wide(m_currentAngle)),bf2x87::wide(forceScalar)));
#else
                forceScalar += forceIntoEngine(0.0f) * m_currentAngle;
#endif
#if DEDICATED && !defined(_MSC_VER)
                // ELF 082A1E06..082A1E11 multiplies the live ST0 density.
                forward.y=bf2x87::store(bf2x87::mul(getAirDensity(enginePosition.y),bf2x87::wide(forward.y)));
#else
                forward.y *= getAirDensity(enginePosition.y);
#endif

                const Vec3& positionalSpeed = physicsNode->getPositionalSpeed();
                Vec3 horizontalSpeed = { positionalSpeed.x, 0.0f, positionalSpeed.z };
                const float perpendicularRatio = clampFloat(
                    length3(horizontalSpeed) / m_template->m_noEffectAtPerpSpeed, 0.0f, 1.0f);
                forceScalar *= 1.0f - perpendicularRatio;

                if (m_input < 0.00000011920929f)
                {
                    forceScalar *= 0.05f;
                    const Mat4& nodeTransform = physicsNode->getAbsoluteTransformation();
                    const Vec3 sideways = {
                        nodeTransform.m[4], nodeTransform.m[5], nodeTransform.m[6]
                    };
                    const float sidewaysSpeed = dot3(physicsNode->getPositionalSpeed(), sideways);
                    if (m_template->m_spinWhenNoEngineInAir > 0.00000011920929f
                        && std::fabs(sidewaysSpeed) > 3.0f)
                        forceScalar += m_template->m_spinWhenNoEngineInAir * sidewaysSpeed;
                }

                forceScalar *= output;
                if (m_template->getPureRotational())
                {
                    Vec3 force = scaled(forward, forceScalar * 0.5f);
                    physicsNode->addAccelerationAtAbsolutePosition(enginePosition, force);
                    force.x = -force.x;
                    force.y = -force.y;
                    force.z = -force.z;
                    const Vec3& centre = physicsNode->getAbsolutePosition();
                    const Vec3 oppositePosition = {
                        centre.x * 2.0f - enginePosition.x,
                        centre.y * 2.0f - enginePosition.y,
                        centre.z * 2.0f - enginePosition.z
                    };
                    physicsNode->addAccelerationAtAbsolutePosition(oppositePosition, force);
                }
                else
                {
                    if (forceScalar < *g_forceRegLimit && m_template->m_horizontalDampAngle > 0.0f)
                    {
                        const Vec3& speed3 = physicsNode->getPositionalSpeed();
                        Vec3 horizontal = { speed3.x, 0.0f, speed3.z };
                        const float speed = length3(horizontal);
                        if (speed < m_template->m_dampHorizontalVel)
                        {
                            if (speed > 0.01f)
                            {
                                const float inverseSpeed = 1.0f / speed;
                                Vec3 direction = scaled(horizontal, inverseSpeed);
                                float damping = m_template->m_dampHorizontalVelFactor * speed;
                                const float halfLimit = m_template->m_dampHorizontalVel * 0.5f;
                                if (speed > halfLimit)
                                    damping -= (speed - halfLimit)
                                             * (2.0f * m_template->m_dampHorizontalVelFactor);
                                physicsNode->addAccelerationAtAbsolutePosition(
                                    enginePosition, scaled(direction, damping));
                            }

                            const float angleLimit = 0.017453292f
                                                   * m_template->m_horizontalDampAngle;
                            const float up = clampFloat(
                                physicsNode->getAbsoluteTransformation().m[5], 0.0f, 1.0f);
                            const float angle = std::acos(up);
                            if (angle < angleLimit)
                            {
                                const float phase = std::fmod(
                                    angle * (1.5707964f / angleLimit
                                           / m_template->m_horizontalDampAngleFactor),
                                    6.2831855f);
                                const float horizontalFactor = std::sin(phase);
                                forward.x *= horizontalFactor;
                                forward.z *= horizontalFactor;
                            }
                        }
                    }

                    physicsNode->addAccelerationAtAbsolutePosition(
                        enginePosition, scaled(forward, forceScalar));
                    if (m_input > 0.00000011920929f)
                    {
                        const float extra = (m_template->getHorizontalSpeedMagnifier() - 1.0f)
                                          * forceScalar;
                        const Vec3 horizontalForce = {
                            forward.x * extra, 0.0f, forward.z * extra
                        };
                        physicsNode->addAccelerationAtRelativePosition(
                            Vec3::getZero(), horizontalForce);
                    }
                }
            }
            else
            {
                const Mat4& engineTransform = getAbsoluteTransformation();
                Vec3 forward = {
                    engineTransform.m[8], engineTransform.m[9], engineTransform.m[10]
                };
#if DEDICATED && !defined(_MSC_VER)
                // ELF 082A2430 spills density before querying speed.
                const float density=bf2x87::store(getAirDensity(enginePosition.y));
#else
                const float density = getAirDensity(enginePosition.y);
#endif
                const float relativeInput = m_input
                    - density * dot3(physicsNode->getPositionalSpeed(), forward)
                    / m_template->m_noPropellerEffectAtSpeed;
                const float scalar = std::fabs(m_input) * 0.1f
                                   + std::fabs(relativeInput) * relativeInput;
                feedbackLoop(scaled(forward, scalar), forward);

                const Mat4& updatedTransform = getAbsoluteTransformation();
                forward.x = updatedTransform.m[8];
                forward.y = updatedTransform.m[9];
                forward.z = updatedTransform.m[10];
                // BF2.exe 681327..68134D / PE 62B446..62B466 / ELF 82A253D..82A2584:
                // keep ratio*scalar live through each vector product.
                const bf2x87::Real driveScale = bf2x87::mul(
                    bf2x87::engineRegister(getCurrentRatio()), scalar);
                Vec3 force = {bf2x87::store(bf2x87::mul(forward.x, driveScale)),
                    bf2x87::store(bf2x87::mul(forward.y, driveScale)),
                    bf2x87::store(bf2x87::mul(forward.z, driveScale))};
                IPlayerControlObject* const pco = findParentPlayerControlObject(this);
                if (pco && pco->getIsSprinting())
                    force = scaled(force, pco->getSprintFactor());
                if (output<1) force=scaled(force,output);
                physicsNode->addAccelerationAtAbsolutePosition(enginePosition, force);
            }
        }
    }

    if (engineType == 2 || engineType == 9)
    {
        IPlayerControlObject* const pco = findParentPlayerControlObject(this);
        if (pco && pco->getIsSprinting())
        {
            IPhysicsNode* const rootPhysicsNode = static_cast<IPhysicsNode*>(
                object_detail::LayoutAccess::physicsNode(root));
            if (rootPhysicsNode)
            {
                const Mat4& engineTransform = getAbsoluteTransformation();
                Vec3 sprintForce = {
                    engineTransform.m[8], engineTransform.m[9], engineTransform.m[10]
                };
                float gearDampen = 0.0f;
                switch (m_gear)
                {
                    case 1: gearDampen = m_template->m_sprintGear1Dampen; break;
                    case 2: gearDampen = m_template->m_sprintGear2Dampen; break;
                    case 3: gearDampen = m_template->m_sprintGear3Dampen; break;
                    case 4: gearDampen = m_template->m_sprintGear4Dampen; break;
                    case 5: gearDampen = m_template->m_sprintGear5Dampen; break;
                    default: break;
                }
                const float sprintScale = gearDampen > 0.0f ? 12.0f / gearDampen : 0.0f;
                sprintForce = scaled(sprintForce, sprintScale * pco->getSprintFactor());
                if (m_gear == m_template->m_numberOfGears)
                    sprintForce = scaled(sprintForce, 1.0f - clampFloat(m_input, 0.0f, 1.0f));

                float inAirModifier = 1.0f;
                ICollisionMesh* const collisionMesh = static_cast<ICollisionMesh*>(
                    object_detail::LayoutAccess::collisionMesh(root));
                if (collisionMesh && collisionMesh->hasLod(1))
                {
                    const LocalBoundingBox* const box = collisionMesh->getBoundingBox(1);
                    const Vec3& rootPosition = root->getAbsolutePosition();
                    const float surface = engineType == 2
                        ? static_cast<IHeightmapCluster*>(heightmapCluster)
                            ->getHeightInWorldCoords(rootPosition.x, rootPosition.z)
                        : static_cast<IHeightmapCluster*>(heightmapCluster)
                            ->getWaterLevelInWorldCoords(rootPosition.x, rootPosition.z);
                    if (box->m_min.y + rootPosition.y - 0.25f > surface)
                        inAirModifier = m_template->m_dampenSprintRotationalForceInAirMod;
                }

                rootPhysicsNode->addPositionalAccelerationToRootParent(sprintForce);
                rootPhysicsNode->addRotationalAccelerationAtAbsolutePosition(
                    getAbsolutePosition(), scaled(sprintForce, inAirModifier));
            }
        }
    }
#endif
}

// 1 - clamp(height / airDensityZeroAtHeight, 0, 1); a negative ratio -> 1.
LiveScalar Engine::getAirDensity(float height) const
{
#if DEDICATED && !defined(_MSC_VER)
    return engine_arithmetic::airDensity(height,
        bf2x87::wide(static_cast<IPhysicsSystem*>(basicPhysicsSystem)->getAirDensityZeroAtHeight()));
#else
    const float zeroAt = static_cast<IPhysicsSystem*>(basicPhysicsSystem)->getAirDensityZeroAtHeight();   // +0x30
    const float ratio = height / zeroAt;
    if (ratio < 0.0f)
        return 1.0f;
    return 1.0f - (ratio <= 1.0f ? ratio : 1.0f);
#endif
}

// v = |input| * 0.1 + |arg + input| * (arg + input); the absolute transform's
// forward row (m[8..10]) scaled by v goes through feedbackLoop with the row itself; the answer is
// getCurrentRatio() * v.
LiveScalar Engine::forceIntoEngine(float input)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 082A1730..082A17DA: the sum and force scale stay live through vector stores.
    using namespace engine_arithmetic;
    const float argument=store(wide(input));
    const Mat4& t=getAbsoluteTransformation();
    const Real sum=add(wide(argument),wide(m_input));
    const Real scale=add(mul(bf2x87::abs(sum),sum),mul(wide(std::fabs(m_input)),wide(0.1f)));
    Vec3 forward{t.m[8],t.m[9],t.m[10]};
    const Vec3 force{store(mul(wide(t.m[8]),scale)),store(mul(wide(t.m[9]),scale)),store(mul(wide(t.m[10]),scale))};
    const float saved=store(scale);
    feedbackLoop(force,forward);
    return mul(bf2x87::engineRegister(getCurrentRatio()),wide(saved));
#else
    const Mat4& t = getAbsoluteTransformation();                                     // vslot +0x84
    const float sum = input + m_input;                                               // +0x1C4
    const float v = std::fabs(m_input) * 0.1f + std::fabs(sum) * sum;
    Vec3 forward; forward.x = t.m[8]; forward.y = t.m[9]; forward.z = t.m[10];
    Vec3 force;   force.x = t.m[8] * v; force.y = t.m[9] * v; force.z = t.m[10] * v;
    feedbackLoop(force, forward);
    return bf2x87::store(bf2x87::mul(bf2x87::engineRegister(getCurrentRatio()), v));      // vslot +0x1BC
#endif
}


// BF2.exe 680100 / dedicated PE 62A330 / ELF 82A2660: numerator stored,
// gear-ratio return consumed live, quotient returned in ST0 without a float store.
bf2x87::EngineValue Engine::getCurrentRatio() const
{
    const float numerator = bf2x87::store(bf2x87::mul(3.5f, m_template->m_differential));
    return bf2x87::div(numerator, bf2x87::engineRegister(m_template->getGearRatio(m_gear)));
}
bf2x87::EngineValue Engine::getCurrentTorque() const  { return bf2x87::engineRegister(m_template->getTorque(m_input)); }

#if !DEDICATED
// BF2.exe 0x00680190; name [INFERRED] from the tracked-steering caller.
// The divisor is loaded as a signed integer, and the quotient stays in ST0 until
// the caller multiplies it. Real carries that result through the native numeric policy.
bf2x87::Real Engine::getMeanTrackFriction() const
{
    const int count = m_dword214 < 1 ? 1 : m_dword214;
    return bf2x87::div(bf2x87::wideQuiet(m_dword210), bf2x87::wideExact(count));
}
#endif

void Engine::debugDraw() {}


void Engine::resetTrackFriction()
{
    m_dword210 = 0;
    m_dword214 = 0;
    m_trackContact = 0;
}

// Feeds force projected along direction back into engine load using torque and gear ratio.
// Engine flags select clamping and extreme-value or running-mean accumulation. force is passed by value.
void Engine::feedbackLoop(Vec3 force, const Vec3& direction)
{
    using namespace bf2x87;
    // BF2.exe 680A14..680A31 / dedicated PE 62AC06..62AC20 use z+y+x;
    // ELF 82A1521..82A153C adds y+x+z. Both store along and the ratio product,
    // then divide by the live torque return (PE 62AC23..62AC4A / ELF 82A153F..82A1568).
#if !DEDICATED || defined(_WIN32)
    const float along = store(add(add(mul(direction.z, force.z), mul(direction.y, force.y)),
                                  mul(direction.x, force.x)));
#else
    const float along = store(add(add(mul(direction.y, force.y), mul(direction.x, force.x)),
                                  mul(direction.z, force.z)));
#endif
    const float product = store(mul(engineRegister(getCurrentRatio()), along));
    float ratio = store(bf2x87::div(product, engineRegister(getCurrentTorque())));
    const int type = m_template->getEngineType();                                    // +0x144
    if ((type & 2) != 0)
    {
        if (ratio > 1.0f)
        {
            const Real k = bf2x87::div(1.0f, ratio);
            force.x = store(mul(force.x, k));
            force.y = store(mul(force.y, k));
            force.z = store(mul(k, force.z));
            ratio = 1.0f;
        }
        else if (ratio < -1.0f)
        {
            const Real k = bf2x87::div(-1.0f, ratio);
            force.x = store(mul(force.x, k));
            force.y = store(mul(force.y, k));
            force.z = store(mul(k, force.z));
            ratio = -1.0f;
        }
    }
    if ((m_template->getEngineType() & 4) != 0)
    {
        // PE 62ACB4..62ACDB / ELF 82A15D5..82A1650: unordered input
        // follows the nonnegative arm; unordered load comparisons never store.
        const bool replace = !(m_input < 0.0f) ? ratio > m_float1C8 : m_float1C8 > ratio;
        if (replace)
            m_float1C8 = ratio;
    }
    else
    {
        const float n = m_float1D0;                                                  // +0x1D0
        float smoothed;
        // PE 62ACF4 / ELF 82A1660 also select this arm for unordered n.
        if (!(n < 100.0f))
        {
            smoothed = store(mul(0.99000001f, m_float1C8));
        }
        else
        {
            // PE 62ACF9..62AD22 / ELF 82A1662..82A1686 retain n+1
            // as divisor after storing a copy in the counter.
            const Real next = add(n, 1.0f);
            m_float1D0 = store(next);
            smoothed = store(bf2x87::div(mul(add(mul(m_float1C8, n), ratio), 0.99000001f), next));
        }
        m_float1C8 = smoothed;
        if (std::fabs(m_float1C8) < 0.001f)
            m_float1C8 = 0.0f;
    }
    if ((m_template->getEngineType() & 0x20) != 0)
    {
        float clamped;
#if !DEDICATED || defined(_WIN32)
        // PE 62AD85 -> 402500 maps unordered input to its lower bound.
        if (!(m_float1C8 >= -1.25f))
#else
        if (m_float1C8 < -1.25f)
#endif
        {
            clamped = -1.25f;
        }
        else
        {
            clamped = m_float1C8;
            if (clamped > 1.25f)
                clamped = 1.25f;
        }
        m_float1C8 = clamped;
    }
}

// BF2.exe 0x00680150.
void Engine::setTrackHasContact(float side)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x082A2710..0x082A2741: both unordered comparisons leave the mask unchanged.
    if (side<0.0f) m_trackContact|=1u;
    else if (side>0.0f) m_trackContact|=2u;
#else
    if (side >= 0.0f)
    {
        if (side > 0.0f)
            m_trackContact |= 2u;
    }
    else
        m_trackContact |= 1u;
#endif
}

// the forward row's y (m[9]) smoothed into m_slope by the phy-engine-slope var.
LiveScalar Engine::getSlope()
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 082A2750..082A2787 writes a float cache and returns the live sum.
    using namespace engine_arithmetic;
    const Mat4& t=getAbsoluteTransformation();
    const Real old=wide(m_slope);
    const Real next=add(mul(sub(wide(t.m[9]),old),wide(*g_phyEngineSlope)),old);
    m_slope=store(next);
    return next;
#else
    const Mat4& t = getAbsoluteTransformation();                                     // vslot +0x84
    m_slope = m_slope + (t.m[9] - m_slope) * *g_phyEngineSlope;
    return m_slope;
#endif
}

} // namespace world
} // namespace hfe
} // namespace dice
