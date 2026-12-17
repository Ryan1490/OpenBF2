// Helicopter attitude, height and obstacle-avoidance controls.

// static init: ELF 0x2CB150 (__tcf_0 0x2CB1B0, _GLOBAL__I 0x2CB1E0): <iostream>'s Init object only.
#include <iostream>

#include "HeliControl.h"
#include "ControlArithmetic.h"
#include "AerialArithmetic.h"
#include "../AIUtils/DecisionArithmetic.h"
#include "../AIUtils/TickArithmetic.h"
#include "../AIUtils/MovementTickArithmetic.h"

#include "VehicleControlInline.h"
#include "../AIBot/BotMain.h"
#include "../AIUtils/AixHeli.h"   // [CHOSEN] AIX: advanced helicopter flight
#include "../AIKnowledge/Information.h"
#include "../Main/InformationManager.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/IPIControlInfo.h"
#include "../AIPathFinding/AerialHeightMap/AerialHeightMap.h"
#include "VehicleControlInline.h"
#include "../../../../IO/Input/PlayerInput.h"
#include "../../../../Math/Mat4.h"
#include <cmath>
#include "../../../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace ai {

namespace {

// [INFERRED] Names for inline scalar/vector operations in the control bodies.
float clampHeliInput(float value, float minimum, float maximum)
{
    if (value < minimum)
        return minimum;
    return value > maximum ? maximum : value;
}

Vec3 rotateHeliVector(const Mat4& matrix, const Vec3& v)
{
    // The retail expansions (moveToPoint 0x2C9A30..0x2C9A7D, aimAtDirection 0x2CA8CD..0x2CA91C) add the
    // x and y products before the z product in every component.
    return Vec3{matrix.m[0] * v.x + matrix.m[4] * v.y + matrix.m[8] * v.z,
                matrix.m[1] * v.x + matrix.m[5] * v.y + matrix.m[9] * v.z,
                matrix.m[2] * v.x + matrix.m[6] * v.y + matrix.m[10] * v.z};
}

} // namespace

bool avoidRight(Bot* bot, float& clearance);

// ELF 0x2C8A80
void HeliControl::quickyMoveForward(Bot* bot, float heightDifference, const Vec3& rotationalSpeed)
{
    static float maxHeightDiff = 10.0f;
    static float wantedPitchAtMaxHeight = -0.45f;
    static float wantedPitchAtMinHeight = -0.1f;
    Information* information = informationManager->getInformation(bot->getCurrentEquipment());
    io::PlayerInput* input = bot->getInput();
    input->setInput(information->getControlInfo()->getDriveThrottleControl(), 1.0f);
#if !defined(_MSC_VER)
    keepPitchAt(bot, control_arithmetic::quickPitch(heightDifference, maxHeightDiff,
                wantedPitchAtMaxHeight, wantedPitchAtMinHeight), 1.0f, 0.3f, rotationalSpeed, 0.0f);
#else
    const float factor = clampHeliInput(heightDifference / maxHeightDiff, -1.0f, 1.0f);
    keepPitchAt(bot, wantedPitchAtMinHeight + (wantedPitchAtMaxHeight - wantedPitchAtMinHeight) *
                    (1.0f - (factor + 1.0f) * 0.5f),
                1.0f, 0.3f, rotationalSpeed, 0.0f);
#endif
}

