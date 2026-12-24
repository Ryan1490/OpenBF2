// Fixed-wing flight and attitude controls, recovered from libaidll.so.

// static init: ELF 0x2D0700 (__tcf_0 0x2D0760, _GLOBAL__I 0x2D0790): <iostream>'s Init object only.
#include <iostream>
#include "../../../../Platform/X87Compat.h" // [CHOSEN, not recovered] Native numeric backend policy.

#include "PlaneControl.h"
#include "../AIUtils/TickArithmetic.h"
#include "../AIUtils/MovementTickArithmetic.h"
#include "AerialArithmetic.h"
#include "../AIUtils/PlanArithmetic.h"
#include "../AIUtils/LibraryArgumentArithmetic.h"
#include "../AIUtils/PlaneArithmetic.h"

#include "ControlFunctions.h"
#include "VehicleControlInline.h"
#include "../AIBot/BotMain.h"
#include "../AIKnowledge/Information.h"
#include "../Main/InformationManager.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/IPIControlInfo.h"
#include "../AIUtils/AixSense.h"   // [CHOSEN] AIX
#include "../AIUtils/AixSettings.h"   // [CHOSEN] AIX: aiSettings.flightSystem
#include "../../../AIInterface/BFKnowledge/BFTimer.h"   // [CHOSEN] AIX
#include "../AIPathFinding/AerialHeightMap/AerialHeightMap.h"
#include "../Main/CommonSingletonServer.h"
#include "../../../AIInterface/BFKnowledge/BFTerrain.h"
#include "../../../../IO/Input/PlayerInput.h"
#include "../../../../Math/Mat4.h"
#include <cmath>
#include "../../../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace ai {

