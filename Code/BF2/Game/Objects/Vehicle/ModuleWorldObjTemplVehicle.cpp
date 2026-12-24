// Vehicle template console bindings for drivetrain, rotation and suspension properties.
// [CHOSEN, not recovered] Macros replace generated property classes while preserving their public behavior.
#include "../../../Core/ConsoleObjectMacro.h"
#include "../../../Core/ConsoleVectorCopy.h"
#include "../../../Core/ContentError.h"                // [CHOSEN, not recovered] refused engine power values
#include "../../../Core/StringUtil.h"
#include "../../../Scene/Object/ObjectTemplateUtil.h"     // world::getActiveTemplate
#include "../EngineTemplate.h"
#include "../TemplateLeaves.h"                        // SpringTemplate - the suspension pair
#include "../RotationalBundleLeaves.h"                // WingTemplate
#include "../LandingGearTemplate.h"
#include "../ForceObjectTemplate.h"
#include "../../../IO/Input/Input.h"                  // io::PlayerInputMap stream conversion
#include "../../../Core/Ids.h"                            // CID_EngineTemplate

namespace dice {
namespace hfe {
namespace world {

// ELF 0x0877AFC0: only red (4), green (5), and blue (6) have text forms.
std::ostream& operator<<(std::ostream& stream, heatBarType value)
{
    switch (static_cast<int>(value))
    {
    case 4: stream << "R"; break;
    case 5: stream << "G"; break;
    case 6: stream << "B"; break;
    }
    return stream;
}

// ELF 0x0877B020; BF2.exe parser 0x005770CF. Preserve the nonzero
// compareIgnoreCase tests: R/r selects 5, all other tokens select 4. The blue arm is unreachable.
std::istream& operator>>(std::istream& stream, heatBarType& value)
{
    std::string token;
    stream >> token;
    if (compareIgnoreCase(token.c_str(), "R") || token == "0" || token == "4")
        value = static_cast<heatBarType>(4);
    else if (compareIgnoreCase(token.c_str(), "G") || token == "1" || token == "5")
        value = static_cast<heatBarType>(5);
    else if (compareIgnoreCase(token.c_str(), "B") || token == "2" || token == "6")
        value = static_cast<heatBarType>(6);
    else
        value = static_cast<heatBarType>(4);
    return stream;
}
} // namespace world

// ELF ConsoleClass69::setArgFromString 0x087892A0: even a failed token extraction writes red.
template<> struct ConsoleArgumentSlot<world::heatBarType, true>
{
    explicit ConsoleArgumentSlot(world::heatBarType& value) : stored(value) {}
    world::heatBarType& target() { return stored; }
    void commit(bool) {}
    world::heatBarType& stored;
};

namespace world {

// Zero-layout bridge for engine properties whose original generated executors read and write the
// template fields directly rather than calling public accessor slots.
struct VehicleTemplateConsoleAccess
{
    static float getHeatIncrement() { return engine()->m_heatIncrement; }
    static void setHeatIncrement(float value) { engine()->m_heatIncrement = value; }
    static float getCoolingFactor() { return engine()->m_coolingFactor; }
    static void setCoolingFactor(float value) { engine()->m_coolingFactor = value; }
    static bool getInverseHeatBar() { return engine()->m_inverseHeatBar; }
    static void setInverseHeatBar(bool value) { engine()->m_inverseHeatBar = value; }
    static void setHeatBarType(heatBarType value) { engine()->m_heatBarType = value; }
    static EngineTemplate* engine()
    {
        return static_cast<EngineTemplate*>(getActiveTemplate(CID_EngineTemplate));
    }
    static float getTrackTurnLowAmplitude() { return engine()->m_trackTurnLowAmplitude; }
    static void setTrackTurnLowAmplitude(float value) { engine()->m_trackTurnLowAmplitude = value; }
    static float getTrackTurnLowOffset() { return engine()->m_trackTurnLowOffset; }
    static void setTrackTurnLowOffset(float value) { engine()->m_trackTurnLowOffset = value; }
    static float getTrackTurnHighAmplitude() { return engine()->m_trackTurnHighAmplitude; }
    static void setTrackTurnHighAmplitude(float value) { engine()->m_trackTurnHighAmplitude = value; }
    static float getTrackTurnHighOffset() { return engine()->m_trackTurnHighOffset; }
    static void setTrackTurnHighOffset(float value) { engine()->m_trackTurnHighOffset = value; }
    static float getSprintGear1Dampen() { return engine()->m_sprintGear1Dampen; }
    static void setSprintGear1Dampen(float value) { engine()->m_sprintGear1Dampen = value; }
    static float getSprintGear2Dampen() { return engine()->m_sprintGear2Dampen; }
    static void setSprintGear2Dampen(float value) { engine()->m_sprintGear2Dampen = value; }
    static float getSprintGear3Dampen() { return engine()->m_sprintGear3Dampen; }
    static void setSprintGear3Dampen(float value) { engine()->m_sprintGear3Dampen = value; }
    static float getSprintGear4Dampen() { return engine()->m_sprintGear4Dampen; }
    static void setSprintGear4Dampen(float value) { engine()->m_sprintGear4Dampen = value; }
    static float getSprintGear5Dampen() { return engine()->m_sprintGear5Dampen; }
    static void setSprintGear5Dampen(float value) { engine()->m_sprintGear5Dampen = value; }
    static float getDampenSprintRotationalForceInAirMod() { return engine()->m_dampenSprintRotationalForceInAirMod; }
    static void setDampenSprintRotationalForceInAirMod(float value) { engine()->m_dampenSprintRotationalForceInAirMod = value; }
    static bool getAlwaysPlaySound() { return EngineTemplate::m_alwaysPlaySound; }
    static void setAlwaysPlaySound(bool value) { EngineTemplate::m_alwaysPlaySound = value; }
    static Vec3 getRotationalForce()
    {
        ForceObjectTemplate* const value = activeForce();
#if !DEDICATED
        return value->getRotationalForce();
#else
        return Vec3{value->rotationalForce[0], value->rotationalForce[1], value->rotationalForce[2]};
#endif
    }
    static void setRotationalForce(Vec3 value)
    {
#if !DEDICATED
        const Vec3 copied = copyConsoleVector(value);
        activeForce()->setRotationalForce(copied);
#else
        ForceObjectTemplate* const object = activeForce();
        object->rotationalForce[0] = value.x;
        object->rotationalForce[1] = value.y;
        object->rotationalForce[2] = value.z;
#endif
    }
    static bool getIsCounterForce() { return activeForce()->isCounterForce; }
    static void setIsCounterForce(bool value) { activeForce()->isCounterForce = value; }
    // newCar2: ELF ConsoleClass112..133 (122/128 are unused), +0x620..0x66C;
    // PE executors 0x521A30..0x523BB0, +0x6D0..0x71C. Direct stores,
    // no clamps; useClutchedTorque is the one bool among nineteen floats.
    static float getNewCarMinRpm(EngineTemplate* value) { return value->m_newCar2MinRpm; }
    static void setNewCarMinRpm(float v) { static_cast<EngineTemplate*>(getActiveTemplate(CID_EngineTemplate))->m_newCar2MinRpm = v; }
    static float getNewCarMaxRpm(EngineTemplate* value) { return value->m_newCar2MaxRpm; }
    static void setNewCarMaxRpm(float v) { static_cast<EngineTemplate*>(getActiveTemplate(CID_EngineTemplate))->m_newCar2MaxRpm = v; }
    static bool getNewCarUseClutchedTorque(EngineTemplate* value) { return value->m_newCar2UseClutchedTorque; }
    static void setNewCarUseClutchedTorque(bool v) { static_cast<EngineTemplate*>(getActiveTemplate(CID_EngineTemplate))->m_newCar2UseClutchedTorque = v; }
    static float getNewCarWheelInertia(EngineTemplate* value) { return value->m_newCar2WheelInertia; }
    static void setNewCarWheelInertia(float v) { static_cast<EngineTemplate*>(getActiveTemplate(CID_EngineTemplate))->m_newCar2WheelInertia = v; }
    static float getNewCarEngineFeedbackMod(EngineTemplate* value) { return value->m_newCar2EngineFeedbackMod; }
    static void setNewCarEngineFeedbackMod(float v) { static_cast<EngineTemplate*>(getActiveTemplate(CID_EngineTemplate))->m_newCar2EngineFeedbackMod = v; }
    static float getNewCarBrakeTorque(EngineTemplate* value) { return value->m_newCar2BrakeTorque; }
    static void setNewCarBrakeTorque(float v) { static_cast<EngineTemplate*>(getActiveTemplate(CID_EngineTemplate))->m_newCar2BrakeTorque = v; }
    static float getNewCarEngineBrakeTorque(EngineTemplate* value) { return value->m_newCar2EngineBrakeTorque; }
    static void setNewCarEngineBrakeTorque(float v) { static_cast<EngineTemplate*>(getActiveTemplate(CID_EngineTemplate))->m_newCar2EngineBrakeTorque = v; }
    static float getNewCarFrictionTorque(EngineTemplate* value) { return value->m_newCar2FrictionTorque; }
    static void setNewCarFrictionTorque(float v) { static_cast<EngineTemplate*>(getActiveTemplate(CID_EngineTemplate))->m_newCar2FrictionTorque = v; }
    static float getNewCarFrictionMod(EngineTemplate* value) { return value->m_newCar2FrictionMod; }
    static void setNewCarFrictionMod(float v) { static_cast<EngineTemplate*>(getActiveTemplate(CID_EngineTemplate))->m_newCar2FrictionMod = v; }
    static float getNewCarSlopeTorqueMod(EngineTemplate* value) { return value->m_newCar2SlopeTorqueMod; }
    static void setNewCarSlopeTorqueMod(float v) { static_cast<EngineTemplate*>(getActiveTemplate(CID_EngineTemplate))->m_newCar2SlopeTorqueMod = v; }
    static float getNewCarWheelLongFrictionMod(EngineTemplate* value) { return value->m_newCar2WheelLongFrictionMod; }
    static void setNewCarWheelLongFrictionMod(float v) { static_cast<EngineTemplate*>(getActiveTemplate(CID_EngineTemplate))->m_newCar2WheelLongFrictionMod = v; }
    static float getNewCarWheelLongDriveFrictionMod(EngineTemplate* value) { return value->m_newCar2WheelLongDriveFrictionMod; }
    static void setNewCarWheelLongDriveFrictionMod(float v) { static_cast<EngineTemplate*>(getActiveTemplate(CID_EngineTemplate))->m_newCar2WheelLongDriveFrictionMod = v; }
    static float getNewCarWheelLongPeakAt(EngineTemplate* value) { return value->m_newCar2WheelLongPeakAt; }
    static void setNewCarWheelLongPeakAt(float v) { static_cast<EngineTemplate*>(getActiveTemplate(CID_EngineTemplate))->m_newCar2WheelLongPeakAt = v; }
    static float getNewCarWheelLongMinDynamicFriction(EngineTemplate* value) { return value->m_newCar2WheelLongMinDynamicFriction; }
    static void setNewCarWheelLongMinDynamicFriction(float v) { static_cast<EngineTemplate*>(getActiveTemplate(CID_EngineTemplate))->m_newCar2WheelLongMinDynamicFriction = v; }
    static float getNewCarWheelLongScale(EngineTemplate* value) { return value->m_newCar2WheelLongScale; }
    static void setNewCarWheelLongScale(float v) { static_cast<EngineTemplate*>(getActiveTemplate(CID_EngineTemplate))->m_newCar2WheelLongScale = v; }
    static float getNewCarWheelLatFrictionMod(EngineTemplate* value) { return value->m_newCar2WheelLatFrictionMod; }
    static void setNewCarWheelLatFrictionMod(float v) { static_cast<EngineTemplate*>(getActiveTemplate(CID_EngineTemplate))->m_newCar2WheelLatFrictionMod = v; }
    static float getNewCarWheelLatDriveFrictionMod(EngineTemplate* value) { return value->m_newCar2WheelLatDriveFrictionMod; }
    static void setNewCarWheelLatDriveFrictionMod(float v) { static_cast<EngineTemplate*>(getActiveTemplate(CID_EngineTemplate))->m_newCar2WheelLatDriveFrictionMod = v; }
    static float getNewCarWheelLatPeakAt(EngineTemplate* value) { return value->m_newCar2WheelLatPeakAt; }
    static void setNewCarWheelLatPeakAt(float v) { static_cast<EngineTemplate*>(getActiveTemplate(CID_EngineTemplate))->m_newCar2WheelLatPeakAt = v; }
    static float getNewCarWheelLatMinDynamicFriction(EngineTemplate* value) { return value->m_newCar2WheelLatMinDynamicFriction; }
    static void setNewCarWheelLatMinDynamicFriction(float v) { static_cast<EngineTemplate*>(getActiveTemplate(CID_EngineTemplate))->m_newCar2WheelLatMinDynamicFriction = v; }
    static float getNewCarWheelLatScale(EngineTemplate* value) { return value->m_newCar2WheelLatScale; }
    static void setNewCarWheelLatScale(float v) { static_cast<EngineTemplate*>(getActiveTemplate(CID_EngineTemplate))->m_newCar2WheelLatScale = v; }
    // The engine-audio block: EngineSoundTemplate at +0x670 (PE +0x720), see its bindings below.
    static bool getNewStyleAudio(EngineTemplate* value) { return value->m_engineSound.m_byte00 != 0; }
    static void setNewStyleAudio(EngineTemplate* value, bool v) { value->m_engineSound.m_byte00 = v; }
    static bool getTransformationRelativeRoot(EngineTemplate* value) { return value->m_engineSound.m_byte01 != 0; }
    static void setTransformationRelativeRoot(EngineTemplate* value, bool v) { value->m_engineSound.m_byte01 = v; }
#if !DEDICATED
    static FlybySettings& getFlyby(EngineTemplate* value) { return value->m_engineSound.flyby; }
#endif
    static void resetAudio(EngineTemplate* value) { value->m_engineSound.reset(); }
    // Stock supply_parachute authors these ForceObject settings. The generated executors are
    // direct float/byte reads and writes (ELF ConsoleClass205/207/208/209; PE 0x528150..0x528820).
    static ForceObjectTemplate* activeForce()
    {
        return static_cast<ForceObjectTemplate*>(getActiveTemplate(CID_ForceObjectTemplate));
    }
    static float getConstantForce() { return activeForce()->constantForce; }
    static void setConstantForce(float value) { activeForce()->constantForce = value; }
    static io::PlayerInputMap getForceInput() { return static_cast<io::PlayerInputMap>(activeForce()->input); }
    static void setForceInput(io::PlayerInputMap value) { activeForce()->input = value; }
    static float getForce() { return activeForce()->force; }
    static void setForce(float value) { activeForce()->force = value; }
    static bool getUseAbsoluteDirection() { return activeForce()->useAbsoluteDirection; }
    static void setUseAbsoluteDirection(bool value) { activeForce()->useAbsoluteDirection = value; }
    static bool getOnlyWhenOccupied() { return activeForce()->onlyWhenOccupied; }
    static void setOnlyWhenOccupied(bool value) { activeForce()->onlyWhenOccupied = value; }
    static float getForceStartDelay() { return activeForce()->startDelay; }
    static void setForceStartDelay(float value) { activeForce()->startDelay = value; }