// ELF 0x2C8D00
int HeliControl::gotoHeight(Bot* bot, float height, const Vec3& rotationalSpeed)
{
    static float maxHeightDiff = 5.0f;
    static float wantedElevationAtMaxHeightDiff = 5.0f;
    static float maxElevationDiff = 2.0f;
    static float minThrottleInput = 0.0f;
    static float maxAngle = 0.3f;
    static float wantedRotationSpeedAtMaxAngle = 0.5f;
    static float maxRotationSpeedDiff = 0.4f;
    Information* information = informationManager->getInformation(bot->getCurrentEquipment());
    io::PlayerInput* input = bot->getInput();
    if (!bot->isAirBorn() && information->getAltitude() > 5.0f)
        bot->event_airborn();
    const Mat4& transformation = information->getTransformation();
    IPIMobile* mobile = information->getMobile();
    IPIControlInfo* controls = information->getControlInfo();
#if DEDICATED && !defined(_MSC_VER)
    const float elevation = decision_arithmetic::elevation(height, transformation.m[13], maxHeightDiff,
                                                          wantedElevationAtMaxHeightDiff);
    const Vec3& speed = mobile->getSpeed();
    const float throttle = decision_arithmetic::heightThrottle(elevation, speed.y, maxElevationDiff,
                                                               minThrottleInput, transformation.m[5]);
    input->setInput(controls->getDriveThrottleControl(), throttle);
    const float pitch = decision_arithmetic::heightAttitude(
        transformation.m[9], rotationalSpeed.x, maxAngle, wantedRotationSpeedAtMaxAngle, maxRotationSpeedDiff, false);
    input->setInput(controls->getDrivePitchControl(), pitch);
    const float roll = decision_arithmetic::heightAttitude(
        transformation.m[1], rotationalSpeed.z, maxAngle, wantedRotationSpeedAtMaxAngle, maxRotationSpeedDiff, true);
    input->setInput(controls->getDriveRollControl(), roll);
#else
    const float elevation = clampHeliInput((height - transformation.m[13]) / maxHeightDiff,
                                          -1.0f, 1.0f) * wantedElevationAtMaxHeightDiff;
    const Vec3& speed = mobile->getSpeed();
    float throttle = clampHeliInput(clampHeliInput((elevation - speed.y) / maxElevationDiff,
                                                  -1.0f, 1.0f) + minThrottleInput, 0.0f, 1.0f);
    if (elevation > 0.0f && speed.y < 0.0f && transformation.m[5] > 0.0f)
        throttle = 1.0f;
    input->setInput(controls->getDriveThrottleControl(), throttle);
    float difference = (clampHeliInput(transformation.m[9] / maxAngle, -1.0f, 1.0f) *
                        wantedRotationSpeedAtMaxAngle - rotationalSpeed.x) / maxRotationSpeedDiff;
    float value = difference * difference;
    if (value > 1.0f)
        value = 1.0f;
    if (difference < 0.0f)
        value = -value;
    input->setInput(controls->getDrivePitchControl(), value);
    difference = (-clampHeliInput(transformation.m[1] / maxAngle, -1.0f, 1.0f) *
                  wantedRotationSpeedAtMaxAngle - rotationalSpeed.z) / maxRotationSpeedDiff;
    value = difference * difference;
    if (value > 1.0f)
        value = 1.0f;
    if (difference > 0.0f)
        value = -value;
    input->setInput(controls->getDriveRollControl(), value);
#endif
    input->setInput(controls->getDriveTurnControl(), 0.0f);
    return 1;
}

// ELF 0x2C9060
void HeliControl::strafeTo(Bot* bot, const Vec3& target, const Vec3& rotationalSpeed)
{
    static float maxDist = 20.0f;
    static float maxValue = 0.25f;
    static float maxInput = 0.15f;
    Information* information = informationManager->getInformation(bot->getCurrentEquipment());
    const Mat4& transformation = information->getTransformation();
#if !defined(_MSC_VER)
    using namespace control_arithmetic;
    const R dx = wide(target.x) - wide(transformation.m[12]);
    const R dy = wide(target.y) - wide(transformation.m[13]);
    const R dz = wide(target.z) - wide(transformation.m[14]);
    const R side = dotYXZ(dx, dy, dz, transformation.m[0], transformation.m[1], transformation.m[2]);
    const float forward = bf2x87::store(dotYXZ(dx, dy, dz, transformation.m[8], transformation.m[9], transformation.m[10]));
    keepRollAt(bot, bf2x87::store(-clamp(side / wide(maxDist)) * wide(maxValue)),
               maxInput, 0.2f, rotationalSpeed);
    keepPitchAt(bot, bf2x87::store(-clamp(wide(forward) / wide(maxDist)) * wide(maxValue)),
                maxInput, 0.2f, rotationalSpeed, 0.0f);
#else
    const Vec3 delta = {target.x - transformation.m[12], target.y - transformation.m[13],
                        target.z - transformation.m[14]};
    const float side = delta.x * transformation.m[0] + delta.y * transformation.m[1] +
                       delta.z * transformation.m[2];
    const float forward = delta.x * transformation.m[8] + delta.y * transformation.m[9] +
                          delta.z * transformation.m[10];
    keepRollAt(bot, -clampHeliInput(side / maxDist, -1.0f, 1.0f) * maxValue,
               maxInput, 0.2f, rotationalSpeed);
    keepPitchAt(bot, -clampHeliInput(forward / maxDist, -1.0f, 1.0f) * maxValue,
                maxInput, 0.2f, rotationalSpeed, 0.0f);
#endif
}

// ELF 0x2C9220
void HeliControl::keepRollAt(Bot* bot, float dot, float maxInput, float maxSpeed,
                           const Vec3& rotationalSpeed)
{
    keepDotAt(bot, 2, dot, maxInput, maxSpeed, rotationalSpeed, 0.0f);
}

// ELF 0x2C9280
void HeliControl::keepPitchAt(Bot* bot, float dot, float maxInput, float maxSpeed,
                            const Vec3& rotationalSpeed, float feedForward)
{
    keepDotAt(bot, 0, dot, maxInput, maxSpeed, rotationalSpeed, feedForward);
}