namespace {
// [INFERRED] Local names for the inline vector/scalar operations in
// ELF 0x2CDB00, 0x2CE3C0, 0x2CE6D0 and 0x2CF9F0.
float clampPlane(float value, float minimum, float maximum)
{
    return value < minimum ? minimum : (value > maximum ? maximum : value);
}
#if DEDICATED && !defined(_MSC_VER)
bf2x87::Real clampPlaneLive(bf2x87::Real value, float minimum, float maximum)
{
    return bf2x87::quietGreater(bf2x87::wide(minimum), value) ? bf2x87::wide(minimum)
        : bf2x87::quietGreater(value, bf2x87::wide(maximum)) ? bf2x87::wide(maximum) : value;
}
#endif

float planeSign(float value)
{
    return value > 0.0f ? 1.0f : (value < 0.0f ? -1.0f : 0.0f);
}

float dotPlane(const Vec3& a, const Vec3& b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

Vec3 crossPlane(const Vec3& a, const Vec3& b)
{
    return Vec3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

Vec3 rotatePlane(const Mat4& matrix, const Vec3& value)
{
    return Vec3{matrix.m[0] * value.x + matrix.m[4] * value.y + matrix.m[8] * value.z,
                matrix.m[1] * value.x + matrix.m[5] * value.y + matrix.m[9] * value.z,
                matrix.m[2] * value.x + matrix.m[6] * value.y + matrix.m[10] * value.z};
}

Mat4 planeIdentity()
{
    Mat4 matrix = {};
    matrix.m[0] = matrix.m[5] = matrix.m[10] = matrix.m[15] = 1.0f;
    return matrix;
}

float planeMappedInput(io::PlayerInput* input, io::PlayerInputMap control)
{
    const int index = static_cast<int>(control);
    if (index < 64 && ((input->mappingFlags >> (static_cast<unsigned int>(index) & 63)) & 1ULL))
        return input->inputs[index];
    return 0.0f;
}

float planeImpulse(float value)
{
    if (value < 0.0f && value > -0.15f)
        return -0.15f;
    if (value > 0.0f && value < 0.15f)
        return 0.15f;
    return value;
}

#if DEDICATED && !defined(_MSC_VER)
float planeLogResponse(bf2x87::Real value)
{
    const bool negative = !(value >= bf2x87::wide(0));
    const float argument = plane_arithmetic::logArgument(value, negative);
    if (negative)
        // ELF 002CF593 (roll) / 002CF558 (turn): store, then flip the sign bit.
        return -bf2x87::libLog10fStored(argument); // ELF 002CF593 / 002CF558
    // ELF 002CF1C0 (roll) / 002CF1F2 (turn): the complete argument stores once.
    return bf2x87::libLog10fStored(argument); // ELF 002CF1F2 / 002CF1C0
}
#else
float planeLogResponse(float value)
{
    return value < 0.0f ? -std::log10(1.0f - value * 9.0f)
                        : std::log10(1.0f + value * 9.0f);
}
#endif
}

// ELF 0x2CDB00
bool PlaneControl::towardsPoint(Bot* bot, Information* equipment, Vec3 target, float,
                                const Vec3& previousForward, const Vec3& previousRight,
                                const Vec3& previousUp, float clearance, io::PlayerInput* input)
{
    IPIMobile* mobile = equipment->getMobile();
    IPIControlInfo* controls = equipment->getControlInfo();
    const Vec3 position = equipment->getPosition();
    const Vec3 velocity = mobile->getSpeed();
    Vec3 direction = {0.0f, 0.0f, 0.0f};
    const Mat4& transformation = equipment->getTransformation();
#if DEDICATED && !defined(_MSC_VER)
    using bf2x87::wide;
    using bf2x87::store;
    using R=bf2x87::Real;
    const R dx=wide(transformation.m[12])-wide(target.x),dz=wide(transformation.m[14])-wide(target.z);
    const float horizontalDistanceSq=store(dx*dx+dz*dz); // ELF 002CDBD1
#else
    const float dx = transformation.m[12] - target.x;
    const float dz = transformation.m[14] - target.z;
    const float horizontalDistanceSq = dx * dx + dz * dz;
#endif
    if (horizontalDistanceSq < 10000.0f)
    {
#if DEDICATED && !defined(_MSC_VER)
        target.y=movement_tick_arithmetic::raisedHeight(target.y,AerialHeightMap::m_instance->getGroundHeight(target),
            clearance,transformation.m[13],horizontalDistanceSq);
#else
        const float ground = AerialHeightMap::m_instance->getGroundHeight(target) + clearance;
        const float floor = ground > transformation.m[13] ? ground : transformation.m[13];
        const float raised = (target.y - floor) * horizontalDistanceSq * 0.0001f + floor;
        if (raised > target.y)
            target.y = raised;
#endif
    }
    Vec3 prediction = velocity;
#if DEDICATED && !defined(_MSC_VER)
    // ELF 002CDC16 keeps the magnitude live after its non-popping float store.
    const CoordinateScalar liveSpeed = mobile->getSpeedMagnitude();
    const float speed = bf2x87::store(liveSpeed);
    if (speed > 0.00001f)
    {
        const bf2x87::Real inverse = bf2x87::wide(1.0f) / bf2x87::wide(liveSpeed);
        prediction.x = bf2x87::store(bf2x87::wide(prediction.x) * inverse);
        prediction.y = bf2x87::store(bf2x87::wide(prediction.y) * inverse);
        prediction.z = bf2x87::store(bf2x87::wide(prediction.z) * inverse);
    }
#else
    const float speed = mobile->getSpeedMagnitude();
    if (speed > 0.00001f)
    {
        const float inverse = 1.0f / speed;
        prediction.x *= inverse;
        prediction.y *= inverse;
        prediction.z *= inverse;
    }
#endif
#if DEDICATED && !defined(_MSC_VER)
    prediction={store(wide(prediction.x)*wide(100)),store(wide(prediction.y)*wide(100)),store(wide(100)*wide(prediction.z))};
#else
    prediction.x *= 100.0f;
    prediction.y *= 100.0f;
    prediction.z *= 100.0f;
#endif
    const bool takingOff = !bot->isAirBorn();
#if DEDICATED && !defined(_MSC_VER)
    if (takingOff && equipment->getAltitude()>wide(50) && wide(speed)/wide(mobile->getMaxSpeed())>wide(.5f))
#else
    if (takingOff && equipment->getAltitude() > 50.0f && speed / mobile->getMaxSpeed() > 0.5f)
#endif
        bot->event_airborn();
#if DEDICATED && !defined(_MSC_VER)
    float altitude=store(equipment->getAltitude(prediction)); // ELF 002CDCD0
#else
    float altitude = equipment->getAltitude(prediction);
#endif
    if (prediction.y < -50.0f)
    {
        Vec3 horizontal = {velocity.x, 0.0f, velocity.z};
#if DEDICATED && !defined(_MSC_VER)
        tick_arithmetic::normal3(horizontal);
        horizontal={store(wide(horizontal.x)*wide(100)),store(wide(horizontal.y)*wide(100)),store(wide(100)*wide(horizontal.z))};
#else
        vehiclecontrol::normalizeVec3(horizontal);
        horizontal.x *= 100.0f;
        horizontal.y *= 100.0f;
        horizontal.z *= 100.0f;
#endif
#if DEDICATED && !defined(_MSC_VER)
        altitude = plane_arithmetic::sampledAltitude(altitude, equipment->getAltitude(horizontal));
#else
        const float horizontalAltitude = equipment->getAltitude(horizontal);
        if (!(horizontalAltitude > altitude))     // 0x2CDDEA..0x2CDDF4: unordered keeps the sample
            altitude = horizontalAltitude;
#endif
    }
    if (takingOff)
    {
        target = static_cast<BotMain*>(bot)->getTakeOffPosition();
        const Vec3& zero = Vec3::getZero();
#if DEDICATED && !defined(_MSC_VER)
        if (bf2x87::abs(wide(target.x)-wide(zero.x))<=wide(1.1920929e-07f)
            && bf2x87::abs(wide(target.y)-wide(zero.y))<=wide(1.1920929e-07f)
            && bf2x87::abs(wide(target.z)-wide(zero.z))<=wide(1.1920929e-07f))
#else
        if (std::fabs(target.x - zero.x) <= 1.1920929e-07f
            && std::fabs(target.y - zero.y) <= 1.1920929e-07f
            && std::fabs(target.z - zero.z) <= 1.1920929e-07f)
#endif
        {
            Vec3 forward = equipment->getFaceing();
            forward.y = 0.0f;
#if DEDICATED && !defined(_MSC_VER)
            tick_arithmetic::normal3(forward);
            target={store(wide(forward.x)*wide(500)+wide(position.x)),
                    store((wide(forward.y)*wide(500)+wide(position.y))+wide(200)),
                    store(wide(500)*wide(forward.z)+wide(position.z))};
#else
            vehiclecontrol::normalizeVec3(forward);
            target = Vec3{forward.x * 500.0f + position.x,
                          forward.y * 500.0f + position.y + 200.0f,
                          forward.z * 500.0f + position.z};
#endif
            static_cast<BotMain*>(bot)->setTakeOffPosition(target);
        }
    }
#if DEDICATED && !defined(_MSC_VER)
    const R tx=wide(target.x)-wide(position.x),ty=wide(target.y)-wide(position.y),tz=wide(target.z)-wide(position.z);
    direction={store(tx),store(ty),store(tz)};
    const float distance=store(bf2x87::rootFloat((ty*ty+tx*tx)+tz*tz)); // ELF 002CDE96..002CDEA8
#else
    direction = Vec3{target.x - position.x, target.y - position.y, target.z - position.z};
    const float distance = std::sqrt(dotPlane(direction, direction));
#endif
    if (distance > 0.0001f)
    {
#if DEDICATED && !defined(_MSC_VER)
        const R inverse=wide(1)/wide(distance);
        direction={store(wide(direction.x)*inverse),store(wide(direction.y)*inverse),store(inverse*wide(direction.z))};
#else
        const float inverse = 1.0f / distance;
        direction.x *= inverse;
        direction.y *= inverse;
        direction.z *= inverse;
#endif
    }
    else
    {
        const Mat4& current = equipment->getTransformation();
        direction = Vec3{current.m[8], current.m[9], current.m[10]};
    }
#if DEDICATED && !defined(_MSC_VER)
    float heightError=store(wide(clearance)-wide(altitude));
#else
    float heightError = clearance - altitude;
#endif
    IAITerrain* terrain = static_cast<IAITerrain*>(CommonSingletonServer::m_iaiTerrain);
    if (!takingOff && terrain->isInsideCombatArea(bot->getPlayer()))
    {
        bool reverse = direction.y < -0.7f;
        // [CHOSEN, not recovered] AIX: retail extended to 500 m before turning back on a target it had
        // passed, so a ground attack was a few seconds of fire and a long loop; 350 m.
        const bool runs = aixsettings::advancedFlight();
        if (!reverse && horizontalDistanceSq < (runs ? 122500.0f : 250000.0f))
        {
            const Mat4& current = equipment->getTransformation();
#if DEDICATED && !defined(_MSC_VER)
            reverse=wide(.5f)>(wide(current.m[9])*wide(direction.y)+wide(direction.x)*wide(current.m[8]))+
                             wide(direction.z)*wide(current.m[10]);
#else
            reverse = direction.x * current.m[8] + current.m[9] * direction.y
                    + direction.z * current.m[10] < 0.5f;
#endif
        }
        if (reverse)
        {
            direction.x = -direction.x; direction.z = -direction.z;
            // [CHOSEN, not recovered] AIX: retail extended level; the plane now climbs 100 m and bears
            // 40 deg away from the nearest enemy anti-air within 1.5 km (looked up every 2 s).
            if (runs)
                heightError += 100.0f;
            struct AaSide { double time; float sign; };
            static std::map<int, AaSide> s_aaSide;
            AaSide& aa = s_aaSide[bot->getBotId()];
            const double now = static_cast<const IBFTimer*>(CommonSingletonServer::m_iBFTimer)->getGameTime();
            if (runs && (now - aa.time >= 2.0 || now < aa.time))
            {
                aa.time = now;
                aa.sign = 0.0f;
                std::vector<unsigned int> found;
                aixsense::EnemyArmedPred antiAir(bot->getSide(), true);
                const Vec3& self = equipment->getPosition();
                aixsense::environment()->getObjectsWithinRadius(found, self, 1500.0f, bot->getSide(), true, &antiAir);
                float bestSq = 1.0e12f;
                for (std::size_t i = 0; i < found.size(); ++i)
                    if (Information* const site = informationManager->getInformation(found[i]))
                    {
                        const float dx = site->getPosition().x - self.x, dz = site->getPosition().z - self.z;
                        if (dx * dx + dz * dz < bestSq)
                        {
                            bestSq = dx * dx + dz * dz;
                            // side of the AA relative to the flight direction (y of the cross product)
                            aa.sign = direction.z * dx - direction.x * dz > 0.0f ? 1.0f : -1.0f;
                        }
                    }
            }
            if (runs && aa.sign != 0.0f)
            {
                const float c = 0.766f, s = 0.643f * -aa.sign;   // 40 deg, turning away from the AA
                const float x = direction.x * c - direction.z * s;
                direction.z = direction.x * s + direction.z * c;
                direction.x = x;
            }
        }
    }
    return towardsDirection(direction, distance, input, transformation, heightError, clearance,
                             false, previousForward, previousRight, previousUp, mobile, controls,
                             1.0f, speed, false);
}

// ELF 0x2CE3C0
bool PlaneControl::aimAtDirection(Bot* bot, Information* equipment, const Vec3& wanted,
                                  float distance, float throttle, float clearance,
                                  const Vec3& previousForward, const Vec3& previousRight,
                                  const Vec3& previousUp, io::PlayerInput* input)
{
    IPIMobile* mobile = equipment->getMobile();
    if (!mobile)
        return false;
    const Mat4& transformation = equipment->getTransformation();
    const Vec3& velocity = mobile->getSpeed();
#if DEDICATED && !defined(_MSC_VER)
    const float speed = plan_arithmetic::planeSpeed(velocity);
    auto lowest = bf2x87::wide(999999.0f);
#else
    const float speed = std::sqrt(dotPlane(velocity, velocity));
    float lowest = 999999.0f;
#endif
    for (int i = 0; i < 5; ++i)
    {
        const float step = static_cast<float>(i);
#if DEDICATED && !defined(_MSC_VER)
        const Vec3 sample = {aerial_arithmetic::sample(velocity.x,step,.25f,transformation.m[12]),
                             aerial_arithmetic::sample(velocity.y,step,.25f,transformation.m[13]),
                             aerial_arithmetic::sample(velocity.z,step,.25f,transformation.m[14])};
        const float previous = bf2x87::store(lowest);
        const float ground = AerialHeightMap::m_instance->getGroundHeight(sample);
        lowest = plan_arithmetic::planeMinimum(previous,sample.y,bf2x87::wide(ground));
#else
        const Vec3 sample = {step * velocity.x * 0.25f + transformation.m[12],
                             velocity.y * step * 0.25f + transformation.m[13],
                             velocity.z * step * 0.25f + transformation.m[14]};
        const float aboveGround = sample.y - AerialHeightMap::m_instance->getGroundHeight(sample);
        if (lowest > aboveGround)
            lowest = aboveGround;
#endif
    }
#if DEDICATED && !defined(_MSC_VER)
    const float heightError = plan_arithmetic::planeHeightError(clearance,lowest);
#else
    const float heightError = (clearance - lowest) + (clearance - lowest);
#endif
    IPIControlInfo* controls = equipment->getControlInfo();
    const bool takingOff = !bot->isAirBorn();
    Vec3 direction = wanted;
    if (takingOff)
    {
        direction.y = 0.3333f;
#if DEDICATED && !defined(_MSC_VER)
        if (equipment->getAltitude() > 50.0f
            && bf2x87::wide(speed) / bf2x87::wide(mobile->getMaxSpeed()) > bf2x87::wide(0.5f))
#else
        if (equipment->getAltitude() > 50.0f && speed / mobile->getMaxSpeed() > 0.5f)
#endif
            bot->event_airborn();
    }
    const Mat4& current = equipment->getTransformation();
    return towardsDirection(direction, distance, input, current, heightError, clearance, takingOff,
                             previousForward, previousRight, previousUp, mobile, controls,
                             throttle, speed, true);
}

// ELF 0x2CE6D0
bool PlaneControl::towardsDirection(const Vec3& wanted, float, io::PlayerInput* input,
                                    const Mat4& transformation, float heightError, float clearance,
                                    bool takingOff, const Vec3&, const Vec3&, const Vec3&,
                                    IPIMobile* mobile, IPIControlInfo* controls, float throttle,
                                    float speed, bool aiming)
{
    static bool useAngle = true; // ELF .data 0x4BDD44; only read at 0x2CF088.
    const Vec3 up = {transformation.m[4], transformation.m[5], transformation.m[6]};
    const Vec3 right = {transformation.m[0], transformation.m[1], transformation.m[2]};
    const Vec3 forward = {transformation.m[8], transformation.m[9], transformation.m[10]};
    Vec3 direction = wanted;
#if DEDICATED && !defined(_MSC_VER)
    using namespace bf2x87;
    plane_arithmetic::normalize(direction);
#else
    vehiclecontrol::normalizeVec3(direction);
#endif
    const Vec3 worldUp = {0.0f, 1.0f, 0.0f};
#if DEDICATED && !defined(_MSC_VER)
    Vec3 levelRight = plane_arithmetic::cross(worldUp, forward);
    plane_arithmetic::normalize(levelRight, true);
    const Vec3 levelUp = plane_arithmetic::cross(forward, levelRight);
    const bool behind = quietGreater(wide(0), library_argument_arithmetic::dotYXZ(forward, direction));
#else
    Vec3 levelRight = crossPlane(worldUp, forward);
    vehiclecontrol::normalizeVec3(levelRight);
    const Vec3 levelUp = crossPlane(forward, levelRight);
    const bool behind = dotPlane(forward, direction) < 0.0f;
#endif
    Mat4 inverse = planeIdentity();
    inverse.setInverse(transformation);
#if DEDICATED && !defined(_MSC_VER)
    const Vec3 rotation = plane_arithmetic::rotation(inverse, mobile->getRotationalSpeed());
    const float upright = plane_arithmetic::upright(up, levelUp);
    float bank = store(library_argument_arithmetic::dotYXZ(levelUp, right));
    const float altitudeFactor = plane_arithmetic::altitudeFactor(heightError, clearance);
#else
    const Vec3 rotation = rotatePlane(inverse, mobile->getRotationalSpeed());
    const float upright = dotPlane(up, levelUp);
    float bank = dotPlane(right, levelUp);
    const float ratio = heightError / (clearance - 10.0f);
    const float altitudeFactor = clampPlane(planeSign(ratio) * ratio * ratio, 0.0f, 1.0f);
#endif
    const float blend = 1.0f - altitudeFactor;
    float pitch = altitudeFactor + altitudeFactor;
#if DEDICATED && !defined(_MSC_VER)
    // ELF 002CEC71..002CEC94: all four operations precede the climb store.
    const Real exponential = libExpf(plane_arithmetic::expArgument(speed)); // ELF 002CEC71
    const float climb = store(add(mul(div(sub(exponential, wide(1)), wide(9)), wide(-0.833f)), wide(0.333f)));
#else
    const float speedFraction = clampPlane(speed / 43.0f, 0.0f, 1.0f);
    const float exponential = std::exp(clampPlane((1.0f - speedFraction) * 2.302585125f, -10.0f, 10.0f));
    const float climb = ((exponential - 1.0f) / 9.0f) * -0.833f + 0.333f;
#endif
    const float maxClimb = controls->getMaxClimbAngle();
    const float climbLimit = clampPlane(climb, -1.0f, maxClimb);
#if DEDICATED && !defined(_MSC_VER)
    Real pitchLimit = plane_arithmetic::pitchLimit(levelUp.y, forward.y, climbLimit);
#else
    float pitchLimit = 1.0f;
    if (levelUp.y > 0.0f)
    {
        if (forward.y > 0.0f)
            pitchLimit = climbLimit < 0.0f ? (1.0f - levelUp.y) * climbLimit : climbLimit * levelUp.y;
        else
            pitchLimit = climbLimit / levelUp.y;
    }
#endif
    if (!(throttle > pitch))
        throttle = pitch;
#if DEDICATED && !defined(_MSC_VER)
    const Real wantedPitch = library_argument_arithmetic::dotYXZ(levelUp, direction);
#else
    const float wantedPitch = dotPlane(levelUp, direction);
#endif
    if (!(wantedPitch > pitchLimit))
        pitchLimit = wantedPitch;
#if DEDICATED && !defined(_MSC_VER)
    pitch = store(add(mul(pitchLimit, wide(blend)), wide(pitch))); // 002CEDAC
    Real yaw = wide(0);
    if (!takingOff) {
        const Real wantedYaw = library_argument_arithmetic::dotYXZ(levelRight, direction);
        yaw = behind ? (quietGreater(wantedYaw, wide(0)) ? wide(1)
            : quietGreater(wide(0), wantedYaw) ? wide(-1) : wide(0)) : wantedYaw;
    }
    if (aiming && pitch < 0 && quietGreater(library_argument_arithmetic::dotYXZ(forward, direction), wide(0.9f))
        && quietGreater(wide(0.1f), yaw)) {
        yaw = wide(store(yaw)); // 002CF733: this branch spills yaw across LOG10F.
        // ELF 002CF766..002CF7D3: clamp and negation precede the pitch store.
        pitch = store(-clampPlaneLive(libLog10f(library_argument_arithmetic::planePitchLogArgument(pitch)), 0.3f, 1.0f)); // ELF 002CF766
    }
#else
    pitch += pitchLimit * blend;
    float yaw = 0.0f;
    if (!takingOff)
    {
        const float wantedYaw = dotPlane(levelRight, direction);
        yaw = behind ? planeSign(wantedYaw) : wantedYaw;
    }
    if (aiming && pitch < 0.0f && dotPlane(forward, direction) > 0.9f && yaw < 0.1f)
        pitch = -clampPlane(
std::log10
(1.0f - pitch * 18.0f), 0.3f, 1.0f);
#endif
    if (climbLimit < forward.y)
    {
#if DEDICATED && !defined(_MSC_VER)
        yaw = wide(store(yaw)); // 002CF6C8: the second conditional yaw spill.
        // ELF 002CF6D3..002CF706: live negation and selection before the pitch store.
        const Real limited = -libLog10f(library_argument_arithmetic::planeClimbLogArgument(forward.y, climbLimit)); // ELF 002CF6D3
        pitch = store(quietGreater(wide(pitch), limited) ? limited : wide(pitch));
#else
        const float limited = -std::log10(1.0f + (forward.y - climbLimit) * 9.0f);
        if (limited < pitch)
            pitch = limited;
#endif
    }
#if DEDICATED && !defined(_MSC_VER)
    pitch = store(clampPlaneLive(add(wide(pitch), clampPlaneLive(wide(rotation.x), -1, 1)), -1, 1));
    yaw = wide(store(clampPlaneLive(sub(yaw, mul(clampPlaneLive(wide(rotation.y), -1, 1), wide(0.1f))), -1, 1)));
#else
    pitch = clampPlane(pitch + clampPlane(rotation.x, -1.0f, 1.0f), -1.0f, 1.0f);
    yaw = clampPlane(yaw - clampPlane(rotation.y, -1.0f, 1.0f) * 0.1f, -1.0f, 1.0f);
#endif
    const float maxRoll = controls->getMaxRollAngle();
#if DEDICATED && !defined(_MSC_VER)
    const auto inputs = plane_arithmetic::controlInputs(up, right, levelRight, levelUp, upright, pitch, yaw);
    bank = plane_arithmetic::adjustedBank(upright, bank);
    // 002CF072/002CF07A: these inputs spill across ASINF.
    const float pitchInput = store(inputs.pitch), yawInput = store(inputs.yaw);
#else
    const float pitchInput = -(dotPlane(up, levelRight) * yaw + upright * pitch) * 4.0f;
    const float pitchBank = dotPlane(right, levelUp) * pitch;
    const float yawInput = pitchBank + pitchBank + dotPlane(right, levelRight) * yaw;
    if (upright < 0.0f)
        bank = planeSign(bank) * 2.0f - bank;
#endif
#if DEDICATED && !defined(_MSC_VER)
    // ELF 002CF083..002CF181: no angle, wanted-bank or sum spill before clamping.
    const Real angle = libAsinf(store(clampPlaneLive(yaw, -1, 1))); // ELF 002CF083
    const Real wantedBank = useAngle ? mul(angle, wide(3)) : add(yaw, yaw);
    const Real rollInput = add(mul(wide(clampPlane(rotation.z, -1.0f, 1.0f)), wide(0.5f)),
        add(wide(bank), clampPlaneLive(wantedBank, -maxRoll, maxRoll)));
    const float roll = planeImpulse(clampPlane(planeLogResponse(clampPlaneLive(rollInput, -1.0f, 1.0f)), -1.0f, 1.0f));
#else
    const float angle = std::asin(clampPlane(yaw, -1.0f, 1.0f));
    const float wantedBank = useAngle ? angle * 3.0f : yaw + yaw;
    // 0x2CF0F8 then 0x2CF14B: bank + clamped wanted bank first, then the half rotation added.
    const float rollInput = clampPlane(rotation.z, -1.0f, 1.0f) * 0.5f
                          + (bank + clampPlane(wantedBank, -maxRoll, maxRoll));
    const float roll = planeImpulse(clampPlane(planeLogResponse(clampPlane(rollInput, -1.0f, 1.0f)), -1.0f, 1.0f));
#endif
    const float turn = planeImpulse(clampPlane(planeLogResponse(clampPlane(yawInput, -1.0f, 1.0f)), -1.0f, 1.0f));
    const float pitchOutput = clampPlane(clampPlane(pitchInput, -1.0f, 1.0f), -1.0f, 1.0f);
    const float throttleOutput = clampPlane(throttle, 0.0f, 1.0f);
    input->setInput(controls->getDriveThrottleControl(), throttleOutput);
    input->setInput(controls->getDrivePitchControl(), pitchOutput);
    input->setInput(controls->getDriveRollControl(), roll);
    input->setInput(controls->getDriveTurnControl(), turn);
    return true;
}

// ELF 0x2CF9F0
int PlaneControl::roll(float wantedRoll, float, io::PlayerInput* input, const Mat4& transformation,
                       float, bool takingOff, const Vec3& referenceForward,
                       const Vec3& referenceRight, const Vec3& referenceUp, const Vec3&,
                       const Vec3& previousRight, const Vec3& previousUp,
                       IPIControlInfo* controls, float throttle, bool left, bool& wrapped)
{
    Mat4 transpose = planeIdentity();
    float turnInput = planeMappedInput(input, controls->getDriveTurnControl());
    float pitchInput = planeMappedInput(input, controls->getDrivePitchControl());
    float rollInput = planeMappedInput(input, controls->getDriveRollControl());
    const Vec3 up = {transformation.m[4], transformation.m[5], transformation.m[6]};
    const Vec3 right = {transformation.m[0], transformation.m[1], transformation.m[2]};
    transpose.setTranspose(transformation);
    const float halfPi = 1.570796371f;
    const float pi = 3.141592741f;
    const float twoPi = 6.283185482f;
    const float firstPitch =
#if DEDICATED && !defined(_MSC_VER)
        // ELF 002CFCA7: the clamped wide dot stores at 002CFCA4.
        bf2x87::store(bf2x87::sub(bf2x87::libAcosf(library_argument_arithmetic::clampedDotArgument(up, referenceForward)), bf2x87::wide(halfPi))); // ELF 002CFCA7
#else
std::acos
(clampPlane(clampPlane(dotPlane(up, referenceForward), -1.0f, 1.0f), -1.0f, 1.0f)) - halfPi;
#endif
    // The second pitch sample uses the same current up vector, as shipped.
    const float secondPitch =
#if DEDICATED && !defined(_MSC_VER)
        // ELF 002CFD10: the same current-up dot is recomputed before the call.
        bf2x87::store(bf2x87::sub(bf2x87::libAcosf(library_argument_arithmetic::clampedDotArgument(up, referenceForward)), bf2x87::wide(halfPi))); // ELF 002CFD10
#else
std::acos
(clampPlane(clampPlane(dotPlane(up, referenceForward), -1.0f, 1.0f), -1.0f, 1.0f)) - halfPi;
#endif
    const Vec3 worldUp = {0.0f, 1.0f, 0.0f};
#if DEDICATED && !defined(_MSC_VER)
    using namespace bf2x87;
    const Vec3 localUp = {
        store(add(add(mul(wide(transpose.m[4]), wide(1)), mul(wide(transpose.m[0]), wide(0))), mul(wide(transpose.m[8]), wide(0)))),
        store(add(add(mul(wide(transpose.m[5]), wide(1)), mul(wide(transpose.m[1]), wide(0))), mul(wide(transpose.m[9]), wide(0)))),
        store(add(add(mul(wide(transpose.m[6]), wide(1)), mul(wide(transpose.m[2]), wide(0))), mul(wide(transpose.m[10]), wide(0))))};
#else
    const Vec3 localUp = rotatePlane(transpose, worldUp);
#endif
    const float elevation =
#if DEDICATED && !defined(_MSC_VER)
// ELF 002CFDCE: ASINF stores at 002CFDDA.
bf2x87::libAsinfStored // ELF 002CFDCE
#else
std::asin
#endif
(clampPlane(localUp.z, -1.0f, 1.0f));
    float pitchDemand;
    float pitchChange = 0.0f;
    float yawDemand = 0.0f;
    float yawChange = 0.0f;
    float rollDemand;
    float rollChange = 0.0f;
    if (takingOff)
    {
        throttle = 1.0f;
        const float maxClimb = controls->getMaxClimbAngle();
#if DEDICATED && !defined(_MSC_VER)
        // ELF 002D0273..002D02B0: both differences and the quotient are live at the clamp.
        const Real climb = div(sub(wide(maxClimb), wide(elevation)), sub(wide(1.00001f), bf2x87::abs(wide(right.y))));
        pitchDemand = -store(quietGreater(climb, wide(halfPi)) ? wide(halfPi) : climb);
#else
        float climb = (maxClimb - elevation) / (1.00001f - std::fabs(right.y));
        if (climb > halfPi)
            climb = halfPi;
        pitchDemand = -climb;
#endif
        float angle =
#if DEDICATED && !defined(_MSC_VER)
            // ELF 002D02EC: subtract before the float store.
            bf2x87::store(bf2x87::sub(bf2x87::libAcosf(clampPlane(clampPlane(right.y, -1.0f, 1.0f), -1.0f, 1.0f)), bf2x87::wide(halfPi))); // ELF 002D02EC
#else
std::acos
(clampPlane(clampPlane(right.y, -1.0f, 1.0f), -1.0f, 1.0f)) - halfPi;
#endif
        if (up.y < 0.0f)
            angle = planeSign(angle) * pi - angle;
        // 0x2D02FC/0x2D032C store the angle as the roll change, 0x2D0345 its negation as the demand.
        rollChange = angle;
        rollDemand = -angle;
        // The take-off arm leaves the caller's wrapped flag untouched.
    }
    else
    {
#if DEDICATED && !defined(_MSC_VER)
        // ELF 002CFE0D..002CFE58: current pitch spills before the previous product is subtracted.
        pitchDemand = store(mul(wide(firstPitch), wide(up.y)));
        pitchChange = store(sub(wide(pitchDemand), mul(wide(previousUp.y), wide(secondPitch))));
        const Real liveYawDemand = mul(sub(wide(1), wide(up.y)), wide(firstPitch));
        yawDemand = store(liveYawDemand);
        yawChange = store(sub(liveYawDemand, mul(sub(wide(1), wide(previousUp.y)), wide(secondPitch))));
#else
        pitchDemand = firstPitch * up.y;
        pitchChange = pitchDemand - previousUp.y * secondPitch;
        yawDemand = (1.0f - up.y) * firstPitch;
        yawChange = yawDemand - (1.0f - previousUp.y) * secondPitch;
#endif
        float angle =
#if DEDICATED && !defined(_MSC_VER)
            // ELF 002CFEA6: the dot is clamped live before the argument store.
            bf2x87::store(bf2x87::sub(bf2x87::libAcosf(library_argument_arithmetic::clampedDotArgument(right, referenceUp)), bf2x87::wide(halfPi))); // ELF 002CFEA6
#else
std::acos
(clampPlane(clampPlane(dotPlane(right, referenceUp), -1.0f, 1.0f), -1.0f, 1.0f)) - halfPi;
#endif
#if DEDICATED && !defined(_MSC_VER)
        if (quietGreater(wide(0), library_argument_arithmetic::dotYXZ(referenceRight, right)))
#else
        if (dotPlane(referenceRight, right) < 0.0f)
#endif
            angle = twoPi - angle;
#if DEDICATED && !defined(_MSC_VER)
        // ELF 002CFF55..002CFFB0: quadrant correction and subtraction from
        // the stored current angle precede the first result store.
        // 002CFF6C..002CFF8E: the quadrant test reads the unstored dot product.
        bf2x87::Real previous = bf2x87::sub(bf2x87::libAcosf(library_argument_arithmetic::clampedDotArgument(previousRight, referenceUp)), bf2x87::wide(halfPi)); // ELF 002CFF55
        const bf2x87::Real quadrant = bf2x87::add(bf2x87::add(
            bf2x87::mul(bf2x87::wide(previousRight.y), bf2x87::wide(referenceRight.y)),
            bf2x87::mul(bf2x87::wide(previousRight.x), bf2x87::wide(referenceRight.x))),
            bf2x87::mul(bf2x87::wide(previousRight.z), bf2x87::wide(referenceRight.z)));
        if (bf2x87::quietGreater(bf2x87::wide(0.0f), quadrant))
            previous = bf2x87::sub(bf2x87::wide(twoPi), previous);
        // 002CFFB0: FST keeps the change; the left turn's wrap test at 002CFFCA
        // reads that register, the right turn's (002D0218) the stored float.
        const bf2x87::Real liveRollChange = bf2x87::sub(bf2x87::wide(angle), previous);
        rollChange = bf2x87::store(liveRollChange);
#else
        float previous =
std::acos
(clampPlane(clampPlane(dotPlane(previousRight, referenceUp), -1.0f, 1.0f), -1.0f, 1.0f)) - halfPi;
        if (dotPlane(referenceRight, previousRight) < 0.0f)
            previous = twoPi - previous;
        rollChange = angle - previous;
#endif
        rollDemand = angle - wantedRoll;
#if DEDICATED && !defined(_MSC_VER)
        if (left ? bf2x87::quietGreater(bf2x87::wide(-pi), liveRollChange) : rollChange > pi)
#else
        if (left ? rollChange < -pi : rollChange > pi)
#endif
        {
            rollChange = left ? twoPi + rollChange : twoPi - rollChange;
            wrapped = true;
        }
        else
            wrapped = false;
    }
    const float pitchScale = controls->getPitchScale();
    const float pitchLookAhead = controls->getPitchLookAhead();
    const float pitchSensitivity = controls->getPitchSensitivity();
    updateAngle(pitchDemand, pitchChange, pitchInput, pitchSensitivity, pitchLookAhead, pitchScale);
    const float rollScale = controls->getRollScale();
    const float rollLookAhead = controls->getRollLookAhead();
    const float rollSensitivity = controls->getRollSensitivity();
    updateAngle(rollDemand, rollChange, rollInput, rollSensitivity, rollLookAhead, rollScale);
    if (takingOff)
        turnInput = 0.0f;
    else
    {
        const float yawScale = controls->getYawScale();
        const float yawLookAhead = controls->getYawLookAhead();
        const float yawSensitivity = controls->getYawSensitivity();
        updateAngle(yawDemand, yawChange, turnInput, yawSensitivity, yawLookAhead, yawScale);
    }
    input->setInput(controls->getDriveThrottleControl(), throttle);
    input->setInput(controls->getDrivePitchControl(), pitchInput);
    input->setInput(controls->getDriveRollControl(), rollInput);
    input->setInput(controls->getDriveTurnControl(), turnInput);
    return 1;
}

// ELF 0x2D03E0 (listing; Ghidra cross-check). On the ground (BotMain +0x1A4 isAirBorn false) and
// slower than 0.1 (IPIMobile +0x24, asked before `move` is tested), moving releases inputs 0, 2,
// 1 and 3. Look releases 4 and 5; trigger 8, 31, 14..30, 38, 37, 10, 32 and 47. The information
// is not null-tested. Returns 1.
int PlaneControl::resetControls(Bot* bot, Information* equipment, io::PlayerInput* input, bool move, bool look, bool trigger)
{
    IPIMobile* const mobile = equipment->getMobile();                     // +0x38
    if (!bot->isAirBorn() && mobile->getSpeedMagnitude() < 0.1f && move)
    {
        input->setInput(static_cast<io::PlayerInputMap>(0), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(2), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(1), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(3), 0.0f);
    }
    if (look)
    {
        input->setInput(static_cast<io::PlayerInputMap>(4), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(5), 0.0f);
    }
    if (trigger)
    {
        input->setInput(static_cast<io::PlayerInputMap>(8), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(31), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(14), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(15), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(16), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(17), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(18), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(19), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(20), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(21), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(22), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(23), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(24), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(25), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(26), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(27), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(28), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(29), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(30), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(38), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(37), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(10), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(32), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(47), 0.0f);
    }
    return 1;
}

} // namespace ai
} // namespace hfe
} // namespace dice