    // Aircraft console properties.
    static float get_noPropellerEffectAtSpeed(EngineTemplate* value) { return value->m_noPropellerEffectAtSpeed; }
    static void set_noPropellerEffectAtSpeed(float input)
    {
        static_cast<EngineTemplate*>(getActiveTemplate(CID_EngineTemplate))->m_noPropellerEffectAtSpeed = input;
    }
    static float get_attackSpeed(EngineTemplate* value) { return value->m_attackSpeed; }
    static void set_attackSpeed(float input)
    {
        static_cast<EngineTemplate*>(getActiveTemplate(CID_EngineTemplate))->m_attackSpeed = input;
    }
    static float get_horizontalDampAngle(EngineTemplate* value) { return value->m_horizontalDampAngle; }
    static void set_horizontalDampAngle(float input)
    {
        static_cast<EngineTemplate*>(getActiveTemplate(CID_EngineTemplate))->m_horizontalDampAngle = input;
    }
    static float get_horizontalDampAngleFactor(EngineTemplate* value) { return value->m_horizontalDampAngleFactor; }
    static void set_horizontalDampAngleFactor(float input)
    {
        static_cast<EngineTemplate*>(getActiveTemplate(CID_EngineTemplate))->m_horizontalDampAngleFactor = input;
    }
    static bool get_constantRpm(EngineTemplate* value) { return value->m_constantRpm; }
    static void set_constantRpm(bool input)
    {
        static_cast<EngineTemplate*>(getActiveTemplate(CID_EngineTemplate))->m_constantRpm = input;
    }
    static float get_spinWhenNoEngineInAir(EngineTemplate* value) { return value->m_spinWhenNoEngineInAir; }
    static void set_spinWhenNoEngineInAir(float input)
    {
        static_cast<EngineTemplate*>(getActiveTemplate(CID_EngineTemplate))->m_spinWhenNoEngineInAir = input;
    }
    static float get_dampHorizontalVel(EngineTemplate* value) { return value->m_dampHorizontalVel; }
    static void set_dampHorizontalVel(float input)
    {
        static_cast<EngineTemplate*>(getActiveTemplate(CID_EngineTemplate))->m_dampHorizontalVel = input;
    }
    static float get_dampHorizontalVelFactor(EngineTemplate* value) { return value->m_dampHorizontalVelFactor; }
    static void set_dampHorizontalVelFactor(float input)
    {
        static_cast<EngineTemplate*>(getActiveTemplate(CID_EngineTemplate))->m_dampHorizontalVelFactor = input;
    }
    static bool get_decreaseAngleToZero(EngineTemplate* value) { return value->m_decreaseAngleToZero; }
    static void set_decreaseAngleToZero(bool input)
    {
        static_cast<EngineTemplate*>(getActiveTemplate(CID_EngineTemplate))->m_decreaseAngleToZero = input;
    }
    static float get_decreaseAngleToZeroVerticalVel(EngineTemplate* value) { return value->m_decreaseAngleToZeroVerticalVel; }
    static void set_decreaseAngleToZeroVerticalVel(float input)
    {
        static_cast<EngineTemplate*>(getActiveTemplate(CID_EngineTemplate))->m_decreaseAngleToZeroVerticalVel = input;
    }
    static float get_decreaseAngleToZeroSpeed(EngineTemplate* value) { return value->m_decreaseAngleToZeroSpeed; }
    static void set_decreaseAngleToZeroSpeed(float input)
    {
        static_cast<EngineTemplate*>(getActiveTemplate(CID_EngineTemplate))->m_decreaseAngleToZeroSpeed = input;
    }
    static float get_airFlowAffect(EngineTemplate* value) { return value->m_airFlowAffect; }
    static void set_airFlowAffect(float input)
    {
        static_cast<EngineTemplate*>(getActiveTemplate(CID_EngineTemplate))->m_airFlowAffect = input;
    }
    static float get_noEffectAtPerpSpeed(EngineTemplate* value) { return value->m_noEffectAtPerpSpeed; }
    static void set_noEffectAtPerpSpeed(float input)
    {
        static_cast<EngineTemplate*>(getActiveTemplate(CID_EngineTemplate))->m_noEffectAtPerpSpeed = input;
    }
    static io::PlayerInputMap getRemoteEngineInput(EngineTemplate* value)
    {
        return value->m_remoteEngineInput;
    }
    static void setRemoteEngineInput(EngineTemplate* value, io::PlayerInputMap input)
    {
        value->m_remoteEngineInput = input;
    }
    static bool getCanReverse(EngineTemplate* value)
    {
        return value->m_canReverse;
    }
    static void setCanReverse(EngineTemplate* value, bool canReverse)
    {
        value->m_canReverse = canReverse;
    }
    static float getGearUp(EngineTemplate* value) { return value->m_gearUp; }
    static void setGearUp(EngineTemplate* value, float gearUp) { value->m_gearUp = gearUp; }
    static float getGearDown(EngineTemplate* value) { return value->m_gearDown; }
    static void setGearDown(EngineTemplate* value, float gearDown) { value->m_gearDown = gearDown; }
    static float getGearChangeTime(EngineTemplate* value) { return value->m_gearChangeTime; }
    static void setGearChangeTime(EngineTemplate* value, float gearChangeTime)
    {
        if (gearChangeTime >= 100.0f)
            gearChangeTime = 100.0f;
        if (gearChangeTime < 0.1f)
            gearChangeTime = 0.1f;
        value->m_gearChangeTime = gearChangeTime;
    }
    static float getTrackTurnAcceleration(EngineTemplate* value)
    {
        return value->m_trackTurnAcceleration;
    }
    static void setTrackTurnAcceleration(EngineTemplate* value, float acceleration)
    {
        value->m_trackTurnAcceleration = acceleration;
    }
    static float getTrackTurnSpeed(EngineTemplate* value) { return value->m_trackTurnSpeed; }
    static void setTrackTurnSpeed(EngineTemplate* value, float speed)
    {
        value->m_trackTurnSpeed = speed;
    }
};

namespace {

// Stands in for the original's file-scope list (ELF 0x8B11904 - the vehicle module's own).
const char* const kObjTemplVehicleConsoleTag = "world.objTemplVehicle";

// The active-template gate every engine binding shares: the active template, but only if it IS-A
// EngineTemplate (queryImplementation's chain answers for the exact class here - EngineTemplate
// has no template subclasses in the shipped hierarchy).
EngineTemplate* activeEngine()
{
    return static_cast<EngineTemplate*>(getActiveTemplate(CID_EngineTemplate));
}

float objTemplGetGearUp()
{
    return VehicleTemplateConsoleAccess::getGearUp(activeEngine());
}
void objTemplSetGearUp(float value)
{
    VehicleTemplateConsoleAccess::setGearUp(activeEngine(), value);
}
float objTemplGetGearDown()
{
    return VehicleTemplateConsoleAccess::getGearDown(activeEngine());
}
void objTemplSetGearDown(float value)
{
    VehicleTemplateConsoleAccess::setGearDown(activeEngine(), value);
}
// [CHOSEN, not recovered] Ryan1490/OpenBF2#4. Refused values keep the previous one.
void setEnginePowerSeconds(float& field, const char* name, float value)
{
    if (value >= 0.0f && value <= 60.0f)
        field = value;
    else
        reportContentError("Game/Objects/Vehicle/ModuleWorldObjTemplVehicle.cpp", __LINE__, std::string("ObjectTemplate.")
            + name + " ignored for " + activeEngine()->getName() + ": needs 0 to 60 seconds");
}
void objTemplSetEnginePowerDelay(float value)
{
    setEnginePowerSeconds(activeEngine()->m_powerDelay, "enginePowerDelay", value);
}
void objTemplSetEnginePowerRampUp(float value)
{
    setEnginePowerSeconds(activeEngine()->m_powerRampUp, "enginePowerRampUp", value);
}
float objTemplGetGearChangeTime()
{
    return VehicleTemplateConsoleAccess::getGearChangeTime(activeEngine());
}
void objTemplSetGearChangeTime(float value)
{
    VehicleTemplateConsoleAccess::setGearChangeTime(activeEngine(), value);
}
// The numberOfGears SET arm clamps to 1..5 before the store: ELF ConsoleClass60 executor
// 0x8785FD0 (a count below 1 stores 1, above 5 stores 5); BF2.exe 0x577634 and dedicated
// PE 0x51CA40 make the same two comparisons before writing the field (PE +0x478).
void objTemplSetNumberOfGears(int value)
{
    int gears = 1;
    if (value > 0)
        gears = value > 5 ? 5 : value;
    activeEngine()->m_numberOfGears = gears;
}

// ELF 0x087854E0, client PE 0x005773E4, dedicated PE 0x0051C6A0: the console
// executor enforces a minimum independently of EngineTemplate's plain setter. NaN is retained.
void objTemplSetTorque(float value)
{
    EngineTemplate* receiver = activeEngine();
    receiver->m_torque = value < 0.1f ? 0.1f : value;
}
float objTemplGetTrackTurnAcceleration()
{
    return VehicleTemplateConsoleAccess::getTrackTurnAcceleration(activeEngine());
}
void objTemplSetTrackTurnAcceleration(float value)
{
    VehicleTemplateConsoleAccess::setTrackTurnAcceleration(activeEngine(), value);
}
float objTemplGetTrackTurnSpeed()
{
    return VehicleTemplateConsoleAccess::getTrackTurnSpeed(activeEngine());
}
void objTemplSetTrackTurnSpeed(float value)
{
    VehicleTemplateConsoleAccess::setTrackTurnSpeed(activeEngine(), value);
}

// The same gate for the suspension pair below - SpringTemplate has no template subclasses either.
SpringTemplate* activeSpring()
{
    return static_cast<SpringTemplate*>(getActiveTemplate(CID_SpringTemplate));
}
void setPositionalFixation(Vec3 value) { activeSpring()->m_positionalFixation = value; }
void setAxisFixation(Vec3 value) { activeSpring()->m_axisFixation = value; }

WingTemplate* activeWing()
{
    return static_cast<WingTemplate*>(getActiveTemplate(CID_WingTemplate));
}
std::string listWingTemplates() { return activeWing()->listTemplates(); }
void setWingPositionOffset(Vec3 value)
{
#if !DEDICATED
    const Vec3 copied = copyConsoleValueVector(value); // BF2.exe 0x57DFD1..0x57DFF2
    activeWing()->setPositionOffset(copied);
#else
    activeWing()->m_positionOffset = value;
#endif
}

LandingGearTemplate* activeLandingGear()
{
    return static_cast<LandingGearTemplate*>(getActiveTemplate(CID_LandingGearTemplate));
}

// The Rotor rows' gate (ConsoleClass171..176 isObjectActive: getActiveTemplate(CID_RotorTemplate)).
RotorTemplate* activeRotor()
{
    return static_cast<RotorTemplate*>(getActiveTemplate(CID_RotorTemplate));
}

// ConsoleClass172 `tolerance` (ELF exec 0x87A3360) - NOT a plain field row: the SET stores half
// the argument (`fmul 0.5`) and the GET hands back twice the field (`fadd st, st`), so the
// template keeps the half-width of the hysteresis band that Rotor::handleVisualUpdate uses.
float getRotorTolerance()
{
    const float half = activeRotor()->m_tolerance;
    return half + half;
}
void setRotorTolerance(float value)
{
    activeRotor()->m_tolerance = value * 0.5f;
}

} // namespace

// Establish this translation unit's ObjectTemplate physics-property defaults before registering bindings.
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 1) // fullAccess, COCPhysics


// BF2.exe 0x57819D/0x5781EF, dedicated PE 0x51DC20/0x51DCB0: the shipped
// command advertises int but only selects the engine template and publishes no result.
namespace {
class ConsoleClassEngineGetHeatBarType : public ConsoleObjectBaseImpl
{
public:
    ConsoleClassEngineGetHeatBarType()
    {
        m_objectName = consoleDefaultName();
        m_access = consoleDefaultAccess();
        m_category = consoleDefaultCategory();
        m_functionName = "getHeatBarType";
        m_type = 0;
        m_minNoArgs = 0;
        m_maxNoArgs = 0;
        m_returnType = "int";
        m_hasReturnValue = false;
        m_isDynamic = false;
        consoleBindingList(kObjTemplVehicleConsoleTag).push_back(this);
    }
    bool isObjectActive() const { return activeEngine() != 0; }
    void executeObjectMethod()
    {
        if (m_argCount != 0) return;
        m_hasReturnValue = false;
        (void)activeEngine();
    }
    std::string getReturnValueAsString() const { return std::string(); }
    void setArgFromString(int, const std::string&) {}
    BF2_CC_COMMON_HOOKS
};
}


// ELF 0x08793170 / 0x08793340: integer extraction and direct enum storage, not the
// PlayerInputMap token reader used by other input bindings.
namespace {
// ELF 0x08793388: integer read from the active engine's remote-input field.
int objTemplGetRemoteEngineInput()
{
    return VehicleTemplateConsoleAccess::getRemoteEngineInput(activeEngine());
}
// ELF 0x08793365: integer write to the same enum field without token conversion.
void objTemplSetRemoteEngineInput(int input)
{
    VehicleTemplateConsoleAccess::setRemoteEngineInput(activeEngine(), static_cast<io::PlayerInputMap>(input));
}
bool objTemplGetAccumulate()
{
    return activeEngine()->getAccumulate() != 0.0f;
}
void objTemplSetAccumulate(bool accumulate)
{
    activeEngine()->setAccumulate(static_cast<float>(accumulate));
}
bool objTemplGetCanReverse()
{
    return VehicleTemplateConsoleAccess::getCanReverse(activeEngine());
}
void objTemplSetCanReverse(bool canReverse)
{
    VehicleTemplateConsoleAccess::setCanReverse(activeEngine(), canReverse);
}
} // namespace


// The engine-audio block follows trackTurnSpeed in the retail table: two Boolean properties and
// a command on the EngineSoundTemplate at EngineTemplate +0x670 (PE +0x720). Their executors
// (PE 0x579EFB, 0x57A00D) read or store the byte directly, and the command's (PE 0x57A0B7) calls
// EngineSoundTemplate::reset (PE 0x7E2010). The ELF carries the same three names. Stock jeeps,
// APCs and trucks author `ObjectTemplate.audio.newStyleAudio 1`; without it EngineSound never
// leaves its old-style RPM path, so gear-shift ("Load") sounds and the sway effect never play.
namespace {
bool objTemplGetNewStyleAudio()
{
    return VehicleTemplateConsoleAccess::getNewStyleAudio(activeEngine());
}
void objTemplSetNewStyleAudio(bool v)
{
    VehicleTemplateConsoleAccess::setNewStyleAudio(activeEngine(), v);
}
bool objTemplGetTransformationRelativeRoot()
{
    return VehicleTemplateConsoleAccess::getTransformationRelativeRoot(activeEngine());
}
void objTemplSetTransformationRelativeRoot(bool v)
{
    VehicleTemplateConsoleAccess::setTransformationRelativeRoot(activeEngine(), v);
}
void objTemplAudioReset()
{
    VehicleTemplateConsoleAccess::resetAudio(activeEngine());
}
// [CHOSEN, not recovered] docs/retail-fixes.md: Sounds timed on an approach. Giving flybyPeak adds the
// engine's Flyby sound, S_<engine>_Flyby. A dedicated server accepts and ignores the settings.
#if !DEDICATED
FlybySettings& activeFlyby() { return VehicleTemplateConsoleAccess::getFlyby(activeEngine()); }
#else
struct FlybySettings { float peak, radius, minSpeed, cooldown; };
FlybySettings& activeFlyby() { static FlybySettings ignored; return ignored; }
#endif
void setFlybyPeak(float seconds)
{
    activeFlyby().peak = seconds;
#if !DEDICATED
    if (seconds > 0.0f)
        addTimedSoundTemplate(activeEngine(), "Flyby", 60.0f, 200.0f);
#endif
}
void setFlybyRadius(float metres)     { activeFlyby().radius = metres; }
void setFlybyMinSpeed(float speed)    { activeFlyby().minSpeed = speed; }
void setFlybyCooldown(float seconds)  { activeFlyby().cooldown = seconds; }
} // namespace


// Wing ConsoleClass191..198, in retail declaration order. setRegulateToLift also
// enables the regulator; setWingToRegulatorRatio does not. The Vec3 remains three
// signed floats, using the shared slash-delimited stream conversion.

namespace {
std::string objTemplWingListTemplates()
{
    return activeWing()->listTemplates();
}
}


// FloatingBundle ConsoleClass148..151: direct float stores, with no range clamp or side effect.

// The stock RIB and amphibious hulls author the lift endpoints through the set-prefix aliases.
static FloatingBundleTemplate* activeFloater()
{
    return static_cast<FloatingBundleTemplate*>(getActiveTemplate(CID_FloatingBundleTemplate));
}


// ELF ConsoleClass213, executor 0x087AB050: always active, nondynamic static bool property.
BF2_CONSOLE_OBJECT("Sound", 2, 0)


// ELF 0x0877BB54: the TU's last defaults survive into subsequent initializers.
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 17)

// Handed to the console registry by GameLogicObjTemplVehicleModule::init, the way the original
// registers 0x8B11904.
ConsoleObjectList& objTemplVehicleConsoleObjects()
{
    return consoleBindingList(kObjTemplVehicleConsoleTag);
}

} // namespace world
} // namespace hfe
} // namespace dice