// ELF 0x2C92D0
void HeliControl::keepDotAt(Bot* bot, int axis, float dot, float maxInput, float maxSpeed,
                          const Vec3& rotationalSpeed, float feedForward)
{
    static float maxDiff = 0.02f;
    static float maxAngleSpeedDiff = 0.1f;
    Information* information = informationManager->getInformation(bot->getCurrentEquipment());
    io::PlayerInput* input = bot->getInput();
    IPIControlInfo* controls = information->getControlInfo();
    const Mat4& transformation = information->getTransformation();
    const float currentDot = axis == 0 ? transformation.m[9] : transformation.m[1];
    const float speed = axis == 0 ? rotationalSpeed.x : rotationalSpeed.z;
#if !defined(_MSC_VER)
    const float value = control_arithmetic::attitude(axis, dot, currentDot, speed, maxInput,
                                                    maxSpeed, feedForward, maxDiff, maxAngleSpeedDiff);
    if (axis == 2)
        input->setInput(controls->getDriveRollControl(), value);
    else
        input->setInput(controls->getDrivePitchControl(), value);
#else
    float wantedSpeed = clampHeliInput((dot - currentDot) / maxDiff, -1.0f, 1.0f);
    if (axis == 0)
        wantedSpeed = -wantedSpeed;
    float value = clampHeliInput(((wantedSpeed * maxSpeed - feedForward) - speed) /
                                maxAngleSpeedDiff, -1.0f, 1.0f) * maxInput;
    if (axis == 2)
        input->setInput(controls->getDriveRollControl(), -value);
    else
        input->setInput(controls->getDrivePitchControl(), value);
#endif
}

// ELF 0x2C9450
void HeliControl::limitSpeedTo(Bot* bot, float speed, float limit, float maxRotationSpeed,
                             const Vec3& rotationalSpeed)
{
    static float minPitch = 0.0f;
    static float additional = 0.3f;
    static float maxInput = 1.0f;
    static float maxPitch = 0.5f;
    if (limit > std::fabs(speed))
        return;
    Information* information = informationManager->getInformation(bot->getCurrentEquipment());
    information->getTransformation();
#if !defined(_MSC_VER)
    keepPitchAt(bot, control_arithmetic::speedPitch(speed, limit, minPitch, additional, maxPitch),
                maxInput, maxRotationSpeed, rotationalSpeed, 0.0f);
#else
    float factor = (std::fabs(speed) - limit) / 5.0f;
    float sign = speed > 0.0f ? 1.0f : (speed < 0.0f ? -1.0f : 0.0f);
    if (factor > 1.0f)
        factor = 1.0f;
    keepPitchAt(bot, factor * factor * (limit == 0.0f ? maxPitch : additional) * sign + minPitch,
                maxInput, maxRotationSpeed, rotationalSpeed, 0.0f);
#endif
}

// ELF 0x2C95D0
float HeliControl::keepHeight(Bot* bot, float clearance, float minimumHeight,
                             const Vec3& rotationalSpeed)
{
    Information* information = informationManager->getInformation(bot->getCurrentEquipment());
    const Vec3& speed = information->getMobile()->getSpeed();
    const Mat4& transformation = information->getTransformation();
    (void)std::sqrt(speed.x * speed.x + speed.y * speed.y + speed.z * speed.z);
    float highest = -999999.0f;
    for (int i = 0; i < 5; ++i)
    {
        const float time = static_cast<float>(i);
        const Vec3 position = {speed.x * time + transformation.m[12],
                               speed.y * time + transformation.m[13],
                               speed.z * time + transformation.m[14]};
        const float height = AerialHeightMap::m_instance->getGroundHeight(position);
        if (height > highest)
            highest = height;
    }
    float height = clearance + highest;
    if (!(height > minimumHeight))
        height = minimumHeight;
    gotoHeight(bot, height, rotationalSpeed);
    return height - transformation.m[13];
}

// ELF 0x2C9760
int HeliControl::moveToPoint(Bot* bot, const Vec3& point, float height, const Vec3& acceleration)
{
    static float minAltitudeDiff = 5.0f;
    static float maxAltitudeDiff = 15.0f;
    static float maxDistanceForStrafe = 20.0f;
    static float minDist = 5.0f;
    static float speedAtMax = 5.0f;
    static float speedAtMin = 3.0f;
    static float maxSpeed = 35.0f;
    static float altitudeFactorTweak = 0.9f;
    static float maxSpeedDiff = 10.0f;
    static float maxAcceleration = 15.0f;
    static float maxAccelerationDiff = 6.0f;
    static float maxDiff = 0.2f;
    static float maxInput = 1.0f;
    // [CHOSEN, not recovered] AIX: with aiSettings.setFlightSystem Advanced (the default) a bot pilot
    // flies with AixHeli.h: anticipated terrain, measured airframe, missions (docs/retail-fixes.md does
    // not apply: a fork feature, not a retail fix).
    if (Information* const heli = aixheli::pilotedHelicopter(bot))
        return aixheli::moveToPoint(bot, heli, point, height);
    Information* const info = informationManager->getInformation(bot->getCurrentEquipment());
    io::PlayerInput* const input = bot->getInput();
    if (!info)
        return false;
    IPIMobile* const mobile = info->getMobile();
    const Vec3& speed = mobile->getSpeed();
    const Mat4& transform = info->getTransformation();
    IPIControlInfo* const controls = info->getControlInfo();
    const Vec3& position = info->getPosition();
#if DEDICATED && !defined(_MSC_VER)
    using bf2x87::wide;
    using bf2x87::store;
    using R = bf2x87::Real;
    // ELF 002C9816..002C983F: the component stores do not pop the differences.
    const R dx=wide(point.x)-wide(position.x), dz=wide(point.z)-wide(position.z);
    Vec3 direction={store(dx),0,store(dz)};
    const float distance=store(bf2x87::rootFloat((wide(0)*wide(0)+dx*dx)+dz*dz));
#else
    Vec3 direction = {point.x - position.x, 0.0f, point.z - position.z};
    const float distance = std::sqrt(direction.x * direction.x + direction.y * direction.y + direction.z * direction.z);
#endif
    if (distance < 0.001f)
        direction = {0.0f, 0.0f, 1.0f};
    else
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
#if DEDICATED && !defined(_MSC_VER)
    const float altitude = store(AerialHeightMap::m_instance->getAltitude(info->getPosition()));
#else
    const float altitude = AerialHeightMap::m_instance->getAltitude(info->getPosition());
#endif
    Mat4 inverseTransform = {{1.0f, 0.0f, 0.0f, 0.0f,
                             0.0f, 1.0f, 0.0f, 0.0f,
                             0.0f, 0.0f, 1.0f, 0.0f,
                             0.0f, 0.0f, 0.0f, 1.0f}};
    inverseTransform.setInverse(transform);
    Vec3 facing = info->getFaceing();
    facing.y = 0.0f;
#if DEDICATED && !defined(_MSC_VER)
    tick_arithmetic::normal3(facing);
    // ELF 002C99C7..002C99F1: every acceleration accumulation spills.
    const float forwardAcceleration=tick_arithmetic::boatYaw(facing,acceleration);
    const float forwardSpeed=store(tick_arithmetic::forward(speed,facing));
    const Vec3& rotation=mobile->getRotationalSpeed();
    const Vec3 localRotation=tick_arithmetic::transform(rotation,inverseTransform.m);
#else
    vehiclecontrol::normalizeVec3(facing);
    const float forwardAcceleration = facing.x * acceleration.x + facing.y * acceleration.y + facing.z * acceleration.z;
    const float forwardSpeed = facing.x * speed.x + facing.y * speed.y + facing.z * speed.z;
    const Vec3& rotation = mobile->getRotationalSpeed();
    const Vec3 localRotation = {
        rotation.x * inverseTransform.m[0] + rotation.y * inverseTransform.m[4] + rotation.z * inverseTransform.m[8],
        rotation.x * inverseTransform.m[1] + rotation.y * inverseTransform.m[5] + rotation.z * inverseTransform.m[9],
        rotation.x * inverseTransform.m[2] + rotation.y * inverseTransform.m[6] + rotation.z * inverseTransform.m[10]};
#endif
    float groundHeight;
    if (avoidCrash(bot, localRotation, groundHeight))
        return true;
#if DEDICATED && !defined(_MSC_VER)
    const R clearanceHeight=wide(height)+wide(groundHeight);
    const float desiredHeight=store(clearanceHeight>wide(point.y) ? clearanceHeight : wide(point.y));
#else
    const float clearanceHeight = height + groundHeight;
    const float desiredHeight = clearanceHeight > point.y ? clearanceHeight : point.y;
#endif
    gotoHeight(bot, desiredHeight, localRotation);
#if DEDICATED && !defined(_MSC_VER)
    const R heightDifference=wide(desiredHeight)-wide(transform.m[13]);
    R altitudeFactor=wide(0);
    if (!(wide(minAltitudeDiff)>heightDifference)) {
        altitudeFactor=(heightDifference-wide(minAltitudeDiff))/(wide(maxAltitudeDiff)-wide(minAltitudeDiff));
        if (altitudeFactor>wide(1)) altitudeFactor=wide(1);
    }
#else
    const float heightDifference = desiredHeight - transform.m[13];
    float altitudeFactor = 0.0f;
    if (!(minAltitudeDiff > heightDifference))
    {
        altitudeFactor = (heightDifference - minAltitudeDiff) / (maxAltitudeDiff - minAltitudeDiff);
        if (altitudeFactor > 1.0f)
            altitudeFactor = 1.0f;
    }
#endif
    if (maxDistanceForStrafe > distance && altitudeFactor < 0.1f)
    {
#if DEDICATED && !defined(_MSC_VER)
        R desiredSpeed=wide(speedAtMin);
        if (!(minDist>distance))
            desiredSpeed=((wide(distance)-wide(minDist))/(wide(maxDistanceForStrafe)-wide(minDist)))*
                         (wide(speedAtMax)-wide(speedAtMin))+wide(speedAtMin);
        if (wide(std::fabs(forwardSpeed))>desiredSpeed)
            limitSpeedTo(bot,forwardSpeed,store(desiredSpeed),0.3f,localRotation);
#else
        float desiredSpeed = speedAtMin;
        if (!(minDist > distance))
            desiredSpeed = ((distance - minDist) / (maxDistanceForStrafe - minDist)) * (speedAtMax - speedAtMin) + speedAtMin;
        if (std::fabs(forwardSpeed) > desiredSpeed)
            limitSpeedTo(bot, forwardSpeed, desiredSpeed, 0.3f, localRotation);
#endif
        else
            strafeTo(bot, point, localRotation);
        return true;
    }
    float turn = 0.0f;
    if (altitude > 5.0f)
    {
#if DEDICATED && !defined(_MSC_VER)
        // ELF 002C9E28: this value spills only across the turn callback.
        altitudeFactor=wide(store(altitudeFactor));
#endif
        turn = turnTowardsDirection(bot, direction, localRotation);
    }
    if (turn > 45.0f)
    {
        limitSpeedTo(bot, forwardSpeed, 5.0f, 0.3f, localRotation);
        return true;
    }
    if (!(altitude > 5.0f))
        return true;
#if DEDICATED && !defined(_MSC_VER)
    const movement_tick_arithmetic::HeliPitchTuning tuning={maxSpeed,altitudeFactorTweak,maxSpeedDiff,
        maxAcceleration,maxAccelerationDiff,maxDiff,maxInput};
    const float pitchInput=movement_tick_arithmetic::heliPitch(distance,altitudeFactor,forwardSpeed,
        forwardAcceleration,transform.m[9],localRotation.x,tuning);
#else
    // [INFERRED] inline clamp expansion; unordered values pass through.
    const auto clamp = [](float value, float low, float high) {
        return low > value ? low : (value > high ? high : value);
    };
    const float distanceFactor = distance / 50.0f < 1.0f ? distance / 50.0f : 1.0f;
    const float desiredSpeed = distanceFactor * ((1.0f - altitudeFactor * altitudeFactorTweak) * maxSpeed);
    const float speedFactor = clamp((desiredSpeed - forwardSpeed) / maxSpeedDiff, -1.0f, 1.0f);
    const float accelerationFactor = clamp((speedFactor * maxAcceleration - forwardAcceleration) / maxAccelerationDiff, -0.1f, 1.0f);
    const float pitchDifference = clamp(accelerationFactor * -0.4f - transform.m[9], -1.0f, 1.0f);
    const float pitchFactor = clamp(pitchDifference / maxDiff, -1.0f, 1.0f);
    const float damping = clamp(4.0f * localRotation.x, -1.2f, 1.2f);
    const float pitchInput = clamp(pitchFactor * -maxInput - damping, -maxInput, maxInput);
#endif
    input->setInput(controls->getDrivePitchControl(), pitchInput);
    return true;
}