// Registration order follows the original ELF list instances.
namespace dice { namespace hfe { namespace world {
BF2_CONSOLE_OBJECT("objectTemplate", 2, 1)
// Engine-type constants must be registered before integer property parsing.
BF2_CONSOLE_PROPERTY(engineType, int, activeEngine(), setEngineType, getEngineType, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(torque, float, activeEngine() != 0, activeEngine()->m_torque,
                       objTemplSetTorque, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_FIELD(differential,  float, activeEngine(), m_differential,  kObjTemplVehicleConsoleTag)
// The gear block - the three named dwords of the six-dword gap between the two
// OverTimeDistributions (EngineTemplate.h +0x3C8/+0x3CC/+0x3D0, names proven by the engine
// objects that consume them: getGearRatio walks curveB over g / numberOfGears, getCurrentRatio =
// 3.5 * differential / gearRatio, getTorque = curveA(x) * torque). differential and torque are
// plain engine setters, but their console executors apply the limits recorded below.
BF2_CONSOLE_PROPERTY_FN(numberOfGears, int, activeEngine() != 0, activeEngine()->m_numberOfGears,
                        objTemplSetNumberOfGears, kObjTemplVehicleConsoleTag)
// The retail static ObjectTemplate console block stores these three floats directly. They are
// authored on essentially every stock vehicle. `setGear*` content spellings resolve to the
// registered prefix-less names below through the console's shipped set-prefix synthesis.
BF2_CONSOLE_PROPERTY_FN(gearUp, float, activeEngine() != 0,
                        objTemplGetGearUp(), objTemplSetGearUp, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(gearDown, float, activeEngine() != 0,
                        objTemplGetGearDown(), objTemplSetGearDown, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(gearChangeTime, float, activeEngine() != 0,
                        objTemplGetGearChangeTime(), objTemplSetGearChangeTime,
                        kObjTemplVehicleConsoleTag)
// [CHOSEN, not recovered] Ryan1490/OpenBF2#4.
BF2_CONSOLE_PROPERTY_FN(enginePowerDelay, float, activeEngine() != 0,
                        activeEngine()->m_powerDelay, objTemplSetEnginePowerDelay, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(enginePowerRampUp, float, activeEngine() != 0,
                        activeEngine()->m_powerRampUp, objTemplSetEnginePowerRampUp, kObjTemplVehicleConsoleTag)
// executor PE 0x51D350: five float arguments.
BF2_CONSOLE_METHOD_5(setGearRatios, activeEngine()->setGearRatios, activeEngine() != 0,
                     float, float, float, float, float, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(noPropellerEffectAtSpeed, float, activeEngine() != 0,
                        VehicleTemplateConsoleAccess::get_noPropellerEffectAtSpeed(activeEngine()),
                        VehicleTemplateConsoleAccess::set_noPropellerEffectAtSpeed, kObjTemplVehicleConsoleTag)
// ELF ConsoleClass66..69, executors 0x087885F0/0x08788B50/0x087890B0/0x08789470:
// direct EngineTemplate +0x594/+0x598/+0x5A0/+0x59C.
BF2_CONSOLE_PROPERTY_FN(heatIncrement, float, activeEngine() != 0,
    VehicleTemplateConsoleAccess::getHeatIncrement(), VehicleTemplateConsoleAccess::setHeatIncrement, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(coolingFactor, float, activeEngine() != 0,
    VehicleTemplateConsoleAccess::getCoolingFactor(), VehicleTemplateConsoleAccess::setCoolingFactor, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(inverseHeatBar, bool, activeEngine() != 0,
    VehicleTemplateConsoleAccess::getInverseHeatBar(), VehicleTemplateConsoleAccess::setInverseHeatBar, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setHeatBarType, VehicleTemplateConsoleAccess::setHeatBarType,
    activeEngine() != 0, heatBarType, kObjTemplVehicleConsoleTag)
namespace { ConsoleClassEngineGetHeatBarType s_consoleEngineGetHeatBarType; }
// Propeller rotation axis (EngineTemplate, dedicated PE executor writes the raw field via the
// template's accessor pair).
BF2_CONSOLE_PROPERTY(propRotAxis, int, activeEngine(), setPropRotAxis, getPropRotAxis,
                     kObjTemplVehicleConsoleTag)
// ELF 0x08789F20 / 0x0878A0F0 / 0x08789C30: parse/format bool; convert to/from the float accessors.
BF2_CONSOLE_PROPERTY_FN(accumulate, bool, activeEngine() != 0, objTemplGetAccumulate(), objTemplSetAccumulate, kObjTemplVehicleConsoleTag)
// Aircraft propulsion/control properties. The existing field/virtual split is preserved;
// authored damping, lift and gear values must not silently fall back to constructor defaults.
// ELF ConsoleClass77..80; PE 0x51E1D0/0x51E390/0x51E550/0x51E710.
BF2_CONSOLE_PROPERTY(pureRotational, bool, activeEngine(), setPureRotational, getPureRotational, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY(horizontalSpeedMagnifier, float, activeEngine(), setHorizontalSpeedMagnifier, getHorizontalSpeedMagnifier, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY(defaultAngleOfAttack, float, activeEngine(), setDefaultAngleOfAttack, getDefaultAngleOfAttack, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY(maxAngleOfAttack, float, activeEngine(), setMaxAngleOfAttack, getMaxAngleOfAttack, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(attackSpeed, float, activeEngine() != 0,
                        VehicleTemplateConsoleAccess::get_attackSpeed(activeEngine()),
                        VehicleTemplateConsoleAccess::set_attackSpeed, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(horizontalDampAngle, float, activeEngine() != 0,
                        VehicleTemplateConsoleAccess::get_horizontalDampAngle(activeEngine()),
                        VehicleTemplateConsoleAccess::set_horizontalDampAngle, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(horizontalDampAngleFactor, float, activeEngine() != 0,
                        VehicleTemplateConsoleAccess::get_horizontalDampAngleFactor(activeEngine()),
                        VehicleTemplateConsoleAccess::set_horizontalDampAngleFactor, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(constantRpm, bool, activeEngine() != 0,
                        VehicleTemplateConsoleAccess::get_constantRpm(activeEngine()),
                        VehicleTemplateConsoleAccess::set_constantRpm, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(spinWhenNoEngineInAir, float, activeEngine() != 0,
                        VehicleTemplateConsoleAccess::get_spinWhenNoEngineInAir(activeEngine()),
                        VehicleTemplateConsoleAccess::set_spinWhenNoEngineInAir, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(dampHorizontalVel, float, activeEngine() != 0,
                        VehicleTemplateConsoleAccess::get_dampHorizontalVel(activeEngine()),
                        VehicleTemplateConsoleAccess::set_dampHorizontalVel, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(dampHorizontalVelFactor, float, activeEngine() != 0,
                        VehicleTemplateConsoleAccess::get_dampHorizontalVelFactor(activeEngine()),
                        VehicleTemplateConsoleAccess::set_dampHorizontalVelFactor, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(decreaseAngleToZero, bool, activeEngine() != 0,
                        VehicleTemplateConsoleAccess::get_decreaseAngleToZero(activeEngine()),
                        VehicleTemplateConsoleAccess::set_decreaseAngleToZero, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(decreaseAngleToZeroVerticalVel, float, activeEngine() != 0,
                        VehicleTemplateConsoleAccess::get_decreaseAngleToZeroVerticalVel(activeEngine()),
                        VehicleTemplateConsoleAccess::set_decreaseAngleToZeroVerticalVel, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(decreaseAngleToZeroSpeed, float, activeEngine() != 0,
                        VehicleTemplateConsoleAccess::get_decreaseAngleToZeroSpeed(activeEngine()),
                        VehicleTemplateConsoleAccess::set_decreaseAngleToZeroSpeed, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(airFlowAffect, float, activeEngine() != 0,
                        VehicleTemplateConsoleAccess::get_airFlowAffect(activeEngine()),
                        VehicleTemplateConsoleAccess::set_airFlowAffect, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(noEffectAtPerpSpeed, float, activeEngine() != 0,
                        VehicleTemplateConsoleAccess::get_noEffectAtPerpSpeed(activeEngine()),
                        VehicleTemplateConsoleAccess::set_noEffectAtPerpSpeed, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(canReverse, bool, activeEngine() != 0, objTemplGetCanReverse(), objTemplSetCanReverse, kObjTemplVehicleConsoleTag)
// ELF ConsoleClass94..97, executors 0x08790260/0x087907C0/0x08790D20/0x08791280:
// direct EngineTemplate +0x5F0/+0x5F4/+0x5F8/+0x5FC, without clamps.
BF2_CONSOLE_PROPERTY_FN(trackTurnLowAmplitude, float, activeEngine() != 0,
    VehicleTemplateConsoleAccess::getTrackTurnLowAmplitude(), VehicleTemplateConsoleAccess::setTrackTurnLowAmplitude, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(trackTurnLowOffset, float, activeEngine() != 0,
    VehicleTemplateConsoleAccess::getTrackTurnLowOffset(), VehicleTemplateConsoleAccess::setTrackTurnLowOffset, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(trackTurnHighAmplitude, float, activeEngine() != 0,
    VehicleTemplateConsoleAccess::getTrackTurnHighAmplitude(), VehicleTemplateConsoleAccess::setTrackTurnHighAmplitude, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(trackTurnHighOffset, float, activeEngine() != 0,
    VehicleTemplateConsoleAccess::getTrackTurnHighOffset(), VehicleTemplateConsoleAccess::setTrackTurnHighOffset, kObjTemplVehicleConsoleTag)
// The tracked-vehicle pair follows canReverse in the retail table. Tanks replace the ctor defaults
// (120 / 1.5) with acceleration 30 and speed 0.75..0.85.
BF2_CONSOLE_PROPERTY_FN(trackTurnAcceleration, float, activeEngine() != 0,
                        objTemplGetTrackTurnAcceleration(), objTemplSetTrackTurnAcceleration,
                        kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(trackTurnSpeed, float, activeEngine() != 0,
                        objTemplGetTrackTurnSpeed(), objTemplSetTrackTurnSpeed,
                        kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("audio.newStyleAudio", bool, activeEngine() != 0,
                              objTemplGetNewStyleAudio(), objTemplSetNewStyleAudio,
                              kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("audio.transformationRelativeRoot", bool, activeEngine() != 0,
                              objTemplGetTransformationRelativeRoot(),
                              objTemplSetTransformationRelativeRoot, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(flybyPeak, float, activeEngine() != 0, activeFlyby().peak, setFlybyPeak,
                        kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(flybyRadius, float, activeEngine() != 0, activeFlyby().radius, setFlybyRadius,
                        kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(flybyMinSpeed, float, activeEngine() != 0, activeFlyby().minSpeed, setFlybyMinSpeed,
                        kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(flybyCooldown, float, activeEngine() != 0, activeFlyby().cooldown, setFlybyCooldown,
                        kObjTemplVehicleConsoleTag)
BF2_CONSOLE_METHOD_0_ACTIVE(audioReset, objTemplAudioReset, activeEngine() != 0,
                            kObjTemplVehicleConsoleTag)
// ELF 0x08793130: optional clamping to the inclusive integer range 0..64.
BF2_CONSOLE_PROPERTY_FN_RANGED(remoteEngineInput, int,
    activeEngine() != 0, objTemplGetRemoteEngineInput(), objTemplSetRemoteEngineInput, 0, 64, kObjTemplVehicleConsoleTag)
// ELF ConsoleClass105..110, executors 0x087938A0/0x08793E00/0x08794360/0x087948C0/
// 0x08794E20/0x08795380: direct EngineTemplate +0x608..+0x61C, without clamps.
BF2_CONSOLE_PROPERTY_FN(sprintGear1Dampen, float, activeEngine() != 0,
    VehicleTemplateConsoleAccess::getSprintGear1Dampen(), VehicleTemplateConsoleAccess::setSprintGear1Dampen, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(sprintGear2Dampen, float, activeEngine() != 0,
    VehicleTemplateConsoleAccess::getSprintGear2Dampen(), VehicleTemplateConsoleAccess::setSprintGear2Dampen, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(sprintGear3Dampen, float, activeEngine() != 0,
    VehicleTemplateConsoleAccess::getSprintGear3Dampen(), VehicleTemplateConsoleAccess::setSprintGear3Dampen, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(sprintGear4Dampen, float, activeEngine() != 0,
    VehicleTemplateConsoleAccess::getSprintGear4Dampen(), VehicleTemplateConsoleAccess::setSprintGear4Dampen, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(sprintGear5Dampen, float, activeEngine() != 0,
    VehicleTemplateConsoleAccess::getSprintGear5Dampen(), VehicleTemplateConsoleAccess::setSprintGear5Dampen, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(dampenSprintRotationalForceInAirMod, float, activeEngine() != 0,
    VehicleTemplateConsoleAccess::getDampenSprintRotationalForceInAirMod(), VehicleTemplateConsoleAccess::setDampenSprintRotationalForceInAirMod, kObjTemplVehicleConsoleTag)
// Keep the authored drivetrain, tyre and braking parameters instead of constructor defaults.
BF2_CONSOLE_PROPERTY_FN_NAMED("newCar2.minRpm", float, activeEngine() != 0,
    VehicleTemplateConsoleAccess::getNewCarMinRpm(activeEngine()),
    VehicleTemplateConsoleAccess::setNewCarMinRpm, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("newCar2.maxRpm", float, activeEngine() != 0,
    VehicleTemplateConsoleAccess::getNewCarMaxRpm(activeEngine()),
    VehicleTemplateConsoleAccess::setNewCarMaxRpm, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("newCar2.useClutchedTorque", bool, activeEngine() != 0,
    VehicleTemplateConsoleAccess::getNewCarUseClutchedTorque(activeEngine()),
    VehicleTemplateConsoleAccess::setNewCarUseClutchedTorque, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("newCar2.wheelInertia", float, activeEngine() != 0,
    VehicleTemplateConsoleAccess::getNewCarWheelInertia(activeEngine()),
    VehicleTemplateConsoleAccess::setNewCarWheelInertia, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("newCar2.engineFeedbackMod", float, activeEngine() != 0,
    VehicleTemplateConsoleAccess::getNewCarEngineFeedbackMod(activeEngine()),
    VehicleTemplateConsoleAccess::setNewCarEngineFeedbackMod, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("newCar2.brakeTorque", float, activeEngine() != 0,
    VehicleTemplateConsoleAccess::getNewCarBrakeTorque(activeEngine()),
    VehicleTemplateConsoleAccess::setNewCarBrakeTorque, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("newCar2.engineBrakeTorque", float, activeEngine() != 0,
    VehicleTemplateConsoleAccess::getNewCarEngineBrakeTorque(activeEngine()),
    VehicleTemplateConsoleAccess::setNewCarEngineBrakeTorque, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("newCar2.frictionTorque", float, activeEngine() != 0,
    VehicleTemplateConsoleAccess::getNewCarFrictionTorque(activeEngine()),
    VehicleTemplateConsoleAccess::setNewCarFrictionTorque, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("newCar2.frictionMod", float, activeEngine() != 0,
    VehicleTemplateConsoleAccess::getNewCarFrictionMod(activeEngine()),
    VehicleTemplateConsoleAccess::setNewCarFrictionMod, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("newCar2.slopeTorqueMod", float, activeEngine() != 0,
    VehicleTemplateConsoleAccess::getNewCarSlopeTorqueMod(activeEngine()),
    VehicleTemplateConsoleAccess::setNewCarSlopeTorqueMod, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("newCar2.wheelLongFrictionMod", float, activeEngine() != 0,
    VehicleTemplateConsoleAccess::getNewCarWheelLongFrictionMod(activeEngine()),
    VehicleTemplateConsoleAccess::setNewCarWheelLongFrictionMod, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("newCar2.wheelLongDriveFrictionMod", float, activeEngine() != 0,
    VehicleTemplateConsoleAccess::getNewCarWheelLongDriveFrictionMod(activeEngine()),
    VehicleTemplateConsoleAccess::setNewCarWheelLongDriveFrictionMod, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("newCar2.wheelLongPeakAt", float, activeEngine() != 0,
    VehicleTemplateConsoleAccess::getNewCarWheelLongPeakAt(activeEngine()),
    VehicleTemplateConsoleAccess::setNewCarWheelLongPeakAt, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("newCar2.wheelLongMinDynamicFriction", float, activeEngine() != 0,
    VehicleTemplateConsoleAccess::getNewCarWheelLongMinDynamicFriction(activeEngine()),
    VehicleTemplateConsoleAccess::setNewCarWheelLongMinDynamicFriction, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("newCar2.wheelLongScale", float, activeEngine() != 0,
    VehicleTemplateConsoleAccess::getNewCarWheelLongScale(activeEngine()),
    VehicleTemplateConsoleAccess::setNewCarWheelLongScale, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("newCar2.wheelLatFrictionMod", float, activeEngine() != 0,
    VehicleTemplateConsoleAccess::getNewCarWheelLatFrictionMod(activeEngine()),
    VehicleTemplateConsoleAccess::setNewCarWheelLatFrictionMod, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("newCar2.wheelLatDriveFrictionMod", float, activeEngine() != 0,
    VehicleTemplateConsoleAccess::getNewCarWheelLatDriveFrictionMod(activeEngine()),
    VehicleTemplateConsoleAccess::setNewCarWheelLatDriveFrictionMod, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("newCar2.wheelLatPeakAt", float, activeEngine() != 0,
    VehicleTemplateConsoleAccess::getNewCarWheelLatPeakAt(activeEngine()),
    VehicleTemplateConsoleAccess::setNewCarWheelLatPeakAt, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("newCar2.wheelLatMinDynamicFriction", float, activeEngine() != 0,
    VehicleTemplateConsoleAccess::getNewCarWheelLatMinDynamicFriction(activeEngine()),
    VehicleTemplateConsoleAccess::setNewCarWheelLatMinDynamicFriction, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("newCar2.wheelLatScale", float, activeEngine() != 0,
    VehicleTemplateConsoleAccess::getNewCarWheelLatScale(activeEngine()),
    VehicleTemplateConsoleAccess::setNewCarWheelLatScale, kObjTemplVehicleConsoleTag)
// Suspension strength and damping properties. The console accepts set-prefixed aliases.
// ELF ConsoleClass138/139, executors 0x0879C350/0x0879C780: Spring vectors +0x17C/+0x188.
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPositionalFixation, setPositionalFixation, activeSpring() != 0,
    Math::Vec3, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setAxisFixation, setAxisFixation, activeSpring() != 0,
    Math::Vec3, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY(strength, float, activeSpring(), setStrength, getStrength, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY(damping,  float, activeSpring(), setDamping,  getDamping,  kObjTemplVehicleConsoleTag)
// The rotateUV executor (PE 0x57C48F) reads or writes the spring's flag byte directly.
BF2_CONSOLE_FIELD(rotateUV, bool, activeSpring(), m_rotateUV, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_FIELD(fixAxisSpring, bool, activeSpring(), m_fixAxisSpring, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_FIELD(waterHeight, float, activeFloater(), m_waterHeight, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_FIELD(hullHeight, float, activeFloater(), m_hullHeight, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_FIELD(floatMaxLift, float, activeFloater(), m_floatMaxLift, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_FIELD(floatMinLift, float, activeFloater(), m_floatMinLift, kObjTemplVehicleConsoleTag)
// ELF ConsoleClass152/153 0x879F820/0x879FD80, PE 0x524F40/0x525100.
// This float dragModifier belongs to FloatingBundle, distinct from SimpleObject's Vec3.
BF2_CONSOLE_FIELD(dragModifier, float, activeFloater(), m_dragModifier, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_FIELD(sinkingSpeedMod, float, activeFloater(), m_sinkingSpeedMod, kObjTemplVehicleConsoleTag)
// LandingGear ConsoleClass159..165: six floats and one bool, all direct stores.
// ..0x87A2320; PE 0x5252E0..0x525D60. Delay declaration order differs
// from field order: down is ELF +0x228 / PE +0x2D8; up is +0x224 / +0x2D4.
BF2_CONSOLE_FIELD(gearDownHeight, float, activeLandingGear(), m_gearDownHeight, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_FIELD(gearUpHeight, float, activeLandingGear(), m_gearUpHeight, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_FIELD(gearDownSpeed, float, activeLandingGear(), m_gearDownSpeed, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_FIELD(gearUpSpeed, float, activeLandingGear(), m_gearUpSpeed, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_FIELD(gearDownDelay, float, activeLandingGear(), m_gearDownDelay, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_FIELD(gearUpDelay, float, activeLandingGear(), m_gearUpDelay, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_FIELD(invertGear, bool, activeLandingGear(), m_invertGear, kObjTemplVehicleConsoleTag)
// ELF ConsoleClass166 0x87A2890 / PE 0x525F10; registered as debugForceGearUp.
// Unlike the seven instance properties this writes the shared LandingGearTemplate flag.
BF2_CONSOLE_FIELD(debugForceGearUp, bool, activeLandingGear(), m_forceGearUp, kObjTemplVehicleConsoleTag)
// Rotor properties select its engine, blade/disc threshold and rotation axis and rates.
BF2_CONSOLE_FIELD(changeLodAt, float, activeRotor(), m_changeLodAt, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(tolerance, float, activeRotor() != 0, getRotorTolerance(),
                        setRotorTolerance, kObjTemplVehicleConsoleTag)
// ELF 0x087A39A0, client 0x0057D870, dedicated 0x00526400: copy before selection.
BF2_CONSOLE_PROPERTY_FN_VALUE(engineName, std::string, activeRotor() != 0, activeRotor()->m_engineName,
    ([](const std::string& value) { activeRotor()->m_engineName = value; }), kObjTemplVehicleConsoleTag)
BF2_CONSOLE_FIELD(rotationSpeedMod, float, activeRotor(), m_rotationSpeedMod, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_FIELD(rotationSpeedModBlur, float, activeRotor(), m_rotationSpeedModBlur, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(rotationAxle, int, activeRotor() != 0, activeRotor()->m_rotationAxle,
                        activeRotor()->setRotationAxle, kObjTemplVehicleConsoleTag)

// ELF ConsoleClass181 0x087A4E60; BF2.exe 0x0057DD22; dedicated PE 0x00526B10:
// this Wing-gated registration is separate from the general Bundle binding.
// ELF ConsoleClass181 0x087A4D40/0x087A4E83 and BF2.exe 0x57DD0D/0x57DD3F
// select CID_WingTemplate; the inherited operation is BundleTemplate::listTemplates.
BF2_CONSOLE_METHOD_0_RET_ACTIVE(listTemplates, objTemplWingListTemplates, std::string,
                                activeWing() != 0, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_FIELD(pitchOffset, float, activeWing(), m_pitchOffset, kObjTemplVehicleConsoleTag)
namespace {
Vec3 getWingPositionOffset()
{
#if !DEDICATED
    return activeWing()->getPositionOffset();
#else
    return activeWing()->m_positionOffset;
#endif
}
}
BF2_CONSOLE_PROPERTY_FN(positionOffset, Math::Vec3, activeWing() != 0,
    getWingPositionOffset(), setWingPositionOffset, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_FIELD(wingLift, float, activeWing(), m_wingLift, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_FIELD(flapLift, float, activeWing(), m_flapLift, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_FIELD(liftRegulated, bool, activeWing(), m_liftRegulated, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(regulateToLift, float, activeWing() != 0, activeWing()->m_regulateToLift,
                        activeWing()->setRegulateToLift, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(wingToRegulatorRatio, float, activeWing() != 0, activeWing()->m_wingToRegulatorRatio,
                        activeWing()->setWingToRegulatorRatio, kObjTemplVehicleConsoleTag)
// ELF ConsoleClass198, executor 0x087A7AD0: WingTemplate float +0x238.
BF2_CONSOLE_FIELD(startDelay, float, activeWing(), m_startDelay, kObjTemplVehicleConsoleTag)
// Force input and magnitude: ELF ConsoleClass202/203 (0x87A8410/0x87A8970),
// /0x527D20. Required by the stock parachute's throttle-driven force children.
BF2_CONSOLE_PROPERTY_FN_RANGED(input, io::PlayerInputMap,
    VehicleTemplateConsoleAccess::activeForce() != 0, VehicleTemplateConsoleAccess::getForceInput(), VehicleTemplateConsoleAccess::setForceInput, 0, 64, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(force, float, VehicleTemplateConsoleAccess::activeForce() != 0,
                        VehicleTemplateConsoleAccess::getForce(),
                        VehicleTemplateConsoleAccess::setForce, kObjTemplVehicleConsoleTag)
// ELF ConsoleClass204, executor 0x087A8FA0: three dwords at ForceObjectTemplate +0x16C.
BF2_CONSOLE_PROPERTY_FN(rotationalForce, Vec3, VehicleTemplateConsoleAccess::activeForce() != 0,
    VehicleTemplateConsoleAccess::getRotationalForce(), VehicleTemplateConsoleAccess::setRotationalForce, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(constantForce, float, VehicleTemplateConsoleAccess::activeForce() != 0,
                        VehicleTemplateConsoleAccess::getConstantForce(),
                        VehicleTemplateConsoleAccess::setConstantForce, kObjTemplVehicleConsoleTag)
// ELF ConsoleClass206, executor 0x087A9AB0: ForceObjectTemplate byte +0x17C.
BF2_CONSOLE_PROPERTY_FN(isCounterForce, bool, VehicleTemplateConsoleAccess::activeForce() != 0,
    VehicleTemplateConsoleAccess::getIsCounterForce(), VehicleTemplateConsoleAccess::setIsCounterForce, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(useAbsoluteDirection, bool, VehicleTemplateConsoleAccess::activeForce() != 0,
                        VehicleTemplateConsoleAccess::getUseAbsoluteDirection(),
                        VehicleTemplateConsoleAccess::setUseAbsoluteDirection, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(onlyWhenOccupied, bool, VehicleTemplateConsoleAccess::activeForce() != 0,
                        VehicleTemplateConsoleAccess::getOnlyWhenOccupied(),
                        VehicleTemplateConsoleAccess::setOnlyWhenOccupied, kObjTemplVehicleConsoleTag)
// ELF ConsoleClass209, executor 0x087AAB00: ForceObjectTemplate float +0x180.
BF2_CONSOLE_PROPERTY_FN(startDelay, float, VehicleTemplateConsoleAccess::activeForce() != 0,
                        VehicleTemplateConsoleAccess::getForceStartDelay(),
                        VehicleTemplateConsoleAccess::setForceStartDelay, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_OBJECT("Sound", 2, 0)
BF2_CONSOLE_PROPERTY_STATIC(startEngines, bool, VehicleTemplateConsoleAccess::getAlwaysPlaySound(),
    VehicleTemplateConsoleAccess::setAlwaysPlaySound, kObjTemplVehicleConsoleTag)
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 17)
} } } // namespace dice::hfe::world