// ELF 0x2C9F30
bool HeliControl::avoidCrash(Bot* bot, const Vec3& rotationalSpeed, float& ground)
{
    static float tiltLimit = 0.2f;
    static float safetyConstant = 0.08f;
    static bool testAvoidCrash = false;
    static float minDiffToTryToTurn = -10.0f;
    static float roll = -0.2f;
    static float maxInput = 0.5f;
    static float maxRotSpeed = 0.5f;
    static float maxDiff = 10.0f;
    static float minValue = 0.1f;
    static float addition = 0.3f;
    static float speedLimit = 3.0f;
    Information* information = informationManager->getInformation(bot->getCurrentEquipment());
    io::PlayerInput* input = bot->getInput();
    IPIMobile* mobile = information->getMobile();
    const Mat4& transformation = information->getTransformation();
    const Vec3& speed = mobile->getSpeed();
    IPIControlInfo* controls = information->getControlInfo();
    ground = -99999.0f;
    const bool tilted = std::fabs(transformation.m[1]) > tiltLimit ||
                         std::fabs(transformation.m[9]) > 0.6f;
    const Vec3 facing = information->getFaceing();
#if DEDICATED && !defined(_MSC_VER)
    bf2x87::Real forwardSpeed = aerial_arithmetic::dot(facing, speed);
#else
    float forwardSpeed = facing.x * speed.x + facing.y * speed.y + facing.z * speed.z;
#endif
    if (!(forwardSpeed > 4.0f))
        forwardSpeed = 4.0f;
    float lowest = 999999.0f;
    if (!tilted)
    {
#if DEDICATED && !defined(_MSC_VER)
        // ELF 002CA2C1: forward speed spills across the second facing callback.
        forwardSpeed = bf2x87::wide(bf2x87::store(forwardSpeed));
        const Vec3 currentFacing = information->getFaceing();
        Vec3 direction = aerial_arithmetic::direction(currentFacing, bf2x87::store(forwardSpeed));
        const int count = aerial_arithmetic::count(bf2x87::store(forwardSpeed), safetyConstant);
#else
        const Vec3 currentFacing = information->getFaceing();
        Vec3 direction = {currentFacing.x * forwardSpeed, currentFacing.y * forwardSpeed,
                           currentFacing.z * forwardSpeed};
        if (forwardSpeed > 0.00001f)
        {
            const float inverse = 1.0f / forwardSpeed;
            direction.x *= inverse;
            direction.y *= inverse;
            direction.z *= inverse;
        }
        int count = static_cast<int>((forwardSpeed * safetyConstant * forwardSpeed) / 15.0f) + 2;
        if (count < 6)
            count = 5;
#endif
        for (int i = 0; i < count; ++i)
        {
            const float sample = static_cast<float>(i);
#if DEDICATED && !defined(_MSC_VER)
            const Vec3 position = {aerial_arithmetic::sample(direction.x, sample, 15, transformation.m[12]),
                                   aerial_arithmetic::sample(direction.y, sample, 15, transformation.m[13]),
                                   aerial_arithmetic::sample(direction.z, sample, 15, transformation.m[14])};
            const bf2x87::Real altitude = bf2x87::wide(AerialHeightMap::m_instance->getAltitude(position));
            const bf2x87::Real groundHeight = bf2x87::wide(position.y) - altitude;
            if (groundHeight > bf2x87::wide(ground))
                ground = bf2x87::store(groundHeight);
            if (bf2x87::wide(lowest) > altitude)
                lowest = bf2x87::store(altitude);
#else
            const Vec3 position = {(direction.x * sample) * 15.0f + transformation.m[12],
                                   (direction.y * sample) * 15.0f + transformation.m[13],
                                   (direction.z * sample) * 15.0f + transformation.m[14]};
            const float altitude = AerialHeightMap::m_instance->getAltitude(position);
            if (position.y - altitude > ground)
                ground = position.y - altitude;
            if (lowest > altitude)
                lowest = altitude;
#endif
        }
        if (!(lowest < 5.0f && forwardSpeed > 4.0f) && !testAvoidCrash)
            return false;
    }
    if (!(lowest < minDiffToTryToTurn) || tilted)
        keepRollAt(bot, 0.0f, 1.0f, 0.5f, rotationalSpeed);
    else
    {
        input->setInput(static_cast<io::PlayerInputMap>(0), 0.5f);
        float sideClearance;
        const bool right = avoidRight(bot, sideClearance);
        keepRollAt(bot, right ? roll : -roll, maxInput, maxRotSpeed, rotationalSpeed);
        if (sideClearance > -10.0f)
        {
#if DEDICATED && !defined(_MSC_VER)
            const Vec3 axis = {transformation.m[8], transformation.m[9], transformation.m[10]};
            const float forward = bf2x87::store(aerial_arithmetic::dotXFirst(speed, axis));
#else
            const float forward = speed.x * transformation.m[8] + speed.y * transformation.m[9] +
                                   speed.z * transformation.m[10];
#endif
            limitSpeedTo(bot, forward, 5.0f, 0.3f, rotationalSpeed);
            input->setInput(controls->getDriveThrottleControl(), 1.0f);
            return true;
        }
    }
#if DEDICATED && !defined(_MSC_VER)
    const Vec3 axis = {transformation.m[8], transformation.m[9], transformation.m[10]};
    const bf2x87::Real forward = aerial_arithmetic::dotXFirst(speed, axis);
    limitSpeedTo(bot, bf2x87::store(forward), speedLimit,
                 aerial_arithmetic::gain(forward, maxDiff, addition, minValue), rotationalSpeed);
#else
    const float forward = speed.x * transformation.m[8] + speed.y * transformation.m[9] +
                           speed.z * transformation.m[10];
    float factor = 0.0f;
    if (forward > 0.1f)
    {
        factor = std::fabs(forward) / maxDiff;
        if (factor > 1.0f)
            factor = 1.0f;
    }
    limitSpeedTo(bot, forward, speedLimit, factor * addition + minValue, rotationalSpeed);
#endif
    if (transformation.m[9] > 0.0f)
        input->setInput(controls->getDriveThrottleControl(), 1.0f);
    return true;
}

// ELF 0x2CA4B0
bool avoidRight(Bot* bot, float& clearance)
{
    Information* information = informationManager->getInformation(bot->getCurrentEquipment());
    const Mat4& transformation = information->getTransformation();
    const Vec3 firstFacing = information->getFaceing();
    const Vec3 first = {firstFacing.x * 0.7f, firstFacing.y * 0.7f, firstFacing.z * 0.7f};
    const Mat4& firstTransformation = information->getTransformation();
#if DEDICATED && !defined(_MSC_VER)
    const Vec3 right = {aerial_arithmetic::side(first.x, firstTransformation.m[0], true),
                        aerial_arithmetic::side(first.y, firstTransformation.m[1], true),
                        aerial_arithmetic::side(first.z, firstTransformation.m[2], true)};
#else
    const Vec3 right = {0.1f * firstTransformation.m[0] + first.x,
                        0.1f * firstTransformation.m[1] + first.y,
                        0.1f * firstTransformation.m[2] + first.z};
#endif
    const Vec3 secondFacing = information->getFaceing();
    const Vec3 second = {secondFacing.x * 0.7f, secondFacing.y * 0.7f, secondFacing.z * 0.7f};
    const Mat4& secondTransformation = information->getTransformation();
#if DEDICATED && !defined(_MSC_VER)
    const Vec3 left = {aerial_arithmetic::side(second.x, secondTransformation.m[0], false),
                       aerial_arithmetic::side(second.y, secondTransformation.m[1], false),
                       aerial_arithmetic::side(second.z, secondTransformation.m[2], false)};
#else
    const Vec3 left = {second.x - 0.1f * secondTransformation.m[0],
                       second.y - 0.1f * secondTransformation.m[1],
                       second.z - 0.1f * secondTransformation.m[2]};
#endif
    // shipped defect: positive clearances cannot raise either minimum above its initial zero.
    float minimumRight = 0.0f;
    float minimumLeft = 0.0f;
    float sumRight = 0.0f;
    float sumLeft = 0.0f;
    for (int i = 0; i < 12; ++i)
    {
        const float sample = static_cast<float>(i);
#if DEDICATED && !defined(_MSC_VER)
        const Vec3 position = {aerial_arithmetic::sample(right.x, sample, 22, transformation.m[12]),
                               aerial_arithmetic::sample(right.y, sample, 22, transformation.m[13]),
                               aerial_arithmetic::sample(right.z, sample, 22, transformation.m[14])};
        const bf2x87::Real altitude = bf2x87::wide(AerialHeightMap::m_instance->getAltitude(position));
        sumRight = bf2x87::store(bf2x87::wide(sumRight) + altitude);
        if (bf2x87::wide(minimumRight) > altitude)
            minimumRight = bf2x87::store(altitude);
#else
        const Vec3 position = {(right.x * sample) * 22.0f + transformation.m[12],
                               (right.y * sample) * 22.0f + transformation.m[13],
                               (right.z * sample) * 22.0f + transformation.m[14]};
        const float altitude = AerialHeightMap::m_instance->getAltitude(position);
        sumRight += altitude;
        if (minimumRight > altitude)
            minimumRight = altitude;
#endif
    }
    for (int i = 0; i < 12; ++i)
    {
        const float sample = static_cast<float>(i);
#if DEDICATED && !defined(_MSC_VER)
        const Vec3 position = {aerial_arithmetic::sample(left.x, sample, 22, transformation.m[12]),
                               aerial_arithmetic::sample(left.y, sample, 22, transformation.m[13]),
                               aerial_arithmetic::sample(left.z, sample, 22, transformation.m[14])};
        const bf2x87::Real altitude = bf2x87::wide(AerialHeightMap::m_instance->getAltitude(position));
        sumLeft = bf2x87::store(bf2x87::wide(sumLeft) + altitude);
        if (bf2x87::wide(minimumLeft) > altitude)
            minimumLeft = bf2x87::store(altitude);
#else
        const Vec3 position = {(left.x * sample) * 22.0f + transformation.m[12],
                               (left.y * sample) * 22.0f + transformation.m[13],
                               (left.z * sample) * 22.0f + transformation.m[14]};
        const float altitude = AerialHeightMap::m_instance->getAltitude(position);
        sumLeft += altitude;
        if (minimumLeft > altitude)
            minimumLeft = altitude;
#endif
    }
    clearance = sumRight > sumLeft ? minimumRight : minimumLeft;
    return sumRight > sumLeft;
}

// ELF 0x2CA7D0
int HeliControl::aimAtDirection(Bot* bot, const Vec3& direction, float, float clearance,
                               const Vec3& acceleration, float feedForward)
{
    static float minDot = -0.6f;
    static float maxDot = 0.35f;
    static float maxAngleSpeed = 0.2f;
    Information* information = informationManager->getInformation(bot->getCurrentEquipment());
    io::PlayerInput* input = bot->getInput();
    if (!information)
        return 0;
    IPIMobile* mobile = information->getMobile();
    const Mat4& transformation = information->getTransformation();
    Mat4 inverse = Mat4::getIdentity();
    inverse.setInverse(transformation);
#if DEDICATED && !defined(_MSC_VER)
    const Vec3 rotationalSpeed = tick_arithmetic::transform(mobile->getRotationalSpeed(),inverse.m); // ELF 002CA8CD..002CA93C
#else
    const Vec3 rotationalSpeed = rotateHeliVector(inverse, mobile->getRotationalSpeed());
#endif
    float ground;
    if (!avoidCrash(bot, rotationalSpeed, ground))
    {
#if DEDICATED && !defined(_MSC_VER)
        gotoHeight(bot,bf2x87::store(bf2x87::wide(ground)+bf2x87::wide(10)),rotationalSpeed); // ELF 002CA9CA
#else
        gotoHeight(bot, ground + 10.0f, rotationalSpeed);
#endif
        if (!(direction.y > minDot) || !(maxDot > direction.y))
        {
            Vec3 forward = {transformation.m[8], 0.0f, transformation.m[10]};
#if DEDICATED && !defined(_MSC_VER)
            tick_arithmetic::normal3(forward); // ELF 002CAA13..002CAB60; sqrtf fallback 002CAB5B
            const Vec3 position = {transformation.m[12],transformation.m[13],transformation.m[14]};
            const Vec3 target = tick_arithmetic::traceTarget(position,forward,150,false); // ELF 002CAAB9..002CAB13
#else
            vehiclecontrol::normalizeVec3(forward);
            const Vec3 target = {forward.x * 150.0f + transformation.m[12],
                                 forward.y * 150.0f + transformation.m[13],
                                 forward.z * 150.0f + transformation.m[14]};
#endif
            moveToPoint(bot, target, clearance, acceleration);
        }
        else
        {
            const float turn = turnTowardsDirection(bot, direction, rotationalSpeed);
            if (turn < 10.0f && std::fabs(rotationalSpeed.y) < 0.1f)
                keepPitchAt(bot, direction.y, 1.0f, maxAngleSpeed, rotationalSpeed, feedForward);
        }
    }
    else
    {
        IPIControlInfo* controls = information->getControlInfo();
        if (transformation.m[9] > -0.15f && mobile->getSpeedMagnitude() > 2.0f)
            input->setInput(controls->getDriveThrottleControl(), 1.0f);
    }
    return 1;
}

// ELF 0x2CAC20
float HeliControl::turnTowardsDirection(Bot* bot, const Vec3& direction, const Vec3& rotationalSpeed)
{
    static bool dontTurn = false;
    static float maxAngleVelocity = 1.0f;
    static float maxAngleVelocityDiff = 0.1f;
    static float maxInput = 1.0f;
    Information* information = informationManager->getInformation(bot->getCurrentEquipment());
    IPIControlInfo* controls = information->getControlInfo();
    io::PlayerInput* input = bot->getInput();
    if (dontTurn)
        return 0.0f;
    const Mat4& transformation = information->getTransformation();
    float z, x, yaw;
    getRotationZXY(transformation, z, x, yaw);
    if (yaw < 0.0f)
        yaw += 360.0f;
    Mat4 look = Mat4::getIdentity();
    const Vec3 up = {0.0f, 1.0f, 0.0f};
    const Vec3 target = {direction.x + transformation.m[12], direction.y + transformation.m[13],
                         direction.z + transformation.m[14]};
    const Vec3& position = *reinterpret_cast<const Vec3*>(&transformation.m[12]);
    calcLookAtMatrix(look, position, target, up);
    float targetZ, targetX, targetYaw;
    getRotationZXY(look, targetZ, targetX, targetYaw);
#if DEDICATED && !defined(_MSC_VER)
    float difference;
    const float value = decision_arithmetic::yawControl(targetYaw, yaw, rotationalSpeed.y,
        maxAngleVelocity, maxAngleVelocityDiff, difference);
    const io::PlayerInputMap turnControl = controls->getDriveTurnControl();
    input->setInput(turnControl, bf2x87::store(decision_arithmetic::wide(value) *
                                                  decision_arithmetic::wide(maxInput)));
    return std::fabs(difference);
#else
    if (targetYaw < 0.0f)
        targetYaw += 360.0f;
    float difference = targetYaw - yaw;
    if (difference < -180.0f)
        difference += 360.0f;
    else if (difference > 180.0f)
        difference -= 360.0f;
    const float wantedSpeed = -clampHeliInput(difference / 30.0f, -1.0f, 1.0f) * maxAngleVelocity;
    const float value = clampHeliInput((wantedSpeed - rotationalSpeed.y) / maxAngleVelocityDiff,
                                      -1.0f, 1.0f);
    const io::PlayerInputMap turnControl = controls->getDriveTurnControl();
    input->setInput(turnControl, value * maxInput);
    return std::fabs(difference);
#endif
}

// ELF 0x2CAF00 (Ghidra). Moving releases inputs 0, 2, 1 and 3; look 4 and 5; trigger 8, 31,
// 23..28, 14..16, 38, 37, 10, 32 and 47. Returns 1.
int HeliControl::resetControls(Bot* bot, bool move, bool look, bool trigger)
{
    io::PlayerInput* const input = bot->getInput();
    if (move)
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
        input->setInput(static_cast<io::PlayerInputMap>(23), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(24), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(25), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(26), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(27), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(28), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(14), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(15), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(16), 0.0f);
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
